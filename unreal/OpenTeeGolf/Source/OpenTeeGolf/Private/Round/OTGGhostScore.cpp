#include "Round/OTGRoundGhost.h"
#include "Round/OTGRound.h"
#include "Course/OTGCourseData.h"
#include "Course/OTGCourseSubsystem.h"
#include "Engine/GameInstance.h"
#include "UI/Hud/SOTGHud.h"
#include "UI/OTGUnits.h"
#include "App/OTGKeys.h"
#include "Dom/JsonObject.h"
#include "Misc/Base64.h"

// Snapshot the exact opponent. A newer round, or deleting the source, can't
// change an unfinished match. Only the live player's shots go to History.
void FOTGRoundGhost::Save(const TSharedPtr<FJsonObject>& State) const
{
	if (!Active()) return;
	auto G = MakeShared<FJsonObject>();
	G->SetStringField(TEXT("record"), FBase64::Encode(otg::history::Encode(*Pick.Record)));
	G->SetStringField(TEXT("title"),Pick.Title);
	G->SetNumberField(TEXT("player"),Pick.Player);
	// In simultaneous mode the live shot has already counted, even if the
	// recording is still rolling. Turns resume from the next unplayed swing.
	G->SetNumberField(TEXT("played"),Played + (bFlying && Pick.Options.Mode == otg::ghost::EMode::Together ? 1 : 0));
	const auto& O = Pick.Options;
	G->SetNumberField(TEXT("mode"),int32(O.Mode));
	G->SetNumberField(TEXT("colour"),O.Colour);
	G->SetNumberField(TEXT("opacity"),O.Opacity);
	G->SetNumberField(TEXT("speed"),O.Speed);
	G->SetBoolField(TEXT("visible"),O.bVisible);
	G->SetBoolField(TEXT("trail"),O.bTrail);
	G->SetBoolField(TEXT("map"),O.bMap);
	G->SetBoolField(TEXT("compare"),O.bCompare);
	G->SetBoolField(TEXT("markers"),O.bMarkers);
	G->SetBoolField(TEXT("match"),O.bMatch);
	G->SetBoolField(TEXT("follow"),O.bFollow);
	G->SetBoolField(TEXT("weather"),O.bWeather);
	State->SetObjectField(TEXT("ghost"),G);
}

static otg::ghost::FPick ReadGhost(const TSharedPtr<FJsonObject>& State)
{
	const TSharedPtr<FJsonObject>* Obj = nullptr;
	if (!State->TryGetObjectField(TEXT("ghost"),Obj)) return {};
	const auto& G = *Obj;
	FString Data;
	TArray<uint8> Bytes;
	auto Rec = MakeShared<FOTGHistoryRound>();
	otg::ghost::FPick X;
	if (!G->TryGetStringField(TEXT("record"),Data) || !FBase64::Decode(Data,Bytes) ||
		!otg::history::Decode(Bytes,*Rec) || !G->TryGetNumberField(TEXT("player"),X.Player) || !otg::ghost::Complete(*Rec,X.Player)) return {};
	X.Record = Rec;
	G->TryGetStringField(TEXT("title"),X.Title);
	auto& O = X.Options;
	int32 Mode = 0;
	G->TryGetNumberField(TEXT("mode"),Mode);
	O.Mode = otg::ghost::EMode(FMath::Clamp(Mode,0,2));
	G->TryGetNumberField(TEXT("colour"),O.Colour);
	O.Colour = FMath::Clamp(O.Colour,0,4);
	G->TryGetNumberField(TEXT("opacity"),O.Opacity);
	O.Opacity = FMath::Clamp(O.Opacity,30,100);
	G->TryGetNumberField(TEXT("speed"),O.Speed);
	O.Speed = FMath::Clamp(O.Speed,1,4);
	G->TryGetBoolField(TEXT("visible"),O.bVisible);
	G->TryGetBoolField(TEXT("trail"),O.bTrail);
	G->TryGetBoolField(TEXT("map"),O.bMap);
	G->TryGetBoolField(TEXT("compare"),O.bCompare);
	G->TryGetBoolField(TEXT("markers"),O.bMarkers);
	G->TryGetBoolField(TEXT("match"),O.bMatch);
	G->TryGetBoolField(TEXT("follow"),O.bFollow);
	G->TryGetBoolField(TEXT("weather"),O.bWeather);
	return X;
}

void FOTGRoundGhost::Load(const TSharedPtr<FJsonObject>& State)
{
	if (!Round->Turns.Game->Single()) return;
	auto X = ReadGhost(State);
	if (otg::ghost::Matches(X,Round->Setup_,*Round->Data,Round->Turns.Game->Players[0].Tee)) Pick = MoveTemp(X);
}

void FOTGRoundGhost::Restore(const TSharedPtr<FJsonObject>& State)
{
	if (!Active()) return;
	const TSharedPtr<FJsonObject>* Obj = nullptr;
	if (!State->TryGetObjectField(TEXT("ghost"),Obj)) return;
	(*Obj)->TryGetNumberField(TEXT("played"),Played);
	Played = FMath::Clamp(Played,0,Shots.Num());
	Place();
}

otg::ghost::FResult FOTGRoundGhost::Result() const
{
	otg::ghost::FResult X;
	for (const auto& H : Round->History.Rec.Holes)
		if (H.Scores.Num()) X.Add(H.Scores[0].Strokes,Pick.Score(H.Number),H.Par);
	return X;
}

FString FOTGRoundGhost::News() const
{
	const auto& H = Round->History.Rec;
	if (!H.Holes.IsValidIndex(Round->History.CurHole)) return FString();
	const auto& Hole = H.Holes[Round->History.CurHole];
	if (!Hole.Scores.Num()) return FString();
	const int32 A = Hole.Scores[0].Strokes, B = Pick.Score(Hole.Number);
	return FString::Printf(TEXT("You %d  ·  Ghost %d  ·  %s\n%s"),A,B,
		A == B ? TEXT("Tied hole") : A < B ? TEXT("Hole won") : TEXT("Hole lost"),*Result().Status(Pick.Options.bMatch));
}

// The farther ball can play twice before the other moves. Compare the last
// live swing only to the same physical swing, never to a later approach or to
// a shot the ghost hasn't played yet. Penalties and given putts have no swing.
static int32 GhostComparison(const FOTGRoundHistory& H, const TArray<int32>& Shots, int32 Played)
{
	if (H.CurHole < 0 || !H.Rec.Shots.Num() || H.Rec.Shots.Last().Hole != H.CurHole) return INDEX_NONE;
	int32 Count = 0;
	for (const auto& S : H.Rec.Shots) if (S.Hole == H.CurHole) ++Count;
	return Count <= Played && Shots.IsValidIndex(Count-1) ? Shots[Count-1] : INDEX_NONE;
}

void FOTGRoundGhost::Standings()
{
	if (!Active() || !Round->Hud) return;
	const auto X = Result();
	const auto& O = Pick.Options;
	auto Rel = [](int32 V){ return V ? FString::Printf(TEXT("%+d"), V) : FString(TEXT("E")); };
	const FLinearColor State = X.You == X.Ghost ? FLinearColor::White : X.You < X.Ghost ? FLinearColor(.25f,.9f,.45f) : FLinearColor(1,.32f,.23f);
	FString Title = TEXT("GHOST   /   ") + Pick.Title.ToUpper();
	FString Note = X.Lead.Num() ? X.Status(O.bMatch) + FString::Printf(TEXT("   ·   Thru %d"),X.Lead.Num()) : FString(TEXT("Opening hole"));
	TArray<FOTGStanding> Rows;
	Rows.Add({TEXT("You"),Rel(X.You-X.Par),FString::FromInt(X.You),State});
	Rows.Add({TEXT("Ghost"),Rel(X.Ghost-X.Par),FString::FromInt(X.Ghost),O.Ink()});
	if (Waiting()) Note += TEXT("\nGhost playing   ·   ") + otg::keys::Names(TEXT("continue")) + TEXT(" to skip");
	else if (O.Mode == otg::ghost::EMode::Turns && Round->Phase == AOTGRound::EPhase::Ready) Note += TEXT("\nYour turn");
	const auto& H = Round->History;
	const bool bShowShot = O.bCompare && O.Mode != otg::ghost::EMode::Score && !bFlying &&
		(Round->Phase == AOTGRound::EPhase::Ready || Round->Phase == AOTGRound::EPhase::Resting);
	Paired = bShowShot ? GhostComparison(H,Shots,Played) : INDEX_NONE;
	if (Pick.Record->Shots.IsValidIndex(Paired))
	{
		const auto& A = H.Rec.Shots.Last();
		const auto& B = Pick.Record->Shots[Paired];
		auto Pair = [&](const FString& Name, float L, float R, bool bPutt)
		{
			Rows.Add({Name,bPutt ? Round->Putt(L) : Round->Len(L), bPutt ? Round->Putt(R) : Round->Len(R),O.Ink()});
		};
		Rows.Add({FString::Printf(TEXT("Swing %d"),Shots.IndexOfByKey(Paired)+1),TEXT("You"),TEXT("Ghost"),O.Ink()});
		if (!A.IsPutt() && !B.IsPutt()) Pair(TEXT("Carry"),A.Carry,B.Carry,false);
		Pair(A.IsPutt() ? TEXT("Putt") : TEXT("Total"),A.Total,B.Total,A.IsPutt() && B.IsPutt());
		Pair(TEXT("To pin"),A.ToPin,B.ToPin,A.ToPin < 15 && B.ToPin < 15);
		if (B.Penalty) Note += B.End == EOTGShotEnd::Water ? TEXT("\nGhost in water  +1") : TEXT("\nGhost out of bounds  +1");
		else if (FMath::Abs(A.ToPin-B.ToPin) > .1f) Note += TEXT("\n") + Round->Len(FMath::Abs(A.ToPin-B.ToPin)) + (A.ToPin < B.ToPin ? TEXT(" closer") : TEXT(" farther"));
	}
	if (bShowShot && Played && Played == Shots.Num())
		Note += FString::Printf(TEXT("\nGhost finished in %d"),Pick.Score(Round->Hole().Number));
	Round->Hud->SetStandings(Title,Rows,Note);
}

void FOTGRoundGhost::Card(FOTGCard& Out)
{
	if (!Out.Sides.Num()) return;
	const auto X = Result();
	Out.Sides[0].Name = TEXT("You");
	TArray<int32> Other;
	for (int32 I=0; I<Out.Holes.Num(); ++I)
		Other.Add(Out.Sides[0].Scores.IsValidIndex(I) && Out.Sides[0].Scores[I]>0 ? Pick.Score(Round->Data->Holes[I].Number) : -1);
	Out.Sides.Add({TEXT("Ghost"),Pick.Options.Ink(),Other,{}});
	Out.Format = Pick.Title + TEXT("  ·  ") + Pick.Record->WhenText(true);
	Out.Summary = X.Status(Pick.Options.bMatch) + FString::Printf(TEXT("    /    %d won    %d tied    %d lost"), X.Won,X.Tied,X.Lost);
	Out.GhostLead = X.Lead;
	if (!Out.bFinal) return;
	const auto& Rec = Round->History.Rec;
	const bool bComplete = otg::ghost::Complete(Rec,0);
	if (bComplete && otg::ghost::Flags(Rec,0).IsEmpty())
	{
		bool bBest = true;
		for (const auto& File : otg::history::List())
		{
			if (File.Path == Round->History.Path || File.Rec->Start == Rec.Start) continue;
			otg::ghost::FPick Prev;
			Prev.Record = File.Rec;
			Prev.Player = Prev.Record->PlayerOf(Rec.Players[0].Key());
			if (otg::ghost::Matches(Prev,Round->Setup_,*Round->Data,Rec.Players[0].Tee) &&
				otg::ghost::Flags(*Prev.Record,Prev.Player).IsEmpty() && Prev.Record->Strokes(Prev.Player) <= X.You)
			{ bBest = false; break; }
		}
		if (bBest) Out.Format += TEXT("    /    NEW PERSONAL BEST");
	}
	if (!bComplete) Out.Summary = TEXT("Played holes only   ·   ") + Out.Summary;
	else Out.Summary = FString::Printf(TEXT("%d – %d    /    "),X.You,X.Ghost) + Out.Summary;
	TWeakObjectPtr<AOTGRound> Weak(Round);
	Out.Actions.Emplace(bDetails ? TEXT("Hide comparison") : TEXT("View comparison"),[Weak]()
	{
		if (auto* R = Weak.Get()) { R->Ghost.bDetails = !R->Ghost.bDetails; R->HudView.ShowScorecard(true); }
	});
	Out.Actions.Emplace(TEXT("Play again"),[Weak]()
	{
		if (auto* R = Weak.Get())
			if (auto* C = R->GetGameInstance()->GetSubsystem<UOTGCourseSubsystem>())
			{
				C->PendingSetup = R->Setup_;
				auto& Next = C->PendingSetup.Opponent;
				Next = R->Ghost.Pick;
				const auto& Finished = R->History.Rec;
				if (otg::ghost::Complete(Finished,0) && (Next.Title == TEXT("Previous round") ||
					(Next.Title == TEXT("Personal best") && otg::ghost::Flags(Finished,0).IsEmpty() && Finished.Strokes(0) < Next.Record->Strokes(Next.Player))))
				{
					Next.Record = MakeShared<FOTGHistoryRound>(Finished);
					Next.Player = 0;
				}
				C->bHasPendingSetup = true;
				C->PlayCourse(R->Data->CourseId);
			}
	});
	Out.Actions.Emplace(TEXT("Main menu"),[Weak](){ if (Weak.IsValid()) Weak->QuitToMenu(); });
	if (!bDetails) return;
	const auto A = otg::history::Stats(Rec,0), B = otg::history::Stats(*Pick.Record,Pick.Player);
	auto Line = [](const TCHAR* Name, const otg::history::FStats& S)
	{
		const FString Drive = S.Drives ? otg::units::Distance(S.DriveSum/S.Drives) : FString(TEXT("–"));
		return FString::Printf(TEXT("%s    Fairways %d/%d    Greens %d/%d    Putts %d    Drive %s    Penalties %d"),Name,S.Fairways,S.FairwayChances,S.Gir,S.Holes,S.Putts,*Drive,S.Penalties);
	};
	Out.GhostStats = Line(TEXT("You"),A)+TEXT("\n")+Line(TEXT("Ghost"),B);
	if (A.bSg && B.bSg && A.SgHoles == B.SgHoles)
		Out.GhostStats += FString::Printf(TEXT("\nStrokes gained vs ghost    Tee %+.1f    Approach %+.1f    Short %+.1f    Putting %+.1f"), A.SgTee-B.SgTee,A.SgApproach-B.SgApproach,A.SgShort-B.SgShort,A.SgPutt-B.SgPutt);
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGGhostSaveTest, "OpenTeeGolf.Round.GhostSave",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FOTGGhostSaveTest::RunTest(const FString&)
{
	FOTGRoundHistory Live;
	Live.CurHole = 1;
	Live.Rec.Shots.AddDefaulted_GetRef().Hole = 0;
	auto& Drive = Live.Rec.Shots.AddDefaulted_GetRef();
	Drive.Hole = 1;
	Drive.Penalty = 1;
	const TArray<int32> Swings = {4,7};
	TestEqual(TEXT("No preview before ghost drive"),GhostComparison(Live,Swings,0),INDEX_NONE);
	TestEqual(TEXT("Two ghost swings still compare drives"),GhostComparison(Live,Swings,2),4);
	Live.Rec.Shots.AddDefaulted_GetRef().Hole = 1;
	TestEqual(TEXT("No preview of ghost approach"),GhostComparison(Live,Swings,1),INDEX_NONE);
	TestEqual(TEXT("Penalty does not shift comparison"),GhostComparison(Live,Swings,2),7);
	const auto State = MakeShared<FJsonObject>();
	TestFalse(TEXT("Ordinary unfinished round"), ReadGhost(State).Valid());
	FOTGRoundGhost G;
	auto R = MakeShared<FOTGHistoryRound>();
	R->Format = TEXT("stroke"); R->bFinished = true; R->HolesPlanned = 1;
	R->Players.AddDefaulted_GetRef().Name = TEXT("You");
	auto& H = R->Holes.AddDefaulted_GetRef();
	H.Number = 10;
	H.Scores.AddDefaulted_GetRef().Strokes = 4;
	R->Shots.SetNum(3);
	R->Shots[1].Start = FVector3f(12,0,30);
	G.Pick.Record = R; G.Pick.Player = 0;
	G.Pick.Options.bMatch = true; G.Pick.Options.Speed = 4;
	G.Played = 1; G.bFlying = true;
	G.Save(State);
	FOTGRoundGhost Restored;
	Restored.Shots = {0,1,2};
	Restored.Pick = ReadGhost(State);
	Restored.Restore(State);
	TestTrue(TEXT("Simultaneous swing already paired"),Restored.Played == 2);
	G.Pick.Options.Mode = otg::ghost::EMode::Turns;
	G.Save(State);
	Restored.Pick = ReadGhost(State);
	Restored.Restore(State);
	TestTrue(TEXT("Turn still due"),Restored.Played == 1 && Restored.At.Equals(R->Shots[1].Start));
	TestTrue(TEXT("Match settings"),Restored.Pick.Options.bMatch && Restored.Pick.Options.Speed == 4 && Restored.Pick.Options.Mode == otg::ghost::EMode::Turns);
	H.Scores[0].Strokes = 6;
	TestEqual(TEXT("Isolated score snapshot"), Restored.Pick.Score(10),4);
	return true;
}
#endif
