#include "UI/Menus/OTGGhostOptions.h"
#include "UI/OTGUi.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Input/SCheckBox.h"

TSharedRef<SWidget> otg::ghost::Controls(FOptions& O, TFunction<void()> Refresh, bool bSetup)
{
	using namespace otg::ui;
	auto V = SNew(SVerticalBox);
	auto Select = [&](const FString& Label, const TArray<FString>& Values, const FString& Current, TFunction<void(const FString&)> Set)
	{
		V->AddSlot().AutoHeight().Padding(0, 4)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(.4f).VAlign(VAlign_Center)[Text(Label, 14, Ink)]
			+ SHorizontalBox::Slot().FillWidth(.6f)[Dropdown(Values, Current, [](const FString& X){ return X; },
				[Set,Refresh](const FString& X){ Set(X); Refresh(); }, 14)]];
	};
	auto Toggle = [&](const FString& Label, bool& Flag)
	{
		V->AddSlot().AutoHeight().Padding(0, 3)[Check(Label, Flag, [&Flag,Refresh](bool b){ Flag = b; Refresh(); }, 14)];
	};
	Select(TEXT("Playback"), Modes(), Modes()[int32(O.Mode)], [&O](const FString& X){ O.Mode = EMode(Modes().IndexOfByKey(X)); });
	if (O.Mode == EMode::Turns)
	{
		Select(TEXT("Speed"), {TEXT("1x"), TEXT("2x"), TEXT("4x")}, FString::FromInt(O.Speed)+TEXT("x"), [&O](const FString& X){ O.Speed = FCString::Atoi(*X); });
		Toggle(TEXT("Follow the ghost with the camera"), O.bFollow);
	}
	if (O.Mode != EMode::Score)
	{
		Select(TEXT("Colour"), Colours(), Colours()[O.Colour], [&O](const FString& X){ O.Colour = Colours().IndexOfByKey(X); });
		Select(TEXT("Opacity"), {TEXT("30%"), TEXT("60%"), TEXT("80%"), TEXT("100%")}, FString::FromInt(O.Opacity)+TEXT("%"), [&O](const FString& X){ O.Opacity = FCString::Atoi(*X); });
		Toggle(TEXT("Show the ghost"), O.bVisible);
		Toggle(TEXT("Shot tracer"), O.bTrail);
		Toggle(TEXT("Show on minimap"), O.bMap);
		Toggle(TEXT("Mark earlier landings"), O.bMarkers);
		Toggle(TEXT("Compare shots"), O.bCompare);
	}
	Toggle(TEXT("Show match play lead too"), O.bMatch);
	if (bSetup) Toggle(TEXT("Use recorded weather at each tee"), O.bWeather);
	return V;
}
