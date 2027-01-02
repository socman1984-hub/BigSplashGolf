// Pluggable course-rendering interface for external Unreal Engine plugins.
// Pure header-only IModularFeature contract: when no rendering plugin is registered
// (or when launched with -novisualplugin), GetOTGVisualsProvider() returns nullptr and
// OpenTeeGolf runs 100% stock with zero overhead.
//
// External plugins register an IOTGVisualsProvider implementation during StartupModule()
// (typically LoadingPhase "PreDefault" or "PostConfigInit") via:
//   IModularFeatures::Get().RegisterModularFeature(IOTGVisualsProvider::FeatureName(), &Provider);

#pragma once

#include "CoreMinimal.h"
#include "Features/IModularFeature.h"
#include "Features/IModularFeatures.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

class AActor;
class APostProcessVolume;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UWorld;

struct FOTGVisualsCourseContext
{
	UWorld* World = nullptr;
	AActor* CourseActor = nullptr;
	FString CourseName;
	FString ExportDir;
	bool bCartoon = false;
	double LandCm = 0.0;
};

struct FOTGVisualsGrassRule
{
	FString Name;
	TArray<FString> Masks;
	bool bOn = true;
	bool bMown = false;
	float Density = 0.f;
	float DrawFrom = 0.f;
	float DrawTo = 0.f;
	float ScaleLo = 0.85f;
	float ScaleHi = 1.2f;
	float BladeWidth = 1.f;
	float Hue = 0.f;
	float Sat = 1.f;
	float Bright = 1.f;
};

struct FOTGVisualsTreeContext
{
	UWorld* World = nullptr;
	AActor* CourseActor = nullptr;
	FString CourseName;
	FString ExportDir;
	int32 TreeCount = 0;
};

struct FOTGVisualsLightingContext
{
	UWorld* World = nullptr;
	APostProcessVolume* LookVolume = nullptr;
	bool bCartoon = false;
	float SunElevationDeg = 45.f;
	float CloudCover = 0.f;
	bool bRaining = false;
};

class IOTGVisualsProvider : public IModularFeature
{
public:
	static FName FeatureName()
	{
		static const FName Name(TEXT("OTGVisualsProvider"));
		return Name;
	}

	virtual ~IOTGVisualsProvider() = default;

	// Return false to temporarily fall back to stock rendering (e.g. for live A/B toggling via CVar).
	virtual bool IsEnabled() const { return true; }

	// --- Ground & Bunkers ---

	// Return a replacement base ground material, or nullptr to keep stock M_CourseGround_Runtime.
	virtual UMaterialInterface* OverrideGroundBaseMaterial(const FOTGVisualsCourseContext& Context)
	{
		(void)Context;
		return nullptr;
	}

	// Apply custom scalar/vector/texture/RVT parameters after stock Course->SetPictures(GroundMat).
	virtual void ConfigureGroundMaterial(const FOTGVisualsCourseContext& Context, UMaterialInstanceDynamic* GroundMat)
	{
		(void)Context;
		(void)GroundMat;
	}

	// Return true if the plugin builds its own ground mesh tiles (skipping stock BuildGroundTiles).
	virtual bool OverrideBuildGroundTiles(const FOTGVisualsCourseContext& Context)
	{
		(void)Context;
		return false;
	}

	// Invoked after ground tiles finish building (e.g. for procedural 3D bunker lips, divots, or litter).
	virtual void OnGroundBuilt(const FOTGVisualsCourseContext& Context)
	{
		(void)Context;
	}

	// --- Grass & Foliage ---

	// Return true if the plugin owns grass spawning (skipping stock HISM grass initialization).
	virtual bool OverrideBuildGrass(const FOTGVisualsCourseContext& Context)
	{
		(void)Context;
		return false;
	}

	// Adjust procedural grass rules before stock instances are spawned.
	virtual void CustomizeGrassRules(const FString& CourseName, TArray<FOTGVisualsGrassRule>& Rules)
	{
		(void)CourseName;
		(void)Rules;
	}

	// Invoked after grass finishes building for the course.
	virtual void OnGrassBuilt(const FOTGVisualsCourseContext& Context)
	{
		(void)Context;
	}

	// --- Trees & Understory ---

	// Return true if the plugin builds its own trees (skipping stock tree placement).
	virtual bool OverrideBuildTrees(const FOTGVisualsCourseContext& Context)
	{
		(void)Context;
		return false;
	}

	// Invoked after procedural trees finish building for the course.
	virtual void OnTreesBuilt(const FOTGVisualsTreeContext& Context)
	{
		(void)Context;
	}

	// --- Water & Shorelines ---

	// Return true if the plugin builds its own ponds/streams (skipping stock BuildWater).
	virtual bool OverrideBuildWater(const FOTGVisualsCourseContext& Context)
	{
		(void)Context;
		return false;
	}

	// Invoked after water finishes building (e.g. for procedural shoreline dressing or ripples).
	virtual void OnWaterBuilt(const FOTGVisualsCourseContext& Context)
	{
		(void)Context;
	}

	// --- Lighting, Sky & Quality ---

	// Invoked after ApplyLook configures PostProcessVolume, sun, sky, and fog.
	virtual void OnApplyLook(const FOTGVisualsLightingContext& Context)
	{
		(void)Context;
	}

	// Invoked when video quality or scalability settings change.
	virtual void OnCourseQualityChanged() {}
};

inline IOTGVisualsProvider* GetOTGVisualsProvider()
{
	static const bool bDisabledByCmdLine = FParse::Param(FCommandLine::Get(), TEXT("novisualplugin"));
	if (bDisabledByCmdLine)
	{
		return nullptr;
	}
	IModularFeatures& Features = IModularFeatures::Get();
	const FName Name = IOTGVisualsProvider::FeatureName();
	if (!Features.IsModularFeatureAvailable(Name))
	{
		return nullptr;
	}
	IOTGVisualsProvider* Provider = &Features.GetModularFeature<IOTGVisualsProvider>(Name);
	return (Provider && Provider->IsEnabled()) ? Provider : nullptr;
}
