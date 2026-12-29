// See SOTGCourseDesigner.h.

#include "UI/Designer/SOTGCourseDesigner.h"

#include "UI/OTGUi.h"
#include "World/OTGRuntimeCourse.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"

using namespace otg::ui;

#include "UI/Designer/SOTGDesignerShared.h"

// ------------------------------------------------------------------ both, on tabs

void SOTGCourseDesigner::Construct(const FArguments&)
{
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SAssignNew(AskBox, SBox).Visibility(EVisibility::Collapsed)]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SAssignNew(TabsAndPanels, SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0, 0, 0, 6)
			[
				SNew(SBox).ToolTipText(FText::FromString(TEXT("Turn photos of a clubhouse, barn or sign into a 3D model on this course, with Claude and Blender")))
				[Button(TEXT("Build from photos"), [this]() { AskPhotosGuide(true); }, 13)]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)[SAssignNew(TabRow, SBox)]
			+ SVerticalBox::Slot().AutoHeight()
			[
			SAssignNew(Switch, SWidgetSwitcher)
			+ SWidgetSwitcher::Slot()[SAssignNew(GrassPanel, SOTGGrassDesigner)]
			+ SWidgetSwitcher::Slot()[SAssignNew(TreePanel, SOTGTreeDesigner)]
			+ SWidgetSwitcher::Slot()[SAssignNew(RockPanel, SOTGTreeDesigner)]
			+ SWidgetSwitcher::Slot()[SAssignNew(BushPanel, SOTGTreeDesigner)]
			+ SWidgetSwitcher::Slot()[SAssignNew(BridgePanel, SOTGBridgeDesigner)]
			+ SWidgetSwitcher::Slot()[SAssignNew(GroundPanel, SOTGGroundDesigner)]
			+ SWidgetSwitcher::Slot()[SAssignNew(RoughPanel, SOTGRoughDesigner)]
			+ SWidgetSwitcher::Slot()[SAssignNew(WaterPanel, SOTGWaterDesigner)]
			+ SWidgetSwitcher::Slot()[SAssignNew(FlyoverBox, SBox)]
			+ SWidgetSwitcher::Slot()[SAssignNew(StructurePanel, SOTGStructureDesigner)]
			]
		]
	];
	RockPanel->SetMode(SOTGTreeDesigner::ModeRocks);
	BushPanel->SetMode(SOTGTreeDesigner::ModeBushes);
	ShowTab(0);
}

// The guide is a page of the main menu: what going there does to the round, and the website's copy of it
// for reading without leaving
void SOTGCourseDesigner::AskPhotosGuide(bool bAsk)
{
	AskBox->SetVisibility(bAsk ? EVisibility::Visible : EVisibility::Collapsed);
	TabsAndPanels->SetVisibility(bAsk ? EVisibility::Collapsed : EVisibility::Visible);
	if (!bAsk) return;
	auto Line = [](const FString& S, int32 Size, const FLinearColor& Colour, const char* Face = "Regular") {
		return SNew(STextBlock).Text(FText::FromString(S)).Font(Font(Size, Face)).ColorAndOpacity(Colour).WrapTextAt(480.f);
	};
	AskBox->SetContent(SNew(SBox).WidthOverride(520)
	[
		Box(SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Line(TEXT("Build something from your photos"), 18, Ink, "Bold")]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[Line(TEXT("Claude can turn photos of a clubhouse, barn or sign into a 3D model on this course. The guide takes you through it and copies what to paste."), 13, Soft)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)[Line(TEXT("It's in the main menu. ") + (LeaveSays ? LeaveSays() : FString()), 14, Ink)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)[Line(TEXT("Anything you changed in the designer and haven't saved is lost, so save it on its tab first."), 13, Gold)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 0).HAlign(HAlign_Left)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)[Button(TEXT("Stay here"), [this]() { AskPhotosGuide(false); }, 14)]
				+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Leave and open the guide"), [this]() { if (OnPhotosGuide) OnPhotosGuide(); }, 14, true)]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 4)[Line(TEXT("Or read the same guide in your web browser and stay in this round:"), 13, Soft)]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)[Button(TEXT("Open it on the website"), []() { FPlatformProcess::LaunchURL(TEXT("https://bigsplashgolf.com/course-guide.html#photos"), nullptr, nullptr); }, 13)], FMargin(20, 16), Solid)
	]);
}

void SOTGCourseDesigner::ShowTab(int32 Tab)
{
	Current = FMath::Clamp(Tab, 0, 9);
	if (Current == 8 && MakeFlyover) FlyoverBox->SetContent(MakeFlyover());
	Switch->SetActiveWidgetIndex(Current);
	if (Current != 5) Closed();   // (bare ground only while shaping it)
	// (the trees', rocks' and bushes' tabs each keep their own copy of the course's tree design: the one
	// shown takes it afresh, with what the others changed)
	if (Current >= 1 && Current <= 3 && Course.IsValid() && Trees().IsValid()) Trees()->Open(Course.Get());
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	const TCHAR* Names[] = { TEXT("Grass"), TEXT("Trees"), TEXT("Rocks"), TEXT("Bushes"), TEXT("Bridges"), TEXT("Ground"), TEXT("Deep rough"), TEXT("Water"), TEXT("Flyover"), TEXT("Structures") };
	for (int32 t : { 0, 1, 2, 3, 4, 9, 5, 6, 7, 8 })
		Row->AddSlot().AutoWidth().Padding(0, 0, 4, 0)[Button(Names[t], [this, t]() { ShowTab(t); }, 13, Current == t)];
	TabRow->SetContent(Row);
}

void SOTGCourseDesigner::Open(AOTGRuntimeCourse* InCourse)
{
	Course = InCourse;
	AskPhotosGuide(false);
	GrassPanel->Open(InCourse);
	TreePanel->Open(InCourse);
	RockPanel->Open(InCourse);
	BushPanel->Open(InCourse);
	BridgePanel->Open(InCourse);
	GroundPanel->Open(InCourse);
	RoughPanel->Open(InCourse);
	WaterPanel->Open(InCourse);
	StructurePanel->Open(InCourse);
	ShowTab(Current);
}

void SOTGCourseDesigner::Closed()
{
	if (Course.IsValid() && Course->IsBareGround()) { Course->SetBareGround(false); if (GroundPanel.IsValid()) GroundPanel->Open(Course.Get()); }
}
