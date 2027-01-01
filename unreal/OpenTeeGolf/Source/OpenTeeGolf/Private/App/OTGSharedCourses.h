// Getting a course another player shared: the Course builder's "Shared versions" (UI/Builder/SOTGCourseBuilderShared.cpp),
// the other half of OTGCourseLibrary.h, which is how one is sent and says what its files are.
// Testing: -courselibrary=off leaves it out of the game.
//
//  - The library's list - everything in it, with courses as scrambled numbers - is downloaded when the Course builder
//    opens, and once a day if there's a course from it here. It's looked through on this PC, so the server isn't told
//    which course somebody is looking at.
//  - Getting one: its locked files downloaded, opened and checked, all of it before any of it is used: that they're the
//    files the list means, that it's the course it says, the course itself (OTGCourseCheck.cpp) and each file of its
//    mods (OTGModPack.h). Then it's put in place and the course helper builds it as it does a friend's.
//  - It goes beside the player's own of the same course, in a folder of its own, unless they say to replace theirs. Its
//    folder says where it came from (otg::coursefile::FCameFrom), and its mods are kept with it (otg::mods::LibraryFor).
//
// Nothing of the player's is sent, nor the key their own shares go by.

#pragma once

#include "CoreMinimal.h"
#include "App/OTGCourseFile.h"
#include "App/OTGModPack.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "OTGSharedCourses.generated.h"

class FJsonObject;
class IHttpRequest;

UCLASS()
class UOTGSharedCourses : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	static UOTGSharedCourses* Of(const UGameInstance* GI);   // (null: none, or the add-on's off)

	// ---- the list
	struct FVersion
	{
		FString Id, Course, Group, By, Note;
		int64 Bytes = 0, At = 0;          // (At: ms since 1970)
		int64 Renamed = 0;                // (when the library's owner gave its course another name: the same way. 0: never)
		int32 Holes = 0, Trees = 0, Models = 0, Mods = 0, Other = 0;   // (what was done to it, as its checker's page counted)
		bool bPick = false;               // (recommended)
		bool bTooNew = false;             // (it needs a newer game than this)
		FString Did() const;              // ("27 holes edited · 410 trees · 6 models")
	};
	void RefreshList(bool bNow = false);
	bool HasList() const { return bHaveList; }
	const FString& ListProblem() const { return Problem; }   // (why there's none, or an old one: in words)
	// Those of a course on the map ("way/326388023"), recommended first and then the newest
	TArray<FVersion> For(const FString& Map) const;
	static FString SetNumber(const FString& Map, const FString& Set);   // (FVersion::Group of a set of holes. Empty: all it has)
	const TArray<FVersion>& Versions() const { return List; }
	const TArray<TPair<FString, FString>>& Joined() const { return Joins; }   // (two numbers, one course)
	const FVersion* Find(const FString& Id) const { return List.FindByPredicate([&](const FVersion& V) { return V.Id == Id; }); }

	// ---- the ones here
	otg::coursefile::FCameFrom From(const FString& CourseId) const;
	// The same person's later version of one that's here (null: there's none)
	const FVersion* Newer(const FString& CourseId) const;

	// ---- getting one
	struct FWant
	{
		FVersion V;
		FString Map, MapName, Location;   // (the course on the map it was found by)
		FString Name;                     // (in the player's list. Empty: its sharer's name for it)
		FString Replace;                  // (the course here to put it over. Empty: beside whatever there is)
	};
	enum class EStep : uint8 { Ask, Fetch, Open, Put, Failed };
	bool Get(const FWant& W, FString& Why);
	bool IsGetting(const FString& Id) const { return Finding(Id) != nullptr; }
	EStep StepOf(const FString& Id) const { const FGet* G = Finding(Id); return G ? G->Step : EStep::Failed; }
	FString Saying(const FString& Id) const;      // (what it's doing, or why it failed)
	int64 GotBytes(const FString& Id) const;
	void Cancel(const FString& Id);
	void TryAgain(const FString& Id);
	TFunction<void(const FString& CourseId)> OnPlaced;   // (in place, its build started)

	// ---- something's wrong with one. Kind: one of the server's (broken, not-theirs, wrong-course, rude, other)
	void Report(const FString& Id, const FString& Kind, const FString& Words, TFunction<void(bool bOk, const FString& Said)> Then);

	int32 GetRevision() const { return Revision; }

	// (away from the game thread) What came, opened and checked. Why: it isn't right, in words for the player
	struct FFile { FString Print, Sha, Key, Link; int64 Size = 0; TArray<uint8> Data; bool bHere = false; };
	struct FOpened { FString Why; TSharedPtr<FJsonObject> Course; TArray<otg::modpack::FFile> Mods; };
	static FOpened Open(const TArray<FFile>& Files, const FVersion& V, const FString& Staging);

private:
	struct FGet
	{
		FWant W;
		EStep Step = EStep::Ask;
		TArray<FFile> Files;
		int64 Going = 0;
		int32 Tries = 0, Run = 0;
		double NextAt = 0;
		FString Why;
		FOpened Opened;
	};
	FGet* Finding(const FString& Id) { return All.FindByPredicate([&](const FGet& G) { return G.W.V.Id == Id; }); }
	const FGet* Finding(const FString& Id) const { return All.FindByPredicate([&](const FGet& G) { return G.W.V.Id == Id; }); }
	bool Tick(float Dt);
	void Next(FGet& G);
	void Again(FGet& G, const FString& Why);
	void Fail(FGet& G, const FString& Why);
	void PutInPlace(FGet& G);
	bool ReadList(const FString& Text);
	void Changed() { Revision++; }
	FString Staging(const FString& Id) const;

	TArray<FVersion> List;
	TArray<TPair<FString, FString>> Joins;   // (two numbers, one course)
	FString Tag, Problem;
	FDateTime ListAt;
	bool bHaveList = false, bAsking = false;
	double AskedAt = -1e9, LookAt = 0;
	TArray<FGet> All;
	FString Busy;     // (the one something is out for)
	int32 Runs = 0, Revision = 0;
	TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> Req;
	mutable TMap<FString, otg::coursefile::FCameFrom> Froms;
	FTSTicker::FDelegateHandle TickHandle;
};
