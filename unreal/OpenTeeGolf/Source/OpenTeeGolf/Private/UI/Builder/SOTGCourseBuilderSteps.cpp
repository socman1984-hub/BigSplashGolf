// The course builder a step at a time (see SOTGCourseBuilder.h): the steps along the top, the map on the left, the step
// the player is on at the right, with what to do now and its main button always at the bottom. What the page knows and
// does is the classic view's too (SOTGCourseBuilderCards.cpp, ...Mapping.cpp, ...Shared.cpp); only the order is here.
//   1 Find            search or the map
//   2 Check           what the map has, other players' versions, or Claude mapping it
//   3 Build           its name and the rest, filled in; then how the build's going
//   4 Make it better  once it's built: shapes to check, Claude, the editor, its aerial photo. All of it optional
//   5 Play            the Play page with the course picked
// More tools has what isn't needed to build a course.

#include "UI/Builder/SOTGBuilderShared.h"

#include "App/OTGAddOns.h"
#include "UI/Menus/OTGMenuTheme.h"
#include "UI/OTGScrollKeep.h"
#include "UI/SOTGClaudeStart.h"
#include "Misc/Parse.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SWrapBox.h"

// A step as it's put together: its head, what's in it, what to do now and the buttons under that
struct SOTGCourseBuilder::FPage
{
	FString Title, About;
	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);
	TFunction<FString()> Now;
	TSharedRef<SHorizontalBox> Foot = SNew(SHorizontalBox);
	void Add(const TSharedRef<SWidget>& W, float Up = 10) { Body->AddSlot().AutoHeight().Padding(0, Up, 0, 0)[W]; }
	void Do(const TSharedRef<SWidget>& W, bool bWide = false)
	{
		const float Left = Foot->NumSlots() ? 8.f : 0.f;
		if (bWide) Foot->AddSlot().FillWidth(1).Padding(Left, 0, 0, 0)[W]; else Foot->AddSlot().AutoWidth().Padding(Left, 0, 0, 0)[W];
	}
	void Say(const TCHAR* S) { Now = [T = FString(S)]() { return T; }; }
};

namespace
{
	constexpr float StepsWide = 500;
	const FLinearColor& StepsLit() { return otg::menu::Modern() ? otg::menu::Lime : Gold; }
	FLinearColor StepsPanel() { return otg::menu::Modern() ? FLinearColor(FColor(20, 36, 30)) : Solid; }
	TSharedRef<STextBlock> StepsPara(const FString& S, int32 Size = 12, const FLinearColor& Colour = Soft, float Wrap = 400, const char* Weight = "Regular")
	{
		return SNew(STextBlock).Font(Font(Size, Weight)).ColorAndOpacity(Colour).WrapTextAt(Wrap).Text(FText::FromString(S));
	}
	TSharedRef<SWidget> StepsCard(const TSharedRef<SWidget>& W)
	{
		static const FSlateRoundedBoxBrush Brush(FLinearColor(1, 1, 1, 0.055f), 10.f);
		return SNew(SBorder).BorderImage(&Brush).Padding(FMargin(14, 11))[W];
	}
	// A button at the bottom of a step
	TSharedRef<SWidget> StepsButton(const FString& Label, TFunction<void()> Fn, bool bMain = false)
	{
		if (!otg::menu::Modern())
			return SNew(SButton).ButtonStyle(&ButtonStyle(bMain)).ContentPadding(FMargin(14, 9)).HAlign(HAlign_Center).VAlign(VAlign_Center)
				.OnClicked_Lambda([Fn = MoveTemp(Fn)]() { Fn(); return FReply::Handled(); })[Text(Label, 15, Ink, "Bold")];
		return SNew(SButton).ButtonStyle(&otg::menu::Style(bMain)).ContentPadding(FMargin(16, 10)).HAlign(HAlign_Center).VAlign(VAlign_Center)
			.OnClicked_Lambda([Fn = MoveTemp(Fn)]() { Fn(); return FReply::Handled(); })[Text(Label, 15, bMain ? otg::menu::Forest : Ink, "Bold")];
	}
	TSharedRef<SWidget> StepsTag(const FString& S)
	{
		static const FSlateRoundedBoxBrush Pill(FLinearColor::White, 6.f);
		return SNew(SBorder).BorderImage(&Pill).BorderBackgroundColor(FLinearColor(FColor(233, 176, 143))).Padding(FMargin(7, 2)).VAlign(VAlign_Center)
			[Text(S, 10, FLinearColor(FColor(59, 26, 10)), "Bold")];
	}
	// Something that can be done: what, why, and its button beside it (or whatever else, under it)
	TSharedRef<SVerticalBox> StepsOffer(const FString& Title, const FString& About, const TSharedPtr<SWidget>& Side = nullptr, const FString& Tag = FString(), const FLinearColor& Colour = Ink)
	{
		const float Wrap = Side.IsValid() ? 265.f : 400.f;
		TSharedRef<SHorizontalBox> Head = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[StepsPara(Title, 14, Colour, Tag.IsEmpty() ? Wrap : 250.f, "Bold")];
		if (!Tag.IsEmpty()) Head->AddSlot().AutoWidth().VAlign(VAlign_Center)[StepsTag(Tag)];
		TSharedRef<SVerticalBox> Words = SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[Head];
		if (!About.IsEmpty()) Words->AddSlot().AutoHeight().Padding(0, 2, 0, 0)[StepsPara(About, 12, Soft, Wrap)];
		if (!Side.IsValid()) return Words;
		return SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Words]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 0, 0)[Side.ToSharedRef()]
		];
	}
	const TCHAR* StepsClaude = TEXT("What's marked Claude needs the Claude app and your own Claude plan. Nothing on a course changes until you say yes.");
}

// ------------------------------------------------------------------ where the player is

const SOTGCourseBuilder::FBuilt* SOTGCourseBuilder::Mine() const
{
	if (!Courses.IsValidIndex(Picked) || Courses[Picked].BuiltId.IsEmpty()) return nullptr;
	const FBuilt* B = Built.FindByPredicate([&](const FBuilt& X) { return X.Id == Courses[Picked].BuiltId; });
	return B && B->By.IsEmpty() ? B : nullptr;
}

bool SOTGCourseBuilder::Busy() const
{
	if (!Courses.IsValidIndex(Picked)) return false;
	const UOTGHelperSubsystem* H = Helper();
	return SentAt > 0 || (H && H->ActiveFor(Courses[Picked].BuiltId, Courses[Picked].OsmId));
}

int32 SOTGCourseBuilder::StartStep() const
{
	if (!Courses.IsValidIndex(Picked)) return 1;
	return Busy() ? 3 : !Courses[Picked].BuiltId.IsEmpty() ? 4 : 1;
}

bool SOTGCourseBuilder::CanStep(int32 N) const
{
	if (N == 1) return true;
	if (!Courses.IsValidIndex(Picked)) return false;
	const FOTGMapCourse& M = Courses[Picked];
	const bool bBusy = Busy(), bMine = Mine() != nullptr;
	switch (N)
	{
	case 2: return bMine ? SharedCount(M) > 0 : !bBusy || SharedCount(M) > 0;
	case 3: return bBusy || (!bMine && (Checked.IsValid() || StepOn >= 2));
	case 4: return !M.BuiltId.IsEmpty() && (!bBusy || M.bInGame);
	case 5: return !M.BuiltId.IsEmpty() && M.bInGame;
	default: return false;
	}
}

void SOTGCourseBuilder::GoStep(int32 N)
{
	if (!CanStep(N)) return;
	if (N == 5) { if (OnReady) OnReady(FString(Courses[Picked].BuiltId)); return; }
	View = EView::Steps;
	StepOn = N;
	if (N == 2) bCheckFailed = false;   // (looked at again)
	Status.Empty();
	Rebuild();
}

// ------------------------------------------------------------------ the page

void SOTGCourseBuilder::StepsLayout()
{
	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[SAssignNew(Bar, SBox).HeightOverride(56)]
			+ SVerticalBox::Slot().FillHeight(1)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 14, 0)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()[MapSide()]
					// (the map Claude made, over the world's while it's looked at)
					+ SOverlay::Slot()[SAssignNew(MapPicture, SBox).Visibility(EVisibility::Collapsed)]
				]
				+ SHorizontalBox::Slot().AutoWidth()[SAssignNew(Side, SBox).WidthOverride(StepsWide)[SAssignNew(Lower, SBox)]]
			]
		]
		+ SOverlay::Slot()[SAssignNew(BrowseBox, SBox).Visibility(EVisibility::Collapsed)]
		+ SOverlay::Slot()[SAssignNew(Over, SBox).Visibility(EVisibility::Collapsed)]
	];
	// (kept as the steps are made again: what's typed, and a terrain file being added)
	SAssignNew(SearchHome, SBox)[SearchRow()];
	SAssignNew(TerrainBox, SBox);
	RebuildTerrain();
}

TSharedRef<SWidget> SOTGCourseBuilder::StepBar()
{
	static const TCHAR* Names[] = { TEXT("Find"), TEXT("Check"), TEXT("Build"), TEXT("Make it better"), TEXT("Play") };
	static const TCHAR* Tips[] = { TEXT("Find the course on the map"), TEXT("See what the map has for it"), TEXT("Name it and build it"), TEXT("Once it's built: make it look more like the real one"), TEXT("Play it, once it's built") };
	const auto Style = [](const FLinearColor& Fill, const FLinearColor& Edge) {
		return FButtonStyle().SetNormal(FSlateRoundedBoxBrush(Fill, 10.f, Edge, 1.f)).SetHovered(FSlateRoundedBoxBrush(Fill + FLinearColor(0.03f, 0.04f, 0.035f, 0), 10.f, Edge, 1.f))
			.SetPressed(FSlateRoundedBoxBrush(Fill, 10.f, Edge, 1.f)).SetDisabled(FSlateRoundedBoxBrush(Fill, 10.f, Edge, 1.f)).SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0));
	};
	static const FLinearColor Fill(FColor(20, 36, 30, 235)), FillOn(FColor(27, 47, 34, 245));
	static const FButtonStyle Off = Style(Fill, FLinearColor(1, 1, 1, 0.06f)), OnLime = Style(FillOn, otg::menu::Lime), OnGold = Style(FillOn, Gold);
	static const FSlateRoundedBoxBrush Disc(FLinearColor::White, 14.f), Ring(FLinearColor::Transparent, 14.f, FLinearColor::White, 2.f);
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	for (int32 N = 1; N <= 5; N++)
	{
		const bool bOn = View != EView::Tools && N == StepOn, bDone = N < StepOn;
		const bool bCan = CanStep(N);
		const FLinearColor Words = bOn ? StepsLit() : bCan ? Ink : FLinearColor(0.80f, 0.84f, 0.78f, 0.55f);
		const FLinearColor Mark = bOn ? StepsLit() : bDone ? FLinearColor(0.30f, 0.70f, 0.40f, 1.f) : Words;
		Row->AddSlot().FillWidth(1).Padding(0, 0, 8, 0)
		[
			SNew(SButton).ButtonStyle(bOn ? (otg::menu::Modern() ? &OnLime : &OnGold) : &Off).ContentPadding(FMargin(16, 0)).VAlign(VAlign_Center).IsEnabled(bCan)
			.ToolTipText(FText::FromString(Tips[N - 1]))
			.OnClicked_Lambda([this, N]() { GoStep(N); return FReply::Handled(); })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(28).HeightOverride(28)
					[
						SNew(SBorder).BorderImage(bOn || bDone ? &Disc : &Ring).BorderBackgroundColor(Mark).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0)
						[Text(bDone ? FString(TEXT("✓")) : FString::FromInt(N), 13, bOn ? otg::menu::Forest : bDone ? FLinearColor::White : Words, "Bold")]
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(11, 0, 0, 0)[Text(Names[N - 1], 15, Words, "Bold")]
			]
		];
	}
	Row->AddSlot().AutoWidth().Padding(6, 0, 8, 0)[StepsButton(TEXT("More tools"), [this]() { View = View == EView::Tools ? EView::Steps : EView::Tools; Rebuild(); }, View == EView::Tools)];
	Row->AddSlot().AutoWidth()[SNew(SBox).ToolTipText(FText::FromString(TEXT("The page as it was before the steps. Its Switch to steps button brings you back.")))
		[StepsButton(TEXT("Classic view"), [this]() { SetSteps(false); })]];
	return Row;
}

void SOTGCourseBuilder::RebuildSteps()
{
	const bool bPicked = Courses.IsValidIndex(Picked), bBusy = Busy();
	// (where the course has got to since: built, or being built)
	if (!bPicked) StepOn = 1;
	else if (StepOn == 3 && !bBusy && !Courses[Picked].BuiltId.IsEmpty() && Mine()) StepOn = 4;
	else if (StepOn == 4 && Courses[Picked].BuiltId.IsEmpty()) StepOn = bBusy ? 3 : 1;
	else if (StepOn == 2 && Mine() && !SharedCount(Courses[Picked])) StepOn = StartStep();
	// (what's mapped there, looked at on the way in)
	if (StepOn == 2 && !Mine() && !bBusy && !Checked.IsValid() && !bChecking && !bCheckFailed) { Check(); return; }
	// (the gold box is the third step's)
	const bool bBox = StepOn == 3 && !bBusy && OwnArea.IsValid();
	if (bBox && !bChoosing) { OpenArea(); return; }
	if (!bBox && bChoosing) { CloseArea(); if (bChecking) return; }

	FPage P;
	if (View == EView::Tools) ToolsPage(P);
	else if (View == EView::Jobs)
	{
		P.Title = TEXT("Your builds");
		P.About = TEXT("What's being built, and what was built lately.");
		P.Add(JobCard(), 0);
		P.Do(StepsButton(TEXT("Back to the steps"), [this]() { View = EView::Steps; Rebuild(); }), true);
	}
	else if (StepOn == 1) FindPage(P);
	else if (StepOn == 2) CheckPage(P);
	else if (StepOn == 3) BuildPage(P);
	else BetterPage(P);

	TSharedRef<SVerticalBox> Foot = SNew(SVerticalBox);
	if (P.Now) Foot->AddSlot().AutoHeight()
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("What to do now"), 12, Gold, "Bold")]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Ink).WrapTextAt(450).Text_Lambda([Now = P.Now]() { return FText::FromString(Now()); })]
	];
	if (P.Foot->NumSlots()) Foot->AddSlot().AutoHeight().Padding(0, P.Now ? 11 : 0, 0, 0)[P.Foot];

	const FLinearColor Under = otg::menu::Modern() ? FLinearColor(FColor(14, 27, 22)) : FLinearColor(0.015f, 0.025f, 0.018f, 0.95f);
	const TSharedRef<SWidget> Whole = Box(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(20, 16, 20, 12)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Font(otg::menu::Modern() ? otg::menu::Display(25) : Font(20, "Bold")).ColorAndOpacity(StepsLit()).WrapTextAt(455).Text(FText::FromString(P.Title))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[StepsPara(P.About, 13, Soft, 455)]
		]
		+ SVerticalBox::Slot().FillHeight(1).Padding(20, 0, 8, 0)[SNew(SScrollBox) + SScrollBox::Slot().Padding(0, 0, 10, 14)[P.Body]]
		+ SVerticalBox::Slot().AutoHeight()[JobStrip()]
		+ SVerticalBox::Slot().AutoHeight()[Box(Foot, FMargin(20, 13, 20, 16), Under)], FMargin(0), StepsPanel());
	// (the same step of the same course stays where it was scrolled to)
	const FString For = FString::Printf(TEXT("%d/%d/%d"), int32(View), StepOn, Picked);
	const TArray<float> At = For == ScrollFor ? otg::ui::Scrolls(Lower) : TArray<float>();
	ScrollFor = For;
	Lower->SetContent(Whole);
	otg::ui::ScrollTo(Lower, At);
	Bar->SetContent(StepBar());

	const bool bMap = View == EView::Steps && StepOn == 2 && !Mine() && !bBusy && Mapping.Ready() && Mapping.Brush.IsValid();
	if (bMap)
		MapPicture->SetContent(SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(0).HAlign(HAlign_Fill).VAlign(VAlign_Fill)
			.ToolTipText(FText::FromString(TEXT("See it on its own"))).OnClicked_Lambda([this]() { AskWhat = TEXT("map"); ShowMapping(); return FReply::Handled(); })
			[Box(SNew(SVerticalBox)
				+ SVerticalBox::Slot().FillHeight(1)[SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SImage).Image(Mapping.Brush.Get())]]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 8, 0, 0)
					[StepsPara(TEXT("Greens are yellow, tees blue, fairways pink, bunkers orange. Each number is at its hole's back tee."), 12, Ink, 900)], FMargin(8), FLinearColor(0.004f, 0.008f, 0.006f, 1.f))]);
	else MapPicture->SetContent(SNullWidget::NullWidget);
	MapPicture->SetVisibility(bMap ? EVisibility::Visible : EVisibility::Collapsed);
}

// What's being built, a line of it on every step but the one that shows it all
TSharedRef<SWidget> SOTGCourseBuilder::JobStrip()
{
	const UOTGHelperSubsystem* H = Helper();
	if (!H || !H->GetQueue().Num() || View == EView::Jobs || (View == EView::Steps && StepOn == 3 && Busy())) return SNullWidget::NullWidget;
	const TArray<FOTGHelperJob>& Q = H->GetQueue();
	const FOTGHelperJob* J = Q.FindByPredicate([](const FOTGHelperJob& X) { return X.IsRunning(); });
	if (!J) J = Q.FindByPredicate([](const FOTGHelperJob& X) { return X.IsActive(); });
	const bool bGoing = J != nullptr;
	if (!J) J = &Q.Last();
	auto Now = [QId = J->QueueId]() -> const FOTGHelperJob* {
		const UOTGHelperSubsystem* H2 = HelperSub();
		return H2 ? H2->GetQueue().FindByPredicate([&](const FOTGHelperJob& X) { return X.QueueId == QId; }) : nullptr;
	};
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[SNew(STextBlock).Font(Font(12, "Bold")).ColorAndOpacity(bGoing ? Ink : J->State == TEXT("failed") ? Warn : Green).OverflowPolicy(ETextOverflowPolicy::Ellipsis).Clipping(EWidgetClipping::ClipToBounds)
			.Text(FText::FromString(J->Name + (bGoing ? TEXT("") : J->State == TEXT("failed") ? TEXT(": it didn't work") : TEXT(": built"))))];
	if (bGoing)
	{
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 0, 0)[BuildBar([Now]() { const FOTGHelperJob* X = Now(); return X ? X->Whole : 0.f; }, []() { return true; }, 130, Green)];
		Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)[SNew(SBox).MinDesiredWidth(34)[SNew(STextBlock).Font(Font(12, "Bold")).ColorAndOpacity(Ink)
			.Text_Lambda([Now]() { const FOTGHelperJob* X = Now(); return FText::FromString(FString::Printf(TEXT("%d%%"), X ? FMath::FloorToInt32(X->Whole * 100) : 0)); })]];
	}
	Row->AddSlot().AutoWidth().Padding(10, 0, 0, 0)[Button(TEXT("Show"), [this]() { View = EView::Jobs; Rebuild(); }, 12)];
	return Box(Row, FMargin(20, 7), FLinearColor(1, 1, 1, 0.05f));
}

// ------------------------------------------------------------------ the steps

void SOTGCourseBuilder::FindPage(FPage& P)
{
	const bool bPicked = Courses.IsValidIndex(Picked);
	P.Title = TEXT("Find a course");
	P.About = TEXT("Search for it, or click its dot on the map.");
	P.Add(SearchHome.ToSharedRef(), 0);
	P.Add(SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Soft).WrapTextAt(440).Text_Lambda([this]() { return FText::FromString(SearchSaid()); }), 6);
	if (Found.Num()) P.Add(FoundRows(), 8);
	if (bPicked && !Found.Contains(Picked))
	{
		const FOTGMapCourse& M = Courses[Picked];
		P.Add(StepsCard(StepsOffer(M.Name, M.Location)));
	}
	if (Lib())
	{
		const int32 N = SharedCourses();
		P.Add(StepsCard(StepsOffer(N ? FString::Printf(TEXT("Shared courses (%d)"), N) : FString(TEXT("Shared courses")), TEXT("Look through the ones other players have already worked on."), Button(TEXT("See them all"), [this]() { Browse(true); }, 12))));
	}
	if (!bPicked && !Found.Num())
	{
		TSharedRef<SVerticalBox> V = StepsOffer(TEXT("How it works"), FString());
		for (const TCHAR* L : { TEXT("1. Find the course."), TEXT("2. Check what the map has for it."), TEXT("3. Build it. It takes about 5 to 20 minutes."), TEXT("4. Make it look more like the real one, if you want."), TEXT("5. Play it.") })
			V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[StepsPara(L, 13)];
		P.Add(StepsCard(V));
	}
	if (!bPicked) { P.Say(Found.Num() ? TEXT("Pick your course from the list, or click its dot on the map.") : TEXT("Type a name or a town and press Search. Or drag and zoom the map, and click a dot.")); return; }
	if (!Courses[Picked].BuiltId.IsEmpty() && CanStep(4))
	{
		P.Say(TEXT("You have this course already. Play it or make it better."));
		P.Do(StepsButton(TEXT("Next: play it or make it better"), [this]() { GoStep(4); }, true), true);
	}
	else if (Busy())
	{
		P.Say(TEXT("This course is being built."));
		P.Do(StepsButton(TEXT("See how it's going"), [this]() { GoStep(3); }, true), true);
	}
	else
	{
		P.Now = [N = Courses[Picked].Name]() { return N + TEXT(" is picked. Next, check what the map has for it."); };
		P.Do(StepsButton(TEXT("Next: check this course"), [this]() { GoStep(2); }, true), true);
	}
}

void SOTGCourseBuilder::CheckPage(FPage& P)
{
	const FOTGMapCourse& M = Courses[Picked];
	auto Back = [&]() { P.Do(StepsButton(TEXT("Back"), [this]() { GoStep(1); })); };
	auto Shared = [&]() {
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		SharedBox(V, M);
		if (V->NumSlots()) P.Add(V, 4);
	};
	P.Title = TEXT("Check what's there");
	P.About = M.Name + (M.Location.IsEmpty() ? FString() : TEXT(", ") + M.Location);
	if (Mine() || Busy())
	{
		P.About = TEXT("Other players' versions of ") + M.Name + TEXT(".");
		Shared();
		P.Say(TEXT("Get one of these, or go on with the one you have."));
		Back();
		P.Do(StepsButton(TEXT("Next"), [this]() { GoStep(Busy() ? 3 : 4); }, true), true);
		return;
	}
	if (!Checked.IsValid())
	{
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		if (bChecking) CheckingLines(V);
		else V->AddSlot().AutoHeight()[StepsPara(TEXT("Couldn't see what's mapped there: ") + Status, 13, Warn)];
		P.Add(StepsCard(V), 0);
		Shared();
		Back();
		if (bChecking) { P.Say(TEXT("Wait a moment. If it takes too long, you can skip this.")); P.Do(StepsButton(TEXT("Skip this"), [this]() { GoStep(3); }), true); }
		else
		{
			P.Say(TEXT("Check again in a minute, or skip this and build it."));
			P.Do(StepsButton(TEXT("Skip this"), [this]() { GoStep(3); }));
			P.Do(StepsButton(TEXT("Check again"), [this]() { Status.Empty(); Check(); }, true), true);
		}
		return;
	}
	bool bUnmapped = false;
	Checked->TryGetBoolField(TEXT("unmapped"), bUnmapped);
	const bool bOpen = Mapping.State == TEXT("open"), bReady = Mapping.Ready();
	// Claude's map, to look over: its picture is where the world's map was
	if (bReady)
	{
		MakeMapStart();
		P.Title = TEXT("Check Claude's map");
		P.About = TEXT("Is every number on the right hole? To swap two holes, pick the other number.");
		if (!Mapping.Summary.IsEmpty()) P.Add(StepsPara(Mapping.Summary, 12, Ink), 0);
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		MappingHoles(V);
		P.Add(V, 2);
		TSharedRef<SVerticalBox> C = StepsOffer(TEXT("Something else wrong?"), TEXT("Tell Claude which tee, green or fairway to change. You can also move the outlines yourself in the course editor once it's built."), nullptr, TEXT("Claude"));
		C->AddSlot().AutoHeight().Padding(0, 8, 0, 0).HAlign(HAlign_Left)[SNew(SBox).Visibility_Lambda([W = MapStart]() { return W->IsIdle() ? EVisibility::Visible : EVisibility::Collapsed; })
			[Button(TEXT("Open Claude"), [this]() { if (MapStart.IsValid()) MapStart->Press(); }, 12)]];
		C->AddSlot().AutoHeight()[MapStart.ToSharedRef()];
		MappingOver(C);
		P.Add(StepsCard(C), 12);
		TArray<FString> Doubt;
		for (const FMapping::FHole& Q : Mapping.Holes) if (!Q.Why.IsEmpty()) Doubt.Add(FString::FromInt(Q.Number));
		const FString Say = !Doubt.Num() ? FString(TEXT("Look over the map. If it's right, go on."))
			: FString::Printf(TEXT("Look at hole%s %s on the map. If it's right, go on."), Doubt.Num() == 1 ? TEXT("") : TEXT("s"), *FString::Join(Doubt, TEXT(", ")));
		P.Now = [Say]() { return Say; };
		Back();
		P.Do(StepsButton(TEXT("Next: build from this map"), [this]() { GoStep(3); }, true), true);
		return;
	}
	const FString Q = Checked->GetStringField(TEXT("quality"));
	TSharedRef<SVerticalBox> Has = StepsOffer(bUnmapped ? TEXT("No holes on the map") : Q == TEXT("good") ? TEXT("Ready to build") : Q == TEXT("partial") ? TEXT("Parts of it are missing") : TEXT("Not much is mapped"),
		FString(), nullptr, FString(), Q == TEXT("good") ? Green : Gold);
	MappedLines(Has);
	if (!bUnmapped && !bOpen)
	{
		P.Add(StepsCard(Has), 0);
		Shared();
		P.Say(SharedCount(M) ? TEXT("Build your own, or get one of the shared versions.") : Q == TEXT("good") ? TEXT("Everything needed is there. Go on to build it.") : TEXT("You can build it. Check its holes in the course editor afterwards."));
		Back();
		P.Do(StepsButton(SharedCount(M) ? TEXT("Next: build your own") : TEXT("Next: build it"), [this]() { GoStep(3); }, true), true);
		return;
	}
	// nothing mapped: Claude can do it
	MakeMapStart();
	const TSharedPtr<SOTGClaudeStart> Start = MapStart;
	if (bOpen)
	{
		P.Title = TEXT("Claude is mapping it");
		TSharedRef<SVerticalBox> V = StepsOffer(TEXT("How far it is"), FString(), nullptr, TEXT("Claude"));
		V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Ink).WrapTextAt(400).Text_Lambda([this]() { return FText::FromString(MappingSaid()); })];
		if (!Mapping.Error.IsEmpty()) V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[StepsPara(TEXT("The aerial photo didn't come: ") + Mapping.Error, 12, Warn)];
		V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[StepsPara(TEXT("It can take half an hour or more. What it has marked is kept if it stops."))];
		P.Add(StepsCard(V), 0);
		TSharedRef<SVerticalBox> C = SNew(SVerticalBox);
		C->AddSlot().AutoHeight()[Start.ToSharedRef()];
		MappingOver(C);
		P.Add(StepsCard(C));
	}
	else
	{
		P.Add(StepsCard(Has), 0);
		TSharedRef<SVerticalBox> V = StepsOffer(TEXT("Claude can map it"), TEXT("It marks the greens, tees, fairways and bunkers on the aerial photo, and looks for the scorecard to work out which hole is which. You check the map before anything is built."), nullptr, TEXT("Claude"));
		V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[StepsPara(TEXT("Needs the Claude app and your own Claude plan."))];
		V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Start.ToSharedRef()];
		P.Add(StepsCard(V));
		P.Add(StepsCard(StepsOffer(TEXT("Build it without a map"), TEXT("The game guesses the holes, and you put them right in the course editor."), Button(TEXT("Build it anyway"), [this]() { GoStep(3); }, 12))));
		Shared();
	}
	P.Now = [this, Start]() {
		if (Mapping.State == TEXT("open") && !Mapping.Error.IsEmpty()) return FString(TEXT("The photo didn't come. Press the button to try again."));
		if (Start->IsOpened()) return FString(TEXT("Press Send in Claude. The finished map comes here for you to check. You can play meanwhile."));
		if (!Start->IsIdle()) return FString(TEXT("Follow what it says above."));
		return Mapping.State == TEXT("open") ? FString(TEXT("If Claude is still working, wait for it. If it stopped, go on with it.")) : FString(TEXT("Press Map it with Claude. Claude opens with the request typed in."));
	};
	Back();
	P.Do(SNew(SBox).Visibility_Lambda([this, Start]() { return Start->IsIdle() || (Start->IsOpened() && !Mapping.Error.IsEmpty()) ? EVisibility::Visible : EVisibility::Collapsed; })
		[StepsButton(bOpen ? TEXT("Go on with Claude") : TEXT("Map it with Claude"), [this]() { if (MapStart.IsValid()) MapStart->Press(); }, true)], true);
}

void SOTGCourseBuilder::BuildPage(FPage& P)
{
	const FOTGMapCourse& M = Courses[Picked];
	UOTGHelperSubsystem* H = Helper();
	if (Busy())
	{
		P.Title = TEXT("Building your course");
		P.About = TEXT("You can go and play meanwhile. The game tells you when it's ready.");
		if (SentAt > 0 && !(H && H->ActiveFor(M.BuiltId, M.OsmId))) P.Add(StepsPara(TEXT("Adding it to the queue…"), 13, Ink), 0);
		P.Add(JobCard(), 0);
		P.Say(TEXT("Nothing until it's ready. You can build another course meanwhile."));
		P.Do(StepsButton(TEXT("Find another course"), [this]() { Picked = INDEX_NONE; Map->SetPicked(INDEX_NONE); StepOn = 1; Rebuild(); }), true);
		return;
	}
	P.Title = TEXT("Build it");
	P.About = TEXT("This is filled in for you. Change it only if you want to.");
	// (it was tried and didn't work, or couldn't be added: why)
	if (H && ((!H->GetQueue().Num() && H->GetJob().QueueId.IsEmpty() && H->GetJob().State == TEXT("failed")) || H->GetQueue().ContainsByPredicate([&](const FOTGHelperJob& J) { return J.OsmId == M.OsmId && J.State == TEXT("failed"); })))
		P.Add(JobCard(), 0);
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	NamePart(V);
	GroupPick(V);
	if (bChoosing) LandPart(V);
	P.Add(V, -6);
	if (bChoosing)
	{
		TSharedRef<SVerticalBox> C = StepsOffer(TEXT("What gets built"), TEXT("Everything in the gold box on the map. Drag its corners and edges to take in more or less, a course next door too, or its middle to move it."));
		AreaSize(C);
		if (bChecking) CheckingLines(C);
		P.Add(StepsCard(C), 14);
	}
	P.Add(StepsPara(TEXT("The game downloads the map data, the ground's heights and aerial photos, builds the course, then gets it ready to play.")), 12);
	const bool bLine = H && H->ActiveCount() > 0;
	P.Now = [this, bLine]() { return FString(bNameBad ? TEXT("Give it another name first.") : bLine ? TEXT("Press Add it to the queue. It's built after the ones before it.") : TEXT("Press Build this course. It takes about 5 to 20 minutes, and you can play meanwhile.")); };
	P.Do(StepsButton(TEXT("Back"), [this]() { GoStep(2); }));
	P.Do(SNew(SBox).IsEnabled_Lambda([this]() { return !bNameBad; })[StepsButton(bLine ? TEXT("Add it to the queue") : TEXT("Build this course"), [this]() { StartBuild(); }, true)], true);
}

void SOTGCourseBuilder::BetterPage(FPage& P)
{
	const FOTGMapCourse& M = Courses[Picked];
	const FString Id = M.BuiltId;
	UOTGHelperSubsystem* H = Helper();
	const FBuilt* B = Built.FindByPredicate([&](const FBuilt& X) { return X.Id == Id; });
	const bool bMine = Mine() != nullptr, bInGame = M.bInGame, bBusy = Busy(), bEditor = otg::addons::On(TEXT("editor"));
	// (what its build left to look at)
	bool bGuessed = false;
	int32 Traced = 0;
	if (H) for (const FOTGHelperJob& J : H->GetQueue()) if (J.CourseId == Id && J.State == TEXT("done")) { bGuessed = J.bNeedsReview; Traced = J.ToReview; }
	P.Title = bInGame ? TEXT("Make it better") : TEXT("Almost there");
	P.About = (B ? B->Name : M.Name) + (B && !B->By.IsEmpty() ? TEXT(", ") + B->By + TEXT("'s version") : FString()) + (bInGame ? TEXT(". It's in the game, and all of this is optional.") : TEXT(" is built, but not in the game yet."));
	float Up = 0;
	auto Card = [&](const TSharedRef<SWidget>& W) { P.Add(StepsCard(W), Up); Up = 8; };
	if (bBusy) Card(StepsOffer(TEXT("It's being updated"), TEXT("You can play it as it was until that's done.")));
	auto PhotoCard = [&]() {
		if (!bPhotosOpen)
		{
			Card(StepsOffer(TEXT("Aerial photo"), TEXT("The photos of each source, and the one in use."), Button(TEXT("Change"), [this]() {
				bPhotosOpen = true;
				Rebuild();
				TArray<float> To = otg::ui::Scrolls(Lower);   // (down to them: they open under the page's foot)
				for (float& F : To) F = 100000.f;
				otg::ui::ScrollTo(Lower, To);
			}, 12)));
			return;
		}
		Card(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[PhotoPicker(Id, bInGame)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0).HAlign(HAlign_Left)[Button(TEXT("Close"), [this]() { bPhotosOpen = false; Rebuild(); }, 12)]);
	};
	if (!bInGame)
	{
		Card(StepsOffer(TEXT("Look over its holes"), bGuessed ? TEXT("The map had no holes, so the game guessed them. Put them right in the course editor first.") : TEXT("Check them in the course editor, if you want to."),
			Button(TEXT("Open the editor"), [this, Id]() { if (OnEdit) OnEdit(Id); }, 12)));
		if (bMine) PhotoCard();
		if (!bGuessed) P.Say(TEXT("Put it in the game. Then you can play it."));
		else P.Say(TEXT("Look over its holes first, then put it in the game."));
		if (!bBusy) P.Do(StepsButton(TEXT("Put it in the game"), [this, Id]() { if (UOTGHelperSubsystem* H2 = Helper()) { SentAt = FPlatformTime::Seconds(); H2->Export(Id); } StepOn = 3; Rebuild(); }, !bGuessed), true);
		if (bGuessed) P.Do(StepsButton(TEXT("Look over its holes"), [this, Id]() { if (OnEdit) OnEdit(Id); }, true), true);
		return;
	}
	if (Traced > 0)
		Card(StepsOffer(FString::Printf(TEXT("Check %d traced shape%s"), Traced, Traced == 1 ? TEXT("") : TEXT("s")), TEXT("The map didn't have them, so the game drew them from the aerial photo."),
			Button(TEXT("Check them"), [this, Id]() { if (OnEdit) OnEdit(Id); }, 12)));
	// Claude to compare it with photos: what it finds waits in the course editor
	{
		TSharedPtr<SOTGClaudeStart>& S = Starts.FindOrAdd(Id);
		if (!S.IsValid()) S = SNew(SOTGClaudeStart).Course(B ? B->Name : M.Name).Width(390.f);
		TSharedRef<SVerticalBox> V = StepsOffer(TEXT("Compare it with real photos"), TEXT("Finds photos of the real course and lists the trees, buildings and cliffs to change. You say yes or no to each in the course editor."), nullptr, TEXT("Claude"));
		V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[S.ToSharedRef()];
		Card(V);
	}
	Card(StepsOffer(TEXT("Build the clubhouse"), TEXT("Turns your photos of a real building into a 3D model."), Button(TEXT("Show me how"), [this]() { if (OnPhotosGuide) OnPhotosGuide(); }, 12), TEXT("Claude + Blender")));
	if (bEditor) Card(StepsOffer(TEXT("Change it yourself"), TEXT("Trees, greens, bunkers, buildings and more."), Button(TEXT("Open the editor"), [this, Id]() { if (OnEdit) OnEdit(Id); }, 12)));
	else Card(StepsOffer(TEXT("Change it yourself"), TEXT("Turn on Course editing on the Add-ons page first.")));
	if (bMine) PhotoCard();
	else Card(StepsOffer(TEXT("Build your own"), TEXT("Beside this one, from the map."), Button(TEXT("Check the map"), [this]() { GoStep(2); }, 12)));
	if (bMine && SharedCount(M))
		Card(StepsOffer(FString::Printf(TEXT("Shared versions (%d)"), SharedCount(M)), TEXT("Other players have worked on this course too."), Button(TEXT("See them"), [this]() { GoStep(2); }, 12)));
	P.Add(StepsPara(StepsClaude), 10);
	P.Say(TEXT("Play it now, or pick something above first."));
	P.Do(StepsButton(TEXT("Play it"), [this]() { GoStep(5); }, true), true);
}

void SOTGCourseBuilder::ToolsPage(FPage& P)
{
	P.Title = TEXT("More tools");
	P.About = TEXT("You don't need these to build a course.");
	if (otg::addons::On(TEXT("editor")))
	{
		TSharedRef<SVerticalBox> V = StepsOffer(TEXT("Grass and trees"), TEXT("Make your own kinds of tall grass and woods, to use in the course editor."));
		V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Grass biomes"), [this]() { if (OnStudio) OnStudio(false); }, 12)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0, 0, 0)[Button(TEXT("Forests"), [this]() { if (OnStudio) OnStudio(true); }, 12)]
		];
		P.Add(StepsCard(V), 0);
	}
	TSharedRef<SVerticalBox> Lost = StepsOffer(TEXT("Recreate a lost course"), TEXT("Rebuild a course that's gone from an old aerial photo. It opens in your browser."));
	Lost->AddSlot().AutoHeight().Padding(0, 8, 0, 0).HAlign(HAlign_Left)[Button(TEXT("Recreate a lost course"), [this]() { OpenLost(); Rebuild(); }, 12)];
	if (Status.StartsWith(TEXT("The course helper"))) Lost->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[StepsPara(Status, 12, Warn)];
	P.Add(StepsCard(Lost), 8);
	// (its card is its own: SOTGCourseBuilderTerrain.cpp)
	P.Add(StepsCard(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[StepsPara(TEXT("Your own ground heights"), 14, Ink, 400, "Bold")]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 8)[StepsPara(TEXT("If you have a lidar file of the ground, the game uses it for every course it covers. Add it before you build."))]
		+ SVerticalBox::Slot().AutoHeight()[TerrainBox.ToSharedRef()]), 8);
	P.Add(StepsCard(StepsOffer(TEXT("How to build a course"), TEXT("A lesson, one step at a time."), Button(TEXT("Open"), [this]() { if (OnHowTo) OnHowTo(); }, 12))), 8);
	P.Do(StepsButton(TEXT("Back to the steps"), [this]() { View = EView::Steps; Rebuild(); }), true);
}

// ------------------------------------------------------------------ testing

// -buildersteps="<do>|<do>...", each in turn, then the game closes: search=<words>, pick=<n> (of what was found), step=<n>,
// tools, jobs, back (to the steps), classic, steps, claude (Map it with Claude), photos, name=<name>, build,
// browse, map (the shared courses opened and closed), listed (wait for them), filter=<words>, sort=<new|name>, view=<full|compact|map>, dot=<n>, see=<n> (of them, newest first),
// found, scroll=<px>, shot=<name>, wait=<s>, checked, mapped, built (wait for that, two minutes at most; built: an hour). "steps: " in the log
void SOTGCourseBuilder::StepsTest()
{
#if !UE_BUILD_SHIPPING
	static TArray<FString> Do;
	const double Now = FPlatformTime::Seconds();
	if (StepsAt < 0 || Now < StepsWait) return;
	if (!StepsAt)
	{
		FString T;
		if (!FParse::Value(FCommandLine::Get(), TEXT("buildersteps="), T, false) || T.IsEmpty()) { StepsAt = -1; return; }
		T.ParseIntoArray(Do, TEXT("|"));
		StepsAt = 1;
		StepsWait = Now + 6;
		return;
	}
	static double Since = 0;
	const FString All = Do.IsValidIndex(StepsAt - 1) ? Do[StepsAt - 1] : FString(TEXT("quit"));
	FString K = All, X;
	All.Split(TEXT("="), &K, &X);
	auto Until = [&](bool bThere, double Most) {
		if (!Since) Since = Now;
		if (!bThere && Now - Since < Most) { StepsWait = Now + 0.5; return false; }
		if (!bThere) UE_LOG(LogTemp, Warning, TEXT("steps: %s never came"), *K);
		Since = 0;
		return true;
	};
	StepsWait = Now + 1.2;
	const UOTGHelperSubsystem* H = Helper();
	if (K == TEXT("search")) { if (SearchBox.IsValid()) SearchBox->SetText(FText::FromString(X)); Search(); }
	else if (K == TEXT("found")) { if (!Until(Found.Num() > 0, 120)) return; }
	else if (K == TEXT("pick")) { if (Found.IsValidIndex(FCString::Atoi(*X))) Pick(Found[FCString::Atoi(*X)], true); }
	else if (K == TEXT("step")) { if (!CanStep(FCString::Atoi(*X))) UE_LOG(LogTemp, Warning, TEXT("steps: step %s can't be opened"), *X); GoStep(FCString::Atoi(*X)); }
	else if (K == TEXT("tools")) { View = EView::Tools; Rebuild(); }
	else if (K == TEXT("jobs")) { View = EView::Jobs; Rebuild(); }
	else if (K == TEXT("back")) { View = EView::Steps; Rebuild(); }
	else if (K == TEXT("classic") || K == TEXT("steps")) SetSteps(K == TEXT("steps"));
	else if (K == TEXT("claude")) { if (MapStart.IsValid()) MapStart->Press(); }
	else if (K == TEXT("photos")) { bPhotosOpen = true; Rebuild(); TArray<float> To = otg::ui::Scrolls(Lower); for (float& F : To) F = 100000.f; otg::ui::ScrollTo(Lower, To); }
	else if (K == TEXT("name")) { if (NameBox.IsValid()) NameBox->SetText(FText::FromString(X)); }
	else if (K == TEXT("build")) StartBuild();
	else if (K == TEXT("browse") || K == TEXT("map")) Browse(K == TEXT("browse"));
	else if (K == TEXT("listed")) { if (!Until(BrowseSeen >= 0 && SharedAll.Num() && !bPlaceAsking && !SharedAll.ContainsByPredicate([this](const FShared& S) { return !PlacesAsked.Contains(FString::Printf(TEXT("%s/%lld"), *Courses[S.Index].OsmType, Courses[S.Index].OsmId)) && Courses[S.Index].Location.IsEmpty(); }), 90)) return; }
	else if (K == TEXT("filter")) { BrowseWords = X; MakeBrowse(); FillBrowse(true); }
	else if (K == TEXT("sort")) { BrowseSort = X; MakeBrowse(); FillBrowse(true); }
	else if (K == TEXT("view")) { BrowseView = X; bBrowseFit = true; MakeBrowse(); FillBrowse(true); }
	else if (K == TEXT("dot")) { if (BrowseDotOf.IsValidIndex(FCString::Atoi(*X))) BrowseOn(BrowseDotOf[FCString::Atoi(*X)], true); }
	else if (K == TEXT("see")) { if (SharedAll.IsValidIndex(FCString::Atoi(*X))) SeeShared(SharedAll[FCString::Atoi(*X)].Index); }
	else if (K == TEXT("scroll")) { TArray<float> To = otg::ui::Scrolls(Lower); for (float& F : To) F = FCString::Atof(*X); otg::ui::ScrollTo(Lower, To); }
	else if (K == TEXT("shot")) { if (GEngine) GEngine->Exec(nullptr, *FString::Printf(TEXT("OTG.Shot %s"), *X)); }
	else if (K == TEXT("wait")) StepsWait = Now + FCString::Atof(*X);
	else if (K == TEXT("checked")) { if (!Until(Checked.IsValid() || bCheckFailed, 120)) return; }
	else if (K == TEXT("mapped")) { if (!Until(Mapping.Ready(), 120)) return; }
	else if (K == TEXT("built")) { if (!Until(!SentAt && H && H->GetQueue().Num() && !H->ActiveCount(), 3600)) return; }
	else if (K == TEXT("quit")) { StepsAt = -1; UE_LOG(LogTemp, Display, TEXT("steps: end")); FPlatformMisc::RequestExit(false, TEXT("buildersteps")); return; }
	UE_LOG(LogTemp, Display, TEXT("steps: %s (step %d, view %d, %s)"), *All, StepOn, int32(View), Courses.IsValidIndex(Picked) ? *Courses[Picked].Name : TEXT("none picked"));
	StepsAt++;
#endif
}
