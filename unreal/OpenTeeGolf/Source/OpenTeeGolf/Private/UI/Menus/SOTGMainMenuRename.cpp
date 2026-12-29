// The main menu's window for a course that needs another name (see SOTGMainMenu.h): its name is one the game
// doesn't use (App/OTGBlockedNames.h). Whatever way a round is started, UOTGCourseSubsystem::PlayCourse looks at
// the name first and leaves the course in NameFirst; this asks for a new one - some to pick from, or the
// player's own, checked the same way - puts it in the course's files and plays it.

#include "UI/Menus/SOTGMainMenu.h"
#include "App/OTGBlockedNames.h"
#include "App/OTGHelperSubsystem.h"
#include "Course/OTGCourseData.h"
#include "Course/OTGCourseSubsystem.h"
#include "UI/OTGUi.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

using namespace otg::ui;

#include "UI/Menus/SOTGMenuStyle.h"

void SOTGMainMenu::RenameTick()
{
	const UOTGCourseSubsystem* C = Courses();
	if (C && !C->NameFirst.IsEmpty() && RenameId != C->NameFirst) AskName(C->NameFirst, true);
}

void SOTGMainMenu::AskName(const FString& Id, bool bPlay)
{
	RenameId = Id;
	bRenamePlays = bPlay;
	RenameWhy.Empty();
	RebuildRename();
}

TSharedRef<SWidget> SOTGMainMenu::RenameWindow()
{
	return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.005f, 0.012f, 0.008f, 0.82f))
		.Visibility_Lambda([this]() { return RenameId.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
		.HAlign(HAlign_Center).VAlign(VAlign_Center)
		[SAssignNew(RenameBox, SBox).WidthOverride(680)];
}

void SOTGMainMenu::RebuildRename()
{
	if (!RenameBox.IsValid()) return;
	UOTGCourseSubsystem* C = Courses();
	UOTGHelperSubsystem* H = Helper();
	const UOTGCourseData* D = C && !RenameId.IsEmpty() ? C->LoadCourse(RenameId) : nullptr;
	if (!D || !H)
	{
		RenameId.Empty();
		RenameText.Reset();
		RenameBox->SetContent(SNullWidget::NullWidget);
		return;
	}
	const otg::names::FPlace At = otg::names::PlaceOf(H->SourcesDir(), RenameId, D->Location);
	const FString Now = D->CourseName, Dir = D->ExportDir;
	FString Owner;
	otg::names::Blocked(Now, At, &Owner);

	auto Cancel = [this]() {
		if (UOTGCourseSubsystem* X = Courses(); X && bRenamePlays) X->StopRenaming();
		RenameId.Empty();
		RebuildRename();
	};
	auto Use = [this, At, Dir]() {
		UOTGCourseSubsystem* X = Courses();
		UOTGHelperSubsystem* Y = Helper();
		if (!X || !Y || !RenameText.IsValid() || RenameId.IsEmpty()) return;
		const FString Name = RenameText->GetText().ToString().TrimStartAndEnd().Left(80);
		FString Whose;
		if (Name.IsEmpty()) RenameWhy = TEXT("Type a name, or pick one above.");
		else if (otg::names::Blocked(Name, At, &Whose)) RenameWhy = FString::Printf(TEXT("\"%s\" is still too close to %s. Try something different."), *Name, *Whose);
		else if (Dir.IsEmpty()) RenameWhy = TEXT("This course came in a pack, so its name can't be changed here.");
		else if (otg::names::Rename(Y->SourcesDir(), RenameId, Dir, Name, RenameWhy))
		{
			X->LastExport = nullptr;   // (read again, with its new name)
			CourseList = X->ListCourses();
			RenameId.Empty();
			RebuildRename();
			Rebuild();
			if (bRenamePlays) X->PlayRenamed();
		}
	};

	TSharedRef<SWrapBox> Picks = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(8, 8));
	const TArray<FString> Names = otg::names::Suggest(At);
	for (const FString& N : Names)
		Picks->AddSlot()[Button(N, [this, N]() { if (RenameText.IsValid()) RenameText->SetText(FText::FromString(N)); RenameWhy.Empty(); }, 14)];

	RenameBox->SetContent(Card(SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[Caps(TEXT("Course name"), 11, Gold)]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)
		[SNew(STextBlock).Font(Font(22, "Bold")).ColorAndOpacity(Ink).AutoWrapText(true).Text(FText::FromString(TEXT("This course needs another name")))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
		[SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Soft).AutoWrapText(true).Text(FText::FromString(FString::Printf(
			TEXT("It's called %s. %s Give it a new name and it's yours to play as before: only its name changes. Pick one of these, or type your own."), *Now, *otg::names::Said(Owner))))]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 16, 0, 0)[Picks]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 0)
		[SAssignNew(RenameText, SEditableTextBox).Font(Font(16)).Text(FText::FromString(Names.Num() ? Names[0] : FString()))
			.OnTextCommitted_Lambda([Use](const FText&, ETextCommit::Type How) { if (How == ETextCommit::OnEnter) Use(); })]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)
		[SNew(STextBlock).Font(Font(13, "Bold")).ColorAndOpacity(Gold).AutoWrapText(true)
			.Visibility_Lambda([this]() { return RenameWhy.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
			.Text_Lambda([this]() { return FText::FromString(RenameWhy); })]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 22, 0, 0).HAlign(HAlign_Right)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 10, 0)[Button(TEXT("Cancel"), Cancel, 14)]
			+ SHorizontalBox::Slot().AutoWidth()[Button(bRenamePlays ? TEXT("Rename and play") : TEXT("Rename"), Use, 14, true)]
		]
		, FMargin(28, 24)));
}

// -renametest=<id>: that course played, and the window that comes photographed (rename_ask), a near copy of its
// name tried (rename_no), then its first suggestion: the course should open under it. The game closed after.
// It changes the course's name: on a copy (-courses, -sources)
void SOTGMainMenu::RenameTest()
{
	static FString Id;
	static int32 Step = 0;
	if (Step || !FParse::Value(FCommandLine::Get(), TEXT("renametest="), Id)) return;
	RegisterActiveTimer(3.f, FWidgetActiveTimerDelegate::CreateLambda([this](double, float) {
		auto Shot = [](const TCHAR* N) { if (GEngine) GEngine->Exec(nullptr, *FString::Printf(TEXT("OTG.Shot %s"), N)); };
		auto Enter = [this](const FString& T) { if (RenameText.IsValid()) { RenameText->SetText(FText::FromString(T)); } };
		UOTGCourseSubsystem* C = Courses();
		if (!C) return EActiveTimerReturnType::Stop;
		UOTGHelperSubsystem* H = Helper();
		switch (++Step)
		{
		case 1: Setup.CourseId = Id; C->PendingSetup = Setup; C->bHasPendingSetup = true; C->PlayCourse(Id); break;
		case 2: UE_LOG(LogTemp, Display, TEXT("renametest: asking %d for %s"), RenameId == Id, *C->NameFirst); Shot(TEXT("rename_ask")); break;
		case 3:
		{
			const UOTGCourseData* D = C->LoadCourse(Id);
			const otg::names::FPlace At = otg::names::PlaceOf(H->SourcesDir(), Id, D->Location);
			const FString Near = D->CourseName + TEXT(" 1");
			Enter(Near);
			RenameWhy = otg::names::Blocked(Near, At) ? FString::Printf(TEXT("\"%s\" is still too close."), *Near) : FString();
			UE_LOG(LogTemp, Display, TEXT("renametest: %s refused %d"), *Near, !RenameWhy.IsEmpty());
			break;
		}
		case 4: Shot(TEXT("rename_no")); break;
		case 5:
		{
			const UOTGCourseData* D = C->LoadCourse(Id);
			const TArray<FString> N = otg::names::Suggest(otg::names::PlaceOf(H->SourcesDir(), Id, D->Location));
			FString Why;
			const bool bOk = otg::names::Rename(H->SourcesDir(), Id, D->ExportDir, N[0], Why);
			UE_LOG(LogTemp, Display, TEXT("renametest: renamed %d to %s %s"), bOk, *N[0], *Why);
			C->LastExport = nullptr;
			RenameId.Empty();
			C->PlayRenamed();
			UE_LOG(LogTemp, Display, TEXT("renametest: playing %s, still asking %d"), C->Current ? *C->Current->CourseName : TEXT("nothing"), !C->NameFirst.IsEmpty());
			FPlatformMisc::RequestExit(false, TEXT("renametest"));
			return EActiveTimerReturnType::Stop;
		}
		}
		return EActiveTimerReturnType::Continue;
	}));
}
