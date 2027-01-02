// The round's keys (see OTGRound.h; AOTGPlayerController sends them): aiming, the club, the test shot,
// continuing, clicks on the course, the test panels, the scorecard, a mulligan; and the testing aids.

#include "Round/OTGRound.h"
#include "App/OTGPrefs.h"
#include "App/OTGKeys.h"
#include "World/OTGRuntimeCourse.h"
#include "App/OTGHelperSubsystem.h"
#include "Round/OTGMiniGolf.h"
#include "Round/OTGClubs.h"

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

// ------------------------------------------------------------------ the keys

void AOTGRound::AimBy(double Degrees)
{
	if (Penalty.bOn && !Penalty.bTeam && Phase == EPhase::Resting) { StepPenalty(Degrees > 0 ? 1 : -1); return; }
	if (Phase != EPhase::Ready || Replay.bWatch) return;
	Heading += FMath::DegreesToRadians(Degrees);
	bAimPicked = true;
	Caddie.AimOff();
	ShowAim();
	Camera.AddressView(false);
}

void AOTGRound::ChangeClub(int32 Step)
{
	if (Calib.Counting()) return Calib.Step(Step);
	if (bRange && Phase == EPhase::Resting) RangeMode.NewBall();   // (the range: a new ball for the new club)
	if (Phase != EPhase::Ready || IsMovingOnTee()) return;   // (its keys move the ball: the controller's tick)
	if (bMini) { HudView.Toast(TEXT("Putt-putt: putter only"), 1.2f); return; }
	// (through the clubs the player carries, longer or shorter; the one in hand may not be one of them - a
	// drill's, kept from before the bag was changed. No putter on the range)
	const TArray<FString> Have = Bag();
	int32 I = ClubIndex(Club);
	for (int32 k = FMath::Abs(Step); k > 0; k--)
	{
		int32 J = I;
		do J -= FMath::Sign(Step); while (Clubs.IsValidIndex(J) && (!Have.Contains(Clubs[J].Code) || (bRange && Clubs[J].CarryYd <= 0)));
		if (!Clubs.IsValidIndex(J)) break;
		I = J;
	}
	bClubPicked = true;
	SetClub(Clubs[I].Code);
	HudView.Toast(Clubs[I].Name, 1.2f);
	// (auto-aim: aimed for this club instead - from an aim the player had moved too, as that was for the other one)
	if (!bRange && !OnGreen() && otg::prefs::CaddieAim())
	{
		bAimPicked = false;
		CaddieAim();
		ShowAim();
		Camera.AddressView(false);
	}
	if (bRange)
	{
		if (!RangeMode.Game) AimDist = RangeMode.ClubCarryM();   // (target practice: still at the target)
		ShowAim();
		RangeMode.UpdateRange();
	}
}

void AOTGRound::TestShot()
{
	if (IsDriving()) return;
	// A strike as a launch monitor would send it: the club's typical one, or for a wedge (or a putt)
	// one sized to the distance, a little off line (only on the player's turn: it's made for their
	// club and distance)
	if (Replay.bWatch) return;
	if (FString Why; Replay.BlocksShots(&Why)) { HudView.Toast(Why, 2.f); return; }
	Replay.Stop();   // (a replay playing: put away for the shot)
	if (bRange && Phase == EPhase::Resting && !bPaused) RangeMode.NewBall();   // (the range: a new ball, and hit it)
	if (Phase != EPhase::Ready || bPaused || Ghost.Waiting() || !Online.MayHit())
	{
		HudView.Toast(TEXT("Test shot: wait for your turn"), 1.5f);
		return;
	}
	const FClub& C = Clubs[ClubIndex(Club)];
	FOTGBallData B;
	if (Club == TEXT("PT"))
	{
		const double Mps = PuttMps(0);
		B.Speed = Mps * 2.23694 * FMath::FRandRange(0.97, 1.05);
		B.VLA = 1.5;
		B.HLA = FMath::FRandRange(-1.0, 1.0);
		B.TotalSpin = 0;
		B.SpinAxis = 0;
	}
	else
	{
		const double Scale = ClubIndex(Club) >= ClubIndex(TEXT("PW")) ? FMath::Sqrt(SwingTarget()) : 1.0;
		double Mph = C.Mph * Scale, Vla = C.Vla, Spin = otg::clubs::PartSpin(C.Spin, Scale);
		otg::clubs::AtBallPos(BallPos, Mph, Vla, Spin);
		B.Speed = Mph * FMath::FRandRange(0.98, 1.02);
		B.VLA = Vla * FMath::FRandRange(0.95, 1.05);
		B.HLA = FMath::FRandRange(-2.5, 2.5);
		B.TotalSpin = Spin * FMath::FRandRange(0.9, 1.1);
		B.SpinAxis = FMath::FRandRange(-8.0, 8.0);
	}
	OnShot(OTGToShot(B, TEXT("test"), TEXT("test shot")));
}

// ------------------------------------------------------------------ the swing meter (see OTGRound.h)

namespace
{
	constexpr double SwingRise = 1.0 / 1.3;    // (the bar's speed going up: full in 1.3 s)
	constexpr double SwingFall = 1.0 / 1.15;   // (... and the marker's coming back)
	constexpr double SwingOver = 1.1, SwingPast = -0.15;
	constexpr double SwingPuttFull = 0.6;      // (a putt: the pace it needs is 60% of the bar)
}

bool AOTGRound::MaySwing(bool bSay)
{
	if (IsDriving()) return false;
	// (as a test shot: only on the player's own turn, with nothing else on the screen)
	if (Replay.bWatch) return false;
	if (FString Why; Replay.BlocksShots(&Why)) { if (bSay) HudView.Toast(Why, 2.f); return false; }
	if ((Phase == EPhase::Ready || (bRange && Phase == EPhase::Resting)) && !bPaused && !Ghost.Waiting() && Online.MayHit()) return true;
	if (bSay) HudView.Toast(TEXT("Swing: wait for your turn"), 1.5f);
	return false;
}

double AOTGRound::SwingTarget() const
{
	if (Club == TEXT("PT")) return SwingPuttFull;
	const FClub& C = Clubs[ClubIndex(Club)];
	if ((bRange && !RangeMode.Game) || C.CarryYd <= 0) return 1.0;
	// (worked out again only when something it's from changes: the meter asks every frame)
	const double Yd = (bRange ? AimDist : DistToPin()) * M_TO_YD, Wet = Weather.PlayWet(), Green = Stimp(), Boost = BoostFactor();
	static FString Was;
	static double Need = 1;
	if (const FString Now = FString::Printf(TEXT("%s %d %.1f %.2f %.1f %.3f"), *Club, BallPos, Yd, Wet, Green, Boost); Now != Was)
	{
		Was = Now;
		Need = otg::clubs::PowerFor(C, BallPos, Yd, Boost, Wet, Green);
	}
	return Need < 0.98 ? Need : 1.0;
}

void AOTGRound::StepBallPos(int32 Step)
{
	if (bRange && Phase == EPhase::Resting) RangeMode.NewBall();
	if (Phase != EPhase::Ready || IsDriving() || Replay.bWatch || IsMovingOnTee() || Stick.bOn || Swing.Stage == 1 || Swing.Stage == 2) return;
	if (Club == TEXT("PT")) { HudView.Toast(TEXT("Ball in your stance: not for putts"), 1.5f); return; }
	constexpr int32 Most = otg::clubs::BallPosMost, Places = 2 * Most + 1;
	BallPos = (BallPos + Step + Most + Places) % Places - Most;
	HudView.UpdateHudInfo();
	HudView.Toast(BallPos == 0 ? FString(TEXT("Ball in its usual place")) : FString::Printf(TEXT("Ball %s: %s"), otg::clubs::BallPosName(BallPos),
		BallPos < 0 ? TEXT("lower, with more run") : TEXT("higher and softer, and shorter")), 2.f);
}

void AOTGRound::SwingKey()
{
	if (Stick.bOn) return;
	if (Swing.Stage == 0)
	{
		if (!MaySwing(true)) return;
		Replay.Stop();
		if (bRange && Phase == EPhase::Resting) RangeMode.NewBall();
		if (Phase != EPhase::Ready) return;
		Swing = FSwingMeter();
		Swing.Stage = 3;
		Swing.Target = SwingTarget();
		return;
	}
	if (Swing.Stage == 3) { Swing.Stage = 1; return; }   // (seen: the bar starts)
	if (Swing.Stage == 1)
	{
		if (Swing.Marker < FMath::Min(0.05, Swing.Target * 0.5)) return;   // (a double press: not a swing yet)
		Swing.Power = Swing.Marker;
		Swing.Stage = 2;
		return;
	}
	// the strike: how far from the line the marker was (a tenth of the bar off: a full miss)
	const double P = Swing.Power;
	const double Miss = FMath::Abs(Swing.Marker) <= 0.02 ? 0.0 : FMath::Clamp(Swing.Marker / 0.1, -1.5, 1.5);
	Swing.Stage = 0;
	if (Hud) Hud->SetSwingMeter(false, 0, -1, -1, 2, FString());
	StrikeSwing(P, Miss, 1.0, TEXT("swing meter"));
}

void AOTGRound::StrikeSwing(double P, double Miss, double Kept, const TCHAR* Source)
{
	if (Phase != EPhase::Ready || bPaused || Ghost.Waiting() || !Online.MayHit()) return;
	if (P > 1) Miss *= 1 + (P - 1) * 10;   // (an overswing: twice as wild at the top)
	FOTGBallData B;
	if (Club == TEXT("PT"))
	{
		B.Speed = PuttMps(0.4) * 2.23694 * P / SwingPuttFull * Kept;
		B.VLA = 1.5;
		B.HLA = Miss * 2.0 + FMath::FRandRange(-0.15, 0.15);
		B.TotalSpin = 0;
		B.SpinAxis = 0;
	}
	else
	{
		const FClub& C = Clubs[ClubIndex(Club)];
		const double Scale = P > 1 ? 1 + (P - 1) * 0.4 : FMath::Sqrt(FMath::Max(otg::clubs::LeastPower, P));
		double Mph = C.Mph * Scale, Vla = C.Vla, Spin = otg::clubs::PartSpin(C.Spin, Scale);
		otg::clubs::AtBallPos(BallPos, Mph, Vla, Spin);
		B.Speed = Mph * Kept * FMath::FRandRange(0.99, 1.01);
		B.VLA = Vla * FMath::FRandRange(0.97, 1.03);
		B.HLA = Miss * 5.0 + FMath::FRandRange(-0.6, 0.6);
		B.TotalSpin = Spin * FMath::FRandRange(0.95, 1.05);
		B.SpinAxis = Miss * 12.0 + FMath::FRandRange(-1.5, 1.5);
	}
	UE_LOG(LogOTGRound, Display, TEXT("%s: power %.2f, off the line %.2f - %.1f mph, launch %.1f, start %.1f, axis %.1f"), Source, P, Miss, B.Speed.Get(0), B.VLA.Get(0), B.HLA.Get(0), B.SpinAxis.Get(0));
	OnShot(OTGToShot(B, TEXT("test"), Source));
}

void AOTGRound::TickSwing(float Dt)
{
	// (testing, -swingtest: a swing played by itself once the round's ready - the power set at 90%, the
	// strike on the line - with Saved/Screenshots/swing_power, swing_strike and swing_flight, then the game closed)
	static const bool bSwingTest = FParse::Param(FCommandLine::Get(), TEXT("swingtest"));
	if (bSwingTest && Data && !bHeld)
	{
		static int32 Step = 0;
		static double At = -1;
		auto Shot = [this](const TCHAR* Name) { if (GEngine) GEngine->Exec(GetWorld(), *FString::Printf(TEXT("OTG.Shot swing_%s"), Name)); };
		if (Step == 0 && Phase == EPhase::Ready && RoundTime > 8 && !Flyover.bOn) { SwingKey(); SwingKey(); if (Swing.Stage == 1) Step = 1; }
		else if (Step == 1 && Swing.Stage == 1 && Swing.Marker >= 0.5 && At < 0) { Shot(TEXT("power")); At = RoundTime; }
		else if (Step == 1 && Swing.Stage == 1 && Swing.Marker >= 0.9) { SwingKey(); Step = 2; At = -1; }
		else if (Step == 2 && Swing.Stage == 2 && Swing.Marker <= 0.45 && At < 0) { Shot(TEXT("strike")); At = RoundTime; }
		else if (Step == 2 && Swing.Stage == 2 && Swing.Marker <= 0.01) { SwingKey(); Step = 3; At = RoundTime; }
		else if (Step == 2 && Swing.Stage == 0) { Step = 3; At = RoundTime; }   // (the picture's hitch carried the marker past the line: struck late)
		else if (Step == 3 && RoundTime > At + 3) { Shot(TEXT("flight")); Step = 4; At = RoundTime; }
		else if (Step == 4 && RoundTime > At + 2) { Step = 5; FPlatformMisc::RequestExit(false, TEXT("swingtest")); }
	}
	if (Swing.Stage == 0) return;
	Dt = FMath::Min(Dt, 0.05f);   // (a hitch doesn't carry the marker past where it could be pressed)
	// (the turn gone, the menu up, a replay begun: the swing dropped)
	if (Phase != EPhase::Ready || bPaused || Replay.bOn)
	{
		Swing.Stage = 0;
		if (Hud) Hud->SetSwingMeter(false, 0, -1, -1, 2, FString());
		return;
	}
	if (Stick.bOn) return;   // (the stick swinging from the open meter: the bar is its own)
	if (Swing.Stage == 3)
	{
		Swing.Target = SwingTarget();   // (the aim or the club changed meanwhile)
		const FString Again = otg::keys::PadInUse() ? otg::keys::KeyName(otg::keys::Pad(TEXT("swing"))) : otg::keys::Names(TEXT("swing"));
		if (Hud) Hud->SetSwingMeter(true, 0, -1, float(Swing.Target), 1, otg::keys::PadInUse()
			? FString::Printf(TEXT("The gold tick is the power this shot needs. Pull the right stick back to swing, or press %s to start the bar"), *Again)
			: FString::Printf(TEXT("The gold tick is the power this shot needs. Press %s to start the bar"), *Again));
		return;
	}
	if (Swing.Stage == 1)
	{
		Swing.Marker += (Swing.bRising ? SwingRise * SwingPace(Swing.Target, Swing.Marker) : -SwingRise) * Dt;
		if (Swing.Marker >= SwingOver) { Swing.Marker = SwingOver; Swing.bRising = false; }
		if (Swing.Marker <= 0 && !Swing.bRising)
		{
			Swing.Stage = 0;   // (never set: no shot)
			if (Hud) Hud->SetSwingMeter(false, 0, -1, -1, 2, FString());
			return;
		}
	}
	else
	{
		Swing.Marker -= SwingFall * SwingPace(Swing.Power, 0) * Dt;   // (a short swing comes back as slowly as it went)
		if (Swing.Marker <= SwingPast) { Swing.Marker = SwingPast; SwingKey(); return; }   // (never struck: as late as it gets)
	}
	if (Hud) Hud->SetSwingMeter(true, float(Swing.Marker), float(Swing.Power), float(Swing.Target), Swing.Stage,
		Swing.Stage == 1 ? TEXT("Press again at the power you want (the gold tick is what this shot needs)") : TEXT("Press again as the marker reaches the green line"));
}

void AOTGRound::Continue()
{
	// (a replay playing: on to where it stops - someone else's shown to everyone: theirs to say)
	if (Replay.bOn) { Replay.Skip(); return; }
	if (Ghost.Waiting()) { Ghost.Finish(); return; }
	if (Replay.IsFollowing()) return;
	if (Replay.Share == FOTGRoundReplay::EShare::Leading) { Replay.BackToRound(); return; }
	// (a replay's bar up: watching a saved shot, again; after the last shot's replay, closed)
	if (!Replay.bOn && Hud && Hud->IsReplayBarShown())
	{
		if (Replay.InQueue())   // (shots one after another: the next; past the last, back to the round - or, watching from the menu, it again)
		{
			if (Replay.QueueAt + 1 < Replay.Queue.Num()) Replay.QueueStep(1);
			else if (Replay.bWatch) Replay.Again();
			else Replay.BackToRound();
			return;
		}
		if (Replay.bWatch) { Replay.StartLast(); return; }
		Hud->HideReplayBar();
		if (Phase == EPhase::Ready) return;
	}
	if (Replay.bWatch && !Replay.bOn && Phase == EPhase::Ready) { Replay.StartLast(); return; }
	if (Flyover.bOn) { Flyover.Stop(true); return; }   // (the hole's flyover skipped: to the ball)
	if (IsMovingOnTee()) { TeeMoveKey(); return; }
	if (Phase == EPhase::Flying) AnimT = 1e9;
	else if (bRange && Phase == EPhase::Resting) RangeMode.NewBall();
	else if (bRange && Phase == EPhase::Ready && !bPaused && Calib.Reviewing()) Calib.Confirm();   // (calibrating: the club's swings kept)
	else if (Penalty.bOn && Phase == EPhase::Resting) PickPenalty(Penalty.Picked);   // (the lit choice)
	else if (Phase == EPhase::Holed) NextHole();
	else if (Phase == EPhase::Done) QuitToMenu();
}

void AOTGRound::TestHole(int32 Number)
{
	if (!Data || Online.bOn || !Data->Holes.IsValidIndex(Number - 1)) return;
	StartHole(Number - 1);
}

void AOTGRound::DropNearPin(double Yards)
{
	if (Phase != EPhase::Ready || Online.bOn) return;
	const otg::V3 P = Pin();
	const double D = FMath::Max(0.1, DistToPin()), M = FMath::Max(0.3, Yards / M_TO_YD);
	Ball = OnGround(P.x + (Ball.x - P.x) / D * M, P.z + (Ball.z - P.z) / D * M);
	Lie = Course.SurfaceAt(Ball.x, Ball.z);
	if (!Playable(Lie)) Lie = otg::Surface::Rough;
	ClearTracer();
	PlaceBall(Ball);
	ResetAim(true);
	Camera.AddressView(true);
	HudView.UpdateHudInfo();
	HudView.Toast(FString::Printf(TEXT("(testing) dropped %s from the pin, %s"), *Len(M), *SurfaceDisplay(Lie).ToLower()));
}

void AOTGRound::PlugTest(double Deep)
{
	if (Phase != EPhase::Ready || Online.bOn) return;
	// (the sand nearest the pin, 1.5 m or more in from its edge)
	const otg::V3 P = Pin();
	auto Sand = [this](double X, double Z) { return Course.SurfaceAt(X, Z) == otg::Surface::Sand; };
	for (double R = 5; R < 250; R += 1)
		for (int32 K = 0; K < 72; K++)
		{
			const double A = K * PI / 36, X = P.x + FMath::Sin(A) * R, Z = P.z + FMath::Cos(A) * R;
			if (!Sand(X, Z) || !Sand(X + 1.5, Z) || !Sand(X - 1.5, Z) || !Sand(X, Z + 1.5) || !Sand(X, Z - 1.5)) continue;
			Ball = OnGround(X, Z);
			Lie = otg::Surface::Sand;
			Plugged(Ball, Deep);
			ClearTracer();
			PlaceBall(Ball);
			ResetAim(true);
			Camera.AddressView(true);
			HudView.UpdateHudInfo();
			UE_LOG(LogOTGRound, Display, TEXT("(testing) in the sand %.0f m from the pin: %s"), R, *LieDisplay(Lie, PlugNow()));
			return;
		}
	UE_LOG(LogOTGRound, Display, TEXT("(testing) no sand near this pin"));
}

void AOTGRound::PlugShotTest()
{
	if (Phase != EPhase::Ready || Online.bOn) return;
	// (wedge to driver over the whole fan, still air: the one that goes deepest)
	otg::ShotOptions O;
	O.altitudeM = Data->AltitudeM;
	O.tempC = Weather.TempC; O.humidity = Weather.Humidity; O.pressureHpa = Weather.PressureHpa; O.wet = Weather.PlayWet(); O.rainMm = Weather.RainMm;
	O.trees = &Trees;
	O.collider = &Collider;
	const otg::LieEffect Fx = otg::LieEffectFor(Lie, LieVla(ClubIndex(Club)), PlugNow());
	FOTGShot Best;
	double Deep = 0, At = Heading;
	for (const TCHAR* Code : { TEXT("PW"), TEXT("I7"), TEXT("DR") })
		for (int32 L = 0; L < 10; L++)
			for (int32 A = -45; A <= 45; A++)
			{
				const FClub& C = Clubs[ClubIndex(Code)];
				otg::Shot S;
				S.speedMph = C.Mph * (0.6 + 0.05 * L); S.vla = C.Vla; S.backSpin = C.Spin;
				O.heading = Heading + A * PI / 180;
				otg::Shot Played = S;
				Played.speedMph *= Fx.speed; Played.backSpin *= Fx.spin;
				const otg::ShotResult R = otg::SimulateShot(Course, Ball, Played, O);
				if (R.plug <= Deep) continue;
				Deep = R.plug; At = O.heading;
				Best.SpeedMph = S.speedMph; Best.VLA = S.vla; Best.HLA = 0; Best.BackSpin = S.backSpin; Best.SideSpin = 0;
			}
	UE_LOG(LogOTGRound, Display, TEXT("(testing) a shot into the sand: %.2f plugged expected"), Deep);
	if (Deep <= 0) return;
	Heading = At;
	OnShot(Best);
}

void AOTGRound::SurfaceTest()
{
	// Each club's typical strike, still air, fanned 60 degrees either side of the aim and in 4 lengths
	// (90-105% speed), from the ball: carry, roll on and first bounce, grouped by where each lands
	struct FRow { int32 N = 0; double Carry = 0, Roll = 0, Hop = 0, RollMax = 0; };
	const TCHAR* Codes[] = { TEXT("DR"), TEXT("H4"), TEXT("I7"), TEXT("PW") };
	const otg::Surface Order[] = { otg::Surface::Green, otg::Surface::Fringe, otg::Surface::Fairway, otg::Surface::Tee, otg::Surface::FirstCut, otg::Surface::Rough,
		otg::Surface::DeepRough, otg::Surface::Native, otg::Surface::Sand, otg::Surface::Path, otg::Surface::Water };
	otg::ShotOptions O;
	O.altitudeM = Data->AltitudeM;
	O.tempC = Weather.TempC; O.humidity = Weather.Humidity; O.pressureHpa = Weather.PressureHpa; O.wet = Weather.PlayWet(); O.rainMm = Weather.RainMm;
	O.stimp = Stimp();
	O.trees = &Trees;
	O.collider = &Collider;
	UE_LOG(LogOTGRound, Display, TEXT("SurfaceTest from %s (wet %.2f): yards, roll = rest minus landing, hop = first bounce in m"), *SurfaceDisplay(Lie), O.wet);
	for (const TCHAR* Code : Codes)
	{
		const FClub& C = Clubs[ClubIndex(Code)];
		TMap<uint8, FRow> Rows;
		for (int32 A = -40; A <= 40; A++)
			for (int32 L = 0; L < 4; L++)
			{
				otg::Shot S;
				S.speedMph = C.Mph * (0.9 + 0.05 * L); S.vla = C.Vla; S.hla = 0; S.backSpin = C.Spin; S.sideSpin = 0;
				O.heading = Heading + A * 1.5 * PI / 180;
				const otg::ShotResult R = otg::SimulateShot(Course, Ball, S, O);
				if (!R.hasCarryPoint) continue;
				const otg::Surface Landed = Course.SurfaceAt(R.carryPoint.x, R.carryPoint.z);
				double Hop = 0;
				for (const otg::PathPoint& P : R.points) if (P.t > R.carryPoint.t) Hop = FMath::Max(Hop, P.y - R.carryPoint.y);
				const double Roll = FMath::Sqrt(FMath::Square(R.rest.x - R.carryPoint.x) + FMath::Square(R.rest.z - R.carryPoint.z)) * M_TO_YD;
				FRow& Row = Rows.FindOrAdd(uint8(Landed));
				Row.N++; Row.Carry += R.carry * M_TO_YD; Row.Roll += Roll; Row.Hop = FMath::Max(Row.Hop, Hop); Row.RollMax = FMath::Max(Row.RollMax, Roll);
			}
		for (otg::Surface Su : Order)
			if (const FRow* Row = Rows.Find(uint8(Su)))
				UE_LOG(LogOTGRound, Display, TEXT("SurfaceTest %-8s landed %-10s n=%3d  carry %5.0f  roll %5.1f (max %5.1f)  hop %4.2f"), C.Name, *SurfaceDisplay(Su), Row->N,
					Row->Carry / Row->N, Row->Roll / Row->N, Row->RollMax, Row->Hop);
	}
}

void AOTGRound::CastTest(const TArray<double>& Line)
{
	auto Report = [&](const TCHAR* What, const otg::V3& From, const otg::V3& To) {
		otg::Hit H;
		const bool bHit = Collider.Cast(From, To, false, H);
		UE_LOG(LogOTGRound, Display, TEXT("CastTest %s: %s at (%.2f, %.2f, %.2f), normal (%.2f, %.2f, %.2f)"), What, bHit ? UTF8_TO_TCHAR(H.kind.c_str()) : TEXT("nothing"),
			H.point.x, H.point.y, H.point.z, H.normal.x, H.normal.y, H.normal.z);
	};
	// (OTG.Round.CastTest x z x z [height m]: along that line, course metres, that high over the ground)
	if (Line.Num() >= 4)
	{
		const double X0 = Line[0], Z0 = Line[1], X1 = Line[2], Z1 = Line[3], Up = Line.Num() > 4 ? Line[4] : 0.5;
		Report(TEXT("line"), otg::V3{ X0, Course.HeightAt(X0, Z0) + Up, Z0 }, otg::V3{ X1, Course.HeightAt(X1, Z1) + Up, Z1 });
		return;
	}
	const otg::V3 P = Pin();
	Collider.SetPin(&P);
	// at the flagstick, a metre up, from 5 m short of it
	const double D = FMath::Max(0.1, DistToPin());
	const double UX = (P.x - Ball.x) / D, UZ = (P.z - Ball.z) / D;
	Report(TEXT("flagstick"), otg::V3{ P.x - UX * 5, P.y + 1, P.z - UZ * 5 }, otg::V3{ P.x + UX, P.y + 1, P.z + UZ });
	// at the nearest trunk, a metre up
	const otg::Tree* Near = nullptr;
	double Best = 1e18;
	for (const otg::Tree& T : Trees.all) { const double DD = (T.x - Ball.x) * (T.x - Ball.x) + (T.z - Ball.z) * (T.z - Ball.z); if (DD < Best) { Best = DD; Near = &T; } }
	if (Near)
	{
		const double G = Course.HeightAt(Near->x, Near->z);
		Report(TEXT("trunk"), otg::V3{ Near->x - 5, G + 1, Near->z }, otg::V3{ Near->x + 5, G + 1, Near->z });
	}
	// at the nearest wall at the water's edge: from 3 m out over the water, level, halfway up its face; and
	// along the turf behind it, out over its top (a rolling ball's centre: 3 cm up)
	{
		const UOTGCourseData::FWaterWall* NW = nullptr;
		int32 NK = 0;
		double WB = 1e18;
		for (const UOTGCourseData::FWaterWall& W : Data->WaterWalls)
			for (int32 k = 0; k < W.Pts.Num(); k++)
			{
				const double DD = (W.Pts[k] - FVector2D(P.x, P.z)).SizeSquared();
				if (DD < WB) { WB = DD; NW = &W; NK = k; }
			}
		if (NW)
		{
			const FVector2D At = NW->Pts[NK], In = NW->In[NK];
			const double Mid = (NW->Top[NK] + NW->Bottom) / 2 + 0.2;
			Report(TEXT("wall from the water"), otg::V3{ At.X - In.X * 3, Mid, At.Y - In.Y * 3 }, otg::V3{ At.X + In.X * 1, Mid, At.Y + In.Y * 1 });
			const double Turf = Course.HeightAt(At.X + In.X * 1.5, At.Y + In.Y * 1.5) + 0.03;
			Report(TEXT("over the wall from the turf"), otg::V3{ At.X + In.X * 1.5, Turf, At.Y + In.Y * 1.5 }, otg::V3{ At.X - In.X * 1.5, Turf, At.Y - In.Y * 1.5 });
		}
		else UE_LOG(LogOTGRound, Display, TEXT("CastTest: no walls at the water's edge"));
	}
	// straight down onto the ground at the ball
	Report(TEXT("ground"), otg::V3{ Ball.x, Ball.y + 10, Ball.z }, otg::V3{ Ball.x, Ball.y - 10, Ball.z });
	UE_LOG(LogOTGRound, Display, TEXT("CastTest: ground at the ball %.3f"), Course.HeightAt(Ball.x, Ball.z));
}

// Aim at a spot (course metres): the minimap, or a click on the ground
void AOTGRound::AimAt(double X, double Z)
{
	if (bPickingSpot) { PracticeDropAt(X, Z); return; }   // (practice: the minimap clicked for where the ball goes)
	if (Phase != EPhase::Ready || bPaused || Replay.bWatch) return;
	const double D = FMath::Sqrt((X - Ball.x) * (X - Ball.x) + (Z - Ball.z) * (Z - Ball.z));
	if (D < 1) return;
	Heading = HeadingTo(Ball, X, Z);
	AimDist = D;
	bAimPicked = true;
	Caddie.AimOff();
	ShowAim();
	Camera.AddressView(false);
}

// Where a line (world space, from the camera through the cursor) first meets the ground: marched
// along in 2 m steps against the course's heights, then halved down to 5 cm
void AOTGRound::AimAlongRay(const FVector& Origin, const FVector& Dir)
{
	FVector Hit;
	if (!GroundAlongRay(Origin, Dir, Hit)) return;
	if (IsMovingOnTee())
	{
		// (on the tee: the ball there. Off it: said so, the aim left alone)
		const FVector C = Data->WorldToCourse(Hit);
		const double Sn = FMath::Sin(Heading), Cs = FMath::Cos(Heading), DX = C.X - Ball.x, DZ = C.Z - Ball.z;
		if (OnOwnTee(C.X, C.Z)) MoveOnTee(DX * Sn + DZ * Cs, DX * Cs - DZ * Sn);
		else HudView.Toast(TEXT("That's off your tee: click on the tee box, level with the markers or behind them"), 4.f);
		return;
	}
	AimAtWorld(Hit);
}

bool AOTGRound::GroundAlongRay(const FVector& Origin, const FVector& Dir, FVector& Out) const
{
	if (!Data) return false;
	auto Below = [&](const FVector& W) {
		const FVector C = Data->WorldToCourse(W);
		const double G = Course.HeightAt(C.X, C.Z);
		return FMath::IsFinite(G) && C.Y <= G;
	};
	const FVector D = Dir.GetSafeNormal();
	double A = 0, B = -1;
	for (double T = 200; T < 400000; T += 200)
	{
		if (Below(Origin + D * T)) { B = T; break; }
		A = T;
	}
	if (B < 0) return false;
	for (int32 k = 0; k < 14; k++)
	{
		const double M = (A + B) / 2;
		(Below(Origin + D * M) ? B : A) = M;
	}
	Out = Origin + D * B;
	return true;
}

void AOTGRound::AimAtWorld(const FVector& W)
{
	const FVector C = Data->WorldToCourse(W);
	AimAt(C.X, C.Z);
}

void AOTGRound::TogglePerf()
{
	if (Hud) Hud->ShowPerf(!Hud->IsPerfShown());
}

FVector AOTGRound::PinWorld() const
{
	return World(Pin());
}

void FOTGRoundCamera::FreeLookAt(const FVector& Target, double Dist, double Height, double YawDeg)
{
	if (!bFreeView) ToggleFreeView();
	const double Y = FMath::DegreesToRadians(YawDeg);
	FreePos = Target - FVector(FMath::Cos(Y), FMath::Sin(Y), 0) * Dist + FVector(0, 0, Height);
	if (const AOTGRuntimeCourse* RC = CourseOf(Round->GetWorld()))
		FreePos.Z = FMath::Max(FreePos.Z, RC->WaterTopAt(FreePos) + 60);
	FreeRot = (Target - FreePos).Rotation();
	if (Cam) Cam->SetActorLocationAndRotation(FreePos, FreeRot);
}

void AOTGRound::ToggleShotPanel()
{
	if (Hud) Hud->ShowShotPanel(!Hud->IsShotPanelShown());
}

void AOTGRound::ToggleShotSettings()
{
	if (Hud) Hud->ShowShotSettings(!Hud->IsShotSettingsShown());
}

void AOTGRound::ToggleScorecard()
{
	// (the range has no card: Tab hides and shows its numbers)
	if (bRange && RangeMode.RangePanel)
	{
		RangeMode.RangePanel->SetVisibility(RangeMode.RangePanel->GetVisibility() == EVisibility::Collapsed ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
		return;
	}
	HudView.ShowScorecard(!bScorecard);
}

// An unplayable lie (the U key) - a ball in thick bushes, or in the trees with no way out: one stroke (none,
// with otg::prefs::FreeDrops), and a drop on playable ground no nearer the hole, clear of the bushes and with a
// shot from it: within two club lengths; none there, back on the line from the hole or the nearest open ground,
// whichever's closer (as far as 60 m); none there either, the best spot without the clear shot; and last from
// where the last shot was played (stroke and distance). Not online yet: the others' games would need telling
void AOTGRound::DropUnplayable()
{
	if (Phase == EPhase::Flying && !bRange && !bMini && !Replay.bWatch) { HudView.Toast(TEXT("The ball's still moving: Enter skips to where it stops"), 2.5f); return; }
	if (bRange || bMini || Phase != EPhase::Ready || Replay.bWatch) return;
	if (Online.bOn) { HudView.Toast(TEXT("No drops in an online game yet"), 2.f); return; }
	if (Lie == otg::Surface::Green) { HudView.Toast(TEXT("On the green: putt it"), 2.f); return; }
	if (CanMoveOnTee()) { HudView.Toast(otg::keys::Get(TEXT("tee_move")).Num() ? FString::Printf(TEXT("On the tee: %s moves the ball"), *otg::keys::Names(TEXT("tee_move"))) : FString(TEXT("On the tee: move the ball from the menu")), 3.f); return; }
	const otg::V3 P = Pin();
	const double D0 = Dist(Ball, P);
	auto Good = [&](double X, double Z) {
		const otg::Surface S = Course.SurfaceAt(X, Z);
		if (!Playable(S) || S == otg::Surface::Path || S == otg::Surface::Green) return false;
		if (std::sqrt((X - P.x) * (X - P.x) + (Z - P.z) * (Z - P.z)) < D0 - 0.01) return false;
		return ClearOfBushes(X, Z, 0.4);
	};
	bool bFound = false;
	double BX = 0, BZ = 0;
	FString How;
	auto Take = [&](double X, double Z, const TCHAR* Text) { bFound = true; BX = X; BZ = Z; How = Text; };
	const double Ux = D0 > 0.1 ? (Ball.x - P.x) / D0 : 0, Uz = D0 > 0.1 ? (Ball.z - P.z) / D0 : 0;
	// (with room to play from first - in the trees, two club lengths is still in the trees - then with any shot
	// at all, then without)
	for (const int32 Want : { 2, 1, 0 })
	{
		const bool bShot = Want > 0;
		const double Reach = Want == 2 ? 40 : 60;
		auto Ok = [&](double X, double Z) { return Good(X, Z) && (!bShot || ShotClear(X, Z, Want == 2)); };
		// within two club lengths (about 2.3 m): the nearest good spot
		for (double R = 0.5; R <= 2.3 && !bFound; R += 0.2)
			for (int32 K = 0; K < 32; K++)
			{
				const double A = K / 32.0 * UE_DOUBLE_TWO_PI, X = Ball.x + FMath::Cos(A) * R, Z = Ball.z + FMath::Sin(A) * R;
				if (Ok(X, Z)) { Take(X, Z, TEXT("dropped within two club lengths")); break; }
			}
		// back on the line from the hole, or out to the nearest open ground
		for (double R = 2.5; R <= Reach && !bFound; R += 0.5)
		{
			if (D0 > 0.1 && Ok(Ball.x + Ux * R, Ball.z + Uz * R)) { Take(Ball.x + Ux * R, Ball.z + Uz * R, TEXT("dropped back on the line from the hole")); break; }
			if (!bShot) continue;
			const int32 N = FMath::Clamp(FMath::CeilToInt32(R * UE_DOUBLE_TWO_PI), 16, 96);
			for (int32 K = 0; K < N; K++)
			{
				const double A = double(K) / N * UE_DOUBLE_TWO_PI, X = Ball.x + FMath::Cos(A) * R, Z = Ball.z + FMath::Sin(A) * R;
				if (Ok(X, Z)) { Take(X, Z, TEXT("dropped on the nearest open ground")); break; }
			}
		}
		if (bFound) break;
	}
	otg::V3 To;
	if (bFound) To = OnGround(BX, BZ);
	else if (Undo && Undo->SideIdx == Turns.SideIdx) { To = Undo->Ball; How = TEXT("replay from the last shot's spot"); }
	else { HudView.Toast(TEXT("Nowhere clear to drop"), 2.5f); return; }
	const bool bFree = otg::prefs::FreeDrops();
	UE_LOG(LogTemp, Display, TEXT("Unplayable: %s, %.1f m from where it lay (in a bush there: %s, a clear shot there: %s, here: %s), stroke %d next"), *How, Dist(Ball, To), ClearOfBushes(Ball.x, Ball.z, 0.0) ? TEXT("no") : TEXT("yes"),
		ShotClear(Ball.x, Ball.z) ? TEXT("yes") : TEXT("no"), ShotClear(To.x, To.z) ? TEXT("yes") : TEXT("no"), Strokes + (bFree ? 1 : 2));
	if (!bFree) Strokes++;
	bClearView = false;
	Ball = To;
	Lie = Course.SurfaceAt(Ball.x, Ball.z);
	if (!Playable(Lie)) Lie = otg::Surface::Rough;
	PlaceBall(Ball);
	HudView.Banner(TEXT("Taking a drop"), FString::Printf(TEXT("%s: %s, in the %s"), bFree ? TEXT("No penalty") : TEXT("+1 stroke"), *How, *SurfaceDisplay(Lie).ToLower()), 2.6f);
	if (Strokes >= MaxStrokes()) return HoleOut(true, TEXT("Maximum strokes reached: picked up"));
	ResetAim(true);
	ShowAim();
	Camera.AddressView(true);
	HudView.UpdateHudInfo();
	TellLaunchMonitor(true);
}

// (bRoom: a spot worth dropping on - a shot out that needn't be a high one, with space beside it, and no trunk
// or bush within a swing of the ball, nor water, sand or tall grass beside it)
bool AOTGRound::ShotClear(double X, double Z, bool bRoom) const
{
	const otg::V3 P = Pin();
	const double L = std::hypot(P.x - X, P.z - Z);
	if (L < 1) return true;
	const double Dx = (P.x - X) / L, Dz = (P.z - Z) / L, Y0 = OnGround(X, Z).y, Far = FMath::Min(25.0, L);
	// (a low, a middling and a high one: any that gets away)
	bool bOut[3] = { true, true, true };
	const double Climb[3] = { FMath::Tan(FMath::DegreesToRadians(10.0)), FMath::Tan(FMath::DegreesToRadians(19.0)), FMath::Tan(FMath::DegreesToRadians(30.0)) };
	std::vector<const otg::Tree*> Near;
	if (bRoom)
	{
		bOut[2] = false;
		if (!ClearOfBushes(X, Z, 1.5)) return false;
		for (int32 K = 0; K < 16; K++)
		{
			const double A = K / 8.0 * UE_DOUBLE_TWO_PI, R = K < 8 ? 1.2 : 2.5;
			const otg::Surface S = Course.SurfaceAt(X + FMath::Cos(A) * R, Z + FMath::Sin(A) * R);
			if (!Playable(S) || S == otg::Surface::Native || S == otg::Surface::DeepRough || S == otg::Surface::Sand) return false;
		}
		Trees.Near(X, Z, Near);
		for (const otg::Tree* Tr : Near) if (!Tr->bush && std::hypot(X - Tr->x, Z - Tr->z) < Tr->trunkR + 2.0) return false;
	}
	const double Beside = bRoom ? 0.9 : 0.25;
	for (double T = 0.5; T <= Far; T += 0.5)
	{
		const double Px = X + Dx * T, Pz = Z + Dz * T;
		Near.clear();
		Trees.Near(Px, Pz, Near);
		if (Near.empty()) continue;
		for (const otg::Tree* Tr : Near)
		{
			const double R = std::hypot(Px - Tr->x, Pz - Tr->z);
			const double Foot = Tr->bush ? Tr->cy : OnGround(Tr->x, Tr->z).y;
			for (int32 k = 0; k < 3; k++)
			{
				if (!bOut[k]) continue;
				const double Y = Y0 + Climb[k] * T;
				if (!Tr->bush && R < Tr->trunkR + Beside && Y < Tr->trunkTop) bOut[k] = false;
				else if (Tr->cone) { if (Y > Tr->coneBase && Y < Tr->coneBase + Tr->coneH && R < Tr->coneR * (1 - (Y - Tr->coneBase) / FMath::Max(0.1, Tr->coneH))) bOut[k] = false; }
				else if (Tr->rh > 0 && Tr->rv > 0 && Y > Foot && FMath::Square(R / Tr->rh) + FMath::Square((Y - Tr->cy) / Tr->rv) < 1) bOut[k] = false;
			}
		}
		if (!bOut[0] && !bOut[1] && !bOut[2]) return false;
	}
	return true;
}

bool AOTGRound::InTrouble() const
{
	if (bRange || bMini || Phase != EPhase::Ready || Replay.bWatch || Strokes == 0) return false;
	if (Lie == otg::Surface::Green || Lie == otg::Surface::Fringe || Lie == otg::Surface::Fairway || Lie == otg::Surface::Tee) return false;
	return !ClearOfBushes(Ball.x, Ball.z, 0.0) || !ShotClear(Ball.x, Ball.z);
}

void AOTGRound::SayDrop()
{
	if (!InTrouble() || !Online.MayHit()) return;
	TArray<FString> Say;
	if (!Online.bOn && otg::keys::Get(TEXT("unplayable")).Num()) Say.Add(otg::keys::Names(TEXT("unplayable")) + (otg::prefs::FreeDrops() ? TEXT(": take a free drop") : TEXT(": take a drop, +1 stroke")));
	if (otg::keys::Get(TEXT("clear_view")).Num()) Say.Add(otg::keys::Names(TEXT("clear_view")) + TEXT(": hide the plants in the way"));
	if (Say.Num()) HudView.Toast(TEXT("In the trees?  ") + FString::Join(Say, TEXT("  ·  ")), 6.f);
}

void AOTGRound::ClearViewKey()
{
	if (bRange || bMini || Phase != EPhase::Ready || Replay.bWatch) return;
	if (OnGreen()) { HudView.Toast(TEXT("On the green: nothing in the way"), 2.f); return; }
	bClearView = !bClearView;
	HudView.Toast(bClearView ? TEXT("Clear view: plants in the way hidden till you hit. The ball still meets them") : TEXT("The plants are back"), 3.f);
}

// ------------------------------------------------------------------ moving the ball on the tee

bool AOTGRound::CanMoveOnTee() const
{
	return !bRange && !bMini && !Replay.bWatch && !Replay.bOn && !DrillShot() && !PracticeSpot && Phase == EPhase::Ready && Strokes == 0 && Lie == otg::Surface::Tee && Online.MayHit();
}

void AOTGRound::TeeMoveKey()
{
	if (IsMovingOnTee())
	{
		bMovingOnTee = false;
		HudView.Toast(TEXT("Ball set"), 1.2f);
		TellLaunchMonitor(true);
		return;
	}
	bMovingOnTee = false;
	if (bRange || bMini || Replay.bWatch) return;
	if (!CanMoveOnTee()) { HudView.Toast(TEXT("The ball only moves on the tee, before your tee shot"), 2.5f); return; }
	if (Flyover.bOn) Flyover.Stop(true);
	Camera.OverviewLeft = 0;
	Camera.AddressView(true);
	bMovingOnTee = true;
	HudView.Toast(FString::Printf(TEXT("Moving the ball: the aim and club keys slide it, or click on the tee  ·  %s: done"), *otg::keys::Names(TEXT("tee_move"))), 12.f);
}

// On this side's tee, from its markers' line back: the tee box its spot is on, as far as it runs (up to 30 m
// back and 15 m across). A spot the map has off any tee box: a couple of metres round it
bool AOTGRound::OnOwnTee(double X, double Z) const
{
	const FOTGSide& S = Turns.Game->Sides[Turns.SideIdx];
	const FString Own = S.Members.Num() == 1 ? Turns.Game->Players[S.Members[0]].Tee : FString();
	const FOTGHole& H = Hole();
	const otg::V3 T = TeeOf(H, Own);
	// (down the hole as the markers have it: PlaceCourseMarks)
	double TX = H.GreenCenter.X, TZ = H.GreenCenter.Z;
	for (const FVector& A : H.Aims)
		if (FMath::Square(A.X - T.x) + FMath::Square(A.Z - T.z) > 40.0 * 40.0) { TX = A.X; TZ = A.Z; break; }
	const double Hd = HeadingTo(T, TX, TZ), Sn = FMath::Sin(Hd), Cs = FMath::Cos(Hd);
	const double DX = X - T.x, DZ = Z - T.z, On = DX * Sn + DZ * Cs, Across = DX * Cs - DZ * Sn;
	if (On > 0.4 || On < -30 || FMath::Abs(Across) > 15) return false;   // (the markers are half a metre ahead of the spot)
	if (Course.SurfaceAt(T.x, T.z) != otg::Surface::Tee) return On > -2.5 && FMath::Abs(Across) < 2.3 && Playable(Course.SurfaceAt(X, Z));
	const double L = std::hypot(DX, DZ);
	for (double R = 0; R < L; R += 0.5)
		if (Course.SurfaceAt(T.x + DX / L * R, T.z + DZ / L * R) != otg::Surface::Tee) return false;
	return Course.SurfaceAt(X, Z) == otg::Surface::Tee;
}

void AOTGRound::MoveOnTee(double Forward, double Right)
{
	if (!CanMoveOnTee()) return;
	const double Sn = FMath::Sin(Heading), Cs = FMath::Cos(Heading);
	// (at the edge, along it)
	for (const FVector2D& M : { FVector2D(Forward, Right), FVector2D(Forward, 0), FVector2D(0, Right) })
	{
		if (M.IsNearlyZero(1e-6)) continue;
		const double X = Ball.x + Sn * M.X + Cs * M.Y, Z = Ball.z + Cs * M.X - Sn * M.Y;
		if (!OnOwnTee(X, Z)) continue;
		const otg::V3 A = AimPoint();
		Ball = PrevBall = OnGround(X, Z);
		PlaceBall(Ball);
		Turns.SaveSide();
		// (still aimed at the same spot)
		Heading = HeadingTo(Ball, A.x, A.z);
		AimDist = FMath::Max(1.0, Dist(Ball, A));
		ShowAim();
		Camera.AddressView(true);
		HudView.UpdateHudInfo();
		return;
	}
}

bool AOTGRound::ClearOfBushes(double X, double Z, double Margin) const
{
	std::vector<const otg::Tree*> Near;
	Trees.Near(X, Z, Near);
	for (const otg::Tree* T : Near)
		if (T->bush && std::hypot(X - T->x, Z - T->z) < T->rh + Margin) return false;
	return true;
}

// The greens' speed: Settings > Green speed when one's picked, else the course's own. The putt-putt keeps
// its own, and online everyone the course's (each shot carries the speed it was played at)
double AOTGRound::Stimp() const
{
	if (const auto* D = DrillShot(); D && D->Stimp > 0) return D->Stimp;
	const double Own = Data ? Data->DefaultStimp : 10.0;
	if (bMini || Online.bOn) return Own;
	const float Pick = otg::prefs::GreenSpeed();
	return Pick > 0.f ? double(Pick) : Own;
}

// Club boost (Settings > Club boost): more ball speed on every shot but a putt. Online, the boost this computer
// announced and the others accepted (a shot's boosted speed goes to them as played)
double AOTGRound::BoostFactor() const
{
	if (bMini || Lie == otg::Surface::Green) return 1;
	const double Pct = Online.bOn ? Online.Boost : double(otg::prefs::ClubBoost());
	return 1 + FMath::Clamp(Pct, 0.0, 25.0) / 100;
}

// The ball they're really hitting (Settings > Ball you're hitting). Online, what this computer announced and the
// others accepted, as with club boost
otg::practiceball::FAdjust AOTGRound::BallAdjust(const FOTGShot& Read) const
{
	if (Read.Source == TEXT("test") || bMini || Putting()) return otg::practiceball::FAdjust();
	return Online.bOn ? Online.HitBall : otg::practiceball::Now();
}

void AOTGRound::Mulligan()
{
	if (bRange && Calib.Counting()) return Calib.TakeBack();
	if (bRange) return RangeMode.NewBall();
	if (Online.bOn) { HudView.Toast(TEXT("No mulligans in an online game"), 2.f); return; }
	if (Undo && Phase == EPhase::Flying) { HudView.Toast(TEXT("The ball's still moving: Enter skips to where it stops"), 2.5f); return; }
	if (Phase != EPhase::Ready) return;
	if (!Undo) { HudView.Toast(TEXT("No shot to take back"), 2.f); return; }
	const FUndo Back = *Undo;
	// (several players: back to whoever hit it, the turn having gone on to the next - whose own ball stays as it is)
	const bool bTurns = Turns.Game && !Turns.Game->Single() && Turns.Game->Sides.IsValidIndex(Back.SideIdx);
	if (bTurns)
	{
		if (Turns.SideIdx != Back.SideIdx) Turns.SaveSide();
		Turns.Game->Sides[Back.SideIdx] = Back.Side;
		Turns.LoadSide(Back.SideIdx);
	}
	Ball = Back.Ball; Strokes = Back.Strokes; Lie = Back.Lie;
	Undo.Reset();
	if (Turns.Game && Turns.Game->Sides.IsValidIndex(Turns.SideIdx))
		if (TArray<int32>& M = Turns.Game->Sides[Turns.SideIdx].Mulligans; M.IsValidIndex(HoleIndex)) M[HoleIndex]++;   // (the scorecard says so)
	if (Ghost.Active()) Ghost.Undo();
	History.OnMulligan();   // (the shot taken back: not in the round's history either)
	ClearTracer();
	PlaceBall(Ball);
	if (bTurns) Turns.ShowOtherBalls();
	// (the club and the aim it was hit with; auto-aim's for this shot again)
	ResetAim(Strokes > 0);
	if (!otg::prefs::CaddieAim() || OnGreen())
	{
		SetClub(Back.Club);
		Heading = Back.Heading;
		AimDist = Back.AimDist;
	}
	ShowAim();
	Camera.AddressView(true);
	HudView.UpdateHudInfo();
	const FString Who = bTurns ? Turns.Game->SideLabel(Turns.SideIdx) : FString();
	UE_LOG(LogTemp, Display, TEXT("Mulligan: %s, stroke %d next, %s"), bTurns ? *Who : TEXT("replay the shot"), Strokes + 1, *Club);
	HudView.Toast(bTurns ? FString::Printf(TEXT("Mulligan: %s plays the shot again"), *Who) : FString(TEXT("Mulligan: replay the shot")));
	TellLaunchMonitor(true);
}
