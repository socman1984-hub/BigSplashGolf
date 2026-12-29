// See OTGBlockedNames.h.

#include "App/OTGBlockedNames.h"
#include "App/OTGCourseFile.h"
#include "App/OTGCourseSync.h"
#include "App/OTGHelperSubsystem.h"

#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGNames, Log, All);

namespace
{
	struct FPhrase { FString Text, Owner; bool bAlways = false; };
	struct FListed { FString Owner, Use; TArray<FString> Names; };
	struct FList
	{
		TArray<FPhrase> Phrases;
		TMap<FString, FListed> Courses;
		TMap<FString, FString> Keep, OwnerName;
		TMap<FString, TArray<FString>> More;
		TArray<FString> Town, Any;
		TSet<FString> Filler;
		TMap<TCHAR, FString> Letters;
	};

	TArray<FString> Strings(const TSharedPtr<FJsonObject>& O, const TCHAR* Key)
	{
		TArray<FString> Out;
		O->TryGetStringArrayField(Key, Out);
		return Out;
	}

	// (read once; none found - no course helper in this install - and no name is blocked)
	const FList& List()
	{
		static const FList L = []() {
			FList Out;
			const FString File = GetDefault<UOTGHelperSubsystem>()->BlockedNamesFile();
			const TSharedPtr<FJsonObject> J = otg::coursefile::Read(File);
			if (!J.IsValid()) { UE_LOG(LogOTGNames, Warning, TEXT("No list of course names not to use (%s)"), *File); return Out; }
			for (const TSharedPtr<FJsonValue>& V : J->GetArrayField(TEXT("phrases")))
			{
				const TArray<TSharedPtr<FJsonValue>>& P = V->AsArray();
				if (P.Num() >= 2) Out.Phrases.Add({ P[0]->AsString(), P[1]->AsString(), P.Num() > 2 && P[2]->AsBool() });
			}
			for (const auto& P : J->GetObjectField(TEXT("owners"))->Values)
			{
				const TSharedPtr<FJsonObject> O = P.Value->AsObject();
				Out.OwnerName.Add(FString(*P.Key), O->GetStringField(TEXT("name")));
				Out.More.Add(FString(*P.Key), Strings(O, TEXT("more")));
			}
			for (const auto& P : J->GetObjectField(TEXT("courses"))->Values)
			{
				const TSharedPtr<FJsonObject> O = P.Value->AsObject();
				Out.Courses.Add(FString(*P.Key), { O->GetStringField(TEXT("owner")), O->GetStringField(TEXT("use")), Strings(O, TEXT("names")) });
			}
			for (const auto& P : J->GetObjectField(TEXT("keep"))->Values) Out.Keep.Add(FString(*P.Key), P.Value->AsString());
			for (const auto& P : J->GetObjectField(TEXT("letters"))->Values)
				for (const TCHAR C : P.Value->AsString()) Out.Letters.Add(C, FString(*P.Key));
			Out.Town = Strings(J, TEXT("town"));
			Out.Any = Strings(J, TEXT("any"));
			Out.Filler.Append(Strings(J, TEXT("filler")));
			return Out;
		}();
		return L;
	}

	// A name as plain words, without its digits, or with them read as the letters they look like
	TArray<FString> WordsOf(const FString& Name, bool bSwap)
	{
		static const TCHAR* Swaps = TEXT("ol?eas?tb?");   // (0 to 9; ?: none)
		FString S;
		for (const TCHAR Raw : Name)
		{
			const TCHAR C = FChar::ToLower(Raw);
			if (C >= TEXT('a') && C <= TEXT('z')) S.AppendChar(C);
			else if (C >= TEXT('0') && C <= TEXT('9')) { if (bSwap && Swaps[C - TEXT('0')] != TEXT('?')) S.AppendChar(Swaps[C - TEXT('0')]); }
			else if (const FString* To = List().Letters.Find(C)) S += *To;
			else if (C >= 0x300 && C < 0x370) continue;   // (an accent by itself)
			else if (C != TEXT('\'') && C != 0x2019 && C != 0x2018 && C != TEXT('`') && C != 0xB4 && C != TEXT('.')) S.AppendChar(TEXT(' '));
		}
		TArray<FString> In, Out;
		S.ParseIntoArray(In, TEXT(" "));
		// (T P C: the one word)
		bool bRun = false;
		for (const FString& W : In)
		{
			if (W.Len() == 1 && bRun) Out.Last() += W; else Out.Add(W);
			bRun = W.Len() == 1;
		}
		for (FString& W : Out) if (W == TEXT("saint")) W = TEXT("st");
		return Out;
	}

	// How many letters apart (added, missing, changed, or two swapped over)
	int32 Apart(const FString& A, const FString& B)
	{
		TArray<TArray<int32>> D;
		D.SetNum(A.Len() + 1);
		for (int32 i = 0; i <= A.Len(); i++) { D[i].SetNumZeroed(B.Len() + 1); D[i][0] = i; }
		for (int32 j = 0; j <= B.Len(); j++) D[0][j] = j;
		for (int32 i = 1; i <= A.Len(); i++) for (int32 j = 1; j <= B.Len(); j++)
		{
			D[i][j] = FMath::Min3(D[i - 1][j] + 1, D[i][j - 1] + 1, D[i - 1][j - 1] + (A[i - 1] == B[j - 1] ? 0 : 1));
			if (i > 1 && j > 1 && A[i - 1] == B[j - 2] && A[i - 2] == B[j - 1]) D[i][j] = FMath::Min(D[i][j], D[i - 2][j - 2] + 1);
		}
		return D[A.Len()][B.Len()];
	}
	int32 Slack(int32 N) { return N >= 11 ? 2 : N >= 7 ? 1 : 0; }

	bool Has(const TArray<FString>& Words, const FString& Phrase)
	{
		const FString P = Phrase.Replace(TEXT(" "), TEXT(""));
		if (P.IsEmpty()) return false;
		TArray<FString> Parts;
		Phrase.ParseIntoArray(Parts, TEXT(" "));
		const int32 Most = Parts.Num() + 2;
		if (P.Len() <= 4) for (const FString& W : Words) if (W.StartsWith(P, ESearchCase::CaseSensitive)) return true;
		if (P.Len() >= 9 && !Phrase.StartsWith(TEXT("st ")) && FString::Join(Words, TEXT("")).Contains(P, ESearchCase::CaseSensitive)) return true;
		for (int32 i = 0; i < Words.Num(); i++)
		{
			FString W;
			for (int32 j = i; j < Words.Num() && j < i + Most; j++)
			{
				W += Words[j];
				if (W == P || (FMath::Abs(W.Len() - P.Len()) <= Slack(P.Len()) && Apart(W, P) <= Slack(P.Len()))) return true;
			}
		}
		return false;
	}

	TArray<const FPhrase*> Hits(const FString& Name)
	{
		TArray<const FPhrase*> Out;
		if (Name.IsEmpty()) return Out;
		const TArray<FString> A = WordsOf(Name, false), B = WordsOf(Name, true);
		for (const FPhrase& P : List().Phrases) if (Has(A, P.Text) || Has(B, P.Text)) Out.Add(&P);
		return Out;
	}

	FString Core(const TArray<FString>& Words)
	{
		FString Out;
		for (const FString& W : Words) if (!List().Filler.Contains(W)) Out += W;
		return Out;
	}

	// A text field's value changed in a JSON file, everything else in it left as it was
	bool SetField(const FString& File, const TCHAR* Key, const FString& Value, FString& Why)
	{
		FString Text;
		Why = TEXT("Couldn't change the name in ") + File;
		if (!FFileHelper::LoadFileToString(Text, *File)) return false;
		const int32 At = Text.Find(FString::Printf(TEXT("\"%s\""), Key), ESearchCase::CaseSensitive);
		if (At == INDEX_NONE) return false;
		int32 From = At + FCString::Strlen(Key) + 2;
		while (From < Text.Len() && (FChar::IsWhitespace(Text[From]) || Text[From] == TEXT(':'))) From++;
		if (From >= Text.Len() || Text[From] != TEXT('"')) return false;
		int32 To = From + 1;
		while (To < Text.Len() && Text[To] != TEXT('"')) To += Text[To] == TEXT('\\') ? 2 : 1;
		if (To >= Text.Len()) return false;
		const FString New = Text.Left(From) + TEXT("\"") + Value.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\"")) + TEXT("\"") + Text.Mid(To + 1);
		// (read back before it's written: the same field, and the file still whole)
		TSharedPtr<FJsonObject> J;
		FString Got;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(New), J) || !J.IsValid() || !J->TryGetStringField(Key, Got) || Got != Value) return false;
		if (!FFileHelper::SaveStringToFile(New, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) return false;
		Why.Empty();
		return true;
	}
}

otg::names::FPlace otg::names::PlaceOf(const FString& OsmType, int64 OsmId, const FString& MapName, const FString& Location)
{
	return { OsmType.IsEmpty() ? FString() : FString::Printf(TEXT("%s%lld"), *OsmType.Left(1), OsmId), MapName, Location };
}

otg::names::FPlace otg::names::PlaceOf(const FString& SourcesDir, const FString& CourseId, const FString& Location)
{
	FPlace P;
	P.Location = Location;
	const FString File = FPaths::Combine(SourcesDir, CourseId, CourseId + TEXT(".course.json"));
	if (!FPaths::FileExists(File)) return P;
	const TSharedPtr<FJsonObject> C = otg::coursefile::Read(File);
	FString Id;
	const FString Map = otg::coursefile::MapSource(C, &Id);
	if (Map.IsEmpty() || Map.StartsWith(TEXT("lost"))) return P;
	P.Key = Map.Left(1) + Id;
	C->GetObjectField(TEXT("GolfSimBuilder"))->TryGetStringField(TEXT("mapName"), P.MapName);
	return P;
}

bool otg::names::Blocked(const FString& Name, const FPlace& Place, FString* Owner)
{
	const FList& L = List();
	const FListed* Listed = L.Courses.Find(Place.Key);
	auto Is = [&L, Owner](const FString& Who) { if (Owner) *Owner = L.OwnerName.FindRef(Who); return true; };
	TArray<const FPhrase*> Found = Hits(Name);
	if (!Listed && Found.Num())
	{
		const FString* Kept = L.Keep.Find(Place.Key);
		for (const FPhrase* P : Hits(Kept ? *Kept : Place.MapName)) if (Kept || !P->bAlways) Found.Remove(P);
	}
	if (Found.Num()) return Is(Found[0]->Owner);
	if (Listed)
	{
		// (its own names, and what the map calls it now)
		TArray<FString> Names = Listed->Names;
		if (!Place.MapName.IsEmpty()) Names.Add(Place.MapName);
		for (const bool bSwap : { false, true })
		{
			const TArray<FString> W = WordsOf(Name, bSwap);
			const FString C = Core(W);
			for (const FString& N : Names)
			{
				const TArray<FString> Own = WordsOf(N, false);
				const FString O = Core(Own);
				if (Has(W, FString::Join(Own, TEXT(" "))) || (!C.IsEmpty() && (C == O || (O.Len() >= 6 && Apart(C, O) <= 1)))) return Is(Listed->Owner);
			}
		}
	}
	return false;
}

TArray<FString> otg::names::Suggest(const FPlace& Place)
{
	const FList& L = List();
	TArray<FString> All, Out;
	if (const FListed* C = L.Courses.Find(Place.Key))
	{
		All.Add(C->Use);
		All.Append(L.More.FindRef(C->Owner));
	}
	else
	{
		// (the town: not a house number or a street)
		TArray<FString> Parts;
		Place.Location.ParseIntoArray(Parts, TEXT(","));
		static const TSet<FString> Streets = { TEXT("road"), TEXT("street"), TEXT("drive"), TEXT("lane"), TEXT("avenue"), TEXT("boulevard"), TEXT("way"), TEXT("trail"), TEXT("parkway"), TEXT("rd"), TEXT("st"), TEXT("dr"), TEXT("ln"), TEXT("ave"), TEXT("blvd") };
		for (FString& P : Parts)
		{
			P.TrimStartAndEndInline();
			bool bDigit = false;
			for (const TCHAR Ch : P) bDigit |= FChar::IsDigit(Ch);
			TArray<FString> W;
			P.ToLower().Replace(TEXT("."), TEXT("")).ParseIntoArray(W, TEXT(" "));
			if (bDigit || !W.Num() || Streets.Contains(W.Last())) continue;
			for (const FString& T : L.Town) All.Add(T.Replace(TEXT("%"), *P));
			break;
		}
	}
	All.Append(L.Any);
	for (const FString& N : All) if (Out.Num() < 4 && !Blocked(N, Place)) Out.AddUnique(N);
	return Out;
}

FString otg::names::Said(const FString& Owner)
{
	return FString::Printf(TEXT("The game doesn't use names like %s's."), *Owner);
}

bool otg::names::Rename(const FString& SourcesDir, const FString& CourseId, const FString& GameDir, const FString& Name, FString& Why)
{
	// (another player's version, kept from an online game: its name is in its marker)
	otg::sync::FMarker M;
	if (otg::sync::ReadMarker(GameDir, M))
	{
		M.Name = Name;
		if (Blocked(M.OriginalName, FPlace())) M.OriginalName = Name;
		if (!otg::sync::WriteMarker(GameDir, M)) { Why = TEXT("Couldn't change the name in ") + GameDir; return false; }
		return true;
	}
	// (what it was built from first: the game's is made from it again when the course is updated)
	const FString Src = FPaths::Combine(SourcesDir, CourseId, CourseId + TEXT(".course.json"));
	if (FPaths::FileExists(Src) && !SetField(Src, TEXT("CourseName"), Name, Why)) return false;
	if (!SetField(FPaths::Combine(GameDir, TEXT("play.json")), TEXT("name"), Name, Why)) return false;
	const FString Info = FPaths::Combine(GameDir, TEXT("course.json"));
	FString Unused;
	if (FPaths::FileExists(Info)) SetField(Info, TEXT("name"), Name, Unused);
	UE_LOG(LogOTGNames, Display, TEXT("%s is now called %s"), *CourseId, *Name);
	return true;
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGBlockedNamesTest, "OpenTeeGolf.Course.BlockedNames",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOTGBlockedNamesTest::RunTest(const FString&)
{
	// (the helper's own cases: test/blockednames-test.js)
	const TSharedPtr<FJsonObject> J = otg::coursefile::Read(FPaths::Combine(FPaths::ProjectDir(), TEXT("../../test/blockednames.json")));
	if (!TestTrue(TEXT("The cases are there"), J.IsValid())) return false;
	for (const TSharedPtr<FJsonValue>& V : J->GetArrayField(TEXT("cases")))
	{
		const TArray<TSharedPtr<FJsonValue>>& C = V->AsArray();
		TestEqual(FString::Printf(TEXT("\"%s\" %s"), *C[0]->AsString(), *C[1]->AsString()), otg::names::Blocked(C[0]->AsString(), { C[1]->AsString(), C[2]->AsString(), FString() }), C[3]->AsBool());
	}
	const TArray<FString> Town = otg::names::Suggest({ TEXT("r11504361"), TEXT("TPC Colorado"), TEXT("2100 Tee Drive, Berthoud, Larimer County, Colorado") });
	TestTrue(TEXT("Four names from the town"), Town.Num() == 4 && Town[0] == TEXT("Berthoud Fairways"));
	TestEqual(TEXT("A listed course's own"), otg::names::Suggest({ TEXT("r3741806"), FString(), FString() })[0], FString(TEXT("Monterey Bluffs")));
	// a name changed in a course's files, and nothing else
	const FString Dir = FPaths::Combine(FPaths::ProjectIntermediateDir(), TEXT("BlockedNamesTest"));
	const FString Src = FPaths::Combine(Dir, TEXT("S")), Game = FPaths::Combine(Dir, TEXT("G")), SrcFile = FPaths::Combine(Src, TEXT("X"), TEXT("X.course.json")), Play = FPaths::Combine(Game, TEXT("play.json"));
	FFileHelper::SaveStringToFile(TEXT("{\n \"gkversion\": 3,\n \"CourseName\": \"Pebble \\\"Beach\\\"\",\n \"x\": 1.25}"), *SrcFile);
	FFileHelper::SaveStringToFile(TEXT("{\"version\":1,\"name\":\"Pebble Beach\",\"id\":\"X\",\"holes\":[{\"name\":\"One\"}]}"), *Play);
	FString Why, A, B;
	TestTrue(TEXT("Renamed"), otg::names::Rename(Src, TEXT("X"), Game, TEXT("Bob's \"Best\" 9"), Why));
	FFileHelper::LoadFileToString(A, *SrcFile);
	FFileHelper::LoadFileToString(B, *Play);
	TestEqual(TEXT("What it was built from"), A, FString(TEXT("{\n \"gkversion\": 3,\n \"CourseName\": \"Bob\\'s \\\"Best\\\" 9\",\n \"x\": 1.25}")).Replace(TEXT("\\'"), TEXT("'")));
	TestEqual(TEXT("The game's"), B, FString(TEXT("{\"version\":1,\"name\":\"Bob's \\\"Best\\\" 9\",\"id\":\"X\",\"holes\":[{\"name\":\"One\"}]}")));
	return true;
}
#endif
