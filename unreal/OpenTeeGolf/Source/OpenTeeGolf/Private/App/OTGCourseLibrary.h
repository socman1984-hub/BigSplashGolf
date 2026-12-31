// Shared courses: a player's version of a course sent to the game's library, for anyone to get.
// Testing: -courselibrary=<server> tries it with another, and -courselibrary=off leaves it out of the game.
//
// What's sent is the course as "Share with a friend" writes it (OTGCourseFile.h) and those of the player's mods they
// ticked. It's packed as a few files, each locked with a key of its own, and sent one after another in the background:
// from the menu, in a round, and on from the last whole file if the connection drops or the game closes. A person
// checks it before anyone else can get it.
//
//  - The first file: 4 bytes of its full length (low first), then zlib of: 4 bytes of the head's length, the head (JSON),
//    the course, then the mods' small files in order. A mod file of 256 KB or more is a file of its own, so two courses
//    with the same model share it.
//  - Head: { format, v, course: <bytes>, files: [{ p: path, s: size, h: SHA-256, big: true }], changed: [words] }
//  - The server isn't told which course it is by name or number, only otg::backuplock::CourseNumber.
//
// The player has no account: a random key made here the first time says which shares are theirs. It's in
// Saved/OpenTeeGolf/shared-courses.json with what's been sent; what's still to send is in Saved/OpenTeeGolf/Sharing.

#pragma once

#include "CoreMinimal.h"
#include "App/OTGModPack.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "OTGCourseLibrary.generated.h"

class FJsonObject;
class IHttpRequest;
struct FOTGCourseInfo;

UCLASS()
class UOTGCourseLibrary : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// (false: nothing about shared courses is shown anywhere, and nothing is sent or asked for. It's an add-on:
	// HasServer, whether there's one to turn on)
	static bool Available();
	static bool HasServer();
	static const FString& Server();      // (no slash at its end. Empty: none)
	static constexpr int64 MostBytes = 50ll << 20;   // (the server's most for one)
	static constexpr int32 MostFiles = 40, MostBy = 24, MostNote = 200;

	// ---- before sharing: what would go
	struct FMod
	{
		FString Key;             // (what's ticked)
		FString Id, Name, Words; // ("15 models: clubhouse, barn and more")
		FString Picture;         // (a picture of its own to show, if it has one)
		int32 Models = 0;        // (0: its pictures and blades, on every course)
		otg::modpack::FPacked Files;
		int64 Bytes = 0;
	};
	struct FLook
	{
		FString CourseId, Problem;   // (Problem: why it can't be shared)
		bool bReady = false;
		TArray<FMod> Mods;
		TArray<FString> Missing;     // (models on it that none of the player's mods here has)
		TArray<FString> Changed;     // (what's different from the first version kept on this PC, if there is one)
		int32 Trees = 0;
		FString From;                // (another player's version from the library, not theirs alone: whose)
		bool bOther = false;         // (anything else changed that the course's file shows)
		int32 FromPhoto = 0, FromPhotoOwn = 0;   // (shapes an aerial photo gave it, which don't go; and of those, the player's own work)
		int64 Bytes = 0;             // (the course alone, as it's sent)
	};
	void LookAt(const FOTGCourseInfo& Info);
	const FLook& Look() const { return Looked; }
	int32 LookRevision() const { return LookRev; }
	int64 BytesWith(const TSet<FString>& Ticked) const;
	// A name or note others may read (empty: it's fine)
	static FString Wrong(const FString& By, const FString& Note);
	static FString Tidy(const FString& Words);   // (no line breaks or anything unseen: the server wouldn't take them)
	// The course that was looked at, sent with those mods. False: Why
	bool Share(const FOTGCourseInfo& Info, const FString& By, const FString& Note, const TSet<FString>& Ticked, FString& Why);
	const FString& LastName() const { return By; }
	bool IsMine(const FString& Version) const { return There.ContainsByPredicate([&](const FThere& T) { return T.Id == Version; }); }

	// ---- what's been shared
	enum class EState : uint8 { Packing, Uploading, Failed, Waiting, Live, Refused, Removed };
	struct FShown
	{
		FString Key;                      // (for the calls below)
		FString CourseId, Name, Where;    // (CourseId empty: it isn't on this PC)
		EState State = EState::Uploading;
		FString Why;                      // (Refused, Removed, Failed: in words; Uploading: what it's waiting for)
		int64 Bytes = 0;
		FDateTime At;                     // (UTC: sent, or in the library since)
		int32 Version = 1, Versions = 1;  // (of those of this course in the library)
	};
	TArray<FShown> Shares() const;
	int64 SentBytes(const FString& Key) const;
	void Refresh(bool bNow = false);      // (asked again if it's been a while)
	void Stop(const FString& Key);        // (one on its way)
	void TryAgain(const FString& Key);
	void TakeDown(const FString& Key);    // (waiting, or in the library)
	void Remove(const FString& Key);      // (off this list)
	const FString& GetProblem() const { return Problem; }
	int32 GetRevision() const { return Revision; }

private:
	enum class EStep : uint8 { Pack, Start, Send, Finish, Failed, There };
	struct FPart { FString Id; int64 Size = 0; bool bSent = false; };
	struct FShare
	{
		FString Key, Version, CourseId, Name, Where, Why;
		EStep Step = EStep::Pack;
		TArray<FPart> Parts;
		int64 Bytes = 0;
		int32 Again = 0;      // (begun afresh, or a file sent again, this often)
		FDateTime At;
	};
	struct FThere { FString Id, Course, State, Why; int64 Bytes = 0, Made = 0, Live = 0; };
	static FThere ReadThere(const TSharedPtr<FJsonObject>& O);

	using FThen = TFunction<void(int32 Status, const TSharedPtr<FJsonObject>& Said)>;
	void Call(const TCHAR* Verb, const FString& Path, const TArray<uint8>& Body, bool bFile, FThen Then);
	bool Tick(float Dt);
	void Next();
	void Later(FShare& S, const FString& Why);
	bool Trouble(FShare& S, int32 Status, const TSharedPtr<FJsonObject>& Said);   // (true: said, or to be tried again)
	void Fail(FShare& S, const FString& Why);
	void Drop(const FString& Key);
	void Load();
	void Save() const;
	void Changed() { Revision++; }
	FShare* Find(const FString& Key) { return All.FindByPredicate([&](const FShare& S) { return S.Key == Key; }); }
	const FShare* Find(const FString& Key) const { return All.FindByPredicate([&](const FShare& S) { return S.Key == Key; }); }
	FString Dir(const FString& Key) const;

	FString Token, By, Problem;
	TArray<FShare> All;
	TArray<FThere> There;
	TSet<FString> Hidden;
	FLook Looked;
	int32 LookRev = 0, LookRun = 0, Revision = 0;
	FString Busy;             // (the share a call is out for)
	int64 Going = 0;          // (of the file on its way)
	TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> Sending;
	double NextAt = 0, LastAsked = -1e9;
	int32 Waits = 0;
	bool bAsking = false;
	FTSTicker::FDelegateHandle TickHandle;
};
