// See OTGOnlineBackup.h.

#include "App/OTGOnlineBackup.h"
#include "App/OTGFolders.h"

#include "App/OTGAddOns.h"
#include "App/OTGBackupLock.h"
#include "App/OTGHelperSubsystem.h"
#include "Async/Async.h"
#include "Course/OTGCourseSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProcess.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "JsonObjectConverter.h"
#include "Misc/App.h"
#include "Misc/Base64.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "Round/OTGClubs.h"
#include "Round/OTGCalibration.h"
#include "Round/OTGGameHistory.h"
#include "Round/OTGHistory.h"
#include "Round/OTGPlayers.h"
#include "Round/OTGRound.h"
#include "Round/OTGRoundKeep.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGBackup, Log, All);

namespace
{
	// (online/README.md. Empty: the add-on is nowhere to be seen)
	const TCHAR* DefaultServer = TEXT("https://api.bigsplashgolf.com");

	const FString& BackupServer()
	{
		static const FString S = []() {
			FString X;
			if (!FParse::Value(FCommandLine::Get(), TEXT("onlinebackup="), X)) X = DefaultServer;
			while (X.RemoveFromEnd(TEXT("/"))) {}
			// (a sync code never travels unencrypted, but to this PC itself)
			const bool bOk = X.StartsWith(TEXT("https://")) || X.StartsWith(TEXT("http://127.0.0.1:")) || X.StartsWith(TEXT("http://localhost:"));
			return bOk ? X : FString();
		}();
		return S;
	}

	const double BackupEvery = 30 * 60, BackupRetry = 5 * 60;   // (seconds: looked at again; and after no answer)
	constexpr int64 BackupBatchBytes = 700 * 1024;             // (in one push; the server takes 1.5 MB of base64)
	constexpr int32 BackupFormat = 2;                          // (how the server keeps things: FORMAT in online/src/check.js)
	constexpr int64 BackupItemBytes = 500000;                  // (the server's most for one thing, locked)

	UOTGOnlineBackup* TheBackup = nullptr;   // (the game's, for the otg::backup calls)

	int64 BackupMs(const FDateTime& Utc) { return (Utc - FDateTime(1970, 1, 1)).GetTicks() / ETimespan::TicksPerMillisecond; }

	FString BackupHash(const TArray<uint8>& B)
	{
		uint8 D[FSHA1::DigestSize];
		FSHA1::HashBuffer(B.GetData(), B.Num(), D);
		return BytesToHex(D, FSHA1::DigestSize);
	}
	TArray<uint8> BackupBytes(const FString& S)
	{
		const FTCHARToUTF8 U(*S);
		return TArray<uint8>(reinterpret_cast<const uint8*>(U.Get()), U.Length());
	}
	FString BackupText(const TArray<uint8>& B)
	{
		const FUTF8ToTCHAR T(reinterpret_cast<const ANSICHAR*>(B.GetData()), B.Num());
		return FString(T.Length(), T.Get());
	}
	FString BackupJson(const TSharedRef<FJsonObject>& O)
	{
		FString S;
		FJsonSerializer::Serialize(O, TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&S));
		return S;
	}
	TSharedPtr<FJsonObject> BackupParse(const FString& S)
	{
		TSharedPtr<FJsonObject> O;
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(S), O);
		return O;
	}
	// (whole or not at all: beside it first, then in its place)
	bool BackupWrite(const FString& Path, const TArray<uint8>& B)
	{
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		const FString Part = Path + TEXT(".part");
		return FFileHelper::SaveArrayToFile(B, *Part) && IFileManager::Get().Move(*Path, *Part, true, true);
	}

	// The account's key as the server keeps it, locked with the code; and back
	FString BackupBox(const FString& Code, const TArray<uint8>& Key) { return FBase64::Encode(otg::backuplock::Lock(otg::backuplock::KeyOf(Code), TEXT("key"), Key)); }
	bool BackupOpenBox(const FString& Code, const FString& Box, TArray<uint8>& Key)
	{
		TArray<uint8> B;
		return FBase64::Decode(Box, B) && otg::backuplock::Unlock(otg::backuplock::KeyOf(Code), TEXT("key"), B, Key) && Key.Num() == 32;
	}
	FString BackupOpening(const FString& Code, const TArray<uint8>& Key)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("token"), otg::backuplock::TokenOf(Code));
		O->SetStringField(TEXT("box"), BackupBox(Code, Key));
		return BackupJson(O);
	}
	// (a bag names nobody: it goes as it is)
	bool BackupLocked(const FString& Kind) { return Kind != TEXT("bag"); }
	// A thing's data as it came, opened
	bool BackupOpen(const TArray<uint8>& Key, const FString& Kind, const FString& Id, const FString& Data, TArray<uint8>& Out)
	{
		if (!BackupLocked(Kind)) return FBase64::Decode(Data, Out);
		TArray<uint8> B;
		if (FBase64::Decode(Data, B) && otg::backuplock::Unlock(Key, Id, B, Out)) return true;
		UE_LOG(LogOTGBackup, Warning, TEXT("Online backup: couldn't open %s"), *Id);
		return false;
	}

	FString BackupPlayer(const FOTGPlayerProfile& P)
	{
		FString S;
		FJsonObjectConverter::UStructToJsonObjectString(P, S, 0, 0, 0, nullptr, false);
		return S;
	}
	bool BackupReadPlayer(const FString& S, FOTGPlayerProfile& P)
	{
		return FJsonObjectConverter::JsonObjectStringToUStruct(S, &P) && !P.Id.IsEmpty() && !P.Name.IsEmpty();
	}
	// (the rounds a profile has played, from both copies: two PCs' rounds in one afternoon are all kept)
	int32 BackupAddRounds(TArray<FOTGPlayedRound>& To, const TArray<FOTGPlayedRound>& From)
	{
		int32 Added = 0;
		for (const FOTGPlayedRound& R : From)
		{
			auto Same = [&](const FOTGPlayedRound& X) { return X.Course == R.Course && FMath::Abs((X.At - R.At).GetTotalSeconds()) < 1.5; };
			if (!To.ContainsByPredicate(Same)) { To.Add(R); Added++; }
		}
		if (Added) To.StableSort([](const FOTGPlayedRound& A, const FOTGPlayedRound& B) { return A.At < B.At; });
		return Added;
	}

	// A round's file name from the server: just that, never a way to another folder
	bool BackupRoundName(const FString& K)
	{
		return K.EndsWith(TEXT(".otground")) && !K.Contains(TEXT("..")) && K == FPaths::GetCleanFilename(K) && K == FPaths::MakeValidFileName(K);
	}

	// (words for the server's columns: no control characters, no longer than it takes)
	FString BackupWord(const FString& S, int32 Most)
	{
		FString X;
		for (TCHAR C : S) if (C >= 32 && C != 127) X.AppendChar(C);
		return X.Left(Most);
	}
	// A round's file with its name in front (2 bytes of its length, low first): its key doesn't say it
	TArray<uint8> BackupNamed(const FString& Name, const TArray<uint8>& B)
	{
		const TArray<uint8> N = BackupBytes(Name);
		TArray<uint8> Out;
		Out.Reserve(2 + N.Num() + B.Num());
		Out.Add(uint8(N.Num()));
		Out.Add(uint8(N.Num() >> 8));
		Out.Append(N);
		Out.Append(B);
		return Out;
	}
	bool BackupUnnamed(TArray<uint8>& B, FString& Name)
	{
		const int32 N = B.Num() < 2 ? 0 : B[0] | B[1] << 8;
		if (!N || B.Num() < 2 + N) return false;
		Name = BackupText(TArray<uint8>(&B[2], N));
		B.RemoveAt(0, 2 + N);
		return true;
	}
	// A round's result, for leaderboards later (online/src/check.js). Course: its number (CourseNumber)
	TSharedPtr<FJsonObject> BackupResult(const FOTGHistoryRound& R, const FString& Course)
	{
		if (!R.Players.Num() || R.Players.Num() > 16) return nullptr;
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("course"), Course);
		// (kept in this PC's time: near enough by the clock's offset now)
		O->SetNumberField(TEXT("started"), double(FMath::Max<int64>(0, BackupMs(R.Start - (FDateTime::Now() - FDateTime::UtcNow())))));
		O->SetStringField(TEXT("format"), R.Format.IsEmpty() ? FString(TEXT("stroke")) : BackupWord(R.Format, 40));
		O->SetBoolField(TEXT("finished"), R.bFinished);
		O->SetBoolField(TEXT("gimmes"), R.bGimmes);
		O->SetBoolField(TEXT("autoPutt"), R.bAutoPutt);
		O->SetBoolField(TEXT("boost"), R.bBoost);
		TArray<TSharedPtr<FJsonValue>> Ps;
		for (int32 i = 0; i < R.Players.Num(); i++)
		{
			const FOTGHistoryPlayer& P = R.Players[i];
			TSharedRef<FJsonObject> X = MakeShared<FJsonObject>();
			X->SetStringField(TEXT("id"), BackupWord(P.Id, 100));
			X->SetStringField(TEXT("tee"), BackupWord(P.Tee.IsEmpty() ? R.Tee : P.Tee, 60));
			X->SetNumberField(TEXT("holes"), FMath::Clamp(R.HolesPlayed(i), 0, 100));
			X->SetNumberField(TEXT("strokes"), FMath::Clamp(R.Strokes(i), 0, 10000));
			X->SetNumberField(TEXT("par"), FMath::Clamp(R.Par(i), 0, 1000));
			X->SetNumberField(TEXT("handicap"), FMath::IsFinite(P.Handicap) ? FMath::Clamp(P.Handicap, -100.f, 100.f) : 0.f);
			Ps.Add(MakeShared<FJsonValueObject>(X));
		}
		O->SetArrayField(TEXT("players"), Ps);
		return O;
	}

	// (as typed, with or without its dashes: the 20 characters. The server says whether it's a real one)
	FString BackupTidy(const FString& Typed)
	{
		FString X;
		for (TCHAR C : Typed.ToUpper()) if (C != TEXT('-') && !FChar::IsWhitespace(C)) X.AppendChar(C == TEXT('O') ? TEXT('0') : C == TEXT('I') || C == TEXT('L') ? TEXT('1') : C);
		if (X.Len() != 20) return FString();
		for (TCHAR C : X) if (!((C >= TEXT('0') && C <= TEXT('9')) || (C >= TEXT('A') && C <= TEXT('Z')))) return FString();
		return X;
	}
}

FString otg::backup::GameKey(const TSharedPtr<FJsonObject>& G)
{
	FString When, Kind;
	return G.IsValid() && G->TryGetStringField(TEXT("when"), When) && G->TryGetStringField(TEXT("kind"), Kind) ? When + TEXT(" ") + Kind : FString();
}

bool otg::backup::Available() { return !BackupServer().IsEmpty(); }

void otg::backup::Deleted(const TCHAR* Kind, const FString& Key)
{
	// (also with the add-on ticked off for now: told once it's back on)
	UOTGOnlineBackup* B = TheBackup;
	if (!B || !B->IsSetUp() || B->bApplying || Key.IsEmpty()) return;
	// (never online: nothing to delete there)
	UOTGOnlineBackup::FKnown* K = B->Known.Find(UOTGOnlineBackup::IdOf(Kind, Key));
	if (!K || K->bDeleted) return;
	K->bToDelete = true;
	K->Changed = FMath::Max(BackupMs(FDateTime::UtcNow()), K->Changed + 1);
	B->Save();
	B->Soon(5);
}

void otg::backup::Changed()
{
	if (TheBackup && !TheBackup->bApplying) TheBackup->Soon(5);
}

void otg::backup::RoundOver()
{
	if (!TheBackup) return;
	TheBackup->OverIn = TheBackup->GetGameInstance()->GetWorld();
	TheBackup->Soon(5);
}

// ------------------------------------------------------------------ on and off

void UOTGOnlineBackup::Initialize(FSubsystemCollectionBase& Collection)
{
	Collection.InitializeDependency<UOTGHelperSubsystem>();
	Super::Initialize(Collection);
	if (!otg::backup::Available()) return;
	// (the tests' made-up rounds are never sent)
	const FString Args = FCommandLine::Get();
	if (Args.Contains(TEXT("-historytest")) || Args.Contains(TEXT("-secondscreentest")) || Args.Contains(TEXT("historyautoplay=")) || Args.Contains(TEXT("-targettest"))) return;
	TheBackup = this;
	Load();
	Soon(4);
	if (UOTGHelperSubsystem* H = GetGameInstance()->GetSubsystem<UOTGHelperSubsystem>()) H->OnJobDone.AddWeakLambda(this, [](const FOTGHelperJob&) { otg::backup::Changed(); });
	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UOTGOnlineBackup::Tick), 0.5f);
}

void UOTGOnlineBackup::Deinitialize()
{
	if (TheBackup == this) TheBackup = nullptr;
	Run++;
	FTSTicker::GetCoreTicker().RemoveTicker(Ticker);
	Super::Deinitialize();
}

bool UOTGOnlineBackup::Ready() const { return IsSetUp() && !bWrongCode && otg::addons::On(TEXT("backup")); }

bool UOTGOnlineBackup::Held() const
{
	if (FPlatformTime::Seconds() < HeldUntil) return true;
	UWorld* W = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (!W) return true;
	return OverIn.Get() != W && bool(TActorIterator<AOTGRound>(W));
}

void UOTGOnlineBackup::Soon(double Seconds)
{
	const double At = FPlatformTime::Seconds() + Seconds;
	NextAt = NextAt > 0 ? FMath::Min(NextAt, At) : At;
}

bool UOTGOnlineBackup::Tick(float)
{
	if (bBusy || NextAt <= 0 || FPlatformTime::Seconds() < NextAt || !Ready() || Held()) return true;
	NextAt = 0;
	bBusy = true;
	bLookedAgain = bCoursesLooked = false;
	Goes = 0;
	BatchMost = 10;
	Problem.Empty();
	Shown();
	Pull();
	return true;
}

void UOTGOnlineBackup::Finish(const FString& Why, double Again)
{
	bBusy = false;
	Problem = Why;
	if (Why.IsEmpty()) LastOk = FDateTime::UtcNow();
	else UE_LOG(LogOTGBackup, Warning, TEXT("Online backup: %s"), *Why);
	Save();
	Soon(Again);
	Shown();
}

namespace
{
	FString BackupStatePath() { return FPaths::ProjectSavedDir() / TEXT("OpenTeeGolf") / TEXT("online.json"); }
}

void UOTGOnlineBackup::Load()
{
	FString S;
	if (!FFileHelper::LoadFileToString(S, *BackupStatePath())) return;
	const TSharedPtr<FJsonObject> O = BackupParse(S);
	FString Server;
	// (another server's: a test's, or one from before. Its code means nothing here)
	if (!O.IsValid() || !O->TryGetStringField(TEXT("server"), Server) || Server != BackupServer()) return;
	FString KeyText;
	if (!O->TryGetStringField(TEXT("key"), KeyText) || !FBase64::Decode(KeyText, Secret) || Secret.Num() != 32) return;
	O->TryGetStringField(TEXT("code"), Code);
	O->TryGetStringField(TEXT("nextCode"), NextCode);
	O->TryGetStringField(TEXT("account"), Account);
	O->TryGetNumberField(TEXT("cursor"), Cursor);
	if (FString At; O->TryGetStringField(TEXT("lastOk"), At)) FDateTime::ParseIso8601(*At, LastOk);
	// (from when the server had rounds and courses by name: it has none of them now, and they're sent again)
	int32 Format = 1;
	O->TryGetNumberField(TEXT("format"), Format);
	const bool bNamed = Format < BackupFormat;
	if (bNamed) Cursor = 0;
	const TSharedPtr<FJsonObject>* Items = nullptr;
	if (O->TryGetObjectField(TEXT("items"), Items))
		for (const auto& X : (*Items)->Values)
		{
			const TSharedPtr<FJsonObject>* I = nullptr;
			if (!X.Value.IsValid() || !X.Value->TryGetObject(I)) continue;
			FKnown K;
			(*I)->TryGetNumberField(TEXT("changed"), K.Changed);
			(*I)->TryGetStringField(TEXT("hash"), K.Hash);
			(*I)->TryGetBoolField(TEXT("deleted"), K.bDeleted);
			(*I)->TryGetBoolField(TEXT("toDelete"), K.bToDelete);
			if (const FString Id(*X.Key); !bNamed || !(Id.StartsWith(TEXT("round/")) || Id.StartsWith(TEXT("course/")))) Known.Add(Id, K);
		}
	const TArray<TSharedPtr<FJsonValue>>* As = nullptr;
	if (O->TryGetArrayField(TEXT("asking"), As))
		for (const TSharedPtr<FJsonValue>& V : *As)
		{
			const TSharedPtr<FJsonObject>* I = nullptr;
			if (!V.IsValid() || !V->TryGetObject(I)) continue;
			FAsk A;
			(*I)->TryGetStringField(TEXT("id"), A.Id);
			(*I)->TryGetStringField(TEXT("name"), A.Name);
			(*I)->TryGetStringField(TEXT("data"), A.Data);
			(*I)->TryGetNumberField(TEXT("changed"), A.Changed);
			Asking.Add(A);
		}
	O->TryGetBoolField(TEXT("coursesTaken"), bCoursesTaken);
	const TSharedPtr<FJsonObject>* Cs = nullptr;
	// (from before there were courses: any online were passed over, so it's all fetched again)
	if (bNamed) DropCourses();
	else if (!O->TryGetObjectField(TEXT("courses"), Cs)) Cursor = 0;
	else
		for (const auto& X : (*Cs)->Values)
		{
			const TSharedPtr<FJsonObject>* I = nullptr;
			if (!X.Value.IsValid() || !X.Value->TryGetObject(I)) continue;
			const FString Key(*X.Key);
			if (int64 Coming = 0; (*I)->TryGetNumberField(TEXT("coming"), Coming)) CoursesComing.Add(Key, Coming);
			FCourseThere C;
			if (!(*I)->TryGetNumberField(TEXT("changed"), C.Changed)) continue;
			(*I)->TryGetStringField(TEXT("hash"), C.Hash);
			(*I)->TryGetStringField(TEXT("name"), C.Name);
			(*I)->TryGetStringField(TEXT("where"), C.Where);
			// (its file lost: all of it fetched again)
			if (FPaths::FileExists(CoursePath(Key))) CoursesThere.Add(Key, C);
			else Cursor = 0;
		}
}

void UOTGOnlineBackup::Save() const
{
	if (Code.IsEmpty()) { IFileManager::Get().Delete(*BackupStatePath(), false, true, true); return; }
	TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetStringField(TEXT("server"), BackupServer());
	O->SetNumberField(TEXT("format"), BackupFormat);
	O->SetStringField(TEXT("code"), Code);
	if (!NextCode.IsEmpty()) O->SetStringField(TEXT("nextCode"), NextCode);
	O->SetStringField(TEXT("key"), FBase64::Encode(Secret));
	O->SetStringField(TEXT("account"), Account);
	O->SetNumberField(TEXT("cursor"), double(Cursor));
	if (LastOk.GetTicks()) O->SetStringField(TEXT("lastOk"), LastOk.ToIso8601());
	TSharedRef<FJsonObject> Items = MakeShared<FJsonObject>();
	for (const auto& K : Known)
	{
		TSharedRef<FJsonObject> I = MakeShared<FJsonObject>();
		I->SetNumberField(TEXT("changed"), double(K.Value.Changed));
		I->SetStringField(TEXT("hash"), K.Value.Hash);
		if (K.Value.bDeleted) I->SetBoolField(TEXT("deleted"), true);
		if (K.Value.bToDelete) I->SetBoolField(TEXT("toDelete"), true);
		Items->SetObjectField(K.Key, I);
	}
	O->SetObjectField(TEXT("items"), Items);
	TArray<TSharedPtr<FJsonValue>> As;
	for (const FAsk& A : Asking)
	{
		TSharedRef<FJsonObject> I = MakeShared<FJsonObject>();
		I->SetStringField(TEXT("id"), A.Id);
		I->SetStringField(TEXT("name"), A.Name);
		I->SetStringField(TEXT("data"), A.Data);
		I->SetNumberField(TEXT("changed"), double(A.Changed));
		As.Add(MakeShared<FJsonValueObject>(I));
	}
	O->SetArrayField(TEXT("asking"), As);
	O->SetBoolField(TEXT("coursesTaken"), bCoursesTaken);
	TSharedRef<FJsonObject> Cs = MakeShared<FJsonObject>();
	auto CourseAt = [&](const FString& Key) {
		const TSharedPtr<FJsonObject>* Had = nullptr;
		if (Cs->TryGetObjectField(Key, Had)) return (*Had).ToSharedRef();
		TSharedRef<FJsonObject> I = MakeShared<FJsonObject>();
		Cs->SetObjectField(Key, I);
		return I;
	};
	for (const auto& C : CoursesThere)
	{
		TSharedRef<FJsonObject> I = CourseAt(C.Key);
		I->SetNumberField(TEXT("changed"), double(C.Value.Changed));
		I->SetStringField(TEXT("hash"), C.Value.Hash);
		I->SetStringField(TEXT("name"), C.Value.Name);
		I->SetStringField(TEXT("where"), C.Value.Where);
	}
	for (const auto& C : CoursesComing) CourseAt(C.Key)->SetNumberField(TEXT("coming"), double(C.Value));
	O->SetObjectField(TEXT("courses"), Cs);
	if (!BackupWrite(BackupStatePath(), BackupBytes(BackupJson(O)))) UE_LOG(LogOTGBackup, Warning, TEXT("Online backup: couldn't write %s"), *BackupStatePath());
}

// ------------------------------------------------------------------ talking to the server

void UOTGOnlineBackup::Call(const TCHAR* Verb, const FString& Path, const FString& WithCode, const FString& Body, FThen Then)
{
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> R = FHttpModule::Get().CreateRequest();
	R->SetURL(BackupServer() + Path);
	R->SetVerb(Verb);
	R->SetTimeout(60);
	if (!WithCode.IsEmpty()) R->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + otg::backuplock::TokenOf(WithCode));
	if (!Body.IsEmpty())
	{
		R->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
		R->SetContentAsString(Body);
	}
	TWeakObjectPtr<UOTGOnlineBackup> Self(this);
	R->OnProcessRequestComplete().BindLambda([Self, Then, Asked = Run](FHttpRequestPtr, FHttpResponsePtr Res, bool bOk) {
		if (!Self.IsValid() || Self->Run != Asked) return;
		const int32 Status = bOk && Res.IsValid() ? Res->GetResponseCode() : 0;
		TSharedPtr<FJsonObject> Said = Status ? BackupParse(Res->GetContentAsString()) : nullptr;
		// (a page that isn't the server's: a hotel's sign-in, say)
		Then(Said.IsValid() ? Status : 0, Said);
	});
	R->ProcessRequest();
}

// The code isn't right: the new one that was asked for, with no answer, may be. True: tried
bool UOTGOnlineBackup::TakeNextCode()
{
	if (NextCode.IsEmpty()) return false;
	Code = NextCode;
	NextCode.Empty();
	Save();
	Pull();
	return true;
}

FString UOTGOnlineBackup::Trouble(int32 Status, const TSharedPtr<FJsonObject>& Said)
{
	FString Error;
	if (Said.IsValid()) Said->TryGetStringField(TEXT("error"), Error);
	if (!Status) return TEXT("Couldn't reach the online backup. Your rounds are safe on this PC, and it tries again by itself.");
	if (Status == 401) return TEXT("That sync code doesn't work. Check it, or it may have been changed or deleted from another PC.");
	if (Status == 429) return TEXT("Too many tries just now. Wait a minute.");
	// (all of it together, not this player's own)
	if (Error == TEXT("no-room")) return TEXT("The online backup is out of room for now. Your rounds are safe on this PC. Try again another day.");
	if (Error == TEXT("full")) return TEXT("Your online backup is full. Your rounds are still saved on this PC.");
	return FString::Printf(TEXT("The online backup had a problem (%d). Your rounds are safe on this PC, and it tries again by itself."), Status);
}

// ------------------------------------------------------------------ what the server calls things

FString UOTGOnlineBackup::WireKey(const FString& Kind, const FString& Key) const
{
	// (one of a course only known by the server's key: SettleCourses)
	if (Kind == TEXT("course")) return Key.StartsWith(TEXT("~")) ? Key.RightChop(1) : otg::backuplock::Scramble(Secret, IdOf(Kind, Key));
	if (Kind != TEXT("round")) return Key;
	// (its time, as its name starts: 20261206-170658)
	bool bTime = Key.Len() > 15 && Key[8] == TEXT('-');
	for (int32 i = 0; bTime && i < 15; i++) bTime = i == 8 || (Key[i] >= TEXT('0') && Key[i] <= TEXT('9'));
	return (bTime ? Key.Left(15) : FString(TEXT("00000000-000000"))) + TEXT("-") + otg::backuplock::Scramble(Secret, IdOf(Kind, Key));
}

FString UOTGOnlineBackup::WireId(const FString& Id) const
{
	FString Kind, Key;
	Id.Split(TEXT("/"), &Kind, &Key);
	return IdOf(Kind, WireKey(Kind, Key));
}

bool UOTGOnlineBackup::Open(FThere& T, const FString& Data, const TMap<FString, FHere>& Here) const
{
	const bool bRound = T.Kind == TEXT("round"), bCourse = T.Kind == TEXT("course");
	const FString Wire = T.Key;
	if (!T.bDeleted)
	{
		if (!BackupOpen(Secret, T.Kind, IdOf(T.Kind, Wire), Data, T.Bytes)) return false;
		if (bRound && !BackupUnnamed(T.Bytes, T.Key)) return false;
		if (bCourse)
		{
			FString Text;
			const TSharedPtr<FJsonObject>* Course = nullptr;
			const TSharedPtr<FJsonObject> J = otg::coursefile::Unpack(T.Bytes, Text) ? BackupParse(Text) : nullptr;
			if (!J.IsValid() || !J->TryGetObjectField(TEXT("course"), Course)) return false;
			T.Key = otg::coursefile::MapSource(*Course);
		}
		return WireKey(T.Kind, T.Key) == Wire;
	}
	if (!bRound && !bCourse) return true;
	// (deleted: nothing in it says what it was, so it's looked for among what's known here)
	auto Is = [&](const FString& Id) {
		if (!Id.StartsWith(T.Kind + TEXT("/")) || WireId(Id) != IdOf(T.Kind, Wire)) return false;
		T.Key = Id.RightChop(T.Kind.Len() + 1);
		return true;
	};
	for (const auto& X : Known) if (Is(FString(X.Key))) return true;
	for (const auto& X : Here) if (Is(FString(X.Key))) return true;
	for (const auto& X : CoursesThere) if (Is(IdOf(TEXT("course"), X.Key))) return true;
	// (a course may be here all the same: they're looked at last)
	T.Key = TEXT("~") + Wire;
	return bCourse;
}

// (a course from the map: by its number there, so it's one course however it's named. Any other by its folder)
FString UOTGOnlineBackup::CourseNumber(const FString& CourseId)
{
	if (const FString* N = CourseNumbers.Find(CourseId)) return *N;
	FString Map;
	const UOTGHelperSubsystem* H = GetGameInstance()->GetSubsystem<UOTGHelperSubsystem>();
	if (H && H->HasSource(CourseId)) Map = otg::coursefile::MapSource(otg::coursefile::Read(FPaths::Combine(H->SourcesDir(), CourseId, CourseId + TEXT(".course.json"))));
	return CourseNumbers.Add(CourseId, otg::backuplock::CourseNumber(Map.IsEmpty() ? TEXT("folder/") + CourseId : Map));
}

// ------------------------------------------------------------------ what's here

TMap<FString, UOTGOnlineBackup::FHere> UOTGOnlineBackup::LookHere()
{
	TMap<FString, FHere> Out;
	auto Add = [&](const TCHAR* Kind, const FString& Key, TArray<uint8>&& Bytes, int64 Time) {
		FHere H;
		H.Kind = Kind;
		H.Key = Key;
		H.Hash = BackupHash(Bytes);
		H.Bytes = MoveTemp(Bytes);
		H.Time = Time;
		Out.Add(IdOf(H.Kind, Key), MoveTemp(H));
	};
	const int64 Edited = BackupMs(IFileManager::Get().GetTimeStamp(*(FPaths::ProjectSavedDir() / TEXT("OpenTeeGolf") / TEXT("players.json"))));
	// (a bag's own time isn't kept: 0, now if it's changed since it was known, and online's if it never was)
	auto Bag = [&](const FString& Player) {
		const FString Key = Player.IsEmpty() ? FString(TEXT("all")) : Player;
		FString Codes;
		if (otg::clubs::Kept(Player, Codes)) Add(TEXT("bag"), Key, BackupBytes(Codes), 0);
	};
	Bag(FString());
	for (const FOTGPlayerProfile& P : FOTGPlayers::Load())
	{
		if (P.Id.IsEmpty() || P.Name.IsEmpty()) continue;
		Add(TEXT("player"), P.Id, BackupBytes(BackupPlayer(P)), Edited);
		Bag(P.Id);
	}
	for (const TSharedPtr<FJsonValue>& V : otg::gamehistory::Raw())
	{
		const TSharedPtr<FJsonObject> G = V.IsValid() ? V->AsObject() : nullptr;
		// (a game never changes once played)
		if (const FString Key = otg::backup::GameKey(G); !Key.IsEmpty()) Add(TEXT("game"), Key, BackupBytes(BackupJson(G.ToSharedRef())), 1);
	}
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(otg::history::Folder() / TEXT("*.otground")), true, false);
	for (const FString& F : Files)
	{
		FHere H;
		H.Kind = TEXT("round");
		H.Key = F;
		H.File = otg::history::Folder() / F;
		const FDateTime At = IFileManager::Get().GetTimeStamp(*H.File);
		const int64 Size = IFileManager::Get().FileSize(*H.File);
		H.Time = BackupMs(At);
		auto* Had = Hashes.Find(F);
		if (!Had || Had->Get<0>() != At || Had->Get<1>() != Size)
		{
			TArray<uint8> B;
			if (!FFileHelper::LoadFileToArray(B, *H.File)) continue;
			Had = &Hashes.Add(F, MakeTuple(At, Size, BackupHash(B)));
		}
		H.Hash = Had->Get<2>();
		Out.Add(IdOf(H.Kind, F), MoveTemp(H));
	}
	return Out;
}

// When a thing here changed, for the newer to win: always after the copy it was changed from, so a PC
// whose clock is slow still wins with a real change
int64 UOTGOnlineBackup::TimeOf(const FHere& H, const FKnown* K)
{
	const int64 T = H.Time > 0 ? H.Time : K ? BackupMs(FDateTime::UtcNow()) : 1;
	return K ? FMath::Max(T, K->Changed + 1) : T;
}

// ------------------------------------------------------------------ fetching

void UOTGOnlineBackup::Pull()
{
	Call(TEXT("GET"), FString::Printf(TEXT("/v1/changes?since=%lld"), Cursor), Code, FString(), [this](int32 Status, TSharedPtr<FJsonObject> Said) {
		if (Status == 401) { if (!TakeNextCode()) { bWrongCode = true; Finish(Trouble(Status, Said), BackupRetry); } return; }
		if (Status == 200) NextCode.Empty();
		const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
		int64 Next = 0;
		if (Status != 200 || !Said->TryGetArrayField(TEXT("items"), Items) || !Said->TryGetNumberField(TEXT("next"), Next)) { Finish(Trouble(Status == 200 ? 0 : Status, Said), Status == 429 ? 70 : BackupRetry); return; }
		// (nothing's sent to a server that would keep it another way)
		int32 Format = 1;
		Said->TryGetNumberField(TEXT("format"), Format);
		if (Format != BackupFormat)
		{
			Finish(Format < BackupFormat ? TEXT("The online backup is being updated. Your rounds are safe on this PC, and it tries again by itself.") : TEXT("Update the game to carry on backing up. Your rounds are safe on this PC."), BackupRetry);
			return;
		}
		const TArray<TSharedPtr<FJsonValue>>* Kinds = nullptr;
		bCoursesTaken = Said->TryGetArrayField(TEXT("kinds"), Kinds) && Kinds->ContainsByPredicate([](const TSharedPtr<FJsonValue>& V) { FString K; return V.IsValid() && V->TryGetString(K) && K == TEXT("course"); });
		// (a round started, or the players opened, meanwhile: all this again once that's over)
		if (Held()) { bBusy = false; Soon(2); Shown(); return; }
		if (Items->Num())
		{
			TGuardValue<bool> Guard(bApplying, true);
			TMap<FString, FHere> Here = LookHere();
			for (const TSharedPtr<FJsonValue>& V : *Items)
			{
				const TSharedPtr<FJsonObject>* I = nullptr;
				FThere T;
				if (!V.IsValid() || !V->TryGetObject(I) || !(*I)->TryGetStringField(TEXT("kind"), T.Kind) || !(*I)->TryGetStringField(TEXT("key"), T.Key)) continue;
				(*I)->TryGetNumberField(TEXT("changed"), T.Changed);
				(*I)->TryGetBoolField(TEXT("deleted"), T.bDeleted);
				FString Data;
				if (!T.bDeleted && !(*I)->TryGetStringField(TEXT("data"), Data)) continue;
				if (!Open(T, Data, Here)) continue;
				Put(T, Here);
			}
		}
		Cursor = Next;
		Save();
		bool bMore = false;
		Said->TryGetBoolField(TEXT("more"), bMore);
		if (bMore) Pull();
		// (which players are the same decides whose the rounds here are: sent once that's answered)
		else if (Asking.Num()) Finish(FString(), BackupEvery);
		else Push();
	});
}

// One change from online put in place here - or not, if the one here is newer: that's sent next
void UOTGOnlineBackup::Put(const FThere& T, TMap<FString, FHere>& Here)
{
	if (T.Kind == TEXT("course")) { PutCourse(T); return; }
	const FString Id = IdOf(T.Kind, T.Key);
	FKnown* K = Known.Find(Id);
	const FHere* H = Here.Find(Id);
	if (T.Kind == TEXT("player")) Asking.RemoveAll([&](const FAsk& A) { return A.Id == T.Key; });   // (a newer word on it, or it's gone)

	if (!H && K && K->bToDelete && K->Changed > T.Changed) return;   // (deleted here since)
	// (what changed here since it was last known, if later than this, wins)
	const bool bEdited = H && (!K || K->Hash != H->Hash);
	const bool bHereWins = bEdited && H->Hash != BackupHash(T.Bytes) && TimeOf(*H, K) > T.Changed && !(T.bDeleted && !K);

	if (T.bDeleted)
	{
		if (H && !bHereWins) { Remove(T.Kind, T.Key); DataRevision++; }
		Known.Add(Id, FKnown{ T.Changed, FString(), true, false });
		return;
	}
	if (T.Kind == TEXT("player")) { PutPlayer(T, H, bHereWins); return; }
	if (bHereWins) { Known.Add(Id, FKnown{ T.Changed, BackupHash(T.Bytes), false, false }); return; }
	if (H && H->Hash == BackupHash(T.Bytes)) { Known.Add(Id, FKnown{ T.Changed, H->Hash, false, false }); return; }
	const FString Hash = Write(T);
	if (Hash.IsEmpty()) return;
	DataRevision++;
	Known.Add(Id, FKnown{ T.Changed, Hash, false, false });
}

void UOTGOnlineBackup::PutPlayer(const FThere& T, const FHere* H, bool bHereWins)
{
	const FString Id = IdOf(T.Kind, T.Key);
	FOTGPlayerProfile P;
	if (!BackupReadPlayer(BackupText(T.Bytes), P) || P.Id != T.Key) return;
	TArray<FOTGPlayerProfile> All = FOTGPlayers::Load();
	FOTGPlayerProfile* Mine = All.FindByPredicate([&](const FOTGPlayerProfile& X) { return X.Id == P.Id; });
	if (!Mine)
	{
		// (someone here with that name, not yet online: the same person?)
		const FString Name = P.Name.TrimStartAndEnd();
		if (All.ContainsByPredicate([&](const FOTGPlayerProfile& X) { return X.Name.TrimStartAndEnd().Equals(Name, ESearchCase::IgnoreCase) && !Known.Contains(IdOf(T.Kind, X.Id)); }))
		{
			Asking.Add(FAsk{ P.Id, Name, BackupText(T.Bytes), T.Changed });
			return;
		}
		All.Add(P);
	}
	else if (bHereWins) BackupAddRounds(Mine->Rounds, P.Rounds);
	else
	{
		const TArray<FOTGPlayedRound> Played = Mine->Rounds;
		*Mine = P;
		// (rounds played here since, only known here: kept, and so sent back)
		if (H && (!Known.Contains(Id) || Known[Id].Hash != H->Hash)) BackupAddRounds(Mine->Rounds, Played);
	}
	FOTGPlayers::Save(All);
	DataRevision++;
	FString Now;
	bool bAsOnline = false;
	for (const FOTGPlayerProfile& X : FOTGPlayers::Load())
		if (X.Id == P.Id)
		{
			Now = BackupHash(BackupBytes(BackupPlayer(X)));
			bAsOnline = !bHereWins && X.Rounds.Num() == P.Rounds.Num();
		}
	Known.Add(Id, FKnown{ T.Changed, bAsOnline ? Now : FString(), false, false });   // (no hash: it differs from online's, so it's sent)
}

// (its hash as LookHere will have it: a newer game may have written more than this one keeps. Empty: not written)
FString UOTGOnlineBackup::Write(const FThere& T)
{
	if (T.Kind == TEXT("round")) return BackupRoundName(T.Key) && BackupWrite(otg::history::Folder() / T.Key, T.Bytes) ? BackupHash(T.Bytes) : FString();
	if (T.Kind == TEXT("bag"))
	{
		TArray<FString> Codes;
		BackupText(T.Bytes).ParseIntoArray(Codes, TEXT(","));
		const FString Player = T.Key == TEXT("all") ? FString() : T.Key;
		otg::clubs::SetBag(Player, Codes);
		FString Now;
		return otg::clubs::Kept(Player, Now) ? BackupHash(BackupBytes(Now)) : FString();
	}
	if (T.Kind == TEXT("game"))
	{
		const TSharedPtr<FJsonObject> G = BackupParse(BackupText(T.Bytes));
		if (!G.IsValid() || otg::backup::GameKey(G) != T.Key) return FString();
		TArray<TSharedPtr<FJsonValue>> All = otg::gamehistory::Raw();
		All.RemoveAll([&](const TSharedPtr<FJsonValue>& V) { return V.IsValid() && otg::backup::GameKey(V->AsObject()) == T.Key; });
		All.Add(MakeShared<FJsonValueObject>(G));
		return otg::gamehistory::Keep(All) ? BackupHash(BackupBytes(BackupJson(G.ToSharedRef()))) : FString();
	}
	return FString();   // (a newer game's kind of thing)
}

void UOTGOnlineBackup::Remove(const FString& Kind, const FString& Key)
{
	if (Kind == TEXT("round")) { if (BackupRoundName(Key)) otg::history::Delete(otg::history::Folder() / Key); }
	else if (Kind == TEXT("bag")) otg::clubs::ClearBag(Key == TEXT("all") ? FString() : Key);
	else if (Kind == TEXT("game"))
	{
		TArray<TSharedPtr<FJsonValue>> All = otg::gamehistory::Raw();
		All.RemoveAll([&](const TSharedPtr<FJsonValue>& V) { return V.IsValid() && otg::backup::GameKey(V->AsObject()) == Key; });
		otg::gamehistory::Keep(All);
	}
	else if (Kind == TEXT("player"))
	{
		TArray<FOTGPlayerProfile> All = FOTGPlayers::Load();
		All.RemoveAll([&](const FOTGPlayerProfile& P) { return P.Id == Key; });
		FOTGPlayers::Save(All);
	}
}

// ------------------------------------------------------------------ sending

void UOTGOnlineBackup::Push()
{
	TMap<FString, FHere> Here = LookHere();
	// (gone from here without being deleted: fetched again, once)
	bool bLost = false;
	for (auto It = Known.CreateIterator(); It; ++It)
	{
		const FKnown& K = It.Value();
		// (a bag goes with its player, and says so when it's cleared)
		if (K.bDeleted || K.bToDelete || Here.Contains(It.Key()) || It.Key().StartsWith(TEXT("bag/"))) continue;
		if (It.Key().StartsWith(TEXT("course/"))) continue;   // (SettleCourses)
		bLost = true;
		It.RemoveCurrent();
	}
	if (bLost && !bLookedAgain)
	{
		UE_LOG(LogOTGBackup, Display, TEXT("Online backup: something's missing here, fetching it again"));
		bLookedAgain = true;
		Cursor = 0;
		Pull();
		return;
	}

	if (bCoursesTaken && bCoursesLooked)
		for (const otg::coursefile::FHere& C : CoursesHere.Courses)
		{
			if (StateOf(C) != ECourse::Waiting) continue;
			FHere H;
			H.Kind = TEXT("course");
			H.Key = C.Key;
			H.Hash = C.Hash;
			H.Bytes = C.Packed;
			// (chosen over the one online, or put back there: later than that)
			const FCourseThere* There = CoursesThere.Find(C.Key);
			H.Time = CoursesMine.Contains(C.Key) ? FMath::Max(BackupMs(FDateTime::UtcNow()), There ? There->Changed + 1 : 0) : C.Time;
			Here.Add(IdOf(H.Kind, H.Key), MoveTemp(H));
		}

	TArray<TSharedPtr<FJsonValue>> Items;
	TArray<FHere> Sent;
	TArray<FString> Gone;
	int64 Bytes = 0;
	auto Add = [&](const FString& Kind, const FString& Key, int64 Changed) {
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("kind"), Kind);
		O->SetStringField(TEXT("key"), WireKey(Kind, Key));
		O->SetNumberField(TEXT("changed"), double(Changed));
		Items.Add(MakeShared<FJsonValueObject>(O));
		return O;
	};
	for (const auto& X : Known)
	{
		if (!X.Value.bToDelete || Here.Contains(X.Key) || Items.Num() >= BatchMost) continue;
		FString Kind, Key;
		X.Key.Split(TEXT("/"), &Kind, &Key);
		Add(Kind, Key, X.Value.Changed)->SetBoolField(TEXT("deleted"), true);
		Gone.Add(X.Key);
	}
	for (const auto& X : Here)
	{
		if (Items.Num() >= BatchMost || Bytes >= BackupBatchBytes) break;
		const FKnown* K = Known.Find(X.Key);
		if ((K && !K->bDeleted && K->Hash == X.Value.Hash) || Refused.FindRef(X.Key) == X.Value.Hash) continue;
		FHere H = X.Value;
		TSharedPtr<FJsonObject> Result;
		if (H.Kind == TEXT("round"))
		{
			FOTGHistoryRound R;
			// (one that can't be read isn't a round to keep)
			if (FFileHelper::LoadFileToArray(H.Bytes, *H.File) && BackupHash(H.Bytes) == H.Hash && otg::history::Decode(H.Bytes, R)) Result = BackupResult(R, CourseNumber(R.CourseId));
			if (!Result.IsValid()) { Refused.Add(X.Key, H.Hash); continue; }
		}
		if (H.Kind == TEXT("round")) H.Bytes = BackupNamed(H.Key, H.Bytes);
		if (H.Bytes.Num() && BackupLocked(H.Kind)) H.Bytes = otg::backuplock::Lock(Secret, WireId(X.Key), H.Bytes);
		if (!H.Bytes.Num() || H.Bytes.Num() > BackupItemBytes) { Refused.Add(X.Key, H.Hash); continue; }
		if (Items.Num() && Bytes + H.Bytes.Num() > BackupBatchBytes) continue;
		H.Time = TimeOf(H, K);
		TSharedRef<FJsonObject> O = Add(H.Kind, H.Key, H.Time);
		O->SetStringField(TEXT("data"), FBase64::Encode(H.Bytes));
		if (Result.IsValid()) O->SetObjectField(TEXT("result"), Result);
		Bytes += H.Bytes.Num();
		H.Bytes.Empty();
		Sent.Add(MoveTemp(H));
	}
	if (!Items.Num())
	{
		if (bCoursesTaken && !bCoursesLooked) LookAtCourses();
		else Finish(FString(), BackupEvery);
		return;
	}

	TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetArrayField(TEXT("items"), Items);
	Call(TEXT("POST"), TEXT("/v1/push"), Code, BackupJson(Body), [this, Sent, Gone](int32 Status, TSharedPtr<FJsonObject> Said) { Pushed(Status, Said, Sent, Gone); });
}

void UOTGOnlineBackup::Pushed(int32 Status, TSharedPtr<FJsonObject> Said, const TArray<FHere>& Sent, const TArray<FString>& Gone)
{
	if (Status == 401) { if (!TakeNextCode()) { bWrongCode = true; Finish(Trouble(Status, Said), BackupRetry); } return; }
	FString Error;
	if (Said.IsValid()) Said->TryGetStringField(TEXT("error"), Error);
	// (it won't take one of them: one at a time from here, and that one left out)
	if ((Status == 400 || Status == 413) && Error != TEXT("full"))
	{
		if (Sent.Num() + Gone.Num() > 1) { BatchMost = 1; Push(); return; }
		if (Sent.Num()) Refused.Add(IdOf(Sent[0].Kind, Sent[0].Key), Sent[0].Hash);
		else if (FKnown* K = Known.Find(Gone[0])) { K->bToDelete = false; K->bDeleted = true; }
		UE_LOG(LogOTGBackup, Warning, TEXT("Online backup: the server wouldn't take %s"), Sent.Num() ? *Sent[0].Key : *Gone[0]);
		Push();
		return;
	}
	const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
	int64 From = 0, Rev = 0;
	if (Status != 200 || !Said->TryGetArrayField(TEXT("items"), Items) || !Said->TryGetNumberField(TEXT("from"), From) || !Said->TryGetNumberField(TEXT("rev"), Rev))
	{
		Finish(Trouble(Status == 200 ? 0 : Status, Said), Status == 429 ? 70 : BackupRetry);
		return;
	}
	TSet<FString> Saved;
	for (const TSharedPtr<FJsonValue>& V : *Items)
	{
		const TSharedPtr<FJsonObject>* I = nullptr;
		FString Kind, Key;
		bool b = false;
		if (V.IsValid() && V->TryGetObject(I) && (*I)->TryGetStringField(TEXT("kind"), Kind) && (*I)->TryGetStringField(TEXT("key"), Key) && (*I)->TryGetBoolField(TEXT("saved"), b) && b) Saved.Add(IdOf(Kind, Key));
	}
	// (not saved: online has it already, or a newer one, which the next fetch brings. Still so after a few
	// goes: left as it is)
	bool bBehind = false;
	const bool bLetBe = Goes >= 3;
	for (const FHere& H : Sent)
	{
		const FString Id = IdOf(H.Kind, H.Key);
		if (H.Kind == TEXT("course"))
		{
			const otg::coursefile::FHere* C = CoursesHere.Courses.FindByPredicate([&](const otg::coursefile::FHere& X) { return X.Key == H.Key && X.Hash == H.Hash; });
			if (Saved.Contains(WireId(Id)) && C)
			{
				Known.Add(Id, FKnown{ H.Time, H.Hash, false, false });
				KeepCourse(H.Key, C->Packed, FCourseThere{ H.Time, C->Hash, C->Name, C->Where });
				CoursesMine.Remove(H.Key);
			}
			else if (bLetBe) Refused.Add(Id, H.Hash);
			else bBehind = true;
			continue;
		}
		if (Saved.Contains(WireId(Id)) || bLetBe) Known.Add(Id, FKnown{ H.Time, H.Hash, false, false });
		else bBehind = true;
	}
	for (const FString& Id : Gone)
	{
		if (Saved.Contains(WireId(Id)) || bLetBe) { FKnown& K = Known.FindOrAdd(Id); K.bToDelete = false; K.bDeleted = true; K.Hash.Empty(); if (Id.StartsWith(TEXT("course/"))) DropCourse(Id.RightChop(7)); }
		else bBehind = true;
	}
	// (nothing but these since the last fetch: no need to fetch them back)
	if (From == Cursor && !bBehind) Cursor = Rev;
	Save();
	Shown();
	UE_LOG(LogOTGBackup, Display, TEXT("Online backup: %d sent, %d saved"), Sent.Num() + Gone.Num(), Saved.Num());
	if (Held()) { bBusy = false; Soon(2); Shown(); return; }
	if (bBehind) { Goes++; Pull(); }
	else Push();
}

// ------------------------------------------------------------------ courses

FString UOTGOnlineBackup::CoursePath(const FString& Key)
{
	return FPaths::ProjectSavedDir() / TEXT("OpenTeeGolf") / TEXT("OnlineCourses") / otg::coursefile::HashOf(Key) + TEXT(".course");
}

void UOTGOnlineBackup::KeepCourse(const FString& Key, const TArray<uint8>& Packed, const FCourseThere& C)
{
	if (BackupWrite(CoursePath(Key), Packed)) CoursesThere.Add(Key, C);
}

void UOTGOnlineBackup::DropCourse(const FString& Key)
{
	CoursesThere.Remove(Key);
	CoursesMine.Remove(Key);
	IFileManager::Get().Delete(*CoursePath(Key), false, true, true);
}

void UOTGOnlineBackup::DropCourses()
{
	CoursesThere.Empty();
	CoursesComing.Empty();
	CoursesMine.Empty();
	IFileManager::Get().DeleteDirectory(*FPaths::GetPath(CoursePath(FString())), false, true);
}

// A course changed online: noted, and kept to be built if the player says so. The one here is left alone
void UOTGOnlineBackup::PutCourse(const FThere& T)
{
	const FString Id = IdOf(T.Kind, T.Key);
	if (T.bDeleted)
	{
		DropCourse(T.Key);
		CoursesComing.Remove(T.Key);
		// (its hash here stays: sent again only if it's changed, or the player says so)
		FKnown& K = Known.FindOrAdd(Id);
		K.Changed = T.Changed;
		K.bDeleted = true;
		K.bToDelete = false;
		return;
	}
	Known.Remove(IdOf(T.Kind, TEXT("~") + WireKey(T.Kind, T.Key)));   // (deleted once, and sent again since)
	FString Text;
	if (!otg::coursefile::CanTravel(T.Key) || !otg::coursefile::Unpack(T.Bytes, Text)) return;
	const TSharedPtr<FJsonObject> J = BackupParse(Text);
	if (!J.IsValid()) return;
	FCourseThere C;
	C.Changed = T.Changed;
	C.Hash = otg::coursefile::HashOf(Text);
	J->TryGetStringField(TEXT("name"), C.Name);
	J->TryGetStringField(TEXT("location"), C.Where);
	const FCourseThere* Had = CoursesThere.Find(T.Key);
	const bool bSame = Had && Had->Hash == C.Hash;
	if (FKnown* K = Known.Find(Id))
	{
		if (K->bToDelete && K->Changed <= T.Changed) Known.Remove(Id);   // (changed since it was deleted here)
		else if (K->bDeleted) Known.Remove(Id);
		else if (!K->bToDelete && bSame && K->Changed == Had->Changed) K->Changed = T.Changed;
	}
	if (!bSame) CoursesMine.Remove(T.Key);   // (the player chose over another one)
	KeepCourse(T.Key, T.Bytes, C);
}

// The courses here read, away from the game thread, and then what's changed is sent
void UOTGOnlineBackup::LookAtCourses()
{
	bCoursesLooked = true;
	const UOTGHelperSubsystem* H = GetGameInstance()->GetSubsystem<UOTGHelperSubsystem>();
	const UOTGCourseSubsystem* S = GetGameInstance()->GetSubsystem<UOTGCourseSubsystem>();
	if (!H || !S) { Finish(FString(), BackupEvery); return; }
	TSet<FString> Busy;
	for (const FOTGHelperJob& J : H->GetQueue()) if (J.IsActive() && !J.CourseId.IsEmpty()) Busy.Add(J.CourseId);
	TWeakObjectPtr<UOTGOnlineBackup> Self(this);
	Async(EAsyncExecution::ThreadPool, [Self, Asked = Run, Sources = H->SourcesDir(), Games = S->CoursesFolder(), Busy, Had = CoursesHere.Courses]() {
		const double T0 = FPlatformTime::Seconds();
		TSharedRef<otg::coursefile::FLook, ESPMode::ThreadSafe> Look = MakeShared<otg::coursefile::FLook, ESPMode::ThreadSafe>(otg::coursefile::Look(Sources, Games, Busy, Had));
		const double Took = FPlatformTime::Seconds() - T0;
		AsyncTask(ENamedThreads::GameThread, [Self, Asked, Look, Took]() {
			if (!Self.IsValid() || Self->Run != Asked) return;
			UE_LOG(LogOTGBackup, Display, TEXT("Online backup: %d courses looked at in %.1f s"), Look->Courses.Num(), Took);
			Self->CoursesHere = MoveTemp(*Look);
			Self->SettleCourses();
			Self->Save();
			Self->Shown();
			if (Self->Held()) { Self->bBusy = false; Self->Soon(2); Self->Shown(); return; }
			Self->Push();
		});
	});
}

// What's here against what's online
void UOTGOnlineBackup::SettleCourses()
{
	TSet<FString> Here;
	for (const otg::coursefile::FHere& C : CoursesHere.Courses)
	{
		Here.Add(C.Key);
		const FString Id = IdOf(TEXT("course"), C.Key);
		// (deleted online before this PC had seen it there)
		if (FKnown Gone; Known.RemoveAndCopyValue(IdOf(TEXT("course"), TEXT("~") + WireKey(TEXT("course"), C.Key)), Gone) && !Known.Contains(Id)) Known.Add(Id, Gone);
		if (const FKnown* K = Known.Find(Id); K && K->bToDelete) continue;
		// (built from the one online. Not quite the same as it, as it's made on this PC, but nobody's changed it)
		int64 Built = 0;
		if (CoursesComing.RemoveAndCopyValue(C.Key, Built)) Known.Add(Id, FKnown{ Built, C.Hash, false, false });
		if (const FCourseThere* There = CoursesThere.Find(C.Key); There && There->Hash == C.Hash) Known.Add(Id, FKnown{ There->Changed, C.Hash, false, false });
	}
	if (CoursesHere.bUnsure) return;
	// (gone from here: if it's made again from the map, that isn't a change to the one online, which stays)
	for (auto It = Known.CreateIterator(); It; ++It)
	{
		const FString Key = It.Key().RightChop(7);
		if (!It.Key().StartsWith(TEXT("course/")) || Here.Contains(Key) || CoursesHere.Changing.Contains(Key) || It.Value().bToDelete) continue;
		if (It.Value().bDeleted) It.Value().Hash.Empty();
		else It.RemoveCurrent();
	}
	for (auto It = CoursesComing.CreateIterator(); It; ++It)
		if (!Here.Contains(It.Key()) && !CoursesHere.Changing.Contains(It.Key())) It.RemoveCurrent();
}

UOTGOnlineBackup::ECourse UOTGOnlineBackup::StateOf(const otg::coursefile::FHere& C) const
{
	const FString Id = IdOf(TEXT("course"), C.Key);
	if (CoursesComing.Contains(C.Key)) return ECourse::Building;
	if (Refused.FindRef(Id) == C.Hash) return ECourse::TooBig;
	if (CoursesMine.Contains(C.Key)) return ECourse::Waiting;
	const FKnown* K = Known.Find(Id);
	const FCourseThere* There = CoursesThere.Find(C.Key);
	if (K && (K->bDeleted || K->bToDelete)) return K->bDeleted && !K->Hash.IsEmpty() && K->Hash != C.Hash ? ECourse::Waiting : ECourse::Deleted;
	if (!There) return ECourse::Waiting;
	if (!K) return There->Hash == C.Hash ? ECourse::Same : ECourse::Differs;
	const bool bEdited = K->Hash != C.Hash;
	if (There->Changed == K->Changed) return bEdited ? ECourse::Waiting : ECourse::Same;
	return bEdited ? ECourse::Differs : ECourse::Newer;
}

TArray<UOTGOnlineBackup::FCourse> UOTGOnlineBackup::Courses() const
{
	TArray<FCourse> Out;
	if (!bCoursesTaken) return Out;
	TSet<FString> Here;
	for (const otg::coursefile::FHere& C : CoursesHere.Courses) { Here.Add(C.Key); Out.Add(FCourse{ C.Key, C.Id, C.Name, C.Where, StateOf(C) }); }
	for (const auto& C : CoursesThere)
	{
		if (Here.Contains(C.Key)) continue;
		if (const FKnown* K = Known.Find(IdOf(TEXT("course"), C.Key)); K && K->bToDelete) continue;
		Out.Add(FCourse{ C.Key, FString(), C.Value.Name, C.Value.Where, CoursesComing.Contains(C.Key) || CoursesHere.Changing.Contains(C.Key) ? ECourse::Building : ECourse::NotHere });
	}
	Out.StableSort([](const FCourse& A, const FCourse& B) { return A.Name.Compare(B.Name, ESearchCase::IgnoreCase) < 0; });
	return Out;
}

bool UOTGOnlineBackup::HasCourse(const FString& Id) const
{
	if (!Ready()) return false;
	const otg::coursefile::FHere* C = CoursesHere.Courses.FindByPredicate([&](const otg::coursefile::FHere& X) { return X.Id == Id; });
	return C && CoursesThere.Contains(C->Key);
}

bool UOTGOnlineBackup::CourseFile(const FString& Key, FString& Path)
{
	TArray<uint8> B;
	FString Text;
	if (!CoursesThere.Contains(Key) || !FFileHelper::LoadFileToArray(B, *CoursePath(Key)) || !otg::coursefile::Unpack(B, Text)) return false;
	Path = FPaths::GetPath(CoursePath(Key)) / TEXT("build.otgcourse");
	return BackupWrite(Path, BackupBytes(Text));
}

void UOTGOnlineBackup::CourseBuilding(const FString& Key)
{
	const FCourseThere* C = CoursesThere.Find(Key);
	if (!C) return;
	CoursesComing.Add(Key, C->Changed);
	CoursesMine.Remove(Key);
	CoursesHere.Changing.Add(Key);
	CoursesHere.Courses.RemoveAll([&](const otg::coursefile::FHere& X) { return X.Key == Key; });
	Save();
	Shown();
}

void UOTGOnlineBackup::KeepMine(const FString& Key)
{
	Known.Remove(IdOf(TEXT("course"), Key));
	Refused.Remove(IdOf(TEXT("course"), Key));
	CoursesMine.Add(Key);
	Save();
	SyncNow();
}

void UOTGOnlineBackup::DeleteCourseOnline(const FString& Key)
{
	const FCourseThere* C = CoursesThere.Find(Key);
	if (!C || bBusy) return;
	FKnown& K = Known.FindOrAdd(IdOf(TEXT("course"), Key));
	K.Changed = FMath::Max3(BackupMs(FDateTime::UtcNow()), K.Changed + 1, C->Changed + 1);
	K.bToDelete = true;
	Save();
	SyncNow();
}

// ------------------------------------------------------------------ the same player on two PCs

void UOTGOnlineBackup::Answer(const FString& Id, bool bSame)
{
	const int32 i = Asking.IndexOfByPredicate([&](const FAsk& A) { return A.Id == Id; });
	if (i == INDEX_NONE || bBusy) return;
	const FAsk A = Asking[i];
	Asking.RemoveAt(i);
	FOTGPlayerProfile P;
	if (BackupReadPlayer(A.Data, P))
	{
		TGuardValue<bool> Guard(bApplying, true);
		TArray<FOTGPlayerProfile> All = FOTGPlayers::Load();
		const FOTGPlayerProfile* Mine = bSame ? All.FindByPredicate([&](const FOTGPlayerProfile& X) { return X.Name.TrimStartAndEnd().Equals(A.Name, ESearchCase::IgnoreCase) && !Known.Contains(IdOf(TEXT("player"), X.Id)); }) : nullptr;
		if (Mine) Link(FString(Mine->Id), P);
		else { All.Add(P); FOTGPlayers::Save(All); }
		// (sent back if it has rounds from here now)
		FString Hash;
		for (const FOTGPlayerProfile& X : FOTGPlayers::Load()) if (X.Id == P.Id && X.Rounds.Num() == P.Rounds.Num()) Hash = BackupHash(BackupBytes(BackupPlayer(X)));
		Known.Add(IdOf(TEXT("player"), P.Id), FKnown{ A.Changed, Hash, false, false });
		DataRevision++;
	}
	Save();
	if (!Asking.Num()) SyncNow();
	Shown();
}

// The player here becomes the one online: that id everywhere this PC has the old one, and both their rounds
void UOTGOnlineBackup::Link(const FString& From, const FOTGPlayerProfile& To)
{
	TArray<FOTGPlayerProfile> All = FOTGPlayers::Load();
	for (FOTGPlayerProfile& P : All)
		if (P.Id == From)
		{
			const TArray<FOTGPlayedRound> Played = P.Rounds;
			P = To;
			BackupAddRounds(P.Rounds, Played);
		}
	FOTGPlayers::Save(All);
	if (otg::clubs::HasOwn(From))
	{
		if (!otg::clubs::HasOwn(To.Id)) otg::clubs::SetBag(To.Id, otg::clubs::Bag(From));
		otg::clubs::ClearBag(From);
	}
	otg::calibration::Move(From, To.Id);
	FOTGRoundSetup S = FOTGPlayers::LoadSetup();
	for (FString& Id : S.Picked) if (Id == From) Id = To.Id;
	if (FString Team; S.Teams.RemoveAndCopyValue(From, Team)) S.Teams.Add(To.Id, Team);
	FOTGPlayers::SaveSetup(S);
	if (FString Me; GConfig && GConfig->GetString(TEXT("OpenTeeGolf"), TEXT("OnlineProfile"), Me, GGameUserSettingsIni) && Me == From)
	{
		GConfig->SetString(TEXT("OpenTeeGolf"), TEXT("OnlineProfile"), *To.Id, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	auto Rename = [&](FOTGHistoryRound& R) {
		bool b = false;
		for (FOTGHistoryPlayer& P : R.Players) if (P.Id == From) { P.Id = To.Id; b = true; }
		return b;
	};
	for (const otg::history::FSaved& H : otg::history::List())
	{
		FOTGHistoryRound R = *H.Rec;
		if (Rename(R)) BackupWrite(H.Path, otg::history::Encode(R));
	}
	// (and the unfinished round, with its part of the history in it)
	FString Text;
	if (const TSharedPtr<FJsonObject> O = FFileHelper::LoadFileToString(Text, *otg::unfinished::Path()) ? BackupParse(Text) : nullptr)
	{
		const TArray<TSharedPtr<FJsonValue>>* Ps = nullptr;
		if (O->TryGetArrayField(TEXT("players"), Ps))
			for (const TSharedPtr<FJsonValue>& V : *Ps)
			{
				const TSharedPtr<FJsonObject>* X = nullptr;
				FString Id;
				if (V.IsValid() && V->TryGetObject(X) && (*X)->TryGetStringField(TEXT("id"), Id) && Id == From) (*X)->SetStringField(TEXT("id"), To.Id);
			}
		FString H;
		TArray<uint8> B;
		FOTGHistoryRound R;
		if (O->TryGetStringField(TEXT("history"), H) && FBase64::Decode(H, B) && otg::history::Decode(B, R) && Rename(R)) O->SetStringField(TEXT("history"), FBase64::Encode(otg::history::Encode(R)));
		BackupWrite(otg::unfinished::Path(), BackupBytes(BackupJson(O.ToSharedRef())));
	}
	UE_LOG(LogOTGBackup, Display, TEXT("Online backup: %s here is the one online"), *To.Name);
}

// ------------------------------------------------------------------ the page's buttons

FString UOTGOnlineBackup::Spaced(const FString& C)
{
	FString S;
	for (int32 i = 0; i < C.Len(); i++) { if (i && i % 5 == 0) S += TEXT("-"); S.AppendChar(C[i]); }
	return S;
}

FString UOTGOnlineBackup::StatusLine() const
{
	if (bBusy) return Note.IsEmpty() ? FString(TEXT("Working on it...")) : Note;
	if (!IsSetUp()) return TEXT("Not set up on this PC");
	if (Asking.Num()) return TEXT("Waiting for your answer above");
	if (!LastOk.GetTicks()) return TEXT("Not backed up yet");
	const FDateTime At = LastOk + (FDateTime::Now() - FDateTime::UtcNow());
	return At.GetDate() == FDateTime::Now().GetDate() ? At.ToString(TEXT("Last backed up today at %H:%M")) : At.ToString(TEXT("Last backed up %d %b %Y at %H:%M"));
}

void UOTGOnlineBackup::SyncNow()
{
	if (bBusy) return;
	bWrongCode = false;
	NextAt = FPlatformTime::Seconds();
	Shown();
}

void UOTGOnlineBackup::Create()
{
	if (bBusy || IsSetUp()) return;
	const FString New = otg::backuplock::NewCode();
	const TArray<uint8> NewKey = otg::backuplock::Random(32);
	if (New.Len() != 20 || NewKey.Num() != 32) { Problem = TEXT("Couldn't make a sync code on this PC."); Shown(); return; }
	bBusy = true;
	Problem.Empty();
	Shown();
	Call(TEXT("POST"), TEXT("/v1/account"), FString(), BackupOpening(New, NewKey), [this, New, NewKey](int32 Status, TSharedPtr<FJsonObject> Said) {
		bBusy = false;
		if (Status != 201) { Problem = Trouble(Status, Said); Shown(); return; }
		Secret = NewKey;
		Said->TryGetStringField(TEXT("account"), Account);
		Code = New;
		Save();
		SyncNow();
	});
}

void UOTGOnlineBackup::Join(const FString& Typed)
{
	if (bBusy) return;
	const FString New = BackupTidy(Typed);
	if (New.IsEmpty()) { Problem = TEXT("A sync code is 20 letters and numbers, in four groups of five."); Shown(); return; }
	bBusy = true;
	Problem.Empty();
	Shown();
	Call(TEXT("GET"), TEXT("/v1/account"), New, FString(), [this, New](int32 Status, TSharedPtr<FJsonObject> Said) {
		bBusy = false;
		if (Status != 200) { Problem = Trouble(Status, Said); Shown(); return; }
		FString Box;
		TArray<uint8> NewKey;
		if (!Said->TryGetStringField(TEXT("box"), Box) || !BackupOpenBox(New, Box, NewKey)) { Problem = TEXT("Your online backup couldn't be opened. Update the game and try again."); Shown(); return; }
		Secret = NewKey;
		NextCode.Empty();
		// (its code changed on another PC: carried on with, what was deleted here meanwhile and all. Another
		// account starts from nothing known)
		FString Whose;
		Said->TryGetStringField(TEXT("account"), Whose);
		if (Whose.IsEmpty() || Whose != Account)
		{
			Known.Empty();
			Asking.Empty();
			Refused.Empty();
			DropCourses();
			Cursor = 0;
			LastOk = FDateTime(0);
		}
		Account = Whose;
		bWrongCode = false;
		Code = New;
		Save();
		SyncNow();
	});
}

void UOTGOnlineBackup::Forget()
{
	Run++;
	bBusy = bWrongCode = false;
	Code.Empty();
	Account.Empty();
	Secret.Empty();
	NextCode.Empty();
	Known.Empty();
	Asking.Empty();
	Refused.Empty();
	DropCourses();
	Cursor = 0;
	LastOk = FDateTime(0);
	Problem.Empty();
	Save();
	Shown();
}

void UOTGOnlineBackup::DeleteOnline()
{
	if (bBusy || !IsSetUp()) return;
	bBusy = true;
	Problem.Empty();
	Shown();
	Call(TEXT("DELETE"), TEXT("/v1/account"), Code, FString(), [this](int32 Status, TSharedPtr<FJsonObject> Said) {
		bBusy = false;
		if (Status == 200) { Forget(); return; }
		Problem = Status == 0 || Status >= 500 ? FString(TEXT("Couldn't reach the online backup, so nothing was deleted. Try again.")) : Trouble(Status, Said);
		Shown();
	});
}

void UOTGOnlineBackup::NewCode()
{
	if (bBusy || !IsSetUp()) return;
	const FString New = otg::backuplock::NewCode();
	if (New.Len() != 20) { Problem = TEXT("Couldn't make a sync code on this PC."); Shown(); return; }
	bBusy = true;
	Problem.Empty();
	// (kept before it's sent: with the answer lost, it's still known if the old one stops working)
	NextCode = New;
	Save();
	Shown();
	Call(TEXT("POST"), TEXT("/v1/account/code"), Code, BackupOpening(New, Secret), [this, New](int32 Status, TSharedPtr<FJsonObject> Said) {
		bBusy = false;
		if (Status == 200) Code = New;
		if (Status) NextCode.Empty();
		Save();
		if (Status != 200) Problem = Trouble(Status, Said);
		// (no answer: whichever code works by now is found by using it)
		if (!Status) Soon(5);
		Shown();
	});
}

void UOTGOnlineBackup::Download()
{
	if (bBusy || !IsSetUp()) return;
	bBusy = true;
	Problem.Empty();
	Note = TEXT("Downloading...");
	Shown();
	DownloadPage(FPaths::Combine(otg::folders::Documents(), TEXT("Online backup ") + FDateTime::Now().ToString(TEXT("%Y-%m-%d %H%M%S"))), 0, 0);
}

void UOTGOnlineBackup::DownloadPage(const FString& Folder, int64 Since, int32 Got)
{
	Call(TEXT("GET"), FString::Printf(TEXT("/v1/changes?since=%lld"), Since), Code, FString(), [this, Folder, Got](int32 Status, TSharedPtr<FJsonObject> Said) {
		const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
		int64 Next = 0;
		int32 N = Got;
		auto Done = [&](const FString& Why) { bBusy = false; Note.Empty(); Problem = Why; Shown(); };
		if (Status != 200 || !Said->TryGetArrayField(TEXT("items"), Items) || !Said->TryGetNumberField(TEXT("next"), Next)) { Done(Trouble(Status == 200 ? 0 : Status, Said)); return; }
		for (const TSharedPtr<FJsonValue>& V : *Items)
		{
			const TSharedPtr<FJsonObject>* I = nullptr;
			FString Kind, Key, Data;
			TArray<uint8> B;
			if (!V.IsValid() || !V->TryGetObject(I) || !(*I)->TryGetStringField(TEXT("kind"), Kind) || !(*I)->TryGetStringField(TEXT("key"), Key) || !(*I)->TryGetStringField(TEXT("data"), Data) || !BackupOpen(Secret, Kind, IdOf(Kind, Key), Data, B)) continue;
			if (Kind == TEXT("round") && !BackupUnnamed(B, Key)) continue;
			// (a course as a shared one, which the game can load)
			if (FString Text; Kind == TEXT("course")) { if (!otg::coursefile::Unpack(B, Text)) continue; B = BackupBytes(Text); }
			// (rounds as the game's own files; the rest is text)
			FString Name = FPaths::MakeValidFileName(Key, TEXT('_')).Replace(TEXT(".."), TEXT("_"));
			if (Kind == TEXT("course"))
			{
				const TSharedPtr<FJsonObject> J = BackupParse(BackupText(B));
				FString Its;
				if (J.IsValid()) J->TryGetStringField(TEXT("id"), Its);
				Name = FPaths::MakeValidFileName((Its.IsEmpty() ? FString() : Its + TEXT(" ")) + Name.Left(6), TEXT('_')).Replace(TEXT(".."), TEXT("_")) + TEXT(".otgcourse");
			}
			else if (Kind != TEXT("round")) Name += Kind == TEXT("bag") ? TEXT(".txt") : TEXT(".json");
			if (!BackupWrite(Folder / FPaths::MakeValidFileName(Kind, TEXT('_')) / Name, B)) { Done(TEXT("Couldn't write the files in your Documents folder.")); return; }
			N++;
		}
		bool bMore = false;
		Said->TryGetBoolField(TEXT("more"), bMore);
		if (bMore) { DownloadPage(Folder, Next, N); return; }
		UE_LOG(LogOTGBackup, Display, TEXT("Online backup: %d downloaded to %s"), N, *Folder);
		Done(N ? FString() : FString(TEXT("There's nothing online yet.")));
		if (N && !FApp::IsUnattended()) FPlatformProcess::ExploreFolder(*Folder);
	});
}

// ------------------------------------------------------------------ testing

#if !UE_BUILD_SHIPPING
struct FOTGBackupTest
{
	// OTG.Backup start | join <code> | sync | same | different | forget | wipe | newcode | download | status |
	//   rounds <course name> (made-up rounds, if there are none) | rename <from> <to> | played <name> <course>
	//   (a round on their profile) | game <title> | bag <codes> | deleteround (the oldest) | loseround (its file only)
	static void Do(const TArray<FString>& A)
	{
		UOTGOnlineBackup* B = TheBackup;
		if (!B || !A.Num()) { UE_LOG(LogOTGBackup, Warning, TEXT("backuptest: not on")); return; }
		const FString X = A.IsValidIndex(1) ? A[1] : FString(), Y = A.IsValidIndex(2) ? A[2] : FString();
		TArray<FOTGPlayerProfile> Ps = FOTGPlayers::Load();
		if (A[0] == TEXT("start")) B->Create();
		else if (A[0] == TEXT("join")) B->Join(X);
		else if (A[0] == TEXT("sync")) B->SyncNow();
		else if (A[0] == TEXT("same") || A[0] == TEXT("different")) { if (B->Asking.Num()) B->Answer(FString(B->Asking[0].Id), A[0] == TEXT("same")); }
		else if (A[0] == TEXT("forget")) B->Forget();
		else if (A[0] == TEXT("wipe")) B->DeleteOnline();
		else if (A[0] == TEXT("newcode")) B->NewCode();
		else if (A[0] == TEXT("download")) B->Download();
		else if (A[0] == TEXT("rounds")) otg::history::MakeTestRounds({ TPair<FString, FString>(X, X) });
		else if (A[0] == TEXT("rename")) { for (FOTGPlayerProfile& P : Ps) if (P.Name == X) P.Name = Y; FOTGPlayers::Save(Ps); }
		else if (A[0] == TEXT("played"))
		{
			for (FOTGPlayerProfile& P : Ps) if (P.Name == X) { FOTGPlayedRound R; R.At = FDateTime::Now(); R.Course = Y; R.Holes = 18; R.Strokes = 80; R.Par = 72; R.Format = TEXT("stroke"); P.Rounds.Add(R); }
			FOTGPlayers::Save(Ps);
		}
		else if (A[0] == TEXT("game")) { FOTGGameRecord G; G.When = FDateTime::Now(); G.Kind = TEXT("long"); G.Title = X; FOTGGameRecord::FPlayer P; P.Name = TEXT("Sam"); P.BestM = 251.5; G.Players.Add(P); otg::gamehistory::Add(G); }
		else if (A[0] == TEXT("bag")) { TArray<FString> C; X.ParseIntoArray(C, TEXT(",")); otg::clubs::SetBag(FString(), C); }
		else if (A[0] == TEXT("deleteround") || A[0] == TEXT("loseround"))
		{
			const auto L = otg::history::List();
			if (L.Num()) { UE_LOG(LogOTGBackup, Display, TEXT("backuptest: %s %s"), *A[0], *FPaths::GetCleanFilename(L.Last().Path)); if (A[0] == TEXT("loseround")) IFileManager::Get().Delete(*L.Last().Path); else otg::history::Delete(L.Last().Path); }
		}
		// (courses: each one's state, as the page has it)
		static const TCHAR* States[] = { TEXT("same"), TEXT("waiting"), TEXT("nothere"), TEXT("newer"), TEXT("differs"), TEXT("building"), TEXT("deleted"), TEXT("toobig") };
		if (A[0] == TEXT("courses")) for (const UOTGOnlineBackup::FCourse& C : B->Courses()) UE_LOG(LogOTGBackup, Display, TEXT("backuptest: course %s %s %s"), *C.Key, States[int32(C.State)], *C.Name);
		if (A[0] == TEXT("keepmine")) B->KeepMine(X);
		if (A[0] == TEXT("deletecourse")) B->DeleteCourseOnline(X);
		TArray<FString> Who;
		for (const FOTGPlayerProfile& P : FOTGPlayers::Load())
		{
			int32 N = 0;
			for (const otg::history::FSaved& S : otg::history::List()) N += S.Rec->Players.ContainsByPredicate([&](const FOTGHistoryPlayer& H) { return H.Id == P.Id; });
			Who.Add(FString::Printf(TEXT("%s=%s(%d played, %d in history)"), *P.Name, *P.Id, P.Rounds.Num(), N));
		}
		UE_LOG(LogOTGBackup, Display, TEXT("backuptest: after %s | code %s | busy %d | asking %d | cursor %lld | rounds %d | games %d | bag %s | players %s | known %d | refused %d | %s | %s"), *FString::Join(A, TEXT(" ")), *B->Code, B->bBusy, B->Asking.Num(), B->Cursor,
			otg::history::List().Num(), otg::gamehistory::List().Num(), *FString::Join(otg::clubs::Bag(FString()), TEXT(",")), *FString::Join(Who, TEXT(" ")), B->Known.Num(), B->Refused.Num(), *B->StatusLine(), *B->Problem);
	}
};
namespace
{
	FAutoConsoleCommand BackupCmd(TEXT("OTG.Backup"), TEXT("OTG.Backup <what>: (testing) the online backup's buttons, and things to back up"), FConsoleCommandWithArgsDelegate::CreateStatic(&FOTGBackupTest::Do));
}
#endif
