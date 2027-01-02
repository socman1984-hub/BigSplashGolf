// The golf clubs: every club the game knows, each with a typical player's strike with it, and which of
// them each player carries (the Clubs page: SOTGMainMenuClubs.cpp).
//
// A bag is kept in GameUserSettings.ini ([OpenTeeGolf.Bags]) as its clubs' codes ("DR,W3,I5,...") - one
// for everyone ("all": also a round on your own with nobody picked), and one under a player's profile id
// for a player with a bag of their own. Neither set: the standard bag, as the game always had.
//
// The codes (DR, W3, H4, I7, PW, L55...) are what the rounds keep; a launch monitor is told Plain.

#pragma once

#include "CoreMinimal.h"

namespace otg::clubs
{
	enum class EGroup : uint8 { Wood, Hybrid, Iron, Wedge, Putter };
	// (the full carry in yards, and a typical strike: ball speed mph, launch degrees, back spin rpm)
	struct FClub { const TCHAR* Code; const TCHAR* Name; double CarryYd, Mph, Vla, Spin; EGroup Group; };

	// Every club, longest first, the putter last
	OPENTEEGOLF_API const TArray<FClub>& All();
	OPENTEEGOLF_API int32 Index(const FString& Code);          // (in All; INDEX_NONE: no such club)
	OPENTEEGOLF_API const FClub* Find(const FString& Code);
	OPENTEEGOLF_API bool IsLong(const FString& Code);          // (a wood, a hybrid to the 6, or an iron to the 4; its code or its name)
	OPENTEEGOLF_API int32 Loft(const FString& Code);           // (a wedge kept by its loft, "L55": 55; 0 for any other club)
	OPENTEEGOLF_API FString Plain(const FString& Code);        // (the nearest of the clubs launch monitors have a name for)
	OPENTEEGOLF_API const TArray<FString>& Standard();         // (the bag nobody's changed)

	// The clubs a player carries, longest first, the putter always last and at least one club before it.
	// Player: their profile id ("" or one with no bag of their own: everyone's)
	OPENTEEGOLF_API TArray<FString> Bag(const FString& Player);
	OPENTEEGOLF_API bool HasOwn(const FString& Player);
	// (as it's kept: the codes with commas; false: none of their own - "": everyone's never changed)
	OPENTEEGOLF_API bool Kept(const FString& Player, FString& Codes);
	OPENTEEGOLF_API void SetBag(const FString& Player, const TArray<FString>& Codes);
	OPENTEEGOLF_API void ClearBag(const FString& Player);      // (back to everyone's; "": back to the standard one)
	// The back spin a part swing keeps (Share: of the full swing's ball speed). Spin comes from the speed the
	// face has through the ball, so a chip has a fraction of a full wedge's
	OPENTEEGOLF_API double PartSpin(double FullSpin, double Share);
	// Where the ball is in the stance, for a swing made without a launch monitor (which would have measured what
	// it did): -2 well back to 2 well forward, 0 the club's own place. Back takes loft off: lower, with a little
	// more speed and less spin. Forward adds it: higher and softer, and shorter
	constexpr int32 BallPosMost = 2;
	OPENTEEGOLF_API void AtBallPos(int32 Pos, double& Mph, double& Vla, double& Spin);
	OPENTEEGOLF_API const TCHAR* BallPosName(int32 Pos);       // ("back in your stance"; "" for 0)
	// The power (the swing meter's: 1 a full swing, ball speed as its square root) that finishes a shot Yards away
	// on a level green like this one, its roll counted; 1 when it doesn't get there. Least: the meter's least
	constexpr double LeastPower = 0.02;
	OPENTEEGOLF_API double PowerFor(const FClub& C, int32 Pos, double Yards, double Boost, double Wet, double Stimp);
	// The club in a bag whose typical carry is nearest (never the putter)
	OPENTEEGOLF_API FString Nearest(const TArray<FString>& Codes, double Yards);
}
