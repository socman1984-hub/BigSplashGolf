// The game's folder in the player's Documents: courses, their sources, mods, shared files, exports and
// the library. New players get Documents\Big Splash Golf. Anyone who already has the folder from before
// the game's name changed keeps using that one: nothing is moved, so nothing can go missing.
// (lib/gamefolder.js does the same for the web version and the assistant's tools.) MPL-2.0 (unreal/LICENSING.md).
#pragma once

#include "CoreMinimal.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/Paths.h"

namespace otg::folders
{
	// The folder's name. (looked up once: it stays the same while the game runs)
	inline const FString& Name()
	{
		static const FString N = []() {
			const FString Old = TEXT("OpenTeeGolf");
			return IFileManager::Get().DirectoryExists(*FPaths::Combine(FPlatformProcess::UserDir(), Old)) ? Old : FString(TEXT("Big Splash Golf"));
		}();
		return N;
	}

	// Its full path
	inline FString Documents() { return FPaths::Combine(FPlatformProcess::UserDir(), Name()); }

	// The released game's own folder in Local (AppData\Local): settings, players, rounds, logs. The same rule,
	// told by the Saved folder in it. If both are there, the new one is in use: only this game makes it.
	// (asked before the engine has started, by OpenTeeGolfModule.cpp: everything else uses FPaths::ProjectSavedDir)
	inline FString LocalIn(const FString& Local)
	{
		IPlatformFile& Files = FPlatformFileManager::Get().GetPlatformFile();
		const FString New = FPaths::Combine(Local, TEXT("Big Splash Golf")), Old = FPaths::Combine(Local, TEXT("OpenTeeGolf"));
		if (Files.DirectoryExists(*FPaths::Combine(New, TEXT("Saved")))) return New;
		return Files.DirectoryExists(*FPaths::Combine(Old, TEXT("Saved"))) ? Old : New;
	}

	// A folder in it as the player is told of it: Documents\Big Splash Golf\Shared
	inline FString Shown(const TCHAR* Sub) { return FString::Printf(TEXT("Documents\\%s\\%s"), *Name(), Sub); }
}
