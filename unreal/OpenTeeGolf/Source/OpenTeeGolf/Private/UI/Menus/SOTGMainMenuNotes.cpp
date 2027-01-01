// After an update (see SOTGMainMenu.h): a window over the menu on the new version's first start, asking
// whether the player wants to read what has changed. Yes opens What's new, with every version since the one
// they had unfolded; Skip leaves it there for later. Asked once a version.
//
// It takes its turn with the other windows of a start: the update's own first (a newer version found then is
// put in, and it's that one this asks about), the graphics driver's, this, and then the add-ons' walkthrough
// or the offer to calibrate the clubs - which wait until the player has left the release notes. A new player,
// who has had no other version, isn't asked.
//
// Kept in GameUserSettings.ini ([OpenTeeGolf] NotesVersion): the version last asked about.
//
// Testing: -releasenotestest (or =skip) shows it in a test's run, photographs each step (Saved/Screenshots/
// notes_<n>_<what>.png), answers it, leaves the page and closes the game. With -addontour the walkthrough
// follows it. Give it a settings file of its own (-GameUserSettingsINI=<file>): the answer is kept.

#include "UI/Menus/SOTGMainMenu.h"
#include "App/OTGAddOns.h"
#include "App/OTGDriverCheck.h"
#include "GeneralProjectSettings.h"
#include "Misc/FileHelper.h"

#include "UI/Menus/SOTGMenuStyle.h"

namespace
{
	const TCHAR* NotesSection = TEXT("OpenTeeGolf");
	const TCHAR* NotesKey = TEXT("NotesVersion");

	// "0.9.10" is newer than "0.9.9"
	bool NewerThan(const FString& A, const FString& B)
	{
		TArray<FString> X, Y;
		A.ParseIntoArray(X, TEXT("."));
		B.ParseIntoArray(Y, TEXT("."));
		for (int32 i = 0; i < FMath::Max(X.Num(), Y.Num()); i++)
		{
			const int32 a = X.IsValidIndex(i) ? FCString::Atoi(*X[i]) : 0, b = Y.IsValidIndex(i) ? FCString::Atoi(*Y[i]) : 0;
			if (a != b) return a > b;
		}
		return false;
	}
	FString MyVersion() { return GetDefault<UGeneralProjectSettings>()->ProjectVersion; }
}

TArray<FString> SOTGMainMenu::NoteLines()
{
	const FString Candidates[] = {
		FPaths::RootDir() / TEXT("WHATS_NEW.md"),
#if PLATFORM_MAC
		FPaths::GetPath(FPlatformProcess::ExecutablePath()) / TEXT("../UE/WHATS_NEW.md"),   // (inside the app)
#endif
		FPaths::ProjectDir() / TEXT("../release/WHATS_NEW.md"),
	};
	TArray<FString> Lines;
	for (const FString& Path : Candidates)
		if (FFileHelper::LoadFileToStringArray(Lines, *FPaths::ConvertRelativePathToFull(Path))) break;
	return Lines;
}

bool SOTGMainMenu::NotesUnread(const FString& Version) const
{
	const FString Mine = MyVersion();
	if (Version == Mine) return true;
	return !NotesFrom.IsEmpty() && NewerThan(Version, NotesFrom) && !NewerThan(Version, Mine);
}

void SOTGMainMenu::KeepNotesVersion()
{
	if (!GConfig) return;
	GConfig->SetString(NotesSection, NotesKey, *MyVersion(), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void SOTGMainMenu::NotesOnStart()
{
	FString Last;
	if (GConfig) GConfig->GetString(NotesSection, NotesKey, Last, GGameUserSettingsIni);
	const FString Mine = MyVersion();
	// (nothing kept: a new player, or one whose last version was from before this window. The add-ons know which)
	const bool bUpdated = !otg::addons::Welcoming() && (Last.IsEmpty() || NewerThan(Mine, Last));
	NotesCount = 0;
	if (bUpdated)
	{
		NotesFrom = Last;
		bool bIn = false;
		for (const FString& L : NoteLines())
		{
			if (L.StartsWith(TEXT("## ")))
			{
				FString V = L.Mid(3), Date;
				L.Mid(3).Split(TEXT(" - "), &V, &Date);
				bIn = NotesUnread(V.TrimStartAndEnd());
			}
			else if (bIn && L.StartsWith(TEXT("- "))) ++NotesCount;
		}
	}
	bNotesAsking = NotesCount > 0;
	// (asked: kept once it's answered, so closing the game on it asks again)
	if (!bNotesAsking && Last != Mine) KeepNotesVersion();
	RebuildNotes();

	FString Test;
	const bool bSkip = FParse::Value(FCommandLine::Get(), TEXT("releasenotestest="), Test) && Test == TEXT("skip");
	if (!bSkip && !FParse::Param(FCommandLine::Get(), TEXT("releasenotestest"))) return;
	UE_LOG(LogTemp, Display, TEXT("releasenotestest: had '%s', now %s: asking %d, %d changes"), *Last, *Mine, bNotesAsking, NotesCount);
	RegisterActiveTimer(1.5f, FWidgetActiveTimerDelegate::CreateLambda([this, bSkip, Step = -4, Shots = 0](double, float) mutable {
		if (!GEngine || ++Step < 0) return EActiveTimerReturnType::Continue;
		const bool bDriver = otg::driver::Get().bOld;
		if (Step % 2 == 0)
		{
			const TCHAR* What = bDriver ? TEXT("driver") : bNotesAsking ? TEXT("asked") : Page == EPage::WhatsNew ? TEXT("reading") : Tour != ETour::None ? TEXT("tour") : TEXT("menu");
			UE_LOG(LogTemp, Display, TEXT("releasenotestest: %d: %s (driver %d, asking %d, reading %d, tour %d)"), Shots, What, bDriver, bNotesAsking, ReadingNotes(), int32(Tour));
			GEngine->Exec(nullptr, *FString::Printf(TEXT("OTG.Shot notes_%d_%s"), Shots++, What));
			return EActiveTimerReturnType::Continue;
		}
		if (bDriver) otg::driver::Dismiss();
		else if (bNotesAsking) AnswerNotes(!bSkip);
		else if (Page == EPage::WhatsNew) GoToPage(EPage::Play);
		else { GEngine->Exec(nullptr, TEXT("quit")); return EActiveTimerReturnType::Stop; }
		return EActiveTimerReturnType::Continue;
	}));
}

void SOTGMainMenu::AnswerNotes(bool bRead)
{
	bNotesAsking = false;
	KeepNotesVersion();
	RebuildNotes();
	if (!bRead) return;
	bNotesReading = true;
	GoToPage(EPage::WhatsNew);
}

bool SOTGMainMenu::ReadingNotes() const
{
	return bNotesReading && Page == EPage::WhatsNew;
}

void SOTGMainMenu::RebuildNotes()
{
	if (!NotesBox) return;
	if (!bNotesAsking) { NotesBox->SetContent(SNullWidget::NullWidget); return; }
	const FLinearColor Tint = bModern ? otg::menu::Lime : Accent;
	auto Press = [this](const FString& Label, TFunction<void()> Fn, bool bMain) -> TSharedRef<SWidget> {
		if (bModern) return otg::menu::Action(Label, MoveTemp(Fn), bMain, 16);
		return Button(Label, MoveTemp(Fn), 16, bMain);
	};
	const FString Changes = NotesCount == 1 ? FString(TEXT("There is 1 change")) : FString::Printf(TEXT("There are %d changes"), NotesCount);
	const FString Since = NotesFrom.IsEmpty() ? FString(TEXT("in this version")) : FString::Printf(TEXT("since %s, the version you had"), *NotesFrom);
	NotesBox->SetContent(Card(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Caps(TEXT("Updated"), 12, Tint)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
		[SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("You now have version %s"), *MyVersion()))).Font(bModern ? otg::menu::Display(32) : Font(24, "Bold")).ColorAndOpacity(Ink).AutoWrapText(true)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)
		[Para(FString::Printf(TEXT("%s %s. Do you want to read the release notes?"), *Changes, *Since), 17, Soft)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
		[Para(TEXT("You can read them at any time under Help > What's new."), 14, Dim)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 24, 0, 0).HAlign(HAlign_Right)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 12, 0)[Press(TEXT("Skip"), [this]() { AnswerNotes(false); }, false)]
			+ SHorizontalBox::Slot().AutoWidth()[Press(TEXT("Read the release notes"), [this]() { AnswerNotes(true); }, true)]
		], FMargin(32, 28)));
}

TSharedRef<SWidget> SOTGMainMenu::NotesWindow()
{
	return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.005f, 0.012f, 0.008f, 0.82f)).Padding(FMargin(30))
		// (after an update's window and the graphics driver's, not under them)
		.Visibility_Lambda([this]() {
			UOTGUpdateSubsystem* U = Updater();
			return bNotesAsking && !(U && U->StartupWindowOpen()) && !otg::driver::Get().bOld ? EVisibility::Visible : EVisibility::Collapsed;
		})
		.HAlign(HAlign_Center).VAlign(VAlign_Center)
		[SAssignNew(NotesBox, SBox).WidthOverride(640)];
}
