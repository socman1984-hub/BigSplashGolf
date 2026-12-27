// The online backup (an add-on, off until the player turns it on): their players, club bags, rounds, range
// games and courses kept on the backup server (online/ in the repository; its README has the rules this
// follows), and the same on every PC they enter their sync code on. The game itself always works from the
// files on this PC; settings and an unfinished round stay here.
//
// How it goes: what changed online is fetched and put in place first, then what changed here is sent. What
// changed here is found by looking - each thing's hash against the one it had when last sent or fetched
// (Saved/OpenTeeGolf/online.json) - so nothing has to say so as it's saved. Only deleting has to:
// otg::backup::Deleted. Something merely missing here (a file lost) is fetched again, never deleted online.
//
// A course goes as what it's made of (OTGCourseFile.h), and is never put in place by itself: another PC
// lists it, and builds it when the player says so. Nor does one made or changed on two PCs replace the other:
// the player says which to keep (Course, KeepMine). Deleting a course here leaves the one online. They're
// looked at last, away from the game thread, once the rest is sent.
//
// Players, rounds, range games and courses are locked with the sync code before they're sent
// (OTGBackupLock.h): the server can't read a player's or a course's name in them, and never sees the code.
// Bags, which name nobody, and each round's result (scores, and numbers for its players and course) go as they
// are. Here a round goes by its file's name and a course by its place on the map; the server has a scrambled
// key for each (WireKey), and the name is inside what's locked.
//
// Never while a round is being played, or its players being edited: once the menu's back, or it's over.
//
// Testing: -onlinebackup=http://127.0.0.1:8791 (the server on this PC, online/README.md), and the console's
// OTG.Backup <what> (the .cpp's end).

#pragma once

#include "CoreMinimal.h"
#include "App/OTGCourseFile.h"
#include "Containers/Ticker.h"
#include "Interfaces/IHttpRequest.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "OTGOnlineBackup.generated.h"

class FJsonObject;
struct FOTGPlayerProfile;

namespace otg::backup
{
	// There's a server to use: without one the add-on isn't there at all
	OPENTEEGOLF_API bool Available();
	// The player deleted something (Kind: player, bag, round, game): deleted online too
	OPENTEEGOLF_API void Deleted(const TCHAR* Kind, const FString& Key);
	// (a range game's Key: when it was, and which)
	OPENTEEGOLF_API FString GameKey(const TSharedPtr<FJsonObject>& Game);
	// Something was saved: looked at soon
	OPENTEEGOLF_API void Changed();
	// The round being played is over: its files can be sent, still on the course
	OPENTEEGOLF_API void RoundOver();
}

UCLASS()
class OPENTEEGOLF_API UOTGOnlineBackup : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// ---- the page's buttons (SOTGMainMenuBackup.cpp)
	bool IsSetUp() const { return !Code.IsEmpty(); }
	void Create();                       // (a new account: starts backing up)
	void Join(const FString& Typed);     // (one from another PC, by its code)
	void SyncNow();
	void Forget();                       // (off on this PC: what's online stays, and what's here)
	void DeleteOnline();                 // (everything online gone; what's here stays)
	void NewCode();
	void Download();                     // (all that's online, into a folder in Documents, opened)
	static FString Spaced(const FString& Code);   // (as it's shown: K7QMD-2XW9T-...)
	FString GetCode() const { return Spaced(Code); }

	// A player from another PC with the name of one here: the same person?
	struct FAsk { FString Id, Name, Data; int64 Changed = 0; };
	const TArray<FAsk>& Asks() const { return Asking; }
	void Answer(const FString& Id, bool bSame);

	// The courses, for the page: each one here or online
	enum class ECourse : uint8
	{
		Same,       // backed up
		Waiting,    // (to be sent)
		NotHere,    // online only: built here if the player likes
		Newer,      // changed on another PC since this one had it
		Differs,    // changed on both, or made on each: which to keep?
		Building,   // being built here
		Deleted,    // deleted online, still here
		TooBig,
	};
	struct FCourse { FString Key, Id, Name, Where; ECourse State = ECourse::Same; };
	TArray<FCourse> Courses() const;                    // (by name. Empty: none, or the server doesn't take them)
	bool LooksAfterCourses() const { return bCoursesTaken; }
	bool HasCourse(const FString& Id) const;            // (the one in this folder is online)
	bool CourseFile(const FString& Key, FString& Path); // (the one online as a file, to be built from)
	void CourseBuilding(const FString& Key);            // (it's being built from that file)
	void KeepMine(const FString& Key);                  // (the one here goes over the one online)
	void DeleteCourseOnline(const FString& Key);

	bool IsBusy() const { return bBusy; }
	bool IsWrongCode() const { return bWrongCode; }
	FString StatusLine() const;
	FString GetProblem() const { return Problem; }
	int32 GetRevision() const { return Revision; }           // (the page: something to show changed)
	int32 GetDataRevision() const { return DataRevision; }   // (players or rounds here changed)
	// The players are being edited: nothing put in place under them (said again each frame it's so)
	void Hold() { HeldUntil = FPlatformTime::Seconds() + 1; }

private:
	friend struct FOTGBackupTest;
	friend void otg::backup::Deleted(const TCHAR*, const FString&);
	friend void otg::backup::Changed();
	friend void otg::backup::RoundOver();

	// What's known of a thing online: when it changed, its hash as it was here then, and whether it's deleted
	// (bToDelete: deleted here, the server not told yet)
	struct FKnown { int64 Changed = 0; FString Hash; bool bDeleted = false, bToDelete = false; };
	// A thing here. Bytes: read when needed for a round (File)
	struct FHere { FString Kind, Key, Hash, File; TArray<uint8> Bytes; int64 Time = 0; };
	struct FThere { FString Kind, Key; int64 Changed = 0; bool bDeleted = false; TArray<uint8> Bytes; };

	static FString IdOf(const FString& Kind, const FString& Key) { return Kind + TEXT("/") + Key; }
	// (as the server has it: a round's or course's key says which course, so it's scrambled)
	FString WireKey(const FString& Kind, const FString& Key) const;
	FString WireId(const FString& Id) const;
	// What came, opened: its own key and bytes in place of the server's. False: not to be read, or not known here
	bool Open(FThere& T, const FString& Data, const TMap<FString, FHere>& Here) const;
	FString CourseNumber(const FString& CourseId);
	TMap<FString, FString> CourseNumbers;   // (by its folder here)
	bool Ready() const;
	bool Held() const;
	bool Tick(float);
	void Load();
	void Save() const;
	void Soon(double Seconds);
	void Finish(const FString& Why, double Again);
	void Shown() { Revision++; }

	using FThen = TFunction<void(int32, TSharedPtr<FJsonObject>)>;
	void Call(const TCHAR* Verb, const FString& Path, const FString& WithCode, const FString& Body, FThen Then);
	bool TakeNextCode();
	static FString Trouble(int32 Status, const TSharedPtr<FJsonObject>& Said);

	TMap<FString, FHere> LookHere();
	static int64 TimeOf(const FHere& H, const FKnown* K);
	void Pull();
	void Push();
	void Pushed(int32 Status, TSharedPtr<FJsonObject> Said, const TArray<FHere>& Sent, const TArray<FString>& Gone);
	void Put(const FThere& T, TMap<FString, FHere>& Here);
	void PutPlayer(const FThere& T, const FHere* H, bool bHereWins);
	FString Write(const FThere& T);
	void Remove(const FString& Kind, const FString& Key);
	void Link(const FString& From, const FOTGPlayerProfile& To);
	void DownloadPage(const FString& Folder, int64 Since, int32 Got);

	// A course as it is online; its contents are kept in Saved/OpenTeeGolf/OnlineCourses, ready to build
	struct FCourseThere { int64 Changed = 0; FString Hash, Name, Where; };
	void PutCourse(const FThere& T);
	void LookAtCourses();
	void SettleCourses();
	void KeepCourse(const FString& Key, const TArray<uint8>& Packed, const FCourseThere& C);
	void DropCourse(const FString& Key);
	void DropCourses();
	ECourse StateOf(const otg::coursefile::FHere& C) const;
	static FString CoursePath(const FString& Key);

	FString Code;            // (its 20 characters)
	FString Account;         // (whose it is: the same one with a new code is carried on with)
	TArray<uint8> Secret;     // (what's sent is locked with it: OTGBackupLock.h)
	FString NextCode;        // (a new code asked for, and no answer: it may be the code by now)
	int64 Cursor = 0;        // (how far online's changes have been fetched)
	FDateTime LastOk = FDateTime(0);
	TMap<FString, FKnown> Known;
	TArray<FAsk> Asking;
	// (Known has each course's too: its hash here, when it was the same as the one online of that time)
	TMap<FString, FCourseThere> CoursesThere;   // (by key)
	TMap<FString, int64> CoursesComing;         // (being built from the one online of that time)
	TSet<FString> CoursesMine;                  // (the player said the one here is the one to keep)
	otg::coursefile::FLook CoursesHere;
	bool bCoursesTaken = false;                 // (the server takes courses)
	bool bCoursesLooked = false;                // (they've been looked at in this go)
	TMap<FString, FString> Refused;   // (what the server wouldn't take, by its hash: not sent again until it changes)

	TMap<FString, TTuple<FDateTime, int64, FString>> Hashes;   // (the round files': when, how long, the hash)
	bool bBusy = false, bApplying = false, bWrongCode = false, bLookedAgain = false;
	int32 Goes = 0, BatchMost = 10;
	uint32 Run = 0;          // (forgotten or joined anew: answers still on their way are ignored)
	double NextAt = 0, HeldUntil = 0;
	FString Problem, Note;
	int32 Revision = 0, DataRevision = 0;
	TWeakObjectPtr<UWorld> OverIn;   // (the world whose round is over)
	FTSTicker::FDelegateHandle Ticker;
};
