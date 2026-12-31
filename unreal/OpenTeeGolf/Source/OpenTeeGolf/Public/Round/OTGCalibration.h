// How far a player hits each club, measured on purpose: Practice > Calibrate your clubs has them hit a few
// full swings with each club in turn (FOTGRoundCalibrate, OTGRoundParts.h), and what's kept here is those
// swings. The caddie starts from them (OTGCaddie.h), and so do auto-aim, the club picked for a distance and
// the distances the menus show.
//
// Kept in the History folder's games.json beside the range games, so the online backup has them too: a
// calibration is a record of kind "calibration", one for each club, never changed once kept - calibrating
// the club again takes the old one's place.
#pragma once

#include "CoreMinimal.h"

// What the menu asks the range for
struct FOTGCalibrationAsk
{
	TArray<FString> Clubs;   // (their codes: OTGClubs.h)
	int32 Shots = 5;         // (each)
	FString Player;          // (a profile's id; empty, nobody picked)
};

namespace otg::calibration
{
	// (one swing as the launch monitor measured it, and where that lands in still air: metres, + right)
	struct FSwing { double Mph = 0, Vla = 0, Hla = 0, Back = 0, Side = 0, CarryM = 0, OffM = 0; };
	struct FClub
	{
		FString Player, Code;
		FDateTime When;
		TArray<FSwing> Swings;
		bool bTest = false;      // (test shots, not real ones: the caddie leaves them out once there are any real)
		double CarryM() const;   // (the middle one's)
	};

	// (a swing's CarryM and OffM worked out)
	OPENTEEGOLF_API void Fly(FSwing& S);
	// The swings that count: the ones well short or well long of the rest are mishits, or misread
	OPENTEEGOLF_API TArray<FSwing> Good(const TArray<FSwing>& All);

	OPENTEEGOLF_API const TArray<FClub>& All();
	OPENTEEGOLF_API const FClub* Find(const FString& Player, const FString& Code);
	OPENTEEGOLF_API bool Any(const FString& Player);
	OPENTEEGOLF_API void Save(const FClub& C);
	OPENTEEGOLF_API void Clear(const FString& Player);
	// (a player who turned out to be another one, on a PC joined to the online backup)
	OPENTEEGOLF_API void Move(const FString& From, const FString& To);

	// How far they carry a club, in yards: as they calibrated it, or its typical carry scaled as the clubs
	// either side that they did calibrate are. The typical carry with none
	OPENTEEGOLF_API double CarryYd(const FString& Player, const FString& Code);
	// (a history player's key - a profile's id, or "name:..." - as it's kept here)
	inline FString PlayerOf(const FString& Key) { return Key.StartsWith(TEXT("name:")) ? FString() : Key; }
}
