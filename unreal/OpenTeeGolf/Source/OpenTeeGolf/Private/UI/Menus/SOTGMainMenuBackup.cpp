// The main menu's Online backup page (see SOTGMainMenu.h): turned on with a new sync code or one from
// another PC, how it's going, and what's online downloaded or deleted. The backup itself: OTGOnlineBackup.h.

#include "UI/Menus/SOTGMainMenu.h"
#include "App/OTGHelperSubsystem.h"
#include "App/OTGMods.h"
#include "App/OTGNetSubsystem.h"
#include "App/OTGOnlineBackup.h"
#include "HAL/PlatformApplicationMisc.h"

#include "UI/Menus/SOTGMenuStyle.h"

UOTGOnlineBackup* SOTGMainMenu::Backup() const
{
	UGameInstance* GI = GameInstance();
	return GI ? GI->GetSubsystem<UOTGOnlineBackup>() : nullptr;
}

// Each frame: the page again when there's something new to show, and the players again when the backup
// has changed them. Not under someone editing them: it waits until they're done
void SOTGMainMenu::BackupTick()
{
	UOTGOnlineBackup* B = Backup();
	if (!B) return;
	if (Page == EPage::Players) B->Hold();
	if (B->GetDataRevision() != SeenBackupData)
	{
		SeenBackupData = B->GetDataRevision();
		Profiles = FOTGPlayers::Load();
		Setup.Picked = FOTGPlayers::LoadSetup().Picked;
		Setup.Teams = FOTGPlayers::LoadSetup().Teams;
		Setup.Picked.RemoveAll([&](const FString& Id) { return !Profiles.ContainsByPredicate([&](const FOTGPlayerProfile& P) { return P.Id == Id; }); });
		LoadOnline();
		if (Page == EPage::Players) Draft = Profiles;
		if (Page == EPage::Play || Page == EPage::Players || Page == EPage::Clubs || Page == EPage::History) Rebuild();
	}
	if (B->GetRevision() != SeenBackup)
	{
		SeenBackup = B->GetRevision();
		if (Page == EPage::Backup) Rebuild();
	}
}

// The courses: how many are backed up, and each one there's something to do about
void SOTGMainMenu::BackupCourses(TArray<TSharedRef<SWidget>>& Cards, UOTGOnlineBackup& B)
{
	using ECourse = UOTGOnlineBackup::ECourse;
	if (!B.LooksAfterCourses()) return;
	const bool bBusy = B.IsBusy();
	const bool bNet = Net() && Net()->InSession();   // (no building in an online game)
	UOTGHelperSubsystem* H = Helper();
	const TArray<UOTGOnlineBackup::FCourse> All = B.Courses();
	int32 Kept = 0, Waiting = 0;
	for (const UOTGOnlineBackup::FCourse& C : All) { Kept += C.State != ECourse::Waiting && C.State != ECourse::Deleted && C.State != ECourse::TooBig; Waiting += C.State == ECourse::Waiting; }

	auto Row = [](const TArray<TSharedRef<SWidget>>& L) {
		TSharedRef<SHorizontalBox> X = SNew(SHorizontalBox);
		for (const TSharedRef<SWidget>& W : L) X->AddSlot().AutoWidth().Padding(0, 0, 8, 0)[W];
		return X;
	};
	auto Ask = [this, bBusy](const TCHAR* Label, int32 Which, const FString& Key) {
		return SNew(SBox).IsEnabled(!bBusy)[Button(Label, [this, Which, Key]() { BackupConfirm = Which; BackupCourse = Key; BackupCourseNote.Empty(); Rebuild(); }, 14)];
	};
	auto Do = [this, bBusy](const TCHAR* Label, TFunction<void(UOTGOnlineBackup&)> What) {
		return SNew(SBox).IsEnabled(!bBusy)[Button(Label, [this, What]() { BackupConfirm = 0; BackupCourseNote.Empty(); if (UOTGOnlineBackup* X = Backup()) What(*X); Rebuild(); }, 14)];
	};
	auto Build = [&](const TCHAR* Label, const FString& Key) {
		return SNew(SBox).IsEnabled(!bBusy && !bNet)[Button(Label, [this, Key]() {
			BackupConfirm = 0;
			UOTGOnlineBackup* X = Backup();
			FString File;
			if (!X || !X->CourseFile(Key, File)) BackupCourseNote = TEXT("Couldn't read that course. Press Back up now and try again.");
			else
			{
				if (LoadShared(File, BackupCourseNote)) { BackupCourseNote = TEXT("Building it now. It shows in your courses when it's ready."); X->CourseBuilding(Key); }
				IFileManager::Get().Delete(*File, false, true, true);
			}
			Rebuild();
		}, 14)];
	};

	FSetCard C;
	C.Wide(Para(!All.Num() ? FString(TEXT("No courses yet. The ones you build are backed up by themselves."))
		: FString::Printf(TEXT("%d backed up%s."), Kept, Waiting ? *FString::Printf(TEXT(", %d waiting to be sent"), Waiting) : TEXT("")), 14));
	if (!BackupCourseNote.IsEmpty()) C.Wide(Para(BackupCourseNote, 13, Gold));
	for (const UOTGOnlineBackup::FCourse& X : All)
	{
		const FString& Name = X.Name;
		// (where it is, before what there is to say: a long name and place together would be cut off)
		auto Say = [&X](const TCHAR* What) { return X.Where.IsEmpty() ? FString(What) : X.Where + TEXT("\n") + What; };
		const bool bAsked = BackupCourse == X.Key;
		if (bAsked && BackupConfirm == 4)
		{
			C.Add(Name, Say(TEXT("Replace the one on this PC? Your changes to it here are lost, and it's downloaded and built again.")), Row({ Build(TEXT("Yes, replace it"), X.Key), Ask(TEXT("Cancel"), 0, X.Key) }));
			continue;
		}
		if (bAsked && BackupConfirm == 5)
		{
			C.Add(Name, Say(TEXT("Replace the one online with this PC's? The online one's changes are lost.")), Row({ Do(TEXT("Yes, replace it"), [Key = X.Key](UOTGOnlineBackup& U) { U.KeepMine(Key); }), Ask(TEXT("Cancel"), 0, X.Key) }));
			continue;
		}
		if (bAsked && BackupConfirm == 6)
		{
			C.Add(Name, Say(TEXT("Delete it from your online backup? It isn't on this PC, so this can't be undone here.")), Row({ Do(TEXT("Yes, delete it"), [Key = X.Key](UOTGOnlineBackup& U) { U.DeleteCourseOnline(Key); }), Ask(TEXT("Cancel"), 0, X.Key) }));
			continue;
		}
		switch (X.State)
		{
		case ECourse::NotHere:
			C.Add(Name, Say(TEXT("Not on this PC. Building it downloads its map, heights and photos.")), Row({ Build(TEXT("Build"), X.Key), Ask(TEXT("Delete"), 6, X.Key) }));
			break;
		case ECourse::Newer:
			C.Add(Name, Say(TEXT("Changed on another PC since.")), Row({ Ask(TEXT("Use the online one"), 4, X.Key), Ask(TEXT("Keep this PC's"), 5, X.Key) }));
			break;
		case ECourse::Differs:
			C.Add(Name, Say(TEXT("The one on this PC and the one online have different changes. Which do you want to keep?")), Row({ Ask(TEXT("Use the online one"), 4, X.Key), Ask(TEXT("Keep this PC's"), 5, X.Key) }));
			break;
		case ECourse::Building:
			// (nothing going: it failed, or was taken out of the queue)
			if (H && H->ActiveCount()) C.Add(Name, Say(TEXT("Being built. The Course builder page shows how it's going.")), SNullWidget::NullWidget);
			else C.Add(Name, Say(TEXT("Hasn't finished being built.")), Build(TEXT("Build again"), X.Key));
			break;
		case ECourse::Deleted:
			C.Add(Name, Say(TEXT("Deleted from your online backup.")), Do(TEXT("Back it up again"), [Key = X.Key](UOTGOnlineBackup& U) { U.KeepMine(Key); }));
			break;
		case ECourse::TooBig:
			C.Add(Name, Say(TEXT("Too big to back up. It's only on this PC.")), SNullWidget::NullWidget);
			break;
		default: break;
		}
	}
	Cards.Add(C.Make(TEXT("Your courses"), TEXT("Each course's design and your changes to it are kept, not its downloads. Courses made from an old photo stay on this PC.")));
}

TSharedRef<SWidget> SOTGMainMenu::BackupPage()
{
	UOTGOnlineBackup* B = Backup();
	const FString About = TEXT("Your players, clubs, rounds and courses copied online, for every PC you play on.");
	TArray<TSharedRef<SWidget>> Cards;
	if (!B) return SetPage(SetHeader(TEXT("Online backup"), About), Cards);
	const bool bBusy = B->IsBusy();
	auto Buttons = [](const TArray<TSharedRef<SWidget>>& L) {
		TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox);
		for (const TSharedRef<SWidget>& W : L) H->AddSlot().AutoWidth().Padding(0, 0, 8, 0)[W];
		return H;
	};
	auto Do = [this, bBusy](const TCHAR* Label, TFunction<void(UOTGOnlineBackup&)> What, bool bMain = false) {
		return SNew(SBox).IsEnabled(!bBusy)[Button(Label, [this, What]() { BackupConfirm = 0; if (UOTGOnlineBackup* X = Backup()) What(*X); Rebuild(); }, 14, bMain)];
	};
	auto Ask = [this, bBusy](const TCHAR* Label, int32 Which) {
		return SNew(SBox).IsEnabled(!bBusy)[Button(Label, [this, Which]() { BackupConfirm = Which; Rebuild(); }, 14)];
	};
	auto CodeBox = [&]() {
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(360)[SNew(SEditableTextBox).Style(&SearchStyle()).Font(Font(16)).HintText(FText::FromString(TEXT("XXXXX-XXXXX-XXXXX-XXXXX")))
					.Text(FText::FromString(BackupCode))
					.OnTextChanged_Lambda([this](const FText& T) { BackupCode = T.ToString(); })]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 0, 0)[Do(TEXT("Use this code"), [this](UOTGOnlineBackup& X) { X.Join(BackupCode); BackupCode.Reset(); bBackupCodeShown = false; })];
	};
	if (!B->GetProblem().IsEmpty()) Cards.Add(Card(Para(B->GetProblem(), 15, Gold)));
	// (goes when the testing is over, with the add-on's own words in OTGAddOns.cpp and the privacy page's)
	Cards.Add(Card(Para(TEXT("Still being tested. We may wipe everything that's online at any time as we test, so don't count on it as your only copy. What's on your PC is never touched by that."), 15, Gold)));

	// (mods aren't backed up online: a zip of them, if there are any, or one that came to open)
	auto Mods = [this, &Cards]() {
		if (!otg::mods::All().Num() && !ModZipsFound().Num()) return;
		FSetCard M;
		M.Wide(ModZip());
		Cards.Add(M.Make(TEXT("Your mods"), TEXT("Mods aren't in the online backup.")));
	};
	if (!B->IsSetUp())
	{
		FSetCard C;
		C.Wide(Para(TEXT("What's saved online: your players' names, handicaps and clubs, every round with its shots, finished or not, your range games, and the courses you've built, with your changes to them. That includes the names of the people you play with."), 14));
		C.Wide(Para(TEXT("What stays on this PC: your settings, courses made from an old photo, and the photos and heights of the others, which each PC downloads again. An unfinished round can only be resumed on the PC you started it on."), 14));
		C.Wide(Para(TEXT("Players' and courses' names, shots, range games and your changes to courses are encrypted on this PC, and only your sync code opens them. The people who run Big Splash Golf can't read those. They can see how many courses you've built, each round's date, tees, scores and handicaps, with a number in place of its course, and which clubs are in a bag, without players' names, and may use that to see how the game is used overall. You can download or delete all of it at any time."), 14));
		C.Wide(Buttons({ Do(bBusy ? TEXT("Setting it up...") : TEXT("Start backing up"), [this](UOTGOnlineBackup& X) { bBackupCodeShown = true; X.Create(); }, true) }));
		Cards.Add(C.Make(TEXT("Back up this PC")));
		FSetCard J;
		J.Wide(Para(TEXT("Type in the sync code from your other PC. Its players and rounds come here, and the ones here go there. Its courses are listed for you to build."), 14));
		J.Wide(CodeBox());
		Cards.Add(J.Make(TEXT("Already backing up on another PC?")));
		Mods();
		return SetPage(SetHeader(TEXT("Online backup"), About), Cards);
	}

	// (the same person on both PCs? Nothing here is sent until it's answered)
	for (const UOTGOnlineBackup::FAsk& A : B->Asks())
	{
		FSetCard Q;
		Q.Wide(Para(FString::Printf(TEXT("There's a %s on this PC and a %s in your online backup. If they're the same person, their rounds and handicap are put together."), *A.Name, *A.Name), 14));
		Q.Wide(Buttons({ Do(TEXT("Yes, the same person"), [Id = A.Id](UOTGOnlineBackup& X) { X.Answer(Id, true); }, true), Do(TEXT("No, two people"), [Id = A.Id](UOTGOnlineBackup& X) { X.Answer(Id, false); }) }));
		Cards.Add(Q.Make(FString::Printf(TEXT("Is this the same %s?"), *A.Name)));
	}

	if (B->IsWrongCode())
	{
		FSetCard W;
		W.Wide(Para(TEXT("If you got a new code on another PC, type it in here. Nothing on this PC has been changed."), 14));
		W.Wide(Para(TEXT("We may also have wiped the online backups while testing. If so, press Stop below, then Start backing up: you get a new code, and everything on this PC is sent again."), 14));
		W.Wide(CodeBox());
		Cards.Add(W.Make(TEXT("Your sync code")));
	}
	else
	{
		FSetCard C;
		C.Add(B->StatusLine(), TEXT("It backs up by itself when the game starts and after each round."), Do(TEXT("Back up now"), [](UOTGOnlineBackup& X) { X.SyncNow(); }, true));
		if (bBackupCodeShown)
		{
			const FString Code = B->GetCode();
			C.Wide(SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(TEXT("Your sync code"), 15, Ink, "Bold")]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 6)[SNew(STextBlock).Text(FText::FromString(Code)).Font(Font(28, "Bold")).ColorAndOpacity(otg::menu::Modern() ? otg::menu::Lime : Accent)]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[Para(TEXT("Write it down and keep it to yourself: anyone who has it can open your backup. If you lose it and this PC, nobody can get your backup back."), 13, Dim)]
				+ SVerticalBox::Slot().AutoHeight()[Buttons({ Button(TEXT("Copy"), [Code]() { FPlatformApplicationMisc::ClipboardCopy(*Code); }, 14), Button(TEXT("Hide it"), [this]() { bBackupCodeShown = false; Rebuild(); }, 14) })]);
		}
		else C.Add(TEXT("Your sync code"), TEXT("Type it in on another PC to have your players and rounds there too, or at bigsplashgolf.com/my-golf.html to see your golf on your phone."), Button(TEXT("Show it"), [this]() { bBackupCodeShown = true; Rebuild(); }, 14));
		if (BackupConfirm == 1)
			C.Add(TEXT("Get a new code?"), TEXT("The old one stops working at once. Your other PCs will need the new one."),
				Buttons({ Do(TEXT("Yes, get a new code"), [this](UOTGOnlineBackup& X) { bBackupCodeShown = true; X.NewCode(); }), Ask(TEXT("Cancel"), 0) }));
		else C.Add(TEXT("Get a new code"), TEXT("If someone else has seen yours."), Ask(TEXT("Get a new code"), 1));
		Cards.Add(C.Make(TEXT("Backup")));
		if (!B->Asks().Num()) BackupCourses(Cards, *B);
	}

	Mods();
	FSetCard D;
	if (!B->IsWrongCode()) D.Add(TEXT("Download my data"), TEXT("Everything in your online backup, in a new folder in Documents."), Do(TEXT("Download"), [](UOTGOnlineBackup& X) { X.Download(); }));
	if (BackupConfirm == 2)
		D.Add(TEXT("Stop backing up this PC?"), TEXT("What's online stays there. You'll need your sync code to use it again, so write it down first."),
			Buttons({ Do(TEXT("Yes, stop"), [this](UOTGOnlineBackup& X) { bBackupCodeShown = false; X.Forget(); }), Ask(TEXT("Cancel"), 0) }));
	else D.Add(TEXT("Stop backing up this PC"), TEXT("Your players, rounds and courses stay on this PC, and the online copy is kept."), Ask(TEXT("Stop"), 2));
	if (!B->IsWrongCode())
	{
		if (BackupConfirm == 3)
			D.Add(TEXT("Delete everything online?"), TEXT("This can't be undone, and it stops the backup on all your PCs. What's on each PC stays there."),
				Buttons({ Do(TEXT("Yes, delete it all"), [this](UOTGOnlineBackup& X) { bBackupCodeShown = false; X.DeleteOnline(); }), Ask(TEXT("Cancel"), 0) }));
		else D.Add(TEXT("Delete my online data"), TEXT("Your players, rounds and courses stay on this PC."), Ask(TEXT("Delete"), 3));
	}
	Cards.Add(D.Make(TEXT("Your data")));
	TSharedRef<SWidget> W = SetPage(SetHeader(TEXT("Online backup"), About), Cards, 1100.f, &BackupScroll);
	return W;
}
