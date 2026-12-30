// See OTGModPack.h.

#include "App/OTGModPack.h"

#include "App/OTGCourseFile.h"
#include "App/OTGMods.h"
#include "Glb/OTGGlbModel.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "HAL/FileManager.h"
#include "Misc/Compression.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGModPack, Log, All);

namespace
{
	constexpr int32 PackPicture = 8192;            // (a picture's side: past it the game leaves it out anyway)
	constexpr int64 PackGlbJson = 32ll << 20;      // (the part of a .glb that says what's in it)

	bool IsHash(const FString& S)
	{
		if (S.Len() != 40) return false;
		for (TCHAR C : S) if (!((C >= TEXT('0') && C <= TEXT('9')) || (C >= TEXT('A') && C <= TEXT('F')))) return false;
		return true;
	}

	bool IsPicture(const FString& Ext) { return Ext == TEXT("png") || Ext == TEXT("jpg") || Ext == TEXT("jpeg"); }

	// (text that nests deeper than any real one: it would run the reader out of stack)
	bool NestsTooDeep(const uint8* B, int64 N, int32 Most)
	{
		int32 Depth = 0;
		bool bText = false;
		for (int64 i = 0; i < N; i++)
		{
			const uint8 C = B[i];
			if (bText) { if (C == '\\') i++; else if (C == '"') bText = false; }
			else if (C == '"') bText = true;
			else if (C == '{' || C == '[') { if (++Depth > Most) return true; }
			else if (C == '}' || C == ']') Depth--;
		}
		return false;
	}

	// A picture's size by its own first bytes, nothing unpacked. False: not a PNG or JPEG
	bool PictureSize(const TArray<uint8>& B, int64& W, int64& H)
	{
		auto Two = [&](int64 At) { return int64(B[At]) << 8 | B[At + 1]; };
		static const uint8 Png[] = { 0x89, 'P', 'N', 'G', 13, 10, 26, 10 };
		if (B.Num() >= 24 && FMemory::Memcmp(B.GetData(), Png, 8) == 0 && FMemory::Memcmp(B.GetData() + 12, "IHDR", 4) == 0)
		{
			W = Two(16) << 16 | Two(18);
			H = Two(20) << 16 | Two(22);
			return true;
		}
		if (B.Num() < 4 || B[0] != 0xFF || B[1] != 0xD8) return false;
		for (int64 At = 2; At + 9 < B.Num();)
		{
			if (B[At] != 0xFF) return false;
			const uint8 Mark = B[At + 1];
			if (Mark == 0xFF) { At++; continue; }
			if (Mark >= 0xC0 && Mark <= 0xCF && Mark != 0xC4 && Mark != 0xC8 && Mark != 0xCC) { H = Two(At + 5); W = Two(At + 7); return true; }
			if (Mark == 0xDA || Mark == 0xD9) return false;
			At += Mark == 0x01 || (Mark >= 0xD0 && Mark <= 0xD7) ? 2 : 2 + Two(At + 2);
		}
		return false;
	}

	void TypesIn(const TSharedPtr<FJsonValue>& V, TSet<FString>& Out)
	{
		if (!V.IsValid()) return;
		if (V->Type == EJson::String)
		{
			// (tall grass is known by "fab_mod:..." too: GrassOf's name is what's in it)
			const FString S = V->AsString();
			if (const int32 At = S.Find(TEXT("mod:"), ESearchCase::CaseSensitive); At == 0 || (At == 4 && S.StartsWith(TEXT("fab_")))) Out.Add(S.RightChop(At));
		}
		else if (V->Type == EJson::Array) for (const TSharedPtr<FJsonValue>& X : V->AsArray()) TypesIn(X, Out);
		else if (V->Type == EJson::Object) for (const auto& X : V->AsObject()->Values) TypesIn(X.Value, Out);
	}

	FString Under(const FString& Root, const FString& Path) { return FPaths::Combine(Root, Path); }

	// (read again each time: otg::sync::HashFile goes by a file's time, and one just written over can have the same)
	FString HashNow(const FString& File)
	{
		TUniquePtr<FArchive> In(IFileManager::Get().CreateFileReader(*File, FILEREAD_Silent));
		if (!In) return FString();
		FSHA1 Sha;
		TArray<uint8> B;
		B.SetNumUninitialized(1 << 20);
		for (int64 Left = In->TotalSize(); Left > 0;)
		{
			const int32 N = int32(FMath::Min<int64>(Left, B.Num()));
			In->Serialize(B.GetData(), N);
			if (In->IsError()) return FString();
			Sha.Update(B.GetData(), N);
			Left -= N;
		}
		Sha.Final();
		uint8 D[FSHA1::DigestSize];
		Sha.GetHash(D);
		return BytesToHex(D, FSHA1::DigestSize);
	}
	bool SameHere(const FString& File, const otg::sync::FFile& F)
	{
		return IFileManager::Get().FileSize(*File) == F.Size && HashNow(File) == F.Hash;
	}
}

// ------------------------------------------------------------------ what may travel

bool otg::modpack::NameOk(const FString& Name)
{
	if (Name.IsEmpty() || Name.Len() > 100) return false;
	for (TCHAR C : Name)
	{
		if (C < 32 || C == 127 || FCString::Strchr(TEXT("<>:\"/\\|?*"), C)) return false;
		// (marks that don't show, or turn the text round, so a name reads as another)
		if ((C >= 0x80 && C < 0xA0) || (C >= 0x200B && C <= 0x200F) || (C >= 0x2028 && C <= 0x202E) || (C >= 0x2060 && C <= 0x206F) || C == 0xFEFF || C >= 0xFFF0) return false;
	}
	if (Name[0] == TEXT(' ') || Name[0] == TEXT('.') || Name[Name.Len() - 1] == TEXT(' ') || Name[Name.Len() - 1] == TEXT('.')) return false;
	// (devices to Windows, whatever comes after a dot)
	FString Base = Name.ToUpper();
	int32 Dot = INDEX_NONE;
	if (Base.FindChar(TEXT('.'), Dot)) Base.LeftInline(Dot);
	Base.TrimEndInline();
	for (const TCHAR* D : { TEXT("CON"), TEXT("PRN"), TEXT("AUX"), TEXT("NUL"), TEXT("CONIN$"), TEXT("CONOUT$") }) if (Base == D) return false;
	return !(Base.Len() == 4 && (Base.StartsWith(TEXT("COM")) || Base.StartsWith(TEXT("LPT"))) && FCString::Strchr(TEXT("0123456789\u00B9\u00B2\u00B3"), Base[3]));
}

bool otg::modpack::PathOk(const FString& Path, int64 Size)
{
	TArray<FString> P;
	if (Size <= 0 || Path.Len() > 240 || Path.Contains(TEXT("\\"))) return false;
	Path.ParseIntoArray(P, TEXT("/"), false);
	for (const FString& N : P) if (!NameOk(N)) return false;
	if (P.Num() < 2 || P.Num() > 4) return false;
	const FString& Name = P.Last();
	const FString Ext = FPaths::GetExtension(Name).ToLower(), Key = FPaths::GetBaseFilename(Name).ToLower();
	if (P.Num() == 2)
	{
		if (Name == TEXT("mod.json")) return Size <= MostAbout;
		return IsPicture(Ext) && otg::mods::IsPart(Key) && Size <= MostPicture;
	}
	if (Ext != TEXT("glb") || Size > MostModel) return false;
	const FString& Dir = P[1];
	// (trees and grass can be in a folder of several)
	if (Dir == TEXT("trees") || Dir == TEXT("grass")) return true;
	return P.Num() == 3 && (Dir == TEXT("buildings") || Dir == TEXT("objects") || Dir == TEXT("turf"));
}

FString otg::modpack::ModOf(const FString& Path)
{
	int32 At = INDEX_NONE;
	return Path.FindChar(TEXT('/'), At) ? Path.Left(At) : FString();
}

int64 otg::modpack::BytesOf(const TArray<FFile>& Files)
{
	int64 N = 0;
	for (const FFile& F : Files) N += F.Size;
	return N;
}

bool otg::modpack::ListOk(const TArray<FFile>& Files, FString& Why)
{
	if (Files.Num() > MostFiles) { Why = TEXT("there are too many files in them"); return false; }
	TSet<FString> Seen, Mods;
	int64 Bytes = 0;
	for (const FFile& F : Files)
	{
		if (!PathOk(F.Path, F.Size) || !IsHash(F.Hash)) { Why = TEXT("there's a file in them that isn't part of a mod"); return false; }
		bool bTwice = false;
		Seen.Add(F.Path.ToLower(), &bTwice);
		if (bTwice) { Why = TEXT("a file is in them twice"); return false; }
		Mods.Add(ModOf(F.Path).ToLower());
		Bytes += F.Size;   // (each is MostModel at most, and there are few: it can't overflow)
	}
	if (Mods.Num() > MostMods) { Why = TEXT("there are too many of them"); return false; }
	if (Bytes > MostBytes) { Why = FString::Printf(TEXT("they're %lld MB, and %lld MB is the most"), Bytes >> 20, MostBytes >> 20); return false; }
	return true;
}

TArray<TSharedPtr<FJsonValue>> otg::modpack::ToJson(const TArray<FFile>& Files)
{
	TArray<TSharedPtr<FJsonValue>> L;
	for (const FFile& F : Files)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetStringField(TEXT("p"), F.Path);
		O->SetNumberField(TEXT("s"), double(F.Size));
		O->SetStringField(TEXT("h"), F.Hash);
		L.Add(MakeShared<FJsonValueObject>(O));
	}
	return L;
}

bool otg::modpack::FromJson(const TArray<TSharedPtr<FJsonValue>>& In, TArray<FFile>& Out, FString& Why)
{
	Out.Reset();
	if (In.Num() > MostFiles) { Why = TEXT("there are too many files in them"); return false; }
	for (const TSharedPtr<FJsonValue>& V : In)
	{
		const TSharedPtr<FJsonObject>* O = nullptr;
		FFile F;
		double Size = 0;
		if (!V.IsValid() || !V->TryGetObject(O) || !(*O)->TryGetStringField(TEXT("p"), F.Path) || !(*O)->TryGetNumberField(TEXT("s"), Size) || !(*O)->TryGetStringField(TEXT("h"), F.Hash)
			|| !(Size >= 1 && Size <= double(MostModel)))
		{
			Why = TEXT("the list of them can't be read");
			Out.Reset();
			return false;
		}
		F.Size = int64(Size);
		Out.Add(F);
	}
	if (ListOk(Out, Why)) return true;
	Out.Reset();
	return false;
}

FString otg::modpack::Problem(const FString& Path, const FString& File)
{
	const int64 Size = IFileManager::Get().FileSize(*File);
	if (!PathOk(Path, Size)) return TEXT("it isn't part of a mod");
	const FString Ext = FPaths::GetExtension(Path).ToLower();
	if (Ext == TEXT("glb"))
	{
		// (its words, before anything reads them: 12 bytes of header, then their length and what they are)
		TArray<uint8> Json;
		{
			TUniquePtr<FArchive> In(IFileManager::Get().CreateFileReader(*File, FILEREAD_Silent));
			uint8 Head[20] = {};
			if (!In || Size < 28) return TEXT("the file can't be read");
			In->Serialize(Head, 20);
			uint32 Len = 0, Kind = 0;
			FMemory::Memcpy(&Len, Head + 12, 4);
			FMemory::Memcpy(&Kind, Head + 16, 4);
			if (FMemory::Memcmp(Head, "glTF", 4) != 0 || Kind != 0x4E4F534Au) return TEXT("it isn't a .glb model");
			if (int64(Len) > FMath::Min(PackGlbJson, Size - 20)) return TEXT("the file is damaged");
			Json.SetNumUninitialized(int32(Len));
			In->Serialize(Json.GetData(), Len);
			if (In->IsError()) return TEXT("the file can't be read");
		}
		if (NestsTooDeep(Json.GetData(), Json.Num(), 64)) return TEXT("the file is damaged");
		FGlbModel G;
		FString Why;
		return ReadGlbModel(File, G, Why, true) ? FString() : Why.IsEmpty() ? FString(TEXT("it can't be read")) : Why;
	}
	TArray<uint8> B;
	if (!FFileHelper::LoadFileToArray(B, *File, FILEREAD_Silent)) return TEXT("the file can't be read");
	if (Ext == TEXT("json"))
	{
		if (NestsTooDeep(B.GetData(), B.Num(), 32)) return TEXT("it isn't a mod's description");
		FString Text;
		TSharedPtr<FJsonObject> O;
		FFileHelper::BufferToString(Text, B.GetData(), B.Num());
		return FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), O) && O.IsValid() ? FString() : FString(TEXT("it isn't a mod's description"));
	}
	int64 W = 0, H = 0;
	if (!PictureSize(B, W, H)) return TEXT("it isn't a PNG or JPEG picture");
	return W < 1 || H < 1 || W > PackPicture || H > PackPicture ? FString::Printf(TEXT("it's %lld x %lld: %d a side at most"), W, H, PackPicture) : FString();
}

// ------------------------------------------------------------------ gathering

namespace
{
	// (a file in a mod by its path in lists: the mod's folder and where it is in it, whichever folder inside it's in here)
	otg::modpack::FOffer OfferOf(const otg::mods::FMod& M, const FString& File, TArray<FString> Types = {})
	{
		return { M.Id / File.RightChop(M.Dir.Len() + 1), File, MoveTemp(Types) };
	}
	void AddAbout(const otg::mods::FMod& M, TArray<otg::modpack::FOffer>& Out)
	{
		// (Types "?": only with something else of its mod's: Pack)
		if (const FString F = FPaths::Combine(M.Dir, TEXT("mod.json")); FPaths::FileExists(F)) Out.Add(OfferOf(M, F, { TEXT("?") }));
	}
}

TArray<otg::modpack::FOffer> otg::modpack::OffersForRound()
{
	TArray<FOffer> Out;
	for (const otg::mods::FMod& M : otg::mods::All())
	{
		if (!otg::mods::On(M.Id)) continue;
		// (two with the same picture: the one in use here)
		for (const auto& F : M.Files) if (otg::mods::Has(F.Key) == &M) Out.Add(OfferOf(M, F.Value));
		for (const otg::mods::FThing& T : M.Things)
		{
			if (!T.Problem.IsEmpty()) continue;
			if (!T.bTurf) Out.Add(OfferOf(M, T.File, { T.Type, T.IsPlant() ? T.Tree : T.Type }));
			else if (otg::mods::Turf(FPaths::GetCleanFilename(T.Type)) == &T) Out.Add(OfferOf(M, T.File));
		}
		AddAbout(M, Out);
	}
	// (a course that came from a host once, or from the library: its models that aren't this player's, passed on. The
	// library's pictures and blades too, which are the ones in use on it)
	for (const otg::mods::FMod& M : otg::mods::Received())
	{
		for (const auto& F : M.Files) if (otg::mods::Has(F.Key) == &M) Out.Add(OfferOf(M, F.Value));
		for (const otg::mods::FThing& T : M.Things) if (T.bTurf && T.Problem.IsEmpty() && otg::mods::Turf(FPaths::GetCleanFilename(T.Type)) == &T) Out.Add(OfferOf(M, T.File));
		for (const otg::mods::FThing& T : M.Things)
			if (T.Problem.IsEmpty() && !T.bTurf && (T.IsPlant() ? otg::mods::TreesOf(T.Tree).Contains(&T) || otg::mods::GrassOf(T.Tree).Contains(&T) : otg::mods::Thing(T.Type) == &T)) Out.Add(OfferOf(M, T.File, { T.Type, T.IsPlant() ? T.Tree : T.Type }));
		AddAbout(M, Out);
	}
	return Out;
}

TArray<otg::modpack::FOffer> otg::modpack::OffersIn(const otg::mods::FMod& M)
{
	TArray<FOffer> Out;
	for (const auto& F : M.Files) Out.Add(OfferOf(M, F.Value));
	for (const otg::mods::FThing& T : M.Things)
		if (T.Problem.IsEmpty()) Out.Add(T.bTurf ? OfferOf(M, T.File) : OfferOf(M, T.File, { T.Type, T.IsPlant() ? T.Tree : T.Type }));
	AddAbout(M, Out);
	return Out;
}

TSet<FString> otg::modpack::TypesOn(const FString& CourseDir)
{
	TSet<FString> Out;
	for (const TCHAR* F : otg::coursefile::DesignFiles())
	{
		const FString Path = FPaths::Combine(CourseDir, F);
		if (!FPaths::FileExists(Path)) continue;
		if (const TSharedPtr<FJsonObject> J = otg::coursefile::Read(Path)) TypesIn(MakeShared<FJsonValueObject>(J), Out);
	}
	return Out;
}

otg::modpack::FPacked otg::modpack::Pack(const TArray<FOffer>& Offers, const TSet<FString>& Types)
{
	FPacked Out;
	TSet<FString> Used, Seen;
	int64 Bytes = 0;
	auto Add = [&](const FOffer& O) {
		FFile F;
		F.Path = O.Path;
		F.Size = IFileManager::Get().FileSize(*O.File);
		const FString Mod = ModOf(O.Path).ToLower();
		if (Seen.Contains(F.Path.ToLower())) return;
		if (!PathOk(F.Path, F.Size) || Out.Files.Num() >= MostFiles || Bytes + F.Size > MostBytes || (!Used.Contains(Mod) && Used.Num() >= MostMods))
		{
			UE_LOG(LogOTGModPack, Warning, TEXT("%s can't be sent: its name, its size (%lld bytes) or all of them together"), *O.Path, F.Size);
			Out.LeftOut++;
			return;
		}
		F.Hash = otg::sync::HashFile(O.File);
		if (F.Hash.IsEmpty()) { Out.LeftOut++; return; }
		Used.Add(Mod);
		Seen.Add(F.Path.ToLower());
		Bytes += F.Size;
		Out.Files.Add(F);
		Out.From.Add(O.File);
	};
	auto IsAbout = [](const FOffer& O) { return O.Types.Num() == 1 && O.Types[0] == TEXT("?"); };
	// (the small things first, so a huge model doesn't take their place; and the descriptions last, but they always fit:
	// a mod's is only words)
	for (const FOffer& O : Offers) if (!O.Types.Num()) Add(O);
	for (const FOffer& O : Offers) if (O.Types.Num() && !IsAbout(O) && O.Types.ContainsByPredicate([&](const FString& T) { return Types.Contains(T); })) Add(O);
	for (const FOffer& O : Offers) if (IsAbout(O) && Used.Contains(ModOf(O.Path).ToLower())) Add(O);
	return Out;
}

// ------------------------------------------------------------------ getting a folder to match

TArray<otg::modpack::FOwn> otg::modpack::Owns()
{
	TArray<FOwn> Out;
	for (const otg::mods::FMod& M : otg::mods::All()) Out.Add({ M.Id, M.Dir, otg::mods::On(M.Id) });
	return Out;
}

otg::modpack::FPlan otg::modpack::MakePlan(const FString& To, const TArray<FFile>& Want, const TArray<FOwn>& Own, const TArray<FString>& Look)
{
	FPlan P;
	// (a mod the player has just the same, and on. One with pictures or mown blades goes in the host's folder all
	// the same: another of the player's own mods could come before it)
	TMap<FString, TArray<int32>> ByMod;
	for (int32 i = 0; i < Want.Num(); i++) ByMod.FindOrAdd(ModOf(Want[i].Path)).Add(i);
	for (const auto& M : ByMod)
	{
		const FOwn* Mine = Own.FindByPredicate([&](const FOwn& X) { return X.Id.Equals(M.Key, ESearchCase::CaseSensitive) && X.bOn; });
		if (!Mine) continue;
		bool bSame = true, bAbout = false;
		for (int32 i : M.Value)
		{
			const FString In = Want[i].Path.RightChop(M.Key.Len() + 1);
			const bool bIsAbout = In == TEXT("mod.json");
			bAbout |= bIsAbout;
			bSame &= (bIsAbout || (In.Contains(TEXT("/")) && !In.StartsWith(TEXT("turf/")))) && SameHere(Under(Mine->Dir, In), Want[i]);
			if (!bSame) break;
		}
		if (bSame && bAbout == FPaths::FileExists(Under(Mine->Dir, TEXT("mod.json")))) P.Own.Add(M.Key);
	}
	// (the files already here, by size: where to look for one with the same contents)
	TMultiMap<int64, FString> BySize;
	bool bLooked = false;
	auto Find = [&](const FFile& F) {
		if (!bLooked)
		{
			bLooked = true;
			int32 N = 0;
			for (const FString& D : Look)
				IFileManager::Get().IterateDirectoryStatRecursively(*D, [&](const TCHAR* Name, const FFileStatData& S) {
					const FString Ext = FPaths::GetExtension(Name).ToLower();
					if (!S.bIsDirectory && (Ext == TEXT("glb") || Ext == TEXT("json") || IsPicture(Ext))) { BySize.Add(S.FileSize, Name); N++; }
					return N < 20000;
				});
		}
		TArray<FString> Same;
		BySize.MultiFind(F.Size, Same);
		for (const FString& S : Same) if (otg::sync::HashFile(S) == F.Hash) return S;
		return FString();
	};
	for (int32 i = 0; i < Want.Num(); i++)
	{
		const FFile& F = Want[i];
		if (P.Own.Contains(ModOf(F.Path))) continue;
		if (SameHere(Under(To, F.Path), F)) { P.Kept++; continue; }
		if (const FString Here = Find(F); !Here.IsEmpty()) P.Copies.Emplace(Here, i);
		else { P.Download.Add(i); P.Bytes += F.Size; }
	}
	return P;
}

bool otg::modpack::Place(const FString& To, const TArray<FFile>& Want, const FPlan& Plan, const FString& Staging, TArray<FString>& Bad)
{
	IFileManager& FM = IFileManager::Get();
	TSet<FString> Good;
	for (const FFile& F : Want) if (!Plan.Own.Contains(ModOf(F.Path))) Good.Add(F.Path.ToLower());
	auto Refuse = [&](const FFile& F, const FString& Why) {
		UE_LOG(LogOTGModPack, Warning, TEXT("%s left out: %s"), *F.Path, *Why);
		Bad.Add(F.Path + TEXT(": ") + Why);
		Good.Remove(F.Path.ToLower());
	};
	auto Put = [&](const FFile& F, const FString& From, bool bMove) {
		// (looked at where it is, before it's anywhere the game would open it)
		if (const FString Why = SameHere(From, F) ? Problem(F.Path, From) : FString(TEXT("it came through damaged")); !Why.IsEmpty()) { Refuse(F, Why); return true; }
		const FString Path = Under(To, F.Path), Part = Path + TEXT(".otgpart");
		FM.MakeDirectory(*FPaths::GetPath(Path), true);
		if ((bMove ? FM.Move(*Path, *From, true, true) : FM.Copy(*Part, *From, true, true) == COPY_OK && FM.Move(*Path, *Part, true, true))) return true;
		FM.Delete(*Part, false, true, true);
		return false;
	};
	// (what isn't in the list first: a file could be in the way of a folder)
	TArray<FString> There;
	FM.FindFilesRecursive(There, *To, TEXT("*"), true, false);
	for (const FString& T : There)
	{
		FString Rel = T.Replace(TEXT("\\"), TEXT("/"));
		const FString Root = To.Replace(TEXT("\\"), TEXT("/")) + TEXT("/");
		if (Rel.RemoveFromStart(Root) && !Good.Contains(Rel.ToLower())) FM.Delete(*T, false, true, true);
	}
	bool bOk = true;
	for (const TPair<FString, int32>& C : Plan.Copies) bOk &= Put(Want[C.Value], C.Key, false);
	for (int32 i : Plan.Download) bOk &= Put(Want[i], Under(Staging, Want[i].Path), true);
	// (nothing left of a mod but its description, or of the folder)
	TArray<FString> Mods;
	FM.FindFiles(Mods, *FPaths::Combine(To, TEXT("*")), false, true);
	for (const FString& M : Mods)
	{
		TArray<FString> In;
		FM.FindFilesRecursive(In, *FPaths::Combine(To, M), TEXT("*"), true, false);
		if (!In.ContainsByPredicate([](const FString& F) { return FPaths::GetCleanFilename(F) != TEXT("mod.json"); })) FM.DeleteDirectory(*FPaths::Combine(To, M), false, true);
	}
	Mods.Reset();
	FM.FindFiles(Mods, *FPaths::Combine(To, TEXT("*")), true, true);
	if (!Mods.Num()) FM.DeleteDirectory(*To, false, false);
	return bOk;
}

// ------------------------------------------------------------------ a zip to send to someone

bool otg::modpack::Zip(const TArray<FOwn>& Mods, const FString& To, FString& Why)
{
	// (nothing packed smaller: pictures and most models' pictures are already)
	IFileManager& FM = IFileManager::Get();
	const FString Part = To + TEXT(".otgpart");
	FM.MakeDirectory(*FPaths::GetPath(To), true);
	TUniquePtr<FArchive> Out(FM.CreateFileWriter(*Part, FILEWRITE_Silent));
	if (!Out) { Why = TEXT("Couldn't write the zip."); return false; }
	auto Fail = [&](const FString& S) { Out.Reset(); FM.Delete(*Part, false, true, true); Why = S; return false; };
	auto Two = [](TArray<uint8>& B, uint32 V) { B.Add(uint8(V)); B.Add(uint8(V >> 8)); };
	auto Four = [&](TArray<uint8>& B, uint32 V) { Two(B, V); Two(B, V >> 16); };
	TArray<uint8> Index;
	int32 Count = 0;
	for (const FOwn& M : Mods)
	{
		TArray<FString> Files;
		FM.FindFilesRecursive(Files, *M.Dir, TEXT("*"), true, false);
		Files.Sort();
		for (const FString& F : Files)
		{
			// (Windows' own)
			const FString Leaf = FPaths::GetCleanFilename(F);
			if (Leaf.Equals(TEXT("Thumbs.db"), ESearchCase::IgnoreCase) || Leaf.Equals(TEXT("desktop.ini"), ESearchCase::IgnoreCase)) continue;
			FString Rel = F;
			FPaths::MakePathRelativeTo(Rel, *(M.Dir / TEXT("")));
			const FTCHARToUTF8 Name(*(M.Id / Rel).Replace(TEXT("\\"), TEXT("/")));
			TArray64<uint8> B;
			const int64 At = Out->Tell(), Size = FM.FileSize(*F);
			// (what an ordinary zip can hold)
			if (Size > MAX_int32 || At + Size + Index.Num() > 4000000000ll || Count >= 65000) return Fail(TEXT("These mods are too big for one zip. Pick one at a time."));
			if (!FFileHelper::LoadFileToArray(B, *F, FILEREAD_Silent)) return Fail(FString::Printf(TEXT("Couldn't read %s (open in another program?)."), *Leaf));
			const uint32 Crc = FCrc::MemCrc32(B.GetData(), int32(B.Num()));
			const FDateTime T = FM.GetTimeStamp(*F);
			// (version, names in UTF-8, stored, when, its check and size, and its name: the same in the index)
			TArray<uint8> Same;
			Two(Same, 20); Two(Same, 1 << 11); Two(Same, 0);
			Two(Same, uint32(T.GetHour() << 11 | T.GetMinute() << 5 | T.GetSecond() / 2));
			Two(Same, uint32(FMath::Clamp(T.GetYear() - 1980, 0, 127) << 9 | T.GetMonth() << 5 | T.GetDay()));
			Four(Same, Crc); Four(Same, uint32(B.Num())); Four(Same, uint32(B.Num()));
			Two(Same, uint32(Name.Length())); Two(Same, 0);
			TArray<uint8> Head;
			Four(Head, 0x04034b50);
			Head.Append(Same);
			Head.Append(reinterpret_cast<const uint8*>(Name.Get()), Name.Length());
			Out->Serialize(Head.GetData(), Head.Num());
			Out->Serialize(B.GetData(), B.Num());
			Four(Index, 0x02014b50); Two(Index, 20);
			Index.Append(Same);
			Two(Index, 0); Two(Index, 0); Two(Index, 0); Four(Index, 0); Four(Index, uint32(At));
			Index.Append(reinterpret_cast<const uint8*>(Name.Get()), Name.Length());
			Count++;
		}
	}
	if (!Count) return Fail(TEXT("There's nothing in them to save."));
	const uint32 IndexAt = uint32(Out->Tell()), IndexSize = uint32(Index.Num());
	Four(Index, 0x06054b50); Two(Index, 0); Two(Index, 0); Two(Index, Count); Two(Index, Count); Four(Index, IndexSize); Four(Index, IndexAt); Two(Index, 0);
	Out->Serialize(Index.GetData(), Index.Num());
	if (!Out->Close() || Out->IsError()) return Fail(TEXT("Couldn't write the zip: is the disk full?"));
	Out.Reset();
	if (FM.Move(*To, *Part, true, true)) return true;
	return Fail(TEXT("Couldn't replace the last zip (open in another program?)."));
}

// ------------------------------------------------------------------ a zip from someone

bool otg::modpack::LookInZip(const FString& File, TArray<FZipFile>& In, int32& Skipped, FString& Why)
{
	In.Reset();
	Skipped = 0;
	Why = TEXT("That zip can't be read. It may not have downloaded completely.");
	TUniquePtr<FArchive> F(IFileManager::Get().CreateFileReader(*File, FILEREAD_Silent));
	const int64 All = F ? F->TotalSize() : 0;
	if (All < 22) return false;
	auto Two = [](const TArray<uint8>& B, int64 At) { return uint32(B[At]) | uint32(B[At + 1]) << 8; };
	auto Four = [&](const TArray<uint8>& B, int64 At) { return Two(B, At) | Two(B, At + 2) << 16; };
	// (the end says where its index is; a comment can come after)
	TArray<uint8> End, Index;
	End.SetNumZeroed(int32(FMath::Min<int64>(All, 22 + 65535)));
	F->Seek(All - End.Num());
	F->Serialize(End.GetData(), End.Num());
	int32 E = End.Num() - 22;
	while (E >= 0 && Four(End, E) != 0x06054b50) E--;
	if (E < 0 || F->IsError()) return false;
	const int64 IndexSize = Four(End, E + 12), IndexAt = Four(End, E + 16);
	if (IndexSize > (8 << 20) || IndexAt + IndexSize > All) return false;
	Index.SetNumZeroed(int32(IndexSize));
	F->Seek(IndexAt);
	F->Serialize(Index.GetData(), IndexSize);
	if (F->IsError()) return false;
	FString Own = FPaths::GetBaseFilename(File);
	Own.RemoveFromEnd(TEXT(" (mod)"));
	if (!NameOk(Own)) Own = TEXT("Shared mod");
	TArray<FFile> List;
	for (int64 At = 0; At + 46 <= IndexSize && Four(Index, At) == 0x02014b50;)
	{
		const uint32 Flags = Two(Index, At + 8), Method = Two(Index, At + 10), Len = Two(Index, At + 28);
		if (At + 46 + Len > IndexSize) return false;
		const FUTF8ToTCHAR Text(reinterpret_cast<const ANSICHAR*>(Index.GetData() + At + 46), Len);
		FString Path(Text.Length(), Text.Get());
		FZipFile Z;
		Z.Crc = Four(Index, At + 16);
		Z.Packed = Four(Index, At + 20);
		Z.Size = Four(Index, At + 24);
		Z.At = Four(Index, At + 42);
		Z.bPacked = Method == 8;
		At += 46 + Len + Two(Index, At + 30) + Two(Index, At + 32);
		Path.ReplaceInline(TEXT("\\"), TEXT("/"));
		if (Path.EndsWith(TEXT("/"))) continue;   // (a folder)
		TArray<FString> P;
		Path.ParseIntoArray(P, TEXT("/"), false);
		bool bNames = true;
		for (const FString& N : P) bNames &= NameOk(N);
		// (as it is, the mod in no folder, or in one more)
		if (!PathOk(Path, Z.Size))
		{
			if (PathOk(Own / Path, Z.Size)) Path = Own / Path;
			else if (P.Num() > 2) { P.RemoveAt(0); Path = FString::Join(P, TEXT("/")); }
		}
		if (!bNames || !PathOk(Path, Z.Size)) { Skipped++; continue; }
		if (Flags & 1) { Why = TEXT("That zip has a password. Ask for one without."); return false; }
		if ((Method != 0 && Method != 8) || (Method == 0 && Z.Packed != Z.Size) || Z.At + 30 + Z.Packed > IndexAt) return false;
		Z.Path = Path;
		In.Add(Z);
		FFile L;
		L.Path = Path;
		L.Size = Z.Size;
		L.Hash = TEXT("0000000000000000000000000000000000000000");   // (not known yet: only the names and sizes are looked at)
		List.Add(L);
		if (In.Num() > MostFiles) break;
	}
	if (!In.ContainsByPredicate([](const FZipFile& Z) { return FPaths::GetCleanFilename(Z.Path) != TEXT("mod.json"); })) { In.Reset(); Why = TEXT("There are no mods in that zip."); return false; }
	FString Bad;
	if (!ListOk(List, Bad)) { In.Reset(); Why = FString::Printf(TEXT("The mods in that zip can't be used: %s."), *Bad); return false; }
	Why.Reset();
	return true;
}

otg::modpack::FOpened otg::modpack::OpenZip(const FString& File, const FString& ModsFolder, const TArray<FOwn>& Own, EClash How)
{
	FOpened Out;
	IFileManager& FM = IFileManager::Get();
	TArray<FZipFile> In;
	int32 Skipped = 0;
	if (!LookInZip(File, In, Skipped, Out.Why)) return Out;
	// (beside the mods folder till it's looked over)
	const FString Part = ModsFolder + TEXT(" opening");
	FM.DeleteDirectory(*Part, false, true);
	TUniquePtr<FArchive> F(FM.CreateFileReader(*File, FILEREAD_Silent));
	TMap<FString, TArray<FFile>> Mods;
	for (const FZipFile& Z : In)
	{
		auto Refuse = [&](const FString& Why) { UE_LOG(LogOTGModPack, Warning, TEXT("%s left out: %s"), *Z.Path, *Why); Out.LeftOut.Add(Z.Path + TEXT(": ") + Why); };
		TArray<uint8> Head, Raw, B;
		Head.SetNumZeroed(30);
		if (F) { F->Seek(Z.At); F->Serialize(Head.GetData(), 30); }
		const int64 At = Z.At + 30 + (Head[26] | Head[27] << 8) + (Head[28] | Head[29] << 8);
		if (!F || F->IsError() || At + Z.Packed > F->TotalSize()) { Refuse(TEXT("it's damaged")); break; }
		Raw.SetNumUninitialized(int32(Z.Packed));
		F->Seek(At);
		F->Serialize(Raw.GetData(), Raw.Num());
		if (Z.bPacked)
		{
			// (never more than it said, and that's no more than a mod's file may be)
			B.SetNumZeroed(int32(Z.Size));
			if (!FCompression::UncompressMemory(NAME_Zlib, B.GetData(), B.Num(), Raw.GetData(), Raw.Num(), COMPRESS_NoFlags, -15)) { Refuse(TEXT("it's damaged")); continue; }
		}
		else B = MoveTemp(Raw);
		if (F->IsError() || FCrc::MemCrc32(B.GetData(), B.Num()) != Z.Crc) { Refuse(TEXT("it's damaged")); continue; }
		const FString To = Under(Part, Z.Path);
		if (!FFileHelper::SaveArrayToFile(B, *To)) { FM.DeleteDirectory(*Part, false, true); Out.Why = TEXT("Couldn't write the mods: is the disk full?"); return Out; }
		if (const FString Why = Problem(Z.Path, To); !Why.IsEmpty()) { FM.Delete(*To, false, true, true); Refuse(Why); continue; }
		FFile L;
		L.Path = Z.Path;
		L.Size = Z.Size;
		L.Hash = HashNow(To);
		Mods.FindOrAdd(ModOf(Z.Path)).Add(L);
	}
	F.Reset();
	auto There = [&](const FString& Id) { return FM.DirectoryExists(*Under(ModsFolder, Id)); };
	TArray<FString> New;
	for (const auto& M : Mods)
	{
		if (!M.Value.ContainsByPredicate([](const FFile& X) { return FPaths::GetCleanFilename(X.Path) != TEXT("mod.json"); })) continue;
		const FOwn* Mine = Own.FindByPredicate([&](const FOwn& X) { return X.Id == M.Key; });
		bool bSame = Mine != nullptr;
		for (const FFile& X : M.Value) bSame = bSame && SameHere(Under(Mine->Dir, X.Path.RightChop(M.Key.Len() + 1)), X);
		if (bSame) { Out.Same.Add(M.Key); continue; }
		if (There(M.Key) && How == EClash::Ask) Out.Clash.Add(M.Key);
		New.Add(M.Key);
	}
	if (!Out.Clash.Num())
		for (const FString& Id : New)
		{
			FString To = Id;
			bool bOk = true;
			if (There(Id) && How == EClash::Replace) bOk = FM.Move(*Under(ModsFolder + TEXT(" replaced"), Id + FDateTime::Now().ToString(TEXT(" %Y-%m-%d %H%M%S"))), *Under(ModsFolder, Id), false, true);
			else for (int32 i = 2; There(To); i++) To = FString::Printf(TEXT("%s (%d)"), *Id, i);
			FM.MakeDirectory(*ModsFolder, true);
			if (bOk && FM.Move(*Under(ModsFolder, To), *Under(Part, Id), false, true)) Out.Added.Add(To);
			else { Out.Why = FString::Printf(TEXT("Couldn't put %s in your mods folder (open in another program?)."), *Id); break; }
		}
	if (!Out.Added.Num() && !Out.Same.Num() && !Out.Clash.Num() && Out.Why.IsEmpty()) Out.Why = TEXT("Nothing in that zip could be used.");
	FM.DeleteDirectory(*Part, false, true);
	return Out;
}

// ------------------------------------------------------------------ a file coming in pieces

bool otg::modpack::FIncoming::Open(const FString& InTo, const FFile& F, FString& Why)
{
	Drop();
	To = InTo;
	Hash = F.Hash;
	Size = F.Size;
	Got = 0;
	Sha.Reset();
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(To), true);
	Writer.Reset(IFileManager::Get().CreateFileWriter(*(To + TEXT(".otgpart")), FILEWRITE_Silent));
	if (!Writer) Why = FString::Printf(TEXT("couldn't write %s"), *FPaths::GetCleanFilename(To));
	return Writer.IsValid();
}

bool otg::modpack::FIncoming::Add(int64 Offset, const uint8* Data, int32 N, FString& Why)
{
	if (!Writer || Offset != Got || N < 0 || N > Size - Got) { Why = TEXT("part of a file went missing"); Drop(); return false; }
	if (!N) return true;
	Writer->Serialize(const_cast<uint8*>(Data), N);
	Sha.Update(Data, N);
	Got += N;
	if (!Writer->IsError()) return true;
	Why = TEXT("couldn't write the file: is the disk full?");
	Drop();
	return false;
}

bool otg::modpack::FIncoming::Finish(FString& Why)
{
	if (!Writer) return false;
	const bool bWritten = Writer->Close();
	Writer.Reset();
	Sha.Final();
	uint8 D[FSHA1::DigestSize];
	Sha.GetHash(D);
	const FString Part = To + TEXT(".otgpart");
	if (bWritten && Got == Size && BytesToHex(D, FSHA1::DigestSize) == Hash && IFileManager::Get().Move(*To, *Part, true, true)) return true;
	IFileManager::Get().Delete(*Part, false, true, true);
	Why = bWritten ? FString::Printf(TEXT("%s came through damaged"), *FPaths::GetCleanFilename(To)) : FString(TEXT("couldn't write the file: is the disk full?"));
	return false;
}

void otg::modpack::FIncoming::Drop()
{
	if (!Writer) return;
	Writer->Close();
	Writer.Reset();
	IFileManager::Get().Delete(*(To + TEXT(".otgpart")), false, true, true);
}

// ------------------------------------------------------------------ tests

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace
{
	// (a model of one triangle; Name makes two of them different)
	TArray<uint8> TestGlb(const FString& Name)
	{
		FString J = FString::Printf(TEXT("{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"mesh\":0,\"name\":\"%s\"}],\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0},\"indices\":1}]}],")
			TEXT("\"buffers\":[{\"byteLength\":44}],\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":36},{\"buffer\":0,\"byteOffset\":36,\"byteLength\":6}],")
			TEXT("\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\",\"min\":[0,0,0],\"max\":[1,1,0]},{\"bufferView\":1,\"componentType\":5123,\"count\":3,\"type\":\"SCALAR\"}]}"), *Name);
		while (J.Len() % 4) J += TEXT(" ");
		const FTCHARToUTF8 U(*J);
		TArray<uint8> B;
		auto Put = [&](uint32 V) { B.Append(reinterpret_cast<const uint8*>(&V), 4); };
		Put(0x46546C67); Put(2); Put(12 + 8 + U.Length() + 8 + 44);
		Put(U.Length()); Put(0x4E4F534A); B.Append(reinterpret_cast<const uint8*>(U.Get()), U.Length());
		Put(44); Put(0x004E4942);
		const float P[9] = { 0, 0, 0, 1, 0, 0, 0, 1, 0 };
		const uint16 I[4] = { 0, 1, 2, 0 };
		B.Append(reinterpret_cast<const uint8*>(P), 36);
		B.Append(reinterpret_cast<const uint8*>(I), 8);
		return B;
	}
	TArray<uint8> TestPng(uint8 High)
	{
		TArray<uint8> B = { 0x89, 'P', 'N', 'G', 13, 10, 26, 10, 0, 0, 0, 13, 'I', 'H', 'D', 'R', 0, High, 0, 4, 0, 0, 0, 4, 8, 2, 0, 0, 0 };
		return B;
	}
	TArray<uint8> TestText(const FString& S) { const FTCHARToUTF8 U(*S); return TArray<uint8>(reinterpret_cast<const uint8*>(U.Get()), U.Length()); }
	FString TestFolder(const TCHAR* Name)
	{
		const FString D = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectIntermediateDir(), TEXT("ModPackTest"), Name));
		IFileManager::Get().DeleteDirectory(*D, false, true);
		return D;
	}
	const FString GoodHash = TEXT("0123456789ABCDEF0123456789ABCDEF01234567");
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGModPackNamesTest, "OpenTeeGolf.Online.HostMods.Names", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOTGModPackNamesTest::RunTest(const FString&)
{
	using namespace otg::modpack;
	for (const TCHAR* P : { TEXT("My mod/mod.json"), TEXT("My mod/objects/bench.glb"), TEXT("M/buildings/Club house.GLB"), TEXT("M/trees/oak.glb"), TEXT("M/trees/oak/one.glb"), TEXT("M/grass/fescue/a.glb"),
		TEXT("M/turf/fairway.glb"), TEXT("M/ball.png"), TEXT("M/fairway_normal.jpg"), TEXT("Caf\u00E9/objects/b\u00E4nk.glb") })
		TestTrue(FString(TEXT("may travel: ")) + P, PathOk(P, 100));
	for (const TCHAR* P : { TEXT(""), TEXT("mod.json"), TEXT("../mod.json"), TEXT("M/../objects/x.glb"), TEXT("M/objects/../../x.glb"), TEXT("M/objects/..\\x.glb"), TEXT("/M/ball.png"), TEXT("C:/M/ball.png"), TEXT("C:/ball.png"), TEXT("//pc/ball.png"),
		TEXT("M//ball.png"), TEXT("M/objects/x.exe"), TEXT("M/objects/x.glb.exe"), TEXT("M/objects/x.dll"), TEXT("M/objects/x.glb:s"), TEXT("M/objects/con.glb"), TEXT("NUL/ball.png"), TEXT("M/objects/COM1.x.glb"), TEXT("M/objects/.glb"),
		TEXT("M./ball.png"), TEXT("M /ball.png"), TEXT(" M/ball.png"), TEXT("M/readme.txt"), TEXT("M/other.png"), TEXT("M/objects/x.png"), TEXT("M/objects/deep/x.glb"), TEXT("M/scripts/x.glb"), TEXT("M/trees/a/b/c.glb"),
		TEXT("M/objects/a\u202Eblg.glb"), TEXT("M/objects/a\nb.glb"), TEXT("M/objects/a*.glb") })
		TestFalse(FString(TEXT("may not: ")) + P, PathOk(P, 100));
	TestFalse(TEXT("nothing in it"), PathOk(TEXT("M/ball.png"), 0));
	TestFalse(TEXT("too big a picture"), PathOk(TEXT("M/ball.png"), MostPicture + 1));
	TestFalse(TEXT("too big a model"), PathOk(TEXT("M/objects/x.glb"), MostModel + 1));
	TestFalse(TEXT("too long a description"), PathOk(TEXT("M/mod.json"), MostAbout + 1));

	FString Why;
	auto File = [](const FString& P, int64 S = 10) { FFile F; F.Path = P; F.Size = S; F.Hash = GoodHash; return F; };
	TArray<FFile> L = { File(TEXT("M/objects/a.glb")), File(TEXT("M/mod.json")) }, Back;
	TestTrue(TEXT("a right list"), ListOk(L, Why));
	TestTrue(TEXT("there and back"), FromJson(ToJson(L), Back, Why) && Back.Num() == 2 && Back[0].Path == L[0].Path && Back[0].Size == 10 && Back[0].Hash == GoodHash);
	auto Bad = [&](const TCHAR* What, const TArray<FFile>& X) { TestFalse(What, FromJson(ToJson(X), Back, Why)); TestEqual(FString(What) + TEXT(": nothing kept"), Back.Num(), 0); };
	Bad(TEXT("the same file twice, but for capitals"), { File(TEXT("M/objects/a.glb")), File(TEXT("m/objects/A.glb")) });
	Bad(TEXT("one bad path spoils it"), { File(TEXT("M/objects/a.glb")), File(TEXT("M/../a.glb")) });
	{ FFile F = File(TEXT("M/ball.png")); F.Hash = TEXT("../../x"); Bad(TEXT("a hash that isn't one"), { F }); }
	Bad(TEXT("a size below nothing"), { File(TEXT("M/ball.png"), -5) });
	TArray<FFile> Many, Mods, Heavy;
	for (int32 i = 0; i <= MostFiles; i++) Many.Add(File(FString::Printf(TEXT("M/objects/%d.glb"), i)));
	for (int32 i = 0; i <= MostMods; i++) Mods.Add(File(FString::Printf(TEXT("M%d/ball.png"), i)));
	for (int32 i = 0; i < 3; i++) Heavy.Add(File(FString::Printf(TEXT("M/objects/%d.glb"), i), MostModel));
	Bad(TEXT("too many files"), Many);
	Bad(TEXT("too many mods"), Mods);
	Bad(TEXT("too much altogether"), Heavy);
	TestFalse(TEXT("not a list of files at all"), FromJson({ MakeShared<FJsonValueString>(TEXT("x")), nullptr }, Back, Why));
	// (whatever a host calls a course, its folder is one folder in the place for them)
	for (const TCHAR* Id : { TEXT("../../Mods"), TEXT("C:\\Windows"), TEXT("a/b"), TEXT("..") })
		TestEqual(FString(TEXT("a course's folder: ")) + Id, FPaths::GetPath(otg::mods::ReceivedFor(Id)), FPaths::GetPath(otg::mods::ReceivedFor(TEXT("Good"))));
	TestNotEqual(TEXT("two courses, two folders"), otg::mods::ReceivedFor(TEXT("a/b")), otg::mods::ReceivedFor(TEXT("a?b")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGModPackContentsTest, "OpenTeeGolf.Online.HostMods.Contents", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOTGModPackContentsTest::RunTest(const FString&)
{
	using namespace otg::modpack;
	const FString D = TestFolder(TEXT("Contents"));
	auto Check = [&](const TCHAR* Path, const TArray<uint8>& B) { const FString F = FPaths::Combine(D, TEXT("file")); FFileHelper::SaveArrayToFile(B, *F); return Problem(Path, F); };
	TestEqual(TEXT("a model"), Check(TEXT("M/objects/a.glb"), TestGlb(TEXT("a"))), FString());
	TestEqual(TEXT("a picture"), Check(TEXT("M/ball.png"), TestPng(0)), FString());
	TestEqual(TEXT("a description"), Check(TEXT("M/mod.json"), TestText(TEXT("{\"name\":\"M\"}"))), FString());
	TestNotEqual(TEXT("a program called a model"), Check(TEXT("M/objects/a.glb"), TestText(TEXT("MZ this is not a model, it is a program with a new name on it"))), FString());
	TestNotEqual(TEXT("a program called a picture"), Check(TEXT("M/ball.png"), TestText(TEXT("MZ this is not a picture, it is a program with a new name on it"))), FString());
	TestNotEqual(TEXT("words that aren't JSON"), Check(TEXT("M/mod.json"), TestText(TEXT("hello"))), FString());
	TestNotEqual(TEXT("a picture that unpacks to gigabytes"), Check(TEXT("M/ball.png"), TestPng(0x7F)), FString());
	TArray<uint8> G = TestGlb(TEXT("a"));
	{ TArray<uint8> X = G; const uint32 N = 0xFFFFFFF0; FMemory::Memcpy(X.GetData() + 12, &N, 4); TestNotEqual(TEXT("a model that says it's longer than it is"), Check(TEXT("M/objects/a.glb"), X), FString()); }
	{ TArray<uint8> X = G; X.SetNum(60); TestNotEqual(TEXT("half a model"), Check(TEXT("M/objects/a.glb"), X), FString()); }
	TestNotEqual(TEXT("JSON nested without end"), Check(TEXT("M/mod.json"), TestText(TEXT("{\"a\":") + FString::ChrN(50000, TEXT('[')))), FString());
	IFileManager::Get().DeleteDirectory(*D, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGModPackSendTest, "OpenTeeGolf.Online.HostMods.PackAndPlace", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOTGModPackSendTest::RunTest(const FString&)
{
	using namespace otg::modpack;
	const FString Host = TestFolder(TEXT("Host")), Mine = TestFolder(TEXT("Mine")), Course = TestFolder(TEXT("Course")), To = TestFolder(TEXT("Received")), Part = TestFolder(TEXT("Received.part"));
	auto Save = [](const FString& Dir, const TCHAR* P, const TArray<uint8>& B) { FFileHelper::SaveArrayToFile(B, *FPaths::Combine(Dir, P)); };
	auto Has = [](const FString& Dir, const TCHAR* P, const TArray<uint8>& B) { TArray<uint8> X; return FFileHelper::LoadFileToArray(X, *FPaths::Combine(Dir, P), FILEREAD_Silent) && X == B; };
	const TArray<uint8> Bench = TestGlb(TEXT("bench")), Barn = TestGlb(TEXT("barn")), Spare = TestGlb(TEXT("spare")), Ball = TestPng(0), About = TestText(TEXT("{\"name\":\"V\"}"));
	Save(Host, TEXT("V/objects/bench.glb"), Bench);
	Save(Host, TEXT("V/objects/barn.glb"), Barn);
	Save(Host, TEXT("V/objects/spare.glb"), Spare);
	Save(Host, TEXT("V/ball.png"), Ball);
	Save(Host, TEXT("V/mod.json"), About);
	Save(Host, TEXT("W/objects/unused.glb"), Spare);
	Save(Host, TEXT("W/mod.json"), About);

	// what goes: the models on the course, what's on every course, and the descriptions of those mods
	Save(Course, TEXT("structures.json"), TestText(TEXT("{\"items\":[{\"type\":\"mod:V/bench\"},{\"type\":\"mod:V/barn\"},{\"type\":\"shed\"}]}")));
	const TSet<FString> Types = TypesOn(Course);
	TestTrue(TEXT("the types on a course"), Types.Num() == 2 && Types.Contains(TEXT("mod:V/bench")) && Types.Contains(TEXT("mod:V/barn")));
	auto Offer = [&](const TCHAR* P, TArray<FString> T) { return FOffer{ P, FPaths::Combine(Host, P), MoveTemp(T) }; };
	const TArray<FOffer> Offers = { Offer(TEXT("V/objects/bench.glb"), { TEXT("mod:V/bench") }), Offer(TEXT("V/objects/barn.glb"), { TEXT("mod:V/barn") }), Offer(TEXT("V/objects/spare.glb"), { TEXT("mod:V/spare") }),
		Offer(TEXT("V/ball.png"), {}), Offer(TEXT("V/mod.json"), { TEXT("?") }), Offer(TEXT("W/objects/unused.glb"), { TEXT("mod:W/unused") }), Offer(TEXT("W/mod.json"), { TEXT("?") }), Offer(TEXT("V/objects/gone.glb"), { TEXT("mod:V/barn") }) };
	const FPacked P = Pack(Offers, Types);
	TArray<FString> Paths;
	for (const FFile& F : P.Files) Paths.Add(F.Path);
	Paths.Sort();
	TestEqual(TEXT("what's packed"), FString::Join(Paths, TEXT(" ")), FString(TEXT("V/ball.png V/mod.json V/objects/barn.glb V/objects/bench.glb")));
	TestEqual(TEXT("one that isn't there is left out"), P.LeftOut, 1);

	// the player: a mod of the same name with another bench, and the same barn under another name
	Save(Mine, TEXT("V/objects/bench.glb"), Spare);
	Save(Mine, TEXT("Farm/objects/old_barn.glb"), Barn);
	const TArray<FOwn> Own = { { TEXT("V"), FPaths::Combine(Mine, TEXT("V")), true }, { TEXT("Farm"), FPaths::Combine(Mine, TEXT("Farm")), true } };
	const TArray<FString> Look = { Mine, To };
	FPlan Plan = MakePlan(To, P.Files, Own, Look);
	TSet<FString> Down;
	for (int32 i : Plan.Download) Down.Add(P.Files[i].Path);
	TestTrue(TEXT("asked for: what's nowhere here"), Down.Num() == 3 && !Down.Contains(TEXT("V/objects/barn.glb")) && Plan.Copies.Num() == 1 && !Plan.Own.Num());

	// it comes, in pieces
	auto Send = [&](int32 i, const TArray<uint8>& B, int32 Piece) {
		FIncoming In;
		FString Why;
		if (!In.Open(FPaths::Combine(Part, P.Files[i].Path), P.Files[i], Why)) return false;
		for (int32 At = 0; At < B.Num(); At += Piece) if (!In.Add(At, B.GetData() + At, FMath::Min(Piece, B.Num() - At), Why)) return false;
		return In.IsWhole() && In.Finish(Why);
	};
	for (int32 i : Plan.Download) { TArray<uint8> B; FFileHelper::LoadFileToArray(B, *P.From[i]); TestTrue(TEXT("came: ") + P.Files[i].Path, Send(i, B, 100)); }
	TArray<FString> Bad;
	TestTrue(TEXT("put in place"), Place(To, P.Files, Plan, Part, Bad) && !Bad.Num());
	TestTrue(TEXT("all of them right"), Has(To, TEXT("V/objects/bench.glb"), Bench) && Has(To, TEXT("V/objects/barn.glb"), Barn) && Has(To, TEXT("V/ball.png"), Ball) && Has(To, TEXT("V/mod.json"), About));
	TestTrue(TEXT("the player's own not touched"), Has(Mine, TEXT("V/objects/bench.glb"), Spare) && Has(Mine, TEXT("Farm/objects/old_barn.glb"), Barn) && !FPaths::FileExists(FPaths::Combine(Mine, TEXT("V/ball.png"))));

	// again: nothing twice
	Plan = MakePlan(To, P.Files, Own, Look);
	TestTrue(TEXT("nothing sent again"), !Plan.Download.Num() && !Plan.Copies.Num() && Plan.Kept == 4 && !Plan.Bytes);

	// the bench changed on the host's side, and the ball gone from it: just that one, and the ball out
	const TArray<uint8> Bench2 = TestGlb(TEXT("bench two"));
	Save(Host, TEXT("V/objects/bench.glb"), Bench2);
	TArray<FFile> Want = Pack(Offers, Types).Files;
	Want.RemoveAll([](const FFile& F) { return F.Path == TEXT("V/ball.png"); });
	Plan = MakePlan(To, Want, Own, Look);
	TestTrue(TEXT("only what changed"), Plan.Download.Num() == 1 && Want[Plan.Download[0]].Path == TEXT("V/objects/bench.glb"));
	// (it comes as something else than was said: left out, the rest stays)
	Save(Part, TEXT("V/objects/bench.glb"), Spare);
	Bad.Reset();
	Place(To, Want, Plan, Part, Bad);
	TestTrue(TEXT("a wrong file left out"), Bad.Num() == 1 && Has(To, TEXT("V/objects/barn.glb"), Barn) && !FPaths::FileExists(FPaths::Combine(To, TEXT("V/ball.png"))) && !Has(To, TEXT("V/objects/bench.glb"), Spare));

	// the player has the mod just the same: theirs is used
	const TArray<FFile> Same = Pack({ Offers[0], Offers[4] }, Types).Files;
	Plan = MakePlan(To, Same, { { TEXT("V"), FPaths::Combine(Host, TEXT("V")), true } }, {});
	TestTrue(TEXT("their own, the same"), Plan.Own.Contains(TEXT("V")) && !Plan.Download.Num());
	Plan = MakePlan(TestFolder(TEXT("None")), Same, { { TEXT("V"), FPaths::Combine(Host, TEXT("V")), false } }, {});
	TestEqual(TEXT("but not one they've turned off"), Plan.Own.Num(), 0);

	// pieces that are damaged, out of order or too many
	{
		const int32 i = P.Files.IndexOfByPredicate([](const FFile& F) { return F.Path == TEXT("V/objects/barn.glb"); });
		TArray<uint8> B = Barn;
		TestTrue(TEXT("a whole one"), Send(i, B, 64));
		IFileManager::Get().DeleteDirectory(*Part, false, true);
		B[B.Num() - 3] ^= 1;
		TestFalse(TEXT("one byte wrong"), Send(i, B, 64));
		B = Barn; B.Add(0);
		TestFalse(TEXT("more than was said"), Send(i, B, 64));
		FIncoming In;
		FString Why;
		TestTrue(TEXT("opened"), In.Open(FPaths::Combine(Part, TEXT("x.glb")), P.Files[i], Why));
		TestFalse(TEXT("a piece from the middle first"), In.Add(64, Barn.GetData(), 64, Why));
		TArray<FString> Left;
		IFileManager::Get().FindFilesRecursive(Left, *Part, TEXT("*"), true, false);
		TestEqual(TEXT("nothing left of them"), Left.Num(), 0);
	}
	IFileManager::Get().DeleteDirectory(*FPaths::GetPath(Host), false, true);
	return true;
}

// (-keepmodzip: the zip is left in Intermediate/ModZipTest, to open with something else)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGModPackZipTest, "OpenTeeGolf.Mods.Zip", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOTGModPackZipTest::RunTest(const FString&)
{
	using namespace otg::modpack;
	const FString D = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectIntermediateDir(), TEXT("ModZipTest")));
	IFileManager::Get().DeleteDirectory(*D, false, true);
	const TArray<uint8> Glb = TestGlb(TEXT("bench")), About = TestText(TEXT("{\"name\":\"V\"}"));
	FFileHelper::SaveArrayToFile(Glb, *(D / TEXT("In/V/V/objects/b\u00E4nk.glb")));
	FFileHelper::SaveArrayToFile(About, *(D / TEXT("In/V/V/mod.json")));
	FFileHelper::SaveArrayToFile(About, *(D / TEXT("In/V/V/Thumbs.db")));
	FFileHelper::SaveArrayToFile(About, *(D / TEXT("In/W/notes.txt")));
	const FString To = D / TEXT("Out/mods.zip");
	FString Why;
	// (one unzipped into a folder of its own name inside another: the inner one)
	TestTrue(TEXT("saved"), Zip({ { TEXT("V"), D / TEXT("In/V/V"), true }, { TEXT("W"), D / TEXT("In/W"), false } }, To, Why));
	TArray<uint8> Z;
	FFileHelper::LoadFileToArray(Z, *To);
	auto Four = [&](int32 At) { return uint32(Z[At]) | uint32(Z[At + 1]) << 8 | uint32(Z[At + 2]) << 16 | uint32(Z[At + 3]) << 24; };
	TArray<FString> Names;
	if (TestTrue(TEXT("a zip"), Z.Num() > 22 && Four(Z.Num() - 22) == 0x06054b50))
		for (int32 At = Four(Z.Num() - 6), i = Z[Z.Num() - 12]; i > 0; i--)
		{
			const int32 Len = Z[At + 28] | Z[At + 29] << 8, Data = Four(At + 42) + 30 + Len, Size = Four(At + 20);
			TestEqual(TEXT("its check"), FCrc::MemCrc32(Z.GetData() + Data, Size), Four(At + 16));
			Names.Add(FString(FUTF8ToTCHAR(reinterpret_cast<const ANSICHAR*>(Z.GetData() + At + 46), Len)));
			if (Names.Last().EndsWith(TEXT(".glb"))) TestTrue(TEXT("the model"), Size == Glb.Num() && !FMemory::Memcmp(Z.GetData() + Data, Glb.GetData(), Size));
			At += 46 + Len;
		}
	TestEqual(TEXT("what's in it"), FString::Join(Names, TEXT(" ")), FString(TEXT("V/mod.json V/objects/b\u00E4nk.glb W/notes.txt")));
	// opened by someone without them: what a mod can have, and no more
	const FString Theirs = D / TEXT("Theirs");
	FOpened O = OpenZip(To, Theirs, {}, EClash::Ask);
	TestTrue(TEXT("opened"), O.Added.Num() == 1 && O.Added[0] == TEXT("V") && O.Why.IsEmpty() && !O.LeftOut.Num());
	TArray<uint8> Got;
	TestTrue(TEXT("the same model"), FFileHelper::LoadFileToArray(Got, *(Theirs / TEXT("V/objects/b\u00E4nk.glb"))) && Got == Glb);
	TestTrue(TEXT("no notes, and nothing left over"), !FPaths::DirectoryExists(Theirs / TEXT("W")) && !FPaths::DirectoryExists(Theirs + TEXT(" opening")));
	TArray<FOwn> Own = { { TEXT("V"), Theirs / TEXT("V"), true } };
	O = OpenZip(To, Theirs, Own, EClash::Ask);
	TestTrue(TEXT("again: they have it"), O.Same.Num() == 1 && !O.Added.Num() && !O.Clash.Num());
	// (theirs changed: asked first)
	const TArray<uint8> Other = TestGlb(TEXT("other"));
	FFileHelper::SaveArrayToFile(Other, *(Theirs / TEXT("V/objects/b\u00E4nk.glb")));
	auto Is = [&](const FString& F, const TArray<uint8>& B) { TArray<uint8> X; return FFileHelper::LoadFileToArray(X, *F, FILEREAD_Silent) && X == B; };
	O = OpenZip(To, Theirs, Own, EClash::Ask);
	TestTrue(TEXT("a different one: asks, changes nothing"), O.Clash.Num() == 1 && !O.Added.Num() && Is(Theirs / TEXT("V/objects/b\u00E4nk.glb"), Other));
	O = OpenZip(To, Theirs, Own, EClash::Both);
	TestTrue(TEXT("keep both"), O.Added.Num() == 1 && O.Added[0] == TEXT("V (2)") && Is(Theirs / TEXT("V/objects/b\u00E4nk.glb"), Other) && Is(Theirs / TEXT("V (2)/objects/b\u00E4nk.glb"), Glb));
	O = OpenZip(To, Theirs, Own, EClash::Replace);
	TArray<FString> Old;
	IFileManager::Get().FindFilesRecursive(Old, *(Theirs + TEXT(" replaced")), TEXT("*.glb"), true, false);
	TestTrue(TEXT("replaced, theirs kept aside"), O.Added.Num() == 1 && Is(Theirs / TEXT("V/objects/b\u00E4nk.glb"), Glb) && Old.Num() == 1 && Is(Old[0], Other));
	// (damaged, cut short, or not a zip; and names that lead out)
	auto Try = [&](TArray<uint8> B) { const FString F = D / TEXT("Out/bad.zip"), Into = D / TEXT("Bad/Mods"); FFileHelper::SaveArrayToFile(B, *F); return OpenZip(F, Into, {}, EClash::Ask); };
	{ TArray<uint8> B = Z; for (int32 i = 0; i + 8 < B.Num(); i++) if (!FMemory::Memcmp(&B[i], "BIN\0", 4)) { B[i + 6] ^= 1; break; } O = Try(B); TestTrue(TEXT("a damaged model left out"), O.LeftOut.Num() == 1 && !O.Added.Num()); }
	{ TArray<uint8> B = Z; B.SetNum(B.Num() - 40); O = Try(B); TestTrue(TEXT("cut short"), !O.Added.Num() && !O.Why.IsEmpty()); }
	{ O = Try(Glb); TestTrue(TEXT("not a zip"), !O.Added.Num() && !O.Why.IsEmpty()); }
	{ TArray<uint8> B = Z; for (int32 i = 0; i + 10 < B.Num(); i++) if (!FMemory::Memcmp(&B[i], "V/", 2)) { B[i] = '.'; } O = Try(B); TestTrue(TEXT("a folder it can't make"), !O.Added.Num()); }
	TArray<FString> Stray;
	IFileManager::Get().FindFilesRecursive(Stray, *(D / TEXT("Bad")), TEXT("*"), true, false);
	TestEqual(TEXT("nothing written by those"), Stray.Num(), 0);
	const FString None = D / TEXT("Out/none.zip");
	TestFalse(TEXT("nothing to save"), Zip({ { TEXT("X"), D / TEXT("In/X"), true } }, None, Why));
	TestTrue(TEXT("and nothing left"), !FPaths::FileExists(None) && !FPaths::FileExists(None + TEXT(".otgpart")));
	if (!FParse::Param(FCommandLine::Get(), TEXT("keepmodzip"))) IFileManager::Get().DeleteDirectory(*D, false, true);
	return true;
}
#endif
