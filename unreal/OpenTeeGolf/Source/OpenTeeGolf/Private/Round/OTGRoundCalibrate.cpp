// Calibrating the clubs on the driving range (see FOTGRoundCalibrate, OTGRoundParts.h): a few full swings
// with each club in turn, the bar at the top saying which and how many are left. Once a club's are hit the bar
// lists them, to delete or keep, and each club's are saved as the player says yes to them (OTGCalibration.h).

#include "App/OTGAddOns.h"
#include "Round/OTGRound.h"
#include "Course/OTGCourseSubsystem.h"
#include "UI/Hud/SOTGHud.h"
#include "UI/Hud/SOTGRange.h"
#include "UI/OTGUi.h"
#include "UI/OTGUnits.h"
#include "Engine/Engine.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Layout/SScrollBox.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGRound, Log, All);

#include "Round/OTGRoundShared.h"

using namespace otg::ui;

namespace
{
	constexpr int32 CalSpare = 5;   // (this many bad ones, and it goes with what it has)
	FString CalName(const FString& Code) { const otg::clubs::FClub* C = otg::clubs::Find(Code); return C ? FString(C->Name) : Code; }
	FString CalFar(double CarryM) { return otg::units::Distance(CarryM); }
	bool CalCounts(const TArray<otg::calibration::FSwing>& Good, const otg::calibration::FSwing& S)
	{
		return Good.ContainsByPredicate([&](const otg::calibration::FSwing& X) { return X.CarryM == S.CarryM && X.Mph == S.Mph && X.Hla == S.Hla; });
	}
	FString CalSide(double M) { return FMath::Abs(M) < 0.5 ? FString(TEXT("straight")) : CalFar(FMath::Abs(M)) + (M > 0 ? TEXT(" right") : TEXT(" left")); }
}

void FOTGRoundCalibrate::Begin(const FOTGCalibrationAsk& Ask)
{
	// (shortest first: warming up on the wedges, the driver last)
	Clubs.Reset();
	const TArray<otg::clubs::FClub>& All = otg::clubs::All();
	for (int32 i = All.Num() - 1; i >= 0; i--) if (All[i].Group != otg::clubs::EGroup::Putter && Ask.Clubs.Contains(All[i].Code)) Clubs.Add(All[i].Code);
	if (!Clubs.Num()) return;
	Shots = FMath::Clamp(Ask.Shots, 3, 20);
	Player = Ask.Player;
	LeftOut.Reset();
	for (const FString& Code : otg::clubs::Bag(Player)) if (!Ask.Clubs.Contains(Code)) LeftOut.Add(Code);
	Others.Reset();
	Swings.Reset();
	Saved.Reset();
	At = 0;
	bOn = true;
	bOver = bReview = false;
	Round->Club = Clubs[0];
}

// Someone else hitting: the last player's put by as it is - a club half done too - and theirs taken up where
// they left it, or started with the clubs they carry (not the ones left out when it was set up)
void FOTGRoundCalibrate::ChangePlayer(const FString& To)
{
	if (!bOn || To == Player) return;
	FWho Was;
	Was.Clubs = MoveTemp(Clubs); Was.At = At; Was.bOver = bOver; Was.bReview = bReview;
	Was.Swings = MoveTemp(Swings); Was.bTest = MoveTemp(bTest); Was.Saved = MoveTemp(Saved);
	Others.Add(Player, MoveTemp(Was));
	FWho Now;
	if (!Others.RemoveAndCopyValue(To, Now))
	{
		const TArray<FString> Bag = otg::clubs::Bag(To);
		const TArray<otg::clubs::FClub>& All = otg::clubs::All();
		auto Carried = [&](bool bEvery) {
			for (int32 i = All.Num() - 1; i >= 0; i--)
				if (All[i].Group != otg::clubs::EGroup::Putter && Bag.Contains(All[i].Code) && (bEvery || !LeftOut.Contains(All[i].Code))) Now.Clubs.Add(All[i].Code);
		};
		Carried(false);
		if (!Now.Clubs.Num()) Carried(true);   // (all they carry was left out)
	}
	Player = To;
	Clubs = MoveTemp(Now.Clubs); At = Now.At; bOver = Now.bOver; bReview = Now.bReview;
	Swings = MoveTemp(Now.Swings); bTest = MoveTemp(Now.bTest); Saved = MoveTemp(Now.Saved);
	if (!Clubs.Num()) { bOn = false; return; }   // (nothing but a putter)
	At = FMath::Clamp(At, 0, Clubs.Num() - 1);
	Round->SetClub(Clubs[At]);
	Round->AimDist = Round->RangeMode.ClubCarryM();
	UE_LOG(LogOTGRound, Display, TEXT("Calibrating for another player: %d clubs, at %s, %d kept already"), Clubs.Num(), *CalName(Clubs[At]), Saved.Num());
	UpdateBar();
}

bool FOTGRoundCalibrate::Done(const FString& Code) const
{
	const TArray<otg::calibration::FSwing>* L = Swings.Find(Code);
	return L && (otg::calibration::Good(*L).Num() >= Shots || L->Num() >= Shots + CalSpare);
}

void FOTGRoundCalibrate::GoTo(int32 I)
{
	if (!Clubs.IsValidIndex(I)) return;
	At = I;
	bReview = false;
	// (back to one that's done: hit again from the start, what was kept standing till it is)
	if (Saved.Contains(Clubs[At])) Swings.Remove(Clubs[At]);
	Round->SetClub(Clubs[At]);
	Round->AimDist = Round->RangeMode.ClubCarryM();
	Round->HudView.Banner(CalName(Clubs[At]), FString::Printf(TEXT("Club %d of %d  ·  %d full swings"), At + 1, Clubs.Num(), Shots), 2.5f);
}

int32 FOTGRoundCalibrate::NumGood() const
{
	const TArray<otg::calibration::FSwing>* A = Clubs.IsValidIndex(At) ? Swings.Find(Clubs[At]) : nullptr;
	return A ? otg::calibration::Good(*A).Num() : 0;
}

bool FOTGRoundCalibrate::MayChange()
{
	if (Round->Phase == AOTGRound::EPhase::Flying) { Round->HudView.Toast(TEXT("The ball's still moving: Enter skips to where it stops"), 2.5f); return false; }
	Round->PendingShot.Reset();
	if (Round->Phase == AOTGRound::EPhase::Resting) Round->RangeMode.NewBall();
	return true;
}

void FOTGRoundCalibrate::Show()
{
	Round->ShowAim();
	Round->TellLaunchMonitor(Round->Phase == AOTGRound::EPhase::Ready);
	Round->RangeMode.UpdateRange();
	Round->HudView.UpdateHudInfo();
	UpdateBar();
}

// A swing the player doesn't want: what's left looked at again, and hit once more if that's too few
void FOTGRoundCalibrate::Delete(int32 I)
{
	if (!Reviewing()) return;
	TArray<otg::calibration::FSwing>* A = Swings.Find(Clubs[At]);
	if (!A || !A->IsValidIndex(I) || !MayChange()) return;
	A->RemoveAt(I);
	Told.Reset();
	if (!A->Num()) bReview = false;
	UE_LOG(LogOTGRound, Display, TEXT("Calibrating %s: swing %d deleted, %d left"), *CalName(Clubs[At]), I + 1, A->Num());
	Show();
}

void FOTGRoundCalibrate::DeleteAll()
{
	if (!Reviewing() || !MayChange()) return;
	Swings.Remove(Clubs[At]);
	bTest.Remove(Clubs[At]);
	bReview = false;
	UE_LOG(LogOTGRound, Display, TEXT("Calibrating %s: every swing deleted"), *CalName(Clubs[At]));
	Show();
}

void FOTGRoundCalibrate::SkipClub()
{
	if (!Reviewing() || !MayChange()) return;
	Swings.Remove(Clubs[At]);
	Onward();
}

// The player's yes: the swings that count saved as how they hit this club
void FOTGRoundCalibrate::Confirm()
{
	if (!Reviewing()) return;
	if (NumGood() < 3) { Tell(TEXT("Three good swings are needed to save a club.")); return; }
	if (!MayChange()) return;
	otg::calibration::FClub C;
	C.Player = Player;
	C.Code = Clubs[At];
	C.When = FDateTime::Now();
	C.Swings = otg::calibration::Good(Swings[C.Code]);
	C.bTest = bTest.Contains(C.Code);
	otg::calibration::Save(C);
	Saved.Add(C.Code, C.CarryM());
	UE_LOG(LogOTGRound, Display, TEXT("Calibrated %s: %.0f yd carry from %d swings, saved"), *CalName(C.Code), C.CarryM() * M_TO_YD, C.Swings.Num());
	Onward();
}

void FOTGRoundCalibrate::Onward()
{
	bReview = false;
	int32 Next = At + 1;
	while (Clubs.IsValidIndex(Next) && Saved.Contains(Clubs[Next])) Next++;
	if (!Clubs.IsValidIndex(Next)) { Finish(); return; }
	GoTo(Next);
	Show();
}

FString FOTGRoundCalibrate::ShotDone()
{
	const FString Code = Clubs[At];
	// (the club's all hit, and waiting for the player's yes: one more isn't its)
	if (bReview && Done(Code))
	{
		if (Round->RangeMode.RangeShots.Num()) Round->RangeMode.RangeShots.Pop();
		Told = TEXT("That shot wasn't counted: keep or delete these swings first.");
		return Told;
	}
	const FOTGShot& L = Round->LastShot;
	otg::calibration::FSwing S;
	S.Mph = L.SpeedMph; S.Vla = L.VLA; S.Hla = L.HLA; S.Back = L.BackSpin; S.Side = L.SideSpin;
	otg::calibration::Fly(S);
	TArray<otg::calibration::FSwing>& A = Swings.FindOrAdd(Code);
	A.Add(S);
	if (L.Source == TEXT("test")) bTest.Add(Code); else if (A.Num() == 1) bTest.Remove(Code);
	const TArray<otg::calibration::FSwing> Good = otg::calibration::Good(A);
	const bool bCounts = CalCounts(Good, S);
	otg::calibration::FClub C;
	C.Swings = Good;
	UE_LOG(LogOTGRound, Display, TEXT("Calibrating %s: swing %d, %.0f yd carry, %s; %d of %d"), *CalName(Code), A.Num(), S.CarryM * M_TO_YD, bCounts ? TEXT("counted") : TEXT("left out"), Good.Num(), Shots);
	if (Done(Code))
	{
		bReview = true;
		Told.Reset();
		return Good.Num() >= 3 ? FString::Printf(TEXT("%s: %s carry. Keep these swings?"), *CalName(Code), *CalFar(C.CarryM())) : FString::Printf(TEXT("%s: the swings were too different to use"), *CalName(Code));
	}
	return bCounts ? FString::Printf(TEXT("%d of %d"), Good.Num(), Shots) : FString(TEXT("Not counted: much shorter or longer than the others"));
}

void FOTGRoundCalibrate::Finish()
{
	if (!Counting()) return;
	bOver = true;
	bReview = false;
	Round->HudView.Banner(TEXT("Calibration finished"), Saved.Num() ? FString::Printf(TEXT("%d club%s saved: the caddie uses these distances from now on"), Saved.Num(), Saved.Num() == 1 ? TEXT("") : TEXT("s")) : FString(TEXT("No clubs were saved")), 4.f);
	UE_LOG(LogOTGRound, Display, TEXT("Calibration finished: %d of %d clubs kept"), Saved.Num(), Clubs.Num());
	Round->HudView.UpdateHudInfo();
	UpdateBar();
}

void FOTGRoundCalibrate::Step(int32 By)
{
	if (!Counting() || Round->Phase == AOTGRound::EPhase::Flying) return;
	if (bReview) { Tell(TEXT("Keep or delete these swings first.")); return; }
	if (Round->Phase == AOTGRound::EPhase::Resting) Round->RangeMode.NewBall();
	if (Round->Phase != AOTGRound::EPhase::Ready) return;
	if (!Clubs.IsValidIndex(At + By))
	{
		if (By > 0) Finish();
		else Round->HudView.Toast(TEXT("That's the first club"), 1.5f);
		return;
	}
	GoTo(At + By);
	Round->ShowAim();
	Round->TellLaunchMonitor(true);
	Round->RangeMode.UpdateRange();
	Round->HudView.UpdateHudInfo();
	UpdateBar();
}

void FOTGRoundCalibrate::TakeBack()
{
	if (Round->Phase == AOTGRound::EPhase::Flying) { Round->HudView.Toast(TEXT("The ball's still moving: Enter skips to where it stops"), 2.5f); return; }
	TArray<otg::calibration::FSwing>* A = Swings.Find(Clubs[At]);
	if (!A || !A->Num()) { Round->HudView.Toast(TEXT("No shot to take back"), 2.f); return; }
	A->Pop();
	if (!A->Num()) bReview = false;
	TArray<FOTGRangeShot>& R = Round->RangeMode.RangeShots;
	if (R.Num() && R.Last().Club == Clubs[At]) R.Pop();
	if (Round->Phase == AOTGRound::EPhase::Resting) Round->RangeMode.NewBall();
	Round->RangeMode.UpdateRange();
	Round->HudView.UpdateHudInfo();
	UpdateBar();
	Round->HudView.Toast(TEXT("Last shot taken back"), 2.f);
}

FString FOTGRoundCalibrate::Line() const
{
	if (bOver) return TEXT("Calibration finished");
	if (bReview && Done(Clubs[At])) return TEXT("Keep these swings?");
	const TArray<otg::calibration::FSwing>* A = Swings.Find(Clubs[At]);
	const int32 N = A ? otg::calibration::Good(*A).Num() : 0;
	return Round->Phase == AOTGRound::EPhase::Ready ? FString::Printf(TEXT("Swing %d of %d"), FMath::Min(N + 1, Shots), Shots) : FString::Printf(TEXT("%d of %d swings"), N, Shots);
}

// The club's swings, each to delete, and what the caddie would take from those that count
TSharedRef<SWidget> FOTGRoundCalibrate::Review()
{
	TWeakObjectPtr<AOTGRound> Self(Round);
	auto Do = [Self](TFunction<void(AOTGRound&)> F) { return [Self, F]() { if (Self.IsValid() && !Self->bPaused) F(*Self); }; };
	const TArray<otg::calibration::FSwing> A = Swings.FindRef(Clubs[At]);
	const TArray<otg::calibration::FSwing> Good = otg::calibration::Good(A);
	TSharedRef<SGridPanel> Grid = SNew(SGridPanel);
	auto Cell = [&Grid](int32 Col, int32 Row, const FString& S, const FLinearColor& C, const char* Weight = "Regular") {
		Grid->AddSlot(Col, Row).HAlign(Col ? HAlign_Right : HAlign_Left).VAlign(VAlign_Center).Padding(0, 2, 22, 2)[Text(S, 14, C, Weight)];
	};
	const TCHAR* Heads[] = { TEXT("Swing"), TEXT("Carry"), TEXT("Ball speed"), TEXT("Launch"), TEXT("Spin"), TEXT("Side"), TEXT("") };
	for (int32 c = 0; c < UE_ARRAY_COUNT(Heads); c++) Cell(c, 0, Heads[c], Gold);
	auto Line = [&](int32 Row, const FString& Name, const otg::calibration::FSwing& S, const FLinearColor& C, const char* Weight) {
		Cell(0, Row, Name, C, Weight);
		Cell(1, Row, CalFar(S.CarryM), C, Weight);
		Cell(2, Row, otg::units::Speed(S.Mph, 1), C, Weight);
		Cell(3, Row, FString::Printf(TEXT("%.1f°"), S.Vla), C, Weight);
		Cell(4, Row, FString::Printf(TEXT("%.0f rpm"), FMath::Sqrt(S.Back * S.Back + S.Side * S.Side)), C, Weight);
		Cell(5, Row, CalSide(S.OffM), C, Weight);
	};
	const FLinearColor Out(Soft.R, Soft.G, Soft.B, 0.55f);
	for (int32 i = 0; i < A.Num(); i++)
	{
		const bool bCounts = CalCounts(Good, A[i]);
		Line(i + 1, FString::FromInt(i + 1), A[i], bCounts ? Ink : Out, "Regular");
		Cell(6, i + 1, bCounts ? FString() : FString(TEXT("left out")), Out);
		Grid->AddSlot(7, i + 1).VAlign(VAlign_Center).Padding(0, 2)[Button(TEXT("Delete"), Do([i](AOTGRound& R) { R.Calib.Delete(i); }), 12)];
	}
	if (Good.Num())
	{
		// (the carry it uses is the middle one's; the rest their averages)
		otg::calibration::FClub C;
		C.Swings = Good;
		otg::calibration::FSwing M;
		double Spin = 0;
		for (const otg::calibration::FSwing& S : Good) { M.Mph += S.Mph / Good.Num(); M.Vla += S.Vla / Good.Num(); M.OffM += S.OffM / Good.Num(); Spin += FMath::Sqrt(S.Back * S.Back + S.Side * S.Side) / Good.Num(); }
		M.CarryM = C.CarryM();
		M.Back = Spin;
		Line(A.Num() + 1, TEXT("Your usual"), M, Gold, "Bold");
	}
	const bool bEnough = Good.Num() >= 3, bAll = Done(Clubs[At]), bLast = At + 1 >= Clubs.Num();
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	TSharedRef<SButton> Yes = Button(bLast ? TEXT("Keep and finish") : TEXT("Keep and go to the next club"), Do([](AOTGRound& R) { R.Calib.Confirm(); }), 14, true);
	Yes->SetEnabled(bEnough);
	Row->AddSlot().AutoWidth().Padding(0, 0, 8, 0)[Yes];
	Row->AddSlot().AutoWidth().Padding(0, 0, 8, 0)[Button(TEXT("Delete all and hit again"), Do([](AOTGRound& R) { R.Calib.DeleteAll(); }), 14)];
	Row->AddSlot().AutoWidth()[Button(TEXT("Skip this club"), Do([](AOTGRound& R) { R.Calib.SkipClub(); }), 14)];
	const FString Say = !bEnough ? (bAll ? FString(TEXT("These are too different from each other to use. Delete the bad ones and hit more."))
			: FString::Printf(TEXT("Hit %d more. Three good swings are needed to save a club."), FMath::Max(1, Shots - Good.Num())))
		: bAll ? FString(TEXT("Nothing is saved until you keep it. Delete any swing that wasn't your normal one."))
		: FString::Printf(TEXT("Hit %d more, or keep these %d."), FMath::Max(1, Shots - Good.Num()), Good.Num());
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 10, 0, 0)[SNew(SBox).MaxDesiredHeight(380)[SNew(SScrollBox) + SScrollBox::Slot()[Grid]]]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 10, 0, 0)[Row]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 8, 0, 0)[Text(Told.IsEmpty() ? Say : Told, 13, Told.IsEmpty() ? Soft : Warn)];
}

void FOTGRoundCalibrate::UpdateBar()
{
	if (!bOn || !Round->Hud) return;
	TWeakObjectPtr<AOTGRound> Self(Round);
	auto Do = [Self](TFunction<void(AOTGRound&)> F) { return [Self, F]() { if (Self.IsValid() && !Self->bPaused) F(*Self); }; };
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	auto Put = [&Row](const TSharedRef<SWidget>& W, float Right = 8) { Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, Right, 0)[W]; };
	// (who's hitting: each player's clubs are their own, so someone else can step in between)
	auto PutWho = [&]() { if (const TSharedPtr<SWidget> Who = Round->HitterPick(13)) Put(SNew(SBox).WidthOverride(190)[Who.ToSharedRef()], 14); };
	if (bOver)
	{
		Put(Text(TEXT("CALIBRATION FINISHED"), 14, Gold, "Bold"), 16);
		PutWho();
		Put(Button(TEXT("Back to the menu"), Do([](AOTGRound& R) { R.QuitToMenu(); }), 14, true));
		Put(Button(TEXT("Stay on the range"), Do([](AOTGRound& R) { R.Calib.bOn = false; R.UpdatePracticeBar(); if (!otg::addons::On(TEXT("coach")) && R.Hud) R.Hud->SetPracticeBar(nullptr); R.HudView.UpdateHudInfo(); }), 14), 0);
		V->AddSlot().AutoHeight()[Row];
		if (Saved.Num())
		{
			// (each club's carry, the longest first)
			TSharedRef<SWrapBox> List = SNew(SWrapBox).PreferredSize(720).InnerSlotPadding(FVector2D(22, 6));
			for (int32 i = Clubs.Num() - 1; i >= 0; i--)
				if (const double* M = Saved.Find(Clubs[i]))
					List->AddSlot()[SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[Text(CalName(Clubs[i]), 14, Soft)]
						+ SHorizontalBox::Slot().AutoWidth()[Text(CalFar(*M), 14, Ink, "Bold")]];
			V->AddSlot().AutoHeight().Padding(0, 10, 0, 0)[List];
		}
		V->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 8, 0, 0)[Text(TEXT("The caddie and auto-aim use these. Calibrate a club again whenever your swing changes."), 13, Soft)];
	}
	else
	{
		const TArray<otg::calibration::FSwing>* A = Swings.Find(Clubs[At]);
		const int32 N = A ? otg::calibration::Good(*A).Num() : 0;
		Put(Text(TEXT("CALIBRATING"), 14, Gold, "Bold"), 14);
		PutWho();
		Put(Text(CalName(Clubs[At]), 20, Ink, "Bold"), 14);
		// (a bar for each swing, lit as they're hit)
		for (int32 i = 0; i < Shots; i++) Put(SNew(SBox).WidthOverride(FMath::Clamp(120.f / Shots, 8.f, 24.f)).HeightOverride(8)[Box(SNullWidget::NullWidget, FMargin(0), i < N ? Gold : FLinearColor(1, 1, 1, .2f))], i + 1 < Shots ? 5 : 16);
		if (bReview)
		{
			V->AddSlot().AutoHeight().HAlign(HAlign_Center)[Row];
			V->AddSlot().AutoHeight()[Review()];
			Round->Hud->SetPracticeBar(Box(V, FMargin(18, 12), Solid));
			return;
		}
		Put(Button(TEXT("Take back the last"), Do([](AOTGRound& R) { R.Calib.TakeBack(); }), 13));
		if (At > 0) Put(Button(TEXT("Previous club"), Do([](AOTGRound& R) { R.Calib.Step(-1); }), 13));
		Put(Button(At + 1 < Clubs.Num() ? TEXT("Next club") : TEXT("Skip this club"), Do([](AOTGRound& R) { R.Calib.Step(1); }), 13));
		Put(Button(TEXT("Finish"), Do([](AOTGRound& R) { if (R.Phase == AOTGRound::EPhase::Resting) R.RangeMode.NewBall(); R.Calib.Finish(); }), 13), 0);
		V->AddSlot().AutoHeight()[Row];
		V->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 6, 0, 0)
			[Text(FString::Printf(TEXT("Club %d of %d. Make your normal full swing. Bad strikes are left out by themselves, and you check each club's swings before they're saved."), At + 1, Clubs.Num()), 13, Soft)];
	}
	Round->Hud->SetPracticeBar(Box(V, FMargin(14, 9), Solid));
}

// (testing, -calibratetest: test shots until it's over - Saved/Screenshots/calib_start, _air as the first
// flies, _first once it's stopped, _over at the end - then the game closed)
void FOTGRoundCalibrate::Tick(float Dt)
{
	static const bool bTesting = FParse::Param(FCommandLine::Get(), TEXT("calibratetest"));
	if (!bTesting || !bOn || !GEngine || Round->bHeld) return;
	auto Photo = [](const TCHAR* Name) { GEngine->Exec(nullptr, *FString::Printf(TEXT("OTG.Shot calib_%s"), Name)); };
	TestT += Dt;
	if (TestStep == 0) { if (TestT > 6) { Photo(TEXT("start")); TestStep = 1; TestT = 0; } }
	else if (TestStep == 1) { if (TestT > 1.5f) { Round->TestShot(); TestStep = 2; TestT = 0; } }
	else if (TestStep == 2) { if (TestT > 1.2f) { Photo(TEXT("air")); TestStep = 3; } }
	else if (TestStep == 3) { if (Round->Phase == AOTGRound::EPhase::Resting) { Photo(TEXT("first")); TestStep = 4; TestT = 0; } }
	else if (TestStep == 4)
	{
		if (bOver) { if (TestT > 3) { Photo(TEXT("over")); TestStep = 5; TestT = 0; } }
		else if (TestT > 0.8f)
		{
			TestT = 0;
			// (the first club: its swings photographed, one deleted, that photographed, and hit again)
			if (bReview && TestReview == 0) { Photo(TEXT("review")); TestReview = 1; TestT = -1.5f; }
			else if (bReview && TestReview == 1) { Delete(0); TestReview = 2; TestT = -0.5f; }
			else if (bReview && TestReview == 2) { Photo(TEXT("deleted")); TestReview = 3; TestT = -1.5f; }
			else if (bReview && Done(Clubs[At])) Confirm();
			else if (Round->Phase == AOTGRound::EPhase::Ready) Round->TestShot();
			else if (Round->Phase == AOTGRound::EPhase::Flying) Round->AnimT = 1e9;
			else Round->PhaseTimer = 0;
		}
	}
	else if (TestT > 2) GEngine->Exec(nullptr, TEXT("quit"));
}
