#include "UI/Menus/SOTGMainMenu.h"
#include "UI/Menus/OTGGhostOptions.h"
#include "Misc/MessageDialog.h"
#include "UI/Menus/SOTGMenuStyle.h"

void SOTGMainMenu::Challenge(TSharedPtr<const FOTGHistoryRound> Rec, int32 P, const FString& Path)
{
	if (!Rec || !otg::ghost::Complete(*Rec,P)) return;
	const auto& Player = Rec->Players[P];
	const auto* C = Courses() ? Courses()->LoadCourse(Rec->CourseId) : nullptr;
	const int32 First = C ? C->Holes.IndexOfByPredicate([&](const FOTGHole& H){ return Rec->Holes.ContainsByPredicate([&](const auto& X){ return X.Number == H.Number; }); }) : -1;
	FOTGRoundSetup Want = Setup;
	Want.Picked.Reset();
	if (!Player.Id.IsEmpty()) Want.Picked.Add(Player.Id);
	Want.CourseId = Rec->CourseId;
	Want.Format = TEXT("stroke");
	Want.StartHole = First + 1;
	Want.Holes = Rec->Holes.Num() == 9 ? 9 : 18;
	Want.Tee = Player.Tee.IsEmpty() ? Rec->Tee : Player.Tee;
	Want.Pin = Rec->Pin;
	const auto* Profile = Profiles.FindByPredicate([&](const auto& X){ return X.Id == Player.Id; });
	otg::ghost::FPick Pick;
	Pick.Record = Rec; Pick.Player = P;
	if (First < 0 || (!Player.Id.IsEmpty() && !Profile) || !otg::ghost::Matches(Pick, Want, *C, Profile ? Profile->Tee : FString()))
	{
		FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(TEXT("This round needs the original course, holes and player. Check the player's tee override too.")));
		return;
	}
	Setup = Want;
	GhostChoice = TEXT("Choose round");
	GhostFile = Path;
	bGhostPreview = true;
	OpenPlay(EPlayView::Setup);
}

TSharedRef<SWidget> SOTGMainMenu::GhostPanel(UOTGCourseData* Course)
{
	using namespace otg::ghost;
	auto V = SNew(SVerticalBox);
	auto& Pick = Setup.Opponent;
	Pick.Record.Reset();
	Pick.Player = INDEX_NONE;
	if (!Course || Setup.Format != TEXT("stroke") || Setup.Picked.Num() > 1)
	{
		GhostChoice = TEXT("Off");
		return Para(TEXT("Choose stroke play with one player to play a ghost."), 13, Dim);
	}
	const TArray<FString> Choices = { TEXT("Off"), TEXT("Previous round"), TEXT("Personal best"), TEXT("Choose round") };
	V->AddSlot().AutoHeight()[Dropdown(Choices, GhostChoice, [](const FString& X){ return X; },
		[this](const FString& X){ GhostChoice = X; GhostFile.Reset(); bGhostPreview = false; Rebuild(); },15)];
	if (GhostChoice == Choices[0]) return V;

	const FString Key = Setup.Picked.Num() ? Setup.Picked[0] : FString(TEXT("name:You"));
	const auto* Profile = Profiles.FindByPredicate([&](const auto& X){ return X.Id == Key; });
	const FString Tee = Profile ? Profile->Tee : FString();
	TMap<FString,FString> Labels;
	TArray<FString> Files;
	FPick Best, Previous, Chosen;
	for (const auto& Saved : otg::history::List())
	{
		FPick X;
		X.Record = Saved.Rec;
		X.Player = X.Record->PlayerOf(Key);
		if (!Matches(X, Setup, *Course, Tee)) continue;
		if (!Previous.Valid() || X.Record->End > Previous.Record->End) Previous = X;
		if (Better(X, Best)) Best = X;
		Files.Add(Saved.Path);
		Labels.Add(Saved.Path, FString::Printf(TEXT("%s   ·   %d"), *X.Record->WhenText(true), X.Record->Strokes(X.Player)));
		if (!Chosen.Valid() || Saved.Path == GhostFile) Chosen = X;
	}
	const bool bChoose = GhostChoice == Choices[3];
	if (bChoose && Files.Num())
	{
		if (!Files.Contains(GhostFile)) GhostFile = Files[0];
		V->AddSlot().AutoHeight().Padding(0,8)[Dropdown(Files, GhostFile, [Labels](const FString& X){ return Labels.FindRef(X); },
			[this](const FString& X){ GhostFile = X; Rebuild(); },14)];
	}
	const FPick& Found = bChoose ? Chosen : GhostChoice == Choices[2] ? Best : Previous;
	if (!Found.Valid())
	{
		V->AddSlot().AutoHeight().Padding(0,8)[Para(Files.Num() ? TEXT("No qualifying best yet. Choose a round to include test input, boosts, pickups or mulligans.") :
			TEXT("Finish a stroke play round with this player, course, tees, pins and set of holes to unlock a ghost."),13,Soft)];
		return V;
	}
	Pick.Record = Found.Record;
	Pick.Player = Found.Player;
	Pick.Title = bChoose ? TEXT("Saved round") : GhostChoice;
	const auto& R = *Pick.Record;
	const int32 P = Pick.Player;
	const auto Stats = otg::history::Stats(R,P);
	const FString Tags = Flags(R,P);
	auto Note = [&](const FString& S, const FLinearColor& C){ V->AddSlot().AutoHeight().Padding(0,6,0,1)[Para(S,13,C)]; };
	Note(FString::Printf(TEXT("%s  ·  %s  ·  %d strokes (%+d)"), *R.Players[P].Name, *R.WhenText(true), Stats.Strokes, Stats.ToPar()), Pick.Options.Ink());
	Note(FString::Printf(TEXT("%s tees  ·  %s pins  ·  %s\nFairways %d/%d   Greens %d/%d   Putts %d"), *(Tee.IsEmpty() ? Setup.Tee : Tee), *R.Pin, *R.WeatherLabel, Stats.Fairways, Stats.FairwayChances, Stats.Gir, Stats.Holes, Stats.Putts), Soft);
	if (!Tags.IsEmpty()) Note(TEXT("Outside personal bests — ") + Tags, Gold);
	if (R.bAutoPutt != Setup.bAutoPutt || R.bGimmes != (Setup.bGimmes && !Setup.bAutoPutt)) Note(TEXT("Different putting rules. Ghost keeps its original score."),Gold);
	if (Moved(Pick,*Course)) Note(TEXT("The course has changed. Recorded shots may miss the new tees or pins."),Gold);
	V->AddSlot().AutoHeight().Padding(0,8)[Button(bGhostPreview ? TEXT("Hide scorecard") : TEXT("View scorecard"),[this](){ bGhostPreview = !bGhostPreview; Rebuild(); },13)];
	if (bGhostPreview)
	{
		int32 Sub = 0;
		TArray<FString> Line;
		for (int32 I=0; I<R.Holes.Num(); ++I)
		{
			const auto& H = R.Holes[I];
			Sub += H.Scores[P].Strokes;
			Line.Add(FString::FromInt(H.Scores[P].Strokes));
			if (Line.Num() == 9 || I == R.Holes.Num()-1)
			{
				Note(FString::Printf(TEXT("Holes %d–%d    %s    ·    %d"),R.Holes[I-Line.Num()+1].Number,H.Number,*FString::Join(Line,TEXT("  ")),Sub),Ink);
				Line.Reset(); Sub = 0;
			}
		}
	}
	V->AddSlot().AutoHeight()[Controls(Pick.Options, [this](){ Rebuild(); }, true)];
	if (Pick.Options.bWeather) Note(TEXT("Uses the first recorded shot on each hole. Older rounds use approximate weather."), Dim);
	return V;
}
