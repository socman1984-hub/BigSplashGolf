// The menu's part of calibrating the clubs (Round/OTGCalibration.h): the choices on Practice > Calibrate
// your clubs - who, which clubs, how many swings - and a window offering it to someone playing for the
// first time, once they've been through the add-ons: the launch monitor first, then their clubs.

#include "UI/Menus/SOTGMainMenu.h"
#include "Round/OTGCalibration.h"
#include "Round/OTGClubs.h"
#include "Round/OTGHistory.h"
#include "OTGLaunchMonitorSubsystem.h"
#include "Engine/GameInstance.h"

#include "UI/Menus/SOTGMenuStyle.h"

namespace
{
	const TCHAR* CalMenuSection = TEXT("OpenTeeGolf");
	bool CalAsked()
	{
		bool b = false;
		if (GConfig) GConfig->GetBool(CalMenuSection, TEXT("CalibrateOffered"), b, GGameUserSettingsIni);
		return b;
	}
	TArray<FString> CalBag(const FString& Player)
	{
		TArray<FString> B = otg::clubs::Bag(Player);
		B.Remove(TEXT("PT"));
		return B;
	}
}

TSharedRef<SWidget> SOTGMainMenu::MonitorLine(int32 Size)
{
	const UGameInstance* GI = GameInstance();
	TWeakObjectPtr<UOTGLaunchMonitorSubsystem> LM = GI ? GI->GetSubsystem<UOTGLaunchMonitorSubsystem>() : nullptr;
	// (looked at each frame: it may connect while this is up)
	return SNew(STextBlock).Font(Font(Size, "Bold")).AutoWrapText(true)
		.Text_Lambda([LM]() {
			if (LM.IsValid() && LM->GetStatus().bConnected) return FText::FromString(FString::Printf(TEXT("Your %s is connected."), *LM->GetInfo().Called()));
			return FText::FromString(FString(TEXT("Your launch monitor isn't connected yet.")));
		})
		.ColorAndOpacity_Lambda([LM]() { return FSlateColor(LM.IsValid() && LM->GetStatus().bConnected ? (otg::menu::Modern() ? otg::menu::Lime : Accent) : Gold); });
}

void SOTGMainMenu::OpenCalibrate(const FString& Player)
{
	CalibPlayer = Player;
	CalibSkip.Reset();
	GoToPage(EPage::Practice);
	if (bModern) PracticeFocus = TEXT("Calibrate your clubs");
	Rebuild();
}

// Who's practicing: picked on any of the Practice page's cards for one, or the first picked on the Play page
FString SOTGMainMenu::PracticeWho() const
{
	if (CalibPlayer && (CalibPlayer->IsEmpty() || Profiles.ContainsByPredicate([this](const FOTGPlayerProfile& P) { return P.Id == *CalibPlayer; }))) return *CalibPlayer;
	return Setup.Picked.Num() ? Setup.Picked[0] : FString();
}

TSharedRef<SWidget> SOTGMainMenu::PracticeWhoPick()
{
	TArray<FString> Ids = { FString() };
	TMap<FString, FString> NameOf;
	NameOf.Add(FString(), TEXT("Just you (no player picked)"));
	for (const FOTGPlayerProfile& P : Profiles) { Ids.Add(P.Id); NameOf.Add(P.Id, P.Name); }
	return Dropdown(Ids, PracticeWho(), [NameOf](const FString& Id) { return NameOf.FindRef(Id); }, [this](const FString& Id) { CalibPlayer = Id; CalibSkip.Reset(); Rebuild(); }, 14);
}

void SOTGMainMenu::StartCalibration()
{
	FOTGCalibrationAsk Ask;
	const FString Who = PracticeWho();
	for (const FString& Code : CalBag(Who)) if (!CalibSkip.Contains(Code)) Ask.Clubs.Add(Code);
	Ask.Shots = CalibShots;
	Ask.Player = Who;
	if (GConfig) { GConfig->SetInt(CalMenuSection, TEXT("CalibrateShots"), CalibShots, GGameUserSettingsIni); GConfig->Flush(false, GGameUserSettingsIni); }
	if (UOTGCourseSubsystem* C = Courses()) C->PlayCalibration(Ask);
}

// The card's choices
TSharedRef<SWidget> SOTGMainMenu::CalibratePick()
{
	auto Row = [](const TCHAR* Label, const TSharedRef<SWidget>& W) {
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(SBox).WidthOverride(70)[Text(Label, 14, Soft)]]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[W];
	};
	const FString Who = PracticeWho();
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Row(TEXT("Player"), PracticeWhoPick())];
	TArray<FString> Counts = { TEXT("3"), TEXT("5"), TEXT("7"), TEXT("10") };
	const FString Shots = FString::FromInt(CalibShots);
	Counts.AddUnique(Shots);
	V->AddSlot().AutoHeight().Padding(0, 0, 0, 12)[Row(TEXT("Swings"), Dropdown(Counts, Shots, [](const FString& X) { return X + TEXT(" with each club"); }, [this](const FString& X) { CalibShots = FMath::Clamp(FCString::Atoi(*X), 3, 20); Rebuild(); }, 14))];
	// (the clubs in their bag, each with how far it's been measured to carry)
	TSharedRef<SWrapBox> Ticks = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(0, 10));
	int32 On = 0;
	const TArray<FString> Bag = CalBag(Who);
	for (const FString& Code : Bag)
	{
		const otg::clubs::FClub* K = otg::clubs::Find(Code);
		if (!K) continue;
		const bool bOn = !CalibSkip.Contains(Code);
		On += bOn;
		const otg::calibration::FClub* Had = otg::calibration::Find(Who, Code);
		Ticks->AddSlot()[SNew(SBox).WidthOverride(180)
			.ToolTipText(FText::FromString(Had ? FString::Printf(TEXT("Calibrated on %s"), *Had->When.ToString(TEXT("%d/%m/%Y"))) : FString(TEXT("Not calibrated yet"))))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Check(K->Name, bOn, [this, Code](bool b) { if (b) CalibSkip.Remove(Code); else CalibSkip.Add(Code); Rebuild(); }, 14)]
				+ SVerticalBox::Slot().AutoHeight().Padding(30, 1, 0, 0)[Text(Had ? otg::units::Distance(Had->CarryM()) : FString(TEXT("Not calibrated")), 12, Had ? Soft : Dim)]
			]];
	}
	V->AddSlot().AutoHeight()[Ticks];
	V->AddSlot().AutoHeight().Padding(0, 10, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 14, 0)[Ghost(On == Bag.Num() ? TEXT("Untick all") : TEXT("Tick all"), [this, Bag, On]() { if (On == Bag.Num()) CalibSkip.Append(Bag); else CalibSkip.Reset(); Rebuild(); }, 14)]
		+ SHorizontalBox::Slot().AutoWidth()[PageOn(EPage::Clubs) ? StaticCastSharedRef<SWidget>(Ghost(TEXT("Change the bag"), [this, Who]() { ClubsPlayer = otg::clubs::HasOwn(Who) ? Who : FString(); GoToPage(EPage::Clubs); }, 14)) : SNullWidget::NullWidget]
	];
	V->AddSlot().AutoHeight().Padding(0, 14, 0, 0)[MonitorLine(14)];
	V->AddSlot().AutoHeight().Padding(0, 6, 0, 0).HAlign(HAlign_Left)[Ghost(TEXT("Set up launch monitor"), [this]() { GoToPage(EPage::LaunchMonitor); }, 14)];
	if (!On) V->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[Text(TEXT("Tick at least one club."), 14, Gold)];
	return V;
}

// Over the Launch Monitor page, till they've calibrated: what to do next
TSharedRef<SWidget> SOTGMainMenu::CalibrateNext()
{
	if (otg::calibration::All().Num()) return SNullWidget::NullWidget;
	return SNew(SBox).Padding(FMargin(0, 0, 0, 14))
		[Card(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(0, 0, 20, 0)[Para(TEXT("Connected and reading your shots? Next, calibrate your clubs, so the caddie knows how far you hit each one."), 14, Ink)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Button(TEXT("Calibrate my clubs"), [this]() { OpenCalibrate(Setup.Picked.Num() ? Setup.Picked[0] : FString()); }, 14)], FMargin(20, 14))];
}

// ------------------------------------------------------------------ the first time

// A new player - no round kept, nothing calibrated - is asked once
bool SOTGMainMenu::OfferCalibration(bool bNew)
{
	if (FParse::Param(FCommandLine::Get(), TEXT("calibrateoffer"))) return true;
	if (!PageOn(EPage::LaunchMonitor) || CalAsked() || otg::calibration::All().Num()) return false;
	return bNew || !otg::history::List().Num();
}

void SOTGMainMenu::EndOffer()
{
	if (GConfig) { GConfig->SetBool(CalMenuSection, TEXT("CalibrateOffered"), true, GGameUserSettingsIni); GConfig->Flush(false, GGameUserSettingsIni); }
	Tour = ETour::None;
	RebuildTour();
}

TSharedRef<SWidget> SOTGMainMenu::OfferCard()
{
	const FLinearColor Tint = bModern ? otg::menu::Lime : Accent;
	auto Press = [this](const FString& Label, TFunction<void()> Fn, bool bMain) -> TSharedRef<SWidget> {
		if (bModern) return otg::menu::Action(Label, MoveTemp(Fn), bMain, 16);
		return Button(Label, MoveTemp(Fn), 16, bMain);
	};
	TSharedRef<SVerticalBox> Steps = SNew(SVerticalBox);
	auto Add = [&](const TCHAR* N, const TCHAR* Name, const TSharedRef<SWidget>& What) {
		Steps->AddSlot().AutoHeight().Padding(0, 0, 0, 22)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top)[SNew(SBox).WidthOverride(48)[Text(N, 26, Tint, "Bold")]]
			+ SHorizontalBox::Slot().FillWidth(1)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Text(Name, 18, Ink, "Bold")]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)[What]
			]
		];
	};
	Add(TEXT("1"), TEXT("Set up your launch monitor"), MonitorLine(15));
	Add(TEXT("2"), TEXT("Tick the clubs you carry"), Para(TEXT("Woods, hybrids, irons, and wedges by their loft."), 15, Soft));
	Add(TEXT("3"), TEXT("Hit five full swings with each"), Para(TEXT("On the driving range, one club at a time. Bad strikes are left out by themselves, and you can stop whenever you like: every club you finish is saved."), 15, Soft));

	const UGameInstance* GI = GameInstance();
	const UOTGLaunchMonitorSubsystem* LM = GI ? GI->GetSubsystem<UOTGLaunchMonitorSubsystem>() : nullptr;
	const bool bReady = LM && LM->GetStatus().bConnected;
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Caps(TEXT("Before you play"), 12, Tint)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[SNew(STextBlock).Text(FText::FromString(TEXT("Dial in your clubs"))).Font(bModern ? otg::menu::Display(36) : Font(28, "Bold")).ColorAndOpacity(Ink)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 0)[Para(TEXT("Show the game how far you really hit each club. The caddie, auto-aim and club choice then use your own distances from your very first hole."), 17, Soft)]
		+ SVerticalBox::Slot().FillHeight(1).VAlign(VAlign_Center)[Steps]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 20)[Para(TEXT("You can do this at any time: open Practice, then Calibrate your clubs."), 14, Dim)]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Ghost(TEXT("Not now"), [this]() { EndOffer(); }, 14)]
			+ SHorizontalBox::Slot().FillWidth(1)[SNullWidget::NullWidget]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Press(TEXT("Set up launch monitor"), [this]() { EndOffer(); GoToPage(EPage::LaunchMonitor); }, !bReady)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 0, 0)[Press(TEXT("Calibrate my clubs"), [this]() { EndOffer(); OpenCalibrate(Setup.Picked.Num() ? Setup.Picked[0] : FString()); }, bReady)]
		];
}
