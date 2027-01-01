// "Start with Claude": opens the player's Claude app on a new chat with the request to survey a course
// against photos already typed in. The player presses Send there: the game itself never talks to the AI. If
// Claude isn't connected to the game yet it offers to do that first (the helper's "Set it up for me", its
// Claude half alone). Models: the request to build what the player said yes to instead, with Blender looked
// for, set up and open as well. In the course editor's AI assistant tab and on the course builder's finished builds

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class FJsonObject;
class SBox;
class UOTGHelperSubsystem;

class SOTGClaudeStart : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SOTGClaudeStart) : _Width(400.f), _Models(false), _Wishes(false), _Mapping(false), _HideIdle(false) {}
		SLATE_ARGUMENT(FString, Course)   // (its name, as the assistant is told it)
		SLATE_ARGUMENT(float, Width)
		SLATE_ARGUMENT(bool, Models)
		SLATE_ARGUMENT(bool, Wishes)      // (the request to do what's on the wish list)
		SLATE_ARGUMENT(bool, Mapping)     // (the request to map a course that has no holes on the map, from the course builder)
		SLATE_ARGUMENT(bool, HideIdle)    // (the page has its own button that calls Press: only what comes after it is shown)
	SLATE_END_ARGS()
	void Construct(const FArguments& Args);
	// (a survey under way: the button says it goes on with it)
	void SetGoing(bool b);
	void SetCourse(const FString& Name) { Course = Name; }
	TFunction<void()> OnPress;            // (as the button is pressed)
	void Press();                         // (the button: testing too)
	void Connect();
	bool IsIdle() const { return Step == EStep::Idle; }
	bool IsOpened() const { return Step == EStep::Opened; }

private:
	enum class EStep : uint8 { Idle, Asking, NoClaude, NoBlender, OpenBlender, Offer, Connecting, Connected, Opened, Failed };
	void Ask(const TCHAR* What, bool bFresh = false);
	int32 Request() const { return bModels ? 6 : bWishes ? 7 : bMapping ? 8 : 5; }
	void Answer(const TSharedPtr<FJsonObject>& O);
	void Open();
	void Copy();
	void Draw();
	UOTGHelperSubsystem* Helper() const;
	EStep Step = EStep::Idle;
	FString Course, Said;
	float Width = 400.f;
	bool bHideIdle = false, bModels = false, bWishes = false, bMapping = false, bNeedClaude = false, bNeedAddon = false, bNeedOnline = false;   // (still to set up)
	bool bGoing = false, bCopied = false, bAsking = false, bTimer = false;
	TSharedPtr<SBox> Body;
};
