// The course builder's "Shared courses": every course in the game's library in one list, over the map or the steps, to
// look through without knowing what to search for: in full, a line each, or on a map that has only them. See it picks the course on the map, where its versions are to get
// (SOTGCourseBuilderShared.cpp).
//
// The library has no names: a course in it is a scrambled number (App/OTGSharedCourses.h). So the numbers of the world's
// courses, the list the map has anyway, are worked out here and the library's looked up among them. Nothing about it goes
// to the library's server. The towns come from where the map's do (UOTGHelperSubsystem::Where), one at a time, and are kept.

#include "UI/Builder/SOTGBuilderShared.h"

#include "App/OTGBackupLock.h"
#include "App/OTGSharedCourses.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "UI/Menus/OTGMenuTheme.h"
#include "UI/OTGScrollKeep.h"

namespace
{
	constexpr int32 BrowseFirst = 40;       // (rows shown, and how many more each time)
	constexpr int32 BrowseEachFrame = 3000; // (courses' numbers worked out a frame)
	const FLinearColor& BrowseLit() { return otg::menu::Modern() ? otg::menu::Lime : Gold; }
	FString BrowseMap(const FOTGMapCourse& M) { return FString::Printf(TEXT("%s/%lld"), *M.OsmType, M.OsmId); }
	FString BrowsePlaces() { return FPaths::ProjectSavedDir() / TEXT("OpenTeeGolf/shared-places.json"); }
	TSharedRef<STextBlock> BrowseText(const FString& S, int32 Size, const FLinearColor& Colour, const char* Weight = "Regular")
	{
		return SNew(STextBlock).Font(Font(Size, Weight)).ColorAndOpacity(Colour).AutoWrapText(true).Text(FText::FromString(S));
	}
	TSharedRef<SWidget> BrowseTag(const FString& S, const FLinearColor& Fill, const FLinearColor& Words)
	{
		static const FSlateRoundedBoxBrush Pill(FLinearColor::White, 6.f);
		return SNew(SBorder).BorderImage(&Pill).BorderBackgroundColor(Fill).Padding(FMargin(7, 2)).VAlign(VAlign_Center)[Text(S, 11, Words, "Bold")];
	}
	TSharedRef<SWidget> BrowseButton(const FString& Label, TFunction<void()> Fn, bool bMain = false)
	{
		if (!otg::menu::Modern()) return Button(Label, MoveTemp(Fn), 14, bMain);
		return SNew(SButton).ButtonStyle(&otg::menu::Style(bMain)).ContentPadding(FMargin(16, 8)).HAlign(HAlign_Center).VAlign(VAlign_Center)
			.OnClicked_Lambda([Fn = MoveTemp(Fn)]() { Fn(); return FReply::Handled(); })[Text(Label, 14, bMain ? otg::menu::Forest : Ink, "Bold")];
	}
	// (one line, cut with dots where there's no room)
	TSharedRef<STextBlock> BrowseShort(TAttribute<FText> S, int32 Size, const FLinearColor& Colour, const char* Weight = "Regular")
	{
		return SNew(STextBlock).Font(Font(Size, Weight)).ColorAndOpacity(Colour).OverflowPolicy(ETextOverflowPolicy::Ellipsis).Clipping(EWidgetClipping::ClipToBounds).Text(S);
	}
	TSharedRef<SWidget> BrowseColumns(const TSharedRef<SWidget>& Name, const TSharedRef<SWidget>& Place, const TSharedRef<SWidget>& Who, const TSharedRef<SWidget>& When, const TSharedRef<SWidget>& Go)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.15f).VAlign(VAlign_Center)[Name]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(14, 0, 0, 0)[Place]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14, 0, 0, 0)[SNew(SBox).WidthOverride(150)[Who]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14, 0, 0, 0)[SNew(SBox).WidthOverride(90)[When]]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)[SNew(SBox).WidthOverride(80).HAlign(HAlign_Right)[Go]];
	}
	FString BrowseDate(int64 Ms)
	{
		const FDateTime T = FDateTime(1970, 1, 1) + FTimespan(Ms * ETimespan::TicksPerMillisecond) + (FDateTime::Now() - FDateTime::UtcNow());
		const FString D = FString::Printf(TEXT("%d %s"), T.GetDay(), *T.ToFormattedString(TEXT("%b")));
		return T.GetYear() == FDateTime::Now().GetYear() ? D : FString::Printf(TEXT("%s %d"), *D, T.GetYear());
	}
}

// How many courses the library has a version of
int32 SOTGCourseBuilder::SharedCourses() const
{
	const UOTGSharedCourses* L = Lib();
	TSet<FString> Each;
	if (L) for (const UOTGSharedCourses::FVersion& V : L->Versions()) Each.Add(V.Course);
	return Each.Num();
}

TSharedRef<SWidget> SOTGCourseBuilder::BrowseOffer()
{
	return SNew(SBox).Visibility_Lambda([this]() { return Lib() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
	[
		Box(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(TEXT("Courses other players have shared"), 13, Soft)]
			+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Shared courses"), [this]() { Browse(true); }, 12)], FMargin(12, 8), Solid)
	];
}

void SOTGCourseBuilder::Browse(bool bOn)
{
	bBrowse = bOn && Lib();
	if (FString K; bBrowse && GConfig && GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("SharedCoursesView"), K, GGameUserSettingsIni) && K != BrowseView && (K == TEXT("full") || K == TEXT("compact") || K == TEXT("map"))) { BrowseView = K; MakeBrowse(); }
	if (bBrowse) { AskWhat.Empty(); MakeAsk(); Lib()->RefreshList(); BrowseSeen = -1; }
	if (BrowseBox.IsValid()) BrowseBox->SetVisibility(bBrowse ? EVisibility::Visible : EVisibility::Collapsed);
}

// The course's name here: the map's, where it has one the game uses
FString SOTGCourseBuilder::BrowseName(const FOTGMapCourse& M) const
{
	if (M.Name.IsEmpty() || M.Name == TEXT("Golf course"))
	{
		FString Town = M.Location;
		M.Location.Split(TEXT(","), &Town, nullptr);
		return Town.IsEmpty() ? FString(TEXT("Golf course with no name on the map")) : TEXT("Golf course near ") + Town;
	}
	const otg::names::FPlace Place = otg::names::PlaceOf(M.OsmType, M.OsmId, M.Name, M.Location);
	if (!otg::names::Blocked(M.Name, Place)) return M.Name;
	const TArray<FString> Some = otg::names::Suggest(Place);
	return Some.Num() ? Some[0] : FString(TEXT("Shared course"));
}

// Each frame while it's open
void SOTGCourseBuilder::BrowseTick()
{
	if (!bBrowse) return;
	const UOTGSharedCourses* L = Lib();
	if (!L) { Browse(false); return; }   // (the add-on turned off)
	for (const int32 To = FMath::Min(Courses.Num(), NumbersAt + BrowseEachFrame); NumbersAt < To; NumbersAt++)
	{
		FGuid G;
		if (Courses[NumbersAt].OsmId && FGuid::ParseExact(otg::backuplock::CourseNumber(BrowseMap(Courses[NumbersAt])), EGuidFormats::Digits, G)) LibNumbers.FindOrAdd(G, NumbersAt);
	}
	if (NumbersAt < Courses.Num() || !bWorldDone) return;
	if (BrowseSeen != L->GetRevision() || BrowseOf != Courses.Num() || BrowseBuilt != Built.Num())
	{
		BrowseSeen = L->GetRevision();
		BrowseOf = Courses.Num();
		BrowseBuilt = Built.Num();
		ReadBrowse();
		FillBrowse();
	}
	// (round them all, once the map has been drawn and has a size)
	if (bBrowseFit && BrowseView == TEXT("map") && BrowseDots.Num() && BrowseWorld.IsValid() && BrowseWorld->Drawn())
	{
		bBrowseFit = false;
		double A = 90, B = 180, C = -90, D = -180;
		for (const FOTGMapCourse& M : BrowseDots) { A = FMath::Min(A, M.Lat); B = FMath::Min(B, M.Lon); C = FMath::Max(C, M.Lat); D = FMath::Max(D, M.Lon); }
		BrowseWorld->Fit(A, B, C, D, 10);
	}
	AskPlace();
}

// The library's versions by course, each course found among the world's
void SOTGCourseBuilder::ReadBrowse()
{
	const UOTGSharedCourses* L = Lib();
	SharedAll.Reset();
	Unnamed = 0;
	if (!L) return;
	if (!bPlacesRead)
	{
		bPlacesRead = true;
		FString T;
		TSharedPtr<FJsonObject> O;
		if (FFileHelper::LoadFileToString(T, *BrowsePlaces()) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(T), O) && O.IsValid())
			for (const auto& X : O->Values) if (FString S; X.Value.IsValid() && X.Value->TryGetString(S) && !S.IsEmpty()) Places.Add(FString(X.Key), S);
	}
	auto Where = [this](const FString& Number) { FGuid G; const int32* I = FGuid::ParseExact(Number, EGuidFormats::Digits, G) ? LibNumbers.Find(G) : nullptr; return I ? *I : INDEX_NONE; };
	TSet<FString> Seen, Lost;
	for (const UOTGSharedCourses::FVersion& V : L->Versions())
	{
		if (Seen.Contains(V.Id)) continue;
		int32 I = Where(V.Course);
		// (known to be another number's course too)
		for (const auto& J : L->Joined())
			if (I == INDEX_NONE && (J.Key == V.Course || J.Value == V.Course)) I = Where(J.Key == V.Course ? J.Value : J.Key);
		FShared S;
		S.Index = I;
		if (I != INDEX_NONE) S.Versions = L->For(BrowseMap(Courses[I]));
		if (!S.Versions.Num()) { Lost.Add(V.Course); continue; }
		for (const UOTGSharedCourses::FVersion& X : S.Versions) { Seen.Add(X.Id); S.Newest = FMath::Max(S.Newest, X.At); }
		if (FOTGMapCourse& M = Courses[I]; M.Location.IsEmpty()) if (const FString* P = Places.Find(BrowseMap(M))) M.Location = *P;
		SharedAll.Add(MoveTemp(S));
	}
	Unnamed = Lost.Num();
	SharedAll.StableSort([](const FShared& A, const FShared& B) { return A.Newest > B.Newest; });
	UE_LOG(LogTemp, Display, TEXT("builder: shared courses: %d, %d not on this map"), SharedAll.Num(), Unnamed);
}

// The towns of those that have none yet, one at a time: a free service's, so asked slowly, and once
void SOTGCourseBuilder::AskPlace()
{
	UOTGHelperSubsystem* H = Helper();
	if (!H || bPlaceAsking || FPlatformTime::Seconds() < PlaceAt) return;
	for (const FShared& S : SharedAll)
	{
		const FOTGMapCourse& M = Courses[S.Index];
		const FString Key = BrowseMap(M);
		if (!M.Location.IsEmpty() || PlacesAsked.Contains(Key)) continue;
		PlacesAsked.Add(Key);
		bPlaceAsking = true;
		const TWeakPtr<SOTGCourseBuilder> Weak = SharedThis(this);
		H->Where(M.Lat, M.Lon, [Weak, Key, I = S.Index](int32 Code, TSharedPtr<FJsonValue> J, const FString&) {
			const TSharedPtr<SOTGCourseBuilder> Self = Weak.Pin();
			if (!Self.IsValid()) return;
			Self->bPlaceAsking = false;
			Self->PlaceAt = FPlatformTime::Seconds() + 1.0;
			const TSharedPtr<FJsonObject> O = Code == 200 && J.IsValid() ? J->AsObject() : nullptr;
			FString L;
			if (!O.IsValid() || !O->TryGetStringField(TEXT("location"), L) || L.IsEmpty() || !Self->Courses.IsValidIndex(I)) return;
			if (Self->Courses[I].Location.IsEmpty()) Self->Courses[I].Location = L;
			Self->Places.Add(Key, L);
			const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
			for (const auto& P : Self->Places) Out->SetStringField(P.Key, P.Value);
			FString T;
			FJsonSerializer::Serialize(Out, TJsonWriterFactory<>::Create(&T));
			FFileHelper::SaveStringToFile(T, *BrowsePlaces(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
			// (the rows look theirs up for themselves. One found by its town, or in its name's place, has to be put there)
			if (!Self->BrowseWords.IsEmpty() || Self->BrowseSort != TEXT("new") || Self->BrowseView == TEXT("map")) Self->FillBrowse();
		});
		return;
	}
}

// The page: its head and the search stay, the list is filled apart from them
void SOTGCourseBuilder::MakeBrowse()
{
	if (!BrowseBox.IsValid()) return;
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Font(otg::menu::Modern() ? otg::menu::Display(30) : Font(22, "Bold")).ColorAndOpacity(BrowseLit()).Text(FText::FromString(TEXT("Shared courses")))]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[BrowseText(TEXT("Courses other players have worked on and shared. Press See it to look at one on the map and get it."), 14, Soft)]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14, 0, 0, 0)[BrowseButton(TEXT("Back to the Course builder"), [this]() { Browse(false); })]
	];
	V->AddSlot().AutoHeight().Padding(0, 14, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
		[
			SNew(SEditableTextBox).Font(Font(14)).Text(FText::FromString(BrowseWords)).HintText(FText::FromString(TEXT("Course, town or player")))
			.OnTextChanged_Lambda([this](const FText& T) { BrowseWords = T.ToString().TrimStartAndEnd(); BrowseMost = BrowseFirst; FillBrowse(true); })
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 0, 0)
		[
			Dropdown({ TEXT("new"), TEXT("name") }, BrowseSort, [](const FString& K) { return FString(K == TEXT("new") ? TEXT("Newest first") : TEXT("By name")); },
				[this](const FString& K) { BrowseSort = K; MakeBrowse(); FillBrowse(true); }, 14)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)
		[
			Dropdown({ TEXT("full"), TEXT("compact"), TEXT("map") }, BrowseView, [](const FString& K) { return FString(K == TEXT("full") ? TEXT("Full details") : K == TEXT("map") ? TEXT("On a map") : TEXT("Compact list")); },
				[this](const FString& K) {
					BrowseView = K;
					if (GConfig) { GConfig->SetString(TEXT("OpenTeeGolf"), TEXT("SharedCoursesView"), *K, GGameUserSettingsIni); GConfig->Flush(false, GGameUserSettingsIni); }
					MakeBrowse();
					FillBrowse(true);
				}, 14)
		]
	];
	V->AddSlot().AutoHeight().Padding(0, 8, 0, 8)[SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Soft).AutoWrapText(true).Text_Lambda([this]() { return FText::FromString(BrowseSaid()); })];
	SAssignNew(BrowseList, SBox);
	BrowseCard.Reset();
	if (BrowseView == TEXT("map"))
	{
		if (!BrowseWorld.IsValid())
		{
			SAssignNew(BrowseWorld, SOTGWorldMap);
			BrowseWorld->bFew = true;
			BrowseWorld->SetCourses(&BrowseDots);
			BrowseWorld->OnPick = [this](int32 K) { if (BrowseDotOf.IsValidIndex(K)) BrowseOn(BrowseDotOf[K], false); };
		}
		// (the one picked under the map, not on it: the map's credit stays in sight)
		V->AddSlot().FillHeight(1)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 12, 0)[SNew(SBox).WidthOverride(360)[BrowseList.ToSharedRef()]]
			+ SHorizontalBox::Slot().FillWidth(1)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().FillHeight(1)[BrowseWorld.ToSharedRef()]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[SAssignNew(BrowseCard, SBox)]
			]
		];
	}
	else
	{
		// (the compact list's columns, named once)
		if (BrowseView == TEXT("compact")) V->AddSlot().AutoHeight().Padding(12, 0, 24, 4)[BrowseColumns(Text(TEXT("Course"), 12, Soft, "Bold"), Text(TEXT("Where"), 12, Soft, "Bold"), Text(TEXT("Shared by"), 12, Soft, "Bold"), Text(TEXT("Date"), 12, Soft, "Bold"), SNullWidget::NullWidget)];
		V->AddSlot().FillHeight(1)[BrowseList.ToSharedRef()];
	}
	V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[BrowseText(TEXT("Names and places from the map © OpenStreetMap contributors, under the ODbL."), 11, Soft)];
	BrowseBox->SetContent(Box(V, FMargin(24, 18), otg::menu::Modern() ? FLinearColor(FColor(20, 36, 30)) : FLinearColor(0.03f, 0.05f, 0.035f, 1.f)));
	BrowseBox->SetVisibility(bBrowse ? EVisibility::Visible : EVisibility::Collapsed);
	if (bBrowse) BrowseSeen = -1;
}

// How many there are, or why there are none
FString SOTGCourseBuilder::BrowseSaid() const
{
	const UOTGSharedCourses* L = Lib();
	if (!L) return FString();
	FString S;
	if (!L->HasList()) return L->ListProblem().IsEmpty() ? FString(TEXT("Getting the list…")) : L->ListProblem();
	if (!WorldError.IsEmpty()) return TEXT("The list of the world's courses can't be loaded, so there are no names to show. ") + WorldError;
	if (BrowseSeen < 0) return TEXT("Finding their names…");
	if (!Courses.Num()) return TEXT("The names can't be shown because the course helper isn't running.") + (Status.IsEmpty() ? FString() : TEXT(" ") + Status);
	if (!SharedAll.Num() && !Unnamed) S = TEXT("Nobody has shared a course yet.");
	else if (!BrowseWords.IsEmpty()) S = FString::Printf(TEXT("%d of %d courses"), BrowseFound, SharedAll.Num());
	else S = FString::Printf(TEXT("%d course%s"), SharedAll.Num(), SharedAll.Num() == 1 ? TEXT("") : TEXT("s"));
	if (Unnamed) S += FString::Printf(TEXT(". %d more %s too new on the map for this version of the game to name"), Unnamed, Unnamed == 1 ? TEXT("is") : TEXT("are"));
	if (!L->ListProblem().IsEmpty()) S += TEXT(". ") + L->ListProblem();
	return S;
}

void SOTGCourseBuilder::FillBrowse(bool bTop)
{
	if (!BrowseList.IsValid()) return;
	TArray<FString> Words;
	BrowseWords.ParseIntoArrayWS(Words);
	TArray<TPair<FString, const FShared*>> Rows;
	for (const FShared& S : SharedAll)
	{
		const FOTGMapCourse& M = Courses[S.Index];
		const FString Name = BrowseName(M);
		FString In = Name + TEXT("\n") + M.Name + TEXT("\n") + M.Location;
		for (const UOTGSharedCourses::FVersion& X : S.Versions) In += TEXT("\n") + X.By;
		if (!Words.ContainsByPredicate([&](const FString& W) { return !In.Contains(W); })) Rows.Emplace(Name, &S);
	}
	if (BrowseSort == TEXT("name")) Rows.StableSort([](const TPair<FString, const FShared*>& A, const TPair<FString, const FShared*>& B) { return A.Key < B.Key; });
	BrowseFound = Rows.Num();
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	for (int32 i = 0; i < FMath::Min(Rows.Num(), BrowseMost); i++)
	{
		const FShared& S = *Rows[i].Value;
		if (BrowseView == TEXT("map")) V->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[BrowseMapLine(S)];
		else if (BrowseView == TEXT("compact")) V->AddSlot().AutoHeight().Padding(0, 0, 0, 3)[BrowseLine(S)];
		else V->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[BrowseRow(S)];
	}
	if (BrowseView == TEXT("map"))
	{
		// (the map has all of them, by the names they go by here)
		BrowseDots.Reset();
		BrowseDotOf.Reset();
		for (const TPair<FString, const FShared*>& R : Rows)
		{
			FOTGMapCourse& M = BrowseDots.Add_GetRef(Courses[R.Value->Index]);
			M.Name = R.Key;
			BrowseDotOf.Add(R.Value->Index);
		}
		if (bTop) bBrowseFit = true;
		BrowseOn(BrowsePicked, false);
	}
	if (!Rows.Num() && SharedAll.Num())
		V->AddSlot().AutoHeight().Padding(0, 10)[BrowseText(TEXT("None of the shared courses match that. To build a course nobody has shared, go back to the Course builder and search there."), 14, Soft)];
	if (Rows.Num() > BrowseMost)
		V->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 4, 0, 8)[BrowseButton(FString::Printf(TEXT("Show %d more"), FMath::Min(BrowseFirst, Rows.Num() - BrowseMost)), [this]() { BrowseMost += BrowseFirst; FillBrowse(); })];
	const TArray<float> At = bTop ? TArray<float>() : otg::ui::Scrolls(BrowseList);
	BrowseList->SetContent(SNew(SScrollBox) + SScrollBox::Slot().Padding(0, 0, 12, 0)[V]);
	otg::ui::ScrollTo(BrowseList, At);
}

// Whether one of its versions is in the game here
bool SOTGCourseBuilder::BrowseTheirs(const FShared& S) const
{
	const UOTGSharedCourses* L = Lib();
	return L && Built.ContainsByPredicate([&](const FBuilt& B) { return !B.By.IsEmpty() && S.Versions.ContainsByPredicate([&](const UOTGSharedCourses::FVersion& X) { return X.Id == L->From(B.Id).Version; }); });
}

TSharedRef<SWidget> SOTGCourseBuilder::BrowseRow(const FShared& S)
{
	const int32 I = S.Index;
	// (the one recommended, or the newest)
	const UOTGSharedCourses::FVersion& V = S.Versions[0];
	TSharedRef<SHorizontalBox> Head = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(STextBlock).Font(Font(17, "Bold")).ColorAndOpacity(Ink)
			// (one without a name on the map goes by its town, once that's known)
			.Text_Lambda([this, I, At = FString(), Said = FString()]() mutable {
				const FString& Now = Courses[I].Location;
				if (Said.IsEmpty() || At != Now) { At = Now; Said = BrowseName(Courses[I]); }
				return FText::FromString(Said); })];
	auto Mark = [&Head](const TCHAR* W, const FLinearColor& Fill, const FLinearColor& Words) { Head->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 0, 0)[BrowseTag(W, Fill, Words)]; };
	if (V.bPick) Mark(TEXT("Recommended"), BrowseLit(), otg::menu::Forest);
	if (BrowseTheirs(S)) Mark(TEXT("You have this one"), FLinearColor(FColor(28, 82, 50)), Green);
	else if (!Courses[I].BuiltId.IsEmpty()) Mark(TEXT("You have your own"), FLinearColor(1, 1, 1, 0.14f), Ink);

	TSharedRef<SVerticalBox> Words = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Head]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 1, 0, 0)[SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Soft).AutoWrapText(true).Text_Lambda([this, I]() { return FText::FromString(Courses[I].Location); })
			.Visibility_Lambda([this, I]() { return Courses[I].Location.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })];
	if (!V.Note.IsEmpty()) Words->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[BrowseText(V.Note, 13, Ink)];
	// (whose it is, when, and what they did, in one line)
	TSharedRef<SHorizontalBox> Who = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[Text(TEXT("Shared by "), 12, Soft)]
		+ SHorizontalBox::Slot().AutoWidth()[Text(V.By, 12, Ink, "Bold")]
		+ SHorizontalBox::Slot().AutoWidth()[Text(TEXT("  ·  ") + BrowseDate(V.At), 12, Soft)];
	if (S.Versions.Num() > 1) Who->AddSlot().AutoWidth()[Text(FString::Printf(TEXT("  ·  %d versions"), S.Versions.Num()), 12, BrowseLit(), "Bold")];
	if (const FString Did = V.Did(); !Did.IsEmpty()) Who->AddSlot().FillWidth(1)[BrowseText(TEXT("  ·  ") + Did, 12, Soft)];
	Words->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Who];

	static const FSlateRoundedBoxBrush Edge(FLinearColor(1, 1, 1, 0.055f), 10.f, FLinearColor(1, 1, 1, 0.10f), 1.f);
	return SNew(SBorder).BorderImage(&Edge).Padding(FMargin(18, 12))
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Words]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16, 0, 0, 0)[BrowseButton(TEXT("See it"), [this, I]() { SeeShared(I); }, true)]
	];
}

// One line of the compact list: its note and what was done are in its tip
TSharedRef<SWidget> SOTGCourseBuilder::BrowseLine(const FShared& S)
{
	const int32 I = S.Index;
	const UOTGSharedCourses::FVersion& V = S.Versions[0];
	TSharedRef<SHorizontalBox> Name = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[BrowseShort(TAttribute<FText>::CreateLambda([this, I]() { return FText::FromString(BrowseName(Courses[I])); }), 14, Ink, "Bold")];
	auto Mark = [&Name](const TCHAR* W, const FLinearColor& Fill, const FLinearColor& Words) { Name->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)[BrowseTag(W, Fill, Words)]; };
	if (V.bPick) Mark(TEXT("Recommended"), BrowseLit(), otg::menu::Forest);
	if (BrowseTheirs(S)) Mark(TEXT("You have this one"), FLinearColor(FColor(28, 82, 50)), Green);
	else if (!Courses[I].BuiltId.IsEmpty()) Mark(TEXT("You have your own"), FLinearColor(1, 1, 1, 0.14f), Ink);
	FString Tip = V.Note;
	if (const FString Did = V.Did(); !Did.IsEmpty()) Tip += (Tip.IsEmpty() ? TEXT("") : TEXT("\n")) + Did;
	if (S.Versions.Num() > 1) Tip += (Tip.IsEmpty() ? TEXT("") : TEXT("\n")) + FString::Printf(TEXT("%d versions"), S.Versions.Num());
	static const FSlateRoundedBoxBrush Edge(FLinearColor(1, 1, 1, 0.055f), 6.f);
	return SNew(SBorder).BorderImage(&Edge).Padding(FMargin(12, 3)).ToolTipText(FText::FromString(Tip))
	[
		BrowseColumns(Name,
			BrowseShort(TAttribute<FText>::CreateLambda([this, I]() { return FText::FromString(Courses[I].Location); }), 12, Soft),
			BrowseShort(FText::FromString(V.By), 13, Ink),
			BrowseShort(FText::FromString(BrowseDate(V.At)), 12, Soft),
			Button(TEXT("See it"), [this, I]() { SeeShared(I); }, 12))
	];
}

// One beside the map: a click on it goes there
TSharedRef<SWidget> SOTGCourseBuilder::BrowseMapLine(const FShared& S)
{
	const int32 I = S.Index;
	static const FSlateRoundedBoxBrush Fill(FLinearColor::White, 6.f);
	return SNew(SButton).ButtonStyle(FCoreStyle::Get(), "NoBorder").ContentPadding(0).OnClicked_Lambda([this, I]() { BrowseOn(I, true); return FReply::Handled(); })
	[
		SNew(SBorder).BorderImage(&Fill).Padding(FMargin(12, 6)).BorderBackgroundColor_Lambda([this, I]() { return FSlateColor(FLinearColor(1, 1, 1, BrowsePicked == I ? 0.2f : 0.055f)); })
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[BrowseShort(TAttribute<FText>::CreateLambda([this, I]() { return FText::FromString(BrowseName(Courses[I])); }), 14, Ink, "Bold")]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 1, 0, 0)[BrowseShort(FText::FromString(TEXT("Shared by ") + S.Versions[0].By + TEXT("  ·  ") + BrowseDate(S.Versions[0].At)), 12, Soft)]
		]
	];
}

// One picked on the page's map, or none: its details and See it are under the map
void SOTGCourseBuilder::BrowseOn(int32 I, bool bFly)
{
	const int32 K = I == INDEX_NONE ? INDEX_NONE : BrowseDotOf.Find(I);
	BrowsePicked = K == INDEX_NONE ? INDEX_NONE : I;
	if (BrowseWorld.IsValid())
	{
		BrowseWorld->SetPicked(K);
		if (bFly && K != INDEX_NONE) BrowseWorld->FlyTo(BrowseDots[K].Lat, BrowseDots[K].Lon, 11);
	}
	if (!BrowseCard.IsValid()) return;
	const FShared* S = K == INDEX_NONE ? nullptr : SharedAll.FindByPredicate([I](const FShared& X) { return X.Index == I; });
	BrowseCard->SetContent(S ? BrowseRow(*S) : StaticCastSharedRef<SWidget>(BrowseText(TEXT("Click a course on the map or in the list. A number is several close together: click it to zoom in."), 13, Soft)));
}

// On the map, where its versions are
void SOTGCourseBuilder::SeeShared(int32 I)
{
	Browse(false);
	Pick(I, true);
	if (bSteps) GoStep(2);
}
