// The round's shots (see OTGRound.h; the web version's main.js onShot, finishShot): a shot played on the
// course's physics, where it finished, penalties and relief, holing out and the next hole.

#include "App/OTGPrefs.h"
#include "App/OTGKeys.h"
#include "Round/OTGRound.h"
#include "World/OTGRuntimeCourse.h"
#include "World/OTGScenery.h"
#include "App/OTGHelperSubsystem.h"
#include "Round/OTGMiniGolf.h"
#include "App/OTGNetSubsystem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

#include "Camera/CameraActor.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/SkyLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/Texture2D.h"
#include "Minimap/SOTGMinimap.h"
#include "UI/Hud/SOTGPanels.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Course/OTGCourseData.h"
#include "OTGLaunchMonitorSubsystem.h"
#include "ProceduralMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "UI/Hud/SOTGHud.h"
#include "UI/Hud/SOTGRange.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGRound, Log, All);

#include "Round/OTGRoundShared.h"

namespace
{
	TAutoConsoleVariable<float> CVarPuttCircleGlow(TEXT("OTG.PuttCircle.Glow"), 0.5f, TEXT("How brightly the auto-putt or gimme circle glows once the ball is in it (over 1 the pink pales to white)"));
}

// ------------------------------------------------------------------ shots

namespace
{
	// The shot's luck (leaves, branches, lip-outs): online, numbers from a seed every game has, so the
	// ball flies the same on each
	std::function<double()> Seeded(int32 Seed)
	{
		TSharedRef<FRandomStream> R = MakeShared<FRandomStream>(Seed);
		return [R]() { return double(R->FRand()); };
	}
}

void AOTGRound::OnShot(const FOTGShot& Read)
{
	if (IsDriving()) return;
	if (bPaused)
	{
		HudView.Toast(TEXT("Paused: the shot wasn't played"));
		return;
	}
	// (watching a saved shot: nothing's played; a replay of the last shot: put away for this one)
	if (Replay.bWatch)
	{
		HudView.Toast(TEXT("Watching a saved shot: the menu to play"), 2.f);
		return;
	}
	// (a replay being shown to everyone: no shots till it's over)
	if (FString Why; Replay.BlocksShots(&Why))
	{
		HudView.Toast(Why + TEXT(": the shot wasn't played"), 2.5f);
		return;
	}
	Replay.Stop();
	if (Ghost.Waiting()) { HudView.Toast(TEXT("Ghost playing. Skip its shot before swinging.")); return; }
	// (a scramble's team choosing which ball to play: a stray swing mustn't choose for them)
	if (Penalty.bOn && Penalty.bTeam)
	{
		HudView.Toast(Online.IsLocalSide(Turns.SideIdx) ? FString(TEXT("Pick which ball the team plays first: the shot wasn't played"))
			: FString::Printf(TEXT("%s is still choosing its ball: the shot wasn't played"), *Online.SideName(Turns.SideIdx)), 2.5f);
		return;
	}
	// (online, taking turns: someone else's turn - their shot comes from their computer)
	if (!Online.MayHit())
	{
		HudView.Toast(FString::Printf(TEXT("It's %s's turn"), *Online.UpName()), 2.f);
		return;
	}
	// A swing while the last ball is still moving: finish that one at once, then play this one
	// from where it stops (rather than losing it)
	if (Phase == EPhase::Flying || Phase == EPhase::Resting)
	{
		PendingShot = Read;
		if (Phase == EPhase::Flying) AnimT = 1e9;
		else PhaseTimer = 0;
		HudView.Toast(TEXT("New shot: skipping to where the last ball stopped"));
		return;
	}
	if (Phase != EPhase::Ready)
	{
		HudView.Toast(TEXT("Hole finished: Enter for the next one"));
		return;
	}
	bMovingOnTee = bClearView = false;
	if (!bRange) BallPos = 0;   // (in its usual place for the next one)
	// (hit with a foam ball: what a real one would have done, from here on)
	LastBall = BallAdjust(Read);
	const FOTGShot Shot = otg::practiceball::AsReal(Read, LastBall);
	if (LastBall.Any()) UE_LOG(LogOTGRound, Display, TEXT("Ball you're hitting: %s (read as %s)"), *otg::practiceball::Says(LastBall), *OTGShotLine(Read));
	LastShot = Shot;
	// (the lie, the club in hand - a long one loses more from a bad lie - and how deep it's in the sand)
	const otg::LieEffect Fx = otg::LieEffectFor(Lie, LieVla(ClubIndex(Club)), PlugNow());
	otg::Shot Play;
	LastBoost = BoostFactor();
	Play.speedMph = Shot.SpeedMph * Fx.speed * LastBoost;
	if (LastBoost > 1) History.OnBoost();
	// (and the slope it sits on: Sloped lies)
	LastStance = StanceNow();
	const otg::StanceEffect St = StanceFor(Shot.VLA, Shot.BackSpin);
	Play.vla = Shot.VLA + St.vlaDeg;
	Play.hla = Shot.HLA + St.hlaDeg;
	Play.backSpin = Shot.BackSpin * Fx.spin * St.spin;
	Play.sideSpin = (Shot.SideSpin + St.sideSpinRpm) * Fx.spin;
	StanceNote = StanceLine(LastStance, St);
	if (LastBall.Any() && !bBallSaid)
	{
		bBallSaid = true;
		StanceNote += FString(StanceNote.IsEmpty() ? TEXT("") : TEXT("\n")) + TEXT("Played as a real ball: ") + otg::practiceball::Says(LastBall);
	}
	if (LastStance.uphillDeg != 0 || LastStance.aboveDeg != 0)
		UE_LOG(LogOTGRound, Display, TEXT("Sloped lie: %+.1f uphill, ball %+.1f above the feet (%s-handed): launch %+.1f, direction %+.1f, spin x%.2f, side spin %+.0f"), LastStance.uphillDeg, LastStance.aboveDeg,
			HitterLeftHanded() ? TEXT("left") : TEXT("right"), St.vlaDeg, St.hlaDeg, St.spin, St.sideSpinRpm);
	otg::ShotOptions O;
	O.heading = Heading;
	O.altitudeM = Data->AltitudeM;
	// the wind for this shot (the hole's, with a gust), and the air and the ground
	{
		double Mps, FromDeg;
		HoleWind(Mps, FromDeg);
		if (Mps > 0 && !DrillShot())
		{
			double GustMph, Wobble;
			Weather.Gust(GustMph, Wobble);
			Mps = GustMph * 0.44704;
			FromDeg += Wobble;
		}
		O.windMps = Mps;
		O.windFromDeg = FromDeg;
		O.tempC = Weather.TempC;
		O.humidity = Weather.Humidity;
		O.pressureHpa = Weather.PressureHpa;
		O.wet = Weather.PlayWet();
		O.rainMm = Weather.RainMm;
	}
	O.stimp = Stimp();
	// (a putt-putt putt rolls: no chipping over the boards)
	if (bMini) Play.vla = FMath::Min(Play.vla, 4.0);
	const int32 Seed = FMath::Rand();
	Online.SendShot(Shot, Play, O, Fx.speed, Fx.spin, Seed);
	Online.bRemoteShot = false;
	StartShot(Play, O, Fx.speed, Fx.spin, Seed);
	StanceNote.Empty();
}

bool AOTGRound::HitterLeftHanded() const
{
	return Turns.Game && Turns.Game->Sides.IsValidIndex(Turns.SideIdx) ? Turns.Game->Players[Turns.Game->Hitter(Turns.Game->Sides[Turns.SideIdx])].bLeftHanded : false;
}

FString AOTGRound::BagPlayer() const
{
	return !bRange && Turns.Game && Turns.Game->Sides.IsValidIndex(Turns.SideIdx) ? Turns.Game->Players[Turns.Game->Hitter(Turns.Game->Sides[Turns.SideIdx])].Id : RangePlayer;
}

TArray<FString> AOTGRound::Bag() const { return otg::clubs::Bag(BagPlayer()); }
double AOTGRound::CarryYdOf(const FString& Code) const { return otg::calibration::CarryYd(BagPlayer(), Code); }

FString AOTGRound::ClubFor(double Yards) const 
{
	FString Best = TEXT("I7");
	double Off = 1e9;
	for (const FString& Code : Bag())
		if (const double Yd = CarryYdOf(Code); Yd > 0 && FMath::Abs(Yd - Yards) < Off) { Off = FMath::Abs(Yd - Yards); Best = Code; }
	return Best;
}

otg::StanceSlope AOTGRound::StanceNow() const
{
	// (flat as on the mat: the setting off - online it's on for everyone, so no one plays flat lies the rest
	// don't - a putt - the putting stroke's barely turned by it - or putt-putt)
	return Club == TEXT("PT") ? otg::StanceSlope() : StanceAlong(Heading);
}

otg::StanceSlope AOTGRound::StanceAlong(double HeadingRad) const
{
	if (!(otg::prefs::SlopedLies() || Online.bOn) || bMini || OnGreen()) return otg::StanceSlope();
	return otg::StanceSlopeAt(Course, Ball.x, Ball.z, HeadingRad, HitterLeftHanded());
}

otg::StanceEffect AOTGRound::StanceFor(double Vla, double BackSpin) const
{
	return otg::StanceEffectFor(LastStance, Vla, BackSpin, HitterLeftHanded());
}

void AOTGRound::StartShot(const otg::Shot& Play, otg::ShotOptions O, double FxSpeed, double FxSpin, int32 Seed)
{
	// (the hole's flyover still going: behind the ball now, so the shot's watched from there)
	if (Flyover.bOn) Flyover.Stop(true);
	O.hasPin = true;
	O.pin = Pin();
	O.trees = &Trees;
	O.collider = &Collider;
	Online.ShotSeed = Seed;
	if (Online.bOn) O.random = Seeded(Seed);
	else O.random = []() { return double(FMath::FRand()); };
	// (the putt-putt windmill's sails turn as it goes)
	if (bMini) if (AOTGMiniGolf* M = AOTGMiniGolf::In(GetWorld())) M->AddMovers(O);
	const double T0 = FPlatformTime::Seconds();
	Res = otg::SimulateShot(Course, Ball, Play, O);
	bHasRes = true;
	// (kept for a Mevo+ fast shot's full result: OnShotUpdate)
	LastOpts = O;
	LastFxSpeed = FxSpeed;
	LastFxSpin = FxSpin;
	BlendT0 = -1;
	UE_LOG(LogOTGRound, Display, TEXT("Shot from %s: %s -> %s, carry %.1f m, total %.1f m (%.0f ms)"), *SurfaceDisplay(Lie), *OTGShotLine(LastShot),
		UTF8_TO_TCHAR(Res.result.c_str()), Res.carry, Res.total, (FPlatformTime::Seconds() - T0) * 1000);
	Undo = FUndo{ Ball, Strokes, Lie, Heading, AimDist, Club, Turns.SideIdx };
	if (Turns.Game && Turns.Game->Sides.IsValidIndex(Turns.SideIdx)) Undo->Side = Turns.Game->Sides[Turns.SideIdx];
	PrevBall = Ball;
	Strokes++;
	Phase = EPhase::Flying;
	AnimT = 0;
	if (Ghost.Active()) Ghost.Strike();
	WaterFx.NewFlight();
	bCarryShown = false;
	Camera.ShotFrom = World(Ball);
	bLandedMark=false;
	if (!bMini && !bRange) FOTGScenery::Shot(CourseOf(GetWorld()),*this,false);
	if (Lie == otg::Surface::Sand && Res.points.size() > 1)
	{
		if (AOTGRuntimeCourse* RC = CourseOf(GetWorld()))
		{
			const auto& P = Res.points[1];
			RC->SetSandStrike(Camera.ShotFrom, World(otg::V3{ P.x, P.y, P.z }) - Camera.ShotFrom);
		}
	}
	Camera.ResetFlight();
	ClearTracer();
	AimMesh->SetVisibility(false);
	TellLaunchMonitor(false);
	HudView.ShowShotData();
	RangeMode.ShowLive();
	if (Hud) Hud->HideReplayBar();
	{
		// (what the lie and the slope did to it: the slope's only known on the computer it was hit on)
		TArray<FString> Said;
		if (Lie != otg::Surface::Tee && FxSpeed < 1)
			Said.Add(FString::Printf(TEXT("From the %s: -%d%% ball speed, -%d%% spin"), *SurfaceDisplay(Lie).ToLower(), FMath::RoundToInt((1 - FxSpeed) * 100), FMath::RoundToInt((1 - FxSpin) * 100)));
		if (!StanceNote.IsEmpty()) Said.Add(StanceNote);
		if (Said.Num()) HudView.Toast(FString::Join(Said, TEXT("\n")), 3.f + Said.Num() - 1);
	}
	HudView.UpdateHudInfo();
	Commentary.ShotStruck();   // (where it will finish is known already: its lines made while it flies)
}

void AOTGRound::OnShotUpdate(const FOTGShot& Read)
{
	if (IsDriving()) return;
	// (the early result is still waiting to be played: play this one instead)
	if (PendingShot && PendingShot->bEarly && PendingShot->ShotNumber == Read.ShotNumber)
	{
		PendingShot = Read;
		return;
	}
	// (the early result wasn't played - it came while the game wasn't ready, say): this one is the shot
	if (!bHasRes || !LastShot.bEarly || LastShot.ShotNumber != Read.ShotNumber) return OnShot(Read);
	const FOTGShot Shot = otg::practiceball::AsReal(Read, LastBall);   // (the same ball as its early result)
	LastShot = Shot;
	if (Phase != EPhase::Flying)
	{
		// (already finished: only the numbers shown change)
		HudView.ShowShotData();
		return;
	}
	otg::Shot Play;
	Play.speedMph = Shot.SpeedMph * LastFxSpeed * LastBoost;
	const otg::StanceEffect St = StanceFor(Shot.VLA, Shot.BackSpin);
	Play.vla = bMini ? FMath::Min(Shot.VLA, 4.0) : Shot.VLA + St.vlaDeg;
	Play.hla = Shot.HLA + St.hlaDeg;
	Play.backSpin = Shot.BackSpin * LastFxSpin * St.spin;
	Play.sideSpin = (Shot.SideSpin + St.sideSpinRpm) * LastFxSpin;
	const int32 Seed = Online.ShotSeed + 1;
	Online.SendUpdate(Play, Seed);
	RefineShot(Play, Seed);
	UE_LOG(LogOTGRound, Display, TEXT("Shot corrected by the full result: %s -> %s, carry %.1f m, total %.1f m"), *OTGShotLine(Shot), UTF8_TO_TCHAR(Res.result.c_str()), Res.carry, Res.total);
}

void AOTGRound::OnClubData(const FOTGClubDataUpdate& Update)
{
	if (!Update.Club.bValid) return;
	// (PendingShot still holds raw ball speed and will run practiceball::AsReal when played;
	// LastShot already holds the adjusted speed, so recompute smash from it or scale an already-supplied smash)
	auto ApplyClub = [](FOTGShot& Target, const FOTGClubData& In, const otg::practiceball::FAdjust* AppliedBall) {
		FOTGClubData C = In;
		if (FMath::IsFinite(C.SpeedMph) && C.SpeedMph > 1.0 && Target.SpeedMph > 0)
			C.SmashFactor = Target.SpeedMph / C.SpeedMph;
		else if (AppliedBall && AppliedBall->Any() && FMath::IsFinite(C.SmashFactor))
			C.SmashFactor *= 1.0 + AppliedBall->SpeedPct / 100.0;
		Target.Club = C;
	};
	if (PendingShot && Update.ShotNumber >= 0 && PendingShot->ShotNumber == Update.ShotNumber)
	{
		ApplyClub(*PendingShot, Update.Club, nullptr);
		return;
	}
	if (!bHasRes) return;
	const bool bMatch = Update.ShotNumber >= 0 ? (LastShot.ShotNumber == Update.ShotNumber) : !LastShot.Club.bValid;
	if (!bMatch) return;
	ApplyClub(LastShot, Update.Club, &LastBall);
	HudView.ShowShotData();
	// If FinishShot already ran (e.g. a quick chip or putt), patch the recorded replay and history too
	if (Phase != EPhase::Flying)
	{
		if (Replay.Last && Replay.Last->Shot.ShotNumber == LastShot.ShotNumber) Replay.Last->Shot.Club = LastShot.Club;
		if (Replay.RoundShots.Num() && Replay.RoundShots.Last().Shot.ShotNumber == LastShot.ShotNumber) Replay.RoundShots.Last().Shot.Club = LastShot.Club;
		History.PatchLastClub(LastShot.Club);
	}
}

void AOTGRound::RefineShot(const otg::Shot& Play, int32 Seed)
{
	auto At = [this](const otg::ShotResult& R) {
		const std::vector<otg::PathPoint>& Pts = R.points;
		int32 N = 0;
		while (N < int32(Pts.size()) && Pts[N].t <= AnimT) N++;
		if (N < int32(Pts.size()) && N > 0)
		{
			const otg::PathPoint& A = Pts[N - 1];
			const otg::PathPoint& B = Pts[N];
			const double F = (AnimT - A.t) / FMath::Max(1e-6, B.t - A.t);
			return otg::V3{ A.x + (B.x - A.x) * F, A.y + (B.y - A.y) * F, A.z + (B.z - A.z) * F };
		}
		if (N > 0) return otg::V3{ Pts.back().x, Pts.back().y, Pts.back().z };
		return R.rest;
	};
	const otg::V3 Was = At(Res);
	Online.ShotSeed = Seed;
	if (Online.bOn) LastOpts.random = Seeded(Seed);
	Res = otg::SimulateShot(Course, PrevBall, Play, LastOpts);
	const otg::V3 Now = At(Res);
	BlendOffset = otg::V3{ Was.x - Now.x, Was.y - Now.y, Was.z - Now.z };
	BlendT0 = AnimT;
	if (Res.hasCarryPoint && AnimT < Res.carryPoint.t) bCarryShown = false;
	HudView.ShowShotData();
	RangeMode.ShowLive();
}

void AOTGRound::FinishShot()
{
	if (bRange || RangeMode.Game) return RangeMode.RangeShotDone();   // (a game on a course's par 3 too)
	// (online: this computer's shot - where it finished, to the others; another's - their word on it)
	const bool bRemote = Online.bRemoteShot;
	if (bRemote) Online.SettleHoled();
	FinishShotHere();
	if (bRemote) Online.ApplyRest();
	else Online.SendRest();
	if (!bPractice && !Online.bOn && !bMini && !PendingShot && !Penalty.bOn && Replay.Last &&
		otg::prefs::CameraGet(TEXT("Coverage")) == TEXT("full"))
	{
		const bool Holed = Res.result == "holed";
		if ((Holed && Res.total >= 5.) || (!Holed && Res.total > 65. && Dist(Res.rest, Pin()) < 1.5))
			Replay.InstantIn = .85;
	}
}

void AOTGRound::FinishShotHere()
{
	Replay.Record();   // (kept to watch again: V, and to save)
	History.OnShot();  // (and in the round's history)
	const otg::Surface Surface = Course.SurfaceAt(Res.rest.x, Res.rest.z);
	WaterFx.BallIn(Res);   // (into the water, and no splash yet)
	if (Res.result == "rest" && !bMini)
	{
		Plugged(Res.rest, Res.plug);   // (how deep it went into a bunker's sand)
		if (Res.plug > 0) UE_LOG(LogOTGRound, Display, TEXT("In the sand: %.0f%% plugged"), Res.plug * 100);
	}
	if (DrillShot()) return ScoreDrill();
	FString Title, Small;
	if (Res.result == "holed")
	{
		Ball = Res.rest;
		PlaceBall(Ball);
		if (Turns.TeamStillPutts()) return;   // (a scramble: the rest of the team have theirs too)
		return HoleOut(false, FString());
	}
	// (putt-putt: anywhere off the felt is out, and the pond's water too: from where it was)
	if (bMini && (Res.result != "rest" || Surface != otg::Surface::Green))
	{
		Strokes++;
		Ball = PrevBall;
		Title = Res.result == "water" || Surface == otg::Surface::Water ? TEXT("In the pond") : TEXT("Off the course");
		Small = TEXT("+1 stroke: play again from where you were");
	}
	else if (Res.result == "oob" || Surface == otg::Surface::Oob || Surface == otg::Surface::None)
	{
		Strokes++; // stroke and distance
		Ball = PrevBall;
		Title = TEXT("Out of bounds");
		Small = TEXT("Stroke and distance: replay from the previous spot");
		// (or a drop near where it went out, for one - the Rules' local rule E-5 charges two; the game, one)
		otg::V3 Out;
		if (OutDrop(Out))
			OfferPenaltyChoice(Title, { { TEXT("Replay from where you hit (+1)"), PrevBall, Strokes }, { TEXT("Drop where it went out (+1)"), Out, Strokes } }, 0);
	}
	else if (Res.result == "water" || Surface == otg::Surface::Water)
	{
		Strokes++;
		WaterDrop(Ball);
		Title = TEXT("Penalty area");
		Small = TEXT("+1 stroke: drop where it went in");
		const bool bZone = Data->DropZones.ContainsByPredicate([this](const FOTGDropZone& Z) { return FMath::Abs(Z.Position.X - Ball.x) < 0.01 && FMath::Abs(Z.Position.Z - Ball.z) < 0.01; });
		TArray<FPenaltyOption> Ways = { { bZone ? TEXT("The drop zone (+1)") : TEXT("Drop where it went in (+1)"), Ball, Strokes } };
		if (otg::V3 Line; LineDrop(Ball, Line)) Ways.Add({ TEXT("Back in line with the pin (+1)"), Line, Strokes });
		Ways.Add({ TEXT("Replay from where you hit (+1)"), PrevBall, Strokes });
		OfferPenaltyChoice(Title, Ways, 0);
	}
	else Ball = Res.rest;
	// (never left up in the air - caught on something the physics didn't drop it off: on the ground under it)
	{
		const otg::V3 G = OnGround(Ball.x, Ball.z);
		if (Ball.y > G.y + 0.3)
		{
			UE_LOG(LogOTGRound, Warning, TEXT("The ball finished %.1f m up off the ground: put down under it"), Ball.y - G.y);
			Ball = G;
		}
	}
	Lie = Course.SurfaceAt(Ball.x, Ball.z);
	if (!Playable(Lie)) Lie = otg::Surface::Rough;
	// Free relief from a cart path: the nearest spot off the path, no nearer the hole
	if (Lie == otg::Surface::Path && Title.IsEmpty())
	{
		otg::V3 Drop;
		if (PathRelief(Ball, Drop))
		{
			Ball = Drop;
			Lie = Course.SurfaceAt(Ball.x, Ball.z);
			ReliefNote = TEXT("Free relief from the cart path");
		}
	}
	if (!Title.IsEmpty()) HudView.Banner(Title, Small, 2.6f);
	else
	{
		const otg::Surface Landed = Res.hasCarryPoint ? Course.SurfaceAt(Res.carryPoint.x, Res.carryPoint.z) : otg::Surface::None;
		auto Has = [&](const char* K) { for (const std::string& H : Res.treeHits) if (H == K) return true; return false; };
		const FString Tree = Has("lodged") ? TEXT("Caught up there, then dropped down! ") : Has("pole") ? TEXT("Off the flagstick! ") : Has("building") ? TEXT("Off the building! ") : Has("trunk") ? TEXT("Off the trunk! ")
			: Has("rock") ? TEXT("Off a rock! ") : Has("stem") ? TEXT("Stopped in a bush! ") : Has("bush") ? TEXT("Through a bush. ")
			: Has("branch") ? TEXT("Hit a branch! ") : Has("leaves") ? TEXT("Clipped the leaves. ") : TEXT("");
		if (bMini) { if (Has("blade")) HudView.Toast(TEXT("Blocked by the windmill!"), 2.5f); }
		else if (!ReliefNote.IsEmpty()) HudView.Toast(FString::Printf(TEXT("%s%s: dropped in the %s"), *Tree, *ReliefNote, *SurfaceDisplay(Lie).ToLower()), 4.f);
		else if (const double Plug = PlugNow(); Plug >= PLUG_PLUGGED) HudView.Toast(Tree + TEXT("Plugged in the bunker!"), 3.5f);
		else if (Plug >= PLUG_SAID) HudView.Toast(FString::Printf(TEXT("%sIn the bunker, %s"), *Tree, *PlugWords(Plug)), 3.5f);
		else if (Landed != otg::Surface::None && Landed != Lie) HudView.Toast(FString::Printf(TEXT("%sLanded: %s, finished: %s"), *Tree, *SurfaceDisplay(Landed), *SurfaceDisplay(Lie)), 3.5f);
		else HudView.Toast(FString::Printf(TEXT("%sIn the %s"), *Tree, *SurfaceDisplay(Lie).ToLower()), Tree.IsEmpty() ? 2.5f : 3.5f);
		ReliefNote.Reset();
	}
	PlaceBall(Ball);
	HudView.ShowShotData();
	// (a scramble's team: not till they've all hit, and it's known which ball they play - TakeTeamShot)
	const bool bTeam = Turns.TeamHitting();
	if (!bTeam && Title.IsEmpty() && PuttsSettled()) return SettlePutts();
	if (!bTeam && Strokes >= MaxStrokes()) { Penalty.bOn = false; if (Hud) Hud->HideChoice(); return HoleOut(true, TEXT("Maximum strokes reached: picked up")); }
	Phase = EPhase::Resting;
	PhaseTimer = PendingShot ? 0.0 : Title.IsEmpty() ? 1.6 : 2.4;
	// (a choice to make: play waits for it - PickPenalty, or Enter for the one lit)
	if (Penalty.bOn) PhaseTimer = 1e9;
	HudView.UpdateHudInfo();
}

bool AOTGRound::PuttsSettled() const
{
	return Lie == otg::Surface::Green && (AutoPutting() || (Gimmes() && Dist(Ball, Pin()) <= GimmeRadiusM()));
}

// Stopped on the green - a moment to see it there, then (AutoPutt) auto-putt's putts counted, or the gimme
// given, and the hole done. The circle the ball's inside lights up
void AOTGRound::SettlePutts()
{
	bAutoPuttDue = true;
	SetPuttCircleIn(AutoPutting() ? PuttCircleAt(Dist(Ball, Pin())) : 1);
	Phase = EPhase::Resting;
	PhaseTimer = 1.4;
	HudView.UpdateHudInfo();
}

// Out of bounds or into the water, offline: the other ways to go on offered too, as buttons - the one
// lit (Default) is where the ball is now. Each button goes and stands at its spot (LookAtPenalty), and it's
// played from only once they say so. Online the others' games would need telling: not offered
void AOTGRound::OfferPenaltyChoice(const FString& Title, const TArray<FPenaltyOption>& Options, int32 Default)
{
	Penalty = FPenaltyChoice();
	if (bMini || bRange || Online.bOn || PendingShot || Options.Num() < 2) return;
	if (Turns.TeamHitting() && Turns.Game->Sides[Turns.SideIdx].InFor > 0) return;   // (a scramble team already in: where it drops doesn't matter)
	if (bPractice && otg::prefs::PracticeSameSpot()) return;   // (practice from one spot: straight back to it)
	Penalty.bOn = true;
	Penalty.Options = Options;
	Penalty.Picked = Default;
	Penalty.LookIn = 1.8;   // (a moment to see where it went, then to the first spot)
	ShowPenaltyChoice(Title);
}

// The ball put down at one of the choices and the camera behind it, looking at the pin: how the shot from there
// would look, its yardage and the lie with it. Nothing's decided yet (PickPenalty)
void AOTGRound::LookAtPenalty(int32 I)
{
	if (!Penalty.bOn || Penalty.bTeam || !Penalty.Options.IsValidIndex(I) || Phase != EPhase::Resting || Replay.bOn) return;
	Penalty.Picked = I;
	Penalty.LookIn = 0;
	Ball = Penalty.Options[I].Ball;
	Strokes = Penalty.Options[I].Strokes;
	Lie = Course.SurfaceAt(Ball.x, Ball.z);
	if (!Playable(Lie)) Lie = otg::Surface::Rough;
	ClearTracer();
	PlaceBall(Ball);
	ResetAim(true);
	if (!Camera.bFreeView) Camera.AddressView(true);
	HudView.UpdateHudInfo();
	ShowPenaltyChoice(Penalty.Title);
}

// (the aim keys and the pad, while there's a choice to make: the next one along)
void AOTGRound::StepPenalty(int32 By)
{
	const double Now = FPlatformTime::Seconds();
	if (Now - Penalty.SteppedAt < 0.4) return;   // (held down)
	Penalty.SteppedAt = Now;
	const int32 N = Penalty.Options.Num();
	LookAtPenalty((Penalty.Picked + By + N) % N);
}

void AOTGRound::ShowPenaltyChoice(const FString& Title)
{
	TArray<SOTGHud::FChoice> C;
	Penalty.Title = Title;
	// (online, the other team's ball to choose: only that they are)
	if (Penalty.bTeam && !Online.IsLocalSide(Turns.SideIdx))
	{
		if (Hud) Hud->ShowChoice(FString::Printf(TEXT("%s is choosing its ball"), *Online.SideName(Turns.SideIdx)), TEXT("Play goes on once they've picked one"), C);
		return;
	}
	for (int32 i = 0; i < Penalty.Options.Num(); i++)
	{
		TWeakObjectPtr<AOTGRound> Self(this);
		if (Penalty.bTeam) C.Add({ Penalty.Options[i].Label, [Self, i]() { if (Self.IsValid()) Self->PickPenalty(i); }, i == Penalty.Picked });
		else C.Add({ FString::Printf(TEXT("%s\n%s to the pin"), *Penalty.Options[i].Label, *Len(Dist(Penalty.Options[i].Ball, Pin()))),
			[Self, i]() { if (Self.IsValid()) Self->LookAtPenalty(i); }, i == Penalty.Picked });
	}
	if (!Hud) return;
	if (Penalty.bTeam) { Hud->ShowChoice(Title, Online.bOn ? TEXT("Anyone on the team can pick (Enter: the lit one)") : TEXT("Pick one to play on (Enter: the lit one)"), C); return; }
	TWeakObjectPtr<AOTGRound> Self(this);
	const FString Go = otg::keys::Get(TEXT("continue")).Num() ? FString::Printf(TEXT("Play from here  (%s)"), *otg::keys::Names(TEXT("continue"))) : FString(TEXT("Play from here"));
	const SOTGHud::FChoice Play{ Go, [Self]() { if (Self.IsValid()) Self->PickPenalty(Self->Penalty.Picked); }, true };
	Hud->ShowChoice(Title, TEXT("Click each one to stand there and see the shot, then play from the one you like"), C, &Play);
}

// The player's pick: the ball there and the strokes so, then on to the next shot
void AOTGRound::PickPenalty(int32 I)
{
	if (!Penalty.bOn || !Penalty.Options.IsValidIndex(I) || Phase != EPhase::Resting) return;
	if (Penalty.bTeam)
	{
		if (!Online.bOn) Turns.TeamPicks(I);
		else if (Online.IsLocalSide(Turns.SideIdx)) Online.PickTeamShot(I);
		return;
	}
	const FPenaltyOption& O = Penalty.Options[I];
	Ball = O.Ball;
	Strokes = O.Strokes;
	Lie = Course.SurfaceAt(Ball.x, Ball.z);
	if (!Playable(Lie)) Lie = otg::Surface::Rough;
	PlaceBall(Ball);
	Penalty.bOn = false;
	if (Hud) Hud->HideChoice();
	UE_LOG(LogOTGRound, Display, TEXT("Penalty: %s - stroke %d next"), *O.Label, Strokes + 1);
	HudView.UpdateHudInfo();
	if (!Turns.TeamHitting() && Strokes >= MaxStrokes()) return HoleOut(true, TEXT("Maximum strokes reached: picked up"));
	PhaseTimer = 0.4;
}

// Out of bounds: where it last was in play along its flight, a metre or so back toward where it was
// hit and on playable ground (the Rules' local rule E-5 drops within two club lengths of it)
bool AOTGRound::OutDrop(otg::V3& Out) const
{
	const std::vector<otg::PathPoint>& Pts = Res.points;
	for (int32 i = int32(Pts.size()) - 1; i >= 0; i--)
	{
		const otg::Surface S = Course.SurfaceAt(Pts[i].x, Pts[i].z);
		if (!Playable(S)) continue;
		const double OX = PrevBall.x - Pts[i].x, OZ = PrevBall.z - Pts[i].z, OL = FMath::Max(1e-6, FMath::Sqrt(OX * OX + OZ * OZ));
		for (double Back = 1; Back < 40; Back += 0.5)
		{
			const double X = Pts[i].x + OX / OL * Back, Z = Pts[i].z + OZ / OL * Back;
			const otg::Surface T = Course.SurfaceAt(X, Z);
			if (Playable(T) && T != otg::Surface::Path) { Out = OnGround(X, Z); return true; }
		}
		return false;
	}
	return false;
}

void AOTGRound::NextShot()
{
	// (practice, the same spot every shot: back there)
	if (bPractice && otg::prefs::PracticeSameSpot()) { PracticeAgain(); return; }
	if (Penalty.bOn) { Penalty.bOn = false; if (Hud) Hud->HideChoice(); }
	Phase = EPhase::Ready;
	SetPuttCircleIn(0);   // (lit by the last shot: white dashes again)
	if (OnGreen()) ClearTracer();
	ResetAim(true);
	Camera.AddressView(false);
	HudView.UpdateHudInfo();
	TellLaunchMonitor(true);
	if (PendingShot)
	{
		// Preserve a monitor reading queued during the preceding flight.
		while (Ghost.Waiting()) Ghost.Finish();
		const FOTGShot S = *PendingShot;
		PendingShot.Reset();
		OnShot(S);
	}
	else { SayDrop(); CaddieTalk.ShotReady(); }   // (its thoughts on this one, if wanted unasked)
}

// The nearest point off the cart path (searching outward), not closer to the hole
bool AOTGRound::PathRelief(const otg::V3& B, otg::V3& Out) const
{
	const otg::V3 P = Pin();
	const double D0 = Dist(B, P);
	for (double R = 0.5; R <= 8; R += 0.25)
	{
		bool bFound = false;
		double BX = 0, BZ = 0, BD = 0;
		for (int32 K = 0; K < 24; K++)
		{
			const double A = K / 24.0 * UE_DOUBLE_TWO_PI, X = B.x + FMath::Cos(A) * R, Z = B.z + FMath::Sin(A) * R;
			const otg::Surface S = Course.SurfaceAt(X, Z);
			if (!Playable(S) || S == otg::Surface::Path) continue;
			const double DD = FMath::Sqrt((X - P.x) * (X - P.x) + (Z - P.z) * (Z - P.z));
			if (DD < D0 - 0.01) continue;
			if (!bFound || DD < BD) { bFound = true; BX = X; BZ = Z; BD = DD; }
		}
		if (bFound)
		{
			// a little further, clear of the edge
			const double EX = BX + (BX - B.x) / R * 0.3, EZ = BZ + (BZ - B.z) / R * 0.3;
			const bool bOk = Course.SurfaceAt(EX, EZ) != otg::Surface::Path;
			Out = OnGround(bOk ? EX : BX, bOk ? EZ : BZ);
			return true;
		}
	}
	return false;
}

// The drop zone of the water it went in (the export's), or where it last crossed into the water,
// moved back toward where it was hit until clear of it
bool AOTGRound::WaterDrop(otg::V3& Out) const
{
	const FOTGDropZone* Best = nullptr;
	double BestD = 1e18;
	for (const FOTGDropZone& Z : Data->DropZones)
	{
		const bool bIn = Z.bHasBox && Res.rest.x >= Z.Box.X - 5 && Res.rest.x <= Z.Box.Z + 5 && Res.rest.z >= Z.Box.Y - 5 && Res.rest.z <= Z.Box.W + 5;
		const double D = FMath::Square(Z.Position.X - Res.rest.x) + FMath::Square(Z.Position.Z - Res.rest.z);
		if ((bIn ? D - 1e12 : D) < BestD) { BestD = bIn ? D - 1e12 : D; Best = &Z; }
	}
	if (Best && (Best->bHasBox ? BestD < 0 : BestD < 200 * 200))
	{
		Out = OnGround(Best->Position.X, Best->Position.Z);
		return true;
	}
	const std::vector<otg::PathPoint>& Pts = Res.points;
	for (int32 i = int32(Pts.size()) - 1; i >= 0; i--)
	{
		if (!Playable(Course.SurfaceAt(Pts[i].x, Pts[i].z))) continue;
		const double OX = PrevBall.x - Pts[i].x, OZ = PrevBall.z - Pts[i].z, OL = FMath::Max(1e-6, FMath::Sqrt(OX * OX + OZ * OZ));
		for (double Back = 2; Back < 40; Back += 1)
		{
			const double X = Pts[i].x + OX / OL * Back, Z = Pts[i].z + OZ / OL * Back;
			if (Playable(Course.SurfaceAt(X, Z))) { Out = OnGround(X, Z); return true; }
		}
		Out = OnGround(Pts[i].x, Pts[i].z);
		return true;
	}
	Out = PrevBall;
	return false;
}

// Into the water, the Rules' other way: back on the line from the hole through where it crossed into the water,
// the nearest good spot that isn't just the first drop (By) again. False: none within 80 m
bool AOTGRound::LineDrop(const otg::V3& By, otg::V3& Out) const
{
	const std::vector<otg::PathPoint>& Pts = Res.points;
	const otg::V3 P = Pin();
	for (int32 i = int32(Pts.size()) - 1; i >= 0; i--)
	{
		if (!Playable(Course.SurfaceAt(Pts[i].x, Pts[i].z))) continue;
		const double DX = Pts[i].x - P.x, DZ = Pts[i].z - P.z, D = FMath::Sqrt(DX * DX + DZ * DZ);
		if (D < 1) return false;
		for (double Back = 2; Back < 80; Back += 1)
		{
			const double X = Pts[i].x + DX / D * Back, Z = Pts[i].z + DZ / D * Back;
			const otg::Surface S = Course.SurfaceAt(X, Z);
			if (!Playable(S) || S == otg::Surface::Path || S == otg::Surface::Green || S == otg::Surface::Sand || !ClearOfBushes(X, Z, 0.4)) continue;
			const otg::V3 G = OnGround(X, Z);
			if (Dist(G, By) < 8 || Dist(G, PrevBall) < 8) continue;
			Out = G;
			return true;
		}
		return false;
	}
	return false;
}

void AOTGRound::HoleOut(bool bPickedUp, const FString& Note)
{
	const FOTGHole& H = Hole();
	PendingShot.Reset();
	bAutoPuttDue = false;
	const int32 Total = bPickedUp ? MaxStrokes() : Strokes;
	// (practice: nothing scored - a word on it, then back to the spot for another go)
	if (bPractice)
	{
		const FString T = bPickedUp ? FString(TEXT("Picked up")) : Strokes == 1 ? FString(TEXT("In with one!")) : FString::Printf(TEXT("Holed in %d"), Strokes);
		HudView.Banner(T, PracticeSpot ? TEXT("Back to your spot") : TEXT("Back to the tee"), 2.4f);
		AimMesh->SetVisibility(false);
		Phase = EPhase::Between;
		PhaseTimer = 2.4;
		bPracticeReset = true;
		TellLaunchMonitor(false);
		return;
	}
	FOTGSide& Sd = Turns.Game->Sides[Turns.SideIdx];
	const bool bCalled = Sd.InFor > 0;   // (a scramble team's putt, called as it went in)
	Sd.InFor = 0;
	Sd.Attempts.Reset();
	Strokes = Total;
	Turns.SaveSide();
	Turns.Game->HoleOut(Sd, Total, bPickedUp);
	History.OnHoleOut(Turns.SideIdx, Total, bPickedUp);
	Sd.Ball = Pin();
	const FString ToPar = Total == H.Par ? TEXT("E") : FString::Printf(TEXT("%+d"), Total - H.Par);
	const FString Who = Turns.Game->Single() ? FString() : Sd.Name + TEXT(": ");
	if (!bPickedUp && !bCalled) Commentary.Holed(Total);   // (the score called)
	const FString Title = Who + (bPickedUp ? FString(TEXT("Picked up")) : ScoreName(Total, H.Par));
	FString Small = FString::Printf(TEXT("Hole %d: %d (%s)%s"), H.Number, Total, *ToPar, Note.IsEmpty() ? TEXT("") : *(TEXT("  ·  ") + Note));
	UE_LOG(LogOTGRound, Display, TEXT("Hole %d: %s%d (%s)"), H.Number, *Who, Total, *ToPar);
	AimMesh->SetVisibility(false);
	// (a scramble: every game holes the team out itself, but for one finished from the menu here)
	if (Online.bTeams ? bFinishingHole : Online.IsLocalSide(Turns.SideIdx)) Online.SendHoled(Total, bPickedUp, bFinishingHole, Note);
	// (everyone at once online: done here, the others perhaps still playing)
	if (Online.bTogether && !Online.AllDone())
	{
		Phase = EPhase::Between;
		Online.bWaiting = true;
		HudView.Banner(Title, Small + TEXT("\nWaiting for ") + Online.WaitingFor(), 4.f);
		TellLaunchMonitor(false);
		HudView.UpdateHudInfo();
		return;
	}
	// Someone else still to finish the hole: their turn next
	const int32 Next = Online.bTogether ? -1 : Turns.Game->Next([this](const otg::V3& B) { return PinDist(B); }, Turns.SideIdx);
	if (Next >= 0)
	{
		Phase = EPhase::Between;
		Turns.NextSide = Next;
		PhaseTimer = 2.4;
		HudView.Banner(Title, Small, 2.6f);
		TellLaunchMonitor(false);
		HudView.UpdateHudInfo();
		return;
	}
	EveryoneIn(Title, Small);
}

// Everyone's finished the hole: its news, then the scorecard, then the next hole
void AOTGRound::EveryoneIn(const FString& Title, FString Small)
{
	Turns.Game->EndHole();
	Phase = EPhase::Holed;
	if (Ghost.Active() && !Ghost.Waiting()) Small += TEXT("\n") + Ghost.News();
	if (!Turns.Game->Single())
	{
		const FString News = Turns.Game->HoleNews(HoleIndex);
		if (!News.IsEmpty()) Small += TEXT("\n") + News;
		UE_LOG(LogOTGRound, Display, TEXT("%s"), *News);
	}
	HudView.Banner(Title, Small, 3.8f);
	TellLaunchMonitor(false);
	PhaseTimer = 2.6;
	bScorecardAuto = true;
	HudView.UpdateHudInfo();
}

void AOTGRound::AutoPutt()
{
	bAutoPuttDue = false;
	const otg::V3 P = Pin();
	const double D = Dist(Ball, P);
	const bool bGimme = !AutoPutting();   // (gimmes: the one putt given)
	const int32 Putts = bGimme ? 1 : AutoPuttsFrom(D);
	Strokes += Putts;
	UE_LOG(LogOTGRound, Display, TEXT("%s: %d from %.1f m"), bGimme ? TEXT("Gimme") : TEXT("Auto-putt"), Putts, D);
	// (the ball in the cup, as the score has it)
	Ball = P;
	PlaceBall(otg::V3{ P.x, P.y - 0.06, P.z });
	if (Strokes > MaxStrokes()) return HoleOut(true, TEXT("Maximum strokes reached: picked up"));
	if (bGimme) return HoleOut(false, FString::Printf(TEXT("Gimme from %s"), *Putt(D)));
	HoleOut(false, FString::Printf(TEXT("Auto-putt: %d putt%s from %s"), Putts, Putts > 1 ? TEXT("s") : TEXT(""), *Putt(D)));
}

// Auto-putt's circles or the gimme's round the hole: short white dashes painted on the green, over its slopes
void AOTGRound::ShowPuttCircle()
{
	if (!PuttCircle || !PuttCircle2) return;
	for (UInstancedStaticMeshComponent* Circle : { PuttCircle.Get(), PuttCircle2.Get() })
	{
		Circle->ClearInstances();
		const bool bShow = Circle == PuttCircle ? PuttCircleOn() : TwoPuttCircles();
		Circle->SetVisibility(bShow);
		if (!bShow) continue;
		// (one that glows: a colour lit by the sun alone was hard to tell from the grass on a projector)
		if (!Circle->GetMaterial(0) || !Circle->GetMaterial(0)->IsA<UMaterialInstanceDynamic>())
		{
			UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/OpenTeeGolf/Game/Runtime/M_ModModel.M_ModModel"));
			if (!Base) Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
			if (Base)
			{
				UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Base, this);
				M->SetVectorParameterValue(TEXT("BaseTint"), FLinearColor::Black);
				Circle->SetMaterial(0, M);
			}
		}
	}
	SetPuttCircleIn(0);
}

// A circle on the green: thin white dashes - or, with the ball inside it, one thick band all the way round
void AOTGRound::LayPuttCircle(UInstancedStaticMeshComponent* Circle, double R, bool bLit)
{
	Circle->ClearInstances();
	const otg::V3 P = Pin();
	const int32 N = FMath::Clamp(FMath::RoundToInt32(UE_DOUBLE_TWO_PI * R / 0.18), 24, 400);
	const double Long = bLit ? UE_DOUBLE_TWO_PI * R / N * 1.12 : 0.12, Wide = bLit ? 0.17 : 0.06;
	TArray<FTransform> Xfs;
	for (int32 i = 0; i < N; i++)
	{
		const double A = i * UE_DOUBLE_TWO_PI / N;
		const otg::V3 G = OnGround(P.x + FMath::Cos(A) * R, P.z + FMath::Sin(A) * R);
		const FVector At = World(G) + FVector(0, 0, 0.4);
		// (each dash along the circle: its direction there, from this point to the next)
		const otg::V3 G2 = OnGround(P.x + FMath::Cos(A + 0.01) * R, P.z + FMath::Sin(A + 0.01) * R);
		const FVector Along = (World(G2) - World(G)).GetSafeNormal();
		Xfs.Add(FTransform(Along.Rotation(), At, FVector(Long, Wide, bLit ? 0.012 : 0.006)));   // (the cube's a metre)
	}
	Circle->AddInstances(Xfs, false, true);
}

// Putt auto-aim: the heading that rolls the ball over the middle of the cup at a good pace - one that
// would finish about 45 cm past it - on this green's slopes and speed. The putt's flown by the game's own
// physics (no pin, so it rolls on by), then turned by how far it passed the hole to one side and paced by
// how far it ran, until it passes within a few millimetres (a handful of tries, each well under a ms)
bool AOTGRound::PuttAutoAim(double& OutHeading) const
{
	const otg::V3 P = Pin();
	const double D = Dist(Ball, P);
	if (!Data || D < 0.3) return false;
	const double Want = D + 0.45;
	otg::ShotOptions O;
	O.altitudeM = Data->AltitudeM;
	HoleWind(O.windMps, O.windFromDeg);
	O.tempC = Weather.TempC;
	O.humidity = Weather.Humidity;
	O.pressureHpa = Weather.PressureHpa;
	O.wet = Weather.PlayWet();
	O.rainMm = Weather.RainMm;
	O.stimp = Stimp();
	O.random = []() { return 0.5; };
	otg::Shot S;
	S.vla = 1.5;
	const double ToPin = HeadingTo(Ball, P.x, P.z);
	double H = ToPin;
	double Mps = otg::PuttLaunchSpeed(Want, O.stimp);
	double Best = 1e9, BestH = H;
	const double T0 = FPlatformTime::Seconds();
	int32 Tries = 0;
	for (; Tries < 12; Tries++)
	{
		S.speedMph = Mps * 2.23694;
		O.heading = H;
		const otg::ShotResult R = otg::SimulateShot(Course, Ball, S, O);
		if (R.points.empty()) break;
		// (the nearest the roll came to the hole: along each step, not just at its ends)
		double Near = 1e18, NX = R.points[0].x, NZ = R.points[0].z;
		for (size_t i = 0; i + 1 < R.points.size(); i++)
		{
			const otg::PathPoint& A = R.points[i];
			const otg::PathPoint& B = R.points[i + 1];
			const double Ex = B.x - A.x, Ez = B.z - A.z, L2 = Ex * Ex + Ez * Ez;
			const double T = L2 > 1e-12 ? FMath::Clamp(((P.x - A.x) * Ex + (P.z - A.z) * Ez) / L2, 0.0, 1.0) : 0.0;
			const double X = A.x + Ex * T, Z = A.z + Ez * T;
			const double Dd = (X - P.x) * (X - P.x) + (Z - P.z) * (Z - P.z);
			if (Dd < Near) { Near = Dd; NX = X; NZ = Z; }
		}
		Near = FMath::Sqrt(Near);
		const double Rolled = Dist(Ball, R.rest);
		if (Near < Best) { Best = Near; BestH = H; }
		if (Near < 0.005 && FMath::Abs(Rolled - Want) < 0.15) break;
		// (turned by the angle it missed by, seen from the ball; paced by the distance it ran - a roll's length
		// goes roughly with the square of its speed)
		if (FMath::Square(NX - Ball.x) + FMath::Square(NZ - Ball.z) > 1e-6)
			H += FMath::Clamp(FMath::UnwindRadians(ToPin - HeadingTo(Ball, NX, NZ)), -0.35, 0.35);
		if (Rolled > 0.05) Mps *= FMath::Clamp(FMath::Sqrt(Want / Rolled), 0.7, 1.4);
	}
	// (the check, in the log: that putt struck as read, with the pin in - holed?)
	otg::ShotOptions Q = O;
	Q.heading = BestH;
	Q.hasPin = true;
	Q.pin = P;
	S.speedMph = Mps * 2.23694;
	const std::string Check = otg::SimulateShot(Course, Ball, S, Q).result;
	UE_LOG(LogOTGRound, Display, TEXT("Putt auto-aim: %.1f m, %.1f deg %s of the hole, passes %.1f cm from it (%d tries, %.1f ms) - struck so: %s"),
		D, FMath::Abs(FMath::RadiansToDegrees(FMath::UnwindRadians(BestH - ToPin))), BestH >= ToPin ? TEXT("right") : TEXT("left"),
		Best * 100, Tries + 1, (FPlatformTime::Seconds() - T0) * 1000, UTF8_TO_TCHAR(Check.c_str()));
	// (nothing close - a putt off the green's edge, say: straight at the hole)
	if (Best > 0.25) return false;
	OutHeading = BestH;
	return true;
}

// Where a putt's aimed: short cyan dashes along the green from in front of the ball out to the aim spot
// (the stick stands there) - shown on every putt, aimed by hand or by Settings > Putt auto-aim
void AOTGRound::ShowPuttAimLine()
{
	if (!PuttAimLine) return;
	PuttAimLine->ClearInstances();
	const double Len = AimDist;
	const double Step = 0.3, Start = 0.35;
	const double Sx = FMath::Sin(Heading), Sz = FMath::Cos(Heading);
	const int32 N = FMath::Clamp(FMath::FloorToInt32((Len - Start) / Step) + 1, 0, 200);
	TArray<FTransform> Xfs;
	for (int32 i = 0; i < N; i++)
	{
		const double At = Start + i * Step;
		const otg::V3 G = OnGround(Ball.x + Sx * At, Ball.z + Sz * At);
		const otg::V3 G2 = OnGround(Ball.x + Sx * (At + 0.05), Ball.z + Sz * (At + 0.05));
		const FVector Along = (World(G2) - World(G)).GetSafeNormal();
		Xfs.Add(FTransform(Along.Rotation(), World(G) + FVector(0, 0, 1.3), FVector(0.12, 0.012, 0.006)));   // (the cube's a metre: 12 cm by 1.2 cm; over the slope grid's lines)
	}
	if (Xfs.Num()) PuttAimLine->AddInstances(Xfs, false, true);
	PuttAimLine->SetVisibility(Xfs.Num() > 0);
}

// The circle with the ball inside it (as it rolls, and stopped: a one-putt), or not: from thin white dashes to a
// thick, glowing pink band that flashes as the ball comes in. Pink is the furthest from the grass's own color:
// green on green was easy to miss, most of all on a projector. The second circle lights up orange, and only while
// the ball's between the two: the one that's lit is the one that counts
void AOTGRound::SetPuttCircleIn(int32 In)
{
	if (!PuttCircle || !PuttCircle2) return;
	if (In && In != PuttCircleIn) PuttCircleInAt = FPlatformTime::Seconds();
	const int32 Was = PuttCircleIn;
	PuttCircleIn = In;
	if (PuttCircleOn() && ((In == 1) != (Was == 1) || !PuttCircle->GetInstanceCount())) LayPuttCircle(PuttCircle, PuttCircleRadiusM(), In == 1);
	if (TwoPuttCircles() && ((In == 2) != (Was == 2) || !PuttCircle2->GetInstanceCount())) LayPuttCircle(PuttCircle2, AutoPutt2RadiusM(), In == 2);
	PulsePuttCircle();
}

void AOTGRound::PulsePuttCircle()
{
	// (three quick flashes, then steady)
	const double T = FPlatformTime::Seconds() - PuttCircleInAt;
	const float Flash = T < 1.2 ? float(0.5 - 0.5 * FMath::Cos(T / 0.4 * UE_DOUBLE_TWO_PI)) : 0.f;
	for (int32 I = 1; I <= 2; I++)
	{
		const UInstancedStaticMeshComponent* Circle = I == 1 ? PuttCircle : PuttCircle2;
		UMaterialInstanceDynamic* M = Circle ? Cast<UMaterialInstanceDynamic>(Circle->GetMaterial(0)) : nullptr;
		if (!M) continue;
		const bool bLit = PuttCircleIn == I;
		const FLinearColor Lit = I == 1 ? FLinearColor(1.f, 0.f, 0.42f) : FLinearColor(1.f, 0.2f, 0.f);
		const FLinearColor C = bLit ? FMath::Lerp(Lit, FLinearColor(1.f, 1.f, 1.f), Flash) : FLinearColor(0.8f, 0.8f, 0.8f);
		// (white can glow brightly; the colors would wash out)
		M->SetVectorParameterValue(TEXT("Glow"), C * (bLit ? FMath::Lerp(CVarPuttCircleGlow.GetValueOnGameThread(), 3.f, Flash) : 3.f));
		M->SetVectorParameterValue(TEXT("Color"), C);   // (the plain material, if that's what there is)
	}
}

void AOTGRound::NextHole()
{
	HudView.ShowScorecard(false);
	// (the next hole in the round not yet started - from this one on, then round from the first: a
	// hole skipped stays skipped, and after going back to one the round carries on where it was)
	for (int32 k = 1; k < LastHole - FirstHole + 1; k++)
	{
		const int32 I = FirstHole + (HoleIndex - FirstHole + k) % FMath::Max(1, LastHole - FirstHole);
		if (I >= FirstHole && I < LastHole && !HolesStarted.Contains(I)) return StartHole(I);
	}
	Phase = EPhase::Done;
	Turns.RecordRound();
	History.OnRoundDone();
	Keep.OnRoundDone();
	HudView.ShowScorecard(true);
	TellLaunchMonitor(false);
	UE_LOG(LogOTGRound, Display, TEXT("Round complete"));
	if (!Online.bOn && !bMini && !Ghost.Active() && History.Rec.Shots.Num() && otg::prefs::CameraGet(TEXT("Coverage")) == TEXT("full"))
		WatchHighlights();
}
