// See OTGClubs.h.

#include "Round/OTGClubs.h"
#include "Physics/OTGBallPhysics.h"
#include "App/OTGOnlineBackup.h"
#include "Misc/ConfigCacheIni.h"

namespace
{
	const TCHAR* BagSection = TEXT("OpenTeeGolf.Bags");
	FString BagKey(const FString& Player) { return Player.IsEmpty() ? FString(TEXT("all")) : Player; }

	// (in All's order, each once, only clubs there are, the putter last; empty with nothing but the putter)
	TArray<FString> BagTidy(const TArray<FString>& Codes)
	{
		TArray<FString> Out;
		for (const otg::clubs::FClub& C : otg::clubs::All())
			if (C.Group != otg::clubs::EGroup::Putter && Codes.Contains(C.Code)) Out.Add(C.Code);
		if (Out.Num()) Out.Add(TEXT("PT"));
		return Out;
	}
	TArray<FString> BagRead(const FString& Player)
	{
		FString S;
		if (!GConfig || !GConfig->GetString(BagSection, *BagKey(Player), S, GGameUserSettingsIni)) return {};
		TArray<FString> Codes;
		S.ParseIntoArray(Codes, TEXT(","));
		return BagTidy(Codes);
	}
}

const TArray<otg::clubs::FClub>& otg::clubs::All()
{
	// (the clubs outside the standard bag sit on the line between its own: a 3 hybrid between the 5 wood
	// and the 4 hybrid. The wedges by their loft too - L55, a 55 degree - for a set that isn't pitching, gap, sand
	// and lob: those are about 46, 52, 56 and 60)
	static const TArray<FClub> L = {
		{ TEXT("DR"), TEXT("Driver"), 230, 150, 11, 2600, EGroup::Wood },
		{ TEXT("MD"), TEXT("Mini Driver"), 222, 146, 11.5, 3000, EGroup::Wood },
		{ TEXT("W2"), TEXT("2 Wood"), 218.5, 144, 11.8, 3250, EGroup::Wood },
		{ TEXT("W3"), TEXT("3 Wood"), 215, 142, 12, 3500, EGroup::Wood },
		{ TEXT("H1"), TEXT("1 Hybrid"), 211, 140.5, 12.2, 3700, EGroup::Hybrid },
		{ TEXT("W4"), TEXT("4 Wood"), 207, 139, 12.5, 3850, EGroup::Wood },
		{ TEXT("H2"), TEXT("2 Hybrid"), 204, 137.5, 12.5, 4000, EGroup::Hybrid },
		{ TEXT("I1"), TEXT("1 Iron"), 202, 136.7, 12.7, 4100, EGroup::Iron },
		{ TEXT("W5"), TEXT("5 Wood"), 200, 136, 13, 4200, EGroup::Wood },
		{ TEXT("I2"), TEXT("2 Iron"), 198, 135, 13, 4250, EGroup::Iron },
		{ TEXT("H3"), TEXT("3 Hybrid"), 196, 134, 13.5, 4300, EGroup::Hybrid },
		{ TEXT("W7"), TEXT("7 Wood"), 193, 132.5, 14, 4450, EGroup::Wood },
		{ TEXT("H4"), TEXT("4 Hybrid"), 190, 131, 14, 4500, EGroup::Hybrid },
		{ TEXT("I3"), TEXT("3 Iron"), 188, 130, 14, 4550, EGroup::Iron },
		{ TEXT("W9"), TEXT("9 Wood"), 184, 128, 14.5, 4700, EGroup::Wood },
		{ TEXT("I4"), TEXT("4 Iron"), 180, 126, 14, 4800, EGroup::Iron },
		{ TEXT("H5"), TEXT("5 Hybrid"), 178, 125, 14.5, 4900, EGroup::Hybrid },
		{ TEXT("WB"), TEXT("11 Wood"), 175, 123.5, 14.7, 5050, EGroup::Wood },
		{ TEXT("I5"), TEXT("5 Iron"), 170, 121, 15, 5300, EGroup::Iron },
		{ TEXT("H6"), TEXT("6 Hybrid"), 168, 120, 15.5, 5450, EGroup::Hybrid },
		{ TEXT("I6"), TEXT("6 Iron"), 160, 116, 16, 6000, EGroup::Iron },
		{ TEXT("H7"), TEXT("7 Hybrid"), 158, 115, 16.5, 6150, EGroup::Hybrid },
		{ TEXT("I7"), TEXT("7 Iron"), 150, 110, 17, 6900, EGroup::Iron },
		{ TEXT("H8"), TEXT("8 Hybrid"), 147, 108.5, 17.7, 7150, EGroup::Hybrid },
		{ TEXT("I8"), TEXT("8 Iron"), 140, 105, 19, 7800, EGroup::Iron },
		{ TEXT("H9"), TEXT("9 Hybrid"), 137, 103.5, 19.7, 8050, EGroup::Hybrid },
		{ TEXT("I9"), TEXT("9 Iron"), 130, 100, 21, 8600, EGroup::Iron },
		{ TEXT("PW"), TEXT("Pitching Wedge"), 118, 95, 24, 9300, EGroup::Wedge },
		{ TEXT("L46"), TEXT("46° Wedge"), 117, 94.4, 24.2, 9340, EGroup::Wedge },
		{ TEXT("L47"), TEXT("47° Wedge"), 115, 93.3, 24.6, 9410, EGroup::Wedge },
		{ TEXT("L48"), TEXT("48° Wedge"), 113, 92.1, 25.1, 9480, EGroup::Wedge },
		{ TEXT("AW"), TEXT("Approach Wedge"), 111, 91, 25.5, 9550, EGroup::Wedge },
		{ TEXT("L49"), TEXT("49° Wedge"), 110, 90.3, 25.8, 9590, EGroup::Wedge },
		{ TEXT("L50"), TEXT("50° Wedge"), 109, 89.7, 26.0, 9630, EGroup::Wedge },
		{ TEXT("L51"), TEXT("51° Wedge"), 107, 88.3, 26.5, 9720, EGroup::Wedge },
		{ TEXT("GW"), TEXT("Gap Wedge"), 105, 87, 27, 9800, EGroup::Wedge },
		{ TEXT("L52"), TEXT("52° Wedge"), 104, 86.3, 27.2, 9810, EGroup::Wedge },
		{ TEXT("L53"), TEXT("53° Wedge"), 101, 84.1, 27.8, 9850, EGroup::Wedge },
		{ TEXT("L54"), TEXT("54° Wedge"), 98, 81.9, 28.4, 9890, EGroup::Wedge },
		{ TEXT("L55"), TEXT("55° Wedge"), 94, 78.9, 29.2, 9950, EGroup::Wedge },
		{ TEXT("SW"), TEXT("Sand Wedge"), 90, 76, 30, 10000, EGroup::Wedge },
		{ TEXT("L56"), TEXT("56° Wedge"), 89, 75.4, 30.2, 10020, EGroup::Wedge },
		{ TEXT("L57"), TEXT("57° Wedge"), 85, 73.0, 31.0, 10120, EGroup::Wedge },
		{ TEXT("L58"), TEXT("58° Wedge"), 80, 70.0, 32.0, 10250, EGroup::Wedge },
		{ TEXT("L59"), TEXT("59° Wedge"), 75, 67.0, 33.0, 10380, EGroup::Wedge },
		{ TEXT("LW"), TEXT("Lob Wedge"), 70, 64, 34, 10500, EGroup::Wedge },
		{ TEXT("L60"), TEXT("60° Wedge"), 69, 63.4, 34.2, 10520, EGroup::Wedge },
		{ TEXT("L61"), TEXT("61° Wedge"), 65, 60.9, 34.9, 10580, EGroup::Wedge },
		{ TEXT("L62"), TEXT("62° Wedge"), 61, 58.5, 35.7, 10650, EGroup::Wedge },
		{ TEXT("L63"), TEXT("63° Wedge"), 57, 56.0, 36.6, 10720, EGroup::Wedge },
		{ TEXT("L64"), TEXT("64° Wedge"), 53, 53.5, 37.5, 10800, EGroup::Wedge },
		{ TEXT("PT"), TEXT("Putter"), 0, 0, 0, 0, EGroup::Putter },
	};
	return L;
}

int32 otg::clubs::Index(const FString& Code)
{
	return All().IndexOfByPredicate([&](const FClub& C) { return Code == C.Code; });
}

const otg::clubs::FClub* otg::clubs::Find(const FString& Code)
{
	const int32 I = Index(Code);
	return I == INDEX_NONE ? nullptr : &All()[I];
}

bool otg::clubs::IsLong(const FString& Code)
{
	const FClub* C = All().FindByPredicate([&](const FClub& X) { return Code == X.Code || Code == X.Name; });
	return !C || C->Group == EGroup::Wood || (C->Group == EGroup::Hybrid && C->CarryYd >= 165) || (C->Group == EGroup::Iron && C->CarryYd >= 175);
}

int32 otg::clubs::Loft(const FString& Code)
{
	return Code.Len() == 3 && Code[0] == TEXT('L') ? FCString::Atoi(*Code + 1) : 0;
}

FString otg::clubs::Plain(const FString& Code)
{
	if (const int32 L = Loft(Code)) return L < 49 ? TEXT("PW") : L < 54 ? TEXT("GW") : L < 58 ? TEXT("SW") : TEXT("LW");
	static const TMap<FString, FString> Near = { { TEXT("W2"), TEXT("W3") }, { TEXT("WB"), TEXT("W9") }, { TEXT("H1"), TEXT("H2") }, { TEXT("H8"), TEXT("H7") },
		{ TEXT("H9"), TEXT("H7") }, { TEXT("I1"), TEXT("I2") } };
	const FString* N = Near.Find(Code);
	return N ? *N : Code;
}

const TArray<FString>& otg::clubs::Standard()
{
	static const TArray<FString> L = { TEXT("DR"), TEXT("W3"), TEXT("W5"), TEXT("H4"), TEXT("I4"), TEXT("I5"), TEXT("I6"), TEXT("I7"),
		TEXT("I8"), TEXT("I9"), TEXT("PW"), TEXT("GW"), TEXT("SW"), TEXT("LW"), TEXT("PT") };
	return L;
}

TArray<FString> otg::clubs::Bag(const FString& Player)
{
	TArray<FString> B;
	if (!Player.IsEmpty()) B = BagRead(Player);
	if (!B.Num()) B = BagRead(FString());
	return B.Num() ? B : Standard();
}

bool otg::clubs::HasOwn(const FString& Player) { return !Player.IsEmpty() && BagRead(Player).Num() > 0; }

bool otg::clubs::Kept(const FString& Player, FString& Codes)
{
	Codes = FString::Join(BagRead(Player), TEXT(","));
	return !Codes.IsEmpty();
}

void otg::clubs::SetBag(const FString& Player, const TArray<FString>& Codes)
{
	const TArray<FString> B = BagTidy(Codes);
	if (!GConfig || !B.Num()) return;
	GConfig->SetString(BagSection, *BagKey(Player), *FString::Join(B, TEXT(",")), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
	otg::backup::Changed();
}

void otg::clubs::ClearBag(const FString& Player)
{
	if (!GConfig) return;
	GConfig->RemoveKey(BagSection, *BagKey(Player), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
	otg::backup::Deleted(TEXT("bag"), BagKey(Player));
}

FString otg::clubs::Nearest(const TArray<FString>& Codes, double Yards)
{
	const FClub* Best = nullptr;
	for (const FString& Code : Codes)
		if (const FClub* C = Find(Code); C && C->Group != EGroup::Putter && (!Best || FMath::Abs(C->CarryYd - Yards) < FMath::Abs(Best->CarryYd - Yards))) Best = C;
	return Best ? FString(Best->Code) : FString(TEXT("I7"));
}

double otg::clubs::PartSpin(double FullSpin, double Share)
{
	return FullSpin * FMath::Pow(FMath::Clamp(Share, 0.0, 1.0), 0.9);
}

namespace
{
	struct FBallPos { const TCHAR* Name; double Mph, Vla, Spin; };
	const FBallPos BallPoses[] = {
		{ TEXT("well back in your stance"), 1.02, 0.66, 0.88 }, { TEXT("back in your stance"), 1.01, 0.83, 0.94 },
		{ TEXT(""), 1, 1, 1 },
		{ TEXT("forward in your stance"), 0.97, 1.16, 1.03 }, { TEXT("well forward in your stance"), 0.93, 1.34, 1.05 },
	};
	const FBallPos& BallPosAt(int32 Pos) { return BallPoses[FMath::Clamp(Pos, -otg::clubs::BallPosMost, otg::clubs::BallPosMost) + otg::clubs::BallPosMost]; }

	// (a level green all the way)
	struct FLevelGreen : otg::Course
	{
		virtual double HeightAt(double, double) const override { return 0; }
		virtual otg::V3 NormalAt(double, double) const override { return otg::V3{ 0, 1, 0 }; }
		virtual otg::Surface SurfaceAt(double, double) const override { return otg::Surface::Green; }
	};
}

void otg::clubs::AtBallPos(int32 Pos, double& Mph, double& Vla, double& Spin)
{
	const FBallPos& P = BallPosAt(Pos);
	Mph *= P.Mph;
	Vla *= P.Vla;
	Spin *= P.Spin;
}

const TCHAR* otg::clubs::BallPosName(int32 Pos) { return BallPosAt(Pos).Name; }

double otg::clubs::PowerFor(const FClub& C, int32 Pos, double Yards, double Boost, double Wet, double Stimp)
{
	static const FLevelGreen Green;
	otg::ShotOptions O;
	O.wet = Wet;
	O.stimp = Stimp;
	auto Finish = [&](double Power) {
		const double Share = FMath::Sqrt(Power);
		otg::Shot S;
		S.speedMph = C.Mph * Share * Boost;
		S.vla = C.Vla;
		S.backSpin = PartSpin(C.Spin, Share);
		AtBallPos(Pos, S.speedMph, S.vla, S.backSpin);
		return otg::SimulateShot(Green, otg::V3{ 0, 0, 0 }, S, O).total * 1.09361;
	};
	if (Finish(1) <= Yards) return 1;
	double Lo = LeastPower, Hi = 1;
	for (int32 k = 0; k < 12; k++)
	{
		const double Mid = (Lo + Hi) / 2;
		(Finish(Mid) < Yards ? Lo : Hi) = Mid;
	}
	return (Lo + Hi) / 2;
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Round/OTGCaddie.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGClubsTest, "OpenTeeGolf.Round.Clubs",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOTGClubsTest::RunTest(const FString&)
{
	using namespace otg::clubs;
	// each club flies shorter than the one before it - as listed, and as its typical strike really flies
	double LastYd = 1000, LastM = 1000;
	for (const FClub& C : All())
	{
		TestEqual(TEXT("Codes are single"), Index(C.Code), int32(&C - All().GetData()));
		if (C.Group == EGroup::Putter) continue;
		otg::caddie::FClub K;
		K.Mph = C.Mph; K.Vla = C.Vla; K.BackSpin = C.Spin;
		double Carry = 0, Total = 0;
		otg::caddie::Stock(otg::caddie::Strike(K, otg::caddie::FForm()), Carry, Total);
		AddInfo(FString::Printf(TEXT("%s: %.0f yd listed, %.1f yd flown"), C.Name, C.CarryYd, Carry * 1.09361));
		TestTrue(FString::Printf(TEXT("%s listed shorter than the last"), C.Name), C.CarryYd < LastYd);
		TestTrue(FString::Printf(TEXT("%s flies shorter than the last"), C.Name), Carry < LastM);
		LastYd = C.CarryYd; LastM = Carry;
	}
	// the ball back in the stance flies lower and runs more, forward higher and less, on full shots and chips
	struct FLevel : otg::Course
	{
		virtual double HeightAt(double, double) const override { return 0; }
		virtual otg::V3 NormalAt(double, double) const override { return otg::V3{ 0, 1, 0 }; }
		virtual otg::Surface SurfaceAt(double, double) const override { return otg::Surface::Green; }
	} Level;
	for (const TCHAR* Code : { TEXT("I7"), TEXT("SW"), TEXT("LW") })
		for (const double Power : { 1.0, 0.1 })
		{
			double LastApex = -1, LastRun = 1e9;
			for (int32 Pos = -BallPosMost; Pos <= BallPosMost; Pos++)
			{
				const FClub& C = *Find(Code);
				otg::Shot S;
				S.speedMph = C.Mph * FMath::Sqrt(Power); S.vla = C.Vla; S.backSpin = PartSpin(C.Spin, FMath::Sqrt(Power));
				AtBallPos(Pos, S.speedMph, S.vla, S.backSpin);
				const otg::ShotResult R = otg::SimulateShot(Level, otg::V3{ 0, 0, 0 }, S, otg::ShotOptions());
				AddInfo(FString::Printf(TEXT("%s at %.0f%%, ball %+d: carry %.1f yd, run %.1f ft, apex %.1f ft"), C.Name, Power * 100, Pos, R.carry * 1.09361, (R.total - R.carry) * 3.28084, R.apex * 3.28084));
				TestTrue(FString::Printf(TEXT("%s ball %+d: higher than farther back"), C.Name, Pos), R.apex > LastApex);
				TestTrue(FString::Printf(TEXT("%s ball %+d: runs less than farther back"), C.Name, Pos), R.total - R.carry < LastRun);
				LastApex = R.apex; LastRun = R.total - R.carry;
			}
		}
	// the power a shot needs: more for a longer one and less on firmer ground, and full when it's out of reach
	{
		const FClub& C = *Find(TEXT("SW"));
		TestTrue(TEXT("More power for longer"), PowerFor(C, 0, 10, 1, 0, 10) < PowerFor(C, 0, 30, 1, 0, 10));
		TestTrue(TEXT("Less on firm ground"), PowerFor(C, 0, 20, 1, -1, 10) < PowerFor(C, 0, 20, 1, 0, 10));
		TestEqual(TEXT("Out of reach: a full swing"), PowerFor(C, 0, 200, 1, 0, 10), 1.0);
	}
	// a player's own bag, kept in order with the putter, and gone again
	const FString Me = TEXT("test-otg-clubs");
	ClearBag(Me);
	TestFalse(TEXT("None of their own"), HasOwn(Me));
	SetBag(Me, { TEXT("SW"), TEXT("H3"), TEXT("??"), TEXT("DR"), TEXT("H3") });
	TestEqual(TEXT("Tidied"), FString::Join(Bag(Me), TEXT(",")), FString(TEXT("DR,H3,SW,PT")));
	TestEqual(TEXT("Nearest carried"), Nearest(Bag(Me), 150), FString(TEXT("H3")));
	// (wedges by loft, and what a launch monitor is told each is)
	TestEqual(TEXT("A loft"), Loft(TEXT("L55")), 55);
	TestEqual(TEXT("The lob wedge has none"), Loft(TEXT("LW")), 0);
	SetBag(Me, { TEXT("L60"), TEXT("L55"), TEXT("PW"), TEXT("DR") });
	TestEqual(TEXT("Lofts in order"), FString::Join(Bag(Me), TEXT(",")), FString(TEXT("DR,PW,L55,L60,PT")));
	const TArray<FString> Known = { TEXT("DR"), TEXT("MD"), TEXT("W3"), TEXT("W4"), TEXT("W5"), TEXT("W7"), TEXT("W9"), TEXT("H2"), TEXT("H3"), TEXT("H4"), TEXT("H5"), TEXT("H6"), TEXT("H7"),
		TEXT("I2"), TEXT("I3"), TEXT("I4"), TEXT("I5"), TEXT("I6"), TEXT("I7"), TEXT("I8"), TEXT("I9"), TEXT("PW"), TEXT("AW"), TEXT("GW"), TEXT("SW"), TEXT("LW"), TEXT("PT") };
	for (const FClub& C : All()) TestTrue(FString::Printf(TEXT("%s: one the launch monitors know"), C.Name), Known.Contains(Plain(C.Code)));
	TestTrue(TEXT("Long"), IsLong(TEXT("DR")) && IsLong(TEXT("4 Iron")) && IsLong(TEXT("H5")));
	TestFalse(TEXT("Not long"), IsLong(TEXT("I5")) || IsLong(TEXT("L55")) || IsLong(TEXT("SW")) || IsLong(TEXT("H9")));
	SetBag(Me, { TEXT("SW"), TEXT("H3"), TEXT("DR") });
	SetBag(Me, { TEXT("PT") });
	TestEqual(TEXT("A putter alone isn't kept"), Bag(Me).Num(), 4);
	const auto Caddie = otg::caddie::BuildBag(Me);
	TestEqual(TEXT("The caddie has only these"), Caddie.Clubs.Num(), 3);
	ClearBag(Me);
	TestFalse(TEXT("Gone"), HasOwn(Me));
	return true;
}
#endif
