// The driving range's panel (on the right of the HUD, where the minimap is on a course): the last
// shot's numbers - carry, total, offline, apex, ball speed, launch, direction, spin and its axis -
// and the club in hand's recent shots, newest first, with their averages (or, the coach on, the coach's
// part: SOTGCoach.h). Practice games show a compact scorecard with the numbers under Details.

#pragma once

#include "CoreMinimal.h"
#include "Round/OTGRange.h"
#include "Widgets/SCompoundWidget.h"

class SBorder;
class SVerticalBox;

class SOTGRangePanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SOTGRangePanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	// The shots so far (oldest first) and the club in hand
	// (target practice: how the game stands, shown above them; the swing coach on - SOTGCoach.h - its
	// part in place of the club's table, and the last shot's numbers held back while it says so)
	void Show(const TArray<FOTGRangeShot>& Shots, const FString& Club, const FString& ClubName, const FOTGTargetScore* Game = nullptr,
		const TSharedPtr<SWidget>& Coach = nullptr, bool bHideNumbers = false);

private:
	bool ShowGameScore(const FOTGTargetScore& Score);
	FReply ToggleDetails();

	TSharedPtr<SBorder> Frame;
	TSharedPtr<SVerticalBox> Summary;
	TSharedPtr<SVerticalBox> Body;
	bool bShowDetails = false;
};
