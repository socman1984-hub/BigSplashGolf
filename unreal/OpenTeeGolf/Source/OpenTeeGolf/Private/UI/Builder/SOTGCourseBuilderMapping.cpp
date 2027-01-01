// A course the map has no holes for (see SOTGCourseBuilder.h): "Map it with Claude" opens the player's Claude app on
// the request (SOTGClaudeStart), which marks the greens, tees, fairways and bunkers on the aerial photo through the
// helper's tools and puts the holes in order by the scorecard (lib/mapping.js). Meanwhile the card says how far it has
// got; then it shows the map, every hole's length beside the scorecard's, the doubtful ones marked. Holes the wrong way
// round are swapped here. Nothing is built before the player presses Build.

#include "UI/Builder/SOTGCourseBuilder.h"

#include "UI/OTGUi.h"
#include "UI/SOTGClaudeStart.h"
#include "Course/OTGTextures.h"
#include "App/OTGHelperSubsystem.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Engine/Texture2D.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

using namespace otg::ui;

// How the picked course's map stands asked for, or changed: the answer is how it stands then
void SOTGCourseBuilder::MappingCall(const TCHAR* Verb, const TCHAR* What, const TSharedPtr<FJsonObject>& Body)
{
	UOTGHelperSubsystem* H = Helper();
	MappingAt = 0;
	if (!H || !Courses.IsValidIndex(Picked)) return;
	const FOTGMapCourse& M = Courses[Picked];
	FString Text;
	if (Body.IsValid()) FJsonSerializer::Serialize(Body.ToSharedRef(), TJsonWriterFactory<>::Create(&Text));
	const int32 Serial = ++MappingSerial, I = Picked;
	TWeakPtr<SOTGCourseBuilder> Weak = SharedThis(this);
	H->Request(Verb, FString::Printf(TEXT("/api/helper/mapping%s?type=%s&id=%lld"), What, *M.OsmType, M.OsmId), Text,
		[Weak, Serial, I](int32 Code, TSharedPtr<FJsonValue> J, const FString&) {
			const TSharedPtr<SOTGCourseBuilder> S = Weak.Pin();
			if (!S.IsValid() || S->MappingSerial != Serial || S->Picked != I) return;
			const TSharedPtr<FJsonObject> O = Code == 200 && J.IsValid() ? J->AsObject() : nullptr;
			if (!O.IsValid())
			{
				// (the helper busy or starting: again soon, if there is something to wait for)
				if (S->Mapping.State == TEXT("open")) S->MappingAt = FPlatformTime::Seconds() + 6;
				return;
			}
			FMapping N;
			O->TryGetStringField(TEXT("state"), N.State);
			O->TryGetStringField(TEXT("picture"), N.Picture);
			O->TryGetStringField(TEXT("error"), N.Error);
			O->TryGetStringField(TEXT("summary"), N.Summary);
			O->TryGetBoolField(TEXT("preparing"), N.bPreparing);
			O->TryGetNumberField(TEXT("greens"), N.Greens); O->TryGetNumberField(TEXT("tees"), N.Tees);
			O->TryGetNumberField(TEXT("fairways"), N.Fairways); O->TryGetNumberField(TEXT("bunkers"), N.Bunkers);
			O->TryGetNumberField(TEXT("card"), N.Card);
			const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
			if (O->TryGetArrayField(TEXT("holes"), L)) for (const TSharedPtr<FJsonValue>& V : *L)
			{
				const TSharedPtr<FJsonObject> Q = V->AsObject();
				if (!Q.IsValid()) continue;
				FMapping::FHole& Hole = N.Holes.AddDefaulted_GetRef();
				Q->TryGetNumberField(TEXT("number"), Hole.Number); Q->TryGetNumberField(TEXT("par"), Hole.Par);
				Q->TryGetNumberField(TEXT("yards"), Hole.Yards); Q->TryGetNumberField(TEXT("card"), Hole.Card);
				Q->TryGetStringField(TEXT("why"), Hole.Why);
			}
			FMapping& Was = S->Mapping;
			const bool bMade = Was.State != N.State || Was.Picture != N.Picture || Was.Error != N.Error || Was.Ready() != N.Ready();
			if (N.Ready() && !N.Picture.IsEmpty())
			{
				if (Was.Picture == N.Picture && Was.Brush.IsValid()) { N.Tex = MoveTemp(Was.Tex); N.Brush = Was.Brush; }
				else if (UTexture2D* T = otg::LoadTexture(N.Picture, otg::ETexKind::Photo, 2048, GetTransientPackage()))
				{
					N.Tex.Reset(T);
					N.Brush = MakeShared<FSlateBrush>();
					N.Brush->SetResourceObject(T);
					N.Brush->ImageSize = FVector2D(T->GetSizeX(), T->GetSizeY());
				}
			}
			const TSharedPtr<FSlateBrush> Old = Was.Brush;   // (drawn until the page is made again)
			TStrongObjectPtr<UTexture2D> OldTex = MoveTemp(Was.Tex);
			Was = MoveTemp(N);
			// (waiting for Claude, and while it puts something right the finished map may change too)
			if (Was.State == TEXT("open") || Was.State == TEXT("ready")) S->MappingAt = FPlatformTime::Seconds() + (Was.State == TEXT("open") ? 4 : 8);
			if (S->MapStart.IsValid()) S->MapStart->SetGoing(Was.State == TEXT("open") && Was.Greens + Was.Tees + Was.Fairways > 0);
			if (!bMade) return;
			// (begun before: its card needs what's mapped there, which is looked at when asked)
			if (Was.State != TEXT("none") && !S->Checked.IsValid() && !S->bChecking && S->Courses[I].BuiltId.IsEmpty()) S->Check();
			S->Rebuild();
			if (S->AskWhat == TEXT("map")) S->ShowMapping();
		});
}

// The button pressed: the helper gets the photo while Claude starts
void SOTGCourseBuilder::OpenMapping()
{
	if (!Courses.IsValidIndex(Picked)) return;
	const TSharedRef<FJsonObject> B = MakeShared<FJsonObject>();
	B->SetStringField(TEXT("name"), Courses[Picked].Name);
	B->SetStringField(TEXT("location"), Courses[Picked].Location);
	MappingCall(TEXT("POST"), TEXT(""), B);
}

// The button that opens Claude on it (kept as the page is made again)
void SOTGCourseBuilder::MakeMapStart()
{
	if (!MapStart.IsValid())
	{
		MapStart = SNew(SOTGClaudeStart).Course(Courses[Picked].Name + (Courses[Picked].Location.IsEmpty() ? FString() : TEXT(", ") + Courses[Picked].Location)).Width(390.f).Mapping(true).HideIdle(bSteps);
		MapStart->OnPress = [this]() { OpenMapping(); };
		MapStart->SetGoing(Mapping.State == TEXT("open") && Mapping.Greens + Mapping.Tees + Mapping.Fairways > 0);
	}
}

// How far Claude has got
FString SOTGCourseBuilder::MappingSaid() const
{
	const FMapping& Q = Mapping;
	if (Q.Greens + Q.Tees + Q.Fairways + Q.Bunkers == 0) return FString(Q.bPreparing ? TEXT("Getting the aerial photo. Nothing marked yet.") : TEXT("Waiting for Claude. Nothing marked yet."));
	return FString::Printf(TEXT("Marked so far: %d greens, %d tees, %d fairways, %d bunkers. %s"), Q.Greens, Q.Tees, Q.Fairways, Q.Bunkers,
		Q.Card ? TEXT("The scorecard is in.") : TEXT("No scorecard yet."));
}

// Every hole's number, to swap with another, its length and the scorecard's
void SOTGCourseBuilder::MappingHoles(const TSharedRef<SVerticalBox>& V)
{
	TArray<FString> Numbers;
	for (const FMapping::FHole& Q : Mapping.Holes) Numbers.Add(FString::FromInt(Q.Number));
	for (const FMapping::FHole& Q : Mapping.Holes)
	{
		const int32 N = Q.Number;
		V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).MinDesiredWidth(62)[Dropdown(Numbers, FString::FromInt(N), [](const FString& K) { return K; }, [this, N](const FString& K) {
				if (FCString::Atoi(*K) == N) return;
				const TSharedRef<FJsonObject> B = MakeShared<FJsonObject>();
				B->SetNumberField(TEXT("a"), N);
				B->SetNumberField(TEXT("b"), FCString::Atoi(*K));
				MappingCall(TEXT("POST"), TEXT("/swap"), B);
			}, 12)]]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(10, 0, 0, 0)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(FString::Printf(TEXT("Par %d, %d yards%s"), Q.Par, Q.Yards, Q.Card ? *FString::Printf(TEXT(" (card %d)"), Q.Card) : TEXT("")), 12, Ink)]
				+ SVerticalBox::Slot().AutoHeight()[Q.Why.IsEmpty() ? SNullWidget::NullWidget
					: StaticCastSharedRef<SWidget>(SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Gold).WrapTextAt(290).Text(FText::FromString(TEXT("Check this one: ") + Q.Why)))]
			]
		];
	}
}

void SOTGCourseBuilder::MappingOver(const TSharedRef<SVerticalBox>& V)
{
	auto Say = [&](const FString& T, const FLinearColor& C = Soft, int32 Size = 12, float Up = 4) {
		V->AddSlot().AutoHeight().Padding(0, Up, 0, 0)[SNew(STextBlock).Font(Font(Size)).ColorAndOpacity(C).WrapTextAt(400).Text(FText::FromString(T))];
	};
	if (bMappingAsk)
	{
		Say(TEXT("Start over? Everything marked on this course is thrown away."), Gold, 12, 8);
		V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Yes, start over"), [this]() { bMappingAsk = false; MapStart.Reset(); MappingCall(TEXT("DELETE")); }, 12)]
			+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Keep it"), [this]() { bMappingAsk = false; Rebuild(); }, 12, true)]
		];
	}
	else V->AddSlot().AutoHeight().Padding(0, 6, 0, 0).HAlign(HAlign_Left)[Button(TEXT("Start over"), [this]() { bMappingAsk = true; Rebuild(); }, 11)];
}

void SOTGCourseBuilder::MappingBox(const TSharedRef<SVerticalBox>& V)
{
	bool bUnmapped = false;
	if (Checked.IsValid()) Checked->TryGetBoolField(TEXT("unmapped"), bUnmapped);
	if (!bUnmapped && (Mapping.State.IsEmpty() || Mapping.State == TEXT("none"))) return;
	auto Say = [&](const FString& T, const FLinearColor& C = Soft, int32 Size = 12, float Up = 4) {
		V->AddSlot().AutoHeight().Padding(0, Up, 0, 0)[SNew(STextBlock).Font(Font(Size)).ColorAndOpacity(C).WrapTextAt(400).Text(FText::FromString(T))];
	};
	const bool bReady = Mapping.Ready(), bOpen = Mapping.State == TEXT("open");
	V->AddSlot().AutoHeight().Padding(0, 14, 0, 0)[Text(bReady ? TEXT("THE MAP CLAUDE MADE") : TEXT("NO HOLES ON THE MAP"), 13, Gold, "Bold")];
	MakeMapStart();
	if (!bReady)
	{
		if (bOpen)
		{
			// (the counts as they come, without the page made again)
			V->AddSlot().AutoHeight().Padding(0, 4, 0, 6)[SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Ink).WrapTextAt(400).Text_Lambda([this]() {
				return FText::FromString(MappingSaid());
			})];
			if (!Mapping.Error.IsEmpty()) Say(TEXT("The aerial photo didn't come: ") + Mapping.Error + TEXT(" Press the button again."), Warn);
		}
		else Say(TEXT("Claude can map it from the aerial photo: the greens, tees, fairways and bunkers. It looks for the scorecard on the web to work out which hole is which. You look at the map here before anything is built."), Ink, 12);
		V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[MapStart.ToSharedRef()];
		if (!bOpen) Say(TEXT("Needs the Claude app and your own Claude plan."), Soft, 11);
		return;
	}
	if (!Mapping.Summary.IsEmpty()) Say(Mapping.Summary, Ink);
	if (Mapping.Brush.IsValid())
	{
		const FVector2D Size = Mapping.Brush->ImageSize;
		V->AddSlot().AutoHeight().Padding(0, 8, 0, 0).HAlign(HAlign_Left)
		[
			SNew(SButton).ButtonStyle(&ButtonStyle(false)).ContentPadding(FMargin(3)).ToolTipText(FText::FromString(TEXT("See it bigger")))
			.OnClicked_Lambda([this]() { AskWhat = TEXT("map"); ShowMapping(); return FReply::Handled(); })
			[SNew(SBox).WidthOverride(380).HeightOverride(float(FMath::Clamp(380.0 * Size.Y / FMath::Max(1.0, Size.X), 140.0, 480.0)))
				[SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SImage).Image(Mapping.Brush.Get())]]]
		];
		Say(TEXT("Greens are yellow, tees blue, fairways pink, bunkers orange. Each number is at its hole's back tee. Click the picture to see it bigger."), Soft, 11);
	}
	// every hole: its number (another picked, the two change places), its length and the card's
	Say(TEXT("Is every number on the right hole? To swap two holes, pick the other number."), Ink, 12, 10);
	MappingHoles(V);
	Say(TEXT("If a tee, green or fairway is wrong, tell Claude what to change. You can also move the outlines in the course editor once it's built."), Soft, 11, 10);
	V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[MapStart.ToSharedRef()];
	MappingOver(V);
}

void SOTGCourseBuilder::ShowMapping()
{
	if (!Over.IsValid() || !Mapping.Brush.IsValid()) return;
	AskWhat = TEXT("map");
	Over->SetContent(
		SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.01f, 0.02f, 0.01f, 0.94f)).Padding(FMargin(14))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(1)[SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SImage).Image(Mapping.Brush.Get())]]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 10, 0, 0)[Button(TEXT("Close"), [this]() { AskWhat.Empty(); MakeAsk(); }, 14, true)]
		]);
	Over->SetVisibility(EVisibility::Visible);
}
