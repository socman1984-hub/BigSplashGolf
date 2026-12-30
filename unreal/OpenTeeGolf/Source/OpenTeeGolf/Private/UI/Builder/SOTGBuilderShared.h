// Small helpers shared by the course builder's files (the course helper, the map's zoom limits).
// Private to UI/Builder.

#pragma once

#include "UI/Builder/SOTGCourseBuilder.h"
#include "UI/OTGUi.h"
#include "Course/OTGTextures.h"
#include "Course/OTGCourseSubsystem.h"
#include "App/OTGHelperSubsystem.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
using namespace otg::ui;

namespace
{
	UGameInstance* GI()
	{
		return GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetGameInstance() : nullptr;
	}
	UOTGHelperSubsystem* HelperSub() { UGameInstance* G = GI(); return G ? G->GetSubsystem<UOTGHelperSubsystem>() : nullptr; }
	constexpr double MinZoom = 2, MaxZoom = 18;
	constexpr int32 MaxTiles = 400, MaxAsking = 8;
	// A course's build as a bar, How being how far it is, 0..1. What's done glows slowly while Going: it's seen to be
	// working through a step that takes a while
	inline TSharedRef<SWidget> BuildBar(TFunction<float()> How, TFunction<bool()> Going, float Wide, const FLinearColor& Colour)
	{
		static const FSlateRoundedBoxBrush Round(FLinearColor::White, 3.f);
		return SNew(SBox).HeightOverride(6).WidthOverride(Wide)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Round).BorderBackgroundColor(FLinearColor(1, 1, 1, 0.15f))]
			+ SOverlay::Slot().HAlign(HAlign_Left)[SNew(SBox).WidthOverride_Lambda([How, Wide]() { return FOptionalSize(FMath::Max(6.f, Wide * FMath::Clamp(How(), 0.f, 1.f))); })
				[SNew(SBorder).BorderImage(&Round).BorderBackgroundColor_Lambda([Going, Colour]() {
					return FSlateColor(Going() ? Colour.CopyWithNewOpacity(0.78f + 0.22f * float(FMath::Sin(FPlatformTime::Seconds() * 3.0))) : Colour); })]]
		];
	}
	FString OsmTypeName(const FString& T) { return T == TEXT("n") ? FString(TEXT("node")) : T == TEXT("w") ? FString(TEXT("way")) : T == TEXT("r") ? FString(TEXT("relation")) : T; }
}
