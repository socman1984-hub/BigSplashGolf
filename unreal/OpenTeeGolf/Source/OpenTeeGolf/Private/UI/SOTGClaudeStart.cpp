// See SOTGClaudeStart.h.

#include "UI/SOTGClaudeStart.h"
#include "UI/OTGUi.h"
#include "App/OTGHelperSubsystem.h"
#include "App/OTGMods.h"

#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformProcess.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
using namespace otg::ui;

void SOTGClaudeStart::Construct(const FArguments& Args)
{
	Course = Args._Course;
	Width = Args._Width;
	bModels = Args._Models;
	bWishes = Args._Wishes;
	bMapping = Args._Mapping;
	bHideIdle = Args._HideIdle;
	ChildSlot[SAssignNew(Body, SBox)];
	Draw();
}

UOTGHelperSubsystem* SOTGClaudeStart::Helper() const
{
	UGameInstance* G = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetGameInstance() : nullptr;
	return G ? G->GetSubsystem<UOTGHelperSubsystem>() : nullptr;
}

void SOTGClaudeStart::SetGoing(bool b) { if (bGoing != b) { bGoing = b; Draw(); } }

void SOTGClaudeStart::Press()
{
	if (bAsking) return;
	if (OnPress) OnPress();
	Step = EStep::Asking;
	bCopied = false;
	// (Blender has to say itself what's set up in it: a few seconds)
	Ask(TEXT(""), bModels);
	Draw();
}

void SOTGClaudeStart::Connect()
{
	Step = EStep::Connecting;
	Said.Reset();
	Ask(TEXT("/start"));
	Draw();
	// (it waits for the player to close Claude: how that stands, every couple of seconds)
	if (bTimer) return;
	bTimer = true;
	RegisterActiveTimer(2.f, FWidgetActiveTimerDelegate::CreateLambda([this](double, float) {
		if (Step != EStep::Connecting) { bTimer = false; return EActiveTimerReturnType::Stop; }
		Ask(TEXT(""));
		return EActiveTimerReturnType::Continue;
	}));
}

void SOTGClaudeStart::Ask(const TCHAR* What, bool bFresh)
{
	UOTGHelperSubsystem* H = Helper();
	if (!H) { Step = EStep::Failed; Said = TEXT("The course helper isn't running."); return; }
	if (bAsking) return;
	bAsking = true;
	FString Mods = otg::mods::Folder();
	FPaths::NormalizeFilename(Mods); FPaths::CollapseRelativeDirectories(Mods);
	TWeakPtr<SOTGClaudeStart> Weak = SharedThis(this);
	H->Request(*What ? TEXT("POST") : TEXT("GET"), FString::Printf(TEXT("/api/helper/setup%s?mods=%s%s%s"), What, *FGenericPlatformHttp::UrlEncode(Mods), bModels ? TEXT("") : TEXT("&only=claude"), bFresh ? TEXT("&fresh=1") : TEXT("")), FString(),
		[Weak](int32 Code, TSharedPtr<FJsonValue> J, const FString&) {
			const TSharedPtr<SOTGClaudeStart> S = Weak.Pin();
			if (!S.IsValid()) return;
			S->bAsking = false;
			S->Answer(Code == 200 && J.IsValid() ? J->AsObject() : nullptr);
			S->Draw();
		});
}

void SOTGClaudeStart::Answer(const TSharedPtr<FJsonObject>& O)
{
	if (Step != EStep::Asking && Step != EStep::Connecting) return;   // (given up meanwhile)
	bool bSupported = false, bFound = false, bBusy = false;
	const TSharedPtr<FJsonObject>* C = nullptr; const TSharedPtr<FJsonObject>* B = nullptr; const TSharedPtr<FJsonObject>* Job = nullptr;
	if (O.IsValid()) O->TryGetBoolField(TEXT("supported"), bSupported);
	if (!bSupported || !O->TryGetObjectField(TEXT("claude"), C))
	{
		Step = EStep::Failed;
		Said = TEXT("The game can't open Claude for you on this computer. Copy the request and paste it to your assistant.");
		return;
	}
	FString State, Error, Message;
	(*C)->TryGetBoolField(TEXT("found"), bFound);
	(*C)->TryGetStringField(TEXT("state"), State);
	if (O->TryGetObjectField(TEXT("job"), Job)) { (*Job)->TryGetBoolField(TEXT("busy"), bBusy); (*Job)->TryGetStringField(TEXT("error"), Error); (*Job)->TryGetStringField(TEXT("message"), Message); }
	if (Step == EStep::Connecting)
	{
		if (State == TEXT("ready") && (!bModels || (!bBusy && Error.IsEmpty()))) Step = EStep::Connected;
		else if (!bBusy) { Step = EStep::Failed; Said = Error.IsEmpty() ? FString(TEXT("Claude isn't connected. Try again.")) : Error; }
		else Said = Message;
		return;
	}
	// (Blender: there and new enough, set up, and open)
	bool bBlender = true, bOpen = true;
	bNeedClaude = State != TEXT("ready"); bNeedAddon = bNeedOnline = false;
	if (bModels)
	{
		bBlender = bOpen = false;
		if (O->TryGetObjectField(TEXT("blender"), B))
		{
			bool bAddon = false, bOnline = false;
			(*B)->TryGetBoolField(TEXT("ok"), bBlender); (*B)->TryGetBoolField(TEXT("open"), bOpen);
			(*B)->TryGetBoolField(TEXT("addon"), bAddon); (*B)->TryGetBoolField(TEXT("online"), bOnline);
			bNeedAddon = !bAddon; bNeedOnline = !bOnline;
		}
	}
	if (!bFound) Step = EStep::NoClaude;
	else if (!bBlender) Step = EStep::NoBlender;
	else if (!bNeedClaude && !bNeedAddon && !bNeedOnline) { if (bOpen) Open(); else Step = EStep::OpenBlender; }
	else if (State == TEXT("broken")) { Step = EStep::Failed; Said = TEXT("Claude's settings file has a mistake in it, so the game leaves it alone. Ask for help on our Discord."); }
	else Step = EStep::Offer;
}

void SOTGClaudeStart::Open()
{
	const UOTGHelperSubsystem* H = Helper();
	const FString T = H ? H->AssistantSetupText(Request(), Course) : FString();
	if (T.IsEmpty()) { Step = EStep::Failed; Said = TEXT("This copy of the game has no assistant tools: update the game."); return; }
	// (Claude's own link for a new chat with the words filled in, not sent: claude.com/docs/desktop/deep-links)
	const FString Url = TEXT("claude://claude.ai/new?q=") + FGenericPlatformHttp::UrlEncode(T);
	Step = EStep::Opened;
	// (testing, -noclaudeopen: the link in the log, and no app opened)
	if (FParse::Param(FCommandLine::Get(), TEXT("noclaudeopen"))) { UE_LOG(LogTemp, Display, TEXT("Claude: would open %s"), *Url); return; }
	FString Why;
	FPlatformProcess::LaunchURL(*Url, nullptr, &Why);
	if (!Why.IsEmpty()) { Step = EStep::Failed; Said = TEXT("Claude didn't open. Open it yourself, copy the request and paste it there."); }
}

void SOTGClaudeStart::Copy()
{
	const UOTGHelperSubsystem* H = Helper();
	const FString T = H ? H->AssistantSetupText(Request(), Course) : FString();
	if (!T.IsEmpty()) { FPlatformApplicationMisc::ClipboardCopy(*T); bCopied = true; }
	Draw();
}

void SOTGClaudeStart::Draw()
{
	if (!Body.IsValid()) return;
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	auto Say = [&](const FString& T, const FLinearColor& C = Soft, int32 Size = 12) {
		V->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[SNew(STextBlock).Font(Font(Size)).ColorAndOpacity(C).WrapTextAt(Width).Text(FText::FromString(T))];
	};
	TSharedRef<SWrapBox> Row = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(8, 6));
	auto Add = [&](const TCHAR* L, TFunction<void()> Do, bool bMain = false) { Row->AddSlot()[Button(L, MoveTemp(Do), 12, bMain)]; };
	const TCHAR* Start = bModels ? TEXT("Build with Claude") : bWishes ? TEXT("Do these with Claude") : bGoing ? TEXT("Go on with Claude") : bMapping ? TEXT("Map it with Claude") : TEXT("Start with Claude");
	const FString Exit = TEXT("Closing its window isn't enough: right-click Claude's icon by the clock and choose Exit.");
	switch (Step)
	{
	case EStep::Idle:
		if (!bHideIdle) Add(Start, [this]() { Press(); }, true);
		break;
	case EStep::Asking:
		Say(bModels ? TEXT("Looking for Claude and Blender. This can take a few seconds.") : TEXT("Looking for Claude..."));
		break;
	case EStep::NoClaude:
		Say(FString::Printf(TEXT("The Claude app isn't on this computer. Get it, sign in, then press %s again. If you use another assistant, copy the request and paste it there."), Start), Gold);
		Add(TEXT("Get Claude"), []() { FPlatformProcess::LaunchURL(TEXT("https://claude.com/download"), nullptr, nullptr); }, true);
		Add(Start, [this]() { Press(); });
		Add(TEXT("Copy the request"), [this]() { Copy(); });
		break;
	case EStep::NoBlender:
		Say(TEXT("Blender 5.1 or newer isn't on this computer. It's free. Install it, open it once, close it, then press Build with Claude again."), Gold);
		Add(TEXT("Get Blender"), []() { FPlatformProcess::LaunchURL(TEXT("https://www.blender.org/download/"), nullptr, nullptr); }, true);
		Add(Start, [this]() { Press(); });
		break;
	case EStep::OpenBlender:
		Say(TEXT("Open Blender and leave it open: Claude can only reach it while it's running. Save any work of your own there and start with a new file."), Gold);
		Add(TEXT("It's open: go on"), [this]() { Press(); }, true);
		Add(TEXT("Not now"), [this]() { Step = EStep::Idle; Draw(); });
		break;
	case EStep::Offer:
		if (bModels)
		{
			Say(TEXT("If you say yes, the game will:"), Ink);
			if (bNeedClaude) Say(TEXT("- Add itself to Claude's settings file. What's in it stays, and a copy of the old file is kept."), Ink);
			if (bNeedAddon) Say(TEXT("- Have Blender download Blender Lab's MCP add-on from lab.blender.org and turn it on."), Ink);
			if (bNeedOnline) Say(TEXT("- Turn on Allow Online Access in Blender, which the add-on needs. It lets Blender and its add-ons use the internet."), Ink);
			Say(FString(bNeedClaude ? TEXT("Claude has to be closed for it. ") + Exit + TEXT(" ") : FString()) + (bNeedAddon || bNeedOnline ? TEXT("Blender has to be closed for it: save your work there first.") : TEXT("")));
			Add(TEXT("Yes, set it up"), [this]() { Connect(); }, true);
			Add(TEXT("Not now"), [this]() { Step = EStep::Idle; Draw(); });
			break;
		}
		Say(TEXT("Claude isn't connected to the game yet. If you say yes, the game adds itself to Claude's settings file. What's in the file stays, and a copy of the old one is kept."), Ink);
		Say(TEXT("Claude has to be closed for it. ") + Exit);
		Add(TEXT("Yes, connect it"), [this]() { Connect(); }, true);
		Add(TEXT("Not now"), [this]() { Step = EStep::Idle; Draw(); });
		break;
	case EStep::Connecting:
		Say(Said.IsEmpty() ? FString(TEXT("Connecting Claude to the game")) : Said, Gold, 13);
		if (!bModels || Said.Contains(TEXT("Waiting"))) Say((!bModels || Said.Contains(TEXT("Claude")) ? Exit : FString(TEXT("Save your work in Blender first."))) + TEXT(" The game carries on by itself once it's closed."));
		Add(TEXT("Stop"), [this]() {
			Step = EStep::Idle;
			// (not through Ask, which may still be waiting for an answer)
			if (UOTGHelperSubsystem* H = Helper()) H->Request(TEXT("POST"), TEXT("/api/helper/setup/stop"), FString(), [](int32, TSharedPtr<FJsonValue>, const FString&) {});
			Draw();
		});
		break;
	case EStep::Connected:
		Say(bModels ? TEXT("Claude and Blender are set up.") : TEXT("Claude is connected."), Green, 13);
		if (bModels) Say(TEXT("Claude also needs its own Blender connector, once: in Claude open Plugins (Customize in some versions), then Connectors, search for Blender and install the one by Blender Lab. Then open Blender and leave it open."));
		if (bModels) Add(TEXT("Claude's guide to it"), []() { FPlatformProcess::LaunchURL(TEXT("https://claude.com/resources/tutorials/using-the-blender-connector-in-claude"), nullptr, nullptr); });
		Add(TEXT("Open Claude"), [this]() { Press(); }, true);
		break;
	case EStep::Opened:
		Say(TEXT("Claude is opening with the request typed in. Press Send there to start."), Green, 13);
		if (bModels)
		{
			Say(TEXT("Claude works in Blender by running code there, and that code could change or delete your files. Read what it asks to do before you allow it."), Gold);
			Say(TEXT("Each finished model comes to Waiting for you on this tab, with a picture of it. It goes on the course when you press Apply. Leave Blender open until then."));
			Say(TEXT("If Claude says it has no Blender tools, install its Blender connector first."));
			Add(TEXT("Claude's guide to it"), []() { FPlatformProcess::LaunchURL(TEXT("https://claude.com/resources/tutorials/using-the-blender-connector-in-claude"), nullptr, nullptr); });
		}
		else if (bMapping) Say(TEXT("It asks before it uses the game's tools: allow them. It can take half an hour or more, and uses your Claude plan. What it has marked is kept if it stops. You can play meanwhile: the finished map comes here for you to look at."));
		else Say(TEXT("It asks before it uses the game's tools: allow them. What it finds waits for your yes in the course editor, on the AI assistant tab. You can play meanwhile."));
		if (bWishes) Say(TEXT("Some of them it models in Blender. Open Blender and leave it open, and install Claude's Blender connector if you haven't."));
		Add(TEXT("Open it again"), [this]() { Press(); });
		Add(TEXT("Copy the request"), [this]() { Copy(); });
		break;
	case EStep::Failed:
		Say(Said, Warn);
		Add(TEXT("Try again"), [this]() { Press(); }, true);
		Add(TEXT("Copy the request"), [this]() { Copy(); });
		break;
	}
	V->AddSlot().AutoHeight()[Row];
	if (bCopied) V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Text(TEXT("Copied."), 12, Green)];
	Body->SetContent(V);
}
