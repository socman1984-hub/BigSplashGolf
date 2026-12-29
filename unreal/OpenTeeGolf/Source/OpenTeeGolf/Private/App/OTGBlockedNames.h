// Course names the game doesn't use: owners who have acted over theirs. The list is the course helper's
// (lib/blocked-course-names.json) and names are checked as it checks them (lib/blockednames.js, which says how):
// change one and change the other. Asked when a course is built, renamed, shared and hosted, and every time one
// is played, so a course built before a name was put on the list is given another first.

#pragma once

#include "CoreMinimal.h"

namespace otg::names
{
	// Where a course is on the map, as far as it's known
	struct FPlace
	{
		FString Key;       // ("w326388023": n, w or r and its OpenStreetMap number)
		FString MapName;   // (its name there)
		FString Location;
	};
	FPlace PlaceOf(const FString& OsmType, int64 OsmId, const FString& MapName, const FString& Location);
	// (of a course here: from what it was built from, if that's here)
	FPlace PlaceOf(const FString& SourcesDir, const FString& CourseId, const FString& Location);

	// Whether a course can't have this name (Owner: whose it's like)
	bool Blocked(const FString& Name, const FPlace& Place, FString* Owner = nullptr);
	// Up to four names to offer instead
	TArray<FString> Suggest(const FPlace& Place);
	// "The game doesn't use names like Pebble Beach's."
	FString Said(const FString& Owner);

	// The name changed in a course's files: what it was built from and the game's folder
	bool Rename(const FString& SourcesDir, const FString& CourseId, const FString& GameDir, const FString& Name, FString& Why);
}
