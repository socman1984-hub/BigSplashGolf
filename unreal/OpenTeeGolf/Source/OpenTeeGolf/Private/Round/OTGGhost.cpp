#include "Round/OTGGhost.h"
#include "Round/OTGRound.h"
#include "Course/OTGCourseData.h"

namespace otg::ghost
{
	const TArray<FString>& Colours()
	{
		static const TArray<FString> Names = { TEXT("Cyan"), TEXT("Purple"), TEXT("Orange"), TEXT("Pink"), TEXT("White") };
		return Names;
	}

	const TArray<FString>& Modes()
	{
		static const TArray<FString> Names = { TEXT("Simultaneous"), TEXT("Taking turns"), TEXT("Score only") };
		return Names;
	}

	FLinearColor FOptions::Ink() const
	{
		static const FLinearColor Values[] = { {0.06f,.89f,1.f}, {.64f,.22f,1.f}, {1.f,.41f,.05f}, {1.f,.15f,.59f}, FLinearColor::White };
		return Values[FMath::Clamp(Colour, 0, 4)];
	}

	int32 FPick::Hole(int32 Number) const
	{
		return Valid() ? Record->Holes.IndexOfByPredicate([Number](const FOTGHistoryHole& H) { return H.Number == Number; }) : INDEX_NONE;
	}

	int32 FPick::Score(int32 Number) const
	{
		const int32 I = Hole(Number);
		return I >= 0 && Record->Holes[I].Scores.IsValidIndex(Player) ? Record->Holes[I].Scores[Player].Strokes : -1;
	}

	bool Complete(const FOTGHistoryRound& R, int32 P)
	{
		if (!R.bFinished || !R.Players.IsValidIndex(P) || R.Format != TEXT("stroke") || !R.Holes.Num() || R.Holes.Num() != R.HolesPlanned) return false;
		TSet<int32> Seen;
		for (const auto& H : R.Holes)
		{
			if (!H.Scores.IsValidIndex(P) || H.Scores[P].Strokes <= 0 || H.Scores[P].bShared || Seen.Contains(H.Number)) return false;
			Seen.Add(H.Number);
		}
		return true;
	}

	FString Flags(const FOTGHistoryRound& R, int32 P)
	{
		TArray<FString> Tags;
		if (R.bBoost) Tags.Add(TEXT("boost"));
		if (R.Holes.ContainsByPredicate([P](const auto& H) { return H.Scores.IsValidIndex(P) && H.Scores[P].Mulligans; })) Tags.Add(TEXT("mulligan"));
		if (R.Holes.ContainsByPredicate([P](const auto& H) { return H.Scores.IsValidIndex(P) && H.Scores[P].bPicked; })) Tags.Add(TEXT("picked up"));
		if (R.Shots.ContainsByPredicate([P](const auto& S) { return S.Player == P && S.Source == TEXT("test"); })) Tags.Add(TEXT("test input"));
		return FString::Join(Tags, TEXT(", "));
	}

	bool Matches(const FPick& Pick, const FOTGRoundSetup& Setup, const UOTGCourseData& Course, const FString& PlayerTee)
	{
		if (!Pick.Valid() || Setup.Picked.Num() > 1 || Setup.Format != TEXT("stroke")) return false;
		const auto& R = *Pick.Record;
		const auto& Player = R.Players[Pick.Player];
		const FString Key = Setup.Picked.Num() ? Setup.Picked[0] : FString(TEXT("name:You"));
		if (R.CourseId != Course.CourseId || Player.Key() != Key || R.Pin != Setup.Pin ||
			(Player.Tee.IsEmpty() ? R.Tee : Player.Tee) != (PlayerTee.IsEmpty() ? Setup.Tee : PlayerTee)) return false;
		const int32 First = Setup.StartHole - 1;
		const int32 N = FMath::Min(Course.Holes.Num() - First, Setup.Holes == 9 ? 9 : Course.Holes.Num());
		if (First < 0 || R.Holes.Num() != N || !Complete(R, Pick.Player)) return false;
		for (int32 I = First; I < First + N; ++I)
			if (Pick.Score(Course.Holes[I].Number) <= 0) return false;
		return true;
	}

	bool Moved(const FPick& Pick, const UOTGCourseData& Course)
	{
		const auto& R = *Pick.Record;
		for (const auto& H : Course.Holes)
		{
			const int32 I = Pick.Hole(H.Number);
			if (I < 0) continue;
			const auto& Old = R.Holes[I];
			const FVector* T = AOTGRound::TeeSpot(H, R.Tee);
			const FVector* P = H.Pins.Find(R.Pin);
			const FVector& Pin = P ? *P : H.GreenCenter;
			if (H.Par != Old.Par || FVector2D(Pin.X-Old.Pin.X, Pin.Z-Old.Pin.Z).Size() > 2 ||
				(T && FVector2D(T->X-Old.Tee.X, T->Z-Old.Tee.Z).Size() > 5)) return true;
		}
		return false;
	}

	bool Better(const FPick& Pick, const FPick& Best)
	{
		if (!Pick.Valid() || !Complete(*Pick.Record, Pick.Player) || !Flags(*Pick.Record, Pick.Player).IsEmpty()) return false;
		if (!Best.Valid()) return true;
		const int32 A = Pick.Record->Strokes(Pick.Player), B = Best.Record->Strokes(Best.Player);
		return A < B || (A == B && Pick.Record->End > Best.Record->End);
	}

	void FResult::Add(int32 Yours, int32 Theirs, int32 HolePar)
	{
		if (Yours <= 0 || Theirs <= 0) return;
		You += Yours; Ghost += Theirs; Par += HolePar;
		if (Yours < Theirs) ++Won;
		else if (Yours > Theirs) ++Lost;
		else ++Tied;
		Lead.Add(Ghost - You);
	}

	FString FResult::Status(bool bMatch) const
	{
		const int32 D = Ghost - You;
		FString S = D ? FString::Printf(TEXT("%d stroke%s %s"), FMath::Abs(D), FMath::Abs(D) == 1 ? TEXT("") : TEXT("s"), D > 0 ? TEXT("ahead") : TEXT("behind")) : FString(TEXT("Even"));
		if (bMatch) S += Won == Lost ? FString(TEXT("  ·  All square")) : FString::Printf(TEXT("  ·  %d %s"), FMath::Abs(Won-Lost), Won > Lost ? TEXT("up") : TEXT("down"));
		return S;
	}

	bool Away(int32 Played, int32 Count, double NextDistance, double Yours, bool bHoled)
	{
		// You have the honour. After both drives, whoever is farther away plays.
		return Played < Count && (Played == 0 || bHoled || NextDistance > Yours + .01);
	}

	bool Position(const FOTGHistoryShot& Shot, double Time, FVector3f& At, int32& Through)
	{
		At = Shot.Rest;
		Through = 0;
		if (Shot.Points.Num() < 2 || Shot.Times.Num() != Shot.Points.Num() || Time >= Shot.Times.Last()) return false;
		while (Through + 1 < Shot.Times.Num() && Shot.Times[Through+1] <= Time) ++Through;
		if (Through + 1 >= Shot.Times.Num()) return false;
		const float Dt = Shot.Times[Through+1] - Shot.Times[Through];
		if (Dt <= 0) return false;
		At = FMath::Lerp(Shot.Points[Through], Shot.Points[Through+1], FMath::Clamp(float(Time-Shot.Times[Through])/Dt, 0.f, 1.f));
		return !At.ContainsNaN();
	}
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGGhostTest, "OpenTeeGolf.Round.Ghost",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FOTGGhostTest::RunTest(const FString&)
{
	using namespace otg::ghost;
	FPick Pick;
	TestTrue(TEXT("Simultaneous by default"),Pick.Options.Mode == EMode::Together);
	auto R = MakeShared<FOTGHistoryRound>();
	Pick.Record = R; Pick.Player = 0;
	auto* Course = NewObject<UOTGCourseData>();
	FOTGRoundSetup Setup;
	Setup.StartHole = 10; Setup.Holes = 9;
	Setup.CourseId = R->CourseId = Course->CourseId = TEXT("ghost-test");
	Setup.Picked.Add(TEXT("local"));
	R->Players.AddDefaulted_GetRef().Id = TEXT("local");
	R->Tee = Setup.Tee; R->Pin = Setup.Pin;
	R->Format = TEXT("stroke"); R->HolesPlanned = 9;
	for (int32 I=1; I<=18; ++I)
	{
		Course->Holes.AddDefaulted_GetRef().Number = I;
		if (I<10) continue;
		auto& H = R->Holes.AddDefaulted_GetRef();
		H.Number = I;
		H.Scores.AddDefaulted_GetRef().Strokes = 4;
	}
	TestFalse(TEXT("Unfinished"),Matches(Pick,Setup,*Course,{}));
	R->bFinished = true;
	TestTrue(TEXT("Back nine"),Matches(Pick,Setup,*Course,{}));
	TestFalse(TEXT("Player tee override"),Matches(Pick,Setup,*Course,TEXT("Red")));
	Setup.StartHole = 1;
	TestFalse(TEXT("Wrong nine"),Matches(Pick,Setup,*Course,{}));
	Setup.StartHole = 10;
	Setup.Picked[0] = TEXT("another");
	TestFalse(TEXT("Different player"),Matches(Pick,Setup,*Course,{}));
	Setup.Picked[0] = TEXT("local");
	R->Holes[0].Scores[0].bShared = true;
	TestFalse(TEXT("Team score"),Complete(*R,0));
	R->Holes[0].Scores[0].bShared = false;
	auto Old = MakeShared<FOTGHistoryRound>(*R);
	FPick Best = Pick; Best.Record = Old;
	Old->Holes[0].Scores[0].Strokes = 5;
	TestTrue(TEXT("Lower gross total"),Better(Pick,Best));
	R->Holes[0].Scores[0].Mulligans = 1;
	TestFalse(TEXT("Mulligan excluded"),Better(Pick,Best));
	R->Holes[0].Scores[0].Mulligans = 0;
	auto& Shot = R->Shots.AddDefaulted_GetRef();
	Shot.Source = TEXT("test");
	TestFalse(TEXT("Quick test excluded"),Better(Pick,Best));
	Shot.Source = TEXT("swing");
	TestTrue(TEXT("Swing meter allowed"),Better(Pick,Best));
	Shot.Penalty = 1;
	Shot.Rest = FVector3f(10,0,0);
	FVector3f At;
	int32 Through;
	TestFalse(TEXT("No trajectory"),Position(Shot,.5,At,Through));
	TestTrue(TEXT("Recorded result"),At.Equals(Shot.Rest));
	Shot.Points = {FVector3f::ZeroVector,FVector3f(5,5,0),Shot.Rest};
	Shot.Times = {0,1,2};
	TestTrue(TEXT("In flight"),Position(Shot,1.5,At,Through));
	TestTrue(TEXT("Recorded timing"),Through == 1 && At.Equals(FVector3f(7.5f,2.5f,0)));
	TestFalse(TEXT("Landed"),Position(Shot,2,At,Through));
	TestTrue(TEXT("Ghost tees off second"),Away(0,3,150,220,false));
	TestTrue(TEXT("Ghost farther away"),Away(1,3,90,80,false));
	TestFalse(TEXT("You farther away"),Away(2,3,10,80,false));
	TestTrue(TEXT("Play out"),Away(2,3,10,80,true));
	TestFalse(TEXT("Out of shots"),Away(3,3,10,80,true));
	FResult X;
	X.Add(4,5,4); X.Add(3,3,3); X.Add(-1,4,4); X.Add(6,4,4);
	TestTrue(TEXT("Only completed holes count"),X.Lead.Num()==3 && X.You==13 && X.Ghost==12 && X.Lead.Last()==-1 && X.Won==1 && X.Tied==1 && X.Lost==1);
	return true;
}
#endif
