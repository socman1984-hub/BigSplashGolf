// The game's folder in the player's Documents: courses, their sources, mods, shared files, exports and
// the library. New players get Documents\Big Splash Golf. Anyone who already has the folder from before
// the game's name changed keeps using that one: nothing is moved, so nothing can go missing.
// (lib/gamefolder.js does the same for the web version and the assistant's tools.) MPL-2.0 (unreal/LICENSING.md).
#pragma once

#include "CoreMinimal.h"
#include "HAL/FileManager.h"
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

	// A folder in it as the player is told of it: Documents\Big Splash Golf\Shared
	inline FString Shown(const TCHAR* Sub) { return FString::Printf(TEXT("Documents\\%s\\%s"), *Name(), Sub); }
}
