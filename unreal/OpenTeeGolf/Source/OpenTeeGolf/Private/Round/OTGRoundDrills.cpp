// The driving range's drills (FOTGTargetGame, OTGRange.h): approach ladder and target scoring - played as
// the range's games are (OTGRoundRange.cpp), at flags of their own, put at the distances picked.

#include "Round/OTGRound.h"
#include "Course/OTGCourseData.h"
#include "Misc/ConfigCacheIni.h"
#include "UI/OTGUnits.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGDrills, Log, All);

#include "Round/OTGRoundShared.h"

static constexpr double DrillFtM = 0.3048;

// A drill beginning: its flags stood on the range, the ground round each playing as a green, and its best
void FOTGRoundRangeMode::StartDrill()
{
	Game->CheckDrill();
	Score.Game = *Game;
	Flags.Reset();
	const double R = (Game->IsLadder() ? Game->NearFt : Game->WideFt) * DrillFtM;
	const FLinearColor Colours[] = { FLinearColor(0.05f, 0.30f, 0.85f), FLinearColor(0.80f, 0.06f, 0.05f), FLinearColor(0.95f, 0.75f, 0.05f) };
	if (Game->IsLadder())
	{
		// (as they're hit to: the middle one, the shortest, the longest)
		double Y[3] = { Game->FlagYd[0], Game->FlagYd[1], Game->FlagYd[2] };
		Algo::Sort(Y);
		const double Order[3] = { Y[1], Y[0], Y[2] };
		for (int32 i = 0; i < 3; i++) Flags.Add(otg::range::PlaceFlag(Order[i], R, Colours[i], TArray<otg::range::FTarget>(Flags)));
	}
	// (target scoring: one flag up at a time, in the order they were typed)
	else for (int32 i = 0; i < 3; i++) Flags.Add(otg::range::PlaceFlag(Game->FlagYd[i], R, Colours[i], {}));
	otg::PlayCourse& C = Round->Course;
	for (const otg::range::FTarget& F : Flags)
	{
		if (C.res <= 0 || C.surfaces.empty()) break;
		const int32 N = FMath::CeilToInt32(F.R / C.res) + 1;
		const int32 Ci = FMath::FloorToInt32((F.X - C.sMinX) / C.res), Cj = FMath::FloorToInt32((C.sMaxZ - F.Z) / C.res);
		for (int32 j = FMath::Max(0, Cj - N); j <= FMath::Min(C.h - 1, Cj + N); j++)
			for (int32 i = FMath::Max(0, Ci - N); i <= FMath::Min(C.w - 1, Ci + N); i++)
			{
				const double X = C.sMinX + (i + 0.5) * C.res, Z = C.sMaxZ - (j + 0.5) * C.res;
				if (FMath::Square(X - F.X) + FMath::Square(Z - F.Z) <= F.R * F.R) C.surfaces[size_t(j) * C.w + i] = uint8_t(otg::Surface::Green);
			}
	}
}

// The next ball's flag: gold rings round it (white round the ladder's others), the club that carries to
// it and the aim on it; after a set or a round, the next one begun
void FOTGRoundRangeMode::NextFlag()
{
	if (Score.bSetDone)
	{
		Score.bSetDone = false;
		if (Game->IsLadder()) Score.Each.Reset();
		else { Score.Shot = 0; Score.Points = 0; Score.Each.Reset(); }
	}
	TargetIdx = Game->IsLadder() ? Score.Shot % 3 : FMath::Clamp(Score.Passed, 0, 2);
	if (!Flags.IsValidIndex(TargetIdx)) return;
	const otg::range::FTarget& F = Flags[TargetIdx];
	Score.TargetYards = F.Yards;
	if (RangeProps && Round->Data)
	{
		// (the paint wider the further off, to be seen from the mat, but never most of a small ring)
		auto Wide = [](double Z, double R) { return FMath::Min(R * 0.2, FMath::Max(0.4, Z * 0.009)); };
		const FLinearColor RingGold(1.f, 0.72f, 0.04f), RingWhite(0.88f, 0.88f, 0.85f);
		TArray<AOTGRangeProps::FCircle> Cs;
		if (Game->IsLadder())
		{
			for (int32 i = 0; i < Flags.Num(); i++)
				Cs.Add({ Flags[i].X, Flags[i].Z, Flags[i].R, Wide(Flags[i].Z, Flags[i].R) * (i == TargetIdx ? 1.0 : 0.6), i == TargetIdx ? RingGold : RingWhite });
			if (Score.Shot == 0) RangeProps->ShowFlags(Round->Data, Flags);
		}
		else
		{
			Cs.Add({ F.X, F.Z, Game->NearFt * DrillFtM, Wide(F.Z, Game->NearFt * DrillFtM), RingGold });
			Cs.Add({ F.X, F.Z, Game->WideFt * DrillFtM, Wide(F.Z, Game->WideFt * DrillFtM) * 0.7, RingWhite });
			if (Score.Shot == 0) RangeProps->ShowFlags(Round->Data, { F });
		}
		RangeProps->ShowCircles(Round->Data, Cs);
	}
	Round->SetClub(Round->ClubFor(F.Yards));
	AimAtTarget();
	UpdateRange();
}

// How the drill stands, for the hole box: "Set 1 of 2  ·  ball 4 of 9  ·  2 in"
FString FOTGRoundRangeMode::DrillLine() const
{
	const bool bRest = Round->Phase == AOTGRound::EPhase::Resting;
	const int32 Per = Game->SetShots();
	if (Score.bOver) return Game->IsLadder() ? FString::Printf(TEXT("Finished  ·  %d of %d in"), Score.AllNear, Score.AllBalls) : FString::Printf(TEXT("Finished  ·  3 passes in %d rounds"), Score.Tries);
	if (Score.bSetDone && bRest)
	{
		const int32 S = FMath::Max(0, FMath::CeilToInt32(Round->PhaseTimer));
		return FString::Printf(TEXT("%s in %d:%02d  ·  Enter: now"), Game->IsLadder() ? TEXT("Rest: next set") : TEXT("Next round"), S / 60, S % 60);
	}
	const int32 Hit = Score.Shot - (bRest ? 1 : 0);   // (balls before this one)
	if (Game->IsLadder()) return FString::Printf(TEXT("Set %d of %d  ·  ball %d of %d  ·  %d in"), Hit / Per + 1, Game->Sets, Hit % Per + 1, Per, Score.AllNear);
	return FString::Printf(TEXT("Round %d  ·  ball %d of %d  ·  %d of %d points"), Score.Tries + 1, Hit + 1, Per, Score.Points, Game->Need);
}

// The ball that's just stopped: how far from its flag it finished (or landed), what that's worth, and
// whether that ended the set, the round or the drill - the best kept for this way of playing it
FString FOTGRoundRangeMode::ScoreDrill()
{
	if (!Flags.IsValidIndex(TargetIdx)) return FString();
	const otg::range::FTarget& F = Flags[TargetIdx];
	const auto& Res = Round->Res;
	const bool bOff = Res.result == "oob";
	const bool bLanding = !Game->bWhereStops && Res.hasCarryPoint;
	const double X = bLanding ? Res.carryPoint.x : Res.rest.x, Z = bLanding ? Res.carryPoint.z : Res.rest.z;
	const double D = FMath::Sqrt(FMath::Square(X - F.X) + FMath::Square(Z - F.Z));
	const bool bNear = !bOff && D <= Game->NearFt * DrillFtM, bWide = !bOff && D <= Game->WideFt * DrillFtM;
	const int32 Pts = Game->IsLadder() ? (bNear ? 1 : 0) : bNear ? Game->NearPts : bWide ? Game->WidePts : 0;
	Score.Each.Add(Pts);
	Score.Points += Pts;
	Score.Shot++;
	Score.AllBalls++;
	if (Pts > 0) Score.AllNear++;
	bTargetDue = true;
	const FString Away = (D < 30 ? Round->Putt(D) : Round->Len(D)) + TEXT(" from the flag");
	const FString Say = bOff ? FString(TEXT("Off the range"))
		: Game->IsLadder() ? FString::Printf(TEXT("%s  ·  %s"), bNear ? TEXT("In!") : TEXT("Out"), *Away)
		: !Pts ? TEXT("No points  ·  ") + Away
		: FString::Printf(TEXT("%d point%s  ·  %s"), Pts, Pts == 1 ? TEXT("") : TEXT("s"), *Away);
	UE_LOG(LogOTGDrills, Display, TEXT("%s ball %d at the %d yd flag: %s %.2f m from it, %d"), *Game->Title(), Score.AllBalls, F.Yards, bLanding ? TEXT("landed") : TEXT("stopped"), D, Pts);
	if (Score.Shot % Game->SetShots() != 0) return Say;

	// (the set or round done)
	bool bBetter = false;
	FString Title, Sub;
	if (Game->IsLadder())
	{
		int32 InSet = 0;
		for (const int32 E : Score.Each) InSet += E;
		Score.bOver = Score.Shot >= Game->TotalShots();
		if (!Score.bOver)
		{
			Score.bSetDone = true;
			Round->HudView.Banner(FString::Printf(TEXT("%d of %d in"), InSet, Game->SetShots()),
				Game->RestSec > 0 ? TEXT("Take a rest  ·  Enter or your next shot starts the next set") : TEXT("The next set in a moment"), 6.f);
			UE_LOG(LogOTGDrills, Display, TEXT("Approach ladder: a set done, %d of %d in"), InSet, Game->SetShots());
			return Say;
		}
		bBetter = Score.AllNear > Score.Best;
		if (bBetter) Score.Best = Score.AllNear;
		Title = FString::Printf(TEXT("%d of %d in"), Score.AllNear, Score.AllBalls);
		Sub = Score.AllNear >= Game->Need ? FString::Printf(TEXT("You made your goal of %d"), Game->Need) : FString::Printf(TEXT("Your goal: %d"), Game->Need);
	}
	else
	{
		Score.Tries++;
		const bool bPass = Score.Points >= Game->Need;
		if (bPass) Score.Passed++;
		Score.bOver = Score.Passed >= 3;
		UE_LOG(LogOTGDrills, Display, TEXT("Target scoring round %d: %d points, %s (%d passed)"), Score.Tries, Score.Points, bPass ? TEXT("passed") : TEXT("not passed"), Score.Passed);
		if (!Score.bOver)
		{
			Score.bSetDone = true;
			Round->HudView.Banner(bPass ? FString(TEXT("Passed!")) : FString::Printf(TEXT("%d of the %d points"), Score.Points, Game->Need),
				bPass ? FString::Printf(TEXT("%d points  ·  %d of 3 passed  ·  on to the next flag"), Score.Points, Score.Passed) : FString(TEXT("Not this time  ·  the same flag again")), 5.f);
			return Say;
		}
		bBetter = Score.Best <= 0 || Score.Tries < Score.Best;   // (the fewer rounds the better)
		if (bBetter) Score.Best = Score.Tries;
		Title = FString::Printf(TEXT("3 passes in %d rounds"), Score.Tries);
		Sub = Score.Tries <= FOTGTargetGame::GoalTries ? FString::Printf(TEXT("You made the goal of %d or fewer"), FOTGTargetGame::GoalTries) : FString::Printf(TEXT("The goal: %d or fewer"), FOTGTargetGame::GoalTries);
	}
	if (bBetter)
	{
		Score.bNewBest = true;
		if (GConfig)
		{
			GConfig->SetInt(TEXT("OpenTeeGolf"), *Game->BestKey(), Score.Best, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
		Sub += TEXT("  ·  a new best");
	}
	else Sub += FString::Printf(TEXT("  ·  your best: %d"), Score.Best);
	Round->HudView.Banner(Title, Sub + TEXT("  ·  again in a moment (Enter: now)"), 7.f);
	UE_LOG(LogOTGDrills, Display, TEXT("%s over: %s (%s)"), *Game->Title(), *Title, *Sub);
	return Say;
}
