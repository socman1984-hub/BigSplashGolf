// Players taking turns (see OTGRound.h; the web version's main.js loadSide, saveSide, roundAfterShot,
// beginTurn): whoever's away plays next, the others' balls lie where they are, the round recorded.

#include "Round/OTGRound.h"
#include "World/OTGRuntimeCourse.h"
#include "App/OTGHelperSubsystem.h"
#include "App/OTGPrefs.h"
#include "Round/OTGMiniGolf.h"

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

// ------------------------------------------------------------------ players taking turns

// Side I plays: its ball, lie and strokes into the round's own, the others' balls where they lie
void FOTGRoundTurns::LoadSide(int32 I)
{
	SideIdx = FMath::Max(0, I);
	const FOTGSide& S = Game->Sides[SideIdx];
	Round->Ball = S.Ball; Round->PrevBall = S.PrevBall; Round->Lie = S.Lie; Round->Strokes = S.Strokes;
	if (Round->bMini && Round->Course.SurfaceAt(Round->Ball.x, Round->Ball.z) == otg::Surface::Green) Round->Lie = otg::Surface::Green;   // (the tee's on the felt)
	Round->Undo.Reset();
	Round->PlaceBall(Round->Ball);
	ShowOtherBalls();
}

// The playing side's ball, lie and strokes back into its own record
void FOTGRoundTurns::SaveSide()
{
	FOTGSide& S = Game->Sides[SideIdx];
	S.Ball = Round->Ball; S.PrevBall = Round->PrevBall; S.Lie = Round->Lie; S.Strokes = Round->Strokes;
}

void FOTGRoundTurns::ShowOtherBalls()
{
	for (int32 i = 0; i < OtherBalls.Num(); i++)
	{
		const FOTGSide& S = Game->Sides[i];
		// (not one sharing the spot with this ball - the same tee - where it would hide it)
		const bool bShow = i != SideIdx && !S.bHoled && Dist(S.Ball, Round->Ball) > 1.0;
		OtherBalls[i]->SetVisibility(bShow);
		if (bShow)
		{
			const double Big = FMath::Max(2.f, otg::prefs::BallScale());
			OtherBalls[i]->SetWorldScale3D(FVector(0.0427 * Big));
			OtherBalls[i]->SetWorldLocation(Round->World(S.Ball) + FVector(0, 0, Round->BallSitsCm(S.Ball) * Big));
		}
	}
}

// After a shot with several sides: the scramble's next player from the same spot (or the team's
// best shot once everyone's hit), then whoever's next in the turn order. False: the same player plays on.
bool FOTGRoundTurns::RoundAfterShot()
{
	// (a shot already waiting: out of bounds or the water as it was lit, without the buttons left up)
	if (Round->Penalty.bOn) { Round->Penalty = AOTGRound::FPenaltyChoice(); if (Round->Hud) Round->Hud->HideChoice(); }
	FOTGSide& Sd = Game->Sides[SideIdx];
	// (online, everyone at once: this computer's player plays on, whatever the others do)
	if (Game->Single() || Round->Online.bTogether)
	{
		SaveSide();
		Sd.Shots++;
		return false;
	}
	auto D = [this](const otg::V3& B) { return Round->PinDist(B); };
	if (Game->F.Shared == TEXT("scramble"))
	{
		FOTGAttempt A;
		A.Ball = Round->Ball; A.Lie = Round->Lie; A.Strokes = Round->Strokes;
		if (!Game->ScrambleAttempt(Sd, A))
		{
			// (back to the spot for the next player in the team)
			BeginTurn(SideIdx, true);
			return true;
		}
		return TeamAllHit();
	}
	SaveSide();
	Sd.Shots++;
	const int32 Next = Game->Next(D, SideIdx);
	if (Next < 0) return false;
	BeginTurn(Next, false);
	return true;
}

// ---- a scramble's team

bool FOTGRoundTurns::TeamHitting() const
{
	return Game && Game->F.Shared == TEXT("scramble") && Game->Sides.IsValidIndex(SideIdx) && Game->Sides[SideIdx].Members.Num() > 1;
}

bool FOTGRoundTurns::TeamStillPutts()
{
	if (!TeamHitting()) return false;
	FOTGSide& Sd = Game->Sides[SideIdx];
	// (a putt only - Lie is still where it was hit from: a chip or a drive that goes in ends the hole)
	if (!Sd.InFor && (!Round->Setup_.bScrambleAllPutt || Round->Lie != otg::Surface::Green)) return false;
	FOTGAttempt A;
	A.Ball = Round->Ball; A.Lie = Round->Lie; A.Strokes = Round->Strokes; A.bHoled = true;
	const FString Who = Game->Players[Game->Hitter(Sd)].Name;
	const bool bFirst = !Sd.InFor;
	if (bFirst) Sd.InFor = Round->Strokes;
	if (Game->ScrambleAttempt(Sd, A)) { Round->Strokes = Sd.InFor; return false; }
	// (the side's own record is left where they all putt from: BeginTurn puts the ball back there)
	if (bFirst) Round->Commentary.Holed(Sd.InFor);
	UE_LOG(LogOTGRound, Display, TEXT("Scramble: %s holed it, %s in for %d, %s still to putt"), *Who, *Sd.Name, Sd.InFor, *Game->Players[Game->Hitter(Sd)].Name);
	Round->HudView.Banner(FString::Printf(TEXT("%s holed it!"), *Who),
		FString::Printf(TEXT("%s in for %d  ·  %s still gets a putt"), *Sd.Name, Sd.InFor, *Game->Players[Game->Hitter(Sd)].Name), 2.6f);
	NextSide = SideIdx;
	Round->PendingShot.Reset();
	Round->Phase = AOTGRound::EPhase::Between;
	Round->PhaseTimer = 2.4;
	Round->AimMesh->SetVisibility(false);
	Round->TellLaunchMonitor(false);
	Round->HudView.UpdateHudInfo();
	return true;
}

bool FOTGRoundTurns::TeamAllHit()
{
	FOTGSide& Sd = Game->Sides[SideIdx];
	// (the last of them has had their putt, somebody else's already in: that's the score)
	if (Sd.InFor > 0)
	{
		Round->Strokes = Sd.InFor;
		Round->HoleOut(false, FString());
		return true;
	}
	if (TeamHitting() && Sd.Attempts.Num() > 1 && Round->Setup_.ScrambleShot == TEXT("choose")) { OfferTeamShot(); return true; }
	return TakeTeamShot(Game->BestAttempt(Sd, [this](const otg::V3& B) { return Round->PinDist(B); }));
}

// Off the team for the rest of the round: the next of them hits, or if they'd all but this one, on from there.
// (Every game does it at the same turn, so they stay in step. The last one on a team stays: a side needs
// someone, and FOTGRoundNet::Tick picks up for them.)
void FOTGRoundTurns::HitterGone()
{
	FOTGSide& Sd = Game->Sides[SideIdx];
	const int32 Gone = Game->Hitter(Sd);
	if (Sd.Members.Num() < 2) return;
	Sd.Members.Remove(Gone);
	UE_LOG(LogOTGRound, Display, TEXT("Scramble: %s has left, %s plays on with %d"), *Game->Players[Gone].Name, *Sd.Name, Sd.Members.Num());
	if (Sd.Attempts.Num() < Sd.Members.Num()) BeginTurn(SideIdx, true);
	else if (!TeamAllHit()) BeginTurn(SideIdx, false);
}

void FOTGRoundTurns::OfferTeamShot()
{
	const FOTGSide& Sd = Game->Sides[SideIdx];
	int32 Fewest = MAX_int32;
	for (const FOTGAttempt& A : Sd.Attempts) Fewest = FMath::Min(Fewest, A.Strokes);
	AOTGRound::FPenaltyChoice C;
	C.bOn = C.bTeam = true;
	C.Picked = Game->BestAttempt(Sd, [this](const otg::V3& B) { return Round->PinDist(B); });
	for (const FOTGAttempt& A : Sd.Attempts)
	{
		FString L = FString::Printf(TEXT("%s: %s, %s"), *Game->Players[A.By].Name, *ToPin(A.Ball, A.Lie), *SurfaceDisplay(A.Lie).ToLower());
		if (A.Strokes > Fewest) L += FString::Printf(TEXT(" (+%d)"), A.Strokes - Fewest);
		C.Options.Add({ L, A.Ball, A.Strokes });
	}
	Round->Penalty = C;
	Round->PendingShot.Reset();
	Round->Phase = AOTGRound::EPhase::Resting;
	Round->PhaseTimer = 1e9;   // (play waits for it: PickPenalty, or Enter for the one lit)
	Round->TellLaunchMonitor(false);
	Round->ShowPenaltyChoice(FString::Printf(TEXT("%s: which ball do you play?"), *Sd.Name));
	Round->HudView.UpdateHudInfo();
}

void FOTGRoundTurns::TeamPicks(int32 I)
{
	Round->Penalty = AOTGRound::FPenaltyChoice();
	if (Round->Hud) Round->Hud->HideChoice();
	if (!TakeTeamShot(I)) Round->NextShot();
}

bool FOTGRoundTurns::TakeTeamShot(int32 I)
{
	FOTGSide& Sd = Game->Sides[SideIdx];
	if (!Sd.Attempts.IsValidIndex(I)) return false;
	const bool bTeam = TeamHitting() || Sd.Attempts.Num() > 1;   // (or was: down to one of them online, the rest having left)
	const FOTGAttempt Best = Sd.Attempts[I];
	Sd.PrevBall = Sd.Ball;
	Sd.Ball = Best.Ball; Sd.Lie = Best.Lie; Sd.Strokes = Best.Strokes;
	Sd.Shots++;
	Sd.Attempts.Reset();
	const FString Who = Game->Players[Best.By].Name;
	UE_LOG(LogOTGRound, Display, TEXT("Scramble: %s plays %s's shot, %.1f m from the pin, %d taken"), *Sd.Name, *Who, Round->PinDist(Best.Ball), Best.Strokes);
	Round->HudView.Toast(FString::Printf(TEXT("%s plays %s's shot"), *Sd.Name, *Who), 3.f);
	if (bTeam)
	{
		// (what's settled for a ball of your own as it stops waits, in a team, for which ball it is)
		Round->Ball = Sd.Ball; Round->PrevBall = Sd.PrevBall; Round->Lie = Sd.Lie; Round->Strokes = Sd.Strokes;
		Round->PlaceBall(Round->Ball);
		if (Round->PuttsSettled()) { Round->SettlePutts(); return true; }
		if (Round->Strokes >= Round->MaxStrokes()) { Round->HoleOut(true, TEXT("Maximum strokes reached: picked up")); return true; }
	}
	const int32 Next = Game->Next([this](const otg::V3& B) { return Round->PinDist(B); }, SideIdx);
	if (Next < 0) return false;
	BeginTurn(Next, false);
	return true;
}

FString FOTGRoundTurns::ToPin(const otg::V3& Ball, otg::Surface Lie) const
{
	const double D = Round->PinDist(Ball);
	return Lie == otg::Surface::Green ? Round->Putt(D) : Round->Len(D);
}

// Who plays after this shot. While it's still to be hit or in the air that's the likely one (whoever's
// furthest of the others); once the ball has stopped, whoever's turn it really is
FString FOTGRoundTurns::UpNext() const
{
	using EPhase = AOTGRound::EPhase;
	if (!Game || Game->Single() || Round->Online.bTogether || Round->Phase == EPhase::Holed || Round->Phase == EPhase::Done || !Game->Sides.IsValidIndex(SideIdx)) return FString();
	auto Named = [this](int32 I) { return FString::Printf(TEXT("%s, %s"), *Game->SideLabel(I), *ToPin(Game->Sides[I].Ball, Game->Sides[I].Lie)); };
	if (Round->Phase == EPhase::Between) return Game->Sides.IsValidIndex(NextSide) ? Named(NextSide) : FString();
	const FOTGSide& S = Game->Sides[SideIdx];
	const bool bScramble = Game->F.Shared == TEXT("scramble");
	// (a scramble's team-mates, all from the one spot)
	if (bScramble && S.Attempts.Num() + 1 < S.Members.Num())
		return FString::Printf(TEXT("%s, %s"), *Game->Players[S.Members[S.Attempts.Num() + 1]].Name, *ToPin(S.Ball, S.Lie));
	// (in already, this the last of the team's putts: whoever's next to play is another side, if there is one)
	const bool bTeamIn = S.InFor > 0;
	bool bOnceIn = false;
	const int32 Other = Game->Upcoming(SideIdx, [this](const otg::V3& B) { return Round->PinDist(B); }, bOnceIn);
	// (stopped, with nothing left to settle: still furthest away, and everyone's teed off - the same side again)
	const bool bStopped = Round->Phase == EPhase::Resting && !Round->Penalty.bOn && !Round->bAutoPuttDue && !bScramble;
	if (Other >= 0 && !bOnceIn && !(bStopped && Game->Sides[Other].Strokes > 0 && Round->PinDist(Round->Ball) > Round->PinDist(Game->Sides[Other].Ball))) return Named(Other);
	if (bTeamIn) return FString();
	// (a team sharing a ball: the partner, wherever this shot leaves it)
	if (S.Members.Num() > 1)
	{
		const int32 Then = bScramble ? 0 : (S.Shots + 1 + Game->TeeTurn) % S.Members.Num();
		const FString& Name = Game->Players[S.Members[Then]].Name;
		return bStopped ? FString::Printf(TEXT("%s, %s"), *Name, *ToPin(Round->Ball, Round->Lie)) : Name;
	}
	// (the turn order has this side finish the hole first)
	if (Other >= 0 && bOnceIn && !bStopped) return FString::Printf(TEXT("%s, once %s is in"), *Game->SideLabel(Other), *Game->SideLabel(SideIdx));
	return bStopped && Other >= 0 ? FString::Printf(TEXT("%s again, %s"), *Game->SideLabel(SideIdx), *ToPin(Round->Ball, Round->Lie)) : FString();
}

// The next player steps up: their ball, the view behind it, whose turn it is
void FOTGRoundTurns::BeginTurn(int32 I, bool bSameSpot)
{
	// (the shot just played can still be taken back - Mulligan - until the next one's hit; not one that finished the hole)
	const TOptional<AOTGRound::FUndo> Last = Round->Undo;
	LoadSide(I);
	if (Last && Game->Sides.IsValidIndex(Last->SideIdx) && !Game->Sides[Last->SideIdx].bHoled) Round->Undo = Last;
	Round->Phase = AOTGRound::EPhase::Ready;
	Round->SetPuttCircleIn(0);   // (the ring lit by the last player's ball: white dashes again)
	UE_LOG(LogOTGRound, Display, TEXT("Turn: %s, stroke %d next"), *Game->SideLabel(SideIdx), Round->Strokes + 1);
	Round->ClearTracer();
	Round->ResetAim(Round->Strokes > 0);
	Round->Camera.AddressView(false);
	Round->HudView.Banner(Game->SideLabel(SideIdx), bSameSpot ? FString(TEXT("from the same spot")) : FString::Printf(TEXT("%s to the pin  ·  %s"), Round->OnGreen() ? *Round->Putt(Round->DistToPin()) : *Round->Len(Round->DistToPin()), *SurfaceDisplay(Round->Lie)), 2.2f);
	Round->HudView.UpdateHudInfo();
	Round->TellLaunchMonitor(true);
	if (Round->PendingShot)
	{
		const FOTGShot S = *Round->PendingShot;
		Round->PendingShot.Reset();
		Round->OnShot(S);
	}
	else Round->SayDrop();
}

// Each player's round kept with their profile
void FOTGRoundTurns::RecordRound()
{
	if ((Round->Setup_.Picked.IsEmpty() && !Round->Online.bOn) || Round->bPractice) return;
	TArray<FOTGPlayerProfile> Profiles = FOTGPlayers::Load();
	for (const FOTGGamePlayer& P : Game->Players)
	{
		const FOTGSide* S = nullptr;
		for (const FOTGSide& X : Game->Sides) for (int32 M : X.Members) if (Game->Players[M].Id == P.Id) S = &X;
		FOTGPlayerProfile* Prof = Profiles.FindByPredicate([&](const FOTGPlayerProfile& X) { return X.Id == P.Id; });
		if (!S || !Prof) continue;
		FOTGPlayedRound R;
		R.At = FDateTime::Now();
		R.Course = Round->Data->CourseName;
		R.Format = Game->F.Key;
		for (int32 H = 0; H < S->Scores.Num(); H++)
			if (S->Scores[H] >= 0) { R.Holes++; R.Strokes += S->Scores[H]; R.Par += Round->Data->Holes[H].Par; }
		if (R.Holes) Prof->Rounds.Add(R);
	}
	FOTGPlayers::Save(Profiles);
}
