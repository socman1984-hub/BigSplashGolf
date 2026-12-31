// Calibrating the clubs on the driving range (see FOTGRoundCalibrate, OTGRoundParts.h): a few full swings
// with each club in turn, the bar at the top saying which and how many are left, and each club's kept as
// the player moves on from it (OTGCalibration.h).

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

DEFINE_LOG_CATEGORY_STATIC(LogOTGRound, Log, All);

#include "Round/OTGRoundShared.h"

using namespace otg::ui;

namespace
{
	constexpr int32 CalSpare = 5;   // (this many bad ones, and it goes with what it has)
	FString CalName(const FString& Code) { const otg::clubs::FClub* C = otg::clubs::Find(Code); return C ? FString(C->Name) : Code; }
	FString CalFar(double CarryM) { return otg::units::Distance(CarryM); }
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
	Swings.Reset();
	Saved.Reset();
	At = 0;
	bOn = true;
	bOver = false;
	Round->Club = Clubs[0];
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
	// (back to one that's done: hit again from the start, what was kept standing till it is)
	if (Saved.Contains(Clubs[At])) Swings.Remove(Clubs[At]);
	Round->SetClub(Clubs[At]);
	Round->AimDist = Round->RangeMode.ClubCarryM();
	Round->HudView.Banner(CalName(Clubs[At]), FString::Printf(TEXT("Club %d of %d  ·  %d full swings"), At + 1, Clubs.Num(), Shots), 2.5f);
}

// The club's swings kept, if they've all been hit
void FOTGRoundCalibrate::Keep()
{
	if (!Counting() || !Done(Clubs[At]) || Saved.Contains(Clubs[At])) return;
	otg::calibration::FClub C;
	C.Player = Player;
	C.Code = Clubs[At];
	C.When = FDateTime::Now();
	C.Swings = otg::calibration::Good(Swings[C.Code]);
	C.bTest = bTest.Contains(C.Code);
	if (C.Swings.Num() < 3) return;
	otg::calibration::Save(C);
	Saved.Add(C.Code, C.CarryM());
}

FString FOTGRoundCalibrate::ShotDone()
{
	const FString Code = Clubs[At];
	const FOTGShot& L = Round->LastShot;
	otg::calibration::FSwing S;
	S.Mph = L.SpeedMph; S.Vla = L.VLA; S.Hla = L.HLA; S.Back = L.BackSpin; S.Side = L.SideSpin;
	otg::calibration::Fly(S);
	TArray<otg::calibration::FSwing>& A = Swings.FindOrAdd(Code);
	A.Add(S);
	if (L.Source == TEXT("test")) bTest.Add(Code); else if (A.Num() == 1) bTest.Remove(Code);
	const TArray<otg::calibration::FSwing> Good = otg::calibration::Good(A);
	const bool bCounts = Good.ContainsByPredicate([&](const otg::calibration::FSwing& X) { return X.CarryM == S.CarryM && X.Mph == S.Mph; });
	otg::calibration::FClub C;
	C.Swings = Good;
	UE_LOG(LogOTGRound, Display, TEXT("Calibrating %s: swing %d, %.0f yd carry, %s; %d of %d"), *CalName(Code), A.Num(), S.CarryM * M_TO_YD, bCounts ? TEXT("counted") : TEXT("left out"), Good.Num(), Shots);
	if (Done(Code)) return Good.Num() >= 3 ? FString::Printf(TEXT("%s: %s carry"), *CalName(Code), *CalFar(C.CarryM())) : FString::Printf(TEXT("%s: the swings were too different to use"), *CalName(Code));
	return bCounts ? FString::Printf(TEXT("%d of %d"), Good.Num(), Shots) : FString(TEXT("Not counted: much shorter or longer than the others"));
}

bool FOTGRoundCalibrate::NextBall()
{
	if (!Counting() || !Done(Clubs[At])) { UpdateBar(); return false; }
	Keep();
	// (the next one along not done yet)
	int32 Next = At + 1;
	while (Clubs.IsValidIndex(Next) && Saved.Contains(Clubs[Next])) Next++;
	if (Clubs.IsValidIndex(Next)) GoTo(Next); else Finish();
	UpdateBar();
	return true;
}

void FOTGRoundCalibrate::Finish()
{
	if (!Counting()) return;
	Keep();
	bOver = true;
	Round->HudView.Banner(TEXT("Calibration finished"), Saved.Num() ? FString::Printf(TEXT("%d club%s saved: the caddie uses these distances from now on"), Saved.Num(), Saved.Num() == 1 ? TEXT("") : TEXT("s")) : FString(TEXT("No clubs were saved")), 4.f);
	UE_LOG(LogOTGRound, Display, TEXT("Calibration finished: %d of %d clubs kept"), Saved.Num(), Clubs.Num());
	Round->HudView.UpdateHudInfo();
	UpdateBar();
}

void FOTGRoundCalibrate::Step(int32 By)
{
	if (!Counting() || Round->Phase == AOTGRound::EPhase::Flying) return;
	const int32 Was = At;
	if (Round->Phase == AOTGRound::EPhase::Resting) Round->RangeMode.NewBall();   // (a club just finished: on to the next by itself)
	if (Round->Phase != AOTGRound::EPhase::Ready || At != Was || bOver) return;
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
	const TArray<otg::calibration::FSwing>* A = Swings.Find(Clubs[At]);
	const int32 N = A ? otg::calibration::Good(*A).Num() : 0;
	return Round->Phase == AOTGRound::EPhase::Ready ? FString::Printf(TEXT("Swing %d of %d"), FMath::Min(N + 1, Shots), Shots) : FString::Printf(TEXT("%d of %d swings"), N, Shots);
}

void FOTGRoundCalibrate::UpdateBar()
{
	if (!bOn || !Round->Hud) return;
	TWeakObjectPtr<AOTGRound> Self(Round);
	auto Do = [Self](TFunction<void(AOTGRound&)> F) { return [Self, F]() { if (Self.IsValid() && !Self->bPaused) F(*Self); }; };
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	auto Put = [&Row](const TSharedRef<SWidget>& W, float Right = 8) { Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, Right, 0)[W]; };
	if (bOver)
	{
		Put(Text(TEXT("CALIBRATION FINISHED"), 14, Gold, "Bold"), 16);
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
		Put(Text(CalName(Clubs[At]), 20, Ink, "Bold"), 14);
		// (a bar for each swing, lit as they're hit)
		for (int32 i = 0; i < Shots; i++) Put(SNew(SBox).WidthOverride(FMath::Clamp(120.f / Shots, 8.f, 24.f)).HeightOverride(8)[Box(SNullWidget::NullWidget, FMargin(0), i < N ? Gold : FLinearColor(1, 1, 1, .2f))], i + 1 < Shots ? 5 : 16);
		Put(Button(TEXT("Take back the last"), Do([](AOTGRound& R) { R.Calib.TakeBack(); }), 13));
		if (At > 0) Put(Button(TEXT("Previous club"), Do([](AOTGRound& R) { R.Calib.Step(-1); }), 13));
		Put(Button(At + 1 < Clubs.Num() ? TEXT("Next club") : TEXT("Skip this club"), Do([](AOTGRound& R) { R.Calib.Step(1); }), 13));
		Put(Button(TEXT("Finish"), Do([](AOTGRound& R) { if (R.Phase == AOTGRound::EPhase::Resting) R.RangeMode.NewBall(); R.Calib.Finish(); }), 13), 0);
		V->AddSlot().AutoHeight()[Row];
		V->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 6, 0, 0)
			[Text(FString::Printf(TEXT("Club %d of %d. Make your normal full swing. Bad strikes are left out by themselves, and each club is saved when it's done."), At + 1, Clubs.Num()), 13, Soft)];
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
			if (Round->Phase == AOTGRound::EPhase::Ready) Round->TestShot();
			else if (Round->Phase == AOTGRound::EPhase::Flying) Round->AnimT = 1e9;
			else Round->PhaseTimer = 0;
		}
	}
	else if (TestT > 2) GEngine->Exec(nullptr, TEXT("quit"));
}
