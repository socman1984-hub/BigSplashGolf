// The online backup (an add-on, off until the player turns it on): their players, club bags, rounds and
// range games kept on the backup server (online/ in the repository; its README has the rules this follows),
// and the same on every PC they enter their sync code on. The game itself always works from the files on
// this PC; courses, settings and an unfinished round stay here.
//
// How it goes: what changed online is fetched and put in place first, then what changed here is sent. What
// changed here is found by looking - each thing's hash against the one it had when last sent or fetched
// (Saved/OpenTeeGolf/online.json) - so nothing has to say so as it's saved. Only deleting has to:
// otg::backup::Deleted. Something merely missing here (a file lost) is fetched again, never deleted online.
//
// Players, rounds and range games are locked with the sync code before they're sent (OTGBackupLock.h): the
// server can't read a name in them, and never sees the code. Bags, which name nobody, and each round's
// result (course, scores, no names) go as they are.
//
// Never while a round is being played, or its players being edited: once the menu's back, or it's over.
//
// The server isn't up yet: until DefaultServer has its address, the add-on shows nowhere and nothing is sent.
// Testing: -onlinebackup=http://127.0.0.1:8791 (the server on this PC, online/README.md), and the console's
// OTG.Backup <what> (the .cpp's end).

#pragma once

#include "CoreMinimal.h"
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

	FString Code;            // (its 20 characters)
	FString Account;         // (whose it is: the same one with a new code is carried on with)
	TArray<uint8> Secret;     // (what's sent is locked with it: OTGBackupLock.h)
	FString NextCode;        // (a new code asked for, and no answer: it may be the code by now)
	int64 Cursor = 0;        // (how far online's changes have been fetched)
	FDateTime LastOk = FDateTime(0);
	TMap<FString, FKnown> Known;
	TArray<FAsk> Asking;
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
