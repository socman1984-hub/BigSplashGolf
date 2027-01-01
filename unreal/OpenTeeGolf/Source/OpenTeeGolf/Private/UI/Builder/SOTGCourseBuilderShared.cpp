// The course builder's "Shared versions" (see SOTGCourseBuilder.h): when the course picked has been worked on and shared
// by other players, theirs to get, above building one's own. The list and the getting are App/OTGSharedCourses.h's. Not
// out yet: without a library there's nothing of this on the page.

#include "UI/Builder/SOTGBuilderShared.h"

#include "App/OTGCourseLibrary.h"
#include "App/OTGSharedCourses.h"
#include "UI/Menus/OTGMenuTheme.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"

namespace
{
	const FLinearColor& SharedLime() { return otg::menu::Modern() ? otg::menu::Lime : Gold; }
	FString SharedMb(int64 Bytes) { return FString::Printf(TEXT("%.1f MB"), FMath::Max(0.1, Bytes / 1048576.0)); }
	FString SharedDate(int64 Ms)
	{
		const FDateTime T = FDateTime(1970, 1, 1) + FTimespan(Ms * ETimespan::TicksPerMillisecond) + (FDateTime::Now() - FDateTime::UtcNow());
		const FString D = FString::Printf(TEXT("%d %s"), T.GetDay(), *T.ToFormattedString(TEXT("%b")));
		return T.GetYear() == FDateTime::Now().GetYear() ? D : FString::Printf(TEXT("%s %d"), *D, T.GetYear());
	}
	TSharedRef<STextBlock> SharedPara(const FString& S, int32 Size, const FLinearColor& Colour, float Wrap = 400, const char* Weight = "Regular")
	{
		return SNew(STextBlock).Font(Font(Size, Weight)).ColorAndOpacity(Colour).WrapTextAt(Wrap).Text(FText::FromString(S));
	}
	TSharedRef<SWidget> SharedTag(const FString& S, const FLinearColor& Fill, const FLinearColor& Words)
	{
		static const FSlateRoundedBoxBrush Pill(FLinearColor::White, 6.f);
		return SNew(SBorder).BorderImage(&Pill).BorderBackgroundColor(Fill).Padding(FMargin(7, 2)).VAlign(VAlign_Center)[Text(S, 11, Words, "Bold")];
	}
	TSharedRef<SWidget> SharedMain(const FString& Label, TFunction<void()> Do, bool bMain, int32 Size = 13)
	{
		if (!otg::menu::Modern()) return Button(Label, MoveTemp(Do), Size, bMain);
		return SNew(SButton).ButtonStyle(&otg::menu::Style(bMain)).ContentPadding(FMargin(12, 7)).VAlign(VAlign_Center)
			.OnClicked_Lambda([Do = MoveTemp(Do)]() { Do(); return FReply::Handled(); })
			[Text(Label, Size, bMain ? otg::menu::Forest : Ink, "Bold")];
	}
	// (words to press, no box round them)
	TSharedRef<SWidget> SharedQuiet(const FString& Label, TFunction<void()> Do)
	{
		static const FButtonStyle Bare = FButtonStyle().SetNormal(FSlateNoResource()).SetHovered(FSlateRoundedBoxBrush(FLinearColor(1, 1, 1, 0.10f), 6.f)).SetPressed(FSlateRoundedBoxBrush(FLinearColor(1, 1, 1, 0.16f), 6.f));
		return SNew(SButton).ButtonStyle(&Bare).ContentPadding(FMargin(8, 5)).VAlign(VAlign_Center)
			.OnClicked_Lambda([Do = MoveTemp(Do)]() { Do(); return FReply::Handled(); })[Text(Label, 12, Soft, "Bold")];
	}
	FString SharedMap(const FOTGMapCourse& M) { return FString::Printf(TEXT("%s/%lld"), *M.OsmType, M.OsmId); }
	const TCHAR* SharedKinds[][2] = {
		{ TEXT("broken"), TEXT("It doesn't work or looks broken") }, { TEXT("wrong-course"), TEXT("It isn't this course") },
		{ TEXT("not-theirs"), TEXT("Something in it isn't theirs to share") }, { TEXT("rude"), TEXT("Rude words or pictures") }, { TEXT("other"), TEXT("Something else") } };
}

UOTGSharedCourses* SOTGCourseBuilder::Lib() const { return UOTGSharedCourses::Of(GI()); }

TArray<int32> SOTGCourseBuilder::Nearby(int32 I) const
{
	TArray<int32> Out;
	if (!Courses.IsValidIndex(I)) return Out;
	const FOTGMapCourse& M = Courses[I];
	const double Wide = FMath::Max(0.05, FMath::Cos(FMath::DegreesToRadians(M.Lat)));
	for (int32 K = 0; K < Courses.Num(); K++)
		if (const FOTGMapCourse& X = Courses[K]; K != I && X.OsmId && FMath::Square(X.Lat - M.Lat) + FMath::Square((X.Lon - M.Lon) * Wide) < FMath::Square(1.0 / 111.2)) Out.Add(K);
	return Out;
}

int32 SOTGCourseBuilder::SharedCount(const FOTGMapCourse& M) const
{
	const UOTGSharedCourses* L = Lib();
	if (!L) return 0;
	int32 N = L->For(SharedMap(M)).Num();
	if (!N && Courses.IsValidIndex(Picked)) for (int32 K : Nearby(Picked)) N += L->For(SharedMap(Courses[K])).Num();
	return N;
}

void SOTGCourseBuilder::SharedBox(const TSharedRef<SVerticalBox>& V, const FOTGMapCourse& M)
{
	UOTGSharedCourses* L = Lib();
	if (!L) return;
	auto Add = [&V](const TSharedRef<SWidget>& W, float Top) { V->AddSlot().AutoHeight().Padding(0, Top, 0, 0)[W]; };
	const TArray<UOTGSharedCourses::FVersion> All = L->For(SharedMap(M));
	bool bAny = All.Num() > 0;
	if (!SharedSaid.IsEmpty()) Add(SharedPara(SharedSaid, 13, Gold, 400, "Bold"), 8);
	if (All.Num())
	{
		// (each person's newest, the first few of them; the rest, and what they had out before, if it's asked for)
		TArray<UOTGSharedCourses::FVersion> Now, Before;
		for (const UOTGSharedCourses::FVersion& S : All)
			(All.ContainsByPredicate([&](const UOTGSharedCourses::FVersion& X) { return X.By == S.By && X.Course == S.Course && X.Group == S.Group && X.At > S.At; }) && !S.bPick && !L->IsGetting(S.Id) ? Before : Now).Add(S);
		constexpr int32 First = 4;
		for (int32 i = First; i < Now.Num();) if (Now[i].bPick || L->IsGetting(Now[i].Id)) i++; else { Before.Add(Now[i]); Now.RemoveAt(i); }
		Before.StableSort([](const UOTGSharedCourses::FVersion& A, const UOTGSharedCourses::FVersion& B) { return A.At > B.At; });
		Add(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(TEXT("SHARED VERSIONS"), 13, SharedLime(), "Bold")]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)[SharedTag(FString::FromInt(All.Num()), FLinearColor(1, 1, 1, 0.14f), Ink)], 12);
		Add(SharedPara(M.BuiltId.IsEmpty() ? TEXT("Players have already worked on this one.") : TEXT("Getting one doesn't change what you have unless you say so."), 12, Soft), 2);
		for (const UOTGSharedCourses::FVersion& S : Now) Add(VersionCard(S, Picked), 8);
		if (bOlder) for (const UOTGSharedCourses::FVersion& S : Before) Add(VersionCard(S, Picked), 8);
		if (Before.Num()) V->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 4, 0, 0)[SharedQuiet(bOlder ? FString(TEXT("Show fewer")) : FString::Printf(TEXT("Show %d more"), Before.Num()), [this]() { bOlder = !bOlder; Rebuild(); })];
	}
	bool bSaid = false;
	for (int32 K : Nearby(Picked))
		for (const UOTGSharedCourses::FVersion& S : L->For(SharedMap(Courses[K])))
		{
			// (joined to this one: shown above)
			if (All.ContainsByPredicate([&](const UOTGSharedCourses::FVersion& X) { return X.Id == S.Id; })) continue;
			if (!bSaid) Add(Text(TEXT("NEARBY"), 13, SharedLime(), "Bold"), 12);
			if (!bSaid) Add(SharedPara(TEXT("Shared versions of what's mapped within a kilometer. It may be the same course under another name."), 12, Soft), 2);
			bSaid = bAny = true;
			Add(VersionCard(S, K), 8);
		}
	if (bAny) Add(SharedPara(TEXT("Your PC still downloads the photos and builds it: usually a few minutes. Map data © OpenStreetMap contributors, under the ODbL."), 11, Soft), 8);
	// (nothing to show and nothing wrong: nothing said)
	if (!L->ListProblem().IsEmpty()) Add(SharedPara(L->ListProblem(), 11, Soft), 8);
}

TSharedRef<SWidget> SOTGCourseBuilder::VersionCard(const UOTGSharedCourses::FVersion& S, int32 On)
{
	UOTGSharedCourses* L = Lib();
	const UGameInstance* G = GI();
	const UOTGCourseLibrary* Mine = G ? G->GetSubsystem<UOTGCourseLibrary>() : nullptr;
	const FOTGMapCourse& M = Courses[On];
	const bool bLime = S.bPick;
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	TSharedRef<SHorizontalBox> Top = SNew(SHorizontalBox);
	Top->AddSlot().FillWidth(1).VAlign(VAlign_Center)[SNew(STextBlock).Font(Font(14, "Bold")).ColorAndOpacity(Ink).OverflowPolicy(ETextOverflowPolicy::Ellipsis).Text(FText::FromString(S.By))];
	TSharedRef<SHorizontalBox> Tags = SNew(SHorizontalBox);
	auto Tagged = [&Tags](const TCHAR* W, const FLinearColor& Fill, const FLinearColor& Words) { Tags->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 4, 8, 0)[SharedTag(W, Fill, Words)]; };
	if (S.bPick) Tagged(TEXT("Recommended"), SharedLime(), otg::menu::Forest);
	if (Mine && Mine->IsMine(S.Id)) Tagged(TEXT("Yours"), FLinearColor(1, 1, 1, 0.14f), Ink);
	const FBuilt* Have = nullptr;
	bool bNewer = false, bNamed = false;
	for (const FBuilt& B : Built)
		if (!B.By.IsEmpty())
		{
			if (L->From(B.Id).Version == S.Id) Have = &B;
			if (const UOTGSharedCourses::FVersion* N = L->Newer(B.Id); N && N->Id == S.Id) (N->Id == L->From(B.Id).Version ? bNamed : bNewer) = true;
		}
	if (bNewer && !Have) Tagged(TEXT("Newer than yours"), Gold, otg::menu::Forest);
	if (bNamed) Tagged(TEXT("New name"), Gold, otg::menu::Forest);
	Top->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)[Text(SharedDate(S.At), 11, Soft)];
	V->AddSlot().AutoHeight()[Top];
	V->AddSlot().AutoHeight()[Tags];
	if (On != Picked) V->AddSlot().AutoHeight().Padding(0, 2, 0, 0)[SharedPara(M.Name, 12, Soft, 370)];
	// (one set of a club's holes: which, once it's been looked at what's mapped)
	if (!S.Group.IsEmpty())
	{
		FString Set = TEXT("One set of the club's holes");
		const TArray<TSharedPtr<FJsonValue>>* Sets = nullptr;
		if (On == Picked && Checked.IsValid() && Checked->TryGetArrayField(TEXT("groups"), Sets))
			for (const TSharedPtr<FJsonValue>& X : *Sets)
				if (const FString N = X->AsObject()->GetStringField(TEXT("name")); !N.IsEmpty() && UOTGSharedCourses::SetNumber(SharedMap(M), N) == S.Group) Set = N == TEXT("*") ? FString(TEXT("Every hole, as one course")) : N;
		V->AddSlot().AutoHeight().Padding(0, 2, 0, 0)[SharedPara(Set, 12, Soft, 370)];
	}
	if (!S.Note.IsEmpty()) V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[SharedPara(S.Note, 13, Ink, 370)];
	if (const FString Did = S.Did(); !Did.IsEmpty()) V->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[SharedPara(Did, 11, Soft, 370)];

	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	auto Put = [&Row](const TSharedRef<SWidget>& W, float Left = 0) { Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(Left, 0, 0, 0)[W]; };
	const FString Id = S.Id;
	if (L->IsGetting(Id))
	{
		const bool bFailed = L->StepOf(Id) == UOTGSharedCourses::EStep::Failed;
		TWeakObjectPtr<UOTGSharedCourses> W(L);
		V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[SNew(STextBlock).Font(Font(12, "Bold")).WrapTextAt(370).ColorAndOpacity(bFailed ? Warn : Ink)
			.Text_Lambda([W, Id]() { return FText::FromString(W.IsValid() ? W->Saying(Id) : FString()); })];
		if (!bFailed)
			V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
			[
				SNew(SBox).HeightOverride(6)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(1, 1, 1, 0.15f))]
					+ SOverlay::Slot().HAlign(HAlign_Left)[SNew(SBox).WidthOverride_Lambda([W, Id, All = S.Bytes]() { return FOptionalSize(W.IsValid() ? 384.f * float(double(W->GotBytes(Id)) / double(All)) : 0.f); })
						[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(SharedLime())]]
				]
			];
		if (bFailed) Put(SharedMain(TEXT("Try again"), [this, Id]() { if (UOTGSharedCourses* X = Lib()) X->TryAgain(Id); }, true));
		if (bFailed || L->StepOf(Id) != UOTGSharedCourses::EStep::Put) Put(SharedMain(bFailed ? TEXT("Close") : TEXT("Cancel"), [this, Id]() { if (UOTGSharedCourses* X = Lib()) X->Cancel(Id); }, false), bFailed ? 8 : 0);
	}
	else if (Have)
	{
		if (Have->bInGame) Put(SharedMain(TEXT("Play it"), [this, C = Have->Id]() { if (OnReady) OnReady(C); }, false));
		// (being built: what it's doing, as the queue further down has it)
		const FString C = Have->Id;
		const TWeakPtr<SOTGCourseBuilder> Weak = SharedThis(this);
		auto Job = [Weak, C]() -> const FOTGHelperJob* {
			const TSharedPtr<SOTGCourseBuilder> Self = Weak.Pin();
			const UOTGHelperSubsystem* H = Self.IsValid() ? Self->Helper() : nullptr;
			return H ? H->ActiveFor(C) : nullptr;
		};
		// (one line of it, cut short where it's long: the messages come every few seconds, and the card would grow and shrink with them)
		Row->AddSlot().FillWidth(1).VAlign(VAlign_Center).Padding(Have->bInGame ? 10 : 0, 0, 0, 0)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Font(Font(12, "Bold")).ColorAndOpacity(Green).WrapTextAt(bNamed ? 110 : Have->bInGame ? 180 : 280)
				.Text_Lambda([Job]() { const FOTGHelperJob* J = Job(); return FText::FromString(J ? FString::Printf(TEXT("Being built: %d%%"), FMath::FloorToInt32(J->Whole * 100)) : FString(TEXT("You have this one"))); })]
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(18).Visibility_Lambda([Job]() { return Job() ? EVisibility::Visible : EVisibility::Collapsed; })
				[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Soft).OverflowPolicy(ETextOverflowPolicy::Ellipsis).Clipping(EWidgetClipping::ClipToBounds)
					.Text_Lambda([Job]() { const FOTGHelperJob* J = Job(); return FText::FromString(!J ? FString() : J->Message.IsEmpty() ? FString(TEXT("Waiting its turn")) : J->Message); })]]
		];
		V->AddSlot().AutoHeight().HAlign(HAlign_Left)[SNew(SBox).Padding(FMargin(0, 10, 0, 0)).Visibility_Lambda([Job]() { return Job() ? EVisibility::Visible : EVisibility::Collapsed; })
			[BuildBar([Job]() { const FOTGHelperJob* J = Job(); return J ? J->Whole : 0.f; }, [Job]() { const FOTGHelperJob* J = Job(); return J && J->IsRunning(); }, 384, SharedLime())]];
		if (bNamed && !S.bTooNew) Put(SharedMain(TEXT("Get new name"), [this, S, On]() { AskGet(S, On); }, true), 8);
	}
	else if (S.bTooNew) Put(SharedPara(TEXT("It needs a newer version of the game."), 12, Gold, 250));
	else
	{
		Put(SharedMain(TEXT("Get this one"), [this, S, On]() { AskGet(S, On); }, bLime));
		Put(Text(SharedMb(S.Bytes), 12, Soft), 10);
	}
	// (what's said beside it gives way, not the button: it was cut off)
	if (!L->IsGetting(Id))
	{
		if (!Have) Row->AddSlot().FillWidth(1)[SNullWidget::NullWidget];
		Put(SharedQuiet(TEXT("Report"), [this, Id]() { AskReport(Id); }), 4);
	}
	V->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[Row];
	static const FSlateRoundedBoxBrush Edge(FLinearColor(1, 1, 1, 0.05f), 10.f, FLinearColor(1, 1, 1, 0.14f), 1.f), Lit(FLinearColor(1, 1, 1, 0.07f), 10.f, SharedLime(), 1.f);
	return SNew(SBorder).BorderImage(bLime ? &Lit : &Edge).Padding(FMargin(14, 10))[V];
}

// ------------------------------------------------------------------ the question over the page

void SOTGCourseBuilder::AskGet(const UOTGSharedCourses::FVersion& S, int32 On)
{
	UOTGSharedCourses* L = Lib();
	if (!L || !Courses.IsValidIndex(On)) return;
	const FOTGMapCourse& M = Courses[On];
	Want = UOTGSharedCourses::FWant();
	Want.V = S;
	Want.Map = SharedMap(M);
	Want.MapName = M.Name;
	Want.Location = M.Location;
	SharedSaid.Empty();
	AskWhy.Empty();
	const int64 PickedOsm = Courses.IsValidIndex(Picked) ? Courses[Picked].OsmId : 0;
	const FBuilt* Older = nullptr;
	bool bHave = false;
	for (const FBuilt& B : Built)
	{
		if (!B.OsmId || (B.OsmId != M.OsmId && B.OsmId != PickedOsm)) continue;
		bHave = true;
		if (const UOTGSharedCourses::FVersion* N = L->Newer(B.Id); N && N->Id == S.Id) Older = &B;
	}
	// (nothing of this course here: nothing to ask)
	if (!bHave) { StartGet(); return; }
	const otg::names::FPlace Place = otg::names::PlaceOf(M.OsmType, M.OsmId, M.Name, M.Location);
	FString Base = M.Name;
	if (otg::names::Blocked(Base, Place)) { const TArray<FString> Some = otg::names::Suggest(Place); Base = Some.Num() ? Some[0] : TEXT("Shared course"); }
	AskName = FString::Printf(TEXT("%s (%s)"), *Base, *S.By);
	// (one the library has renamed: its name there, unless the player gives it another)
	if (S.Renamed) AskName.Empty();
	if (Older) Want.Replace = Older->Id;
	AskWhat = TEXT("get");
	MakeAsk();
}

bool SOTGCourseBuilder::TakesName(const FBuilt& B) const
{
	const UOTGSharedCourses* L = Lib();
	return L && !B.By.IsEmpty() && Want.V.Renamed > L->From(B.Id).Renamed;
}

void SOTGCourseBuilder::StartGet()
{
	UOTGSharedCourses* L = Lib();
	if (!L) return;
	if (AskWhat == TEXT("get"))
	{
		const FBuilt* B = Built.FindByPredicate([this](const FBuilt& X) { return X.Id == Want.Replace; });
		// (left empty: the name in the library. One of the player's own keeps its name)
		Want.Name = B ? (TakesName(*B) ? FString() : B->Name) : AskName.TrimStartAndEnd();
	}
	const TWeakPtr<SOTGCourseBuilder> Weak = SharedThis(this);
	L->OnPlaced = [Weak](const FString&) { if (const TSharedPtr<SOTGCourseBuilder> Self = Weak.Pin()) Self->LoadBuilt(); };
	FString Why;
	const bool bOk = L->Get(Want, Why);
	if (!bOk && AskWhat == TEXT("get")) { AskWhy = Why; MakeAsk(); return; }
	SharedSaid = Why;
	AskWhat.Empty();
	MakeAsk();
	Rebuild();
}

void SOTGCourseBuilder::AskReport(const FString& Id)
{
	Want.V.Id = Id;
	AskWhat = TEXT("report");
	AskKind = SharedKinds[0][0];
	AskWords.Empty();
	AskWhy.Empty();
	bAskBusy = false;
	MakeAsk();
}

void SOTGCourseBuilder::MakeAsk()
{
	if (!Over.IsValid()) return;
	if (AskWhat.IsEmpty()) { Over->SetContent(SNullWidget::NullWidget); Over->SetVisibility(EVisibility::Collapsed); return; }
	if (AskWhat == TEXT("map")) { ShowMapping(); return; }
	constexpr float Wide = 590;
	auto Close = [this]() { AskWhat.Empty(); MakeAsk(); };
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	auto Add = [&V](const TSharedRef<SWidget>& W, float Up = 0) { V->AddSlot().AutoHeight().Padding(0, Up, 0, 0)[W]; };
	auto Title = [&](const TCHAR* S) { Add(SNew(STextBlock).Font(otg::menu::Modern() ? otg::menu::Display(28) : Font(22, "Bold")).ColorAndOpacity(Ink).Text(FText::FromString(S))); };
	auto Field = [&](const TCHAR* Label, const TSharedRef<SWidget>& W, float Up = 14) {
		Add(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.34f).VAlign(VAlign_Center)[Text(Label, 14, Ink, "Bold")]
			+ SHorizontalBox::Slot().FillWidth(0.66f).VAlign(VAlign_Center)[W], Up);
	};
	if (AskWhat == TEXT("get"))
	{
		// (the courses here it could go over: the player's own, and any of this one got before)
		TArray<FString> What = { FString() };
		TMap<FString, FString> Labels;
		Labels.Add(FString(), TEXT("Add it as another course"));
		const int64 PickedOsm = Courses.IsValidIndex(Picked) ? Courses[Picked].OsmId : 0;
		bool bOwn = false;
		for (const FBuilt& B : Built)
		{
			if (!B.OsmId || (SharedMap({ 0, 0, FString(), FString(), TEXT("way"), B.OsmId }) != Want.Map && SharedMap({ 0, 0, FString(), FString(), TEXT("relation"), B.OsmId }) != Want.Map && B.OsmId != PickedOsm)) continue;
			What.Add(B.Id);
			bOwn |= B.By.IsEmpty();
			Labels.Add(B.Id, B.By.IsEmpty() ? FString::Printf(TEXT("Replace mine (%s)"), *B.Name) : FString::Printf(TEXT("Replace %s"), *B.Name));
		}
		const FBuilt* R = Built.FindByPredicate([this](const FBuilt& X) { return X.Id == Want.Replace; });
		Title(TEXT("You already have this course"));
		Add(SharedPara(FString::Printf(TEXT("%s's %s can go beside %s. %s stays as it is unless you choose to replace it."), *Want.V.By, *Want.MapName, bOwn ? TEXT("yours") : TEXT("the one you have"), bOwn ? TEXT("Yours") : TEXT("That one")), 14, Ink, Wide), 8);
		Field(TEXT("What to do"), Dropdown(What, Want.Replace, [Labels](const FString& K) { const FString* L = Labels.Find(K); return L ? *L : K; }, [this](const FString& K) { Want.Replace = K; MakeAsk(); }, 14), 20);
		if (!R)
			Field(TEXT("Name in your list"), SNew(SEditableTextBox).Font(Font(14)).Text(FText::FromString(AskName)).HintText(FText::FromString(Want.V.Renamed ? TEXT("Leave empty for its name in the library") : TEXT(""))).OnTextChanged_Lambda([this](const FText& T) { AskName = T.ToString(); }));
		else
			Add(SharedPara(R->By.IsEmpty() ? FString(TEXT("Yours is kept in its earlier versions, in the course editor, so you can go back to it. The rounds you played on it stay."))
				: FString::Printf(TEXT("Anything you changed on it goes, but it's kept in its earlier versions, in the course editor. The rounds you played on it stay."))
				, 13, Gold, Wide), 12);
		if (R && TakesName(*R)) Add(SharedPara(TEXT("It has a new name in the library, and yours takes that name."), 13, Gold, Wide), 6);
		if (Want.V.Models || Want.V.Mods)
		{
			Add(SharedPara(Want.V.Models ? FString::Printf(TEXT("It comes with %d model%s"), Want.V.Models, Want.V.Models == 1 ? TEXT("") : TEXT("s")) : FString(TEXT("It comes with a mod")), 14, Ink, Wide, "Bold"), 20);
			Add(SharedPara(TEXT("They're kept with this course only. Your own mods aren't changed."), 13, Soft, Wide), 3);
		}
		// (a name the game doesn't use, or none: said, and it can't go on)
		auto Bad = [this]() -> FString {
			if (!Want.Replace.IsEmpty()) return FString();
			const FString N = AskName.TrimStartAndEnd();
			if (N.IsEmpty()) return Want.V.Renamed ? FString() : FString(TEXT("Give it a name."));
			FString Type, Number, Owner;
			Want.Map.Split(TEXT("/"), &Type, &Number);
			return otg::names::Blocked(N, otg::names::PlaceOf(Type, FCString::Atoi64(*Number), Want.MapName, Want.Location), &Owner) ? otg::names::Said(Owner) + TEXT(" Give it another name.") : FString();
		};
		Add(SNew(STextBlock).Font(Font(13, "Bold")).ColorAndOpacity(Gold).WrapTextAt(Wide).Text_Lambda([this, Bad]() { const FString B = Bad(); return FText::FromString(B.IsEmpty() ? AskWhy : B); }), 12);
		Add(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).IsEnabled_Lambda([Bad]() { return Bad().IsEmpty(); })[SharedMain(TEXT("Download and build"), [this]() { StartGet(); }, true, 15)]]
			+ SHorizontalBox::Slot().AutoWidth().Padding(12, 0, 0, 0)[SharedMain(TEXT("Cancel"), Close, false, 15)]
			+ SHorizontalBox::Slot().FillWidth(1).HAlign(HAlign_Right).VAlign(VAlign_Center)[Text(SharedMb(Want.V.Bytes) + TEXT(", then a few minutes to build"), 13, Soft)], 10);
	}
	else if (AskWhat == TEXT("report"))
	{
		Title(TEXT("Report this version"));
		Add(SharedPara(TEXT("It goes to the people who look after the library. They see what you write here and nothing about you."), 14, Ink, Wide), 8);
		TArray<FString> Kinds;
		for (const auto& K : SharedKinds) Kinds.Add(K[0]);
		Field(TEXT("What's wrong"), Dropdown(Kinds, AskKind, [](const FString& K) { for (const auto& X : SharedKinds) if (K == X[0]) return FString(X[1]); return K; }, [this](const FString& K) { AskKind = K; MakeAsk(); }, 14), 20);
		Field(TEXT("Tell them more"), SNew(SEditableTextBox).Font(Font(14)).MaximumLength(300).Text(FText::FromString(AskWords)).HintText(FText::FromString(TEXT("Which hole, or what you saw"))).OnTextChanged_Lambda([this](const FText& T) { AskWords = T.ToString(); }));
		if (!AskWhy.IsEmpty()) Add(SharedPara(AskWhy, 13, Gold, Wide), 12);
		Add(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).IsEnabled_Lambda([this]() { return !bAskBusy; })[SharedMain(TEXT("Send"), [this]() {
				UOTGSharedCourses* L = Lib();
				if (!L || bAskBusy) return;
				bAskBusy = true;
				const TWeakPtr<SOTGCourseBuilder> Weak = SharedThis(this);
				L->Report(Want.V.Id, AskKind, AskWords, [Weak](bool bOk, const FString& Said) {
					const TSharedPtr<SOTGCourseBuilder> Self = Weak.Pin();
					if (!Self.IsValid()) return;
					Self->bAskBusy = false;
					if (Self->AskWhat != TEXT("report")) return;
					Self->AskWhy = Said;
					if (bOk) { Self->SharedSaid = Said; Self->AskWhat.Empty(); }
					Self->MakeAsk();
					Self->Rebuild();
				});
			}, true, 15)]]
			+ SHorizontalBox::Slot().AutoWidth().Padding(12, 0, 0, 0)[SharedMain(TEXT("Cancel"), Close, false, 15)], 20);
	}
	static const FSlateRoundedBoxBrush Card(FLinearColor(FColor(20, 38, 32)), 14.f, FLinearColor(1, 1, 1, 0.16f), 1.f);
	Over->SetContent(
		SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0, 0, 0, 0.68f)).HAlign(HAlign_Center).VAlign(VAlign_Center)
		[SNew(SBox).WidthOverride(650)[SNew(SBorder).BorderImage(&Card).Padding(FMargin(30, 26))[V]]]);
	Over->SetVisibility(EVisibility::Visible);
}

void SOTGCourseBuilder::Show(const FString& CourseId)
{
	WantShown.Reset();
	const int32 I = Courses.IndexOfByPredicate([&](const FOTGMapCourse& M) { return M.OsmId && Built.ContainsByPredicate([&](const FBuilt& B) { return B.Id == CourseId && B.OsmId == M.OsmId; }); });
	if (I != INDEX_NONE)
	{
		Pick(I, true);
		// (a newer version of it is out: where the versions are)
		if (const UOTGSharedCourses* L = Lib(); bSteps && L && L->Newer(CourseId)) GoStep(2);
	}
	else if (!Built.Num()) WantShown = CourseId;   // (once the courses here have been read)
}

// -gettest="<words>|<do>|<do>...": (with -courselibrary=<a pretend one>) the first course with those words in its name is picked, and
// then each in turn: shot=<name>, get=<n> (the n-th version, from 0, or its sharer's name), over=<course> and name=<name> (what's chosen when
// asked), go, report=<n>, send, close, cancel=<n>, again=<n>, look (what's mapped), older, wait=<s>, here (until nothing's
// being got), built (until the helper's done), play=<course> (Show). It ends with the game closing. "get: " lines in the log
void SOTGCourseBuilder::SharedTest()
{
#if !UE_BUILD_SHIPPING
	static TArray<FString> Do;
	const double Now = FPlatformTime::Seconds();
	if (GetStep < 0 || Now < GetAt) return;
	if (!GetStep)
	{
		FString T;
		if (!FParse::Value(FCommandLine::Get(), TEXT("gettest="), T, false) || T.IsEmpty()) { GetStep = -1; return; }
		T.ParseIntoArray(Do, TEXT("|"));
		GetStep = 1;
		GetAt = Now + 8;
		return;
	}
	auto Say = [](const FString& S) { UE_LOG(LogTemp, Display, TEXT("get: %s"), *S); };
	UOTGSharedCourses* L = Lib();
	const FString Step = Do.IsValidIndex(GetStep - 1) ? Do[GetStep - 1] : TEXT("quit");
	FString K = Step, X;
	Step.Split(TEXT("="), &K, &X);
	const TArray<UOTGSharedCourses::FVersion> All = L && Courses.IsValidIndex(Picked) ? L->For(SharedMap(Courses[Picked])) : TArray<UOTGSharedCourses::FVersion>();
	const int32 Whose = All.IndexOfByPredicate([&](const UOTGSharedCourses::FVersion& V) { return V.By == X; });
	const int32 N = Whose != INDEX_NONE ? Whose : FCString::Atoi(*X);
	const FString Id = All.IsValidIndex(N) ? All[N].Id : FString();
	GetAt = Now + 1.5;
	if (GetStep == 1)
	{
		// (from the game's own list of courses: the search asks a service)
		const int32 I = Courses.IndexOfByPredicate([&](const FOTGMapCourse& M) { return M.OsmId && M.Name.Contains(Step); });
		if (I == INDEX_NONE) return;
		Pick(I, true);
		Say(FString::Printf(TEXT("picked %s, %d shared, built: %s"), *Courses[Picked].Name, SharedCount(Courses[Picked]), *Courses[Picked].BuiltId));
	}
	else if (K == TEXT("shot")) { if (GEngine) GEngine->Exec(nullptr, *FString::Printf(TEXT("OTG.Shot %s"), *X)); }
	else if (K == TEXT("get") && All.IsValidIndex(N)) { AskGet(All[N], Picked); Say(FString::Printf(TEXT("get %s by %s: %s"), *Id, *All[N].By, AskWhat.IsEmpty() ? TEXT("begun") : TEXT("asked"))); }
	else if (K == TEXT("over")) { Want.Replace = X; MakeAsk(); }
	else if (K == TEXT("name")) { AskName = X; MakeAsk(); }
	else if (K == TEXT("go")) { StartGet(); Say(TEXT("go: ") + (AskWhat.IsEmpty() ? SharedSaid : AskWhy)); }
	else if (K == TEXT("report") && !Id.IsEmpty()) { AskReport(Id); AskWords = TEXT("The 7th green is a pond"); MakeAsk(); }
	else if (K == TEXT("send") && L) L->Report(Want.V.Id, AskKind, AskWords, [this, Say](bool bOk, const FString& S) { Say(FString::Printf(TEXT("report %d: %s"), bOk, *S)); SharedSaid = S; AskWhat.Empty(); MakeAsk(); Rebuild(); });
	else if (K == TEXT("close")) { AskWhat.Empty(); MakeAsk(); }
	else if (K == TEXT("cancel") && L) L->Cancel(Id);
	else if (K == TEXT("again") && L) L->TryAgain(Id);
	else if (K == TEXT("look")) { Check(); GetAt = Now + 3; }
	else if (K == TEXT("older")) { bOlder = !bOlder; Rebuild(); }
	else if (K == TEXT("wait")) GetAt = Now + N;
	else if (K == TEXT("play")) Show(X);
	else if (K == TEXT("here"))
	{
		if (All.ContainsByPredicate([L](const UOTGSharedCourses::FVersion& V) { return L->IsGetting(V.Id) && L->StepOf(V.Id) != UOTGSharedCourses::EStep::Failed; })) { GetAt = Now + 0.5; return; }
		for (const UOTGSharedCourses::FVersion& V : All) if (L->IsGetting(V.Id)) Say(TEXT("failed: ") + L->Saying(V.Id));
	}
	else if (K == TEXT("built"))
	{
		if (const UOTGHelperSubsystem* H = Helper(); H && H->ActiveCount()) { GetAt = Now + 2; return; }
		if (const UOTGHelperSubsystem* H = Helper()) for (const FOTGHelperJob& J : H->GetQueue()) Say(FString::Printf(TEXT("%s %s: %s (%s)"), *J.Kind, *J.CourseId, *J.State, *J.Message));
	}
	else if (K == TEXT("quit")) { GetStep = -1; Say(TEXT("end")); FPlatformMisc::RequestExit(false, TEXT("gettest")); return; }
	GetStep++;
#endif
}
