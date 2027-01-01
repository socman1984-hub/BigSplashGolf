// The course builder's cards (see SOTGCourseBuilder.h): the build under way, the course picked, and
// the courses built.

#include "UI/Builder/SOTGCourseBuilder.h"
#include "App/OTGAddOns.h"

#include "UI/OTGUi.h"
#include "UI/SOTGClaudeStart.h"
#include "Widgets/Input/SCheckBox.h"
#include "UI/Menus/OTGMenuTheme.h"
#include "Course/OTGTextures.h"
#include "Course/OTGCourseSubsystem.h"
#include "App/OTGHelperSubsystem.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "UI/OTGScrollKeep.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Notifications/SProgressBar.h"

using namespace otg::ui;

#include "UI/Builder/SOTGBuilderShared.h"

TSharedRef<SWidget> SOTGCourseBuilder::JobCard()
{
	UOTGHelperSubsystem* H = Helper();
	if (!H) return SNullWidget::NullWidget;
	const TArray<FOTGHelperJob>& Q = H->GetQueue();
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	// (one that couldn't even be added: why)
	const FOTGHelperJob& Last = H->GetJob();
	if (!Q.Num())
	{
		if (Last.QueueId.IsEmpty() && Last.State == TEXT("failed"))
			return Box(SNew(STextBlock).Font(Font(12, "Bold")).ColorAndOpacity(Warn).WrapTextAt(400).Text(FText::FromString(TEXT("It couldn't be added: ") + Last.Message)), FMargin(12, 10), Solid);
		return SNullWidget::NullWidget;
	}
	const int32 Active = H->ActiveCount();
	V->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(Active ? FString::Printf(TEXT("Being built (%d)"), Active) : FString(TEXT("Built lately")), 15, Gold, "Bold")]
		+ SHorizontalBox::Slot().AutoWidth()[Active < Q.Num() ? StaticCastSharedRef<SWidget>(Button(TEXT("Clear finished"), [this]() { if (UOTGHelperSubsystem* H2 = Helper()) H2->ClearFinished(); Rebuild(); }, 11)) : StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)]
	];
	// (going and waiting ones in their order, then the finished, newest first)
	TArray<int32> Order;
	for (int32 i = 0; i < Q.Num(); i++) if (Q[i].IsRunning()) Order.Add(i);
	for (int32 i = 0; i < Q.Num(); i++) if (Q[i].IsWaiting()) Order.Add(i);
	for (int32 i = Q.Num() - 1, n = 0; i >= 0 && n < 6; i--) if (!Q[i].IsActive()) { Order.Add(i); n++; }
	for (int32 i : Order)
	{
		const FOTGHelperJob& J = Q[i];
		const FString QId = J.QueueId, CourseId = J.CourseId;
		const bool bRun = J.IsRunning(), bFailed = J.State == TEXT("failed"), bDone = J.State == TEXT("done");
		// (as it is each time it's drawn)
		auto Now = [QId]() -> const FOTGHelperJob* {
			const UOTGHelperSubsystem* H2 = HelperSub();
			return H2 ? H2->GetQueue().FindByPredicate([&](const FOTGHelperJob& X) { return X.QueueId == QId; }) : nullptr;
		};
		// (somebody's version, being built where it goes)
		const bool bTheirs = J.Kind == TEXT("update") && FPaths::FileExists(FPaths::Combine(H->SourcesDir(), CourseId, CourseId + TEXT(".shared.json")));
		const FString Step = J.Kind == TEXT("export") ? FString(TEXT("getting it ready for the game")) : J.Kind == TEXT("update") && !bTheirs ? FString(TEXT("updating from OpenStreetMap")) : FString(TEXT("building"));
		TSharedRef<SVerticalBox> R = SNew(SVerticalBox);
		// its name, the step and a clock
		R->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1)[SNew(STextBlock).Font(Font(13, "Bold")).ColorAndOpacity(bFailed ? Warn : bDone ? Green : Ink).WrapTextAt(330)
				.Text(FText::FromString(J.Name + (bRun ? TEXT(": ") + Step : bDone && !J.bNeedsReview ? FString(TEXT(": in the game")) : bFailed ? FString(TEXT(": it didn't work")) : FString())))]
			+ SHorizontalBox::Slot().AutoWidth()[SNew(STextBlock).Font(Font(12, "Bold")).ColorAndOpacity(Soft).Text_Lambda([Now]() {
				const FOTGHelperJob* Jn = Now();
				if (!Jn || !Jn->StartedAt) return FText::GetEmpty();
				const int32 S = FMath::Max(0, FMath::RoundToInt32((Jn->IsActive() ? FPlatformTime::Seconds() : Jn->EndedAt) - Jn->StartedAt));
				return FText::FromString(FString::Printf(TEXT("%d:%02d"), S / 60, S % 60));
			})]
		];
		if (bRun)
			R->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 4, 0, 2)[BuildBar([Now]() {
				const FOTGHelperJob* Jn = Now();
				return Jn ? Jn->Whole : 0.f;
			}, []() { return true; }, 400, Green)];
		// (one that's going or waiting: a line for what it's doing, and three for what a going one did before, each cut short
		// where it's long and there even when empty. The page below would jump with every message)
		auto Line = [&R](TFunction<FString()> Says, const FSlateFontInfo& F, const FLinearColor& Ink2, float High) {
			R->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(High)[SNew(STextBlock).Font(F).ColorAndOpacity(Ink2).OverflowPolicy(ETextOverflowPolicy::Ellipsis).Clipping(EWidgetClipping::ClipToBounds).Text_Lambda([Says]() { return FText::FromString(Says()); })]];
		};
		if (J.IsActive()) Line([Now]() { const FOTGHelperJob* Jn = Now(); return Jn ? Jn->Message : FString(); }, Font(11, bRun ? "Bold" : "Regular"), bRun ? Ink : Soft, 19);
		else if (!J.Message.IsEmpty() && !(bDone && J.Message == TEXT("In the game")))
			R->AddSlot().AutoHeight().Padding(0, 2, 0, 0)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(bFailed ? Warn : Soft).WrapTextAt(400).Text(FText::FromString(J.Message))];
		if (bRun) for (int32 n = 0; n < 3; n++)
			Line([Now, n]() {
				const FOTGHelperJob* Jn = Now();
				int32 At = 0;
				if (Jn) for (int32 k = Jn->Log.Num() - 2; k >= FMath::Max(0, Jn->Log.Num() - 4); k--)
					if (!Jn->Log[k].IsEmpty() && Jn->Log[k] != Jn->Message && At++ == n) return Jn->Log[k];
				return FString();
			}, Font(10), FLinearColor(0.8f, 0.84f, 0.78f, 0.7f), 17);
		// what can be done with it
		TSharedRef<SHorizontalBox> B = SNew(SHorizontalBox);
		auto Add = [&](const TCHAR* L, TFunction<void()> F, bool bMain = false) { B->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[Button(L, MoveTemp(F), 11, bMain)]; };
		if (bDone && J.bNeedsReview && !CourseId.IsEmpty()) Add(TEXT("Look over its holes"), [this, CourseId]() { if (OnEdit) OnEdit(CourseId); }, true);
		else if (bDone && !CourseId.IsEmpty()) Add(TEXT("Play it"), [this, CourseId]() { if (OnReady) OnReady(CourseId); }, true);
		if (bSteps && bDone && !CourseId.IsEmpty()) Add(TEXT("Make it better"), [this, CourseId]() { Show(CourseId); });
		// (shapes the map left out, traced from the aerial photo: to look over in the course editor)
		if (bDone && !J.bNeedsReview && J.ToReview > 0 && !CourseId.IsEmpty())
			Add(*FString::Printf(TEXT("Review %d traced shape%s"), J.ToReview, J.ToReview == 1 ? TEXT("") : TEXT("s")), [this, CourseId]() { if (OnEdit) OnEdit(CourseId); });
		if (bFailed) Add(TEXT("Try again"), [this, QId]() { if (UOTGHelperSubsystem* H2 = Helper()) H2->Retry(QId); Rebuild(); }, true);
		if (J.IsWaiting() || bFailed) Add(TEXT("Remove"), [this, QId]() { if (UOTGHelperSubsystem* H2 = Helper()) H2->Remove(QId); Rebuild(); });
		if (bRun) Add(J.Kind == TEXT("export") ? TEXT("Stop") : TEXT("Stop after this step"), [this, QId]() { if (UOTGHelperSubsystem* H2 = Helper()) H2->Remove(QId); Rebuild(); });
		R->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[B];
		// (asked for when it was built: Claude to compare it with photos, now it's here. The course picked has
		// it on its own card, above this one)
		if (bDone && J.bSurvey && !CourseId.IsEmpty() && !(Courses.IsValidIndex(Picked) && Courses[Picked].BuiltId == CourseId))
		{
			if (J.bNeedsReview) R->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Soft).WrapTextAt(400)
				.Text(FText::FromString(TEXT("Look over its holes and save it first. Then start Claude from the course editor's AI assistant tab.")))];
			else ClaudeLine(R, CourseId, J.Name);
		}
		V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[R];
	}
	if (Active)
		V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(400)
			.Text(FText::FromString(TEXT("Go and play meanwhile: they carry on in the background (two built at a time, one got ready for the game at a time), you're told in the round when one is ready, and what's left carries on next time if you close the game.")))];
	return Box(V, FMargin(12, 10), Solid);
}

// "Start with Claude" for a course whose build had the box ticked
void SOTGCourseBuilder::ClaudeLine(const TSharedRef<SVerticalBox>& Into, const FString& CourseId, const FString& Name)
{
	TSharedPtr<SOTGClaudeStart>& S = Starts.FindOrAdd(CourseId);
	if (!S.IsValid()) S = SNew(SOTGClaudeStart).Course(Name).Width(390.f);
	Into->AddSlot().AutoHeight().Padding(0, 10, 0, 4)[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Ink).WrapTextAt(400)
		.Text(FText::FromString(TEXT("You asked for Claude to compare it with photos of the real course.")))];
	Into->AddSlot().AutoHeight()[S.ToSharedRef()];
}

// Looking at what's mapped: a moving bar and the seconds
void SOTGCourseBuilder::CheckingLines(const TSharedRef<SVerticalBox>& V)
{
	V->AddSlot().AutoHeight().Padding(0, 10, 0, 4)[Text(TEXT("Looking at what's mapped there…"), 13, Ink)];
	V->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(10)[SNew(SProgressBar).FillColorAndOpacity(FLinearColor(0.3f, 0.75f, 0.4f, 1.f))]];   // (no percent: it moves to and fro)
	V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(400)
		.Text_Lambda([this]() {
			const int32 S = FMath::FloorToInt32(FPlatformTime::Seconds() - CheckStarted);
			return FText::FromString(FString::Printf(TEXT("%d s · asking OpenStreetMap for the course's holes, greens, fairways, bunkers, water and trees%s"), S,
				S >= 20 ? TEXT(" (its servers are slow at times: it tries the next one)") : TEXT(" (usually 5 to 20 s)")));
		})];
}

// The gold box: how big, and put back as it was
void SOTGCourseBuilder::AreaSize(const TSharedRef<SVerticalBox>& V)
{
	V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[SNew(STextBlock).Font(Font(12, "Bold")).ColorAndOpacity(Soft).Text_Lambda([this]() {
			if (!Map.IsValid() || !Map->HasArea()) return FText::GetEmpty();
			const SOTGWorldMap::FArea& A = Map->GetArea();
			return FText::FromString(FString::Printf(TEXT("The box: %.1f x %.1f km%s"), A.WidthKm(), A.HeightKm(), bAreaChanged ? TEXT(" (yours)") : TEXT(" (the course's own)")));
		})]
		+ SHorizontalBox::Slot().AutoWidth()[bAreaChanged
			? StaticCastSharedRef<SWidget>(Button(TEXT("Put it back"), [this]() { Map->SetArea(OwnArea, true); bAreaChanged = false; Check(); }, 11))
			: StaticCastSharedRef<SWidget>(SNullWidget::NullWidget)]
	];
}

void SOTGCourseBuilder::LandPart(const TSharedRef<SVerticalBox>& V)
{
	// (the land out to the horizon: real heights and photos, lib/farland.js)
	V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[Text(TEXT("Distant land"), 13, Soft)]
		+ SHorizontalBox::Slot().AutoWidth()[Dropdown({ TEXT("10"), TEXT("20"), TEXT("40") }, FarKm,
			[](const FString& K) { return FString::Printf(TEXT("%s km round it%s"), *K, K == TEXT("40") ? TEXT(" (the most)") : TEXT("")); },
			[this](const FString& K) { FarKm = K; Rebuild(); }, 12)]
	];
	V->AddSlot().AutoHeight().Padding(0, 3, 0, 0)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(400)
		.Text(FText::FromString(TEXT("Past the box, the real hills and aerial photos reach this far, with nothing growing on them. Less is a smaller download and a quicker load.")))];
}

// What the map has of the course, and what the build adds to it
void SOTGCourseBuilder::MappedLines(const TSharedRef<SVerticalBox>& V)
{
	auto N = [this](const TCHAR* K) { return int32(Checked->GetNumberField(K)); };
	V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Ink).WrapTextAt(400).Text(FText::FromString(FString::Printf(
		TEXT("Mapped: %d holes, %d greens, %d fairways, %d tees, %d bunkers, %d water, %d trees%s"), N(TEXT("holes")), N(TEXT("greens")), N(TEXT("fairways")), N(TEXT("tees")), N(TEXT("bunkers")), N(TEXT("water")), N(TEXT("trees")),
		Checked->GetBoolField(TEXT("hasBoundary")) ? TEXT(", the boundary") : TEXT(""))))];
	// (what the map leaves out on each hole's line - its green, fairway, tee, bunkers - and the build
	// will trace from the aerial photo: lib/phototrace.js)
	const TSharedPtr<FJsonObject>* Tr = nullptr;
	if (Checked->TryGetObjectField(TEXT("trace"), Tr))
	{
		TArray<FString> Bits;
		struct FWhat { const TCHAR* Key; const TCHAR* One; const TCHAR* Many; };
		for (const FWhat& K : { FWhat{ TEXT("greens"), TEXT("1 green"), TEXT("greens") }, FWhat{ TEXT("fairways"), TEXT("1 fairway"), TEXT("fairways") },
			FWhat{ TEXT("tees"), TEXT("1 tee"), TEXT("tees") }, FWhat{ TEXT("bunkers"), TEXT("1 hole's bunkers"), TEXT("holes' bunkers") } })
		{
			const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
			if ((*Tr)->TryGetArrayField(K.Key, L) && L->Num()) Bits.Add(L->Num() == 1 ? FString(K.One) : FString::Printf(TEXT("%d %s"), L->Num(), K.Many));
		}
		if (Bits.Num())
			V->AddSlot().AutoHeight().Padding(0, 3, 0, 0)[SNew(STextBlock).Font(Font(13, "Bold")).ColorAndOpacity(Gold).WrapTextAt(400)
				.Text(FText::FromString(TEXT("To trace from the aerial photo: ") + FString::Join(Bits, TEXT(", "))))];
	}
	const FString Q = Checked->GetStringField(TEXT("quality"));
	if (!Mapping.Ready()) for (const TSharedPtr<FJsonValue>& Note : Checked->GetArrayField(TEXT("notes")))
		V->AddSlot().AutoHeight().Padding(0, 3, 0, 0)[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Q == TEXT("good") ? Green : Q == TEXT("partial") ? Gold : Warn).WrapTextAt(400).Text(FText::FromString(Note->AsString()))];
}

void SOTGCourseBuilder::GroupPick(const TSharedRef<SVerticalBox>& V)
{
	if (!Checked.IsValid()) return;
	// (a club with more than one set of holes: which to build)
	const TArray<TSharedPtr<FJsonValue>>& Groups = Checked->GetArrayField(TEXT("groups"));
	// (the helper's "*": every set, one after another, numbered on from the first)
	if (Groups.Num() > 1)
	{
		V->AddSlot().AutoHeight().Padding(0, 8, 0, 2)[Text(TEXT("Which holes"), 13, Soft)];
		TArray<FString> Names;
		TMap<FString, FString> Labels;
		for (const TSharedPtr<FJsonValue>& GV : Groups)
		{
			const TSharedPtr<FJsonObject> G = GV->AsObject();
			const FString Name = G->GetStringField(TEXT("name"));
			const int32 Holes = int32(G->GetNumberField(TEXT("holes"))), Par = int32(G->GetNumberField(TEXT("par")));
			Names.Add(Name);
			Labels.Add(Name, Name == TEXT("*") ? FString::Printf(TEXT("Every hole, as one course (%d holes%s)"), Holes, Par ? *FString::Printf(TEXT(", par %d"), Par) : TEXT(""))
				: FString::Printf(TEXT("%s (%d holes%s)"), Name.IsEmpty() ? TEXT("The holes") : *Name, Holes, Par ? *FString::Printf(TEXT(", par %d"), Par) : TEXT("")));
		}
		V->AddSlot().AutoHeight()[Dropdown(Names, Group, [Labels](const FString& K) { const FString* L = Labels.Find(K); return L ? *L : K; }, [this](const FString& K) { Group = K; Rebuild(); }, 12)];
	}
}

void SOTGCourseBuilder::NamePart(const TSharedRef<SVerticalBox>& V)
{
	V->AddSlot().AutoHeight().Padding(0, 10, 0, 2)[Text(TEXT("Its name in the game"), 12, Soft)];
	V->AddSlot().AutoHeight()[SAssignNew(NameBox, SEditableTextBox).Text(FText::FromString(NameDraft)).Font(Font(14))
		.OnTextChanged_Lambda([this](const FText& T) { if (T.ToString() != NameDraft) bNameTyped = true; NameDraft = T.ToString(); bNameBad = NameBad(&NameOwner); })];
	// (a name the game doesn't use: said so, with others to pick, and nothing's built until it has one)
	bNameBad = NameBad(&NameOwner);
	TSharedRef<SVerticalBox> Offer = SNew(SVerticalBox)
		.Visibility_Lambda([this]() { return bNameBad ? EVisibility::Visible : EVisibility::Collapsed; })
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 4)[SNew(STextBlock).Font(Font(13, "Bold")).ColorAndOpacity(Gold).WrapTextAt(400).Text_Lambda([this]() {
			return FText::FromString(TEXT("This course needs another name. ") + otg::names::Said(NameOwner) + TEXT(" Pick one of these, or type your own above:")); })];
	TSharedRef<SWrapBox> Picks = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(6, 6));
	for (const FString& Suggestion : otg::names::Suggest(NamePlace()))
		Picks->AddSlot()[Button(Suggestion, [this, Suggestion]() { if (NameBox.IsValid()) NameBox->SetText(FText::FromString(Suggestion)); NameDraft = Suggestion; bNameBad = NameBad(&NameOwner); }, 12)];
	Offer->AddSlot().AutoHeight()[Picks];
	V->AddSlot().AutoHeight()[Offer];
}

TSharedRef<SWidget> SOTGCourseBuilder::PickedCard()
{
	if (!Courses.IsValidIndex(Picked))
		return Box(SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Soft).WrapTextAt(400)
			.Text(FText::FromString(TEXT("Find a course: search for it, or drag and zoom the map (the mouse wheel) and click its dot. Every dot is a golf course mapped in OpenStreetMap; gold ones you've built already."))), FMargin(12, 10), Solid);
	const FOTGMapCourse& M = Courses[Picked];
	UOTGHelperSubsystem* H = Helper();
	const FOTGHelperJob* Queued = H ? H->ActiveFor(M.BuiltId, M.OsmId) : nullptr;
	const bool bBusy = Queued != nullptr;
	const bool bLine = H && H->ActiveCount() > 0;
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight()[SNew(STextBlock).Font(Font(18, "Bold")).ColorAndOpacity(Ink).WrapTextAt(400).Text(FText::FromString(M.Name))];
	if (!M.Location.IsEmpty()) V->AddSlot().AutoHeight()[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Soft).WrapTextAt(400).Text(FText::FromString(M.Location))];
	const FBuilt* Here = M.BuiltId.IsEmpty() ? nullptr : Built.FindByPredicate([&](const FBuilt& X) { return X.Id == M.BuiltId; });
	// (only somebody else's version here: the player can still build their own beside it)
	const bool bOnlyTheirs = Here && !Here->By.IsEmpty();
	if (!M.BuiltId.IsEmpty())
	{
		const FBuilt* B = Here;
		V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Green).WrapTextAt(400).Text(FText::FromString((bOnlyTheirs ? Here->By + TEXT("'s version: ") : FString()) + (B && B->bInGame ? FString(TEXT("Built, and in the game.")) : bBusy ? FString(TEXT("On its way into the game.")) : FString(TEXT("Built (not in the game yet).")))))];
		TSharedRef<SHorizontalBox> Btns = SNew(SHorizontalBox);
		const FString Id = M.BuiltId;
		// (a course in the game is changed from the Play page - pick it, Edit this course - not here)
		if (B && B->bInGame) Btns->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Play it"), [this, Id]() { if (OnReady) OnReady(Id); }, 13, true)];
		else if (!bBusy)
		{
			Btns->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Put it in the game"), [this, Id]() { if (UOTGHelperSubsystem* H2 = Helper()) H2->Export(Id); Rebuild(); }, 13, true)];
			Btns->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Look over its holes"), [this, Id]() { if (OnEdit) OnEdit(Id); }, 13)];
		}
		V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Btns];
		if (B && B->bInGame) V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(400)
			.Text_Lambda([]() { return FText::FromString(otg::addons::On(TEXT("editor")) ? TEXT("To change it, pick it on the Play page and choose Edit this course.") : TEXT("To change it, turn on Course editing on the Add-ons page.")); })];
		if (B && B->bInGame && !bBusy && H && H->GetQueue().ContainsByPredicate([&](const FOTGHelperJob& X) { return X.bSurvey && X.State == TEXT("done") && X.CourseId == Id; }))
			ClaudeLine(V, Id, M.Name);
		// (somebody's version says it on its own card)
		if (Queued && !(bOnlyTheirs && SharedCount(M))) V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Soft).OverflowPolicy(ETextOverflowPolicy::Ellipsis).Clipping(EWidgetClipping::ClipToBounds).Text_Lambda([QId = Queued->QueueId]() {
			const UOTGHelperSubsystem* H2 = HelperSub();
			const FOTGHelperJob* Jn = H2 ? H2->GetQueue().FindByPredicate([&](const FOTGHelperJob& X) { return X.QueueId == QId; }) : nullptr;
			return FText::FromString(TEXT("In the queue: ") + (Jn ? Jn->Message : FString())); })];
		SharedBox(V, M);
		if (!bOnlyTheirs)
		{
			// (its aerial photos from each source: the one in use, and another to pick - SOTGCourseBuilderPhotos.cpp)
			V->AddSlot().AutoHeight().Padding(0, 12, 0, 0)[PhotoPicker(Id, B && B->bInGame)];
			return Box(V, FMargin(12, 10), Solid);
		}
	}
	else SharedBox(V, M);
	if (bOnlyTheirs || SharedCount(M))
	{
		V->AddSlot().AutoHeight().Padding(0, 14, 0, 0)[SNew(SBox).HeightOverride(1)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(1, 1, 1, 0.12f))]];
		V->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[Text(TEXT("OR BUILD YOUR OWN"), 13, otg::menu::Modern() ? otg::menu::Lime : Gold, "Bold")];
	}
	// what's mapped there: looked at when asked (OpenStreetMap, through the helper: from a few seconds
	// to a minute when its servers are busy), a moving bar and the seconds while it looks
	if (!bChecking && !bCheckFailed && !Checked.IsValid())
	{
		V->AddSlot().AutoHeight().Padding(0, 10, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("See what's mapped there"), [this]() { Status.Empty(); Check(); }, 14, true)]
			+ SHorizontalBox::Slot().AutoWidth()[bBusy ? StaticCastSharedRef<SWidget>(SNullWidget::NullWidget) : StaticCastSharedRef<SWidget>(Button(TEXT("Build without looking"), [this]() { StartBuild(); }, 13))]
		];
		V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(400)
			.Text(FText::FromString(TEXT("Asks OpenStreetMap what it has of this course (holes, greens, fairways, bunkers, water, trees) and which set of holes to build, before you build it.")))];
	}
	if (bChecking) CheckingLines(V);
	if (bCheckFailed && !Checked.IsValid())
	{
		// (OpenStreetMap busy: again, or build without seeing what's mapped)
		V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Warn).WrapTextAt(400).Text(FText::FromString(TEXT("Couldn't see what's mapped there: ") + Status))];
		V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Check again"), [this]() { Status.Empty(); Check(); }, 13)]
			+ SHorizontalBox::Slot().AutoWidth()[bBusy ? StaticCastSharedRef<SWidget>(SNullWidget::NullWidget) : StaticCastSharedRef<SWidget>(Button(TEXT("Build anyway"), [this]() { StartBuild(); }, 13, true))]
		];
	}
	// choosing what to build: the box on the map (SOTGWorldMap), what's in it, how far the land reaches
	if (bChoosing)
	{
		V->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[Text(TEXT("Choose what to build"), 15, Gold, "Bold")];
		V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Ink).WrapTextAt(400)
			.Text(FText::FromString(TEXT("Everything OpenStreetMap has inside the gold box is built: drag its corners and edges to take in more or less - a neighbouring course too - or its middle to move it.")))];
		AreaSize(V);
		LandPart(V);
	}
	if (Checked.IsValid())
	{
		MappedLines(V);
		GroupPick(V);
		// (no holes on the map: Claude can map it from the photo)
		MappingBox(V);
		NamePart(V);
		// (only kept with the build: when it's done the page offers Start with Claude)
		if (!bBusy)
		{
			V->AddSlot().AutoHeight().Padding(0, 10, 0, 0)
			[
				SNew(SCheckBox).IsChecked_Lambda([this]() { return bSurvey ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([this](ECheckBoxState S) { bSurvey = S == ECheckBoxState::Checked; })
				[SNew(SBox).Padding(FMargin(8, 0, 0, 0))[Text(TEXT("Have Claude compare it with photos"), 13)]]
			];
			V->AddSlot().AutoHeight().Padding(0, 3, 0, 0)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(400)
				.Text(FText::FromString(TEXT("Needs the Claude app and your own Claude plan. When the course is ready you get a button that opens Claude with the request typed in. It looks for photos of the real course, then lists the trees, buildings and cliffs it would change. Nothing changes until you say yes.")))];
		}
		// (Build opens the box to choose what's built; there, it builds)
		TSharedRef<SHorizontalBox> Go = SNew(SHorizontalBox);
		if (bBusy) Go->AddSlot().FillWidth(1)[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Soft).OverflowPolicy(ETextOverflowPolicy::Ellipsis).Clipping(EWidgetClipping::ClipToBounds).Text_Lambda([QId = Queued->QueueId]() {
			const UOTGHelperSubsystem* H2 = HelperSub();
			const FOTGHelperJob* Jn = H2 ? H2->GetQueue().FindByPredicate([&](const FOTGHelperJob& X) { return X.QueueId == QId; }) : nullptr;
			return FText::FromString(TEXT("In the queue: ") + (Jn ? Jn->Message : FString())); })];
		else if (!bChoosing)
		{
			auto Build = [this]() { if (OwnArea.IsValid()) OpenArea(); else StartBuild(); };
			const TCHAR* Say = Mapping.Ready() ? TEXT("Build it from this map") : TEXT("Build this course");
			Go->AddSlot().AutoWidth()[otg::menu::Modern() ? otg::menu::Action(Say, Build, true, 15) : Button(Say, Build, 15, true)];
		}
		else
		{
			Go->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[Button(bLine ? TEXT("Add it to the queue") : TEXT("Build what's in the box"), [this]() { StartBuild(); }, 15, !bChecking)];
			Go->AddSlot().AutoWidth().VAlign(VAlign_Center)[Button(TEXT("Back"), [this]() { CloseArea(); Rebuild(); }, 12)];
		}
		V->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[SNew(SBox).IsEnabled_Lambda([this]() { return !bNameBad; })[Go]];
		V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).WrapTextAt(400)
			.Text(FText::FromString(TEXT("It downloads the map data, the ground's heights and aerial photos, builds the course, then gets it ready for the game - about 5 to 20 minutes, most of it the last step.")))];
	}
	return Box(V, FMargin(12, 10), Solid);
}

// What the search found, each one to pick
TSharedRef<SWidget> SOTGCourseBuilder::FoundRows()
{
	TSharedRef<SVerticalBox> F = SNew(SVerticalBox);
	for (int32 I : Found)
	{
		if (!Courses.IsValidIndex(I)) continue;
		const FOTGMapCourse& M = Courses[I];
		F->AddSlot().AutoHeight().Padding(0, 2)
		[
			SNew(SButton).ButtonStyle(&ButtonStyle(I == Picked)).ContentPadding(FMargin(10, 4))
			.OnClicked_Lambda([this, I]() { Pick(I, true); return FReply::Handled(); })
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(M.Name + (M.BuiltId.IsEmpty() ? FString() : FString(TEXT("  (built)"))), 13, Ink, "Bold")]
				+ SVerticalBox::Slot().AutoHeight()[Text(M.Location, 11, Soft)]
			]
		];
	}
	return F;
}

void SOTGCourseBuilder::Rebuild()
{
	if (!Lower.IsValid()) return;
	UE_LOG(LogTemp, Verbose, TEXT("builder: page made again"));
	if (bSteps) { RebuildSteps(); return; }
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	// what the search found
	if (Found.Num())
	{
		V->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[SNew(SBox).MaxDesiredHeight(180)[SNew(SScrollBox) + SScrollBox::Slot()[FoundRows()]]];
	}
	TSharedRef<SVerticalBox> Rest = SNew(SVerticalBox);
	Rest->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[PickedCard()];
	Rest->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[JobCard()];
	V->AddSlot().FillHeight(1)[SNew(SScrollBox) + SScrollBox::Slot()[Rest]];
	// (what the search found stays where it was scrolled to when one of them's picked; the course's card too,
	// till it's another course)
	TArray<float> At = FoundWas == Found ? otg::ui::Scrolls(Lower) : TArray<float>();
	if (PickedWas != Picked && At.Num()) At.Last() = 0;
	FoundWas = Found;
	PickedWas = Picked;
	Lower->SetContent(V);
	otg::ui::ScrollTo(Lower, At);
}
