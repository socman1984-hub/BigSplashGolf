// The host's mods, sent to those who join an online game (UOTGNetSubsystem). And the player's own put in a zip, to
// send to others by hand (Zip).
//
// What travels is a list of files, each "<the mod's folder>/<the file in it>" with its size and SHA-1. Only
// what the game reads from a mod (OTGMods.h) can be in one: its mod.json, its pictures by their parts' names,
// and .glb models in its own folders for them.
//
// Nothing that comes is trusted. A list is checked before anything is asked for or written (PathOk: no way out
// of the folder, no names Windows keeps for itself; how many files, how big), and each file once it's here
// (Problem: it is what its name says, and the game can read it) before it's put where the game looks.
//
// A host's mods go in a folder of their own beside the player's, one for each course ("Mods received/<course>"),
// so nothing of the player's is ever written over: OTGMods.h (OnCourse) says when each is used.
//
// Most of it reads or writes files, away from the game thread. Those that say "game thread" ask otg::mods.

#pragma once

#include "CoreMinimal.h"
#include "App/OTGCourseSync.h"
#include "Misc/SecureHash.h"

class FJsonValue;
namespace otg::mods { struct FMod; }

namespace otg::modpack
{
	using FFile = otg::sync::FFile;   // (Path: with its mod's folder in front, and forward slashes)

	constexpr int32 MostFiles = 500, MostMods = 50;
	constexpr int64 MostBytes = 500ll << 20;                    // (all of a list)
	constexpr int64 MostModel = 200ll << 20, MostPicture = 64ll << 20, MostAbout = 256ll << 10;

	// A folder's or file's name that's safe to make here
	bool NameOk(const FString& Name);
	// Something the game reads from a mod, by its path, and no bigger than it may be
	bool PathOk(const FString& Path, int64 Size);
	// Every path right, none twice, not too many or too big. Why: in words for the player
	bool ListOk(const TArray<FFile>& Files, FString& Why);
	TArray<TSharedPtr<FJsonValue>> ToJson(const TArray<FFile>& Files);
	bool FromJson(const TArray<TSharedPtr<FJsonValue>>& In, TArray<FFile>& Out, FString& Why);
	FString ModOf(const FString& Path);         // (the folder's name in front)
	int64 BytesOf(const TArray<FFile>& Files);
	// Why a file that came can't be used as what its path says it is (empty: it can)
	FString Problem(const FString& Path, const FString& File);

	// ---- gathering
	// A file here that could go. Types: what a course calls the model it is; none for what's on every course
	struct FOffer { FString Path, File; TArray<FString> Types; };
	// (game thread) The mods that are on: their models, and those pictures and blades that are the ones in use
	TArray<FOffer> OffersForRound();
	// (everything in one mod that can be used, in use or not)
	TArray<FOffer> OffersIn(const otg::mods::FMod& M);
	// The models a course has on it, by type ("mod:Village/pro_shop", "mod:Grove/trees/red_oak"...)
	TSet<FString> TypesOn(const FString& CourseDir);
	// The offers wanted - those on every course, and those with a type on this one - each with its mod's
	// mod.json, sized and hashed. From: where each file is here. LeftOut: how many were past the limits
	struct FPacked { TArray<FFile> Files; TArray<FString> From; int32 LeftOut = 0; };
	FPacked Pack(const TArray<FOffer>& Offers, const TSet<FString>& Types);

	// ---- getting a folder to match a list
	// (one of the player's own mods, for MakePlan)
	struct FOwn { FString Id, Dir; bool bOn = false; };
	TArray<FOwn> Owns();   // (game thread)
	struct FPlan
	{
		TSet<FString> Own;                      // (mods the player has just the same: theirs is used)
		TArray<TPair<FString, int32>> Copies;   // (a file here with the same contents, and which)
		TArray<int32> Download;                 // (indexes into the list)
		int64 Bytes = 0;                        // (of those to download)
		int32 Kept = 0;
	};
	// To: the folder to match. Look: folders where the same files may be already (nothing is sent twice)
	FPlan MakePlan(const FString& To, const TArray<FFile>& Want, const TArray<FOwn>& Own, const TArray<FString>& Look);
	// To made the list: copies and what was downloaded (into Staging, by path) put in, each checked first, and
	// what isn't in the list taken out. Bad: those left out, and why. False: it couldn't be written
	bool Place(const FString& To, const TArray<FFile>& Want, const FPlan& Plan, const FString& Staging, TArray<FString>& Bad);

	// The player's own mods as a zip, to send to someone: each with every file in it, in its folder, to be unzipped
	// into their mods folder. Away from the game thread. False: Why, and nothing is left where it was to go
	bool Zip(const TArray<FOwn>& Mods, const FString& To, FString& Why);

	// And one that came from someone, no more trusted than a host's files. In: those of its files the game reads from
	// a mod, by path, whatever folder they're in (none: the mod is called what the zip is). Skipped: how many others
	struct FZipFile { FString Path; int64 At = 0, Packed = 0, Size = 0; uint32 Crc = 0; bool bPacked = false; };
	bool LookInZip(const FString& File, TArray<FZipFile>& In, int32& Skipped, FString& Why);
	// Its mods put in the player's mods folder. One they have the same is left alone. One of the same name that
	// isn't the same: Ask changes nothing and says which (Clash), Replace moves the player's into "Mods replaced",
	// Both gives the new one another name. Away from the game thread
	enum class EClash : uint8 { Ask, Replace, Both };
	struct FOpened { TArray<FString> Added, Same, Clash, LeftOut; FString Why; };
	FOpened OpenZip(const FString& File, const FString& ModsFolder, const TArray<FOwn>& Own, EClash How);

	// A file coming in pieces, in order, hashed as it's written. Beside its place until it's whole and right
	class FIncoming
	{
	public:
		~FIncoming() { Drop(); }
		bool Open(const FString& InTo, const FFile& F, FString& Why);
		bool Add(int64 Offset, const uint8* Data, int32 N, FString& Why);
		bool IsWhole() const { return Got >= Size; }
		bool Finish(FString& Why);
		void Drop();
		bool IsOpen() const { return Writer.IsValid(); }
	private:
		TUniquePtr<FArchive> Writer;
		FSHA1 Sha;
		FString To, Hash;
		int64 Size = 0, Got = 0;
	};
}
