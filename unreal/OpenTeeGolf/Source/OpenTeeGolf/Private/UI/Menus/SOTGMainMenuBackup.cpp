// The main menu's Online backup page (see SOTGMainMenu.h): turned on with a new sync code or one from
// another PC, how it's going, and what's online downloaded or deleted. The backup itself: OTGOnlineBackup.h.

#include "UI/Menus/SOTGMainMenu.h"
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

TSharedRef<SWidget> SOTGMainMenu::BackupPage()
{
	UOTGOnlineBackup* B = Backup();
	const FString About = TEXT("Your players, clubs and rounds kept safe online, and the same on every PC you play on.");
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

	if (!B->IsSetUp())
	{
		FSetCard C;
		C.Wide(Para(TEXT("What's saved online: your players' names, handicaps and clubs, every round with its shots, finished or not, and your range games. That includes the names of the people you play with."), 14));
		C.Wide(Para(TEXT("What stays on this PC: your courses and your settings. An unfinished round can only be resumed on the PC you started it on."), 14));
		C.Wide(Para(TEXT("Names, shots and range games are encrypted on this PC, and only your sync code opens them. The people who run Big Splash Golf can't read those. They can see each round's course, date, tees, scores and handicaps, and which clubs are in a bag, without names, and may use that to see how the game is used overall. You can download or delete all of it at any time."), 14));
		C.Wide(Buttons({ Do(bBusy ? TEXT("Setting it up...") : TEXT("Start backing up"), [this](UOTGOnlineBackup& X) { bBackupCodeShown = true; X.Create(); }, true) }));
		Cards.Add(C.Make(TEXT("Back up this PC")));
		FSetCard J;
		J.Wide(Para(TEXT("Type in the sync code from your other PC. Its players and rounds come here, and the ones here go there."), 14));
		J.Wide(CodeBox());
		Cards.Add(J.Make(TEXT("Already backing up on another PC?")));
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
		else C.Add(TEXT("Your sync code"), TEXT("Type it in on another PC to have your players and rounds there too."), Button(TEXT("Show it"), [this]() { bBackupCodeShown = true; Rebuild(); }, 14));
		if (BackupConfirm == 1)
			C.Add(TEXT("Get a new code?"), TEXT("The old one stops working at once. Your other PCs will need the new one."),
				Buttons({ Do(TEXT("Yes, get a new code"), [this](UOTGOnlineBackup& X) { bBackupCodeShown = true; X.NewCode(); }), Ask(TEXT("Cancel"), 0) }));
		else C.Add(TEXT("Get a new code"), TEXT("If someone else has seen yours."), Ask(TEXT("Get a new code"), 1));
		Cards.Add(C.Make(TEXT("Backup")));
	}

	FSetCard D;
	if (!B->IsWrongCode()) D.Add(TEXT("Download my data"), TEXT("Everything in your online backup, in a new folder in Documents."), Do(TEXT("Download"), [](UOTGOnlineBackup& X) { X.Download(); }));
	if (BackupConfirm == 2)
		D.Add(TEXT("Stop backing up this PC?"), TEXT("What's online stays there. You'll need your sync code to use it again, so write it down first."),
			Buttons({ Do(TEXT("Yes, stop"), [this](UOTGOnlineBackup& X) { bBackupCodeShown = false; X.Forget(); }), Ask(TEXT("Cancel"), 0) }));
	else D.Add(TEXT("Stop backing up this PC"), TEXT("Your players and rounds stay on this PC, and the online copy is kept."), Ask(TEXT("Stop"), 2));
	if (!B->IsWrongCode())
	{
		if (BackupConfirm == 3)
			D.Add(TEXT("Delete everything online?"), TEXT("This can't be undone, and it stops the backup on all your PCs. What's on each PC stays there."),
				Buttons({ Do(TEXT("Yes, delete it all"), [this](UOTGOnlineBackup& X) { bBackupCodeShown = false; X.DeleteOnline(); }), Ask(TEXT("Cancel"), 0) }));
		else D.Add(TEXT("Delete my online data"), TEXT("Your players and rounds stay on this PC."), Ask(TEXT("Delete"), 3));
	}
	Cards.Add(D.Make(TEXT("Your data")));
	TSharedRef<SWidget> W = SetPage(SetHeader(TEXT("Online backup"), About), Cards, 1100.f, &BackupScroll);
	return W;
}
