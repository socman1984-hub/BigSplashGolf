// A recorded opponent never joins the live game, physics, history or launch monitor.
#pragma once

#include "CoreMinimal.h"
#include "Round/OTGHistory.h"

class UOTGCourseData;
struct FOTGRoundSetup;

namespace otg::ghost
{
	enum class EMode : uint8 { Together, Turns, Score };
	struct FOptions
	{
		EMode Mode = EMode::Together;
		int32 Colour = 0, Opacity = 60, Speed = 1;
		bool bVisible = true, bTrail = true, bMap = true, bCompare = true, bMarkers = false, bMatch = false, bFollow = true, bWeather = false;
		FLinearColor Ink() const;
	};
	struct FPick
	{
		TSharedPtr<const FOTGHistoryRound> Record;
		int32 Player = INDEX_NONE;
		FString Title;
		FOptions Options;
		bool Valid() const { return Record && Record->Players.IsValidIndex(Player); }
		int32 Hole(int32 Number) const;
		int32 Score(int32 Number) const;
	};
	struct FResult
	{
		int32 You = 0, Ghost = 0, Par = 0, Won = 0, Lost = 0, Tied = 0;
		TArray<int32> Lead;
		void Add(int32 Yours, int32 Theirs, int32 HolePar);
		FString Status(bool bMatch) const;
	};
	const TArray<FString>& Colours();
	const TArray<FString>& Modes();
	FString Flags(const FOTGHistoryRound& R, int32 P);
	bool Complete(const FOTGHistoryRound& R, int32 P);
	bool Matches(const FPick& Pick, const FOTGRoundSetup& Setup, const UOTGCourseData& Course, const FString& PlayerTee);
	bool Moved(const FPick& Pick, const UOTGCourseData& Course);
	bool Better(const FPick& Pick, const FPick& Best);
	bool Away(int32 Played, int32 Count, double NextDistance, double Yours, bool bHoled);
	bool Position(const FOTGHistoryShot& Shot, double Time, FVector3f& At, int32& Through);
}
