// See OTGPictureSettings.h.

#include "UI/Menus/OTGPictureSettings.h"

#include "App/OTGMonitor.h"
#include "App/OTGPrefs.h"
#include "App/OTGQuality.h"
#include "App/OTGVideoMemory.h"
#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "Kismet/KismetSystemLibrary.h"
#include "UI/OTGUi.h"
#include "World/OTGRuntimeCourse.h"

using namespace otg::ui;

namespace
{
	UGameUserSettings* PictureUser() { return GEngine ? GEngine->GetGameUserSettings() : nullptr; }
	// (a row with its dropdown: Pick nothing when it's locked)
	otg::picture::FRow PictureRow(const TCHAR* Label, const TCHAR* About, const TArray<FString>& Keys, const FString& Now,
		TFunction<FString(const FString&)> Name, TFunction<void(const FString&)> Pick, bool bEnabled = true)
	{
		if (!bEnabled) Pick = [](const FString&) {};
		return { Label, About, Dropdown(Keys, Now, Name, Pick, 14), Pick, bEnabled };
	}
	void PictureApply(UGameUserSettings* GS) { GS->ApplySettings(false); GS->SaveSettings(); }
}

void otg::picture::SetQuality(int32 Level)
{
	UGameUserSettings* GS = PictureUser();
	if (!GS) return;
	// (a quality level sets the render resolution to 100% too: kept as chosen)
	float N, Keep, Lo, Hi;
	GS->GetResolutionScaleInformationEx(N, Keep, Lo, Hi);
	GS->SetOverallScalabilityLevel(FMath::Clamp(Level, 0, 3));
	GS->SetResolutionScaleValueEx(Keep);
	PictureApply(GS);
	AOTGRuntimeCourse::QualityChanged();
}

TArray<otg::picture::FRow> otg::picture::ScreenRows(TFunction<void()> Changed)
{
	TArray<FRow> Rows;
	UGameUserSettings* GS = PictureUser();
	if (!GS) return Rows;
	const EWindowMode::Type Mode = GS->GetFullscreenMode();
	Rows.Add(PictureRow(TEXT("Display mode"), TEXT("Borderless is quickest to switch away from; full screen can run a little faster."),
		{ TEXT("borderless"), TEXT("full"), TEXT("window") },
			Mode == EWindowMode::Fullscreen ? TEXT("full") : Mode == EWindowMode::Windowed ? TEXT("window") : TEXT("borderless"),
			[](const FString& M) { return FString(M == TEXT("full") ? TEXT("Full screen") : M == TEXT("window") ? TEXT("In a window") : TEXT("Full screen (borderless)")); },
			[GS, Changed](const FString& M) { GS->SetFullscreenMode(M == TEXT("full") ? EWindowMode::Fullscreen : M == TEXT("window") ? EWindowMode::Windowed : EWindowMode::WindowedFullscreen); PictureApply(GS); Changed(); }));
	// (the monitor the course shows on: a projector, say, every time)
	TArray<FString> MonLabels;
	const TArray<FString> Mons = otg::monitor::Choices(MonLabels);
	Rows.Add(PictureRow(TEXT("Monitor"), TEXT("Where the course shows. Pick your projector and the game opens on it every time."),
		Mons, otg::monitor::Chosen(), [Mons, MonLabels](const FString& V) { const int32 i = Mons.Find(V); return MonLabels.IsValidIndex(i) ? MonLabels[i] : V; },
			[Changed](const FString& V) { otg::monitor::Choose(V); Changed(); }));
	// (the screen's own sizes, biggest first)
	TArray<FIntPoint> Sizes;
	UKismetSystemLibrary::GetSupportedFullscreenResolutions(Sizes);
	if (const FIntPoint Own = otg::monitor::CurrentSize(); Own.X > 0) Sizes.AddUnique(Own);   // (the monitor it's on may not be the main one)
	Sizes.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X * A.Y > B.X * B.Y; });
	auto Name = [](const FIntPoint& S) { return FString::Printf(TEXT("%d x %d"), S.X, S.Y); };
	TArray<FString> Res;
	for (const FIntPoint& S : Sizes) if (S.X >= 1280 && Res.Num() < 10) Res.AddUnique(Name(S));
	const FString NowRes = Name(GS->GetScreenResolution());
	Res.AddUnique(NowRes);
	Rows.Add(PictureRow(TEXT("Resolution"), TEXT("Your screen's own size is the sharpest."),
		Res, NowRes, nullptr, [GS, Changed](const FString& R) {
			FString X, Y;
			if (R.Split(TEXT(" x "), &X, &Y)) { GS->SetScreenResolution(FIntPoint(FCString::Atoi(*X), FCString::Atoi(*Y))); PictureApply(GS); Changed(); }
		}));
	return Rows;
}

TArray<otg::picture::FRow> otg::picture::QualityRows(TFunction<void()> Changed, bool bInRound)
{
	TArray<FRow> Rows;
	UGameUserSettings* GS = PictureUser();
	if (!GS) return Rows;
	const int32 Level = otg::quality::Level(*GS);
	const bool bCartoon = otg::prefs::Cartoon();
	const bool bLocked = bInRound && bCartoon;
	TArray<FString> Q;
	if (!bInRound || bCartoon) Q.Add(TEXT("cartoon"));
	if (!bInRound || !bCartoon) Q.Append({ TEXT("0"), TEXT("1"), TEXT("2"), TEXT("3") });
	if (Level < 0 && !bCartoon) Q.Add(TEXT("custom"));
	const FString NowQ = bCartoon ? FString(TEXT("cartoon")) : Level < 0 ? FString(TEXT("custom")) : FString::FromInt(Level);
	const TCHAR* About = bInRound
		? bCartoon ? TEXT("This course was opened in Simple (cartoon). To change these, pick another graphics quality in the main menu's Settings, then open the course again.")
			: TEXT("Lower it if the game runs slowly. The distant trees change the next time you open a course.")
		: bCartoon ? TEXT("Simple (cartoon): flat colors, no grass blades or ground mist, still water. For slow PCs; it shows from the next course you open.")
		: Level < 0 ? TEXT("Custom: shadows, effects, foliage and view distance are at different levels. Pick one to set them all the same.")
		: TEXT("Lower it if the game runs slowly: grass, trees and shadows cost the most. Simple (cartoon) is for slow PCs.");
	Rows.Add(PictureRow(TEXT("Graphics quality"), About, Q, NowQ,
		[](const FString& V) {
			if (V == TEXT("cartoon")) return FString(TEXT("Simple (cartoon)"));
			if (V == TEXT("custom")) return FString(TEXT("Custom (mixed)"));
			const TCHAR* Names[] = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic") };
			return FString(Names[FMath::Clamp(FCString::Atoi(*V), 0, 3)]);
		},
		[Changed, bInRound](const FString& V) {
			const bool bC = V == TEXT("cartoon");
			if (V == TEXT("custom") || (bInRound && bC)) return;
			otg::prefs::SetCartoon(bC);
			SetQuality(bC ? 0 : FCString::Atoi(*V));
			Changed();
		}, !bLocked));
	// render resolution: the picture drawn smaller and sharpened up to the screen (TSR) - the
	// biggest single saving, most of the cost is per pixel
	float N, Now, Lo, Hi;
	GS->GetResolutionScaleInformationEx(N, Now, Lo, Hi);
	TArray<FString> Sc = { TEXT("100"), TEXT("85"), TEXT("75"), TEXT("67") };
	const FString NowSc = FString::FromInt(FMath::RoundToInt(Now));
	Sc.AddUnique(NowSc);
	Rows.Add(PictureRow(TEXT("Render resolution"), bLocked ? TEXT("") : TEXT("Below 100% the game draws fewer pixels and sharpens them up to your screen: much faster, a little softer. 75% suits most PCs."),
		Sc, NowSc, [](const FString& V) { return V == TEXT("100") ? FString(TEXT("Native (100%)")) : V + TEXT("%"); },
			[GS, Changed](const FString& V) { GS->SetResolutionScaleValueEx(FCString::Atof(*V)); PictureApply(GS); Changed(); }, !bLocked));
	Rows.Add(PictureRow(TEXT("Video memory"), bLocked ? TEXT("") : bInRound ? TEXT("Lower it if your graphics card runs short. It fully applies from the next course you open.")
			: TEXT("Lower it if your graphics card runs short, or shares its memory with your launch monitor's program. Shadows, light and textures get a little softer. Changes fully apply from the next course you open."),
		otg::vram::Keys(), otg::vram::Key(), [](const FString& V) { return otg::vram::Label(V); },
			[Changed](const FString& V) { otg::vram::Set(V); Changed(); }, !bLocked));
	return Rows;
}
