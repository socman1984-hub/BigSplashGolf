// See OTGSharedCourses.h.

#include "App/OTGSharedCourses.h"

#include "App/OTGBackupLock.h"
#include "App/OTGBlockedNames.h"
#include "App/OTGCourseLibrary.h"
#include "App/OTGHelperSubsystem.h"
#include "App/OTGMods.h"
#include "App/OTGOnlineBackup.h"
#include "Async/Async.h"
#include "Course/OTGCourseSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "GeneralProjectSettings.h"
#include "HAL/FileManager.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/CommandLine.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGGetting, Log, All);

namespace
{
	using FVer = UOTGSharedCourses::FVersion;
	constexpr int64 GetMostOpen = 64ll << 20, GetMostHead = 1ll << 20, GetMostList = 32ll << 20;
	constexpr double GetListEvery = 300;   // (s: the Course builder opened again sooner uses the one it has)

	TSharedPtr<FJsonObject> GetParse(const FString& S)
	{
		TSharedPtr<FJsonObject> O;
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(S), O);
		return O;
	}
	FString GetJson(const TSharedRef<FJsonObject>& O)
	{
		FString S;
		FJsonSerializer::Serialize(O, TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&S));
		return S;
	}
	FString GetText(const TSharedPtr<FJsonObject>& O, const TCHAR* K) { FString S; if (O.IsValid()) O->TryGetStringField(K, S); return S; }
	// (a whole number that isn't one, or is past Most: -1)
	int64 GetWhole(const TSharedPtr<FJsonObject>& O, const TCHAR* K, int64 Most)
	{
		double N = -1;
		if (!O.IsValid() || !O->TryGetNumberField(K, N) || !(N >= 0 && N <= double(Most)) || N != FMath::FloorToDouble(N)) return -1;
		return int64(N);
	}
	bool GetHex(const FString& S, int32 Len)
	{
		if (S.Len() != Len) return false;
		for (const TCHAR C : S) if (!(C >= TEXT('0') && C <= TEXT('9')) && !(C >= TEXT('a') && C <= TEXT('f'))) return false;
		return true;
	}
	FString GetListPath() { return FPaths::ProjectSavedDir() / TEXT("OpenTeeGolf/library-list.json"); }
	FString GetFolder() { return FPaths::ProjectSavedDir() / TEXT("OpenTeeGolf/Getting"); }

	// "0.47.0" more than this game's
	bool GetNewer(const FString& Needs)
	{
		TArray<FString> A, B;
		Needs.ParseIntoArray(A, TEXT("."));
		GetDefault<UGeneralProjectSettings>()->ProjectVersion.ParseIntoArray(B, TEXT("."));
		for (int32 i = 0; i < 3; i++)
		{
			const int32 X = A.IsValidIndex(i) ? FCString::Atoi(*A[i]) : 0, Y = B.IsValidIndex(i) ? FCString::Atoi(*B[i]) : 0;
			if (X != Y) return X > Y;
		}
		return false;
	}
	// A folder's name: plain letters and digits, as the course helper's addresses take
	FString GetFolderName(const FString& Name, const FString& Map)
	{
		FString Out;
		bool bAny = false;
		for (const TCHAR C : Name)
		{
			const bool bPlain = (C >= TEXT('a') && C <= TEXT('z')) || (C >= TEXT('A') && C <= TEXT('Z')) || (C >= TEXT('0') && C <= TEXT('9'));
			bAny |= bPlain;
			if (bPlain || C == TEXT('-')) Out.AppendChar(C);
			else if (!Out.EndsWith(TEXT("_")) && Out.Len()) Out.AppendChar(TEXT('_'));
		}
		Out = Out.Left(60);
		while (Out.RemoveFromEnd(TEXT("_"))) {}
		FString Type, Id;
		Map.Split(TEXT("/"), &Type, &Id);
		return bAny ? Out : TEXT("course_") + Id;
	}
}

UOTGSharedCourses* UOTGSharedCourses::Of(const UGameInstance* GI)
{
	return GI && UOTGCourseLibrary::Available() ? GI->GetSubsystem<UOTGSharedCourses>() : nullptr;
}

FString UOTGSharedCourses::FVersion::Did() const
{
	TArray<FString> L;
	auto Add = [&L](int32 N, const TCHAR* One, const TCHAR* After = TEXT("")) { if (N > 0) L.Add(FString::Printf(TEXT("%s %s%s%s"), *FText::AsNumber(N).ToString(), One, N == 1 ? TEXT("") : TEXT("s"), After)); };
	Add(Holes, TEXT("hole"), TEXT(" edited"));
	Add(Trees, TEXT("tree"));
	Add(Models, TEXT("model"));
	if (Mods > 0 && !Models) Add(Mods, TEXT("mod"));
	if (Other > 0) L.Add(L.Num() ? TEXT("other changes") : TEXT("Course changes"));
	return FString::Join(L, TEXT("  ·  "));
}

void UOTGSharedCourses::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (!UOTGCourseLibrary::HasServer()) return;
	// (what a game closed halfway left)
	IFileManager::Get().DeleteDirectory(*GetFolder(), false, true);
	FString Text;
	if (const TSharedPtr<FJsonObject> O = FFileHelper::LoadFileToString(Text, *GetListPath()) ? GetParse(Text) : nullptr)
		// (one kept from another server - a test's, say - isn't this one's)
		if (GetText(O, TEXT("server")) == UOTGCourseLibrary::Server() && ReadList(GetText(O, TEXT("list"))))
		{
			Tag = GetText(O, TEXT("tag"));
			FDateTime::ParseIso8601(*GetText(O, TEXT("at")), ListAt);
		}
	LookAt = FPlatformTime::Seconds() + 20;
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UOTGSharedCourses::Tick), 0.2f);
}

void UOTGSharedCourses::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	if (Req) { Req->OnProcessRequestComplete().Unbind(); Req->OnRequestProgress64().Unbind(); Req->CancelRequest(); Req.Reset(); }
	Super::Deinitialize();
}

FString UOTGSharedCourses::Staging(const FString& Id) const { return GetFolder() / Id; }

// ------------------------------------------------------------------ the list

bool UOTGSharedCourses::ReadList(const FString& Text)
{
	const TSharedPtr<FJsonObject> O = GetParse(Text);
	const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
	if (!O.IsValid() || !O->TryGetArrayField(TEXT("versions"), L)) return false;
	TArray<FVersion> Out;
	for (const TSharedPtr<FJsonValue>& V : *L)
	{
		const TSharedPtr<FJsonObject>* X = nullptr;
		if (!V.IsValid() || !V->TryGetObject(X)) continue;
		FVersion I;
		I.Id = GetText(*X, TEXT("id"));
		I.Course = GetText(*X, TEXT("course"));
		I.Group = GetText(*X, TEXT("group"));
		I.Bytes = GetWhole(*X, TEXT("size"), UOTGCourseLibrary::MostBytes);
		I.At = GetWhole(*X, TEXT("at"), 1ll << 50);
		I.Renamed = FMath::Max<int64>(0, GetWhole(*X, TEXT("renamed"), 1ll << 50));
		if (!GetHex(I.Id, 32) || !GetHex(I.Course, 32) || (!I.Group.IsEmpty() && !GetHex(I.Group, 32)) || I.Bytes <= 0 || I.At < 0) continue;
		I.By = GetText(*X, TEXT("by")).Left(UOTGCourseLibrary::MostBy);
		I.Note = GetText(*X, TEXT("note")).Left(UOTGCourseLibrary::MostNote);
		// (a course's name the game doesn't use isn't one to show here either)
		if (I.By.IsEmpty() || otg::names::Blocked(I.By, otg::names::FPlace())) I.By = TEXT("Another player");
		(*X)->TryGetBoolField(TEXT("pick"), I.bPick);
		I.bTooNew = GetNewer(GetText(*X, TEXT("needs")));
		const TSharedPtr<FJsonObject>* C = nullptr;
		if ((*X)->TryGetObjectField(TEXT("changes"), C))
			for (const TPair<const TCHAR*, int32*>& K : { TPair<const TCHAR*, int32*>(TEXT("holes"), &I.Holes), { TEXT("trees"), &I.Trees }, { TEXT("models"), &I.Models }, { TEXT("mods"), &I.Mods }, { TEXT("other"), &I.Other } })
				*K.Value = int32(FMath::Max<int64>(0, GetWhole(*C, K.Key, 1000000)));
		Out.Add(MoveTemp(I));
	}
	List = MoveTemp(Out);
	Joins.Reset();
	if (O->TryGetArrayField(TEXT("joins"), L))
		for (const TSharedPtr<FJsonValue>& V : *L)
			if (const TArray<TSharedPtr<FJsonValue>>* P = nullptr; V.IsValid() && V->TryGetArray(P) && P->Num() == 2) Joins.Emplace((*P)[0]->AsString(), (*P)[1]->AsString());
	bHaveList = true;
	return true;
}

void UOTGSharedCourses::RefreshList(bool bNow)
{
	if (bAsking || (!bNow && FPlatformTime::Seconds() < AskedAt + GetListEvery)) return;
	bAsking = true;
	AskedAt = FPlatformTime::Seconds();
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> R = FHttpModule::Get().CreateRequest();
	R->SetURL(UOTGCourseLibrary::Server() + TEXT("/v1/list"));
	R->SetVerb(TEXT("GET"));
	R->SetTimeout(30.f);
	if (bHaveList && !Tag.IsEmpty()) R->SetHeader(TEXT("If-None-Match"), Tag);
	TWeakObjectPtr<UOTGSharedCourses> Self(this);
	R->OnProcessRequestComplete().BindLambda([Self](FHttpRequestPtr, FHttpResponsePtr Res, bool bOk) {
		if (!Self.IsValid()) return;
		Self->bAsking = false;
		const int32 Status = bOk && Res.IsValid() ? Res->GetResponseCode() : 0;
		Self->Problem.Reset();
		if (Status == 304) Self->ListAt = FDateTime::UtcNow();
		else if (Status == 200 && Res->GetContent().Num() < GetMostList && Self->ReadList(Res->GetContentAsString()))
		{
			Self->Tag = Res->GetHeader(TEXT("ETag"));
			Self->ListAt = FDateTime::UtcNow();
			const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("server"), UOTGCourseLibrary::Server());
			O->SetStringField(TEXT("tag"), Self->Tag);
			O->SetStringField(TEXT("at"), Self->ListAt.ToIso8601());
			O->SetStringField(TEXT("list"), Res->GetContentAsString());
			FFileHelper::SaveStringToFile(GetJson(O), *GetListPath(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		}
		else
		{
			Self->Problem = Self->bHaveList ? TEXT("Can't reach the shared courses just now, so these may be out of date.") : TEXT("Can't reach the shared courses just now. You can still build your own.");
			Self->AskedAt = FPlatformTime::Seconds() - GetListEvery + 60;   // (in a minute, if it's asked for)
		}
		UE_LOG(LogOTGGetting, Display, TEXT("Shared courses: the list, %d: %d versions"), Status, Self->List.Num());
		Self->Changed();
	});
	R->ProcessRequest();
}

FString UOTGSharedCourses::SetNumber(const FString& Map, const FString& Set) { return Set.IsEmpty() ? FString() : otg::backuplock::CourseNumber(Map + TEXT("#") + Set); }

TArray<UOTGSharedCourses::FVersion> UOTGSharedCourses::For(const FString& Map) const
{
	TArray<FVersion> Out;
	if (!otg::coursefile::CanTravel(Map) || !List.Num()) return Out;
	TArray<FString> Numbers = { otg::backuplock::CourseNumber(Map) };
	for (int32 i = 0; i < Numbers.Num(); i++)
		for (const auto& J : Joins)
		{
			if (J.Key == Numbers[i]) Numbers.AddUnique(FString(J.Value));
			if (J.Value == Numbers[i]) Numbers.AddUnique(FString(J.Key));
		}
	for (const FVersion& V : List) if (Numbers.Contains(V.Course)) Out.Add(V);
	Out.StableSort([](const FVersion& A, const FVersion& B) { return A.bPick != B.bPick ? A.bPick : A.At > B.At; });
	return Out;
}

// ------------------------------------------------------------------ the ones here

otg::coursefile::FCameFrom UOTGSharedCourses::From(const FString& CourseId) const
{
	// (asked for every course each time a page is made)
	if (const auto* F = Froms.Find(CourseId)) return *F;
	const UOTGHelperSubsystem* H = GetGameInstance()->GetSubsystem<UOTGHelperSubsystem>();
	if (!H || CourseId.IsEmpty()) return {};
	return Froms.Add(CourseId, otg::coursefile::ReadCameFrom(FPaths::Combine(H->SourcesDir(), CourseId)));
}

const UOTGSharedCourses::FVersion* UOTGSharedCourses::Newer(const FString& CourseId) const
{
	const otg::coursefile::FCameFrom F = From(CourseId);
	const FVersion* Best = nullptr;
	if (F.IsSet())
		for (const FVersion& V : List)
			if (V.Course == F.Course && V.Group == F.Group && V.By == F.By && V.At > F.At && V.Id != F.Version && (!Best || V.At > Best->At)) Best = &V;
	// (the very one that's here, under another name since)
	if (!Best && F.IsSet())
		if (const FVersion* Same = Find(F.Version); Same && Same->Renamed > F.Renamed) Best = Same;
	return Best;
}

// ------------------------------------------------------------------ getting one

bool UOTGSharedCourses::Get(const FWant& W, FString& Why)
{
	if (const FGet* G = Finding(W.V.Id)) { if (G->Step != EStep::Failed) return true; Cancel(FString(W.V.Id)); }
	UOTGHelperSubsystem* H = GetGameInstance()->GetSubsystem<UOTGHelperSubsystem>();
	if (!H || !H->Available(&Why)) { if (Why.IsEmpty()) Why = TEXT("Building a course needs the course helper."); return false; }
	if (W.V.bTooNew) { Why = TEXT("It needs a newer version of the game."); return false; }
	if (!W.Replace.IsEmpty() && H->ActiveFor(W.Replace)) { Why = TEXT("The one it would replace is being built. Wait until that's done."); return false; }
	FGet& G = All.AddDefaulted_GetRef();
	G.W = W;
	G.Run = ++Runs;
	UE_LOG(LogOTGGetting, Display, TEXT("Shared courses: getting %s (%.1f MB)%s"), *W.V.Id, W.V.Bytes / 1048576.0, W.Replace.IsEmpty() ? TEXT("") : *(TEXT(", over ") + W.Replace));
	Changed();
	return true;
}

FString UOTGSharedCourses::Saying(const FString& Id) const
{
	const FGet* G = Finding(Id);
	if (!G) return FString();
	if (!G->Why.IsEmpty()) return G->Why;
	if (Busy != Id && !Busy.IsEmpty()) return TEXT("Next, when the one before it is here.");
	return G->Step == EStep::Open ? TEXT("Checking it…") : G->Step == EStep::Put ? TEXT("Putting it in place…")
		: FString::Printf(TEXT("Downloading: %.1f of %.1f MB"), GotBytes(Id) / 1048576.0, FMath::Max(0.1, G->W.V.Bytes / 1048576.0));
}

int64 UOTGSharedCourses::GotBytes(const FString& Id) const
{
	const FGet* G = Finding(Id);
	if (!G) return 0;
	int64 N = G->Going;
	for (const FFile& F : G->Files) if (F.bHere) N += F.Size;
	return FMath::Min(N, G->W.V.Bytes);
}

void UOTGSharedCourses::Cancel(const FString& Id)
{
	const FGet* G = Finding(Id);
	if (!G || G->Step == EStep::Put) return;   // (a moment, and then it's a course like any other)
	if (Busy == Id)
	{
		if (Req) { Req->OnProcessRequestComplete().Unbind(); Req->OnRequestProgress64().Unbind(); Req->CancelRequest(); Req.Reset(); }
		Busy.Reset();
	}
	IFileManager::Get().DeleteDirectory(*Staging(Id), false, true);
	const FString Which = Id;
	All.RemoveAll([&](const FGet& X) { return X.W.V.Id == Which; });
	Changed();
}

void UOTGSharedCourses::TryAgain(const FString& Id)
{
	FGet* G = Finding(Id);
	if (!G || G->Step != EStep::Failed) return;
	G->Step = EStep::Ask;
	G->Why.Reset();
	G->Tries = 0;
	G->NextAt = 0;
	Changed();
}

void UOTGSharedCourses::Again(FGet& G, const FString& Why)
{
	if (++G.Tries > 5) { Fail(G, Why); return; }
	G.Step = EStep::Ask;   // (its links may have run out. What's here already isn't fetched again)
	G.Going = 0;
	G.Why = Why + TEXT(" Trying again…");
	G.NextAt = FPlatformTime::Seconds() + FMath::Min(30.0, 2.5 * (1 << G.Tries));
	Changed();
}

void UOTGSharedCourses::Fail(FGet& G, const FString& Why)
{
	UE_LOG(LogOTGGetting, Display, TEXT("Shared courses: %s not got: %s"), *G.W.V.Id, *Why);
	G.Step = EStep::Failed;
	G.Why = Why;
	G.Going = 0;
	G.Files.Reset();
	G.Opened = FOpened();
	IFileManager::Get().DeleteDirectory(*Staging(G.W.V.Id), false, true);
	Changed();
}

bool UOTGSharedCourses::Tick(float)
{
	if (!UOTGCourseLibrary::Available()) return true;
	const double Now = FPlatformTime::Seconds();
	if (Busy.IsEmpty())
		if (FGet* G = All.FindByPredicate([&](const FGet& X) { return X.Step != EStep::Failed && X.NextAt <= Now; })) Next(*G);
	// (once a day, when there's one here that may have a newer version)
	if (Now >= LookAt)
	{
		LookAt = Now + 600;
		if (FDateTime::UtcNow() - ListAt > FTimespan::FromDays(1))
			if (const UOTGHelperSubsystem* H = GetGameInstance()->GetSubsystem<UOTGHelperSubsystem>())
			{
				TArray<FString> Ids;
				IFileManager::Get().FindFiles(Ids, *FPaths::Combine(H->SourcesDir(), TEXT("*")), false, true);
				if (Ids.ContainsByPredicate([this](const FString& I) { return From(I).IsSet(); })) RefreshList();
			}
	}
	return true;
}

void UOTGSharedCourses::Next(FGet& G)
{
	const FString Id = G.W.V.Id;
	const int32 Run = G.Run;
	TWeakObjectPtr<UOTGSharedCourses> Self(this);
	Busy = Id;
	G.Why.Reset();
	// (whatever comes back, if it hasn't been cancelled or begun again meanwhile)
	auto Mine = [Self, Id, Run]() -> FGet* { FGet* X = Self.IsValid() ? Self->Finding(Id) : nullptr; return X && X->Run == Run ? X : nullptr; };
	const int32 At = G.Step == EStep::Fetch ? G.Files.IndexOfByPredicate([](const FFile& F) { return !F.bHere; }) : INDEX_NONE;
	if (G.Step == EStep::Ask || At != INDEX_NONE)
	{
		TSharedRef<IHttpRequest, ESPMode::ThreadSafe> R = FHttpModule::Get().CreateRequest();
		if (G.Step == EStep::Ask)
		{
			const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("id"), Id);
			R->SetURL(UOTGCourseLibrary::Server() + TEXT("/v1/get"));
			R->SetVerb(TEXT("POST"));
			R->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
			R->SetContentAsString(GetJson(O));
			R->SetTimeout(60.f);
		}
		else
		{
			const FFile& F = G.Files[At];
			R->SetURL(F.Link);
			R->SetVerb(TEXT("GET"));
			R->SetTimeout(120.f + F.Size / 40000.f);
			R->SetActivityTimeout(60.f);
			R->OnRequestProgress64().BindLambda([Mine, Size = F.Size](FHttpRequestPtr Q, uint64, uint64 Got) {
				if (FGet* X = Mine()) X->Going = FMath::Min<int64>(int64(Got), Size);
				if (int64(Got) > Size && Q) Q->CancelRequest();   // (more than it said: not what was asked for)
			});
		}
		R->OnProcessRequestComplete().BindLambda([Self, Mine, Id, At](FHttpRequestPtr, FHttpResponsePtr Res, bool bOk) {
			if (!Self.IsValid()) return;
			Self->Busy.Reset();
			Self->Req.Reset();
			FGet* X = Mine();
			if (!X) return;
			const int32 Status = bOk && Res.IsValid() ? Res->GetResponseCode() : 0;
			X->Going = 0;
			if (At != INDEX_NONE)
			{
				if (Status != 200 || Res->GetContent().Num() != X->Files[At].Size) return Self->Again(*X, TEXT("The download stopped."));
				X->Files[At].Data = Res->GetContent();
				X->Files[At].bHere = true;   // (the page looks up how much is here for itself)
				return;
			}
			const TSharedPtr<FJsonObject> Said = Status ? GetParse(Res->GetContentAsString()) : nullptr;
			const FString Error = GetText(Said, TEXT("error"));
			if (Error == TEXT("gone")) { Self->Fail(*X, TEXT("Its sharer has taken it down, so it can't be downloaded any more.")); Self->RefreshList(true); return; }
			const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
			if (Status != 200 || !Said.IsValid() || !Said->TryGetArrayField(TEXT("files"), L))
				return Self->Again(*X, Status == 429 || Status >= 500 ? TEXT("The library is busy.") : TEXT("Can't reach the library."));
			TArray<FFile> Files;
			int64 Sum = 0;
			const bool bLocal = UOTGCourseLibrary::Server().StartsWith(TEXT("http://"));
			for (const TSharedPtr<FJsonValue>& V : *L)
			{
				const TSharedPtr<FJsonObject>* O = nullptr;
				FFile F;
				if (!V.IsValid() || !V->TryGetObject(O)) return Self->Fail(*X, TEXT("The library's answer couldn't be read."));
				F.Print = GetText(*O, TEXT("print"));
				F.Sha = GetText(*O, TEXT("sha"));
				F.Key = GetText(*O, TEXT("key"));
				F.Link = GetText(*O, TEXT("link"));
				F.Size = GetWhole(*O, TEXT("size"), UOTGCourseLibrary::MostBytes);
				Sum += F.Size;
				if (!GetHex(F.Print, 64) || !GetHex(F.Sha, 64) || !GetHex(F.Key, 64) || F.Size <= 0 || !(F.Link.StartsWith(TEXT("https://")) || (bLocal && F.Link.StartsWith(TEXT("http://127.0.0.1:")))))
					return Self->Fail(*X, TEXT("The library's answer couldn't be read."));
				if (FFile* Had = X->Files.FindByPredicate([&](const FFile& Y) { return Y.bHere && Y.Sha == F.Sha && Y.Size == F.Size; })) { F.Data = MoveTemp(Had->Data); F.bHere = true; Had->bHere = false; }
				Files.Add(MoveTemp(F));
			}
			if (!Files.Num() || Files.Num() > UOTGCourseLibrary::MostFiles || Sum > UOTGCourseLibrary::MostBytes) return Self->Fail(*X, TEXT("The library's answer couldn't be read."));
			X->Files = MoveTemp(Files);
			X->Step = EStep::Fetch;
			Self->Changed();
		});
		Req = R;
		R->ProcessRequest();
		return;
	}
	if (G.Step == EStep::Fetch)
	{
		G.Step = EStep::Open;
		Changed();
		Async(EAsyncExecution::ThreadPool, [Self, Mine, Files = MoveTemp(G.Files), V = G.W.V, To = Staging(Id)]() {
			FOpened O = Open(Files, V, To);
			AsyncTask(ENamedThreads::GameThread, [Self, Mine, To, O = MoveTemp(O)]() mutable {
				FGet* X = Mine();
				if (!X) { IFileManager::Get().DeleteDirectory(*To, false, true); return; }
				Self->Busy.Reset();
				if (!O.Why.IsEmpty()) return Self->Fail(*X, O.Why);
				X->Opened = MoveTemp(O);
				Self->PutInPlace(*X);
			});
		});
		return;
	}
	Busy.Reset();
}

UOTGSharedCourses::FOpened UOTGSharedCourses::Open(const TArray<FFile>& Files, const FVersion& V, const FString& To)
{
	FOpened Out;
	auto No = [&Out](const TCHAR* What) { Out.Why = FString::Printf(TEXT("It can't be used: %s. Nothing was changed on this PC."), What); return MoveTemp(Out); };
	TArray<TArray<uint8>> Plain;
	TMap<FString, int32> Bigs;
	for (const FFile& F : Files)
	{
		if (otg::backuplock::Sha256({ F.Data }) != F.Sha) return No(TEXT("it was damaged on the way"));
		TArray<uint8> Key;
		Key.SetNumZeroed(32);
		HexToBytes(F.Key, Key.GetData());
		TArray<uint8>& P = Plain.AddDefaulted_GetRef();
		if (!otg::backuplock::Unlock(Key, FString(), F.Data, P) || otg::backuplock::Sha256({ P }) != F.Print) return No(TEXT("it doesn't open"));
		if (Plain.Num() > 1) Bigs.Add(F.Print, Plain.Num() - 1);
	}

	// The first file: what's in it, the course, and its mods' small files
	auto Four = [](const uint8* B) { return int64(B[0]) | int64(B[1]) << 8 | int64(B[2]) << 16 | int64(B[3]) << 24; };
	const TArray<uint8>& First = Plain[0];
	if (First.Num() < 5) return No(TEXT("there's nothing in it"));
	const int64 Size = Four(First.GetData());
	if (Size < 8 || Size > GetMostOpen) return No(TEXT("it isn't the size it says"));
	TArray<uint8> All;
	All.SetNumUninitialized(int32(Size));
	if (!FCompression::UncompressMemory(NAME_Zlib, All.GetData(), int32(Size), First.GetData() + 4, First.Num() - 4)) return No(TEXT("it can't be unzipped"));
	const int64 HeadBytes = Four(All.GetData());
	if (HeadBytes < 2 || HeadBytes > GetMostHead || 4 + HeadBytes > Size) return No(TEXT("it can't be read"));
	auto Words = [&All](int64 At, int64 N) { const FUTF8ToTCHAR U(reinterpret_cast<const ANSICHAR*>(All.GetData() + At), int32(N)); return FString::ConstructFromPtrSize(U.Get(), U.Length()); };
	const TSharedPtr<FJsonObject> Head = GetParse(Words(4, HeadBytes));
	const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
	if (GetText(Head, TEXT("format")) != TEXT("Big Splash Golf share")) return No(TEXT("it can't be read"));
	if (GetWhole(Head, TEXT("v"), 1000) != 1) return No(TEXT("it was made by a newer version of the game"));
	const int64 CourseBytes = GetWhole(Head, TEXT("course"), GetMostOpen);
	if (CourseBytes <= 0 || !Head->TryGetArrayField(TEXT("files"), L) || L->Num() > otg::modpack::MostFiles) return No(TEXT("it can't be read"));
	int64 At = 4 + HeadBytes;
	if (At + CourseBytes > Size) return No(TEXT("it's cut short"));
	const FString Text = Words(At, CourseBytes);
	At += CourseBytes;

	// (the mods' list checked before any of it is written, then each file as it's put in place: otg::modpack::Place)
	struct FFrom { const uint8* Data; int64 Size; };
	TArray<FFrom> From;
	TSet<FString> Used;
	for (const TSharedPtr<FJsonValue>& X : *L)
	{
		const TSharedPtr<FJsonObject>* O = nullptr;
		if (!X.IsValid() || !X->TryGetObject(O)) return No(TEXT("it can't be read"));
		const FString H = GetText(*O, TEXT("h"));
		const int64 N = GetWhole(*O, TEXT("s"), GetMostOpen);
		bool bBig = false;
		(*O)->TryGetBoolField(TEXT("big"), bBig);
		if (N <= 0 || !GetHex(H, 64)) return No(TEXT("it can't be read"));
		FFrom F{ nullptr, N };
		if (bBig)
		{
			const int32* Which = Bigs.Find(H);
			if (!Which || Plain[*Which].Num() != N) return No(TEXT("a file is missing"));
			F.Data = Plain[*Which].GetData();
			Used.Add(H);
		}
		else
		{
			if (At + N > Size) return No(TEXT("it's cut short"));
			F.Data = All.GetData() + At;
			At += N;
			if (otg::backuplock::Sha256({ TArray<uint8>(F.Data, int32(N)) }) != H) return No(TEXT("a file in it isn't what it says"));
		}
		otg::modpack::FFile M;
		M.Path = GetText(*O, TEXT("p"));
		M.Size = N;
		uint8 D[FSHA1::DigestSize];
		FSHA1::HashBuffer(F.Data, uint64(N), D);
		M.Hash = BytesToHex(D, FSHA1::DigestSize);
		Out.Mods.Add(M);
		From.Add(F);
	}
	FString Why;
	if (At != Size || Used.Num() != Bigs.Num()) return No(TEXT("there's something in it that nothing uses"));
	if (Out.Mods.Num() && !otg::modpack::ListOk(Out.Mods, Why)) return No(*(TEXT("its mods aren't right: ") + Why));

	Out.Course = otg::coursefile::CheckText(Text, Why);
	const TSharedPtr<FJsonObject>* Course = nullptr;
	if (!Out.Course.IsValid() || !Out.Course->TryGetObjectField(TEXT("course"), Course)) return No(*(TEXT("the course isn't right: ") + Why));
	// (and it's the course the list says it is)
	const TSharedPtr<FJsonObject>* B = nullptr;
	const FString Map = otg::coursefile::MapSource(*Course), Set = (*Course)->TryGetObjectField(TEXT("GolfSimBuilder"), B) ? GetText(*B, TEXT("group")) : FString();
	if (!otg::coursefile::CanTravel(Map) || otg::backuplock::CourseNumber(Map) != V.Course || SetNumber(Map, Set) != V.Group)
		return No(TEXT("it's a different course from the one it was shared as"));
	for (int32 i = 0; i < Out.Mods.Num(); i++)
	{
		const FString Path = To / Out.Mods[i].Path;
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		if (!FFileHelper::SaveArrayToFile(TArrayView64<const uint8>(From[i].Data, From[i].Size), *Path)) { Out.Why = TEXT("Couldn't write it on this PC. Is the disk full?"); return Out; }
	}
	return Out;
}

// Everything checked: the course, its mods and where it came from put in its folder, and the helper told to build it
void UOTGSharedCourses::PutInPlace(FGet& G)
{
	UOTGHelperSubsystem* H = GetGameInstance()->GetSubsystem<UOTGHelperSubsystem>();
	const UOTGCourseSubsystem* S = GetGameInstance()->GetSubsystem<UOTGCourseSubsystem>();
	if (!H || !S) return Fail(G, TEXT("Building a course needs the course helper."));
	const FWant& W = G.W;
	if (!W.Replace.IsEmpty() && H->ActiveFor(W.Replace)) return Fail(G, TEXT("The one it would replace is being built. Wait until that's done, then try again."));
	const FString Sources = H->SourcesDir(), Games = S->CoursesFolder();
	const TSharedPtr<FJsonObject> File = G.Opened.Course;
	const TSharedPtr<FJsonObject> Course = File->GetObjectField(TEXT("course"));

	// Its name: what the player chose, else its sharer's for it. Never one the game doesn't use
	FString Name = W.Name.TrimStartAndEnd();
	if (Name.IsEmpty()) Name = GetText(File, TEXT("name")).TrimStartAndEnd().Left(80);
	if (Name.IsEmpty()) Name = W.MapName;
	const FString Map = otg::coursefile::MapSource(Course);
	FString Type, Number;
	Map.Split(TEXT("/"), &Type, &Number);
	const otg::names::FPlace Place = otg::names::PlaceOf(Type, FCString::Atoi64(*Number), W.MapName, W.Location.IsEmpty() ? GetText(File, TEXT("location")) : W.Location);
	if (otg::names::Blocked(Name, Place)) { const TArray<FString> L = otg::names::Suggest(Place); Name = L.Num() ? L[0] : TEXT("Shared course"); }
	File->SetStringField(TEXT("name"), Name);
	Course->SetStringField(TEXT("CourseName"), Name);

	// Its folder, by that name, never one that's there unless it's to be replaced
	FString Folder = W.Replace;
	if (Folder.IsEmpty())
	{
		const FString Base = GetFolderName(Name, Map);
		auto Taken = [&](const FString& F) { return IFileManager::Get().DirectoryExists(*FPaths::Combine(Sources, F)) || IFileManager::Get().DirectoryExists(*FPaths::Combine(Games, F)); };
		Folder = Base;
		for (int32 N = 2; Taken(Folder); N++) Folder = FString::Printf(TEXT("%s_%d"), *Base, N);
	}
	G.Step = EStep::Put;
	Busy = W.V.Id;
	Changed();
	TWeakObjectPtr<UOTGSharedCourses> Self(this);
	TFunction<void()> Go = [Self, Id = W.V.Id, Run = G.Run, Sources, Games, Folder, File, V = W.V, Want = G.Opened.Mods, Stage = Staging(W.V.Id), Mods = otg::mods::LibraryFor(Folder)]() {
		Async(EAsyncExecution::ThreadPool, [=]() {
			FString Why;
			TArray<FString> Bad;
			bool bOk = otg::coursefile::Place(File.ToSharedRef(), Sources, Games, Folder, Why);
			if (bOk)
			{
				otg::coursefile::FCameFrom F;
				F.Version = V.Id;
				F.By = V.By;
				F.Course = V.Course;
				F.Group = V.Group;
				F.At = V.At;
				F.Renamed = V.Renamed;
				F.Got = (FDateTime::UtcNow() - FDateTime(1970, 1, 1)).GetTicks() / ETimespan::TicksPerMillisecond;
				bOk = otg::coursefile::WriteCameFrom(FPaths::Combine(Sources, Folder), F);
				// (all of them, though the player may have the same: theirs can change)
				otg::modpack::FPlan Plan;
				for (int32 i = 0; i < Want.Num(); i++) Plan.Download.Add(i);
				if (Want.Num()) bOk &= otg::modpack::Place(Mods, Want, Plan, Stage, Bad);
				else IFileManager::Get().DeleteDirectory(*Mods, false, true);
				if (!bOk) Why = TEXT("Couldn't write it on this PC. Is the disk full?");
			}
			IFileManager::Get().DeleteDirectory(*Stage, false, true);
			AsyncTask(ENamedThreads::GameThread, [=]() {
				FGet* X = Self.IsValid() ? Self->Finding(Id) : nullptr;
				if (!X || X->Run != Run) return;
				Self->Busy.Reset();
				Self->Froms.Reset();
				if (!bOk) return Self->Fail(*X, Why);
				UE_LOG(LogOTGGetting, Display, TEXT("Shared courses: %s is in %s, with %d mod file(s), %d left out"), *Id, *Folder, Want.Num() - Bad.Num(), Bad.Num());
				Self->All.RemoveAll([&](const FGet& Y) { return Y.W.V.Id == Id; });
				otg::backup::Changed();
				// (-sharedloadtest: put in place, nothing built)
				if (UOTGHelperSubsystem* Help = Self->GetGameInstance()->GetSubsystem<UOTGHelperSubsystem>(); Help && !FParse::Param(FCommandLine::Get(), TEXT("sharedloadtest")))
				{
					TWeakObjectPtr<UOTGHelperSubsystem> Weak(Help);
					Help->Start([Weak, Folder](bool bUp) { if (bUp && Weak.IsValid()) Weak->Update(Folder); });
				}
				Self->Changed();
				if (Self->OnPlaced) Self->OnPlaced(Folder);
			});
		});
	};
	// (one of the player's own about to be replaced: kept as it is in its earlier versions first, to go back to)
	if (W.Replace.IsEmpty() || !H->HasSource(W.Replace)) Go();
	else H->Request(TEXT("POST"), TEXT("/api/courses/") + W.Replace + TEXT("/history/check"), TEXT("{}"), [Go](int32, TSharedPtr<FJsonValue>, const FString&) { Go(); });
}

// ------------------------------------------------------------------ something's wrong with one

void UOTGSharedCourses::Report(const FString& Id, const FString& Kind, const FString& Words, TFunction<void(bool, const FString&)> Then)
{
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetStringField(TEXT("id"), Id);
	O->SetStringField(TEXT("kind"), Kind);
	O->SetStringField(TEXT("words"), UOTGCourseLibrary::Tidy(Words).Left(300));
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> R = FHttpModule::Get().CreateRequest();
	R->SetURL(UOTGCourseLibrary::Server() + TEXT("/v1/report"));
	R->SetVerb(TEXT("POST"));
	R->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
	R->SetContentAsString(GetJson(O));
	R->SetTimeout(30.f);
	R->OnProcessRequestComplete().BindLambda([Then](FHttpRequestPtr, FHttpResponsePtr Res, bool bOk) {
		const int32 Status = bOk && Res.IsValid() ? Res->GetResponseCode() : 0;
		const FString Error = Status ? GetText(GetParse(Res->GetContentAsString()), TEXT("error")) : FString();
		UE_LOG(LogOTGGetting, Display, TEXT("Shared courses: a report, %d"), Status);
		if (Status == 201) Then(true, TEXT("Thanks. The people who look after the library will take a look."));
		else if (Error == TEXT("gone")) Then(true, TEXT("It isn't in the library any more."));
		else if (Status == 429) Then(false, TEXT("That's all the reports it takes for today. Try again tomorrow."));
		else Then(false, TEXT("Couldn't reach the library. Try again in a moment."));
	});
	R->ProcessRequest();
}
