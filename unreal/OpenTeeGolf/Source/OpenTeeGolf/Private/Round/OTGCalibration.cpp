// See OTGCalibration.h.

#include "Round/OTGCalibration.h"
#include "Round/OTGCaddie.h"
#include "Round/OTGClubs.h"
#include "Round/OTGGameHistory.h"
#include "App/OTGOnlineBackup.h"
#include "Dom/JsonObject.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGCalibration, Log, All);

namespace
{
	double CalMiddle(TArray<double> V)
	{
		if (!V.Num()) return 0;
		V.Sort();
		const int32 N = V.Num();
		return N % 2 ? V[N / 2] : (V[N / 2 - 1] + V[N / 2]) / 2;
	}
	double CalRound(double V) { return FMath::RoundToDouble(V * 100) / 100; }

	bool CalRead(const TSharedPtr<FJsonValue>& V, otg::calibration::FClub& Out)
	{
		const TSharedPtr<FJsonObject> G = V.IsValid() ? V->AsObject() : nullptr;
		if (!otg::gamehistory::IsCalibration(G)) return false;
		FString When;
		const TArray<TSharedPtr<FJsonValue>>* Swings = nullptr;
		if (!G->TryGetStringField(TEXT("when"), When) || !FDateTime::ParseIso8601(*When, Out.When) || !G->TryGetStringField(TEXT("club"), Out.Code)
			|| !G->TryGetArrayField(TEXT("swings"), Swings)) return false;
		G->TryGetStringField(TEXT("player"), Out.Player);
		G->TryGetBoolField(TEXT("test"), Out.bTest);
		for (const TSharedPtr<FJsonValue>& X : *Swings)
		{
			const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
			if (!X.IsValid() || !X->TryGetArray(A) || A->Num() < 7) continue;
			double N[7];
			bool bRead = true;
			for (int32 i = 0; i < 7; i++) bRead &= (*A)[i].IsValid() && (*A)[i]->TryGetNumber(N[i]) && FMath::IsFinite(N[i]);
			if (bRead && N[0] > 5 && N[5] > 1) Out.Swings.Add({ N[0], N[1], N[2], N[3], N[4], N[5], N[6] });
		}
		return Out.Swings.Num() && otg::clubs::Find(Out.Code);
	}

	// (a record of this player's this club: Code empty, of any club)
	bool CalIs(const TSharedPtr<FJsonValue>& V, const FString& Player, const FString& Code)
	{
		const TSharedPtr<FJsonObject> G = V.IsValid() ? V->AsObject() : nullptr;
		FString P, C;
		if (!otg::gamehistory::IsCalibration(G)) return false;
		G->TryGetStringField(TEXT("player"), P);
		G->TryGetStringField(TEXT("club"), C);
		return P == Player && (Code.IsEmpty() || C == Code);
	}
}

double otg::calibration::FClub::CarryM() const
{
	TArray<double> C;
	for (const FSwing& S : Swings) C.Add(S.CarryM);
	return CalMiddle(C);
}

void otg::calibration::Fly(FSwing& S)
{
	otg::Shot Hit;
	Hit.speedMph = S.Mph; Hit.vla = S.Vla; Hit.hla = S.Hla; Hit.backSpin = S.Back; Hit.sideSpin = S.Side;
	double Total;
	otg::caddie::Stock(Hit, S.CarryM, Total, &S.OffM);
}

TArray<otg::calibration::FSwing> otg::calibration::Good(const TArray<FSwing>& All)
{
	// (two or fewer: against the longer of them, as a bad strike comes up short)
	TArray<double> C;
	for (const FSwing& S : All) C.Add(S.CarryM);
	const double Usual = C.Num() > 2 ? CalMiddle(C) : C.Num() ? FMath::Max(C) : 0;
	return All.FilterByPredicate([Usual](const FSwing& S) { return S.CarryM > 5 && S.CarryM >= Usual * 0.8 && S.CarryM <= Usual * 1.25; });
}

const TArray<otg::calibration::FClub>& otg::calibration::All()
{
	// (read again only once the file's been written: the round asks often)
	static TArray<FClub> Kept;
	static int32 Read = -1;
	if (Read == otg::gamehistory::Written()) return Kept;
	Read = otg::gamehistory::Written();
	Kept.Reset();
	for (const TSharedPtr<FJsonValue>& V : otg::gamehistory::Raw())
	{
		FClub C;
		if (!CalRead(V, C)) continue;
		// (two of one club - calibrated on two PCs: the later)
		if (FClub* Had = Kept.FindByPredicate([&](const FClub& X) { return X.Player == C.Player && X.Code == C.Code; })) { if (C.When > Had->When) *Had = C; }
		else Kept.Add(C);
	}
	return Kept;
}

const otg::calibration::FClub* otg::calibration::Find(const FString& Player, const FString& Code)
{
	return All().FindByPredicate([&](const FClub& C) { return C.Player == Player && C.Code == Code; });
}

bool otg::calibration::Any(const FString& Player) { return All().ContainsByPredicate([&](const FClub& C) { return C.Player == Player; }); }

void otg::calibration::Save(const FClub& C)
{
	const otg::clubs::FClub* K = otg::clubs::Find(C.Code);
	if (!K || !C.Swings.Num()) return;
	TArray<TSharedPtr<FJsonValue>> Games = otg::gamehistory::Raw();
	for (const TSharedPtr<FJsonValue>& V : Games) if (CalIs(V, C.Player, C.Code)) otg::backup::Deleted(TEXT("game"), otg::backup::GameKey(V->AsObject()));
	Games.RemoveAll([&](const TSharedPtr<FJsonValue>& V) { return CalIs(V, C.Player, C.Code); });
	TSharedRef<FJsonObject> G = MakeShared<FJsonObject>();
	// (its time is what the online backup knows it by: never the same as another's)
	FDateTime When = C.When;
	G->SetStringField(TEXT("kind"), TEXT("calibration"));
	for (;; When += FTimespan::FromSeconds(1))
	{
		G->SetStringField(TEXT("when"), When.ToIso8601());
		const FString Key = otg::backup::GameKey(G);
		if (!Games.ContainsByPredicate([&](const TSharedPtr<FJsonValue>& V) { return V.IsValid() && otg::backup::GameKey(V->AsObject()) == Key; })) break;
	}
	G->SetStringField(TEXT("player"), C.Player);
	G->SetStringField(TEXT("club"), C.Code);
	G->SetBoolField(TEXT("test"), C.bTest);
	TArray<TSharedPtr<FJsonValue>> Swings;
	for (const FSwing& S : C.Swings)
	{
		TArray<TSharedPtr<FJsonValue>> A;
		for (double N : { S.Mph, S.Vla, S.Hla, S.Back, S.Side, S.CarryM, S.OffM }) A.Add(MakeShared<FJsonValueNumber>(CalRound(N)));
		Swings.Add(MakeShared<FJsonValueArray>(A));
	}
	G->SetArrayField(TEXT("swings"), Swings);
	// (what a version from before there were calibrations reads of a range game)
	G->SetStringField(TEXT("title"), TEXT("Club calibration"));
	G->SetStringField(TEXT("describe"), K->Name);
	G->SetNumberField(TEXT("winner"), -1);
	G->SetNumberField(TEXT("shots"), C.Swings.Num());
	Games.Add(MakeShared<FJsonValueObject>(G));
	if (!otg::gamehistory::Keep(Games)) { UE_LOG(LogOTGCalibration, Warning, TEXT("The %s's calibration couldn't be kept"), K->Name); return; }
	UE_LOG(LogOTGCalibration, Display, TEXT("%s calibrated: %d swings, %.0f yd carry%s"), K->Name, C.Swings.Num(), C.CarryM() * 1.0936133, C.bTest ? TEXT(" (test shots)") : TEXT(""));
	otg::backup::Changed();
}

void otg::calibration::Clear(const FString& Player)
{
	TArray<TSharedPtr<FJsonValue>> Games = otg::gamehistory::Raw();
	for (const TSharedPtr<FJsonValue>& V : Games) if (CalIs(V, Player, FString())) otg::backup::Deleted(TEXT("game"), otg::backup::GameKey(V->AsObject()));
	if (!Games.RemoveAll([&](const TSharedPtr<FJsonValue>& V) { return CalIs(V, Player, FString()); })) return;
	otg::gamehistory::Keep(Games);
	otg::backup::Changed();
}

void otg::calibration::Move(const FString& From, const FString& To)
{
	const TArray<FClub> Had = All().FilterByPredicate([&](const FClub& C) { return C.Player == From; });
	if (From == To || !Had.Num()) return;
	Clear(From);
	for (FClub C : Had)
	{
		if (Find(To, C.Code)) continue;
		C.Player = To;
		Save(C);
	}
}

double otg::calibration::CarryYd(const FString& Player, const FString& Code)
{
	const otg::clubs::FClub* K = otg::clubs::Find(Code);
	if (!K || K->CarryYd <= 0) return 0;
	const FClub *Longer = nullptr, *Shorter = nullptr;
	double LongYd = 0, ShortYd = 0;
	for (const FClub& C : All())
	{
		if (C.Player != Player) continue;
		if (C.Code == Code) return C.CarryM() * 1.0936133;
		const otg::clubs::FClub* X = otg::clubs::Find(C.Code);
		if (!X || X->CarryYd <= 0) continue;
		if (X->CarryYd > K->CarryYd) { if (!Longer || X->CarryYd < LongYd) { Longer = &C; LongYd = X->CarryYd; } }
		else if (!Shorter || X->CarryYd > ShortYd) { Shorter = &C; ShortYd = X->CarryYd; }
	}
	auto Share = [](const FClub* C, double Typical) { return C->CarryM() * 1.0936133 / Typical; };
	double By = 1;
	if (Longer && Shorter) By = FMath::Lerp(Share(Shorter, ShortYd), Share(Longer, LongYd), (K->CarryYd - ShortYd) / (LongYd - ShortYd));
	else if (Longer) By = Share(Longer, LongYd);
	else if (Shorter) By = Share(Shorter, ShortYd);
	return K->CarryYd * By;
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGCalibrationTest, "OpenTeeGolf.Round.Calibration", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOTGCalibrationTest::RunTest(const FString&)
{
	using namespace otg::calibration;
	const FString Me = TEXT("calibration-test-player");
	const int32 Others = otg::gamehistory::Raw().Num();
	const int32 Games = otg::gamehistory::List().Num();
	auto Made = [&](const TCHAR* Code, double Times) {
		const otg::clubs::FClub* K = otg::clubs::Find(Code);
		FClub C;
		C.Player = Me; C.Code = Code; C.When = FDateTime(2026, 12, 31, 12, 0, 0);
		for (int32 i = 0; i < 5; i++)
		{
			FSwing S;
			S.Mph = K->Mph * Times * (1 + (i - 2) * 0.01); S.Vla = K->Vla; S.Back = K->Spin; S.Hla = i - 2;
			Fly(S);
			C.Swings.Add(S);
		}
		return C;
	};
	// a mishit and a misread shot left out, wherever they come
	TArray<FSwing> Five = Made(TEXT("I7"), 1).Swings;
	TestEqual(TEXT("All good"), Good(Five).Num(), 5);
	FSwing Fat = Five[2], Far = Five[2];
	Fat.CarryM *= 0.5; Far.CarryM *= 1.6;
	TestEqual(TEXT("Fat first"), Good({ Fat, Five[0] }).Num(), 1);
	Five.Insert(Fat, 0); Five.Add(Far);
	TestEqual(TEXT("Two left out"), Good(Five).Num(), 5);

	// (none yet: the typical carry)
	const double Typical = otg::clubs::Find(TEXT("I7"))->CarryYd;
	TestEqual(TEXT("Typical"), CarryYd(Me, TEXT("I7")), Typical);
	Save(Made(TEXT("I5"), 0.9));
	Save(Made(TEXT("I9"), 0.9));
	TestEqual(TEXT("Two kept, though made at one time"), otg::gamehistory::Raw().Num(), Others + 2);
	TestEqual(TEXT("Not range games"), otg::gamehistory::List().Num(), Games);
	TestNotNull(TEXT("Read back"), Find(Me, TEXT("I5")));
	TestTrue(TEXT("Where they land, left to right"), Find(Me, TEXT("I5"))->Swings[0].OffM < Find(Me, TEXT("I5"))->Swings[4].OffM - 3);
	const double I5 = CarryYd(Me, TEXT("I5")), I7 = CarryYd(Me, TEXT("I7")), I9 = CarryYd(Me, TEXT("I9"));
	TestTrue(TEXT("Between them, and shorter than typical"), I5 > I7 && I7 > I9 && I7 < Typical * 0.95);
	Save(Made(TEXT("I5"), 0.8));
	TestEqual(TEXT("Again: in the old one's place"), otg::gamehistory::Raw().Num(), Others + 2);
	TestTrue(TEXT("Shorter now"), CarryYd(Me, TEXT("I5")) < I5 - 5);

	// the caddie: the club as calibrated, near enough, and its spread
	const otg::caddie::FBag Bag = otg::caddie::BuildBag(Me, nullptr, FString(), { TEXT("I5"), TEXT("I7"), TEXT("I9") });
	const otg::caddie::FClub* C5 = Bag.Find(TEXT("I5"));
	TestNotNull(TEXT("The caddie's 5 iron"), C5);
	if (C5)
	{
		TestTrue(FString::Printf(TEXT("Carries what was calibrated (%.1f, %.1f)"), C5->CarryM * 1.0936133, CarryYd(Me, TEXT("I5"))), FMath::Abs(C5->CarryM * 1.0936133 - CarryYd(Me, TEXT("I5"))) < 4);
		TestTrue(TEXT("Its landing pattern"), C5->Overall.Ready() && C5->bCalibrated);
	}
	// moved to another player, then cleared
	Move(Me, Me + TEXT("2"));
	TestFalse(TEXT("Moved from"), Any(Me));
	TestTrue(TEXT("Moved to"), Any(Me + TEXT("2")));
	Clear(Me + TEXT("2"));
	TestEqual(TEXT("As it was"), otg::gamehistory::Raw().Num(), Others);
	if (!Others) otg::gamehistory::Clear();   // (no file left where there was none)
	return true;
}
#endif
