// The picture's settings - the screen, quality and speed - as the main menu (Settings > Display) and the
// round's menu (Settings) both list them. Each is applied and saved at once.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SWidget.h"

namespace otg::picture
{
	struct FRow
	{
		FString Label, About;
		TSharedRef<SWidget> Control;
		TFunction<void(const FString&)> Pick;   // (what the dropdown does with a choice: OTG.Picture, for testing)
		bool bEnabled = true;
	};
	// Changed: after each one's applied (the menu built again).
	// bInRound: with a course open. It's built for Simple (cartoon) or it isn't: that isn't among the qualities
	// there, and on a course opened in it none of these can be changed.
	TArray<FRow> ScreenRows(TFunction<void()> Changed);    // (display mode, monitor, resolution)
	TArray<FRow> QualityRows(TFunction<void()> Changed, bool bInRound);   // (graphics quality, render resolution, video memory)

	// A quality level, 0 Low to 3 Epic, with the render resolution left as chosen. On the course that's open too
	void SetQuality(int32 Level);
}
