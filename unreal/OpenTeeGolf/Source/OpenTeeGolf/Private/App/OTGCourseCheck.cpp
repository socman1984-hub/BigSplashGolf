// A shared course (.otgcourse) comes from someone else, so it's checked before any of it is written: that it is a
// course, that its map source is one, and that nothing in it is of a size or kind no course has. The helper does
// the same before it builds one (lib/coursecheck.js, which says more). The two are tried on the same files,
// test/coursefile.json: change them together.

#include "App/OTGCourseFile.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/CommandLine.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	using FCheckObject = TSharedPtr<FJsonObject>;
	using FCheckValue = TSharedPtr<FJsonValue>;

	constexpr int64 CheckBytes = 32ll * 1024 * 1024;
	constexpr int32 CheckValues = 2000000, CheckDepth = 24, CheckText = 1000, CheckKey = 300, CheckName = 200, CheckHoles = 72, CheckVersion = 2;
	constexpr double CheckPlace = 100000.0, CheckListed = 1000000.0, CheckNumber = 1e15;

	bool CheckIs(const FCheckValue& V, EJson Type) { return V.IsValid() && V->Type == Type; }
	bool CheckNone(const FCheckValue& V) { return !V.IsValid() || V->Type == EJson::Null || V->Type == EJson::None; }
	bool CheckBetween(const FCheckValue& V, double Lo, double Hi) { return CheckIs(V, EJson::Number) && V->AsNumber() >= Lo && V->AsNumber() <= Hi; }

	// Before it's read as JSON: how deep and how many, so reading it can't use up the memory or the stack
	FString CheckScan(const FString& Text)
	{
		int32 Depth = 0, Values = 1;
		bool bQuoted = false;
		for (int32 i = 0; i < Text.Len(); ++i)
		{
			const TCHAR C = Text[i];
			if (bQuoted) { if (C == TEXT('\\')) ++i; else if (C == TEXT('"')) bQuoted = false; continue; }
			if (C == TEXT('"')) bQuoted = true;
			else if (C == TEXT('[') || C == TEXT('{')) { if (++Depth > CheckDepth) return TEXT("is nested too deep"); ++Values; }
			else if (C == TEXT(']') || C == TEXT('}')) --Depth;
			else if (C == TEXT(',') && ++Values > CheckValues) return TEXT("has too much in it");
		}
		return FString();
	}

	bool CheckTextOk(const FString& T, int32 Most)
	{
		if (T.Len() > Most) return false;
		for (const TCHAR C : T) if ((C < 32 && C != TEXT('\t') && C != TEXT('\n') && C != TEXT('\r')) || C == 127) return false;
		return true;
	}

	// (Skip: the packed heights' text, long as it is)
	FString CheckAnywhere(const FCheckValue& V, const FString& Key, bool bListed, const FJsonValue* Skip)
	{
		if (!V.IsValid() || V.Get() == Skip) return FString();
		switch (V->Type)
		{
		case EJson::Number:
		{
			static const TSet<FString> Places = { TEXT("x"), TEXT("y"), TEXT("z"), TEXT("ax"), TEXT("ay"), TEXT("az"), TEXT("bx"), TEXT("by"), TEXT("bz") };
			const double N = V->AsNumber();
			const double Most = bListed ? CheckListed : Places.Contains(Key) ? CheckPlace : CheckNumber;
			return FMath::IsFinite(N) && FMath::Abs(N) <= Most ? FString() : FString::Printf(TEXT("has a number that can't be right (%s)"), *Key);
		}
		case EJson::String:
			return CheckTextOk(V->AsString(), CheckText) ? FString() : FString::Printf(TEXT("has a text that can't be right (%s)"), *Key);
		case EJson::Array:
			for (const FCheckValue& X : V->AsArray()) if (FString Bad = CheckAnywhere(X, Key, true, Skip); !Bad.IsEmpty()) return Bad;
			return FString();
		case EJson::Object:
			for (const auto& P : V->AsObject()->Values)
			{
				const FString K(*P.Key);
				if (K.Len() > CheckKey || K == TEXT("__proto__")) return TEXT("has a field that can't be right");
				if (FString Bad = CheckAnywhere(P.Value, K, false, Skip); !Bad.IsEmpty()) return Bad;
			}
			return FString();
		default:
			return FString();
		}
	}

	bool CheckAll(const FCheckValue& V, EJson Type)
	{
		if (!CheckIs(V, EJson::Array)) return false;
		for (const FCheckValue& X : V->AsArray()) if (!CheckIs(X, Type)) return false;
		return true;
	}
	bool CheckNameOk(const FCheckValue& V) { return CheckNone(V) || (CheckIs(V, EJson::String) && V->AsString().Len() <= CheckName); }

	FString CheckCourse(const FJsonObject& C)
	{
		if (!CheckNameOk(C.TryGetField(TEXT("CourseName"))) || !CheckNameOk(C.TryGetField(TEXT("Location")))) return TEXT("has a name that can't be right");
		const FCheckValue Lat = C.TryGetField(TEXT("CourseLat")), Lon = C.TryGetField(TEXT("CourseLong"));
		if ((!CheckNone(Lat) && !CheckBetween(Lat, -90, 90)) || (!CheckNone(Lon) && !CheckBetween(Lon, -180, 180))) return TEXT("isn't anywhere on the map");
		const FCheckValue Holes = C.TryGetField(TEXT("Holes")), Hazards = C.TryGetField(TEXT("Hazards"));
		if (!CheckAll(Holes, EJson::Object) || Holes->AsArray().Num() > CheckHoles) return TEXT("has holes that can't be right");
		if (!CheckNone(Hazards) && !CheckAll(Hazards, EJson::Object)) return TEXT("has hazards that can't be right");

		const FCheckValue Built = C.TryGetField(TEXT("GolfSimBuilder"));
		if (!CheckIs(Built, EJson::Object)) return TEXT("has no map source to build it from");
		const FJsonObject& B = *Built->AsObject();
		const FCheckValue Type = B.TryGetField(TEXT("osmType")), Id = B.TryGetField(TEXT("osmId"));
		const FString T = CheckIs(Type, EJson::String) ? Type->AsString() : FString();
		bool bMapped = false, bLost = false;
		if (T == TEXT("way") || T == TEXT("relation") || T == TEXT("node"))
			bMapped = CheckBetween(Id, 1, CheckNumber) && FMath::Frac(Id->AsNumber()) == 0.0;
		else if (T == TEXT("lost") && CheckIs(Id, EJson::String))
		{
			// (its folder's name)
			const FString L = Id->AsString();
			bLost = !L.IsEmpty() && L.Len() <= 64 && L[0] != TEXT('-');
			for (const TCHAR X : L) bLost &= (X >= TEXT('a') && X <= TEXT('z')) || (X >= TEXT('0') && X <= TEXT('9')) || X == TEXT('-');
		}
		if (!bMapped && !bLost) return TEXT("has no map source to build it from");
		const FCheckValue Group = B.TryGetField(TEXT("group")), Far = B.TryGetField(TEXT("farKm")), Area = B.TryGetField(TEXT("area")), Frame = B.TryGetField(TEXT("frame"));
		if ((!CheckNone(Group) && !CheckIs(Group, EJson::String)) || (!CheckNone(Far) && !CheckIs(Far, EJson::Number)) || (!CheckNone(Area) && !CheckIs(Area, EJson::Object)))
			return TEXT("has a map source that can't be right");
		if (!CheckNone(Frame))
		{
			const FCheckObject F = CheckIs(Frame, EJson::Object) ? Frame->AsObject() : nullptr;
			const FCheckValue La = F.IsValid() ? F->TryGetField(TEXT("lat0")) : nullptr, Lo = F.IsValid() ? F->TryGetField(TEXT("lon0")) : nullptr;
			if (!CheckBetween(La, -90, 90) || !CheckBetween(Lo, -180, 180)) return TEXT("isn't anywhere on the map");
			// (its middle on the map, a few hundred metres from it at most: another place would lay its holes there)
			if (CheckIs(Lat, EJson::Number) && CheckIs(Lon, EJson::Number) && (FMath::Abs(La->AsNumber() - Lat->AsNumber()) > 0.5 || FMath::Abs(Lo->AsNumber() - Lon->AsNumber()) > 0.5))
				return TEXT("is in two places at once");
		}
		return FString();
	}

	bool CheckShapes(const FCheckValue& V)
	{
		if (!CheckAll(V, EJson::Object)) return false;
		for (const FCheckValue& S : V->AsArray())
		{
			const FCheckValue Pts = S->AsObject()->TryGetField(TEXT("pts"));
			if (CheckNone(Pts)) continue;
			if (!CheckAll(Pts, EJson::Array)) return false;
			for (const FCheckValue& P : Pts->AsArray())
			{
				const TArray<FCheckValue>& Q = P->AsArray();
				if (Q.Num() < 2 || !CheckIs(Q[0], EJson::Number) || !CheckIs(Q[1], EJson::Number)) return false;
			}
		}
		return true;
	}

	FString CheckReal(const FJsonObject& R)
	{
		if (const FCheckValue Features = R.TryGetField(TEXT("features")); !CheckNone(Features))
		{
			bool bOk = CheckIs(Features, EJson::Object);
			if (bOk) for (const auto& P : Features->AsObject()->Values) bOk &= CheckShapes(P.Value);
			if (!bOk) return TEXT("has shapes that can't be right");
		}
		auto BadList = [](const TCHAR* K) { return FString::Printf(TEXT("has a list that can't be right (%s)"), K); };
		for (const TCHAR* K : { TEXT("trees"), TEXT("treeRows"), TEXT("userTrees"), TEXT("treeAreas"), TEXT("tallGrass"), TEXT("removedTrees"), TEXT("removedRoads"), TEXT("rocks"), TEXT("beds"), TEXT("leftOut"), TEXT("treesThere") })
			if (const FCheckValue V = R.TryGetField(K); !CheckNone(V) && !CheckIs(V, EJson::Array)) return BadList(K);
		for (const TCHAR* K : { TEXT("treeAreas"), TEXT("tallGrass") })
			if (const FCheckValue V = R.TryGetField(K); !CheckNone(V) && !CheckShapes(V)) return BadList(K);
		if (const FCheckValue V = R.TryGetField(TEXT("buildingTypes")); !CheckNone(V) && !CheckIs(V, EJson::Object)) return BadList(TEXT("buildingTypes"));
		if (const FCheckValue Source = R.TryGetField(TEXT("source")); !CheckNone(Source))
		{
			bool bOk = CheckIs(Source, EJson::Object);
			if (bOk) for (const TCHAR* K : { TEXT("osm"), TEXT("elevation") }) { const FCheckValue V = Source->AsObject()->TryGetField(K); bOk &= CheckNone(V) || CheckIs(V, EJson::String); }
			if (!bOk) return TEXT("has a source that can't be right");
		}
		if (const FCheckValue Geo = R.TryGetField(TEXT("geo")); !CheckNone(Geo))
		{
			bool bOk = CheckIs(Geo, EJson::Object);
			if (bOk) for (const TCHAR* K : { TEXT("lat"), TEXT("lon") })
			{
				const FCheckValue V = Geo->AsObject()->TryGetField(K);
				bOk &= CheckAll(V, EJson::Number) && V->AsArray().Num() == 3;
				if (bOk) for (const FCheckValue& N : V->AsArray()) bOk &= CheckBetween(N, -180, 180);
			}
			if (!bOk) return TEXT("isn't anywhere on the map");
		}
		if (const FCheckValue H = R.TryGetField(TEXT("heights")); !CheckNone(H) && !(CheckIs(H, EJson::Object) && CheckIs(H->AsObject()->TryGetField(TEXT("data")), EJson::String)))
			return TEXT("has heights that can't be right");
		return FString();
	}

	FString CheckShared(const FCheckObject& J)
	{
		const FCheckValue Kind = J->TryGetField(TEXT("format")), Version = J->TryGetField(TEXT("version"));
		if (!CheckIs(Kind, EJson::String) || Kind->AsString() != otg::coursefile::Format) return TEXT("isn't a course");
		if (CheckIs(Version, EJson::Number) && Version->AsNumber() > CheckVersion) return TEXT("was made with a newer version of the game: update yours to load it");
		if (!CheckIs(J->TryGetField(TEXT("id")), EJson::String) || !CheckNameOk(J->TryGetField(TEXT("name"))) || !CheckNameOk(J->TryGetField(TEXT("location")))) return TEXT("has a name that can't be right");
		const FCheckValue Course = J->TryGetField(TEXT("course")), Real = J->TryGetField(TEXT("real")), Files = J->TryGetField(TEXT("files"));
		if (!CheckIs(Course, EJson::Object)) return TEXT("isn't a course");
		if (FString Bad = CheckCourse(*Course->AsObject()); !Bad.IsEmpty()) return Bad;
		if (!CheckNone(Real))
		{
			if (!CheckIs(Real, EJson::Object)) return TEXT("has shapes that can't be right");
			if (FString Bad = CheckReal(*Real->AsObject()); !Bad.IsEmpty()) return Bad;
		}
		if (!CheckNone(Files))
		{
			if (!CheckIs(Files, EJson::Object)) return TEXT("has settings that can't be right");
			for (const TCHAR* F : otg::coursefile::DesignFiles())
				if (const FCheckValue V = Files->AsObject()->TryGetField(F); !CheckNone(V) && !CheckIs(V, EJson::Object)) return TEXT("has settings that can't be right");
		}
		const FJsonValue* Skip = nullptr;
		if (CheckIs(Real, EJson::Object))
			if (const FCheckValue H = Real->AsObject()->TryGetField(TEXT("heights")); CheckIs(H, EJson::Object)) Skip = H->AsObject()->TryGetField(TEXT("data")).Get();
		return CheckAnywhere(MakeShared<FJsonValueObject>(J), FString(), false, Skip);
	}
}

TSharedPtr<FJsonObject> otg::coursefile::CheckText(const FString& Text, FString& Why)
{
	Why = CheckScan(Text);
	TSharedPtr<FJsonObject> J;
	if (Why.IsEmpty() && (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) || !J.IsValid())) Why = TEXT("can't be read");
	if (Why.IsEmpty()) Why = CheckShared(J);
	if (Why.IsEmpty()) return J;
	Why = TEXT("This shared course ") + Why;
	return nullptr;
}

TSharedPtr<FJsonObject> otg::coursefile::ReadShared(const FString& File, FString& Why)
{
	const int64 Size = IFileManager::Get().FileSize(*File);
	FString Text;
	if (Size > CheckBytes) { Why = TEXT("This shared course is too big"); return nullptr; }
	if (Size < 0 || !FFileHelper::LoadFileToString(Text, *File)) { Why = TEXT("This shared course can't be read"); return nullptr; }
	return CheckText(Text, Why);
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGCourseCheckTest, "OpenTeeGolf.Course.SharedCheck", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOTGCourseCheckTest::RunTest(const FString&)
{
	// (the helper's own cases: test/coursefile-test.js)
	const FCheckObject Cases = otg::coursefile::Read(FPaths::Combine(FPaths::ProjectDir(), TEXT("../../test/coursefile.json")));
	if (!TestTrue(TEXT("The cases are there"), Cases.IsValid())) return false;
	FString Base, Why;
	FJsonSerializer::Serialize(Cases->GetObjectField(TEXT("base")).ToSharedRef(), TJsonWriterFactory<>::Create(&Base));
	for (const FCheckValue& V : Cases->GetArrayField(TEXT("cases")))
	{
		const TArray<FCheckValue>& C = V->AsArray();
		const TArray<FCheckValue>& Where = C[1]->AsArray();
		const FJsonObject& Change = *C[2]->AsObject();
		FCheckObject J;
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Base), J);
		FString Deep, LongKey;
		if (Where.Num())
		{
			FCheckValue At = MakeShared<FJsonValueObject>(J);
			auto Step = [&At](const FCheckValue& K) { At = K->Type == EJson::Number ? At->AsArray()[int32(K->AsNumber())] : At->AsObject()->TryGetField(K->AsString()); };
			for (int32 i = 0; i + 1 < Where.Num(); ++i) Step(Where[i]);
			const FCheckValue Last = Where.Last();
			const TArray<FCheckValue>* L = nullptr;
			FCheckValue New = Change.TryGetField(TEXT("set"));
			if (Change.TryGetArrayField(TEXT("repeat"), L))
			{
				const int32 N = int32((*L)[1]->AsNumber());
				if ((*L)[0]->Type == EJson::String) New = MakeShared<FJsonValueString>(FString::ChrN(N, (*L)[0]->AsString()[0]));
				else { TArray<FCheckValue> A; A.Init((*L)[0], N); New = MakeShared<FJsonValueArray>(A); }
			}
			if (Change.HasField(TEXT("deep"))) { Deep = FString::ChrN(int32(Change.GetNumberField(TEXT("deep"))), TEXT('[')) + FString::ChrN(int32(Change.GetNumberField(TEXT("deep"))), TEXT(']')); New = MakeShared<FJsonValueString>(TEXT("DEEP")); }
			if (Change.TryGetArrayField(TEXT("key"), L))
			{
				for (int32 i = 0; i < int32((*L)[1]->AsNumber()); ++i) LongKey += (*L)[0]->AsString();
				Step(Last);
				At->AsObject()->SetNumberField(TEXT("KEY"), 1);
			}
			else if (Change.HasField(TEXT("delete"))) At->AsObject()->RemoveField(Last->AsString());
			else if (Last->Type == EJson::Number) const_cast<TArray<FCheckValue>&>(At->AsArray())[int32(Last->AsNumber())] = New;
			else At->AsObject()->SetField(Last->AsString(), New);
		}
		FString Text;
		FJsonSerializer::Serialize(J.ToSharedRef(), TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text));
		if (!Deep.IsEmpty()) Text.ReplaceInline(TEXT("\"DEEP\""), *Deep, ESearchCase::CaseSensitive);
		if (!LongKey.IsEmpty()) Text.ReplaceInline(TEXT("\"KEY\""), *(TEXT("\"") + LongKey + TEXT("\"")), ESearchCase::CaseSensitive);
		const bool bMay = C[3]->Type == EJson::Boolean && C[3]->AsBool(), bLoads = otg::coursefile::CheckText(Text, Why).IsValid();
		TestEqual(FString::Printf(TEXT("%s (%s)"), *C[0]->AsString(), *Why), bLoads, bMay);
	}
	for (const FCheckValue& V : Cases->GetArrayField(TEXT("raw"))) TestFalse(V->AsArray()[0]->AsString(), otg::coursefile::CheckText(V->AsArray()[1]->AsString(), Why).IsValid());
	const double T0 = FPlatformTime::Seconds();
	TestFalse(TEXT("Nested five million deep"), otg::coursefile::CheckText(FString::ChrN(5000000, TEXT('[')), Why).IsValid());
	TestFalse(TEXT("Too many values"), otg::coursefile::CheckText(TEXT("{\"a\":[") + FString::ChrN(CheckValues + 5, TEXT(',')) + TEXT("1]}"), Why).IsValid());
	TestTrue(TEXT("The huge ones quickly"), FPlatformTime::Seconds() - T0 < 3.0);
	// (every course here as it would be shared: -checksources=<a CourseSources folder>)
	FString Sources;
	if (FParse::Value(FCommandLine::Get(), TEXT("checksources="), Sources))
	{
		TArray<FString> Ids;
		IFileManager::Get().FindFiles(Ids, *FPaths::Combine(Sources, TEXT("*")), false, true);
		int32 N = 0;
		for (const FString& Id : Ids)
		{
			const FCheckObject J = otg::coursefile::Make(FPaths::Combine(Sources, Id), FPaths::Combine(Sources, TEXT("../Courses"), Id), Id, FString(), FString(), 0, true);
			if (!J.IsValid()) continue;
			FString Text;
			FJsonSerializer::Serialize(J.ToSharedRef(), TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text));
			const double T1 = FPlatformTime::Seconds();
			const bool bLoads = otg::coursefile::CheckText(Text, Why).IsValid();
			TestTrue(FString::Printf(TEXT("%s: %s"), *Id, *Why), bLoads);
			AddInfo(FString::Printf(TEXT("%s: %d KB checked in %.0f ms"), *Id, Text.Len() / 1024, (FPlatformTime::Seconds() - T1) * 1000));
			++N;
		}
		TestTrue(TEXT("Some courses were there"), N > 0);
	}
	return true;
}

// What goes with a shared course (test/photoshapes-test.js has the same of the helper's rules): a creek changed by hand,
// not one the photo gave it; which photo it was made with; which tree edits are of the course's own trees
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGCourseSharedOwn, "OpenTeeGolf.Course.SharedOwn", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOTGCourseSharedOwn::RunTest(const FString&)
{
	const FString Root = FPaths::Combine(FPaths::ProjectIntermediateDir(), TEXT("SharedOwnTest")), Src = Root / TEXT("Src/T"), Game = Root / TEXT("Game/T");
	IFileManager::Get().DeleteDirectory(*Root, false, true);
	auto Put = [](const FString& File, const TCHAR* Text) { FFileHelper::SaveStringToFile(FString(Text), *File); };
	Put(Src / TEXT("T.course.json"), TEXT(R"({"CourseName":"T","Holes":[],"Hazards":[]})"));
	Put(Src / TEXT("T.real.json"), TEXT(R"({"features":{"water":[
		{"pts":[[0,0],[9,0],[9,3],[0,3]],"flow":true,"banks":true},
		{"pts":[[20,0],[29,0],[29,3],[20,3]],"orig":[[20,0],[29,0],[29,3],[20,3]],"flow":true,"banks":true},
		{"pts":[[40,5],[49,5],[49,8],[40,8]],"orig":[[40,0],[49,0],[49,3],[40,3]],"flow":true,"banks":true},
		{"pts":[[60,5],[69,5],[69,8],[60,8]],"orig":[[60,0],[69,0],[69,3],[60,3]],"flow":true,"banks":true,"aligned":true},
		{"pts":[[80,5],[89,5],[89,8],[80,8]],"src":"user","flow":true,"banks":true},
		{"pts":[[99,5],[108,5],[108,8],[99,8]],"src":"user","photo":true,"flow":true,"banks":true}]}})"));
	Put(Src / TEXT("T.sat/manifest.json"), TEXT(R"({"provider":"naip"})"));
	Put(Game / TEXT("play.json"), TEXT(R"({"trees":[[10.99,-5,8,0.2,"oak"],[30,30,8,0.2,"oak"],[45,15,8,0.2,"oak"],[85,-4,8,0.2,"oak"],[45,80,8,0.2,"oak"]]})"));
	Put(Src / TEXT("T.sat/phototrees.json"), TEXT(R"({"version":2,"trees":[[84,-4,8,2]]})"));
	Put(Game / TEXT("trees_design.json"), TEXT(R"({"trees":[{"x":11.01,"z":-5.02,"removed":true},{"x":33,"z":30,"removed":true},{"x":30,"z":30,"added":true,"kind":"oak"}]})"));
	const FCheckObject Mine = otg::coursefile::Make(Src, Game, TEXT("T")), File = otg::coursefile::Make(Src, Game, TEXT("T"), FString(), FString(), 0, true);
	if (!TestTrue(TEXT("Both made"), Mine.IsValid() && File.IsValid())) return false;
	auto Edits = [](const FCheckObject& F) { return F->GetObjectField(TEXT("files"))->GetObjectField(TEXT("trees_design.json"))->GetArrayField(TEXT("trees")); };
	auto Found = [&](const FCheckObject& F, int32 i) { return Edits(F)[i]->AsObject()->HasField(TEXT("found")); };
	TestTrue(TEXT("The edit of a tree that stands there says so, and no other"), Found(File, 0) && !Found(File, 1) && !Found(File, 2));
	TestFalse(TEXT("The backup's is as it was"), Found(Mine, 0) || Mine->GetObjectField(TEXT("real"))->HasField(TEXT("photoFrom")));
	const TArray<FCheckValue>* There = nullptr;
	if (TestTrue(TEXT("Its trees, in a share only"), File->GetObjectField(TEXT("real"))->TryGetArrayField(TEXT("treesThere"), There) && !Mine->GetObjectField(TEXT("real"))->HasField(TEXT("treesThere")))
		&& TestEqual(TEXT("All but the photo's"), There->Num(), 4))
		for (const FCheckValue& V : *There) TestNotEqual(TEXT("Not the photo's"), V->AsArray()[0]->AsNumber(), 85.0);
	TestEqual(TEXT("The photo"), File->GetObjectField(TEXT("real"))->GetStringField(TEXT("photoFrom")), FString(TEXT("naip")));
	int32 Own = 0;
	TestEqual(TEXT("Left out: never touched, put back, lined up with the photo, found by a click"), otg::coursefile::LeaveOutPhotoShapes(File.ToSharedRef(), &Own), 4);
	const TArray<FCheckValue>& Water = File->GetObjectField(TEXT("real"))->GetObjectField(TEXT("features"))->GetArrayField(TEXT("water"));
	if (TestEqual(TEXT("Two creeks go"), Water.Num(), 2))
	{
		TestEqual(TEXT("The one moved"), Water[0]->AsObject()->GetArrayField(TEXT("pts"))[0]->AsArray()[0]->AsNumber(), 40.0);
		TestEqual(TEXT("The one drawn"), Water[1]->AsObject()->GetArrayField(TEXT("pts"))[0]->AsArray()[0]->AsNumber(), 80.0);
	}
	IFileManager::Get().DeleteDirectory(*Root, false, true);
	return true;
}
#endif
