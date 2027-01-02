// The ball the player really hits (Settings > Ball you're hitting). A foam ball leaves the club much slower than a
// real one, so its shots would all come up short: what the launch monitor read is turned into what a real ball
// would have done, and the real ball's flight takes it from there. Putts, and shots no launch monitor sent (test
// shots, the swing meter, the gamepad), are left as they are (AOTGRound::BallAdjust).

#pragma once

#include "CoreMinimal.h"

struct FOTGShot;
struct FOTGClubData;

namespace otg::practiceball
{
	constexpr float MaxSpeedPct = 100.f, MinSpinPct = -50.f, MaxSpinPct = 100.f;
	// (a rough start, not measured: foam balls differ a lot, and My own numbers is there for that)
	constexpr float FoamSpeedPct = 40.f, FoamSpinPct = 0.f;

	// Added to what the launch monitor read, in percent
	struct FAdjust
	{
		float SpeedPct = 0, SpinPct = 0;
		bool Any() const { return SpeedPct != 0 || SpinPct != 0; }
	};

	// "real", "foam" or "own" (My own numbers)
	OPENTEEGOLF_API FString Kind();
	OPENTEEGOLF_API void SetKind(const FString& K);
	OPENTEEGOLF_API FAdjust Own();
	OPENTEEGOLF_API void SetOwn(const FAdjust& A);
	OPENTEEGOLF_API FAdjust Now();                       // (what the chosen ball adds)
	OPENTEEGOLF_API FAdjust Safe(double SpeedPct, double SpinPct);   // (kept within the limits: online, another computer's numbers)
	OPENTEEGOLF_API FString Says(const FAdjust& A);      // ("+40% ball speed, -10% spin")
	OPENTEEGOLF_API FOTGShot AsReal(const FOTGShot& Read, const FAdjust& A);
	// Club data that came after the ball's, put with its shot: what wasn't measured this time leaves what the shot
	// already had. Applied: what AsReal has already added to this shot's ball speed. False: nothing was measured
	OPENTEEGOLF_API bool AddClub(FOTGShot& Shot, const FOTGClubData& Late, const FAdjust& Applied);
}
