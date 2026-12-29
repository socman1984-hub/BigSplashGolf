// The little map of where the player's AI assistant thinks something goes, before it's built (the course
// helper's mark_spot, lib/coursemcp.js): the course's aerial photo close up, the thing's outline on it with
// an arrow for its front, and buttons to say it's right, move it with a click, or turn it. Used by How to's
// lesson on building from photos and by the course editor's AI assistant tab; asks the helper every few
// seconds, so a spot shows as soon as it's marked.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class UOTGHelperSubsystem;

class SOTGSpotMap : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SOTGSpotMap) : _Width(420.f), _Height(280.f) {}
		SLATE_ARGUMENT(FString, CourseId)
		SLATE_ARGUMENT(FString, GameDir)                             // (the course's folder in the game: its photo.jpg)
		SLATE_ARGUMENT(TWeakObjectPtr<UOTGHelperSubsystem>, Helper)
		SLATE_ARGUMENT(float, Width)
		SLATE_ARGUMENT(float, Height)
	SLATE_END_ARGS()
	void Construct(const FArguments& Args);

	struct FState;   // (what's known and shown: outlives the widget while its page is drawn again)

private:
	void Refresh();
	void Post(const TCHAR* Do, const FVector2D* At = nullptr, const double* Facing = nullptr);
	void Rebuild();
	TSharedPtr<FState> S;
	TSharedPtr<SWidget> Canvas;
	TWeakObjectPtr<UOTGHelperSubsystem> Helper;
	float W = 420.f, H = 280.f;
	bool bAsking = false;
};
