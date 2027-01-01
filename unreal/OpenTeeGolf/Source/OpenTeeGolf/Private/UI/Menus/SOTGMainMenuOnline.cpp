// The main menu's Online page (see SOTGMainMenu.h; the game itself: UOTGNetSubsystem): who's playing
// at this computer, hosting a game (the Play page's course and round, taking turns or everyone at
// once) or joining one by the host's address, and then the game's lobby - everyone in it, whether
// they have the course yet, and the host's Start. And the window that asks a joining player what to
// do when their version of the course isn't the host's, and the one that asks if they want the host's mods.

#include "UI/Menus/SOTGMainMenu.h"
#include "App/OTGNetSubsystem.h"
#include "App/OTGPrefs.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/PlatformApplicationMisc.h"
#include "UI/OTGUi.h"
#include "UI/OTGUnits.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"

using namespace otg::ui;

#include "UI/Menus/SOTGMenuStyle.h"

// ------------------------------------------------------------------ what's kept between games

UOTGNetSubsystem* SOTGMainMenu::Net() const
{
	UGameInstance* GI = GameInstance();
	return GI ? GI->GetSubsystem<UOTGNetSubsystem>() : nullptr;
}

void SOTGMainMenu::LoadOnline()
{
	if (GConfig)
	{
		GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("OnlineAddress"), JoinAddress, GGameUserSettingsIni);
		GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("OnlineProfile"), OnlineProfile, GGameUserSettingsIni);
		GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("OnlineName"), OnlineName, GGameUserSettingsIni);
		GConfig->GetBool(TEXT("OpenTeeGolf"), TEXT("OnlineTogether"), bOnlineTogether, GGameUserSettingsIni);
		GConfig->GetInt(TEXT("OpenTeeGolf"), TEXT("OnlinePort"), OnlinePort, GGameUserSettingsIni);
	}
	if (OnlinePort < 1024 || OnlinePort > 65535) OnlinePort = UOTGNetSubsystem::DefaultPort;
	// (no one picked yet: the first on the Play page, else the first saved)
	if (!Profiles.ContainsByPredicate([&](const FOTGPlayerProfile& P) { return P.Id == OnlineProfile; }))
		OnlineProfile = Setup.Picked.Num() ? Setup.Picked[0] : Profiles.Num() ? Profiles[0].Id : FString();
}

void SOTGMainMenu::SaveOnline() const
{
	if (!GConfig) return;
	GConfig->SetString(TEXT("OpenTeeGolf"), TEXT("OnlineAddress"), *JoinAddress, GGameUserSettingsIni);
	GConfig->SetString(TEXT("OpenTeeGolf"), TEXT("OnlineProfile"), *OnlineProfile, GGameUserSettingsIni);
	GConfig->SetString(TEXT("OpenTeeGolf"), TEXT("OnlineName"), *OnlineName, GGameUserSettingsIni);
	GConfig->SetBool(TEXT("OpenTeeGolf"), TEXT("OnlineTogether"), bOnlineTogether, GGameUserSettingsIni);
	GConfig->SetInt(TEXT("OpenTeeGolf"), TEXT("OnlinePort"), OnlinePort, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

// (testing two games on one computer, no one at either: -netname=<name> plays as that name;
// -nethost hosts the Play page's course (-netcourse=<id> another; -nettogether everyone at once;
// -netport=<port> on that port),
// -netstart=<players> starts the round once that many have the course; -netjoin=<address> joins,
// -netchoose=copy|overwrite|leave answers the different-version window; -netboost=<percent> has club boost
// on, -netmods=get|ask|never the host's mods, -netmodschoice=get|without answers their window; -netteam=B goes on that team of a scramble, -netboostchoice=accept|decline answers the others' club boost; the round: -netbot)
void SOTGMainMenu::OnlineTest()
{
	const TCHAR* Cmd = FCommandLine::Get();
	FString Name, Join, Choose, CourseArg;
	int32 StartAt = 0;
	FParse::Value(Cmd, TEXT("netname="), Name);
	FParse::Value(Cmd, TEXT("netjoin="), Join);
	FParse::Value(Cmd, TEXT("netchoose="), Choose);
	FString BoostChoice, Team, ModsChoice;
	FParse::Value(Cmd, TEXT("netmodschoice="), ModsChoice);
	FParse::Value(Cmd, TEXT("netteam="), Team);
	FParse::Value(Cmd, TEXT("netboostchoice="), BoostChoice);
	FParse::Value(Cmd, TEXT("netcourse="), CourseArg);
	FParse::Value(Cmd, TEXT("netstart="), StartAt);
	const bool bHost = FParse::Param(Cmd, TEXT("nethost"));
	if (!bHost && Join.IsEmpty()) return;
	if (!Name.IsEmpty()) { OnlineName = Name; OnlineProfile.Reset(); }
	if (!CourseArg.IsEmpty()) Setup.CourseId = CourseArg;
	if (FParse::Param(Cmd, TEXT("nettogether"))) bOnlineTogether = true;
	FParse::Value(Cmd, TEXT("netport="), OnlinePort);
	UOTGNetSubsystem* N = Net();
	// (once: not again when the menu comes back after the round)
	static bool bDone = false;
	if (!N || bDone) return;
	bDone = true;
	if (bHost)
	{
		FString Why;
		if (!N->Host(Setup, bOnlineTogether, OnlineMe(), OnlinePort, Why)) UE_LOG(LogTemp, Warning, TEXT("(nethost) %s"), *Why);
	}
	else N->Join(Join, OnlineMe());
	Page = EPage::Online;
	// (-netshot=<name>: the page's screenshot once 2 players are in (-netshotplayers=<n> another
	// number) and the host's internet address is found or not, 3 s on)
	FString ShotName;
	FParse::Value(Cmd, TEXT("netshot="), ShotName);
	int32 ShotPlayers = 2;
	FParse::Value(Cmd, TEXT("netshotplayers="), ShotPlayers);
	TSharedRef<double> ShotAt = MakeShared<double>(0);
	RegisterActiveTimer(0.5f, FWidgetActiveTimerDelegate::CreateLambda([this, Choose, BoostChoice, ModsChoice, Team, StartAt, ShotName, ShotPlayers, ShotAt](double, float) {
		UOTGNetSubsystem* X = Net();
		if (!X) return EActiveTimerReturnType::Stop;
		if (!Team.IsEmpty()) X->SetTeam(X->LocalId(), Team);
		if (!ShotName.IsEmpty() && *ShotAt >= 0 && X->Players().Num() >= ShotPlayers && !(X->IsHost() && X->PublicAddressState() == EOTGPublicAddress::Looking))
		{
			if (*ShotAt == 0) *ShotAt = FPlatformTime::Seconds() + 3;
			else if (FPlatformTime::Seconds() >= *ShotAt && GEngine) { GEngine->Exec(nullptr, *(TEXT("OTG.Shot ") + ShotName)); *ShotAt = -1; }
		}
		if (X->NeedsCourseChoice() && !Choose.IsEmpty())
			X->ChooseCourse(Choose == TEXT("overwrite") ? EOTGCourseChoice::Overwrite : Choose == TEXT("leave") ? EOTGCourseChoice::Leave : EOTGCourseChoice::Copy);
		if (X->NeedsBoostChoice() && !X->NeedsCourseChoice() && !BoostChoice.IsEmpty()) { X->ChooseBoost(BoostChoice == TEXT("accept")); Rebuild(); }
		if (X->NeedsModsChoice() && !X->NeedsBoostChoice() && !ModsChoice.IsEmpty()) X->ChooseMods(ModsChoice == TEXT("get"));
		FString Why;
		if (StartAt > 0 && X->IsHost() && X->Players().Num() >= StartAt && X->CanStart(Why)) { X->StartRound(); return EActiveTimerReturnType::Stop; }
		return X->InSession() ? EActiveTimerReturnType::Continue : EActiveTimerReturnType::Stop;
	}));
}

FOTGPlayerProfile SOTGMainMenu::OnlineMe() const
{
	for (const FOTGPlayerProfile& P : Profiles) if (P.Id == OnlineProfile) return P;
	// (not one of the saved players: a name only, and the round isn't kept with anyone)
	FOTGPlayerProfile P = FOTGPlayers::NewProfile(OnlineName.TrimStartAndEnd().IsEmpty() ? FString(TEXT("Player")) : OnlineName.TrimStartAndEnd(), 0);
	P.Id.Reset();
	return P;
}

// ------------------------------------------------------------------ the page

TSharedRef<SWidget> SOTGMainMenu::OnlinePage()
{
	UOTGNetSubsystem* N = Net();
	if (!N) return Para(TEXT("Online games aren't available here."), 14, Warn);
	auto Section = [](const FString& Title, const TSharedRef<SWidget>& Rows) {
		return Card(
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)[Text(Title, 16, Ink, "Bold")]
			+ SVerticalBox::Slot().AutoHeight()[Rows], FMargin(20, 16));
	};
	auto Hint = [](const FString& S) { return Para(S, 12, Dim); };
	const FString Error = N->LastError();
	auto RoundLine = [](const FOTGRoundSetup& S) {
		const FOTGFormat& F = FOTGGame::FormatOf(S.Format);
		// (a scramble is; the other team games aren't played online: stroke play instead)
		const FString Game = F.Shared == TEXT("scramble") ? F.Name + (S.ScrambleShot == TEXT("choose") ? TEXT(", the team chooses the ball") : TEXT("")) + (S.bScrambleAllPutt && !S.bAutoPutt ? TEXT(", everyone putts") : TEXT(""))
			: F.bTeams || !F.Shared.IsEmpty() ? FString::Printf(TEXT("Stroke play (%s isn't played online yet)"), *F.Name) : F.Name;
		return FString::Printf(TEXT("%s tees  ·  %s pins  ·  %s from hole %d  ·  %s%s"), *S.Tee, *S.Pin, S.Holes == 9 ? TEXT("9 holes") : TEXT("all the holes"), S.StartHole, *Game,
			*(S.bAutoPutt ? FString(TEXT("  ·  auto-putt")) : S.bGimmes ? FString::Printf(TEXT("  ·  %s gimmes"), *GimmeSize(S.GimmeFt)) : FString()));
	};
	TSharedRef<SVerticalBox> Col = SNew(SVerticalBox);
	if (!Error.IsEmpty())
		Col->AddSlot().AutoHeight().Padding(0, 0, 0, 14)[Card(Para(Error, 14, Warn), FMargin(20, 12))];

	// ---------------------------------------------------------------- in a game: its lobby
	if (N->InSession())
	{
		const bool bHost = N->IsHost();
		TSharedRef<SVerticalBox> Head = SNew(SVerticalBox);
		Head->AddSlot().AutoHeight()[Caps(bHost ? TEXT("You're hosting") : N->IsConnecting() ? TEXT("Joining") : *FString::Printf(TEXT("In %s's game"), *N->HostName()), 10, Gold)];
		if (N->IsConnecting())
		{
			Head->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[SNew(STextBlock).Text(FText::FromString(N->Status())).Font(Font(22, "Bold")).ColorAndOpacity(Ink).AutoWrapText(true)];
			Head->AddSlot().AutoHeight().Padding(0, 14, 0, 0).HAlign(HAlign_Left)[Button(TEXT("Cancel"), [this]() { if (UOTGNetSubsystem* X = Net()) X->Leave(); Rebuild(); }, 14)];
			Col->AddSlot().AutoHeight()[Card(Head, FMargin(24, 18))];
			return SNew(SScrollBox) + SScrollBox::Slot()[Col];
		}
		Head->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[SNew(STextBlock).Text(FText::FromString(N->CourseName())).Font(Font(28, "Bold")).ColorAndOpacity(Ink).AutoWrapText(true)];
		Head->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Para(RoundLine(N->GameSetup()), 14)];
		Head->AddSlot().AutoHeight().Padding(0, 4, 0, 0)
		[
			Para(N->Teams() ? TEXT("Teams: everyone on a team hits in turn from the same spot, then the team plays on from one of their balls. Everyone watches each shot.")
				: N->Together() ? TEXT("Everyone at once: hit whenever you're ready and watch the others' balls fly. Nobody goes on to the next hole until everyone has finished it.")
				: TEXT("Taking turns: whoever's away hits, and everyone watches their shot."), 13, Dim)
		];
		if (bHost)
		{
			// (what the others type: the port too when it isn't the usual one)
			const int32 HostPortNum = N->Port();
			auto WithPort = [](const FString& A, int32 P) { return P == UOTGNetSubsystem::DefaultPort ? A : FString::Printf(TEXT("%s:%d"), *A, P); };
			const TArray<FString> Addr = N->Addresses();
			TArray<FString> Local;
			for (const FString& A : Addr) Local.Add(WithPort(A, HostPortNum));
			// one address a row: where the players are, then the address (or why there isn't one)
			auto AddressRow = [&](const TCHAR* Where, const FString& Shown, bool bHave) {
				Head->AddSlot().AutoHeight().Padding(0, 8, 0, 0)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[SNew(SBox).WidthOverride(170)[Caps(Where, 10)]]
					+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
					[SNew(STextBlock).Text(FText::FromString(Shown)).Font(Font(bHave ? 18 : 14, bHave ? "Bold" : "Regular")).ColorAndOpacity(bHave ? Accent : Soft).AutoWrapText(true)]
				];
			};
			// the game code: the address over the internet as seven characters, with a button to copy it
			if (const FString Code = N->GameCode(); !Code.IsEmpty())
			{
				Head->AddSlot().AutoHeight().Padding(0, 14, 0, 0)[Caps(TEXT("Game code"), 10, Gold)];
				Head->AddSlot().AutoHeight().Padding(0, 4, 0, 0)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 18, 0)[SNew(STextBlock).Text(FText::FromString(Code)).Font(Font(34, "Bold")).ColorAndOpacity(Accent)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Button(TEXT("Copy"), [Code]() { FPlatformApplicationMisc::ClipboardCopy(*Code); }, 14)]
				];
			}
			FString RouterLine;
			switch (N->RouterPortState())
			{
			case EOTGRouterPort::Asking: RouterLine = TEXT("Asking your router to let the other players in..."); break;
			case EOTGRouterPort::Open: RouterLine = TEXT("Your router is letting players in: nothing to set up. Give the others the game code and they type it on their Online page."); break;
			case EOTGRouterPort::Failed:
				RouterLine = FString::Printf(TEXT("Your router couldn't be set up by the game. %s. Players on your network can still join; over the internet, TCP port %d needs forwarding to this computer%s on your router first, and then the game code works."),
					*N->RouterPortWhy(), HostPortNum, Addr.Num() ? *FString::Printf(TEXT(" (%s)"), *Addr[0]) : TEXT(""));
				break;
			default: break;
			}
			if (!RouterLine.IsEmpty()) Head->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[Para(RouterLine, 13, N->RouterPortState() == EOTGRouterPort::Failed ? Gold : Dim)];
			Head->AddSlot().AutoHeight().Padding(0, 14, 0, 0)[Caps(TEXT("Your address"), 10, Gold)];
			AddressRow(TEXT("On your network"), Local.Num() ? FString::Join(Local, TEXT("   or   ")) : FString(TEXT("No network found")), Local.Num() > 0);
			switch (N->RouterPortState() == EOTGRouterPort::Asking ? EOTGPublicAddress::Looking : N->PublicAddressState())
			{
			case EOTGPublicAddress::Found: AddressRow(TEXT("Over the internet"), WithPort(N->PublicAddress(), N->InternetPort()), true); break;
			case EOTGPublicAddress::Failed: AddressRow(TEXT("Over the internet"), TEXT("Couldn't find it: no answer from the internet. Search \"what is my IP\" in a web browser on this computer to see it."), false); break;
			default: AddressRow(TEXT("Over the internet"), TEXT("Finding it..."), false); break;
			}
			Head->AddSlot().AutoHeight().Padding(0, 8, 0, 0)
			[
				Hint(TEXT("Players on your network type the first address on their Online page. Over the internet they type the game code, or the second address."))
			];
			if (N->ModsSent() || N->ModsLeftOut())
				Head->AddSlot().AutoHeight().Padding(0, 8, 0, 0)
				[
					Hint((N->ModsSent() ? FString::Printf(TEXT("Your mods go with the course: the models on it, and your pictures and grass (%.1f MB). Players only download what they don't have."), N->ModsSentBytes() / 1048576.0) : FString())
						+ (N->ModsLeftOut() ? FString::Printf(TEXT(" %d %s too big to send: the others play without."), N->ModsLeftOut(), N->ModsLeftOut() == 1 ? TEXT("file is") : TEXT("files are")) : FString()))
				];
		}
		Col->AddSlot().AutoHeight().Padding(0, 0, 0, 16)[Card(Head, FMargin(24, 18))];

		// (a scramble: which team - your own to pick, and the host anyone's)
		auto TeamOf = [this, N](const FOTGNetPlayer& P) -> TSharedRef<SWidget> {
			auto Name = [](const FString& T) { return TEXT("Team ") + T; };
			if (!N->Teams() || !P.bConnected) return SNullWidget::NullWidget;
			if (!N->MaySetTeam(P.Id)) return Text(Name(P.Team), 14, Ink, "Bold");
			const int32 Id = P.Id;
			return SNew(SBox).WidthOverride(120)
				[Dropdown({ TEXT("A"), TEXT("B") }, P.Team, Name, [this, Id](const FString& T) { if (UOTGNetSubsystem* X = Net()) X->SetTeam(Id, T); }, 14)];
		};
		// everyone, and whether they have the course
		TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox);
		for (const FOTGNetPlayer& P : N->Players())
		{
			FString State;
			FLinearColor C = Soft;
			if (!P.bConnected) { State = TEXT("Left"); C = Dim; }
			else if (P.Course == TEXT("ready"))
			{
				// (then the host's mods)
				if (P.Mods == TEXT("getting")) State = FString::Printf(TEXT("Getting the mods  %d%%"), FMath::RoundToInt(P.ModsProgress * 100));
				else if (P.Mods == TEXT("choosing")) State = TEXT("Choosing about the mods");
				else
				{
					State = P.Mods == TEXT("has") ? TEXT("Has the course and mods") : P.Mods == TEXT("some") ? TEXT("Has the course, some mods missing") : P.Mods == TEXT("without") ? TEXT("Has the course, no mods") : TEXT("Has the course");
					C = Accent;
				}
			}
			else if (P.Course == TEXT("downloading")) State = FString::Printf(TEXT("Getting the course  %d%%"), FMath::RoundToInt(P.Progress * 100));
			else if (P.Course == TEXT("choosing")) State = TEXT("Has a different version: choosing what to do");
			else if (P.Course == TEXT("failed")) { State = TEXT("Couldn't get the course"); C = Warn; }
			else State = TEXT("Checking their course");
			FString Name = P.Name;
			if (P.bHost) Name += TEXT("  (host)");
			if (P.Id == N->LocalId()) Name += TEXT("  (you)");
			if (P.Helped()) Name += TEXT("  ·  ") + P.HelpLine();
			Rows->AddSlot().AutoHeight().Padding(0, 0, 0, 8)
			[
				SNew(SBorder).BorderImage(InsetBrush()).Padding(FMargin(14, 10))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)
					[SNew(SBox).WidthOverride(14).HeightOverride(14)[SNew(SBorder).BorderImage(PillBrush()).BorderBackgroundColor(P.Colour).Padding(0)]]
					+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(Name, 16, P.bConnected ? Ink : Dim, "Bold")]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(State, 14, C)]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16, 0, 0, 0)[TeamOf(P)]
				]
			];
		}
		// (this computer's download: how far)
		if (N->Teams())
			Rows->AddSlot().AutoHeight().Padding(0, 0, 0, 8)
			[Hint(FString(bHost ? TEXT("Put everyone on Team A to play as one team, or split them to play A against B.") : TEXT("Pick your team. The host can move anyone.")) + TEXT(" Team-mates hit in the order they're listed."))];
		Rows->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
		[
			SNew(SVerticalBox).Visibility_Lambda([this]() { UOTGNetSubsystem* X = Net(); return X && X->DownloadTotal() > 0 && !X->CourseReady() ? EVisibility::Visible : EVisibility::Collapsed; })
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Soft).Text_Lambda([this]() {
					UOTGNetSubsystem* X = Net();
					if (!X) return FText::GetEmpty();
					return FText::FromString(FString::Printf(TEXT("Downloading the course from the host: %.1f of %.1f MB (the files you have already, from your other courses, aren't downloaded)"),
						X->DownloadDone() / 1048576.0, X->DownloadTotal() / 1048576.0));
				})
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
			[
				SNew(SBox).HeightOverride(8)
				[
					SNew(SProgressBar).FillColorAndOpacity(FLinearColor(0.3f, 0.75f, 0.4f, 1.f))
					.Percent_Lambda([this]() { UOTGNetSubsystem* X = Net(); return TOptional<float>(X && X->DownloadTotal() > 0 ? float(double(X->DownloadDone()) / X->DownloadTotal()) : 0.f); })
				]
			]
		];
		// (and of the host's mods, or why they aren't all here)
		Rows->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
		[
			SNew(SVerticalBox).Visibility_Lambda([this]() { UOTGNetSubsystem* X = Net(); return X && X->IsGettingMods() ? EVisibility::Visible : EVisibility::Collapsed; })
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Soft).AutoWrapText(true).Text_Lambda([this]() {
						UOTGNetSubsystem* X = Net();
						if (!X) return FText::GetEmpty();
						return FText::FromString(FString::Printf(TEXT("Downloading the host's mods: %.1f of %.1f MB. They're kept apart from yours."), X->ModsDone() / 1048576.0, X->ModsTotal() / 1048576.0));
					})
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16, 0, 0, 0)
				[Ghost(TEXT("Play without them"), [this]() { if (UOTGNetSubsystem* X = Net()) X->ChooseMods(false); Rebuild(); }, 12)]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
			[
				SNew(SBox).HeightOverride(8)
				[
					SNew(SProgressBar).FillColorAndOpacity(FLinearColor(0.3f, 0.75f, 0.4f, 1.f))
					.Percent_Lambda([this]() { UOTGNetSubsystem* X = Net(); return TOptional<float>(X && X->ModsTotal() > 0 ? float(double(X->ModsDone()) / X->ModsTotal()) : 0.f); })
				]
			]
		];
		if (!bHost && !N->ModsNote().IsEmpty())
			Rows->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Para(FString::Printf(TEXT("The host's mods aren't all here: %s. You can still play: the game's own things stand in for what's missing."), *N->ModsNote()), 13, Gold)];
		Col->AddSlot().AutoHeight().Padding(0, 0, 0, 16)[Section(FString::Printf(TEXT("Players (%d)"), N->Players().Num()), Rows)];

		// the host's Start; leaving
		FString Why;
		const bool bCanStart = bHost && N->CanStart(Why);
		TSharedRef<SHorizontalBox> Action = SNew(SHorizontalBox);
		Action->AddSlot().FillWidth(1).VAlign(VAlign_Center)
		[
			Para(bHost ? (bCanStart ? FString(TEXT("Everyone has the course.")) : Why) : FString::Printf(TEXT("%s starts the round when everyone has the course. While you're in the game, the course builder and editors are off."), *N->HostName()), 14)
		];
		Action->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(16, 0, 0, 0)
		[Button(bHost ? TEXT("Close the game") : TEXT("Leave the game"), [this]() { if (UOTGNetSubsystem* X = Net()) X->Leave(); Rebuild(); }, 14)];
		if (bHost)
			Action->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 0, 0)
			[
				SNew(SBox).IsEnabled(bCanStart)
				[
					SNew(SButton).ButtonStyle(&ButtonStyle(true)).ContentPadding(FMargin(40, 14))
					.OnClicked_Lambda([this]() { if (UOTGNetSubsystem* X = Net()) X->StartRound(); return FReply::Handled(); })
					[Text(TEXT("Start the round"), 20, Ink, "Bold")]
				]
			];
		Col->AddSlot().AutoHeight()[Card(Action, FMargin(22, 14))];
		return SNew(SScrollBox) + SScrollBox::Slot()[Col];
	}

	// ---------------------------------------------------------------- not in a game: host or join
	// who's playing at this computer
	TSharedRef<SVerticalBox> WhoRows = SNew(SVerticalBox);
	if (Profiles.Num())
	{
		TSharedRef<SWrapBox> Who = SNew(SWrapBox).UseAllottedSize(true);
		for (const FOTGPlayerProfile& P : Profiles)
		{
			const FString Id = P.Id;
			Who->AddSlot().Padding(0, 0, 8, 6)[Chip(P.Name, [this, Id]() { OnlineProfile = Id; SaveOnline(); Rebuild(); }, P.Id == OnlineProfile, P.Colour)];
		}
		WhoRows->AddSlot().AutoHeight()[Who];
		WhoRows->AddSlot().AutoHeight().Padding(0, 2, 0, 0)[Hint(TEXT("One player at each computer: the others see your name, color, tees and handicap. Your round is kept with your player, as on your own."))];
	}
	else
	{
		WhoRows->AddSlot().AutoHeight()
		[
			SNew(SBox).WidthOverride(320)
			[
				SNew(SEditableTextBox).Style(&SearchStyle()).Font(Font(14)).ForegroundColor(Ink)
				.HintText(FText::FromString(TEXT("Your name")))
				.Text(FText::FromString(OnlineName))
				.OnTextChanged_Lambda([this](const FText& T) { OnlineName = T.ToString(); })
				.OnTextCommitted_Lambda([this](const FText& T, ETextCommit::Type) { OnlineName = T.ToString(); SaveOnline(); })
			]
		];
		WhoRows->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Hint(TEXT("Or add yourself on the Players page, so your rounds are kept."))];
	}

	// hosting: the Play page's course and round
	const FOTGCourseInfo* Info = CourseList.FindByPredicate([&](const FOTGCourseInfo& I) { return I.Id == Setup.CourseId; });
	const bool bCanHost = Info && !Info->ExportDir.IsEmpty();
	TSharedRef<SVerticalBox> HostRows = SNew(SVerticalBox);
	HostRows->AddSlot().AutoHeight()[Caps(TEXT("Course"), 10)];
	HostRows->AddSlot().AutoHeight().Padding(0, 4, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
		[SNew(STextBlock).Text(FText::FromString(bCanHost ? Info->Name : FString(TEXT("Pick a course on the Play page")))).Font(Font(20, "Bold")).ColorAndOpacity(bCanHost ? Ink : Warn).AutoWrapText(true)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Ghost(TEXT("Change"), [this]() { Page = EPage::Play; Rebuild(); }, 12)]
	];
	if (bCanHost) HostRows->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Para(RoundLine(Setup), 13)];
	HostRows->AddSlot().AutoHeight().Padding(0, 2, 0, 0)[Hint(TEXT("The tees, pins, holes, weather and game are the Play page's. Anyone who hasn't got the course gets it from you, only the files they don't have, with the mods you use on it."))];
	HostRows->AddSlot().AutoHeight().Padding(0, 16, 0, 0)[Caps(TEXT("How you play"), 10)];
	// (a scramble has only the one way)
	const bool bScramble = FOTGGame::FormatOf(Setup.Format).Shared == TEXT("scramble");
	if (!bScramble) HostRows->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Chip(TEXT("Take turns"), [this]() { bOnlineTogether = false; SaveOnline(); Rebuild(); }, !bOnlineTogether)]
		+ SHorizontalBox::Slot().AutoWidth()[Chip(TEXT("Everyone at once"), [this]() { bOnlineTogether = true; SaveOnline(); Rebuild(); }, bOnlineTogether)]
	];
	HostRows->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
	[
		Hint(bScramble ? TEXT("A scramble takes turns: everyone on a team hits from the same spot. You pick the teams once everyone has joined.")
			: bOnlineTogether ? TEXT("Everyone hits whenever they're ready and sees the others' balls fly. Each of you finishes the hole; nobody goes on to the next until everyone has.")
			: TEXT("One ball at a time: whoever's away hits, and everyone watches their shot."))
	];
	HostRows->AddSlot().AutoHeight().Padding(0, 16, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[Caps(TEXT("Port"), 10)]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(110)
			[
				SNew(SSpinBox<int32>).Style(&SpinStyle()).MinValue(1024).MaxValue(65535).Delta(1)
				.Value_Lambda([this]() { return OnlinePort; })
				.OnValueChanged_Lambda([this](int32 V) { OnlinePort = V; })
				.OnValueCommitted_Lambda([this](int32 V, ETextCommit::Type) { OnlinePort = V; SaveOnline(); })
			]
		]
	];
	if (!HostProblem.IsEmpty()) HostRows->AddSlot().AutoHeight().Padding(0, 12, 0, 0)[Para(HostProblem, 13, Warn)];
	HostRows->AddSlot().AutoHeight().Padding(0, 16, 0, 0).HAlign(HAlign_Left)
	[
		SNew(SBox).IsEnabled(bCanHost)
		[
			SNew(SButton).ButtonStyle(&ButtonStyle(true)).ContentPadding(FMargin(30, 12))
			.OnClicked_Lambda([this]() {
				if (UOTGNetSubsystem* X = Net())
				{
					FString Why;
					SaveOnline();
					// (one with a name the game doesn't use: another first, then Host again)
					if (UOTGCourseSubsystem* C = Courses(); C && C->NeedsName(Setup.CourseId)) { HostProblem.Empty(); AskName(Setup.CourseId, false); return FReply::Handled(); }
					HostProblem = X->Host(Setup, bOnlineTogether, OnlineMe(), OnlinePort, Why) ? FString() : Why;
				}
				Rebuild();
				return FReply::Handled();
			})
			[Text(TEXT("Host the game"), 18, Ink, "Bold")]
		]
	];

	// joining: the host's address
	auto DoJoin = [this]() {
		JoinAddress = JoinAddress.TrimStartAndEnd();
		SaveOnline();
		if (UOTGNetSubsystem* X = Net()) X->Join(JoinAddress, OnlineMe());
		Rebuild();
	};
	TSharedRef<SVerticalBox> JoinRows = SNew(SVerticalBox);
	JoinRows->AddSlot().AutoHeight()[Caps(TEXT("The host's game code or address"), 10)];
	JoinRows->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
	[
		SNew(SEditableTextBox).Style(&SearchStyle()).Font(Font(16)).ForegroundColor(Ink)
		.HintText(FText::FromString(TEXT("ABC-DEFG  or  192.168.1.20")))
		.Text(FText::FromString(JoinAddress))
		.OnTextChanged_Lambda([this](const FText& T) { JoinAddress = T.ToString(); })
		.OnTextCommitted_Lambda([this, DoJoin](const FText& T, ETextCommit::Type How) { JoinAddress = T.ToString(); if (How == ETextCommit::OnEnter) DoJoin(); })
	];
	JoinRows->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
	[
		Hint(FString::Printf(TEXT("The game code on the host's Online page, or their address (with their port if it isn't %d: 192.168.1.20:7790). In the same house, use the address. You both need the same version of Big Splash Golf."), UOTGNetSubsystem::DefaultPort))
	];
	JoinRows->AddSlot().AutoHeight().Padding(0, 16, 0, 0).HAlign(HAlign_Left)
	[
		SNew(SButton).ButtonStyle(&ButtonStyle(true)).ContentPadding(FMargin(30, 12)).OnClicked_Lambda([DoJoin]() { DoJoin(); return FReply::Handled(); })
		[Text(TEXT("Join"), 18, Ink, "Bold")]
	];
	JoinRows->AddSlot().AutoHeight().Padding(0, 16, 0, 0)
	[
		Hint(TEXT("If you have the course already the game checks it's the same as the host's. If yours is different, it asks before changing anything."))
	];
	JoinRows->AddSlot().AutoHeight().Padding(0, 16, 0, 0)[Caps(TEXT("The host's mods"), 10)];
	JoinRows->AddSlot().AutoHeight().Padding(0, 6, 0, 0).HAlign(HAlign_Left)
	[
		SNew(SBox).WidthOverride(260)
		[
			Dropdown({ TEXT("get"), TEXT("ask"), TEXT("never") }, otg::prefs::HostMods(),
				[](const FString& V) { return FString(V == TEXT("ask") ? TEXT("Ask me each time") : V == TEXT("never") ? TEXT("Play without them") : TEXT("Get them with the course")); },
				[this](const FString& V) { otg::prefs::SetHostMods(V); Rebuild(); }, 14)
		]
	];
	JoinRows->AddSlot().AutoHeight().Padding(0, 6, 0, 0)
	[
		Hint(TEXT("The buildings, trees and pictures the host added, so you see the course as they do. They're kept apart from your own mods, which don't change."))
	];

	Col->AddSlot().AutoHeight().Padding(0, 0, 0, 16)[Section(TEXT("Playing at this computer"), WhoRows)];
	Col->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(0.55f).Padding(0, 0, 8, 0)[Section(TEXT("Host a game"), HostRows)]
		+ SHorizontalBox::Slot().FillWidth(0.45f).Padding(8, 0, 0, 0)[Section(TEXT("Join a game"), JoinRows)]
	];
	return SNew(SScrollBox) + SScrollBox::Slot()[Col];
}

// ------------------------------------------------------------------ a different version of the course

TSharedRef<SWidget> SOTGMainMenu::CourseChoiceWindow()
{
	auto Choose = [this](EOTGCourseChoice C) { if (UOTGNetSubsystem* X = Net()) X->ChooseCourse(C); Rebuild(); };
	return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.005f, 0.012f, 0.008f, 0.82f))
		.Visibility_Lambda([this]() { UOTGNetSubsystem* X = Net(); return X && X->NeedsCourseChoice() ? EVisibility::Visible : EVisibility::Collapsed; })
		.HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(760)
			[
				Card(SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Caps(TEXT("Your course is different"), 11, Gold)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
					[
						SNew(STextBlock).Font(Font(22, "Bold")).ColorAndOpacity(Ink).AutoWrapText(true).Text_Lambda([this]() {
							UOTGNetSubsystem* X = Net();
							return FText::FromString(X ? FString::Printf(TEXT("Your %s isn't the same as %s's"), *X->OwnCourseName(), *X->HostName()) : FString());
						})
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
					[
						SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Soft).AutoWrapText(true).Text_Lambda([this]() {
							UOTGNetSubsystem* X = Net();
							return FText::FromString(X ? FString::Printf(TEXT("One of you has changed it. To play together you need the host's version. Keep yours and the host's is saved beside it as \"%s\" (in your course list after). Or overwrite yours with the host's: your changes to it are lost."), *X->CopyName()) : FString());
						})
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 22, 0, 0).HAlign(HAlign_Right)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)[Button(TEXT("Leave the game"), [Choose]() { Choose(EOTGCourseChoice::Leave); }, 14)]
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)[Button(TEXT("Overwrite mine"), [Choose]() { Choose(EOTGCourseChoice::Overwrite); }, 14)]
						+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Keep mine, save theirs as a copy"), [Choose]() { Choose(EOTGCourseChoice::Copy); }, 14, true)]
					]
					, FMargin(28, 24))
			]
		];
}

// ------------------------------------------------------------------ the host's mods: get them?

TSharedRef<SWidget> SOTGMainMenu::ModsChoiceWindow()
{
	auto Choose = [this](bool bGet) { if (UOTGNetSubsystem* X = Net()) X->ChooseMods(bGet); Rebuild(); };
	return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.005f, 0.012f, 0.008f, 0.82f))
		.Visibility_Lambda([this]() { UOTGNetSubsystem* X = Net(); return X && X->NeedsModsChoice() && !X->NeedsBoostChoice() ? EVisibility::Visible : EVisibility::Collapsed; })
		.HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(760)
			[
				Card(SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Caps(TEXT("The host's mods"), 11, Gold)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
					[
						SNew(STextBlock).Font(Font(22, "Bold")).ColorAndOpacity(Ink).AutoWrapText(true).Text_Lambda([this]() {
							UOTGNetSubsystem* X = Net();
							return FText::FromString(X ? FString::Printf(TEXT("%s plays this course with mods"), *X->HostName()) : FString());
						})
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
					[
						SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Soft).AutoWrapText(true).Text_Lambda([this]() {
							UOTGNetSubsystem* X = Net();
							return FText::FromString(X ? FString::Printf(TEXT("Get them (%.1f MB) to see the course as they do. They're kept apart from your own mods. Without them you can still play: the game's own things stand in for what's missing."), X->ModsTotal() / 1048576.0) : FString());
						})
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 22, 0, 0).HAlign(HAlign_Right)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)[Button(TEXT("Play without them"), [Choose]() { Choose(false); }, 14)]
						+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Get them"), [Choose]() { Choose(true); }, 14, true)]
					]
					, FMargin(28, 24))
			]
		];
}

// ------------------------------------------------------------------ someone else has club boost on

TSharedRef<SWidget> SOTGMainMenu::BoostChoiceWindow()
{
	auto Choose = [this](bool bAccept) { if (UOTGNetSubsystem* X = Net()) X->ChooseBoost(bAccept); Rebuild(); };
	return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.005f, 0.012f, 0.008f, 0.82f))
		.Visibility_Lambda([this]() { UOTGNetSubsystem* X = Net(); return X && X->NeedsBoostChoice() && !X->NeedsCourseChoice() ? EVisibility::Visible : EVisibility::Collapsed; })
		.HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(760)
			[
				Card(SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Caps(TEXT("Added ball speed"), 11, Gold)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
					[
						SNew(STextBlock).Font(Font(22, "Bold")).ColorAndOpacity(Ink).AutoWrapText(true).Text_Lambda([this]() {
							UOTGNetSubsystem* X = Net();
							if (!X) return FText::GetEmpty();
							TArray<FString> Who;
							for (const FOTGNetPlayer& P : X->Boosted()) Who.Add(FString::Printf(TEXT("%s (%s)"), *P.Name, *P.HelpLine()));
							return FText::FromString(FString::Join(Who, TEXT(", ")) + (Who.Num() == 1 ? TEXT(" has help with their shots") : TEXT(" have help with their shots")));
						})
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
					[
						SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Soft).AutoWrapText(true).Text_Lambda([this]() {
							UOTGNetSubsystem* X = Net();
							const bool bHost = X && X->IsHost();
							return FText::FromString(bHost
								? FString(TEXT("Club boost makes every club go farther. A foam ball comes off the club slower, so the game turns it into a real ball's shot. Putts aren't changed by either. Accept to play with it, or turn it down: they're sent out of your game. With club boost, the round is marked \"club boost on\" in History."))
								: FString(TEXT("Club boost makes every club go farther. A foam ball comes off the club slower, so the game turns it into a real ball's shot. Putts aren't changed by either. Accept to play with it, or turn it down and leave the game. With club boost, the round is marked \"club boost on\" in History.")));
						})
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 22, 0, 0).HAlign(HAlign_Right)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)
						[
							SNew(SBox)[Button(TEXT("Turn it down"), [Choose]() { Choose(false); }, 14)]
						]
						+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Accept"), [Choose]() { Choose(true); }, 14, true)]
					]
					, FMargin(28, 24))
			]
		];
}

TSharedRef<SWidget> SOTGMainMenu::EditorsOff()
{
	return SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(FMargin(0, 40, 0, 0))
		[
			SNew(SBox).WidthOverride(620)
			[
				Card(SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[Caps(TEXT("Online game"), 11, Gold)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[SNew(STextBlock).Text(FText::FromString(TEXT("The course builder and editors are off"))).Font(Font(22, "Bold")).ColorAndOpacity(Ink).AutoWrapText(true)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
					[Para(TEXT("Everyone in an online game plays the host's course, file for file: changing one now would make yours different. Leave the game to build or edit courses."), 14)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 20, 0, 0).HAlign(HAlign_Right)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)[Button(TEXT("Leave the game"), [this]() { if (UOTGNetSubsystem* X = Net()) X->Leave(); Rebuild(); }, 14)]
						+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Back to the game"), [this]() { Page = EPage::Online; Rebuild(); }, 14, true)]
					]
					, FMargin(28, 24))
			]
		];
}
