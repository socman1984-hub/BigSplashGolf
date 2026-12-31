// The ball the player really hits: see OTGPracticeBall.h.

#include "App/OTGPracticeBall.h"

#include "LaunchMonitor/OTGLaunchMonitorTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"

namespace
{
	const TCHAR* BallSection = TEXT("OpenTeeGolf");

	float BallNumber(const TCHAR* Key)
	{
		float F = 0;
		if (GConfig) GConfig->GetFloat(BallSection, Key, F, GGameUserSettingsIni);
		return F;
	}
}

otg::practiceball::FAdjust otg::practiceball::Safe(double SpeedPct, double SpinPct)
{
	FAdjust A;
	if (FMath::IsFinite(SpeedPct)) A.SpeedPct = float(FMath::Clamp(SpeedPct, 0.0, double(MaxSpeedPct)));
	if (FMath::IsFinite(SpinPct)) A.SpinPct = float(FMath::Clamp(SpinPct, double(MinSpinPct), double(MaxSpinPct)));
	return A;
}

FString otg::practiceball::Kind()
{
	FString S;
	if (GConfig) GConfig->GetString(BallSection, TEXT("BallHit"), S, GGameUserSettingsIni);
	FParse::Value(FCommandLine::Get(), TEXT("ballhit="), S);   // (testing: two online games on one computer)
	return S == TEXT("foam") || S == TEXT("own") ? S : FString(TEXT("real"));
}

void otg::practiceball::SetKind(const FString& K)
{
	if (!GConfig) return;
	GConfig->SetString(BallSection, TEXT("BallHit"), *K, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

otg::practiceball::FAdjust otg::practiceball::Own() { return Safe(BallNumber(TEXT("BallHitSpeed")), BallNumber(TEXT("BallHitSpin"))); }

void otg::practiceball::SetOwn(const FAdjust& A)
{
	if (!GConfig) return;
	GConfig->SetFloat(BallSection, TEXT("BallHitSpeed"), A.SpeedPct, GGameUserSettingsIni);
	GConfig->SetFloat(BallSection, TEXT("BallHitSpin"), A.SpinPct, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

otg::practiceball::FAdjust otg::practiceball::Now()
{
	const FString K = Kind();
	return K == TEXT("foam") ? Safe(FoamSpeedPct, FoamSpinPct) : K == TEXT("own") ? Own() : FAdjust();
}

FString otg::practiceball::Says(const FAdjust& A)
{
	TArray<FString> L;
	if (A.SpeedPct != 0) L.Add(FString::Printf(TEXT("%+d%% ball speed"), FMath::RoundToInt(A.SpeedPct)));
	if (A.SpinPct != 0) L.Add(FString::Printf(TEXT("%+d%% spin"), FMath::RoundToInt(A.SpinPct)));
	return FString::Join(L, TEXT(", "));
}

FOTGShot otg::practiceball::AsReal(const FOTGShot& Read, const FAdjust& A)
{
	FOTGShot S = Read;
	if (!A.Any()) return S;
	// (no further than OTGToShot lets a reading go)
	const double Speed = 1 + A.SpeedPct / 100, Spin = 1 + A.SpinPct / 100;
	S.SpeedMph = FMath::Clamp(S.SpeedMph * Speed, 0.0, 240.0);
	S.BackSpin = FMath::Clamp(S.BackSpin * Spin, -4000.0, 15000.0);
	S.SideSpin = FMath::Clamp(S.SideSpin * Spin, -8000.0, 8000.0);
	S.TotalSpin = FMath::Clamp(S.TotalSpin * Spin, 0.0, 16000.0);
	if (S.EarlySpin >= 0) S.EarlySpin *= Spin;
	// (the club's own numbers are right as read; ball speed over club speed isn't. The monitor's own carry stays its own)
	if (S.Club.bValid && FMath::IsFinite(S.Club.SmashFactor) && Read.SpeedMph > 0) S.Club.SmashFactor *= S.SpeedMph / Read.SpeedMph;
	return S;
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGPracticeBallTest, "OpenTeeGolf.Round.PracticeBall", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOTGPracticeBallTest::RunTest(const FString&)
{
	using namespace otg::practiceball;
	FOTGShot Read;
	Read.SpeedMph = 80; Read.VLA = 18; Read.HLA = -2; Read.BackSpin = 5000; Read.SideSpin = 400; Read.TotalSpin = 5016; Read.SpinAxis = 4.6; Read.LmCarryYd = 90;
	Read.Club.bValid = true; Read.Club.SpeedMph = 80; Read.Club.SmashFactor = 1;
	const FOTGShot Same = AsReal(Read, FAdjust());
	TestEqual(TEXT("A real ball: as read"), Same.SpeedMph, 80.0);
	const FOTGShot Real = AsReal(Read, Safe(40, -10));
	TestEqual(TEXT("Speed"), Real.SpeedMph, 112.0, 0.01);
	TestEqual(TEXT("Back spin"), Real.BackSpin, 4500.0, 0.01);
	TestEqual(TEXT("Side spin"), Real.SideSpin, 360.0, 0.01);
	TestEqual(TEXT("Smash"), Real.Club.SmashFactor, 1.4, 0.01);
	TestTrue(TEXT("Angles, club speed and the monitor's carry left alone"), Real.VLA == 18 && Real.HLA == -2 && Real.SpinAxis == 4.6 && Real.Club.SpeedMph == 80 && Real.LmCarryYd == 90);
	Read.SpeedMph = 200;
	TestEqual(TEXT("Never a runaway"), AsReal(Read, Safe(100, 0)).SpeedMph, 240.0);
	const FAdjust Bad = Safe(NAN, 900), Less = Safe(-30, -90);
	TestTrue(TEXT("Bad numbers kept in"), Bad.SpeedPct == 0 && Bad.SpinPct == MaxSpinPct && Less.SpeedPct == 0 && Less.SpinPct == MinSpinPct);
	TestEqual(TEXT("In words"), Says(Safe(40, -10)), FString(TEXT("+40% ball speed, -10% spin")));
	TestTrue(TEXT("A real ball says nothing"), Says(FAdjust()).IsEmpty());
	return true;
}
#endif
