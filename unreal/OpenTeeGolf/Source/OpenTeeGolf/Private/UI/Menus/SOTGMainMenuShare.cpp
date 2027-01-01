// The main menu's shared courses (see SOTGMainMenu.h): "Share with everyone", a course of the player's and the mods
// they tick sent to the game's library, and "My shared courses", where each one is. The sending itself:
// OTGCourseLibrary.h. Nothing leads here unless UOTGCourseLibrary::Available().

#include "UI/Menus/SOTGMainMenu.h"
#include "App/OTGCourseLibrary.h"
#include "App/OTGFolders.h"
#include "App/OTGHelperSubsystem.h"
#include "App/OTGMods.h"
#include "App/OTGSharedCourses.h"
#include "Brushes/SlateImageBrush.h"
#include "Course/OTGCourseSubsystem.h"
#include "Course/OTGTextures.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"

#include "UI/Menus/SOTGMenuStyle.h"

namespace
{
	FString ShareMb(int64 Bytes) { return FString::Printf(TEXT("%.1f MB"), FMath::Max(0.1, Bytes / 1048576.0)); }
	FString SharePlural(int32 N, const TCHAR* One) { return FString::Printf(TEXT("%d %s%s"), N, One, N == 1 ? TEXT("") : TEXT("s")); }
	const FLinearColor& ShareLime() { return otg::menu::Modern() ? otg::menu::Lime : Accent; }
	// a line of ordinary words in a rounded tag, not capitals
	TSharedRef<SWidget> ShareTag(const FString& S, const FLinearColor& Fill, const FLinearColor& Words)
	{
		return SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(Fill).Padding(FMargin(10, 4)).VAlign(VAlign_Center)[Text(S, 12, Words, "Bold")];
	}
	TSharedRef<SWidget> ShareQuiet(const FString& Label, TFunction<void()> Do, const FLinearColor& Colour = Ink)
	{
		const FButtonStyle* Style = otg::menu::Modern() ? &otg::menu::Style(false) : &ButtonStyle(false);
		return SNew(SButton).ButtonStyle(Style).ContentPadding(FMargin(14, 8)).VAlign(VAlign_Center)
			.OnClicked_Lambda([Do]() { Do(); return FReply::Handled(); })[Text(Label, 14, Colour, "Bold")];
	}
	TSharedRef<SWidget> ShareTick(TFunction<bool()> Get, TFunction<void(bool)> Set)
	{
		return SNew(SCheckBox).IsChecked_Lambda([Get]() { return Get() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([Set](ECheckBoxState St) { Set(St == ECheckBoxState::Checked); });
	}
	const FString ShareWhen(const FDateTime& Utc)
	{
		const FString A = Ago(Utc);
		return A.Left(1).ToLower() + A.RightChop(1);
	}
	const FDateTime ShareLocal(const FDateTime& Utc) { return Utc + (FDateTime::Now() - FDateTime::UtcNow()); }
}

UOTGCourseLibrary* SOTGMainMenu::SharedLib() const
{
	UGameInstance* GI = UOTGCourseLibrary::Available() ? GameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UOTGCourseLibrary>() : nullptr;
}

// Each frame: either page again when there's something new on it. (Not while a name or note is being typed: the
// Share page is only made again when its look at the course is done)
void SOTGMainMenu::SharedTick()
{
	if (Page != EPage::Share && Page != EPage::Shared) return;
	UOTGCourseLibrary* L = SharedLib();
	if (!L) { GoToPage(EPage::Play); return; }
	if (Page == EPage::Shared) L->Refresh();
	int32& Seen = Page == EPage::Share ? ShareSeenLook : ShareSeen;
	const int32 Now = Page == EPage::Share ? L->LookRevision() : L->GetRevision();
	if (Seen == Now) return;
	Seen = Now;
	if (Page == EPage::Share && L->Look().bReady)
	{
		ShareTicked.Reset();
		for (const UOTGCourseLibrary::FMod& M : L->Look().Mods) if (M.Models) ShareTicked.Add(M.Key);
	}
	Rebuild();
}

void SOTGMainMenu::OpenShare(const FString& Id)
{
	UOTGCourseLibrary* L = SharedLib();
	const FOTGCourseInfo* Info = CourseList.FindByPredicate([&](const FOTGCourseInfo& C) { return C.Id == Id; });
	if (!L || !Info) return;
	if (UOTGCourseSubsystem* C = Courses(); C && C->NeedsName(Id)) { AskName(Id, false); return; }
	if (ShareOf != Id) ShareNote.Reset();
	ShareOf = Id;
	if (ShareBy.IsEmpty()) ShareBy = L->LastName();
	ShareTicked.Reset();
	bShareMine = false;
	ShareSaid.Reset();
	L->LookAt(*Info);
	GoToPage(EPage::Share);
}

// The way there from a course's own tools
TSharedRef<SWidget> SOTGMainMenu::ShareAllTool(const FOTGCourseInfo& Info)
{
	if (!SharedLib()) return SNullWidget::NullWidget;
	const FString Why = WhyNoShare(Info);
	auto Go = [this, Id = Info.Id]() { OpenShare(Id); };
	TSharedRef<SWidget> W = SNullWidget::NullWidget;
	const bool bHome = bModern && Page == EPage::Play && PlayView == EPlayView::Home;
	static const FString Art = FPaths::ProjectDir() / TEXT("MenuArt/Course/Share.svg");
	static const bool bArt = FPaths::FileExists(Art);
	if (bHome && bArt)
	{
		static const FSlateVectorImageBrush Icon(Art, FVector2D(18, 18));
		W = SNew(SButton).ButtonStyle(&TabStyle()).ContentPadding(FMargin(14, 10)).VAlign(VAlign_Center)
			.OnClicked_Lambda([Go]() { Go(); return FReply::Handled(); })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SImage).Image(&Icon).ColorAndOpacity(otg::menu::Lime)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)[Text(TEXT("Share with everyone"), 14, otg::menu::Lime, "Bold")]
			];
	}
	else if (bHome) W = Button(TEXT("Share with everyone"), Go, 14);
	else W = Ghost(TEXT("Share with everyone"), Go, 13);
	return SNew(SBox).IsEnabled(Why.IsEmpty()).ToolTipText(FText::FromString(Why.IsEmpty() ? FString(TEXT("Put your version in the game's library, where anyone can download it")) : Why))[W];
}

// A course that came from the library: whose version it is, and the way to their newer one when there is one. (Up: over it)
TSharedRef<SWidget> SOTGMainMenu::CameFromLine(const FOTGCourseInfo& Info, float Up)
{
	const UOTGSharedCourses* L = UOTGSharedCourses::Of(GameInstance());
	const FString Whose = L ? L->From(Info.Id).By : FString();
	if (Whose.IsEmpty()) return SNullWidget::NullWidget;
	const UOTGSharedCourses::FVersion* N = L->Newer(Info.Id);
	const bool bNewer = N != nullptr, bNamed = N && N->Id == L->From(Info.Id).Version;
	const TSharedRef<SHorizontalBox> R = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[Text(bNamed ? FString(TEXT("This course has a new name in the shared courses.")) : bNewer ? FString::Printf(TEXT("%s has shared a newer version of this course."), *Whose) : FString::Printf(TEXT("%s's version, from the shared courses."), *Whose), 13, bNewer ? Gold : Dim, bNewer ? "Bold" : "Regular")];
	if (bNewer) R->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 0, 0)[ShareQuiet(TEXT("See it"), [this, Id = Info.Id]() { GoToPage(EPage::Build); if (Builder.IsValid()) Builder->Show(Id); })];
	return SNew(SBox).Padding(FMargin(0, Up, 0, 0))[R];
}

TSharedRef<SWidget> SOTGMainMenu::MySharedLink(int32 Size)
{
	return SharedLib() ? Ghost(TEXT("My shared courses"), [this]() { GoToPage(EPage::Shared); }, Size) : SNullWidget::NullWidget;
}

TSharedRef<SWidget> SOTGMainMenu::AllSharedLink(int32 Size)
{
	if (!SharedLib()) return SNullWidget::NullWidget;
	return SNew(SBox).ToolTipText(FText::FromString(TEXT("Every course other players have shared, in one list")))
		[Ghost(TEXT("Shared courses"), [this]() { OpenAllShared(); }, Size)];
}

void SOTGMainMenu::OpenAllShared()
{
	GoToPage(EPage::Build);
	if (Builder.IsValid()) Builder->Browse(true);
}

TSharedRef<SWidget> SOTGMainMenu::SharePage()
{
	UOTGCourseLibrary* L = SharedLib();
	const FOTGCourseInfo* Found = CourseList.FindByPredicate([this](const FOTGCourseInfo& C) { return C.Id == ShareOf; });
	const TSharedRef<SWidget> Back = ShareQuiet(TEXT("Back to the course"), [this]() { GoToPage(EPage::Play); });
	if (!L || !Found) return SetPage(SetHeader(TEXT("Share with everyone"), TEXT("That course isn't here any more."), Back), {});
	const FOTGCourseInfo Info = *Found;
	const TSharedRef<SWidget> Header = SetHeader(TEXT("Share with everyone"), FString::Printf(TEXT("%s goes in the game's library, where anyone can download your version."), *Info.Name), Back);
	const UOTGCourseLibrary::FLook& K = L->Look();
	auto ToFile = [this, Info]() {
		FString Where, Why;
		ShareSaid = ShareCourse(Info, Where, Why) ? FString::Printf(TEXT("Saved %s in %s."), *FPaths::GetCleanFilename(Where), *otg::folders::Shown(TEXT("Shared"))) : Why;
		Rebuild();
	};
	if (K.bReady && !K.Problem.IsEmpty())
	{
		FSetCard P;
		P.Wide(Para(K.Problem, 16, Gold));
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 16, 16)[Header]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 16, 0)[P.Make(TEXT("This one can't be shared"))];
	}
	TWeakObjectPtr<UOTGCourseLibrary> Lib(L);

	// ---- what people see
	FSetCard C;
	auto Field = [&C](const TCHAR* Label, const TCHAR* Help, const TSharedRef<SWidget>& Box) {
		C.Wide(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.36f).Padding(0, 4, 20, 0)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(Label, 15, Ink, "Bold")]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 0)[Para(Help, 12, Dim)]
			]
			+ SHorizontalBox::Slot().FillWidth(0.64f)[Box]);
	};
	Field(TEXT("Your name or nickname"), TEXT("Shown as who made this version, so you get the credit. Not the course's name."),
		SNew(SEditableTextBox).Style(&SearchStyle()).Font(Font(16)).Text(FText::FromString(ShareBy))
			.MaximumLength(UOTGCourseLibrary::MostBy)
			.OnTextChanged_Lambda([this](const FText& T) { ShareBy = T.ToString(); }));
	Field(TEXT("A short note"), TEXT("What you did to the course. Leave the course's name out: people see which one it is."),
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBox).HeightOverride(84)
			[
				SNew(SMultiLineEditableTextBox).Style(&SearchStyle()).Font(Font(15)).AutoWrapText(true).Text(FText::FromString(ShareNote))
				.OnTextChanged_Lambda([this](const FText& T) { ShareNote = T.ToString(); })
			]
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0, 4, 0, 0)
		[
			SNew(STextBlock).Font(Font(12))
			.Text_Lambda([this]() { return FText::FromString(FString::Printf(TEXT("%d of %d"), ShareNote.Len(), UOTGCourseLibrary::MostNote)); })
			.ColorAndOpacity_Lambda([this]() { return FSlateColor(ShareNote.Len() > UOTGCourseLibrary::MostNote ? Warn : Dim); })
		]);

	// ---- the mods
	TSharedRef<SVerticalBox> Mods = SNew(SVerticalBox);
	Mods->AddSlot().AutoHeight()[Caps(TEXT("Your mods on this course"), 12, ShareLime())];
	if (!K.bReady) Mods->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[Para(TEXT("Looking at the course and your mods..."), 14, Dim)];
	else if (!K.Mods.Num()) Mods->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Para(TEXT("None. The course goes on its own."), 13, Dim)];
	else Mods->AddSlot().AutoHeight().Padding(0, 4, 0, 4)[Para(TEXT("Without them, people see the game's own buildings and grass instead."), 13, Dim)];
	for (const UOTGCourseLibrary::FMod& M : K.Mods)
	{
		TSharedRef<SHorizontalBox> R = SNew(SHorizontalBox);
		R->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 14, 0)
			[ShareTick([this, Key = M.Key]() { return ShareTicked.Contains(Key); }, [this, Key = M.Key](bool b) { if (b) ShareTicked.Add(Key); else ShareTicked.Remove(Key); })];
		if (const FSlateBrush* Pic = M.Picture.IsEmpty() ? nullptr : SharePicture(M.Picture))
			R->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 14, 0)[SNew(SBox).WidthOverride(56).HeightOverride(40)[SNew(SScaleBox).Stretch(EStretch::ScaleToFill).Clipping(EWidgetClipping::ClipToBounds)[SNew(SImage).Image(Pic)]]];
		R->AddSlot().FillWidth(1).VAlign(VAlign_Center)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(M.Name, 15, Ink, "Bold")]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Para(M.Words, 13, Dim)]
		];
		R->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(16, 0, 0, 0)[Text(ShareMb(M.Bytes), 14, Soft, "Bold")];
		Mods->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[SNew(SBorder).BorderImage(InsetBrush()).Padding(FMargin(14, 11))[R]];
	}
	if (K.Missing.Num())
	{
		TArray<FString> Some;
		for (const FString& S : K.Missing) if (Some.Num() < 5) Some.Add(S);
		Mods->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[Para(FString::Printf(TEXT("Not going with it, as you don't have the mod or it's turned off: %s%s. People won't see %s."), *FString::Join(Some, TEXT(", ")),
			*(K.Missing.Num() > Some.Num() ? FString::Printf(TEXT(" and %d more"), K.Missing.Num() - Some.Num()) : FString()), K.Missing.Num() == 1 ? TEXT("it") : TEXT("those")), 13, Gold)];
	}
	C.Wide(Mods, FMargin(0, 14));
	if (K.FromPhoto)
	{
		FString T = K.FromPhoto == 1 ? TEXT("1 shape came from the aerial photo, like a stream's banks or a green the map doesn't have. It isn't sent: each player's PC finds it again in its own photo, so it may look a little different.")
			: FString::Printf(TEXT("%d shapes came from the aerial photo, like a stream's banks or a green the map doesn't have. They aren't sent: each player's PC finds them again in its own photo, so they may look a little different."), K.FromPhoto);
		if (K.FromPhotoOwn) T += K.FromPhotoOwn == 1 ? FString(TEXT(" You changed or added one of them, and that won't go with the course.")) : FString::Printf(TEXT(" You changed or added %d of them, and that won't go with the course."), K.FromPhotoOwn);
		C.Wide(Para(T, 13, K.FromPhotoOwn ? Gold : Dim));
	}
	if (!K.From.IsEmpty()) C.Wide(Para(FString::Printf(TEXT("You began with %s's version. Say in the note what you changed: the library keeps that yours is based on theirs."), *K.From), 13, Dim));

	C.Wide(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 2, 14, 0)[ShareTick([this]() { return bShareMine; }, [this](bool b) { bShareMine = b; })]
		+ SHorizontalBox::Slot().FillWidth(1)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("I made this, or I'm allowed to share it"), 15, Ink, "Bold")]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 0)[Para(TEXT("Models you bought, such as ones from Fab, usually can't be passed on. Untick those mods."), 13, Dim)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[Para(TEXT("By uploading, you agree that others may play it, change it and share it again in Big Splash Golf, with credit to you."), 13, Ink)]
		]);

	// ---- sending it. Why not yet, in words, beside the button
	auto Not = [this, Lib]() -> FString {
		if (!Lib.IsValid() || !Lib->Look().bReady) return TEXT("Looking at the course...");
		if (Lib->BytesWith(ShareTicked) > UOTGCourseLibrary::MostBytes) return TEXT("Too big: the most is 50 MB. Untick a mod.");
		const FString W = UOTGCourseLibrary::Wrong(ShareBy, ShareNote);
		return !W.IsEmpty() ? W : bShareMine ? FString() : TEXT("Tick that you made it, or may share it.");
	};
	const FButtonStyle* Main = otg::menu::Modern() ? &otg::menu::Style(true) : &ButtonStyle(true);
	C.Wide(SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SButton).ButtonStyle(Main).ContentPadding(FMargin(22, 12)).IsEnabled_Lambda([Not]() { return Not().IsEmpty(); })
			.OnClicked_Lambda([this, Info]() {
				if (UOTGCourseLibrary* X = SharedLib())
				{
					if (X->Share(Info, ShareBy, ShareNote, ShareTicked, ShareSaid)) { ShareNote.Reset(); bShareMine = false; GoToPage(EPage::Shared); }
					else Rebuild();
				}
				return FReply::Handled();
			})
			[Text(TEXT("Upload"), 16, otg::menu::Modern() ? otg::menu::Forest : Ink, "Bold")]
		]
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(16, 0)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Font(Font(15, "Bold")).ColorAndOpacity(Ink).Text_Lambda([this, Lib]() { return FText::FromString(!Lib.IsValid() || !Lib->Look().bReady ? FString() : FString::Printf(TEXT("%s to upload"), *ShareMb(Lib->BytesWith(ShareTicked)))); })]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[SNew(STextBlock).Font(Font(13)).AutoWrapText(true).ColorAndOpacity(Dim).Text_Lambda([Not]() { const FString S = Not(); return FText::FromString(S.IsEmpty() ? FString(TEXT("The most is 50 MB")) : S); })]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Ghost(TEXT("Save as a file for a friend instead"), ToFile, 13)], FMargin(0, 16, 0, 4));
	if (!ShareSaid.IsEmpty()) C.Wide(Para(ShareSaid, 14, Gold));

	// ---- how it will look
	TSharedRef<SWrapBox> Tags = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(8, 8));
	const FLinearColor TagFill(1, 1, 1, 0.10f);
	int32 N = 0;
	if (K.Trees) { N++; Tags->AddSlot()[ShareTag(SharePlural(K.Trees, TEXT("tree")) + TEXT(" placed"), TagFill, Ink)]; }
	auto Models = [this, Lib]() { int32 Num = 0; if (Lib.IsValid()) for (const UOTGCourseLibrary::FMod& M : Lib->Look().Mods) if (ShareTicked.Contains(M.Key)) Num += M.Models; return Num; };
	Tags->AddSlot()
	[
		SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(TagFill).Padding(FMargin(10, 4)).Visibility_Lambda([Models]() { return Models() ? EVisibility::Visible : EVisibility::Collapsed; })
		[SNew(STextBlock).Font(Font(12, "Bold")).ColorAndOpacity(Ink).Text_Lambda([Models]() { return FText::FromString(SharePlural(Models(), TEXT("model"))); })]
	];
	if (K.bOther || K.Changed.Num()) { N++; Tags->AddSlot()[ShareTag(N > 1 ? TEXT("Other changes") : TEXT("Course changes"), TagFill, Ink)]; }
	FSetCard Looks;
	Looks.Wide(SNew(SBorder).BorderImage(InsetBrush()).Padding(FMargin(16, 14))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1)[SNew(STextBlock).Font(Font(18, "Bold")).ColorAndOpacity(Ink).AutoWrapText(true).Text_Lambda([this]() { const FString S = ShareBy.TrimStartAndEnd(); return FText::FromString(S.IsEmpty() ? FString(TEXT("Your name here")) : S); })]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(TEXT("today"), 12, Dim)]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Soft).AutoWrapText(true).Text_Lambda([this]() { return FText::FromString(ShareNote.Replace(TEXT("\n"), TEXT(" ")).Replace(TEXT("\r"), TEXT("")).TrimStartAndEnd()); })]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[Tags]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Dim).Text_Lambda([this, Lib]() { return FText::FromString(!Lib.IsValid() || !Lib->Look().bReady ? FString() : ShareMb(Lib->BytesWith(ShareTicked)) + TEXT(" download")); })]
		]);
	FSetCard Know;
	TSharedRef<SVerticalBox> Kn = SNew(SVerticalBox);
	auto Tell = [&Kn](const TCHAR* Head, const TCHAR* Words) {
		Kn->AddSlot().AutoHeight().Padding(0, 0, 0, 14)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Text(Head, 15, Ink, "Bold")]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2, 0, 0)[Para(Words, 13, Dim)]
		];
	};
	Tell(TEXT("Still being tested"), TEXT("Sharing is new, so something may go wrong. Your own course on this PC isn't changed by it."));
	Tell(TEXT("It's checked first"), TEXT("A person looks at every course before anyone else can get it."));
	Tell(TEXT("What's sent"), TEXT("The course's design, your changes, the mods ticked here, and the name and note. If you built it on your own height files, its heights go too. No aerial photos, no scores and no players."));
	Tell(TEXT("You can take it down"), TEXT("Any time, under My shared courses. People who already have it keep their copy."));
	Tell(TEXT("Stopping floods of uploads"), TEXT("The server keeps a scrambled form of your internet address for one day."));
	Kn->AddSlot().AutoHeight().HAlign(HAlign_Left)[SNew(SBox).Padding(FMargin(-10, 0, 0, 0))[MySharedLink(14)]];
	Know.Wide(Kn);

	TSharedPtr<SScrollBox> Box;
	const TSharedRef<SWidget> P = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 16)[Header]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.62f).Padding(0, 0, 18, 0)[C.Make(TEXT("What people see"))]
			+ SHorizontalBox::Slot().FillWidth(0.38f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)[Looks.Make(TEXT("How it will look to others"))]
				+ SVerticalBox::Slot().AutoHeight()[Know.Make(TEXT("Good to know"))]
			]
		];
	SAssignNew(Box, SScrollBox) + SScrollBox::Slot().Padding(FMargin(0, 0, 16, 16))[P];
	ShareScroll = Box;
	return Box.ToSharedRef();
}

// A mod's own picture, small
const FSlateBrush* SOTGMainMenu::SharePicture(const FString& File)
{
	const FString Key = TEXT("#mod/") + File;
	if (const auto* Have = Photos.Find(Key)) return Have->Get();
	UTexture2D* T = otg::LoadTexture(File, otg::ETexKind::Photo, 256, GetTransientPackage());
	if (!T) return nullptr;
	FolderPhotos.Add(Key, TStrongObjectPtr<UTexture2D>(T));
	auto Brush = MakeShared<FSlateBrush>();
	Brush->SetResourceObject(T);
	Brush->ImageSize = FVector2D(T->GetSizeX(), T->GetSizeY());
	Photos.Add(Key, Brush);
	return &Brush.Get();
}

TSharedRef<SWidget> SOTGMainMenu::SharedPage()
{
	using EState = UOTGCourseLibrary::EState;
	UOTGCourseLibrary* L = SharedLib();
	const TSharedRef<SWidget> Header = SetHeader(TEXT("My shared courses"), TEXT("What you've put in the library, and where each one is."), ShareQuiet(TEXT("Back to Play"), [this]() { GoToPage(EPage::Play); }));
	TArray<TSharedRef<SWidget>> Cards;
	if (!L) return SetPage(Header, Cards);
	if (!L->GetProblem().IsEmpty()) Cards.Add(Card(Para(L->GetProblem(), 14, Gold)));
	const TArray<UOTGCourseLibrary::FShown> All = L->Shares();
	TWeakObjectPtr<UOTGCourseLibrary> Lib(L);
	FSetCard C;
	if (!All.Num()) C.Wide(Para(TEXT("Nothing yet. Pick one of your courses on the Play page, then press Share with everyone."), 15));
	for (const UOTGCourseLibrary::FShown& S : All)
	{
		const bool bHere = CourseList.ContainsByPredicate([&](const FOTGCourseInfo& I) { return I.Id == S.CourseId; });
		const FString Key = S.Key;
		FString Badge, Say;
		FLinearColor Fill(1, 1, 1, 0.12f), Words = Ink;
		TArray<TSharedRef<SWidget>> Buttons;
		auto Do = [this, Key](void (UOTGCourseLibrary::*What)(const FString&)) { return [this, Key, What]() { ShareConfirm.Reset(); if (UOTGCourseLibrary* X = SharedLib()) (X->*What)(Key); Rebuild(); }; };
		auto Afresh = [this, Id = S.CourseId]() { OpenShare(Id); };
		const bool bAsked = ShareConfirm == Key;
		if (bAsked)
		{
			Buttons.Add(ShareQuiet(S.State == EState::Live ? TEXT("Yes, take it down") : TEXT("Yes, take it back"), Do(&UOTGCourseLibrary::TakeDown), Warn));
			Buttons.Add(ShareQuiet(TEXT("Cancel"), [this]() { ShareConfirm.Reset(); Rebuild(); }));
		}
		switch (S.State)
		{
		case EState::Packing: Badge = TEXT("Getting ready"); Say = TEXT("Packing it to send."); Buttons.Add(ShareQuiet(TEXT("Stop"), Do(&UOTGCourseLibrary::Stop))); break;
		case EState::Uploading: Badge = TEXT("Uploading"); Say = S.Why; Buttons.Add(ShareQuiet(TEXT("Stop"), Do(&UOTGCourseLibrary::Stop))); break;
		case EState::Failed:
			Badge = TEXT("Not sent"); Fill = FLinearColor(FColor(95, 40, 30)); Words = Warn; Say = S.Why;
			Buttons.Add(ShareQuiet(TEXT("Try again"), Do(&UOTGCourseLibrary::TryAgain)));
			Buttons.Add(ShareQuiet(TEXT("Remove"), Do(&UOTGCourseLibrary::Remove)));
			break;
		case EState::Waiting:
			Badge = TEXT("Waiting to be checked"); Fill = FLinearColor(FColor(92, 66, 18)); Words = Gold;
			Say = bAsked ? FString(TEXT("Take it back? It won't be checked. You can share the course again later.")) : FString::Printf(TEXT("Sent %s. You can still take it back."), *ShareWhen(S.At));
			if (!bAsked) Buttons.Add(ShareQuiet(TEXT("Take it back"), [this, Key]() { ShareConfirm = Key; Rebuild(); }));
			break;
		case EState::Live:
			Badge = TEXT("In the library"); Fill = FLinearColor(FColor(28, 82, 50)); Words = FLinearColor(0.55f, 0.95f, 0.62f);
			Say = bAsked ? FString(TEXT("Take it down? Nobody new can get it. People who already have it keep their copy."))
				: FString::Printf(TEXT("%s since %s."), *(S.Versions > 1 ? FString::Printf(TEXT("Version %d of the %d there, out"), S.Version, S.Versions) : FString(TEXT("Out"))), *ShareLocal(S.At).ToFormattedString(TEXT("%d %B")).Replace(TEXT(" 0"), TEXT(" ")));
			if (!bAsked)
			{
				if (bHere) Buttons.Add(ShareQuiet(TEXT("Send a new version"), Afresh));
				Buttons.Add(ShareQuiet(TEXT("Take it down…"), [this, Key]() { ShareConfirm = Key; Rebuild(); }, Warn));
			}
			break;
		default:
			Badge = S.State == EState::Refused ? TEXT("Turned down") : TEXT("Taken out of the library"); Fill = FLinearColor(FColor(95, 40, 30)); Words = Warn;
			Say = S.Why.IsEmpty() ? FString() : TEXT("Why: ") + S.Why;
			if (bHere) Buttons.Add(ShareQuiet(TEXT("Fix and send again"), Afresh));
			Buttons.Add(ShareQuiet(TEXT("Remove"), Do(&UOTGCourseLibrary::Remove)));
			break;
		}
		const TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		V->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(S.Name, 18, Ink, "Bold")]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 0, 0)[ShareTag(Badge, Fill, Words)]
		];
		if (!S.Where.IsEmpty()) V->AddSlot().AutoHeight().Padding(0, 3, 0, 0)[Para(S.Where, 13, Dim)];
		if (S.State == EState::Uploading)
			V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(380).HeightOverride(8)
					[
						SNew(SOverlay)
						+ SOverlay::Slot()[SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(FLinearColor(0, 0, 0, 0.55f)).Padding(0)]
						+ SOverlay::Slot().HAlign(HAlign_Left)
						[
							SNew(SBox).WidthOverride_Lambda([Lib, Key, All_ = S.Bytes]() { return FOptionalSize(!Lib.IsValid() || All_ <= 0 ? 0.f : 380.f * float(double(Lib->SentBytes(Key)) / double(All_))); })
							[SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(ShareLime()).Padding(0)]
						]
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14, 0, 0, 0)
				[SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Dim).Text_Lambda([Lib, Key, All_ = S.Bytes]() { return FText::FromString(FString::Printf(TEXT("%.1f of %s"), Lib.IsValid() ? Lib->SentBytes(Key) / 1048576.0 : 0.0, *ShareMb(All_))); })]
			];
		if (!Say.IsEmpty()) V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Para(Say, 14, bAsked ? Gold : Soft)];
		const TSharedRef<SHorizontalBox> R = SNew(SHorizontalBox);
		const FSlateBrush* Pic = bHere ? PhotoOf(S.CourseId, EPhoto::Header) : nullptr;
		R->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 18, 0)
		[
			SNew(SBox).WidthOverride(150).HeightOverride(84)
			[Pic ? StaticCastSharedRef<SWidget>(SNew(SScaleBox).Stretch(EStretch::ScaleToFill).Clipping(EWidgetClipping::ClipToBounds)[SNew(SImage).Image(Pic)]) : StaticCastSharedRef<SWidget>(SNew(SBorder).BorderImage(InsetBrush()))]
		];
		R->AddSlot().FillWidth(1).VAlign(VAlign_Center)[V];
		for (const TSharedRef<SWidget>& B : Buttons) R->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(14, 0, 0, 0)[B];
		C.Wide(R, FMargin(0, 14));
	}
	const TSharedRef<SVerticalBox> P = SNew(SVerticalBox);
	P->AddSlot().AutoHeight().Padding(0, 0, 0, 16)[Header];
	for (const TSharedRef<SWidget>& W : Cards) P->AddSlot().AutoHeight().Padding(0, 0, 0, 14)[W];
	P->AddSlot().AutoHeight().Padding(0, 0, 0, 14)[Card(C.Rows, FMargin(24, 10))];
	P->AddSlot().AutoHeight().Padding(4, 4, 0, 0)[Para(TEXT("If the connection drops, the upload carries on from the last whole file. You can keep playing while it uploads."), 13, Dim)];
	TSharedPtr<SScrollBox> Box;
	SAssignNew(Box, SScrollBox) + SScrollBox::Slot().Padding(FMargin(0, 0, 16, 16))[P];
	ShareScroll = Box;
	return Box.ToSharedRef();
}

// -sharetest=<id>,<id>...: (with -courselibrary=<a pretend one>) the Play page photographed, then each course's Share page
// and it sent, and My shared courses each time something on it changes (none: only that). "share: " lines in the log say how it goes. The
// game closes when -sharetestfor=<seconds> are up. -sharetestlook: the pages only, nothing sent
void SOTGMainMenu::ShareTest(const FString& Ids)
{
	struct FState { TArray<FString> Ids; int32 Wait = 3, Shots = 0; bool bPlay = false, bPage = false, bShot = false; double Until = 0; FString Last; };
	TSharedRef<FState> T = MakeShared<FState>();
	if (Ids != TEXT("none")) Ids.ParseIntoArray(T->Ids, TEXT(","));
	float For = 60;
	FParse::Value(FCommandLine::Get(), TEXT("sharetestfor="), For);
	T->Until = FPlatformTime::Seconds() + For;
	if (T->Ids.Num()) { Page = EPage::Play; Setup.CourseId = T->Ids[0]; }
	RegisterActiveTimer(1.f, FWidgetActiveTimerDelegate::CreateLambda([this, T](double, float) {
		auto Shot = [](const FString& N) { if (GEngine) GEngine->Exec(nullptr, *FString::Printf(TEXT("OTG.Shot %s"), *N)); };
		UOTGCourseLibrary* L = SharedLib();
		if (FPlatformTime::Seconds() > T->Until || !L) { UE_LOG(LogTemp, Display, TEXT("share: end%s"), L ? TEXT("") : TEXT(", no library")); if (GEngine) GEngine->Exec(nullptr, TEXT("quit")); return EActiveTimerReturnType::Stop; }
		if (T->Wait-- > 0) return EActiveTimerReturnType::Continue;
		if (!T->bPlay) { T->bPlay = true; T->Wait = 1; Shot(TEXT("share_play")); return EActiveTimerReturnType::Continue; }
		if (T->Ids.Num())
		{
			if (!T->bPage)
			{
				if (ShareBy.IsEmpty()) ShareBy = TEXT("BackyardBob");
				OpenShare(T->Ids[0]);
				ShareNote = TEXT("Every tree by the greens checked against photos. Clubhouse, barn and the 19th hole are in.");
				T->bPage = true;
				return EActiveTimerReturnType::Continue;
			}
			if (Page != EPage::Share || !L->Look().bReady) return EActiveTimerReturnType::Continue;
			if (!T->bShot) { bShareMine = true; T->bShot = true; T->Wait = 2; Rebuild(); return EActiveTimerReturnType::Continue; }
			if (T->Shots < 1)
			{
				Shot(TEXT("share_page_") + T->Ids[0]);
				T->Shots = 1;
				const UOTGCourseLibrary::FLook& K = L->Look();
				UE_LOG(LogTemp, Display, TEXT("share: look %s trees=%d other=%d photo=%d/%d bytes=%lld mods=%d missing=[%s] changed=[%s] problem=[%s]"), *K.CourseId, K.Trees, K.bOther, K.FromPhotoOwn, K.FromPhoto, L->BytesWith(ShareTicked), K.Mods.Num(), *FString::Join(K.Missing, TEXT("; ")), *FString::Join(K.Changed, TEXT("; ")), *K.Problem);
				return EActiveTimerReturnType::Continue;
			}
			const FOTGCourseInfo* Info = CourseList.FindByPredicate([&](const FOTGCourseInfo& C) { return C.Id == T->Ids[0]; });
			FString Why;
			if (Info && !FParse::Param(FCommandLine::Get(), TEXT("sharetestlook"))) UE_LOG(LogTemp, Display, TEXT("share: sent %s: %d %s"), *Info->Id, L->Share(*Info, ShareBy, ShareNote, ShareTicked, Why), *Why);
			T->Ids.RemoveAt(0);
			T->bPage = T->bShot = false;
			T->Shots = 0;
			GoToPage(EPage::Shared);
			return EActiveTimerReturnType::Continue;
		}
		if (Page != EPage::Shared) GoToPage(EPage::Shared);
		L->Refresh(true);
		FString Now;
		static const TCHAR* Names[] = { TEXT("packing"), TEXT("uploading"), TEXT("failed"), TEXT("waiting"), TEXT("live"), TEXT("refused"), TEXT("removed") };
		for (const UOTGCourseLibrary::FShown& S : L->Shares()) Now += FString::Printf(TEXT("%s=%s (%s) "), *S.CourseId, Names[int32(S.State)], *S.Why);
		if (Now != T->Last) { T->Last = Now; UE_LOG(LogTemp, Display, TEXT("share: %s"), *Now); Shot(FString::Printf(TEXT("share_mine_%02d"), ++T->Shots)); }
		return EActiveTimerReturnType::Continue;
	}));
}
