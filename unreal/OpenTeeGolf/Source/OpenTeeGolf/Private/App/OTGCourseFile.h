// A course as one small file (.otgcourse, JSON): what it's made of, not what it's built into. Its design
// (<id>.course.json: holes, tees, pins, hazards, looks), its shapes, trees and edits (<id>.real.json without
// its heights) and the game's own settings for it (trees, ground, rough, water, grass...). Shared with a
// friend (SOTGMainMenuCourseFiles.cpp), or kept in the online backup (OTGOnlineBackup.h); another PC builds
// the course from it, downloading its map data, heights and photos again.
// A course built on the player's own terrain files is shared with its heights, which nobody else could download
// (0.5 to 1.5 MB, packed). The backup leaves them out: an item there can't be that big.
//
// Nothing here touches the game's objects: the backup calls it away from the game thread.

#pragma once

#include "CoreMinimal.h"

class FJsonObject;

namespace otg::coursefile
{
	extern const TCHAR* const Format;
	// The game's own settings for a course, kept in its folder (lib/historydiff.js GAME_FILES)
	TArrayView<const TCHAR* const> DesignFiles();

	TSharedPtr<FJsonObject> Read(const FString& File);
	// A course someone else made, checked before any of it is used (OTGCourseCheck.cpp). Null: it isn't right, and Why
	// says so to the player
	TSharedPtr<FJsonObject> ReadShared(const FString& File, FString& Why);
	TSharedPtr<FJsonObject> CheckText(const FString& Text, FString& Why);
	// A course's place on the map as text, "way/326388023" (its builder's osmType and osmId; empty: none)
	FString MapSource(const TSharedPtr<FJsonObject>& Course, FString* OutId = nullptr);

	// The file's contents, from a course's folder in the sources and its folder in the game. Null: it can't be read.
	// (Name and the rest are the design's own where they're left empty. bForOthers: with the heights when they're the
	// player's own, or came with the course from a friend whose own they were; which aerial photo it was made with; and
	// which tree edits are of trees found there. Not for the online backup, which would take them for changes)
	TSharedPtr<FJsonObject> Make(const FString& Src, const FString& Game, const FString& Id, const FString& Name = FString(), const FString& Location = FString(), int32 Holes = 0, bool bForOthers = false);
	// A course for everyone goes without the shapes an aerial photo gave it: greens, fairways, tees and bunkers traced where
	// the map has none, the sea, streams' banks (not a stream the player changed by hand). Each is noted by its kind and one point on it (real.leftOut), and the PC
	// that gets it finds it again in its own photos (lib/photoshapes.js: the same rules). Returns how many were left out;
	// Own: of those, how many the player had reshaped, or found by clicking
	int32 LeaveOutPhotoShapes(const TSharedRef<FJsonObject>& File, int32* Own = nullptr);
	// (such a file's: they're in it)
	bool HasHeights(const TSharedPtr<FJsonObject>& File);

	// Such a file's course put where the course helper builds it from: its design in Sources/<Id> with what its sharer
	// did beside it (<Id>.shared.json, laid over what's built: server.js runShared), and the game's settings for it in
	// Games/<Id> (empty: left out). Building it is the caller's to start (UOTGHelperSubsystem::Update)
	bool Place(const TSharedRef<FJsonObject>& File, const FString& Sources, const FString& Games, const FString& Id, FString& Why);

	// ---- a course that came from the game's library of shared courses (OTGSharedCourses.h): library.json in its folder
	// in the sources says so. It's beside the player's own of the same course, so what looks for "the course built
	// from this place on the map" passes it by: the course builder (lib/builder.js courseFolder), a friend's file, the backup
	struct FCameFrom
	{
		FString Version, By, Course, Group;   // (the library's: the version, its sharer's name, whose course it is in scrambled numbers)
		int64 At = 0, Got = 0;                // (ms since 1970: out since, and got here)
		int64 Renamed = 0;                    // (and when the library last gave it another name, before this was got)
		bool IsSet() const { return !Version.IsEmpty(); }
	};
	FCameFrom ReadCameFrom(const FString& Src);
	bool WriteCameFrom(const FString& Src, const FCameFrom& From);

	// ---- for the backup
	struct FHere
	{
		FString Key, Id, Name, Where;   // (Key: its place on the map; Id: its folder here)
		FString Stamp;                  // (its files' times and sizes: the rest is still right while these are)
		FString Hash;                   // (of the file's contents)
		TArray<uint8> Packed;           // (them, zipped)
		int64 Time = 0;                 // (the latest of its files, ms since 1970)
		bool bGot = false;              // (from the library: backed up only while there's no other of this course)
	};
	struct FLook
	{
		TArray<FHere> Courses;
		TSet<FString> Changing;    // (keys of ones being built or updated just now: not to be read yet)
		bool bUnsure = false;      // (some couldn't be read: one not found may still be here)
	};
	// Every course built here from the map and in the game. Busy: ids the helper is working on. Had: the last
	// look, whose courses aren't read again unless they've changed
	FLook Look(const FString& Sources, const FString& Games, const TSet<FString>& Busy, const TArray<FHere>& Had);
	// (built from an old photo or with no map source: another PC couldn't build it)
	bool CanTravel(const FString& Key);

	TArray<uint8> Pack(const FString& Text);
	bool Unpack(const TArray<uint8>& Packed, FString& Text);
	FString HashOf(const FString& Text);
}
