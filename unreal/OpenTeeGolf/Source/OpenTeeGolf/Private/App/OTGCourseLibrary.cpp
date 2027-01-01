// See OTGCourseLibrary.h.

#include "App/OTGCourseLibrary.h"

#include "App/OTGAddOns.h"
#include "App/OTGBackupLock.h"
#include "App/OTGBlockedNames.h"
#include "App/OTGCourseFile.h"
#include "App/OTGHelperSubsystem.h"
#include "App/OTGMods.h"
#include "Async/Async.h"
#include "Course/OTGCourseSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "GeneralProjectSettings.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/CommandLine.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGLibrary, Log, All);

namespace
{
	const TCHAR* LibDefaultServer = TEXT("https://library.bigsplashgolf.com");   // (-courselibrary=<another>: a test's; -courselibrary=off: none, and nothing of it in the game)
	constexpr int64 LibBig = 256 * 1024, LibMostOpen = 64ll << 20;
	constexpr int32 LibLockBytes = 29;          // (what locking adds to a file)

	const FString& LibServer()
	{
		static const FString S = []() {
			FString X;
			if (!FParse::Value(FCommandLine::Get(), TEXT("courselibrary="), X)) X = LibDefaultServer;
			while (X.RemoveFromEnd(TEXT("/"))) {}
			// (the player's key never travels unencrypted, but to this PC itself)
			const bool bOk = X.StartsWith(TEXT("https://")) || X.StartsWith(TEXT("http://127.0.0.1:")) || X.StartsWith(TEXT("http://localhost:"));
			return bOk ? X : FString();
		}();
		return S;
	}
	FString LibFolder() { return FPaths::ProjectSavedDir() / TEXT("OpenTeeGolf"); }
	FString LibStatePath() { return LibFolder() / TEXT("shared-courses.json"); }

	TArray<uint8> LibBytes(const FString& S)
	{
		const FTCHARToUTF8 U(*S);
		return TArray<uint8>(reinterpret_cast<const uint8*>(U.Get()), U.Length());
	}
	FString LibJson(const TSharedRef<FJsonObject>& O)
	{
		FString S;
		FJsonSerializer::Serialize(O, TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&S));
		return S;
	}
	TSharedPtr<FJsonObject> LibParse(const FString& S)
	{
		TSharedPtr<FJsonObject> O;
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(S), O);
		return O;
	}
	bool LibWrite(const FString& Path, const TArray<uint8>& B)
	{
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		const FString Part = Path + TEXT(".part");
		return FFileHelper::SaveArrayToFile(B, *Part) && IFileManager::Get().Move(*Path, *Part, true, true);
	}
	void LibFour(TArray<uint8>& To, uint32 N) { for (int32 i = 0; i < 4; i++) To.Add(uint8(N >> (8 * i))); }
	FString LibText(const TSharedPtr<FJsonObject>& O, const TCHAR* K) { FString S; if (O.IsValid()) O->TryGetStringField(K, S); return S; }
	int64 LibNumber(const TSharedPtr<FJsonObject>& O, const TCHAR* K) { double N = 0; if (O.IsValid()) O->TryGetNumberField(K, N); return int64(N); }
	FDateTime LibTime(int64 Ms) { return FDateTime(1970, 1, 1) + FTimespan(Ms * ETimespan::TicksPerMillisecond); }

	// ---- what a course's file shows was done to it
	const TSharedPtr<FJsonObject> LibIn(const TSharedPtr<FJsonObject>& O, const TCHAR* K)
	{
		const TSharedPtr<FJsonObject>* X = nullptr;
		return O.IsValid() && O->TryGetObjectField(K, X) ? *X : nullptr;
	}
	int32 LibCount(const TSharedPtr<FJsonObject>& O, const TCHAR* K)
	{
		const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
		if (O.IsValid() && O->TryGetArrayField(K, L)) return L->Num();
		const TSharedPtr<FJsonObject> M = LibIn(O, K);
		return M.IsValid() ? M->Values.Num() : 0;
	}
	void LibChanges(const TSharedPtr<FJsonObject>& File, UOTGCourseLibrary::FLook& L, bool& bEdited)
	{
		const TSharedPtr<FJsonObject> Real = LibIn(File, TEXT("real")), Files = LibIn(File, TEXT("files")), Course = LibIn(File, TEXT("course"));
		const TSharedPtr<FJsonObject> Trees = LibIn(Files, TEXT("trees_design.json"));
		L.Trees = LibCount(Real, TEXT("userTrees")) + LibCount(Trees, TEXT("trees"));
		int32 N = LibCount(Trees, TEXT("forests")) + LibCount(LibIn(Files, TEXT("structures.json")), TEXT("buildings")) + LibCount(LibIn(Files, TEXT("bridges.json")), TEXT("bridges"))
			+ LibCount(LibIn(Files, TEXT("flyover.json")), TEXT("holes"));
		for (const TCHAR* K : { TEXT("treeAreas"), TEXT("removedTrees"), TEXT("removedRoads"), TEXT("tallGrass"), TEXT("rocks"), TEXT("beds"), TEXT("buildingTypes") }) N += LibCount(Real, K);
		for (const TCHAR* K : { TEXT("ground_edits.json"), TEXT("rough_edits.json"), TEXT("water_design.json"), TEXT("biomes.json") }) N += LibIn(Files, K).IsValid() ? 1 : 0;
		if (const TSharedPtr<FJsonObject> F = LibIn(Real, TEXT("features")))
			for (const auto& Kind : F->Values)
				if (const TArray<TSharedPtr<FJsonValue>>* Shapes = nullptr; Kind.Value.IsValid() && Kind.Value->TryGetArray(Shapes))
					for (const TSharedPtr<FJsonValue>& V : *Shapes)
						if (const TSharedPtr<FJsonObject>* S = nullptr; V.IsValid() && V->TryGetObject(S)) N += LibText(*S, TEXT("src")) == TEXT("user") ? 1 : 0;
		L.bOther = N > 0;
		// (written whenever the course editor saves)
		bEdited = !LibText(LibIn(Course, TEXT("GolfSimBuilder")), TEXT("edited")).IsEmpty();
	}

	// "15 models: clubhouse, barn and more"
	FString LibWords(int32 N, const TCHAR* One, const TArray<FString>& Names)
	{
		TArray<FString> Some;
		for (const FString& S : Names) if (Some.Num() < 3) Some.AddUnique(S);
		TSet<FString> Each(Names);
		return FString::Printf(TEXT("%d %s%s: %s%s"), N, One, N == 1 ? TEXT("") : TEXT("s"), *FString::Join(Some, TEXT(", ")), Each.Num() > Some.Num() ? TEXT(" and more") : TEXT(""));
	}

	struct FLibPacked { TArray<int64> Sizes; FString Why; };

	// Packed, locked and written in Dir: <n>.bin, and start.json, what the server is told first. Away from the game thread
	FLibPacked LibPack(const FString& Dir, const FString& Text, const otg::modpack::FPacked& Mods, const TArray<FString>& Changed, const TSharedRef<FJsonObject>& Start)
	{
		FLibPacked Out;
		TArray<TArray<uint8>> Plain;
		TArray<uint8> Small;
		TArray<TSharedPtr<FJsonValue>> Files;
		TMap<FString, bool> Bigs;
		Plain.AddDefaulted();   // (the first file's place)
		for (int32 i = 0; i < Mods.Files.Num(); i++)
		{
			TArray<uint8> B;
			// (as it was looked at: one changed or gone since would be a surprise to whoever ticked it)
			if (!FFileHelper::LoadFileToArray(B, *Mods.From[i]) || B.Num() != Mods.Files[i].Size)
			{
				Out.Why = FString::Printf(TEXT("%s has changed since this page was opened. Go back to the course and open it again."), *Mods.Files[i].Path);
				return Out;
			}
			const FString H = otg::backuplock::Sha256({ B });
			const TSharedRef<FJsonObject> F = MakeShared<FJsonObject>();
			F->SetStringField(TEXT("p"), Mods.Files[i].Path);
			F->SetNumberField(TEXT("s"), B.Num());
			F->SetStringField(TEXT("h"), H);
			if (B.Num() < LibBig) Small.Append(B);
			else
			{
				F->SetBoolField(TEXT("big"), true);
				if (!Bigs.Contains(H)) { Bigs.Add(H, true); Plain.Add(MoveTemp(B)); }
			}
			Files.Add(MakeShared<FJsonValueObject>(F));
		}
		if (Plain.Num() > UOTGCourseLibrary::MostFiles) { Out.Why = FString::Printf(TEXT("It has too many big models: %d is the most. Untick a mod and try again."), UOTGCourseLibrary::MostFiles - 1); return Out; }
		const TArray<uint8> Course = LibBytes(Text);
		const TSharedRef<FJsonObject> Head = MakeShared<FJsonObject>();
		Head->SetStringField(TEXT("format"), TEXT("Big Splash Golf share"));
		Head->SetNumberField(TEXT("v"), 1);
		Head->SetNumberField(TEXT("course"), Course.Num());
		Head->SetArrayField(TEXT("files"), Files);
		if (Changed.Num())
		{
			TArray<TSharedPtr<FJsonValue>> L;
			for (const FString& S : Changed) L.Add(MakeShared<FJsonValueString>(S));
			Head->SetArrayField(TEXT("changed"), L);
		}
		const TArray<uint8> HeadBytes = LibBytes(LibJson(Head));
		TArray<uint8> Open;
		LibFour(Open, HeadBytes.Num());
		Open.Append(HeadBytes);
		Open.Append(Course);
		Open.Append(Small);
		if (Open.Num() > LibMostOpen) { Out.Why = TEXT("It's too big to share. Untick a mod and try again."); return Out; }
		int32 Size = FCompression::CompressMemoryBound(NAME_Zlib, Open.Num());
		TArray<uint8>& First = Plain[0];
		LibFour(First, Open.Num());
		First.SetNumUninitialized(4 + Size);
		if (!FCompression::CompressMemory(NAME_Zlib, First.GetData() + 4, Size, Open.GetData(), Open.Num(), COMPRESS_BiasSize)) { Out.Why = TEXT("Couldn't pack the course"); return Out; }
		First.SetNum(4 + Size);

		Start->SetStringField(TEXT("print"), otg::backuplock::Sha256(Plain));
		TArray<TSharedPtr<FJsonValue>> Told;
		int64 All = 0;
		for (int32 i = 0; i < Plain.Num(); i++)
		{
			const TArray<uint8> Key = otg::backuplock::Random(32), Locked = otg::backuplock::Lock(Key, FString(), Plain[i]);
			const FString Print = otg::backuplock::Sha256({ Plain[i] }), Sha = otg::backuplock::Sha256({ Locked });
			if (Locked.IsEmpty() || Print.IsEmpty() || Sha.IsEmpty()) { Out.Why = TEXT("Couldn't lock the course"); return Out; }
			if (!LibWrite(Dir / FString::Printf(TEXT("%d.bin"), i), Locked)) { Out.Why = TEXT("Couldn't write it on this PC. Is the disk full?"); return Out; }
			const TSharedRef<FJsonObject> F = MakeShared<FJsonObject>();
			F->SetStringField(TEXT("print"), Print);
			F->SetStringField(TEXT("sha"), Sha);
			F->SetNumberField(TEXT("size"), Locked.Num());
			F->SetStringField(TEXT("key"), BytesToHex(Key.GetData(), Key.Num()).ToLower());
			Told.Add(MakeShared<FJsonValueObject>(F));
			Out.Sizes.Add(Locked.Num());
			All += Locked.Num();
		}
		if (All > UOTGCourseLibrary::MostBytes) { Out.Why = TEXT("It's more than 50 MB, the most for one course. Untick a mod and try again."); return Out; }
		Start->SetArrayField(TEXT("files"), Told);
		if (!LibWrite(Dir / TEXT("start.json"), LibBytes(LibJson(Start)))) Out.Why = TEXT("Couldn't write it on this PC. Is the disk full?");
		return Out;
	}
}

#if !UE_BUILD_SHIPPING
void OTGShareTestSet(UOTGCourseLibrary* L);
#endif

bool UOTGCourseLibrary::HasServer() { return !LibServer().IsEmpty(); }
bool UOTGCourseLibrary::Available() { return HasServer() && otg::addons::On(TEXT("sharing")); }
const FString& UOTGCourseLibrary::Server() { return LibServer(); }

FString UOTGCourseLibrary::Tidy(const FString& S)
{
	FString Out;
	for (const TCHAR C : S)
	{
		if (C == TEXT('\n') || C == TEXT('\t')) Out.AppendChar(TEXT(' '));
		else if (C >= 32 && C != 127 && !(C >= 0x80 && C < 0xA0) && C != 0xAD && C != 0x61C && !(C >= 0x200B && C <= 0x200F && C != 0x200D) && !(C >= 0x2028 && C <= 0x202E) && !(C >= 0x2060 && C <= 0x206F) && C != 0xFEFF) Out.AppendChar(C);
	}
	return Out.TrimStartAndEnd();
}

void UOTGCourseLibrary::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (!HasServer()) return;   // (ready even with the add-on off: it may be turned on while playing)
#if !UE_BUILD_SHIPPING
	OTGShareTestSet(this);
#endif
	Load();
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UOTGCourseLibrary::Tick), 0.25f);
}

void UOTGCourseLibrary::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
#if !UE_BUILD_SHIPPING
	OTGShareTestSet(nullptr);
#endif
	if (Sending) { Sending->OnProcessRequestComplete().Unbind(); Sending->CancelRequest(); Sending.Reset(); }
	Super::Deinitialize();
}

FString UOTGCourseLibrary::Dir(const FString& Key) const { return LibFolder() / TEXT("Sharing") / Key; }

// ------------------------------------------------------------------ what's kept

UOTGCourseLibrary::FThere UOTGCourseLibrary::ReadThere(const TSharedPtr<FJsonObject>& O)
{
	FThere T;
	T.Id = LibText(O, TEXT("id"));
	T.Course = LibText(O, TEXT("course")) + LibText(O, TEXT("group"));
	T.State = LibText(O, TEXT("state"));
	T.Why = LibText(O, TEXT("why"));
	T.Bytes = LibNumber(O, TEXT("size"));
	T.Made = LibNumber(O, TEXT("made"));
	T.Live = LibNumber(O, TEXT("live"));
	return T;
}

void UOTGCourseLibrary::Load()
{
	FString Text;
	const TSharedPtr<FJsonObject> O = FFileHelper::LoadFileToString(Text, *LibStatePath()) ? LibParse(Text) : nullptr;
	Token = LibText(O, TEXT("key"));
	By = LibText(O, TEXT("by"));
	const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
	if (O.IsValid() && O->TryGetArrayField(TEXT("hidden"), L)) for (const auto& V : *L) Hidden.Add(V->AsString());
	// (the library's last answer, until it gives the next)
	if (O.IsValid() && O->TryGetArrayField(TEXT("there"), L)) for (const auto& V : *L) There.Add(ReadThere(V->AsObject()));
	if (O.IsValid() && O->TryGetArrayField(TEXT("shares"), L))
		for (const auto& V : *L)
		{
			const TSharedPtr<FJsonObject> I = V->AsObject();
			FShare S;
			S.Key = LibText(I, TEXT("key"));
			S.Version = LibText(I, TEXT("version"));
			S.CourseId = LibText(I, TEXT("course"));
			S.Name = LibText(I, TEXT("name"));
			S.Where = LibText(I, TEXT("where"));
			S.Why = LibText(I, TEXT("why"));
			S.Step = EStep(FMath::Clamp<int64>(LibNumber(I, TEXT("step")), 0, int64(EStep::There)));
			S.At = LibTime(LibNumber(I, TEXT("at")));
			S.Bytes = LibNumber(I, TEXT("bytes"));
			const TArray<TSharedPtr<FJsonValue>>* Ps = nullptr;
			if (I.IsValid() && I->TryGetArrayField(TEXT("files"), Ps))
				for (const auto& P : *Ps) { FPart& X = S.Parts.AddDefaulted_GetRef(); X.Id = LibText(P->AsObject(), TEXT("id")); X.Size = LibNumber(P->AsObject(), TEXT("size")); P->AsObject()->TryGetBoolField(TEXT("sent"), X.bSent); }
			if (S.Key.IsEmpty()) continue;
			if (S.Step == EStep::Pack) { S.Step = EStep::Failed; S.Why = TEXT("The game closed before it was ready to send."); }
			All.Add(MoveTemp(S));
		}
	// (what's left of ones that are gone)
	TArray<FString> Dirs;
	IFileManager::Get().FindFiles(Dirs, *(LibFolder() / TEXT("Sharing/*")), false, true);
	for (const FString& D : Dirs) if (const FShare* S = Find(D); !S || S->Step == EStep::There) IFileManager::Get().DeleteDirectory(*Dir(D), false, true);
}

void UOTGCourseLibrary::Save() const
{
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetStringField(TEXT("key"), Token);
	O->SetStringField(TEXT("by"), By);
	TArray<TSharedPtr<FJsonValue>> L, H;
	for (const FShare& S : All)
	{
		const TSharedRef<FJsonObject> I = MakeShared<FJsonObject>();
		I->SetStringField(TEXT("key"), S.Key);
		I->SetStringField(TEXT("version"), S.Version);
		I->SetStringField(TEXT("course"), S.CourseId);
		I->SetStringField(TEXT("name"), S.Name);
		I->SetStringField(TEXT("where"), S.Where);
		I->SetStringField(TEXT("why"), S.Why);
		I->SetNumberField(TEXT("step"), int32(S.Step));
		I->SetNumberField(TEXT("at"), double((S.At - FDateTime(1970, 1, 1)).GetTicks() / ETimespan::TicksPerMillisecond));
		I->SetNumberField(TEXT("bytes"), double(S.Bytes));
		TArray<TSharedPtr<FJsonValue>> Ps;
		for (const FPart& P : S.Parts)
		{
			const TSharedRef<FJsonObject> X = MakeShared<FJsonObject>();
			X->SetStringField(TEXT("id"), P.Id);
			X->SetNumberField(TEXT("size"), double(P.Size));
			X->SetBoolField(TEXT("sent"), P.bSent);
			Ps.Add(MakeShared<FJsonValueObject>(X));
		}
		I->SetArrayField(TEXT("files"), Ps);
		L.Add(MakeShared<FJsonValueObject>(I));
	}
	TArray<TSharedPtr<FJsonValue>> Ts;
	for (const FThere& T : There)
	{
		const TSharedRef<FJsonObject> X = MakeShared<FJsonObject>();
		X->SetStringField(TEXT("id"), T.Id);
		X->SetStringField(TEXT("course"), T.Course);
		X->SetStringField(TEXT("state"), T.State);
		X->SetStringField(TEXT("why"), T.Why);
		X->SetNumberField(TEXT("size"), double(T.Bytes));
		X->SetNumberField(TEXT("made"), double(T.Made));
		X->SetNumberField(TEXT("live"), double(T.Live));
		Ts.Add(MakeShared<FJsonValueObject>(X));
	}
	O->SetArrayField(TEXT("there"), Ts);
	for (const FString& X : Hidden) H.Add(MakeShared<FJsonValueString>(X));
	O->SetArrayField(TEXT("shares"), L);
	O->SetArrayField(TEXT("hidden"), H);
	if (!LibWrite(LibStatePath(), LibBytes(LibJson(O)))) UE_LOG(LogOTGLibrary, Warning, TEXT("Shared courses: couldn't write %s"), *LibStatePath());
}

// ------------------------------------------------------------------ before sharing

void UOTGCourseLibrary::LookAt(const FOTGCourseInfo& Info)
{
	const int32 Run = ++LookRun;
	Looked = FLook();
	Looked.CourseId = Info.Id;
	LookRev++;
	UOTGHelperSubsystem* H = GetGameInstance()->GetSubsystem<UOTGHelperSubsystem>();
	auto No = [this](const TCHAR* Why) { Looked.Problem = Why; Looked.bReady = true; };
	if (!H || !H->HasSource(Info.Id) || Info.ExportDir.IsEmpty()) return No(TEXT("Only courses built in the game can be shared."));
	if (!Info.SharedFrom.IsEmpty()) return No(TEXT("This is another player's version, from an online game. Only they can share it."));
	if (H->ActiveFor(Info.Id)) return No(TEXT("It's being built or updated. Share it when that's done."));

	// (the mods are asked about here; their files are read away from the game thread)
	struct FAsked { FMod M; TArray<otg::modpack::FOffer> Offers; };
	TArray<FAsked> Asked;
	TMap<FString, FString> NameOf;
	otg::mods::OnCourse(FString(), false);   // (whatever came with the course last played isn't in use here)
	const TArray<otg::modpack::FOffer> Round = otg::modpack::OffersForRound();
	// (one that came from the library: its mods came with it, and go on with it. One of the player's own by the same
	// name isn't the one on the course)
	const otg::coursefile::FCameFrom Came = otg::coursefile::ReadCameFrom(FPaths::Combine(H->SourcesDir(), Info.Id));
	const TArray<otg::mods::FMod> With = Came.IsSet() ? otg::mods::InLibraryFor(Info.Id) : TArray<otg::mods::FMod>();
	TArray<const otg::mods::FMod*> Each;
	for (const otg::mods::FMod& M : With) Each.Add(&M);
	for (const otg::mods::FMod& M : otg::mods::All()) if (otg::mods::On(M.Id) && !With.ContainsByPredicate([&](const otg::mods::FMod& X) { return X.Id == M.Id; })) Each.Add(&M);
	for (int32 At = 0; At < Each.Num(); At++)
	{
		const otg::mods::FMod& M = *Each[At];
		const TArray<otg::modpack::FOffer> Offers = At < With.Num() ? otg::modpack::OffersIn(M) : Round;
		for (const otg::mods::FThing& T : M.Things) NameOf.Add(M.Id + FPaths::GetCleanFilename(T.File), T.Name);
		for (const bool bModels : { true, false })
		{
			FAsked A;
			A.M.Id = M.Id;
			A.M.Name = M.Name;
			A.M.Key = M.Id + (bModels ? TEXT("|models") : TEXT("|looks"));
			if (!bModels) for (const auto& F : M.Files) if (!F.Key.EndsWith(TEXT("_normal"))) { A.M.Picture = F.Value; break; }
			bool bAny = false;
			for (const otg::modpack::FOffer& O : Offers)
			{
				// (only the player's own: what came with a host's course isn't theirs to pass on)
				if (!FPaths::IsUnderDirectory(O.File, M.Dir) || otg::modpack::ModOf(O.Path) != M.Id) continue;
				const bool bAbout = O.Types.Num() == 1 && O.Types[0] == TEXT("?");
				if (!bAbout && O.Types.IsEmpty() == bModels) continue;
				bAny |= !bAbout;
				A.Offers.Add(O);
			}
			if (bAny) Asked.Add(MoveTemp(A));
		}
	}
	TMap<FString, FString> PartOf;
	for (const otg::mods::FPart& P : otg::mods::Parts()) PartOf.Add(P.Key, FString(P.Name).ToLower());
	TWeakObjectPtr<UOTGCourseLibrary> Self(this);
	Async(EAsyncExecution::ThreadPool, [Self, Run, Info, Src = FPaths::Combine(H->SourcesDir(), Info.Id), Asked = MoveTemp(Asked), NameOf, PartOf, Came]() mutable {
		FLook L;
		L.From = Came.By;
		L.CourseId = Info.Id;
		bool bEdited = false;
		const TSharedPtr<FJsonObject> File = otg::coursefile::Make(Src, Info.ExportDir, Info.Id, Info.Name, Info.Location, Info.Holes, true);
		const FString Map = otg::coursefile::MapSource(LibIn(File, TEXT("course")));
		if (!File.IsValid()) L.Problem = TEXT("Couldn't read the course's design.");
		else if (!otg::coursefile::CanTravel(Map)) L.Problem = TEXT("It was made from an old photo or isn't on the map, so another PC couldn't build it.");
		else
		{
			LibChanges(File, L, bEdited);
			// (after what was changed is counted: a shape the player reshaped is still their doing)
			L.FromPhoto = otg::coursefile::LeaveOutPhotoShapes(File.ToSharedRef(), &L.FromPhotoOwn);
			L.Bytes = otg::coursefile::Pack(LibJson(File.ToSharedRef())).Num() + LibLockBytes;
			const TSet<FString> Types = otg::modpack::TypesOn(Info.ExportDir);
			TSet<FString> Has;
			for (FAsked& A : Asked)
			{
				const bool bModels = A.M.Key.EndsWith(TEXT("|models"));
				A.M.Files = otg::modpack::Pack(A.Offers, Types);
				TArray<FString> Names;
				for (int32 i = 0; i < A.M.Files.Files.Num(); i++)
				{
					A.M.Bytes += A.M.Files.Files[i].Size;
					const FString Of = FPaths::GetCleanFilename(A.M.Files.Files[i].Path);
					if (Of == TEXT("mod.json")) continue;
					FString Part = FPaths::GetBaseFilename(Of);
					const FString* N = NameOf.Find(A.M.Id + Of);
					if (!bModels) { if (Part.RemoveFromEnd(TEXT("_normal"))) continue; N = PartOf.Find(Part); }
					Names.Add(N ? *N : Part.Replace(TEXT("_"), TEXT(" ")));
				}
				if (!Names.Num()) continue;
				if (bModels) A.M.Models = Names.Num();
				A.M.Words = LibWords(Names.Num(), bModels ? TEXT("model") : TEXT("picture"), Names) + (bModels ? TEXT("") : TEXT(". On every course, not just this one"));
				for (const otg::modpack::FOffer& O : A.Offers) if (bModels) Has.Append(O.Types);
				L.Mods.Add(MoveTemp(A.M));
			}
			for (const FString& T : Types) if (!Has.Contains(T)) L.Missing.Add(T);
		}
		AsyncTask(ENamedThreads::GameThread, [Self, Run, L = MoveTemp(L), bEdited, Got = Came.Got]() mutable {
			if (!Self.IsValid() || Self->LookRun != Run) return;
			TArray<FString> Names;   // (asked here: the mods are the game thread's)
			for (const FString& T : L.Missing) Names.AddUnique(otg::mods::ThingName(T).Replace(TEXT(" (mod missing)"), TEXT("")));
			L.Missing = MoveTemp(Names);
			Self->Looked = MoveTemp(L);
			auto Done = [Self, Run, bEdited, Got](int32 Kept) {
				if (!Self.IsValid() || Self->LookRun != Run) return;
				FLook& X = Self->Looked;
				// (Kept: how many changes since the first version here; less than none, there isn't one to compare with)
				if (!X.Trees && !X.bOther && !X.Changed.Num() && !X.Mods.ContainsByPredicate([](const FMod& M) { return M.Models > 0; }) && (!bEdited || Kept == 0))
					X.Problem = TEXT("You haven't changed anything on this course yet. Anyone can already build it like this themselves.");
				if (Got && Kept == 0) X.Problem = FString::Printf(TEXT("This is %s's version as it came, and it's in the library already. Once you've changed something on it, you can share yours."), *X.From);
				X.bReady = true;
				Self->LookRev++;
			};
			UOTGHelperSubsystem* Help = Self->GetGameInstance()->GetSubsystem<UOTGHelperSubsystem>();
			if (!Self->Looked.Problem.IsEmpty() || !Help || !Help->Available()) { Done(-1); return; }
			// What's different from the course as it was first kept here (lib/history.js), if it has been
			const FString Path = TEXT("/api/courses/") + Self->Looked.CourseId + TEXT("/history");
			Help->Get(Path, [Self, Run, Path, Done, Got](int32 Code, TSharedPtr<FJsonValue> J, const FString&) {
				if (!Self.IsValid() || Self->LookRun != Run) return;
				const TArray<TSharedPtr<FJsonValue>>* Vs = nullptr;
				const TSharedPtr<FJsonObject>* O = nullptr;
				if (Code != 200 || !J.IsValid() || !J->TryGetObject(O) || !(*O)->TryGetArrayField(TEXT("versions"), Vs) || !Vs->Num()) { Done(-1); return; }
				// (one from the library: since it came, not since what it may have replaced. Newest first)
				TSharedPtr<FJsonObject> Since = Vs->Last()->AsObject();
				FDateTime When;
				bool bCame = false;
				for (int32 i = Vs->Num() - 1; Got && i >= 0; i--)
				{
					const TSharedPtr<FJsonObject> V = (*Vs)[i]->AsObject();
					if (!FDateTime::ParseIso8601(*LibText(V, TEXT("at")), When) || When < LibTime(Got)) continue;
					// (built: as it came. One before that is what its folder had while it was being built)
					const bool bBuilt = LibText(V, TEXT("kind")) == TEXT("update");
					if (!bCame || bBuilt) Since = V;
					bCame = true;
					if (bBuilt) break;
				}
				Self->GetGameInstance()->GetSubsystem<UOTGHelperSubsystem>()->Get(Path + TEXT("/compare?b=now&a=") + LibText(Since, TEXT("id")), [Self, Run, Done](int32 Code2, TSharedPtr<FJsonValue> J2, const FString&) {
					if (!Self.IsValid() || Self->LookRun != Run) return;
					const TArray<TSharedPtr<FJsonValue>>* Gs = nullptr;
					const TSharedPtr<FJsonObject>* O2 = nullptr;
					if (Code2 != 200 || !J2.IsValid() || !J2->TryGetObject(O2) || !(*O2)->TryGetArrayField(TEXT("groups"), Gs)) { Done(-1); return; }
					for (const TSharedPtr<FJsonValue>& G : *Gs)
						if (const TSharedPtr<FJsonObject> X = G->AsObject(); X.IsValid() && Self->Looked.Changed.Num() < 12) Self->Looked.Changed.Add((LibText(X, TEXT("title")) + TEXT(": ") + LibText(X, TEXT("text"))).Left(120));
					Done(Gs->Num());
				});
			});
		});
	});
}

int64 UOTGCourseLibrary::BytesWith(const TSet<FString>& Ticked) const
{
	int64 N = Looked.Bytes;
	TSet<FString> Seen;   // (the same file twice is sent once)
	for (const FMod& M : Looked.Mods)
		if (Ticked.Contains(M.Key))
			for (const otg::modpack::FFile& F : M.Files.Files)
			{
				bool bHad = false;
				Seen.Add(F.Size < LibBig ? F.Path : F.Hash, &bHad);
				if (!bHad) N += F.Size;
			}
	return N;
}

FString UOTGCourseLibrary::Wrong(const FString& InBy, const FString& InNote)
{
	const FString B = InBy.TrimStartAndEnd(), N = InNote.TrimStartAndEnd();
	if (B.IsEmpty()) return TEXT("Type your name or a nickname first.");
	if (B.Len() > MostBy) return FString::Printf(TEXT("The name can be %d letters at most."), MostBy);
	if (N.Len() > MostNote) return FString::Printf(TEXT("The note can be %d letters at most."), MostNote);
	return FString();
}

bool UOTGCourseLibrary::Share(const FOTGCourseInfo& Info, const FString& InBy, const FString& InNote, const TSet<FString>& Ticked, FString& Why)
{
	const FString B = Tidy(InBy), N = Tidy(InNote);
	Why = Wrong(B, N);
	if (Why.IsEmpty() && (!Looked.bReady || Looked.CourseId != Info.Id)) Why = TEXT("Still looking at the course: try again in a moment.");
	if (Why.IsEmpty()) Why = Looked.Problem;
	if (Why.IsEmpty() && All.ContainsByPredicate([&](const FShare& S) { return S.CourseId == Info.Id && S.Step < EStep::Failed; })) Why = TEXT("This course is being uploaded already: see My shared courses.");
	if (Why.IsEmpty() && BytesWith(Ticked) > MostBytes) Why = TEXT("It's more than 50 MB, the most for one course. Untick a mod and try again.");
	if (!Why.IsEmpty()) return false;
	UOTGHelperSubsystem* H = GetGameInstance()->GetSubsystem<UOTGHelperSubsystem>();
	if (Token.IsEmpty())
	{
		const TArray<uint8> K = otg::backuplock::Random(32);
		if (K.Num() != 32) { Why = TEXT("Couldn't make a key to share with."); return false; }
		Token = BytesToHex(K.GetData(), K.Num()).ToLower();
	}
	By = B;
	// (one of this course that didn't get there gives way to this one)
	for (int32 i = All.Num() - 1; i >= 0; i--) if (All[i].CourseId == Info.Id && All[i].Step == EStep::Failed) Drop(FString(All[i].Key));

	FShare S;
	S.Key = FGuid::NewGuid().ToString(EGuidFormats::DigitsLower);
	S.CourseId = Info.Id;
	S.Name = Info.Name;
	S.Where = Info.Location;
	S.Bytes = BytesWith(Ticked);
	S.At = FDateTime::UtcNow();
	otg::modpack::FPacked Mods;
	TSet<FString> Seen;
	for (const FMod& M : Looked.Mods)
		if (Ticked.Contains(M.Key))
			for (int32 i = 0; i < M.Files.Files.Num(); i++)
			{
				bool bHad = false;
				Seen.Add(M.Files.Files[i].Path.ToLower(), &bHad);
				if (!bHad) { Mods.Files.Add(M.Files.Files[i]); Mods.From.Add(M.Files.From[i]); }
			}
	// (its folder here may still have a name the game doesn't use: that doesn't go with it)
	FString Id = Info.Id;
	if (otg::names::Blocked(Id.Replace(TEXT("_"), TEXT(" ")), otg::names::PlaceOf(H->SourcesDir(), Info.Id, Info.Location)))
	{
		Id.Reset();
		for (const TCHAR C : Info.Name) Id.AppendChar(FChar::IsAlnum(C) || C == TEXT('-') ? C : TEXT('_'));
	}
	const TSharedRef<FJsonObject> Start = MakeShared<FJsonObject>();
	Start->SetBoolField(TEXT("mine"), true);
	Start->SetStringField(TEXT("by"), B);
	Start->SetStringField(TEXT("note"), N);
	if (const otg::coursefile::FCameFrom Came = otg::coursefile::ReadCameFrom(FPaths::Combine(H->SourcesDir(), Info.Id)); Came.IsSet()) Start->SetStringField(TEXT("basedOn"), Came.Version);
	Start->SetStringField(TEXT("needs"), GetDefault<UGeneralProjectSettings>()->ProjectVersion);
	const FString Key = S.Key, To = Dir(S.Key), Src = FPaths::Combine(H->SourcesDir(), Info.Id);
	All.Add(MoveTemp(S));
	Save();
	Changed();
	TWeakObjectPtr<UOTGCourseLibrary> Self(this);
	Async(EAsyncExecution::ThreadPool, [Self, Key, To, Src, Id, Info, Mods, Said = Looked.Changed, Start]() {
		const TSharedPtr<FJsonObject> File = otg::coursefile::Make(Src, Info.ExportDir, Info.Id, Info.Name, Info.Location, Info.Holes, true);
		FLibPacked P;
		if (!File.IsValid()) P.Why = TEXT("Couldn't read the course's design.");
		else
		{
			File->SetStringField(TEXT("id"), Id);
			otg::coursefile::LeaveOutPhotoShapes(File.ToSharedRef());
			const TSharedPtr<FJsonObject> Course = LibIn(File, TEXT("course"));
			const FString Map = otg::coursefile::MapSource(Course), Group = LibText(LibIn(Course, TEXT("GolfSimBuilder")), TEXT("group"));
			Start->SetStringField(TEXT("course"), otg::backuplock::CourseNumber(Map));
			Start->SetStringField(TEXT("group"), Group.IsEmpty() ? FString() : otg::backuplock::CourseNumber(Map + TEXT("#") + Group));
			P = LibPack(To, LibJson(File.ToSharedRef()), Mods, Said, Start);
		}
		AsyncTask(ENamedThreads::GameThread, [Self, Key, To, P]() {
			FShare* X = Self.IsValid() ? Self->Find(Key) : nullptr;
			if (!X) { IFileManager::Get().DeleteDirectory(*To, false, true); return; }   // (stopped meanwhile)
			if (!P.Why.IsEmpty()) { Self->Fail(*X, P.Why); return; }
			X->Bytes = 0;
			for (const int64 Size : P.Sizes) { X->Parts.AddDefaulted_GetRef().Size = Size; X->Bytes += Size; }
			X->Step = EStep::Start;
			UE_LOG(LogOTGLibrary, Display, TEXT("Shared courses: %s packed, %d files, %lld bytes"), *X->CourseId, X->Parts.Num(), X->Bytes);
			Self->Save();
			Self->Changed();
		});
	});
	return true;
}

// ------------------------------------------------------------------ sending

void UOTGCourseLibrary::Call(const TCHAR* Verb, const FString& Path, const TArray<uint8>& Body, bool bFile, FThen Then)
{
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> R = FHttpModule::Get().CreateRequest();
	R->SetURL(LibServer() + Path);
	R->SetVerb(Verb);
	// (a file: as long as a slow line needs. The server passes it on before it answers)
	R->SetTimeout(bFile ? 120.f + Body.Num() / 40000.f : 60.f);
	if (bFile) R->SetActivityTimeout(120.f);
	R->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + Token);
	if (Body.Num())
	{
		R->SetHeader(TEXT("Content-Type"), bFile ? TEXT("application/octet-stream") : TEXT("application/json"));
		R->SetContent(Body);
	}
	TWeakObjectPtr<UOTGCourseLibrary> Self(this);
	if (bFile) R->OnRequestProgress64().BindLambda([Self](FHttpRequestPtr, uint64 Sent, uint64) { if (Self.IsValid()) Self->Going = int64(Sent); });
	R->OnProcessRequestComplete().BindLambda([Self, Then](FHttpRequestPtr, FHttpResponsePtr Res, bool bOk) {
		if (!Self.IsValid()) return;
		const int32 Status = bOk && Res.IsValid() ? Res->GetResponseCode() : 0;
		const TSharedPtr<FJsonObject> Said = Status ? LibParse(Res->GetContentAsString()) : nullptr;
		Then(Said.IsValid() ? Status : 0, Said);   // (a page that isn't the server's: a hotel's sign-in, say)
	});
	if (bFile) Sending = R;
	R->ProcessRequest();
}

bool UOTGCourseLibrary::Tick(float)
{
	// (turned off with a course half sent: it waits, and goes on when it's turned on again)
	if (Available() && Busy.IsEmpty() && FPlatformTime::Seconds() >= NextAt) Next();
	return true;
}

void UOTGCourseLibrary::Later(FShare& S, const FString& Why)
{
	// (15 s, 30 s, a minute... five at most)
	NextAt = FPlatformTime::Seconds() + FMath::Min(300.0, 15.0 * double(1 << FMath::Min(Waits++, 5)));
	if (S.Why != Why) { S.Why = Why; Changed(); }
}

void UOTGCourseLibrary::Fail(FShare& S, const FString& Why)
{
	S.Step = EStep::Failed;
	S.Why = Why;
	UE_LOG(LogOTGLibrary, Display, TEXT("Shared courses: %s not sent: %s"), *S.CourseId, *Why);
	Save();
	Changed();
}

bool UOTGCourseLibrary::Trouble(FShare& S, int32 Status, const TSharedPtr<FJsonObject>& Said)
{
	if (Status == 200 || Status == 201) { Waits = 0; S.Why.Reset(); return false; }
	const FString Error = LibText(Said, TEXT("error")), Words = LibText(Said, TEXT("message"));
	if (!Status) Later(S, TEXT("Can't reach the library. It carries on by itself."));
	else if (Error == TEXT("slow-down") || Error == TEXT("again") || Error == TEXT("busy") || Error == TEXT("not-ready") || Error == TEXT("server") || Error == TEXT("damaged") || (Status >= 500 && Words.IsEmpty())) Later(S, TEXT("The library is busy. It carries on by itself."));
	// (left too long, and cleared there: from the start)
	else if (Error == TEXT("gone") && S.Again++ < 3) { S.Step = EStep::Start; Save(); }
	else Fail(S, Words.IsEmpty() ? FString::Printf(TEXT("The library had a problem (%d)."), Status) : Words.EndsWith(TEXT(".")) ? Words : Words + TEXT("."));
	return true;
}

// The next thing to do for the first share that isn't there yet
void UOTGCourseLibrary::Next()
{
	FShare* S = All.FindByPredicate([](const FShare& X) { return X.Step == EStep::Start || X.Step == EStep::Send || X.Step == EStep::Finish; });
	if (!S) return;
	const FString Key = S->Key;
	// (its answer, if it hasn't been stopped meanwhile)
	auto Mine = [this, Key](TFunction<void(FShare&, int32, const TSharedPtr<FJsonObject>&)> Then) {
		return [this, Key, Then](int32 Status, const TSharedPtr<FJsonObject>& Said) {
			if (Busy == Key) { Busy.Reset(); Going = 0; Sending.Reset(); }
			if (FShare* X = Find(Key); X && !Trouble(*X, Status, Said)) { Then(*X, Status, Said); Save(); Changed(); }
		};
	};
	TArray<uint8> Body;
	if (S->Step == EStep::Start)
	{
		if (!FFileHelper::LoadFileToArray(Body, *(Dir(Key) / TEXT("start.json")))) { Fail(*S, TEXT("What was to be sent isn't on this PC any more. Share the course again.")); return; }
		Busy = Key;
		Call(TEXT("POST"), TEXT("/v1/share"), Body, false, Mine([this](FShare& X, int32, const TSharedPtr<FJsonObject>& Said) {
			const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
			if (!Said->TryGetArrayField(TEXT("files"), L) || L->Num() != X.Parts.Num()) { Fail(X, TEXT("The library's answer couldn't be read.")); return; }
			X.Version = LibText(Said, TEXT("id"));
			for (int32 i = 0; i < L->Num(); i++)
			{
				bool bNeeded = true;
				const TSharedPtr<FJsonObject> F = (*L)[i]->AsObject();
				F->TryGetBoolField(TEXT("needed"), bNeeded);
				X.Parts[i].Id = LibText(F, TEXT("id"));
				X.Parts[i].bSent = !bNeeded;
			}
			X.Step = EStep::Send;
		}));
		return;
	}
	const int32 At = S->Step == EStep::Send ? S->Parts.IndexOfByPredicate([](const FPart& P) { return !P.bSent; }) : INDEX_NONE;
	if (At != INDEX_NONE)
	{
		if (!FFileHelper::LoadFileToArray(Body, *(Dir(Key) / FString::Printf(TEXT("%d.bin"), At)))) { Fail(*S, TEXT("What was to be sent isn't on this PC any more. Share the course again.")); return; }
		Busy = Key;
		Call(TEXT("PUT"), TEXT("/v1/file/") + S->Parts[At].Id, Body, true, Mine([At](FShare& X, int32, const TSharedPtr<FJsonObject>&) { X.Parts[At].bSent = true; }));
		return;
	}
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetStringField(TEXT("id"), S->Version);
	Busy = Key;
	S->Step = EStep::Finish;
	Call(TEXT("POST"), TEXT("/v1/share/done"), LibBytes(LibJson(O)), false, [this, Key, Then = Mine([this, Key](FShare& X, int32, const TSharedPtr<FJsonObject>&) {
		X.Step = EStep::There;
		X.At = FDateTime::UtcNow();
		IFileManager::Get().DeleteDirectory(*Dir(Key), false, true);
		UE_LOG(LogOTGLibrary, Display, TEXT("Shared courses: %s is waiting to be checked"), *X.CourseId);
		Refresh(true);
	})](int32 Status, const TSharedPtr<FJsonObject>& Said) {
		// (it says some haven't come: which, it says in the list)
		if (FShare* X = Find(Key); X && LibText(Said, TEXT("error")) == TEXT("not-all") && X->Again++ < 3)
		{
			Busy.Reset();
			Later(*X, FString());
			Refresh(true);
			return;
		}
		Then(Status, Said);
	});
}

// ------------------------------------------------------------------ what's there

void UOTGCourseLibrary::Refresh(bool bNow)
{
	if (!Available() || Token.IsEmpty() || bAsking || (!bNow && FPlatformTime::Seconds() < LastAsked + 60)) return;
	bAsking = true;
	LastAsked = FPlatformTime::Seconds();
	Call(TEXT("GET"), TEXT("/v1/mine"), {}, false, [this](int32 Status, const TSharedPtr<FJsonObject>& Said) {
		bAsking = false;
		const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
		Problem.Reset();
		if (Status == 200 && Said->TryGetArrayField(TEXT("versions"), L))
		{
			bool bBlocked = false;
			Said->TryGetBoolField(TEXT("blocked"), bBlocked);
			if (bBlocked) Problem = TEXT("You can't share courses any more.");
			There.Reset();
			for (const TSharedPtr<FJsonValue>& V : *L)
			{
				const TSharedPtr<FJsonObject> O = V->AsObject();
				if (!O.IsValid()) continue;
				FThere T = ReadThere(O);
				const TArray<TSharedPtr<FJsonValue>>* Need = nullptr;
				if (FShare* S = All.FindByPredicate([&](const FShare& X) { return X.Version == T.Id && X.Step == EStep::Finish; }); S && O->TryGetArrayField(TEXT("needed"), Need) && Need->Num())
				{
					for (FPart& P : S->Parts) P.bSent = !Need->ContainsByPredicate([&](const TSharedPtr<FJsonValue>& N) { return N->AsString() == P.Id; });
					S->Step = EStep::Send;
				}
				There.Add(MoveTemp(T));
			}
			// (one that was cleared there, long after it was taken down or turned down)
			All.RemoveAll([this](const FShare& S) { return S.Step == EStep::There && S.At < FDateTime::UtcNow() - FTimespan::FromMinutes(5) && !There.ContainsByPredicate([&](const FThere& T) { return T.Id == S.Version; }); });
			Save();
		}
		else if (Status != 401) Problem = TEXT("Can't reach the library just now, so this may be out of date.");   // (401: nothing has been shared yet)
		Changed();
	});
}

TArray<UOTGCourseLibrary::FShown> UOTGCourseLibrary::Shares() const
{
	TArray<FShown> Out;
	bool bFirst = true;   // (they go one after another)
	for (const FShare& S : All)
	{
		if (Hidden.Contains(S.Version)) continue;
		FShown X;
		X.Key = S.Key;
		X.CourseId = S.CourseId;
		X.Name = S.Name;
		X.Where = S.Where;
		X.Why = S.Why;
		X.Bytes = S.Bytes;
		X.At = S.At;
		X.State = S.Step == EStep::Pack ? EState::Packing : S.Step == EStep::Failed ? EState::Failed : S.Step == EStep::There ? EState::Waiting : EState::Uploading;
		if (S.Step >= EStep::Start && S.Step <= EStep::Finish)
		{
			if (!bFirst && X.Why.IsEmpty()) X.Why = TEXT("Next, when the one before it is sent.");
			bFirst = false;
		}
		if (S.Step == EStep::There)
			if (const FThere* T = There.FindByPredicate([&](const FThere& Y) { return Y.Id == S.Version; }))
			{
				if (T->State == TEXT("withdrawn") || T->State == TEXT("replaced")) continue;
				X.Why = T->Why;
				X.State = T->State == TEXT("live") ? EState::Live : T->State == TEXT("refused") ? EState::Refused : T->State == TEXT("removed") ? EState::Removed : EState::Waiting;
				if (X.State == EState::Live)
				{
					X.At = LibTime(T->Live ? T->Live : T->Made);
					X.Versions = 0;
					for (const FThere& Y : There) if (Y.State == TEXT("live") && Y.Course == T->Course) { X.Versions++; X.Version += Y.Made < T->Made ? 1 : 0; }
				}
			}
		Out.Add(MoveTemp(X));
	}
	// (those on their way first, then the newest)
	Out.StableSort([](const FShown& A, const FShown& B) {
		const bool Ax = A.State <= EState::Failed, Bx = B.State <= EState::Failed;
		return Ax != Bx ? Ax : A.At > B.At;
	});
	return Out;
}

int64 UOTGCourseLibrary::SentBytes(const FString& Key) const
{
	const FShare* S = Find(Key);
	if (!S) return 0;
	int64 N = Busy == Key ? Going : 0;
	for (const FPart& P : S->Parts) N += P.bSent ? P.Size : 0;
	return FMath::Min(N, S->Bytes);
}

void UOTGCourseLibrary::Drop(const FString& Key)
{
	const FShare* S = Find(Key);
	if (!S) return;
	const FString Version = S->Version;
	const bool bThere = S->Step == EStep::There;
	if (Busy == Key)
	{
		if (Sending) { Sending->OnProcessRequestComplete().Unbind(); Sending->CancelRequest(); Sending.Reset(); }
		Busy.Reset();
		Going = 0;
	}
	All.RemoveAll([&](const FShare& X) { return X.Key == Key; });
	IFileManager::Get().DeleteDirectory(*Dir(Key), false, true);
	NextAt = 0;
	// (what had got there is let go now, not in a day. No answer: the server clears it by itself)
	if (!Version.IsEmpty() && !bThere)
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("id"), Version);
		Call(TEXT("POST"), TEXT("/v1/withdraw"), LibBytes(LibJson(O)), false, [](int32, const TSharedPtr<FJsonObject>&) {});
	}
	Save();
	Changed();
}

void UOTGCourseLibrary::Stop(const FString& Key) { Drop(Key); }

void UOTGCourseLibrary::TryAgain(const FString& Key)
{
	FShare* S = Find(Key);
	if (!S || S->Step != EStep::Failed) return;
	S->Step = EStep::Start;
	S->Again = 0;
	S->Why.Reset();
	for (FPart& P : S->Parts) P.bSent = false;
	NextAt = 0;
	Waits = 0;
	Save();
	Changed();
}

void UOTGCourseLibrary::TakeDown(const FString& Key)
{
	const FShare* S = Find(Key);
	if (!S || S->Step != EStep::There) return;
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetStringField(TEXT("id"), S->Version);
	Call(TEXT("POST"), TEXT("/v1/withdraw"), LibBytes(LibJson(O)), false, [this, Version = S->Version](int32 Status, const TSharedPtr<FJsonObject>& Said) {
		if (Status == 200 || Status == 404)
		{
			for (FThere& T : There) if (T.Id == Version) T.State = LibText(Said, TEXT("state")).IsEmpty() ? FString(TEXT("withdrawn")) : LibText(Said, TEXT("state"));
			Refresh(true);
		}
		else Problem = TEXT("Couldn't reach the library, so it's still there. Try again in a moment.");
		Changed();
	});
}

void UOTGCourseLibrary::Remove(const FString& Key)
{
	if (const FShare* S = Find(Key); S && S->Step == EStep::There) { Hidden.Add(S->Version); Save(); Changed(); }
	else Drop(Key);
}

// ------------------------------------------------------------------ testing

#if !UE_BUILD_SHIPPING
namespace
{
	UOTGCourseLibrary* TheLibrary = nullptr;
	// OTG.Shares stop | again | takedown | remove <course folder>: My shared courses' buttons, for its newest
	FAutoConsoleCommand SharesCmd(TEXT("OTG.Shares"), TEXT("OTG.Shares <stop|again|takedown|remove> <course>: (testing) My shared courses' buttons"), FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A) {
		if (!TheLibrary || A.Num() < 2) return;
		const TArray<UOTGCourseLibrary::FShown> L = TheLibrary->Shares();
		const UOTGCourseLibrary::FShown* S = L.FindByPredicate([&](const UOTGCourseLibrary::FShown& X) { return X.CourseId == A[1]; });
		UE_LOG(LogOTGLibrary, Display, TEXT("Shared courses: test %s %s%s"), *A[0], *A[1], S ? TEXT("") : TEXT(": not there"));
		if (!S) return;
		const FString Key = S->Key;
		if (A[0] == TEXT("stop")) TheLibrary->Stop(Key);
		else if (A[0] == TEXT("again")) TheLibrary->TryAgain(Key);
		else if (A[0] == TEXT("takedown")) TheLibrary->TakeDown(Key);
		else if (A[0] == TEXT("remove")) TheLibrary->Remove(Key);
	}));
}
void OTGShareTestSet(UOTGCourseLibrary* L) { TheLibrary = L; }
#endif
