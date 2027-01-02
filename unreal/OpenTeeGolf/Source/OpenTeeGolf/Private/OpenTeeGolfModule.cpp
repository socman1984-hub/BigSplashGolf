// Big Splash Golf: the golf simulator as a standalone Unreal Engine game. MPL-2.0 (unreal/LICENSING.md).
#include "App/OTGFolders.h"
#include "Misc/CommandLine.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/Parse.h"
#include "Modules/ModuleManager.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, OpenTeeGolf, "OpenTeeGolf");

#if PLATFORM_WINDOWS && IS_MONOLITHIC && UE_BUILD_SHIPPING
// The released game's settings and saves go in AppData\Local\Big Splash Golf for new players, and stay in
// AppData\Local\OpenTeeGolf for everyone who has that already (otg::folders::LocalIn). The engine names the
// folder after the project, which keeps its old name, and fixes it before any game code runs. But it takes
// -UserDir= first, and reads that once: so it's read here, before the engine has its command line, from a
// line with just that on it. The real command line is set straight after, without it.
// (a -UserDir= the game was started with still counts)
static FDelayedAutoRegisterHelper GOTGLocalFolder(EDelayedRegisterRunPhase::StartOfEnginePreInit, []()
{
	// (looked for as plain text: FParse skips what's in quotes, and "-userdir=C:\Some folder" is all in them)
	if (FCommandLine::IsInitialized() || FString(::GetCommandLineW()).Contains(TEXT("UserDir="))) return;
	const FString Local = FPlatformProcess::UserSettingsDir();
	// (the engine stops on a command line with a long dash in it: a Windows name with one keeps the engine's folder)
	if (Local.IsEmpty() || Local.Contains(TEXT("\x2013"))) return;
	FCommandLine::Set(*FString::Printf(TEXT("-UserDir=\"%s\""), *otg::folders::LocalIn(Local)));
	FPaths::ProjectUserDir();
	FCommandLine::Reset();
});
#endif
