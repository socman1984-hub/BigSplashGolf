// A page built again after a choice made on it stays where it was scrolled to: where every scroll box in it
// was, in order, taken before (Scrolls) and given to the new ones after (ScrollTo).

#pragma once

#include "CoreMinimal.h"
#include "Layout/Children.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SWidget.h"

namespace otg::ui
{
	inline void ScrollBoxesIn(const TSharedRef<SWidget>& W, TArray<TSharedRef<SScrollBox>>& Out)
	{
		static const FName Type(TEXT("SScrollBox"));
		if (W->GetType() == Type) Out.Add(StaticCastSharedRef<SScrollBox>(W));
		if (FChildren* Kids = W->GetChildren())
			for (int32 i = 0; i < Kids->Num(); ++i) ScrollBoxesIn(Kids->GetChildAt(i), Out);
	}
	inline TArray<float> Scrolls(const TSharedPtr<SWidget>& W)
	{
		TArray<TSharedRef<SScrollBox>> Boxes;
		if (W) ScrollBoxesIn(W.ToSharedRef(), Boxes);
		TArray<float> At;
		for (const TSharedRef<SScrollBox>& B : Boxes) At.Add(B->GetScrollOffset());
		return At;
	}
	inline void ScrollTo(const TSharedPtr<SWidget>& W, const TArray<float>& At)
	{
		TArray<TSharedRef<SScrollBox>> Boxes;
		if (W && At.Num()) ScrollBoxesIn(W.ToSharedRef(), Boxes);
		for (int32 i = 0; i < FMath::Min(Boxes.Num(), At.Num()); ++i)
			if (At[i] > 0.f) Boxes[i]->SetScrollOffset(At[i]);
	}
}
