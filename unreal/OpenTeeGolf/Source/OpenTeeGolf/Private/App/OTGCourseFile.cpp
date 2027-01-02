// See OTGCourseFile.h.

#include "App/OTGCourseFile.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/Base64.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	constexpr int32 CourseFileMost = 32 * 1024 * 1024;   // (unzipped: a real one is about 1 MB)

	FString CourseFileText(const TSharedRef<FJsonObject>& J)
	{
		FString Text;
		FJsonSerializer::Serialize(J, TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text));
		return Text;
	}

	// Were its heights the player's own? (lib/sharedheights.js isOwnTerrain)
	bool CourseFileOwnTerrain(const FJsonObject& Real)
	{
		const TSharedPtr<FJsonObject>* Source = nullptr;
		FString From;
		return Real.TryGetObjectField(TEXT("source"), Source) && (*Source)->TryGetStringField(TEXT("elevation"), From) && From.StartsWith(TEXT("Your own terrain file"));
	}

	// The .real.json's grid packed small, as lib/sharedheights.js says and reads. Null: the grid isn't right
	TSharedPtr<FJsonObject> CourseFileHeights(const FJsonObject& Real)
	{
		const TSharedPtr<FJsonObject>* Grid = nullptr;
		FString Text;
		int32 Nx = 0, Nz = 0;
		TArray<uint8> Raw;
		if (!Real.TryGetObjectField(TEXT("grid"), Grid) || !(*Grid)->TryGetNumberField(TEXT("nx"), Nx) || !(*Grid)->TryGetNumberField(TEXT("nz"), Nz)
			|| !(*Grid)->TryGetStringField(TEXT("heights"), Text) || !FBase64::Decode(Text, Raw)) return nullptr;
		const int64 Many = int64(Nx) * Nz;
		if (Nx < 2 || Nz < 2 || Many > 40000000 || Raw.Num() != Many * 4) return nullptr;
		const int32 N = int32(Many);
		TArray<int32> Q;
		Q.SetNumUninitialized(N);
		for (int32 K = 0; K < N; ++K)
		{
			float H;
			FMemory::Memcpy(&H, Raw.GetData() + K * 4, 4);
			if (!FMath::IsFinite(H) || FMath::Abs(H) > 20000.f) return nullptr;
			Q[K] = int32(FMath::RoundToDouble(double(H) * 1000.0));
		}
		TArray<uint8> Planes;
		Planes.SetNumUninitialized(N * 4);
		for (int32 K = 0; K < N; ++K)
		{
			const bool bWest = K % Nx > 0, bNorth = K >= Nx;
			const int32 Guess = bWest && bNorth ? Q[K - 1] + Q[K - Nx] - Q[K - Nx - 1] : bWest ? Q[K - 1] : bNorth ? Q[K - Nx] : 0;
			const int32 E = Q[K] - Guess;
			const uint32 Z = (uint32(E) << 1) ^ uint32(E >> 31);
			for (int32 C = 0; C < 4; ++C) Planes[C * N + K] = uint8(Z >> (8 * C));
		}
		int32 Size = FCompression::CompressMemoryBound(NAME_Zlib, Planes.Num());
		TArray<uint8> Packed;
		Packed.SetNumUninitialized(Size);
		if (!FCompression::CompressMemory(NAME_Zlib, Packed.GetData(), Size, Planes.GetData(), Planes.Num(), COMPRESS_BiasSize)) return nullptr;
		Packed.SetNum(Size);
		const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
		Out->SetNumberField(TEXT("v"), 1);
		for (const TCHAR* F : { TEXT("minX"), TEXT("minZ"), TEXT("cell") })
		{
			double V = 0;
			if (!(*Grid)->TryGetNumberField(F, V)) return nullptr;
			Out->SetNumberField(F, V);
		}
		Out->SetNumberField(TEXT("nx"), Nx);
		Out->SetNumberField(TEXT("nz"), Nz);
		Out->SetStringField(TEXT("data"), FBase64::Encode(Packed));
		return Out;
	}

	// ---- shapes from a photo (lib/photoshapes.js)
	using FCourseFileList = TArray<TSharedPtr<FJsonValue>>;
	TArray<FVector2D> CourseFileOutline(const FJsonObject& O, const TCHAR* Field)
	{
		TArray<FVector2D> Out;
		const bool bPenalty = FCString::Strcmp(Field, TEXT("coords")) == 0;
		const FCourseFileList* L = nullptr;
		if (O.TryGetArrayField(Field, L))
			for (const TSharedPtr<FJsonValue>& V : *L)
			{
				const FCourseFileList* P = nullptr;
				const TSharedPtr<FJsonObject>* C = nullptr;
				FVector2D Q = FVector2D::ZeroVector;
				if (!bPenalty && V.IsValid() && V->TryGetArray(P) && P->Num() >= 2 && (*P)[0]->TryGetNumber(Q.X) && (*P)[1]->TryGetNumber(Q.Y)) Out.Add(Q);
				else if (bPenalty && V.IsValid() && V->TryGetObject(C) && (*C)->TryGetNumberField(TEXT("x"), Q.X) && (*C)->TryGetNumberField(TEXT("z"), Q.Y)) Out.Add(Q);
			}
		return Out;
	}
	bool CourseFileHas(const FJsonObject& S, const TCHAR* K) { bool b = false; return S.TryGetBoolField(K, b) && b; }
	// Drawn or changed by hand in the course editor (public/js/streams.js byHand)
	bool CourseFileByHand(const FJsonObject& S)
	{
		double Conf = 0;
		if (CourseFileHas(S, TEXT("photo")) || CourseFileHas(S, TEXT("aligned")) || (S.TryGetNumberField(TEXT("conf"), Conf) && Conf > 0)) return false;
		FString Src;
		if (S.TryGetStringField(TEXT("src"), Src) && Src == TEXT("user")) return true;
		const TArray<FVector2D> Now = CourseFileOutline(S, TEXT("pts")), Was = CourseFileOutline(S, TEXT("orig"));
		if (Was.Num() < 3) return false;
		if (Was.Num() != Now.Num()) return true;
		for (int32 i = 0; i < Now.Num(); ++i) if (FVector2D::Distance(Now[i], Was[i]) > 0.05) return true;
		return false;
	}
	bool CourseFileFromPhoto(const FString& Kind, const FJsonObject& S)
	{
		FString Src;
		double Conf = 0;
		S.TryGetStringField(TEXT("src"), Src);
		return Src == TEXT("photo") || CourseFileHas(S, TEXT("photo")) || (Src == TEXT("user") && S.TryGetNumberField(TEXT("conf"), Conf) && Conf > 0)
			|| (Kind == TEXT("water") && (CourseFileHas(S, TEXT("sea")) || (CourseFileHas(S, TEXT("banks")) && !CourseFileByHand(S)))) || (Kind == TEXT("parking") && CourseFileHas(S, TEXT("auto")));
	}
	// The same outline (a cut-out round it, its penalty area): most of its points are the other's
	bool CourseFileSame(const TArray<FVector2D>& Pts, const TArray<FVector2D>& Of)
	{
		if (Pts.Num() < 3) return false;
		int32 N = 0;
		for (const FVector2D& P : Pts) N += Of.ContainsByPredicate([&](const FVector2D& Q) { return FVector2D::DistSquared(P, Q) <= 0.36; }) ? 1 : 0;
		return N >= Pts.Num() * 0.8;
	}

	// ---- its trees where it's going: found in the aerial photo, they stand elsewhere in another one
	// The photo it was made with (its source: lib/imagery.js PROVIDERS), so the same one is used there
	FString CourseFilePhoto(const FString& Src, const FString& Id)
	{
		FString From;
		const TSharedPtr<FJsonObject> J = otg::coursefile::Read(FPaths::Combine(Src, Id + TEXT(".sat"), TEXT("manifest.json")));
		return J.IsValid() && J->TryGetStringField(TEXT("provider"), From) && (From == TEXT("naip") || From == TEXT("esri") || From == TEXT("usgs")) ? From : FString();
	}
	// Each tree edit of one of the course's own trees says so ("found"): moved a little there, it's looked for
	// (lib/coursetrees.js followTrees). An edit of a tree grown round another has none of its own to look for
	void CourseFileMarkTrees(const FJsonObject& Design, const FString& Game)
	{
		const FCourseFileList* Edits = nullptr;
		if (!Design.TryGetArrayField(TEXT("trees"), Edits)) return;
		auto At = [](const TSharedPtr<FJsonValue>& V, FVector2D& P) {
			const TSharedPtr<FJsonObject>* E = nullptr;
			return V.IsValid() && V->TryGetObject(E) && !CourseFileHas(**E, TEXT("added")) && (*E)->TryGetNumberField(TEXT("x"), P.X) && (*E)->TryGetNumberField(TEXT("z"), P.Y);
		};
		FVector2D P;
		if (!Edits->ContainsByPredicate([&](const TSharedPtr<FJsonValue>& V) { return At(V, P); })) return;
		const TSharedPtr<FJsonObject> Play = otg::coursefile::Read(FPaths::Combine(Game, TEXT("play.json")));
		const FCourseFileList* Trees = nullptr;
		if (!Play.IsValid() || !Play->TryGetArrayField(TEXT("trees"), Trees)) return;
		TMultiMap<FIntPoint, FVector2D> Stand;
		for (const TSharedPtr<FJsonValue>& V : *Trees)
		{
			const FCourseFileList* T = nullptr;
			FVector2D Q;
			if (V.IsValid() && V->TryGetArray(T) && T->Num() >= 2 && (*T)[0]->TryGetNumber(Q.X) && (*T)[1]->TryGetNumber(Q.Y)) Stand.Add(FIntPoint(FMath::FloorToInt32(Q.X), FMath::FloorToInt32(Q.Y)), Q);
		}
		for (const TSharedPtr<FJsonValue>& V : *Edits)
		{
			if (!At(V, P)) continue;
			bool bIs = false;
			for (int32 i = -1; i <= 1 && !bIs; ++i)
				for (int32 j = -1; j <= 1 && !bIs; ++j)
					for (auto It = Stand.CreateConstKeyIterator(FIntPoint(FMath::FloorToInt32(P.X) + i, FMath::FloorToInt32(P.Y) + j)); It && !bIs; ++It)
						bIs = FMath::Abs(It.Value().X - P.X) < 0.15 && FMath::Abs(It.Value().Y - P.Y) < 0.15;
			if (bIs) V->AsObject()->SetBoolField(TEXT("found"), true);
		}
	}
	// The trees it has ([[x, z], ...]) when its player changed any shapes, so no others come up there because of it
	// (public/js/earliertrees.js). All of them: one covered can change those 50 m off. Not the ones found in the
	// aerial photo, which stay out of it like the shapes. False: no need, or not known which the photo gave
	bool CourseFileTreesThere(const FJsonObject& Real, const FString& Src, const FString& Game, const FString& Id, FCourseFileList& Out)
	{
		const TSharedPtr<FJsonObject>* Features = nullptr;
		if (Game.IsEmpty() || !Real.TryGetObjectField(TEXT("features"), Features)) return false;
		bool bChanged = false;
		for (const auto& K : (*Features)->Values)
		{
			const FCourseFileList* L = nullptr;
			if (!K.Value.IsValid() || !K.Value->TryGetArray(L)) continue;
			bChanged |= L->ContainsByPredicate([](const TSharedPtr<FJsonValue>& V) {
				const TSharedPtr<FJsonObject>* S = nullptr;
				FString From;
				if (!V.IsValid() || !V->TryGetObject(S)) return false;
				const TArray<FVector2D> Was = CourseFileOutline(**S, TEXT("orig"));
				return Was.Num() < 3 ? (*S)->TryGetStringField(TEXT("src"), From) && From == TEXT("user") : Was != CourseFileOutline(**S, TEXT("pts"));
			});
		}
		if (!bChanged) return false;
		const TSharedPtr<FJsonObject> Play = otg::coursefile::Read(FPaths::Combine(Game, TEXT("play.json"))), Seen = otg::coursefile::Read(FPaths::Combine(Src, Id + TEXT(".sat"), TEXT("phototrees.json")));
		const FCourseFileList *Trees = nullptr, *Photo = nullptr;
		if (!Play.IsValid() || !Play->TryGetArrayField(TEXT("trees"), Trees) || !Seen.IsValid() || !Seen->TryGetArrayField(TEXT("trees"), Photo)) return false;
		auto At = [](const TSharedPtr<FJsonValue>& V, FVector2D& Q) {
			const FCourseFileList* T = nullptr;
			return V.IsValid() && V->TryGetArray(T) && T->Num() >= 2 && (*T)[0]->TryGetNumber(Q.X) && (*T)[1]->TryGetNumber(Q.Y);
		};
		auto Cell = [](const FVector2D& Q) { return FIntPoint(FMath::FloorToInt32(Q.X / 4), FMath::FloorToInt32(Q.Y / 4)); };
		FVector2D Q;
		TMultiMap<FIntPoint, FVector2D> FromPhoto;
		for (const TSharedPtr<FJsonValue>& V : *Photo) if (At(V, Q)) FromPhoto.Add(Cell(Q), Q);
		for (const TSharedPtr<FJsonValue>& V : *Trees)
		{
			if (!At(V, Q)) continue;
			// (one put off a path stands up to 3 m from where the photo showed it)
			bool bPhoto = false;
			for (int32 i = -1; i <= 1 && !bPhoto; ++i)
				for (int32 j = -1; j <= 1 && !bPhoto; ++j)
					for (auto It = FromPhoto.CreateConstKeyIterator(Cell(Q) + FIntPoint(i, j)); It && !bPhoto; ++It) bPhoto = FVector2D::DistSquared(It.Value(), Q) < 3.1 * 3.1;
			if (!bPhoto) Out.Add(MakeShared<FJsonValueArray>(FCourseFileList{ MakeShared<FJsonValueNumber>(Q.X), MakeShared<FJsonValueNumber>(Q.Y) }));
		}
		return true;
	}
}

int32 otg::coursefile::LeaveOutPhotoShapes(const TSharedRef<FJsonObject>& File, int32* Own)
{
	if (Own) *Own = 0;
	const TSharedPtr<FJsonObject>* Real = nullptr;
	const TSharedPtr<FJsonObject>* Features = nullptr;
	const TSharedPtr<FJsonObject>* Course = nullptr;
	if (!File->TryGetObjectField(TEXT("real"), Real) || !(*Real)->TryGetObjectField(TEXT("features"), Features)) return 0;
	struct FGone { TArray<FVector2D> Pts; TSharedPtr<FJsonObject> Note; };
	TArray<FGone> Gone;
	FCourseFileList Notes;
	TArray<FString> Kinds;
	for (const auto& P : (*Features)->Values) Kinds.Add(FString(P.Key));
	for (const FString& Kind : Kinds)
	{
		const FCourseFileList* L = nullptr;
		if (!(*Features)->TryGetArrayField(Kind, L)) continue;
		FCourseFileList Stay;
		for (const TSharedPtr<FJsonValue>& V : *L)
		{
			const TSharedPtr<FJsonObject>* S = nullptr;
			if (!V.IsValid() || !V->TryGetObject(S) || !CourseFileFromPhoto(Kind, **S)) { Stay.Add(V); continue; }
			const TArray<FVector2D> Pts = CourseFileOutline(**S, TEXT("pts"));
			if (Pts.Num() < 3) continue;
			FGone& G = Gone.AddDefaulted_GetRef();
			G.Pts = Pts;
			if (CourseFileHas(**S, TEXT("hole"))) continue;
			// (a stream's outline goes down one bank and up the other: halfway between them, halfway along)
			const bool bFlow = CourseFileHas(**S, TEXT("flow"));
			FVector2D At = FVector2D::ZeroVector;
			if (bFlow) At = (Pts[Pts.Num() / 4] + Pts[Pts.Num() - 1 - Pts.Num() / 4]) / 2;
			else { for (const FVector2D& Q : Pts) At += Q; At /= Pts.Num(); }
			const TSharedRef<FJsonObject> N = MakeShared<FJsonObject>();
			N->SetStringField(TEXT("kind"), Kind);
			N->SetArrayField(TEXT("at"), { MakeShared<FJsonValueNumber>(FMath::RoundToDouble(At.X)), MakeShared<FJsonValueNumber>(FMath::RoundToDouble(At.Y)) });
			if (CourseFileHas(**S, TEXT("sea"))) N->SetBoolField(TEXT("sea"), true);
			if (bFlow) N->SetBoolField(TEXT("flow"), true);
			Notes.Add(MakeShared<FJsonValueObject>(N));
			G.Note = N;
			const FCourseFileList* Orig = nullptr;
			FString Src;
			if (Own && (((*S)->TryGetStringField(TEXT("src"), Src) && Src == TEXT("user")) || (*S)->TryGetArrayField(TEXT("orig"), Orig) || Kind == TEXT("parking"))) ++*Own;
		}
		(*Features)->SetArrayField(Kind, Stay);
	}
	if (!Gone.Num()) return 0;
	// (and what was drawn round them with the same outline)
	auto Round = [&](const TSharedPtr<FJsonValue>& V, bool bPenalty) {
		const TSharedPtr<FJsonObject>* S = nullptr;
		if (!V.IsValid() || !V->TryGetObject(S) || (!bPenalty && !CourseFileHas(**S, TEXT("hole")))) return false;
		const TArray<FVector2D> Pts = CourseFileOutline(**S, bPenalty ? TEXT("coords") : TEXT("pts"));
		const FGone* G = Gone.FindByPredicate([&](const FGone& X) { return CourseFileSame(Pts, X.Pts); });
		if (G && bPenalty && G->Note.IsValid()) G->Note->SetBoolField(TEXT("penalty"), true);   // (put back with it, where it's found)
		return G != nullptr;
	};
	for (const FString& Kind : Kinds)
		if (const FCourseFileList* L = nullptr; (*Features)->TryGetArrayField(Kind, L))
		{
			FCourseFileList Stay = L->FilterByPredicate([&](const TSharedPtr<FJsonValue>& V) { return !Round(V, false); });
			(*Features)->SetArrayField(Kind, Stay);
		}
	if (const FCourseFileList* L = nullptr; File->TryGetObjectField(TEXT("course"), Course) && (*Course)->TryGetArrayField(TEXT("Hazards"), L))
	{
		FCourseFileList Stay = L->FilterByPredicate([&](const TSharedPtr<FJsonValue>& V) { return !Round(V, true); });
		(*Course)->SetArrayField(TEXT("Hazards"), Stay);
	}
	if (Notes.Num()) (*Real)->SetArrayField(TEXT("leftOut"), Notes);
	return Notes.Num();
}

const TCHAR* const otg::coursefile::Format = TEXT("OpenTeeGolf course");

TArrayView<const TCHAR* const> otg::coursefile::DesignFiles()
{
	static const TCHAR* const Files[] = { TEXT("grass.json"), TEXT("turf.json"), TEXT("trees_design.json"), TEXT("structures.json"), TEXT("ground_edits.json"),
		TEXT("rough_edits.json"), TEXT("water_design.json"), TEXT("bridges.json"), TEXT("biomes.json"), TEXT("flyover.json") };
	return Files;
}

TSharedPtr<FJsonObject> otg::coursefile::Read(const FString& File)
{
	FString Text;
	TSharedPtr<FJsonObject> J;
	if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J)) return nullptr;
	return J;
}

FString otg::coursefile::MapSource(const TSharedPtr<FJsonObject>& Course, FString* OutId)
{
	const TSharedPtr<FJsonObject>* B = nullptr;
	if (!Course.IsValid() || !Course->TryGetObjectField(TEXT("GolfSimBuilder"), B)) return FString();
	FString Type, Id;
	double N = 0;
	(*B)->TryGetStringField(TEXT("osmType"), Type);
	// (a number on the map, a name for a lost course)
	if ((*B)->HasTypedField<EJson::Number>(TEXT("osmId")) && (*B)->TryGetNumberField(TEXT("osmId"), N)) Id = FString::Printf(TEXT("%lld"), int64(N));
	else (*B)->TryGetStringField(TEXT("osmId"), Id);
	if (OutId) *OutId = Id;
	return Id.IsEmpty() ? FString() : Type + TEXT("/") + Id;
}

bool otg::coursefile::CanTravel(const FString& Key)
{
	return (Key.StartsWith(TEXT("way/")) || Key.StartsWith(TEXT("relation/"))) && Key.Len() < 60;
}

TSharedPtr<FJsonObject> otg::coursefile::Make(const FString& Src, const FString& Game, const FString& Id, const FString& Name, const FString& Location, int32 Holes, bool bForOthers)
{
	const TSharedPtr<FJsonObject> Course = Read(FPaths::Combine(Src, Id + TEXT(".course.json")));
	if (!Course.IsValid()) return nullptr;
	FString N = Name, L = Location;
	if (N.IsEmpty()) Course->TryGetStringField(TEXT("CourseName"), N);
	if (L.IsEmpty()) Course->TryGetStringField(TEXT("Location"), L);
	const TArray<TSharedPtr<FJsonValue>>* Hs = nullptr;
	if (!Holes && Course->TryGetArrayField(TEXT("Holes"), Hs)) Holes = Hs->Num();
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	Out->SetStringField(TEXT("format"), Format);
	Out->SetNumberField(TEXT("version"), 2);   // (2: with every one of DesignFiles it has, so one not in it isn't there)
	Out->SetStringField(TEXT("id"), Id);
	Out->SetStringField(TEXT("name"), N.IsEmpty() ? Id.Replace(TEXT("_"), TEXT(" ")) : N);
	Out->SetStringField(TEXT("location"), L);
	Out->SetNumberField(TEXT("holes"), Holes);
	Out->SetObjectField(TEXT("course"), Course);
	// (its shapes, trees and edits - not its heights, downloaded again where it's loaded, unless they're the player's own)
	const FString RealFile = FPaths::Combine(Src, Id + TEXT(".real.json"));
	if (const TSharedPtr<FJsonObject> Real = Read(RealFile))
	{
		if (bForOthers && CourseFileOwnTerrain(*Real))
		{
			const TSharedPtr<FJsonObject> Heights = CourseFileHeights(*Real);
			if (!Heights.IsValid()) return nullptr;
			Real->SetObjectField(TEXT("heights"), Heights);
		}
		for (const TCHAR* K : { TEXT("grid"), TEXT("generated"), TEXT("treesThere") }) Real->RemoveField(K);
		if (FCourseFileList There; bForOthers && CourseFileTreesThere(*Real, Src, Game, Id, There)) Real->SetArrayField(TEXT("treesThere"), There);
		if (const FString From = bForOthers ? CourseFilePhoto(Src, Id) : FString(); !From.IsEmpty()) Real->SetStringField(TEXT("photoFrom"), From);
		Out->SetObjectField(TEXT("real"), Real);
	}
	else if (FPaths::FileExists(RealFile)) return nullptr;   // (being written)
	const TSharedRef<FJsonObject> Files = MakeShared<FJsonObject>();
	if (!Game.IsEmpty())
		for (const TCHAR* F : DesignFiles())
		{
			const FString Path = FPaths::Combine(Game, F);
			if (!FPaths::FileExists(Path)) continue;
			const TSharedPtr<FJsonObject> J = Read(Path);
			if (!J.IsValid()) continue;
			if (bForOthers && FCString::Strcmp(F, TEXT("trees_design.json")) == 0) CourseFileMarkTrees(*J, Game);
			Files->SetObjectField(F, J);
		}
	Out->SetObjectField(TEXT("files"), Files);
	return Out;
}

bool otg::coursefile::HasHeights(const TSharedPtr<FJsonObject>& File)
{
	const TSharedPtr<FJsonObject>* Real = nullptr;
	return File.IsValid() && File->TryGetObjectField(TEXT("real"), Real) && (*Real)->HasField(TEXT("heights"));
}

otg::coursefile::FLook otg::coursefile::Look(const FString& Sources, const FString& Games, const TSet<FString>& Busy, const TArray<FHere>& Had)
{
	FLook Out;
	IFileManager& FM = IFileManager::Get();
	if (!FM.DirectoryExists(*Sources) || !FM.DirectoryExists(*Games)) { Out.bUnsure = true; return Out; }
	TArray<FString> Ids;
	FM.FindFiles(Ids, *FPaths::Combine(Sources, TEXT("*")), false, true);
	Ids.Sort();
	for (const FString& Id : Ids)
	{
		const FString Src = FPaths::Combine(Sources, Id), Game = FPaths::Combine(Games, Id), Design = FPaths::Combine(Src, Id + TEXT(".course.json"));
		if (!FPaths::FileExists(Design)) continue;
		// (its times first: changed while it's read, it's read again next time)
		FHere H;
		H.Id = Id;
		TArray<FString> Files = { Design, FPaths::Combine(Src, Id + TEXT(".real.json")) };
		for (const TCHAR* F : DesignFiles()) Files.Add(FPaths::Combine(Game, F));
		for (const FString& F : Files)
		{
			const FFileStatData S = FM.GetStatData(*F);
			if (!S.bIsValid) { H.Stamp += TEXT("-;"); continue; }
			H.Stamp += FString::Printf(TEXT("%lld,%lld;"), S.ModificationTime.GetTicks(), S.FileSize);
			H.Time = FMath::Max(H.Time, (S.ModificationTime - FDateTime(1970, 1, 1)).GetTicks() / ETimespan::TicksPerMillisecond);
		}
		if (Busy.Contains(Id) || FPaths::FileExists(FPaths::Combine(Src, Id + TEXT(".shared.json"))))
		{
			const FString Key = MapSource(Read(Design));
			if (Key.IsEmpty()) Out.bUnsure = true;
			else Out.Changing.Add(Key);
			continue;
		}
		// (built, but not in the game: not finished, or taken out of it)
		if (!FPaths::FileExists(FPaths::Combine(Game, TEXT("play.json")))) continue;
		H.bGot = ReadCameFrom(Src).IsSet();
		if (const FHere* Was = Had.FindByPredicate([&](const FHere& X) { return X.Id == Id && X.Stamp == H.Stamp; })) { Out.Courses.Add_GetRef(*Was).bGot = H.bGot; continue; }
		const TSharedPtr<FJsonObject> J = Make(Src, Game, Id);
		if (!J.IsValid()) { Out.bUnsure = true; continue; }
		H.Key = MapSource(J->GetObjectField(TEXT("course")));
		if (!CanTravel(H.Key)) continue;
		H.Name = J->GetStringField(TEXT("name"));
		H.Where = J->GetStringField(TEXT("location"));
		const FString Text = CourseFileText(J.ToSharedRef());
		H.Hash = HashOf(Text);
		H.Packed = Pack(Text);
		Out.Courses.Add(MoveTemp(H));
	}
	// (one course in two folders: the player's own before one from the library, else the one changed last)
	Out.Courses.StableSort([](const FHere& A, const FHere& B) { return A.bGot != B.bGot ? B.bGot : A.Time > B.Time; });
	TSet<FString> Seen;
	Out.Courses.RemoveAll([&](const FHere& X) { bool bAlready = false; Seen.Add(X.Key, &bAlready); return bAlready; });
	return Out;
}

bool otg::coursefile::Place(const TSharedRef<FJsonObject>& File, const FString& Sources, const FString& Games, const FString& Id, FString& Why)
{
	auto Write = [](const FString& To, const TSharedRef<FJsonObject>& J, bool bPretty = false) {
		FString Text;
		if (bPretty) FJsonSerializer::Serialize(J, TJsonWriterFactory<>::Create(&Text));
		else Text = CourseFileText(J);
		return FFileHelper::SaveStringToFile(Text, *To, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	};
	const TSharedPtr<FJsonObject>* Course = nullptr;
	if (!File->TryGetObjectField(TEXT("course"), Course)) { Why = TEXT("There's no course in it"); return false; }
	const FString Src = FPaths::Combine(Sources, Id);
	IFileManager::Get().MakeDirectory(*Src, true);
	const TSharedRef<FJsonObject> Shared = MakeShared<FJsonObject>();
	Shared->SetObjectField(TEXT("course"), *Course);
	const TSharedPtr<FJsonObject>* Real = nullptr;
	if (File->TryGetObjectField(TEXT("real"), Real)) Shared->SetObjectField(TEXT("real"), *Real);
	if (!Write(FPaths::Combine(Src, Id + TEXT(".course.json")), (*Course).ToSharedRef(), true) || !Write(FPaths::Combine(Src, Id + TEXT(".shared.json")), Shared))
	{
		Why = TEXT("Couldn't write it on this PC. Is the disk full?");
		return false;
	}
	// (the game's settings for it, in its folder - the export adds the rest)
	const TSharedPtr<FJsonObject>* Files = nullptr;
	if (Games.IsEmpty() || !File->TryGetObjectField(TEXT("files"), Files)) return true;
	const FString Game = FPaths::Combine(Games, Id);
	IFileManager::Get().MakeDirectory(*Game, true);
	double Version = 1;
	File->TryGetNumberField(TEXT("version"), Version);
	for (const TCHAR* F : DesignFiles())
	{
		const TSharedPtr<FJsonObject>* O = nullptr;
		const FString Path = FPaths::Combine(Game, F);
		if ((*Files)->TryGetObjectField(F, O)) Write(Path, (*O).ToSharedRef());
		// (not in theirs: the copy here goes with the rest it replaces. An older file couldn't say so)
		else if (Version >= 2) IFileManager::Get().Delete(*Path, false, true, true);
	}
	return true;
}

otg::coursefile::FCameFrom otg::coursefile::ReadCameFrom(const FString& Src)
{
	FCameFrom F;
	const FString Path = FPaths::Combine(Src, TEXT("library.json"));
	const TSharedPtr<FJsonObject> J = FPaths::FileExists(Path) ? Read(Path) : nullptr;
	if (!J.IsValid()) return F;
	J->TryGetStringField(TEXT("version"), F.Version);
	J->TryGetStringField(TEXT("by"), F.By);
	J->TryGetStringField(TEXT("course"), F.Course);
	J->TryGetStringField(TEXT("group"), F.Group);
	J->TryGetNumberField(TEXT("at"), F.At);
	J->TryGetNumberField(TEXT("got"), F.Got);
	J->TryGetNumberField(TEXT("renamed"), F.Renamed);
	return F;
}

bool otg::coursefile::WriteCameFrom(const FString& Src, const FCameFrom& F)
{
	const TSharedRef<FJsonObject> J = MakeShared<FJsonObject>();
	J->SetStringField(TEXT("version"), F.Version);
	J->SetStringField(TEXT("by"), F.By);
	J->SetStringField(TEXT("course"), F.Course);
	J->SetStringField(TEXT("group"), F.Group);
	J->SetNumberField(TEXT("at"), double(F.At));
	J->SetNumberField(TEXT("got"), double(F.Got));
	if (F.Renamed) J->SetNumberField(TEXT("renamed"), double(F.Renamed));
	return FFileHelper::SaveStringToFile(CourseFileText(J), *FPaths::Combine(Src, TEXT("library.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

FString otg::coursefile::HashOf(const FString& Text)
{
	const FTCHARToUTF8 U(*Text);
	uint8 D[FSHA1::DigestSize];
	FSHA1::HashBuffer(U.Get(), U.Length(), D);
	return BytesToHex(D, FSHA1::DigestSize);
}

// (its full length in 4 bytes, low first, then zlib)
TArray<uint8> otg::coursefile::Pack(const FString& Text)
{
	const FTCHARToUTF8 U(*Text);
	const int32 N = U.Length();
	int32 Size = FCompression::CompressMemoryBound(NAME_Zlib, N);
	TArray<uint8> Out;
	Out.SetNumUninitialized(4 + Size);
	for (int32 i = 0; i < 4; i++) Out[i] = uint8(uint32(N) >> (8 * i));
	if (!FCompression::CompressMemory(NAME_Zlib, Out.GetData() + 4, Size, U.Get(), N, COMPRESS_BiasSize)) return TArray<uint8>();
	Out.SetNum(4 + Size);
	return Out;
}

bool otg::coursefile::Unpack(const TArray<uint8>& Packed, FString& Text)
{
	if (Packed.Num() < 5) return false;
	const uint32 N = uint32(Packed[0]) | uint32(Packed[1]) << 8 | uint32(Packed[2]) << 16 | uint32(Packed[3]) << 24;
	if (!N || N > uint32(CourseFileMost)) return false;
	TArray<uint8> Raw;
	Raw.SetNumUninitialized(int32(N));
	if (!FCompression::UncompressMemory(NAME_Zlib, Raw.GetData(), int32(N), Packed.GetData() + 4, Packed.Num() - 4)) return false;
	const FUTF8ToTCHAR T(reinterpret_cast<const ANSICHAR*>(Raw.GetData()), Raw.Num());
	Text = FString(T.Length(), T.Get());
	return true;
}
