// The course editor's AI assistant tab (see SOTGCourseEditor.h; the web editor's
// public/js/assistant-panel.js, the helper's lib/coursemcp.js and /api/courses/<id>/assistant).
// The player's own assistant changes the course's saved source through the helper; here the player
// sees what it did - each change listed and marked on the map, apart from what was there - takes a
// change set back, and, with "Ask me before each change", applies or skips each change first.
//
// The assistant changes the saved course, not the one open here: after its changes are applied or
// taken back the editor loads the source again (ReloadSource), and neither is done over changes not
// saved. Save won't write over changes the assistant made after the editor opened the course.

#include "UI/SOTGClaudeStart.h"
#include "UI/Editor/SOTGCourseEditor.h"
#include "UI/Editor/SOTGSpotMap.h"

#include "UI/OTGUi.h"
#include "Course/OTGTextures.h"
#include "Course/OTGCourseData.h"
#include "Course/OTGCourseSubsystem.h"
#include "App/OTGHelperSubsystem.h"
#include "World/OTGTreeDesign.h"
#include "Course/OTGQuickUpdate.h"
#include "Async/Async.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

using namespace otg::ui;

#include "UI/Editor/SOTGEditorShared.h"

namespace
{
	// (what a full export is needed for, when the assistant changed the course while the editor was shut)
	const TCHAR* AssistNeed = TEXT("your AI assistant's changes");

	FString AssistJsonText(const TSharedRef<FJsonObject>& O)
	{
		FString S;
		const TSharedRef<TJsonWriter<>> W = TJsonWriterFactory<>::Create(&S);
		FJsonSerializer::Serialize(O, W);
		return S;
	}

	// (a change set's time, here: 2026-12-20 15:20)
	FString AssistWhen(const FString& Iso)
	{
		FDateTime T;
		if (!FDateTime::ParseIso8601(*Iso, T)) return FString();
		T += FDateTime::Now() - FDateTime::UtcNow();
		return T.ToString(TEXT("%Y-%m-%d %H:%M"));
	}

	SOTGCourseEditor::FAssistItem AssistReadItem(const TSharedPtr<FJsonObject>& O)
	{
		SOTGCourseEditor::FAssistItem I;
		if (!O.IsValid()) return I;
		O->TryGetStringField(TEXT("id"), I.Id);
		O->TryGetStringField(TEXT("type"), I.Type);
		O->TryGetStringField(TEXT("text"), I.Text);
		O->TryGetStringField(TEXT("why"), I.Why);
		double X = 0, Z = 0;
		if (O->TryGetNumberField(TEXT("x"), X) && O->TryGetNumberField(TEXT("z"), Z)) { I.bAt = true; I.P = FVector2D(X, Z); }
		O->TryGetNumberField(TEXT("r"), I.R);
		O->TryGetStringArrayField(TEXT("photos"), I.Photos);
		O->TryGetStringField(TEXT("sure"), I.Sure);
		FString When;
		I.bKept = O->TryGetStringField(TEXT("kept"), When);
		I.bRemoved = O->TryGetStringField(TEXT("removed"), When);
		const TArray<TSharedPtr<FJsonValue>>* Pts = nullptr;
		if (O->TryGetArrayField(TEXT("pts"), Pts))
			for (const TSharedPtr<FJsonValue>& Q : *Pts)
			{
				const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
				if (Q.IsValid() && Q->TryGetArray(A) && A->Num() >= 2) I.Pts.Add(FVector2D((*A)[0]->AsNumber(), (*A)[1]->AsNumber()));
			}
		return I;
	}

	bool AssistTakesOut(const FString& Type) { return Type == TEXT("remove_trees") || Type == TEXT("clear_tall_grass"); }
	FString AssistCapital(const FString& S) { return S.Left(1).ToUpper() + S.Mid(1); }
}

FString SOTGCourseEditor::AssistSeenFile() const
{
	const FString F = FullNeedsFile();
	return F.IsEmpty() ? F : FPaths::Combine(FPaths::GetPath(F), TEXT("assistant_in_game.txt"));
}

// The game has the course as the editor has it: the assistant's change sets it holds, noted in the
// game's folder (compared when the editor next opens the course)
void SOTGCourseEditor::AssistInGame()
{
	// (told on the assistant's tab: FullNeeds is empty by now, so what there was is remembered by bAssistToGame)
	if (bAssistToGame) { bAssistReady = true; bAssistFailed = false; }
	bAssistToGame = false;
	const FString F = AssistSeenFile();
	if (!bAssistKnown || F.IsEmpty() || !FPaths::DirectoryExists(FPaths::GetPath(F))) return;
	FFileHelper::SaveStringToFile(AssistLoaded, *F);
}

void SOTGCourseEditor::AssistRead(const TSharedPtr<FJsonObject>& O)
{
	if (!O.IsValid()) return;
	bAssistApprove = false;
	O->TryGetBoolField(TEXT("approve"), bAssistApprove);
	AssistSets.Reset();
	AssistPending.Reset();
	FString Stamp, Sig = bAssistApprove ? TEXT("ask ") : TEXT("");
	const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
	if (O->TryGetArrayField(TEXT("sets"), L))
		for (const TSharedPtr<FJsonValue>& V : *L)
		{
			const TSharedPtr<FJsonObject> So = V.IsValid() && V->Type == EJson::Object ? V->AsObject() : nullptr;
			if (!So.IsValid()) continue;
			FAssistSet S;
			So->TryGetStringField(TEXT("id"), S.Id);
			So->TryGetStringField(TEXT("by"), S.By);
			So->TryGetStringField(TEXT("note"), S.Note);
			So->TryGetStringField(TEXT("at"), S.At);
			So->TryGetStringField(TEXT("undone"), S.Undone);
			So->TryGetStringField(TEXT("archived"), S.Archived);
			So->TryGetNumberField(TEXT("made"), S.Made);
			FString When;
			S.bLookKept = So->TryGetStringField(TEXT("lookKept"), When);
			S.bLookRemoved = So->TryGetStringField(TEXT("lookRemoved"), When);
			const TArray<TSharedPtr<FJsonValue>>* C = nullptr;
			if (So->TryGetArrayField(TEXT("changes"), C))
				for (const TSharedPtr<FJsonValue>& Q : *C)
					if (Q.IsValid() && Q->Type == EJson::Object) S.Changes.Add(AssistReadItem(Q->AsObject()));
			if (So->TryGetArrayField(TEXT("look"), C))
				for (const TSharedPtr<FJsonValue>& Q : *C)
					if (Q.IsValid() && Q->Type == EJson::String) S.Look.Add(Q->AsString());
			// (changes the player took out alter the saved course too: counted in)
			int32 Out = S.bLookRemoved ? 1 : 0;
			for (const FAssistItem& I : S.Changes) Out += I.bRemoved ? 1 : 0;
			Stamp += S.Id + (S.Undone.IsEmpty() ? TEXT("+") : TEXT("-")) + (Out ? FString::Printf(TEXT("%d "), Out) : FString(TEXT(" ")));
			AssistSets.Add(MoveTemp(S));
		}
	// (the survey, and the photos the findings name)
	AssistSurvey = FAssistSurvey();
	const TSharedPtr<FJsonObject>* Sv = nullptr;
	if (O->TryGetObjectField(TEXT("survey"), Sv))
	{
		(*Sv)->TryGetStringField(TEXT("state"), AssistSurvey.State);
		(*Sv)->TryGetStringField(TEXT("next"), AssistSurvey.Next);
		(*Sv)->TryGetNumberField(TEXT("done"), AssistSurvey.Done);
		(*Sv)->TryGetNumberField(TEXT("of"), AssistSurvey.Of);
		auto Each = [Sv](const TCHAR* Field, TFunctionRef<void(const TSharedPtr<FJsonObject>&)> Do) {
			const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
			if ((*Sv)->TryGetArrayField(Field, A))
				for (const TSharedPtr<FJsonValue>& V : *A) if (V.IsValid() && V->Type == EJson::Object) Do(V->AsObject());
		};
		Each(TEXT("areas"), [this](const TSharedPtr<FJsonObject>& A) { FString N, S; A->TryGetStringField(TEXT("area"), N); A->TryGetStringField(TEXT("summary"), S); AssistSurvey.Areas.Emplace(N, S); if (!A->HasField(TEXT("photos"))) AssistSurvey.NoPhoto.Add(N.StartsWith(TEXT("the grounds")) ? FString(TEXT("the grounds")) : N); });
		Each(TEXT("builds"), [this](const TSharedPtr<FJsonObject>& A) { FString N, How; A->TryGetStringField(TEXT("stands"), How); if (A->TryGetStringField(TEXT("what"), N)) AssistSurvey.Builds.Emplace(N, How); });
		Each(TEXT("notes"), [this](const TSharedPtr<FJsonObject>& A) {
			FAssistItem I = AssistReadItem(A);
			FString Area;
			if (A->TryGetStringField(TEXT("area"), Area) && Area.IsNumeric()) I.Text = FString::Printf(TEXT("Hole %s: %s"), *Area, *I.Text);
			AssistSurvey.Notes.Add(I);
		});
		Sig += FString::Printf(TEXT("survey %s %d/%d %d %d "), *AssistSurvey.State, AssistSurvey.Done, AssistSurvey.Of, AssistSurvey.Notes.Num(), AssistSurvey.Builds.Num());
		for (const TPair<FString, FString>& B : AssistSurvey.Builds) Sig += B.Value + TEXT(" ");
	}
	AssistPhotos.Reset();
	const TSharedPtr<FJsonObject>* Ph = nullptr;
	if (O->TryGetObjectField(TEXT("photos"), Ph))
		for (const auto& KV : (*Ph)->Values)
		{
			const TSharedPtr<FJsonObject> P = KV.Value.IsValid() && KV.Value->Type == EJson::Object ? KV.Value->AsObject() : nullptr;
			if (!P.IsValid()) continue;
			FAssistPhoto& A = AssistPhotos.Add(FString(*KV.Key));
			P->TryGetStringField(TEXT("file"), A.File); P->TryGetStringField(TEXT("caption"), A.Caption); P->TryGetStringField(TEXT("page"), A.Page);
			P->TryGetNumberField(TEXT("w"), A.W); P->TryGetNumberField(TEXT("h"), A.H);
		}
	WishCount = 0;
	WishParts.Reset();
	const TSharedPtr<FJsonObject>* Wl = nullptr;
	if (O->TryGetObjectField(TEXT("wishlist"), Wl))
	{
		(*Wl)->TryGetNumberField(TEXT("count"), WishCount);
		(*Wl)->TryGetStringArrayField(TEXT("parts"), WishParts);
	}
	if (O->TryGetArrayField(TEXT("pending"), L))
		for (const TSharedPtr<FJsonValue>& V : *L)
			if (V.IsValid() && V->Type == EJson::Object)
			{
				AssistPending.Add(AssistReadItem(V->AsObject()));
				Sig += AssistPending.Last().Id + TEXT(" ");
			}
	// (-editortestassistopen: the newest change set's list open, to see its changes)
	if (AssistSets.Num() && !AssistOpen.Num() && AssistSets[0].Archived.IsEmpty() && FParse::Param(FCommandLine::Get(), TEXT("editortestassistopen"))) AssistOpen.Add(AssistSets[0].Id);
	// (-editortestassistshow=N: the Nth change waiting shown, with its photos)
	if (int32 Nth = 0; AssistPicked.IsEmpty() && FParse::Value(FCommandLine::Get(), TEXT("editortestassistshow="), Nth) && AssistPending.IsValidIndex(Nth)) AssistPicked = AssistPending[Nth].Id;
	AssistStamp = Stamp;
	Sig += TEXT("| ") + Stamp;
	// (and what changes the list but not the course: a change kept, a set archived, the wish list -
	// else the tab isn't drawn again after Keep, Archive or Clear the list)
	for (const FAssistSet& S : AssistSets)
	{
		int32 Kept = S.bLookKept ? 1 : 0;
		for (const FAssistItem& I : S.Changes) Kept += I.bKept ? 1 : 0;
		if (Kept || !S.Archived.IsEmpty()) Sig += FString::Printf(TEXT(" %s:k%d%s"), *S.Id, Kept, S.Archived.IsEmpty() ? TEXT("") : TEXT("a"));
	}
	Sig += FString::Printf(TEXT(" | wish %d %u"), WishCount, GetTypeHash(FString::Join(WishParts, TEXT(""))));
	if (!bAssistKnown)
	{
		// (the first answer since the course was opened: what the source read then holds - and whether
		// the game has it. The assistant works on the saved source, so what it did while the editor was
		// shut is in none of the game's files until the course is rebuilt for the game)
		bAssistKnown = true;
		AssistLoaded = Stamp;
		// (-editortestclearwish: Clear the list pressed as the tab first hears from the helper, its dialog skipped)
		if (FParse::Param(FCommandLine::Get(), TEXT("editortestclearwish")))
			AssistPost(TEXT("wishlist"), MakeShared<FJsonObject>(), [this](TSharedPtr<FJsonObject>) { UE_LOG(LogTemp, Display, TEXT("editortest: wish list cleared")); AssistRefresh(); });
		const FString F = AssistSeenFile();
		FString Seen;
		if (!F.IsEmpty()) FFileHelper::LoadFileToString(Seen, *F);
		if (!F.IsEmpty() && Seen.TrimStartAndEnd() != Stamp.TrimStartAndEnd() && FPaths::FileExists(FPaths::Combine(FPaths::GetPath(F), TEXT("play.json"))) && !FullNeeds.Contains(AssistNeed))
		{
			TArray<FString> Needs = FullNeeds;
			Needs.Add(AssistNeed);
			SetFullNeeds(Needs);
			bAssistToGame = true;
			if (Status.IsEmpty()) Status = TEXT("Your AI assistant changed this course since it was last put in the game: Save puts its changes in. The AI assistant tab shows them.");
		}
	}
	if (Sig != AssistSig) { AssistSig = Sig; Changed(); }
}

void SOTGCourseEditor::AssistRefresh(TFunction<void()> Then)
{
	UOTGHelperSubsystem* H = Helper();
	if (!H) { if (Then) Then(); return; }
	bAssistBusy = true;
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	H->Get(FString::Printf(TEXT("/api/courses/%s/assistant"), *Id), [Weak, Then](int32 Code, TSharedPtr<FJsonValue> J, const FString&) {
		TSharedPtr<SOTGCourseEditor> Self = Weak.Pin();
		if (!Self.IsValid()) return;
		Self->bAssistBusy = false;
		// (a helper from before it had this answers 404: nothing known, nothing in the way)
		if (Code == 200 && J.IsValid() && J->Type == EJson::Object) Self->AssistRead(J->AsObject());
		if (Then) Then();
	});
}

void SOTGCourseEditor::AssistPost(const FString& What, const TSharedRef<FJsonObject>& Body, TFunction<void(TSharedPtr<FJsonObject>)> Then)
{
	UOTGHelperSubsystem* H = Helper();
	if (!H) return;
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	H->Request(TEXT("POST"), FString::Printf(TEXT("/api/courses/%s/assistant/%s"), *Id, *What), AssistJsonText(Body), [Weak, Then](int32 Code, TSharedPtr<FJsonValue> J, const FString&) {
		TSharedPtr<SOTGCourseEditor> Self = Weak.Pin();
		if (!Self.IsValid()) return;
		const TSharedPtr<FJsonObject> O = J.IsValid() && J->Type == EJson::Object ? J->AsObject() : nullptr;
		if (Code != 200)
		{
			FString Why;
			if (O.IsValid()) O->TryGetStringField(TEXT("error"), Why);
			Self->Status = Why.IsEmpty() ? FString::Printf(TEXT("The course helper said %d"), Code) : Why;
			Self->Changed();
			Self->AssistRefresh();
			return;
		}
		if (Then) Then(O);
	});
}

// The saved source read again, after the assistant's changes were applied or taken back (or made
// while the editor was open): what's in the game (Applied) stays as it was, so the next Save puts
// the difference in the game
// (Then: once it's read)
void SOTGCourseEditor::ReloadSource(const FString& Say, TFunction<void()> Then)
{
	UOTGHelperSubsystem* H = Helper();
	if (!H || !bLoaded) return;
	Status = TEXT("Loading the course again...");
	Changed();
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	H->LoadSource(Id, [Weak, Say, Then](TSharedPtr<FJsonObject> Course, TSharedPtr<FJsonObject> Real, const FString& Error) {
		TSharedPtr<SOTGCourseEditor> Self = Weak.Pin();
		if (!Self.IsValid()) return;
		FOTGCourseSource New;
		FString Why = Error;
		if (Why.IsEmpty()) New.Load(Self->Id, Course, Real, &Why);
		if (!Why.IsEmpty()) { Self->Status = TEXT("Couldn't load the course again: ") + Why; Self->Changed(); return; }
		// (the map's cart paths and car parks, given to a course with none of its own when it was
		// opened - LoadExtras - kept with it)
		for (const TCHAR* Kind : { TEXT("cartpath"), TEXT("parking") })
		{
			const bool bPath = FCString::Strcmp(Kind, TEXT("cartpath")) == 0;
			bool& bKnown = bPath ? New.bPathsKnown : New.bParkingKnown;
			if (bKnown || !(bPath ? Self->Src.bPathsKnown : Self->Src.bParkingKnown)) continue;
			for (const FOTGSourceShape& S : Self->Src.Shapes) if (S.Kind == Kind) New.Shapes.Add(S);
			bKnown = true;
		}
		Self->Src = New;
		Self->Saved = New;
		Self->bDirty = false;
		// (what it put straight in the game's folder - trees' kinds, models put up - read again, and the game
		// reads the course afresh. Buildings placed here and not saved yet stay)
		const bool bOwnStruct = !Self->Struct.Same(Self->StructSaved);
		const FOTGStructures Mine = Self->Struct, MineSaved = Self->StructSaved;
		if (UGameInstance* G = GI()) if (UOTGCourseSubsystem* C = G->GetSubsystem<UOTGCourseSubsystem>()) C->LastExport = nullptr;
		Self->LoadDesigns();
		if (bOwnStruct) { Self->Struct = Mine; Self->StructSaved = MineSaved; }
		Self->UndoStack.Reset();
		Self->ClearPick();
		Self->FindShape = INDEX_NONE;
		Self->HoleI = FMath::Clamp(Self->HoleI, 0, FMath::Max(0, Self->Src.Holes.Num() - 1));
		Self->bAssistToGame = true;
		Self->bAssistReady = Self->bAssistFailed = false;
		Self->bHistKnown = false;
		Self->Status = Say;
		Self->Changed();
		Self->AssistRefresh([Weak, Then]() {
			if (TSharedPtr<SOTGCourseEditor> S2 = Weak.Pin()) { S2->AssistLoaded = S2->AssistStamp; S2->Changed(); if (Then) Then(); }
		});
	});
}

// A photo a finding names, read from the course's source folder the first time it's shown (null: not there)
TSharedPtr<FSlateBrush> SOTGCourseEditor::AssistPhotoBrush(const FString& PhotoId)
{
	if (const TSharedPtr<FSlateBrush>* Had = AssistPhotoBrushes.Find(PhotoId)) return *Had;
	const FAssistPhoto* A = AssistPhotos.Find(PhotoId);
	UOTGHelperSubsystem* H = Helper();
	if (!A || !H || A->File.IsEmpty() || A->File != FPaths::GetCleanFilename(A->File)) return nullptr;
	TSharedPtr<FSlateBrush> B;
	if (UTexture2D* T = otg::LoadTexture(FPaths::Combine(H->SourcesDir(), Id, Id + TEXT(".sat"), TEXT("refs"), A->File), otg::ETexKind::Photo, 1024, GetTransientPackage()))
	{
		AssistPhotoTex.Emplace(T);
		B = MakeShared<FSlateBrush>();
		B->SetResourceObject(T);
		B->ImageSize = FVector2D(T->GetSizeX(), T->GetSizeY());
		B->DrawAs = ESlateBrushDrawType::Image;
	}
	AssistPhotoBrushes.Add(PhotoId, B);
	return B;
}

// (the course as it was last saved)
void SOTGCourseEditor::DropOwn()
{
	Src = Saved;
	Struct = StructSaved;
	UndoStack.Reset();
	ClearPick();
	HoleI = FMath::Clamp(HoleI, 0, FMath::Max(0, Src.Holes.Num() - 1));
	bDirty = false;
	Changed();
}

void SOTGCourseEditor::WithOwnSaved(const FString& Do, TFunction<void()> Then)
{
	Settle();
	if (!bDirty) { Then(); return; }
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	ShowDialog(TEXT("You have changes of your own"), TEXT("They aren't saved yet. What should happen to them?"), ChangeList(),
		{ { FString::Printf(TEXT("Save mine and %s"), *Do), [Weak, Then]() { if (TSharedPtr<SOTGCourseEditor> S = Weak.Pin()) S->Save(0, false, Then); } },
		{ FString::Printf(TEXT("Drop mine and %s"), *Do), [Weak, Then]() {
			if (TSharedPtr<SOTGCourseEditor> S = Weak.Pin()) { S->DropOwn(); Then(); }
		} }, { TEXT("Cancel"), nullptr } });
}

void SOTGCourseEditor::AssistDecide(const TArray<FString>& Ids, bool bApply)
{
	if (!Ids.Num()) return;
	// (a yes to a building to model changes nothing on the course)
	const bool bBuilds = !Ids.ContainsByPredicate([this](const FString& I) { return !AssistPending.ContainsByPredicate([&I](const FAssistItem& P) { return P.Id == I && P.Type == TEXT("build"); }); });
	if (bApply && !bBuilds) Settle();
	if (bApply && bDirty && !bBuilds) { WithOwnSaved(TEXT("apply"), [this, Ids]() { AssistDecide(Ids, true); }); return; }
	TArray<TSharedPtr<FJsonValue>> Answers;
	for (const FString& I : Ids)
	{
		const TSharedRef<FJsonObject> A = MakeShared<FJsonObject>();
		A->SetStringField(TEXT("id"), I);
		A->SetStringField(TEXT("do"), bApply ? TEXT("apply") : TEXT("skip"));
		Answers.Add(MakeShared<FJsonValueObject>(A));
	}
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetArrayField(TEXT("answers"), Answers);
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	AssistPost(TEXT("decide"), Body, [Weak, bApply](TSharedPtr<FJsonObject> O) {
		TSharedPtr<SOTGCourseEditor> Self = Weak.Pin();
		if (!Self.IsValid()) return;
		int32 Applied = 0, Agreed = 0;
		const TArray<TSharedPtr<FJsonValue>>* Left = nullptr;
		if (O.IsValid()) { O->TryGetNumberField(TEXT("applied"), Applied); O->TryGetNumberField(TEXT("agreed"), Agreed); O->TryGetArrayField(TEXT("left"), Left); }
		const int32 NLeft = Left ? Left->Num() : 0;
		if (bApply && Applied > 0)
		{
			Self->ReloadSource(FString::Printf(TEXT("%d change%s applied%s. Now press Save: it puts %s in the game."), Applied, Applied == 1 ? TEXT("") : TEXT("s"),
				NLeft ? *FString::Printf(TEXT(" (%d no longer fit the course)"), NLeft) : TEXT(""), Applied == 1 ? TEXT("it") : TEXT("them")));
			Self->SideScrollTab = -1;   // (to the top, where what to do next is)
			return;
		}
		Self->Status = Agreed > 0 ? TEXT("Noted. Press Build with Claude below to have it built.") : bApply ? TEXT("Nothing applied: they no longer fit the course.") : TEXT("Skipped.");
		Self->Changed();
		Self->AssistRefresh();
	});
}

void SOTGCourseEditor::AssistUndo(const FString& SetId)
{
	const int32 At = AssistSets.IndexOfByPredicate([&](const FAssistSet& S) { return S.Id == SetId; });
	if (!AssistSets.IsValidIndex(At) || !AssistSets[At].Undone.IsEmpty()) return;
	Settle();
	if (bDirty) { WithOwnSaved(TEXT("go on"), [this, SetId]() { AssistUndo(SetId); }); return; }
	// (newest first: taking one back takes back those made after it too)
	int32 Later = 0;
	for (int32 i = 0; i < At; i++) Later += AssistSets[i].Undone.IsEmpty() ? 1 : 0;
	const FAssistSet& S = AssistSets[At];
	TArray<FString> Lines;
	for (const FString& T : S.Look) Lines.Add(TEXT("The course's look: ") + T);
	for (const FAssistItem& I : S.Changes) { if (Lines.Num() >= 14) { Lines.Add(FString::Printf(TEXT("... and %d more"), S.Made - Lines.Num())); break; } Lines.Add(AssistCapital(I.Text)); }
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	const FString TheId = SetId;
	ShowDialog(TEXT("Take these changes back?"), S.Note.IsEmpty() ? FString(TEXT("The course goes back to how it was before your assistant made them:")) : S.Note, Lines,
		{ { TEXT("Take back"), [Weak, TheId]() {
			TSharedPtr<SOTGCourseEditor> Self = Weak.Pin();
			if (!Self.IsValid()) return;
			const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
			Body->SetStringField(TEXT("id"), TheId);
			Self->AssistPost(TEXT("undo"), Body, [Weak](TSharedPtr<FJsonObject>) {
				if (TSharedPtr<SOTGCourseEditor> S2 = Weak.Pin()) S2->ReloadSource(TEXT("Taken back. Save puts the course in the game as it is now."));
			});
		} }, { TEXT("Cancel"), nullptr } },
		Later ? FString::Printf(TEXT("This also takes back the %d change set%s your assistant made after it."), Later, Later == 1 ? TEXT("") : TEXT("s")) : FString());
}

void SOTGCourseEditor::AssistOne(const FString& SetId, int32 Index, bool bKeep)
{
	if (!bKeep) Settle();
	if (!bKeep && bDirty) { WithOwnSaved(TEXT("remove this"), [this, SetId, Index]() { AssistOne(SetId, Index, false); }); return; }
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("set"), SetId);
	if (Index == AssistLook) Body->SetStringField(TEXT("change"), TEXT("look"));
	else if (Index == AssistAll) Body->SetStringField(TEXT("change"), TEXT("all"));
	else Body->SetNumberField(TEXT("change"), Index);
	Body->SetStringField(TEXT("do"), bKeep ? TEXT("keep") : TEXT("remove"));
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	AssistPost(TEXT("one"), Body, [Weak, bKeep](TSharedPtr<FJsonObject>) {
		TSharedPtr<SOTGCourseEditor> S = Weak.Pin();
		if (!S.IsValid()) return;
		// (kept: only the list changes; removed: the saved course did, so it's read again)
		if (bKeep) S->AssistRefresh();
		else S->ReloadSource(TEXT("Removed. Save puts the course in the game as it is now."));
	});
}

int32 SOTGCourseEditor::PutRocksInGame()
{
	if (!bLevelKnown || GameDir.IsEmpty()) return 0;
	// (as the game's folder has it now: an assistant may have changed trees in it since it was read here)
	Design = FOTGTreeDesign::Load(GameDir);
	const int32 Was = Design.Rocks.FilterByPredicate([](const FOTGRockEdit& E) { return E.bSource; }).Num();
	if (!Was && !Src.Rocks.Num() && !Design.Beds.Num() && !Src.Beds.Num() && !Design.Straw.Num() && !Src.Straw.Num()) return 0;
	Design.Rocks.RemoveAll([](const FOTGRockEdit& E) { return E.bSource; });
	for (const FOTGCourseSource::FRock& R : Src.Rocks)
	{
		FOTGRockEdit& E = Design.Rocks.AddDefaulted_GetRef();
		E.X = R.P.X - LevelX0; E.Z = LevelZ1 - R.P.Y;
		E.bAdded = true; E.bSource = true;
		E.Size = FMath::Clamp(R.Size, FOTGRockEdit::SizeLo, FOTGRockEdit::SizeHi);
		E.Model = FOTGTreeDesign::RockModels().Contains(R.Look) ? R.Look : FString();
		E.Lift = R.Lift; E.Face = R.Face;
	}
	// (and the planting, the assistant's and the player's own, and the pine straw)
	Design.Straw = Src.Straw;
	for (FOTGGrassStroke& S : Design.Straw) for (FVector2D& P : S.Pts) P = FVector2D(P.X - LevelX0, LevelZ1 - P.Y);
	Design.Beds = Src.Beds;
	for (FOTGBed& B : Design.Beds) for (FOTGBed::FPlant& P : B.Plants) { P.X -= LevelX0; P.Z = LevelZ1 - P.Z; }
	if (!Design.Save(GameDir)) { UE_LOG(LogTemp, Warning, TEXT("Couldn't save the assistant's rocks for the game")); return 0; }
	UE_LOG(LogTemp, Display, TEXT("Course editor: %d rocks your assistant laid put in the game (was %d), %d plants and %d strokes of pine straw"), Src.Rocks.Num(), Was, Src.PlantCount(), Src.Straw.Num());
	return Src.Rocks.Num();
}

void SOTGCourseEditor::AssistArchive(const FString& SetId, bool bOn)
{
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("id"), SetId);
	Body->SetBoolField(TEXT("on"), bOn);
	TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
	AssistPost(TEXT("archive"), Body, [Weak](TSharedPtr<FJsonObject>) { if (TSharedPtr<SOTGCourseEditor> S = Weak.Pin()) S->AssistRefresh(); });
}

void SOTGCourseEditor::AssistShow(const FAssistItem& I, const FString& Key)
{
	AssistPicked = Key;
	if (I.bAt && Canvas.IsValid())
	{
		if (I.Pts.Num() >= 3) Canvas->Fit(I.Pts, 40);
		else Canvas->Fit({ I.P }, FMath::Max(40.0, I.R * 2.5));
	}
	Changed();
}

// (each few seconds while the editor's open: what the assistant has done since - the tab's lists,
// and whether the course open here is out of date)
void SOTGCourseEditor::AssistPulse()
{
	if (!bLoaded || bAssistBusy || FPlatformTime::Seconds() < AssistNext) return;
	AssistNext = FPlatformTime::Seconds() + (Tab == AssistTab ? 4.0 : 15.0);
	AssistRefresh();
}

// What to do now: where the assistant's changes are on their way into the game, and the next thing to press
TSharedPtr<SWidget> SOTGCourseEditor::AssistNow(int32 NWait, int32 NModel)
{
	const bool bBusy = bQuicking || bExporting, bToGame = bAssistToGame || FullNeeds.Contains(AssistNeed);
	if (!NWait && !bBusy && !bToGame && !bAssistReady) return nullptr;
	if (bBusy && !bToGame) return nullptr;   // (the player's own save)
	const int32 At = bBusy ? 2 : NWait ? 0 : bToGame ? 1 : 3;
	const FLinearColor Done(0.40f, 0.86f, 0.48f, 1.f);
	TSharedRef<SVerticalBox> P = SNew(SVerticalBox);
	auto Step = [&](int32 N, const FString& Name, const FString& Say) {
		const bool bHere = N == At, bPast = N < At;
		P->AddSlot().AutoHeight().Padding(0, 3)[SNew(STextBlock).Font(Font(bHere ? 14 : 12, bHere ? "Bold" : "Regular")).ColorAndOpacity(bHere ? FSlateColor(Gold) : bPast ? FSlateColor(Done) : FSlateColor(Soft))
			.WrapTextAt(400.f).Text(FText::FromString(FString::Printf(TEXT("%d. %s%s"), N + 1, *Name, bPast ? TEXT(": done") : TEXT(""))))];
		if (bHere && !Say.IsEmpty()) P->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Ink).WrapTextAt(400.f).Text(FText::FromString(Say))];
	};
	const FString Count = FString::Printf(TEXT("%d change%s"), NWait, NWait == 1 ? TEXT("") : TEXT("s"));
	Step(0, TEXT("Choose what you want"), FString::Printf(TEXT("%s from your assistant wait%s below. Press Apply on those you want and Skip on the rest. Show points one out on the map, with its photo.%s"), *Count, NWait == 1 ? TEXT("s") : TEXT(""),
		bToGame ? TEXT(" What you've applied already isn't in the game until you save.") : TEXT("")));
	Step(1, TEXT("Save"), bAssistFailed ? TEXT("The last try didn't work: the reason is at the top. Save tries again.") : TEXT("The changes are on the course here, but not in the game yet. Save puts them in."));
	if (At == 1) P->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 0, 0, 8)[Button(TEXT("Save"), [this]() { if (!bQuicking && !bExporting) AskSave(0); }, 14, true)];
	Step(2, TEXT("Wait for the game to take them in"), bExporting ? FString::Printf(TEXT("The course is being rebuilt in the background: %s. You can close the editor or play another course meanwhile. How far it is shows at the top."), *FullTime()) : FString(TEXT("This takes a few seconds.")));
	Step(3, TEXT("Play it"), TEXT("It worked: the changes are in the game. Close the editor and play the course to see them. If you don't like one, press Remove on it under What it changed, then Save again."));
	if (At == 3)
		P->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 0, 0, 4)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Close the editor"), [this]() { AskClose(); }, 13, true)]
			+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("OK"), [this]() { bAssistReady = false; Changed(); }, 13)]
		];
	// (what's left besides)
	int32 ToBuild = 0;
	for (const TPair<FString, FString>& B : AssistSurvey.Builds) ToBuild += B.Value == TEXT("to build");
	TArray<FString> Also;
	if (NModel) Also.Add(FString::Printf(TEXT("%d thing%s to model in Blender wait%s for your yes or no."), NModel, NModel == 1 ? TEXT("") : TEXT("s"), NModel == 1 ? TEXT("s") : TEXT("")));
	if (ToBuild) Also.Add(FString::Printf(TEXT("%d thing%s you said yes to still %s to be built: Build with Claude, below."), ToBuild, ToBuild == 1 ? TEXT("") : TEXT("s"), ToBuild == 1 ? TEXT("has") : TEXT("have")));
	if (const int32 Left = WishCount + AssistSurvey.Notes.Num(); Left && At != 0) Also.Add(FString::Printf(TEXT("%d thing%s on the wish list: Claude can do most of them, further down."), Left, Left == 1 ? TEXT("") : TEXT("s")));
	if (Also.Num()) P->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Soft).WrapTextAt(400.f).Text(FText::FromString(TEXT("Also: ") + FString::Join(Also, TEXT(" "))))];
	return Section(TEXT("What to do now"), P);
}

TSharedRef<SWidget> SOTGCourseEditor::AssistantPanel()
{
	const FLinearColor Made(1.f, 0.37f, 0.82f, 1.f), Gone(1.f, 0.35f, 0.28f, 1.f), Waits(1.f, 0.82f, 0.29f, 1.f);
	auto Wrap = [](const FString& S, int32 Size, const FSlateColor& C, bool bBold, float At) -> TSharedRef<SWidget> {
		return SNew(STextBlock).Font(bBold ? Font(Size, "Bold") : Font(Size)).ColorAndOpacity(C).WrapTextAt(At).Text(FText::FromString(S));
	};
	// One change: a dot in its colour, what it is and why, and its buttons
	// (SetId and Index: a change made, which the player can keep or remove; empty: waiting, or nothing to decide)
	auto ItemRow = [this, &Wrap](const FAssistItem& I, const FString& Key, const FLinearColor& Dot, bool bWaiting, const FString& SetId = FString(), int32 Index = 0) -> TSharedRef<SWidget> {
		const bool bDecide = !SetId.IsEmpty(), bOut = I.bRemoved;
		const float W = bWaiting ? 190.f : 310.f;
		TSharedRef<SVerticalBox> Words = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Wrap((bOut ? TEXT("Removed: ") : TEXT("")) + AssistCapital(I.Text), 12, bOut ? FSlateColor(Soft) : AssistPicked == Key ? FSlateColor(Gold) : FSlateColor(Ink), false, W)];
		if (!I.Why.IsEmpty()) Words->AddSlot().AutoHeight()[Wrap(I.Why, 11, FSlateColor(Soft), false, W)];
		if (!I.Sure.IsEmpty() || I.Photos.Contains(TEXT("aerial")))
		{
			const FString How = I.Sure == TEXT("high") ? TEXT("Sure of it") : I.Sure == TEXT("medium") ? TEXT("Fairly sure") : I.Sure == TEXT("low") ? TEXT("Not sure") : TEXT("");
			const FString From = I.Photos.Contains(TEXT("aerial")) ? TEXT("seen in the aerial photo") : TEXT("");
			Words->AddSlot().AutoHeight()[Wrap(AssistCapital(How + (!How.IsEmpty() && !From.IsEmpty() ? TEXT(", ") : TEXT("")) + From), 11, FSlateColor(I.Sure == TEXT("low") ? Warn : Soft), true, W)];
		}
		if (bDecide && I.bKept) Words->AddSlot().AutoHeight()[Wrap(TEXT("Kept"), 11, FSlateColor(FLinearColor(0.40f, 0.86f, 0.48f, 1.f)), true, W)];
		// (keep or remove: on a line under the words, the panel being narrow)
		if (bDecide && !I.bKept && !bOut)
			Words->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 4, 0, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Keep"), [this, SetId, Index]() { AssistOne(SetId, Index, true); }, 11, true)]
				+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Remove"), [this, SetId, Index]() { AssistOne(SetId, Index, false); }, 11)]
			];
		TSharedRef<SHorizontalBox> R = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 4, 6, 0)
			[SNew(SBox).WidthOverride(10).HeightOverride(10)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(FSlateColor(bOut ? FLinearColor(0.45f, 0.48f, 0.46f, 1.f) : Dot))]]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Words];
		const FAssistItem Copy = I;
		const bool bPhoto = I.Photos.ContainsByPredicate([this](const FString& P) { return AssistPhotos.Contains(P); });
		if ((I.bAt || bPhoto) && !bOut) R->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 0, 0)[Button(TEXT("Show"), [this, Copy, Key]() { AssistShow(Copy, Key); }, 11, AssistPicked == Key)];
		if (bWaiting)
		{
			const FString TheId = I.Id;
			const bool bBuild = I.Type == TEXT("build");
			R->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 0, 0)[Button(bBuild ? TEXT("Yes") : TEXT("Apply"), [this, TheId]() { AssistDecide({ TheId }, true); }, 11)];
			R->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 0, 0)[Button(bBuild ? TEXT("No") : TEXT("Skip"), [this, TheId]() { AssistDecide({ TheId }, false); }, 11)];
		}
		// (a model made for the course: its picture is there without asking)
		const bool bModel = bWaiting && I.Photos.Num() && I.Photos[0].StartsWith(TEXT("model_")), bPicked = AssistPicked == Key;
		if (!bPhoto || bOut || (!bPicked && !bModel)) return R;
		// (shown: the photos it was seen in, under it)
		TSharedRef<SVerticalBox> With = SNew(SVerticalBox) + SVerticalBox::Slot().AutoHeight()[R];
		for (const FString& P : I.Photos)
		{
			const FAssistPhoto* A = AssistPhotos.Find(P);
			if (!A || (!bPicked && !P.StartsWith(TEXT("model_")))) continue;
			const TSharedPtr<FSlateBrush> B = AssistPhotoBrush(P);
			const float PW = 380.f, PH = B.IsValid() && B->ImageSize.X > 0 ? FMath::Min(300.f, PW * B->ImageSize.Y / B->ImageSize.X) : 0.f;
			if (PH > 0) With->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 6, 0, 0)[SNew(SBox).WidthOverride(PH * B->ImageSize.X / B->ImageSize.Y).HeightOverride(PH)[SNew(SImage).Image(B.Get())]];
			else With->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Wrap(TEXT("Its photo couldn't be read."), 11, FSlateColor(Warn), false, PW)];
			if (!A->Caption.IsEmpty()) With->AddSlot().AutoHeight()[Wrap(A->Caption, 11, FSlateColor(Soft), false, PW)];
			const FString Page = A->Page;
			if (Page.StartsWith(TEXT("https://")) || Page.StartsWith(TEXT("http://")))
				With->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 2, 0, 4)[Button(TEXT("Open the page it's from"), [Page]() { FPlatformProcess::LaunchURL(*Page, nullptr, nullptr); }, 11)];
		}
		return With;
	};

	TSharedRef<SVerticalBox> Out = SNew(SVerticalBox);

	// ---- waiting for the player (buildings to model apart: a yes there changes nothing on the course yet)
	TArray<FString> All, Sure;
	int32 NBuild = 0;
	for (const FAssistItem& I : AssistPending)
	{
		if (I.Type == TEXT("build")) { NBuild++; continue; }
		All.Add(I.Id);
		if (I.Sure == TEXT("high")) Sure.Add(I.Id);
	}
	if (const TSharedPtr<SWidget> Now = AssistNow(All.Num(), NBuild)) Out->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Now.ToSharedRef()];
	if (All.Num())
	{
		TSharedRef<SVerticalBox> P = SNew(SVerticalBox);
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(FString::Printf(TEXT("Apply all %d"), All.Num()), [this, All]() { AssistDecide(All, true); }, 12, true)];
		if (Sure.Num() && Sure.Num() < All.Num()) Row->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[Button(FString::Printf(TEXT("Only the %d it's sure of"), Sure.Num()), [this, Sure]() { AssistDecide(Sure, true); }, 12)];
		Row->AddSlot().AutoWidth()[Button(TEXT("Skip them all"), [this, All]() { AssistDecide(All, false); }, 12)];
		P->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Row];
		int32 Shown = 0;
		for (const FAssistItem& I : AssistPending)
		{
			if (I.Type == TEXT("build")) continue;
			if (Shown++ >= 60) break;
			P->AddSlot().AutoHeight().Padding(0, 3)[ItemRow(I, I.Id, Waits, true)];
		}
		if (All.Num() > 60) P->AddSlot().AutoHeight().Padding(0, 2)[Note(FString::Printf(TEXT("... and %d more: apply or skip those above and they come up."), All.Num() - 60))];
		Out->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Section(FString::Printf(TEXT("Waiting for you (%d)"), All.Num()), P)];
	}
	if (NBuild)
	{
		TSharedRef<SVerticalBox> P = SNew(SVerticalBox);
		P->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Note(TEXT("Your assistant could model these in Blender from the photos. Yes puts one on the list to build. You start that yourself, and you see each model before it goes on the course."))];
		for (const FAssistItem& I : AssistPending) if (I.Type == TEXT("build")) P->AddSlot().AutoHeight().Padding(0, 3)[ItemRow(I, I.Id, Waits, true)];
		Out->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Section(FString::Printf(TEXT("To model in Blender (%d)"), NBuild), P)];
	}

	// ---- what the player said yes to: how each stands, and building the rest
	if (AssistSurvey.Builds.Num())
	{
		TSharedRef<SVerticalBox> P = SNew(SVerticalBox);
		int32 ToBuild = 0, NotUp = 0;
		for (const TPair<FString, FString>& B : AssistSurvey.Builds)
		{
			const bool bTo = B.Value == TEXT("to build"), bNot = B.Value == TEXT("not up");
			ToBuild += bTo; NotUp += bNot;
			const FString How = bTo ? TEXT("to build") : bNot ? TEXT("built, not on the course") : B.Value == TEXT("waiting") ? TEXT("built, waiting for you") : TEXT("on the course");
			P->AddSlot().AutoHeight().Padding(0, 2)[Wrap(AssistCapital(B.Key) + TEXT(": ") + How, 12, B.Value == TEXT("up") ? FSlateColor(FLinearColor(0.40f, 0.86f, 0.48f, 1.f)) : FSlateColor(Ink), false, 400.f)];
		}
		if (!AssistModels.IsValid())
		{
			AssistModels = SNew(SOTGClaudeStart).Models(true);
			// (testing: -claudemodeltest presses the button, -claudemodelconnect says yes to setting it up)
			if (FParse::Param(FCommandLine::Get(), TEXT("claudemodeltest"))) AssistModels->Press();
			else if (FParse::Param(FCommandLine::Get(), TEXT("claudemodelconnect"))) AssistModels->Connect();
		}
		AssistModels->SetCourse(bLoaded ? Src.Name : Id);
		if (ToBuild)
		{
			P->AddSlot().AutoHeight().Padding(0, 6, 0, 8)[Note(TEXT("Claude models these in Blender on this computer, one at a time, from the photos. It uses your own Claude plan. You see a picture of each before it goes on the course."))];
			P->AddSlot().AutoHeight()[AssistModels.ToSharedRef()];
		}
		if (NotUp) P->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Note(TEXT("You skipped a model or took it down. Tell Claude what to change and it builds it again, or ask it to take it off this list."))];
		Out->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Section(TEXT("Building in Blender"), P)];
	}

	// ---- a survey against photos of the real course: how far it is, and what only the player can put right
	if (!AssistSurvey.State.IsEmpty() && AssistSurvey.State != TEXT("none"))
	{
		TSharedRef<SVerticalBox> P = SNew(SVerticalBox);
		const bool bGoing = AssistSurvey.State == TEXT("going");
		P->AddSlot().AutoHeight()[Wrap(FString::Printf(TEXT("%d of %d areas gone over."), AssistSurvey.Done, AssistSurvey.Of), 12, FSlateColor(Ink), true, 400.f)];
		if (bGoing) P->AddSlot().AutoHeight()[Note(FString::Printf(TEXT("Next: %s. If your assistant has stopped, ask it to go on with the survey: it carries on from there. Until the survey ends, every change it makes waits for you."), *AssistSurvey.Next))];
		if (AssistSurvey.NoPhoto.Num()) P->AddSlot().AutoHeight()[Note(TEXT("No photo to compare with: ") + FString::Join(AssistSurvey.NoPhoto, TEXT(", ")) + TEXT("."))];
		if (AssistSurvey.Areas.Num())
			P->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 6, 0, 0)[Button(bAssistAreas ? TEXT("Hide what it found") : TEXT("What it found on each"), [this]() { bAssistAreas = !bAssistAreas; Changed(); }, 11, bAssistAreas)];
		if (bAssistAreas)
			for (const TPair<FString, FString>& A : AssistSurvey.Areas) P->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Wrap(AssistCapital(A.Key) + TEXT(": ") + A.Value, 11, FSlateColor(Soft), false, 400.f)];
		if (AssistSurvey.Notes.Num())
		{
			P->AddSlot().AutoHeight().Padding(0, 10, 0, 2)[Wrap(TEXT("For you to put right"), 13, FSlateColor(Ink), true, 400.f)];
			P->AddSlot().AutoHeight()[Note(TEXT("What your assistant saw and didn't change. Do these with Claude, just below, has it try again."))];
			for (int32 n = 0; n < AssistSurvey.Notes.Num(); n++) P->AddSlot().AutoHeight().Padding(0, 3)[ItemRow(AssistSurvey.Notes[n], FString::Printf(TEXT("note:%d"), n), Waits, false)];
		}
		Out->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Section(TEXT("Survey against photos"), P)];
	}

	// ---- the wish list: what the assistant saw that the game can't build yet, to paste in the Discord
	{
		TSharedRef<SVerticalBox> Wv = SNew(SVerticalBox);
		if (WishCount || AssistSurvey.Notes.Num())
		{
			if (!AssistWishes.IsValid())
			{
				AssistWishes = SNew(SOTGClaudeStart).Wishes(true);
				// (testing: -claudewishtest presses the button)
				if (FParse::Param(FCommandLine::Get(), TEXT("claudewishtest"))) AssistWishes->Press();
			}
			AssistWishes->SetCourse(bLoaded ? Src.Name : Id);
			Wv->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[AssistWishes.ToSharedRef()];
		}
		if (!WishCount)
			Wv->AddSlot().AutoHeight()[Note(TEXT("Nothing yet. When your assistant sees something in a photo it can't put on the course, it's listed here."))];
		else
		{
			Wv->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Note(TEXT("Things your assistant saw and couldn't put on the course. Most it can now: press Do these with Claude. For the rest, copy the list and paste it in the Big Splash Golf Discord, so the developers know what to add."))];
			// (as it will read there, less Discord's ** for bold)
			for (int32 n = 0; n < WishParts.Num(); n++)
			{
				FString Shown = WishParts[n].Replace(TEXT("**"), TEXT(""));
				if (Shown.Len() > 1600) Shown = Shown.Left(1600) + TEXT("...");
				Wv->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Box(Wrap(Shown, 11, FSlateColor(Ink), false, 380.f), FMargin(8, 6), Solid)];
			}
			TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
			for (int32 n = 0; n < WishParts.Num(); n++)
			{
				const FString Part = WishParts[n];
				const FString Label = WishParts.Num() == 1 ? FString(TEXT("Copy for Discord")) : FString::Printf(TEXT("Copy part %d of %d"), n + 1, WishParts.Num());
				const int32 Of = WishParts.Num(), N = n + 1;
				Row->AddSlot().AutoWidth().Padding(0, 0, 6, 0)[Button(Label, [this, Part, N, Of]() {
					FPlatformApplicationMisc::ClipboardCopy(*Part);
					WishNote = Of == 1 ? TEXT("Copied. Paste it in the Big Splash Golf Discord (the Join the Discord button, top right).")
						: FString::Printf(TEXT("Copied part %d of %d. Paste it in the Discord as its own message, then copy the next."), N, Of);
					Changed();
				}, 11, true)];
			}
			Row->AddSlot().AutoWidth()[Button(TEXT("Clear the list"), [this]() {
				ShowDialog(TEXT("Clear the wish list?"), TEXT("Once you've posted it: the list starts again empty. Your assistant adds to it as it finds more."), {},
					{ { TEXT("Clear it"), [this]() { WishNote.Reset(); AssistPost(TEXT("wishlist"), MakeShared<FJsonObject>(), [this](TSharedPtr<FJsonObject>) { AssistRefresh(); }); } }, { TEXT("Cancel"), nullptr } });
			}, 11)];
			Wv->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 2, 0, 0)[Row];
			if (!WishNote.IsEmpty()) Wv->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Wrap(WishNote, 12, FSlateColor(FLinearColor(0.40f, 0.86f, 0.48f, 1.f)), true, 380.f)];
		}
		Out->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Section(WishCount ? FString::Printf(TEXT("Wish list (%d)"), WishCount) : FString(TEXT("Wish list")), Wv)];
	}

	// ---- the whole course compared with photos, started from here
	{
		if (!AssistStart.IsValid())
		{
			AssistStart = SNew(SOTGClaudeStart);
			// (testing: -claudestarttest presses the button, -claudestartconnect says yes to connecting)
			if (FParse::Param(FCommandLine::Get(), TEXT("claudestarttest"))) AssistStart->Press();
			else if (FParse::Param(FCommandLine::Get(), TEXT("claudestartconnect"))) AssistStart->Connect();
		}
		AssistStart->SetCourse(bLoaded ? Src.Name : Id);
		const bool bGoing = AssistSurvey.State == TEXT("going");
		AssistStart->SetGoing(bGoing);
		TSharedRef<SVerticalBox> S = SNew(SVerticalBox);
		S->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Note(bGoing ? TEXT("Claude goes on with the survey from where it stopped.")
			: TEXT("Claude looks for photos of the real course on the web, compares every hole, and lists here what it would change: trees, buildings, fences, bridges, car parks, rocks, rock walls and the flowers and shrubs planted round them, sea cliffs, and the outlines of greens, fairways and bunkers. Nothing changes until you say yes. It uses your own Claude plan, and a whole course uses a lot of it: if it reaches your limit, go on later. What it looks at is sent to Anthropic."))];
		S->AddSlot().AutoHeight()[AssistStart.ToSharedRef()];
		Out->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Section(TEXT("Compare with photos of the real course"), S)];
	}

	// ---- what it is, and the two switches
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight()[Note(TEXT("An AI assistant of your own (Claude Code, Claude Desktop, Codex) can work on this course from its own app, on your own subscription: trees, tall grass, buildings, fences, bridges, water, the outlines of greens and bunkers, the course's look. Connect it with the steps below."))];
	V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[Check(TEXT("Ask me before each change"), bAssistApprove, [this](bool b) {
		bAssistApprove = b;
		const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
		Body->SetBoolField(TEXT("on"), b);
		TWeakPtr<SOTGCourseEditor> Weak = SharedThis(this);
		AssistPost(TEXT("approve"), Body, [Weak](TSharedPtr<FJsonObject>) { if (TSharedPtr<SOTGCourseEditor> S = Weak.Pin()) S->AssistRefresh(); });
		Changed();
	})];
	V->AddSlot().AutoHeight()[Note(TEXT("Ticked: its changes wait here for you to apply or skip, and nothing changes until you do. Not ticked: it changes the course itself, and you can take any of it back below."))];
	V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[Check(TEXT("Mark its changes on the map"), bAssistMarks, [this](bool b) { bAssistMarks = b; Changed(); })];
	V->AddSlot().AutoHeight()[Note(TEXT("While this tab is open. Pink: what it added or changed. Red: where it took something out. Yellow: waiting for you."))];
	if (AssistStale())
	{
		V->AddSlot().AutoHeight().Padding(0, 10, 0, 4)[Wrap(TEXT("Your assistant has changed this course since you opened it here. Load it again to see the changes and to save."), 12, FSlateColor(Warn), true, 400.f)];
		V->AddSlot().AutoHeight().HAlign(HAlign_Left)[Button(TEXT("Load it again"), [this]() {
			if (!bDirty) { ReloadSource(TEXT("Loaded again, with your assistant's changes. Save puts them in the game.")); return; }
			ShowDialog(TEXT("Load the course again?"), TEXT("Your changes here that aren't saved are lost. (Saving them instead would write over what your assistant did.)"), ChangeList(),
				{ { TEXT("Load it again"), [this]() { ReloadSource(TEXT("Loaded again, with your assistant's changes. Save puts them in the game.")); } }, { TEXT("Cancel"), nullptr } });
		}, 12, true)];
	}
	Out->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Section(TEXT("Your AI assistant"), V)];

	// ---- how to connect it and ask it, with what to paste (the main menu's How to has the same,
	// a step at a time): first while it hasn't changed this course, last once it has
	TSharedRef<SVerticalBox> K = SNew(SVerticalBox);
	{
		const FLinearColor Done(0.40f, 0.86f, 0.48f, 1.f);
		const FString Name = bLoaded ? Src.Name : Id;
		auto Copy = [this](int32 What, const FString& For) {
			UOTGHelperSubsystem* H = Helper();
			const FString T = H ? H->AssistantSetupText(What, For) : FString();
			if (T.IsEmpty()) AssistCopied = TEXT("!This copy of the game has no assistant tools: update the game.");
			else
			{
				FPlatformApplicationMisc::ClipboardCopy(*T);
				AssistCopied = What == 0 ? TEXT("Copied the command. Open PowerShell (Start menu, type PowerShell), right-click in it to paste, and press Enter. You only do this once.")
					: What == 1 ? TEXT("Copied the settings. In Claude Desktop: Settings, Developer, Edit Config. Paste them into that file (if it already has mcpServers, put the bigsplashgolf part inside it), save it, then quit and reopen Claude Desktop.")
					: TEXT("Copied the request. Paste it into your assistant and send it. For Claude Code: in PowerShell type claude and press Enter, then paste.");
			}
			Changed();
		};
		auto Step = [&](int32 N, const FString& Title) {
			K->AddSlot().AutoHeight().Padding(0, N == 1 ? 0 : 10, 0, 4)[Wrap(FString::Printf(TEXT("%d. %s"), N, *Title), 13, FSlateColor(Ink), true, 400.f)];
		};
		Step(1, TEXT("Connect it (once)"));
		K->AddSlot().AutoHeight().Padding(0, 0, 0, 4)[Note(TEXT("Claude Code: copy the command and run it in PowerShell. Claude Desktop: copy the settings into its config file."))];
		K->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 0, 0, 4)[Button(TEXT("Copy the command (Claude Code)"), [Copy]() { Copy(0, FString()); }, 12, true)];
		K->AddSlot().AutoHeight().HAlign(HAlign_Left)[Button(TEXT("Copy the settings (Claude Desktop)"), [Copy]() { Copy(1, FString()); }, 12)];
		Step(2, TEXT("Ask it to work on this course"));
		K->AddSlot().AutoHeight().HAlign(HAlign_Left)[Button(TEXT("Copy a request for this course"), [Copy, Name]() { Copy(2, Name); }, 12, true)];
		K->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Note(TEXT("Or ask in your own words: one hole, only the trees, a photo you found."))];
		K->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 8, 0, 0)[Button(TEXT("Copy a request to survey it"), [Copy, Name]() { Copy(5, Name); }, 12)];
		K->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Note(TEXT("It looks for photos of the real course on the web, compares every hole, and lists what differs here for you to apply or skip. Nothing changes until you do. What it looks at is sent to the assistant's maker."))];
		if (!AssistCopied.IsEmpty())
		{
			const bool bBad = AssistCopied.StartsWith(TEXT("!"));
			K->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[Wrap(bBad ? AssistCopied.Mid(1) : AssistCopied, 12, FSlateColor(bBad ? Warn : Done), true, 400.f)];
		}
		Step(3, TEXT("See what it did"));
		K->AddSlot().AutoHeight()[Note(TEXT("Its changes are listed under What it changed and ringed on the map. If this editor is open while it works, press Load it again when asked. Save puts the changes in the game."))];
	}
	const bool bConnectFirst = !AssistSets.Num() && !AssistPending.Num();
	if (bConnectFirst) Out->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Section(TEXT("Connect your assistant"), K)];

	// ---- something in the player's photos built in Blender and put up here (How to has every step)
	{
		const FString Name = bLoaded ? Src.Name : Id;
		TSharedRef<SVerticalBox> Ph = SNew(SVerticalBox);
		Ph->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Note(TEXT("Claude can turn photos of a real clubhouse, barn or sign into a 3D model and put it on this course. It needs Blender, which is free, connected to Claude as well as the game: the guide shows how."))];
		Ph->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 0, 0, 8)[Button(TEXT("Open the guide"), [this]() { if (OnPhotosGuide) OnPhotosGuide(); else FPlatformProcess::LaunchURL(TEXT("https://bigsplashgolf.com/course-guide.html#photos"), nullptr, nullptr); }, 12)];
		Ph->AddSlot().AutoHeight()[Note(TEXT("What it is, and where it stands:"))];
		Ph->AddSlot().AutoHeight().Padding(0, 2, 0, 6)
		[
			SNew(SEditableTextBox).Font(Font(12)).Text(FText::FromString(PhotoThing))
			.HintText(FText::FromString(TEXT("the red barn left of the 7th green")))
			.OnTextChanged_Lambda([this](const FText& T) { PhotoThing = T.ToString(); })
		];
		// (one that has a photos folder already, to do again)
		if (TArray<FString> Before = UOTGHelperSubsystem::AssistantPhotoThings(Name); Before.Num())
			Ph->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Dropdown(Before, FString(), [](const FString& I) { return I.IsEmpty() ? FString(TEXT("Or pick one you have photos for")) : I; },
				[this](const FString& I) { PhotoThing = I; PhotoCopied.Reset(); Changed(); }, 12)];
		Ph->AddSlot().AutoHeight().HAlign(HAlign_Left)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[Button(TEXT("Copy the request"), [this, Name]() {
				if (PhotoThing.TrimStartAndEnd().IsEmpty()) { PhotoCopied = TEXT("Type what it is first."); Changed(); return; }
				UOTGHelperSubsystem* H = Helper();
				const FString T = H ? H->AssistantSetupText(4, Name, PhotoThing) : FString();
				if (!T.IsEmpty()) FPlatformApplicationMisc::ClipboardCopy(*T);
				PhotoCopied = T.IsEmpty() ? TEXT("Couldn't copy it: the course helper isn't running.") : UOTGHelperSubsystem::AssistantPhotosCopied(Name, PhotoThing);
				Changed();
			}, 12, true)]
			+ SHorizontalBox::Slot().AutoWidth()[Button(TEXT("Open its photos folder"), [this, Name]() {
				if (PhotoThing.TrimStartAndEnd().IsEmpty()) PhotoCopied = TEXT("Type what it is first: its photos get a folder of their own.");
				else { PhotoCopied.Reset(); UOTGHelperSubsystem::OpenAssistantPhotos(Name, PhotoThing); }
				Changed();
			}, 12)]
		];
		Ph->AddSlot().AutoHeight().Padding(0, 4, 0, 0)[Note(TEXT("Each thing has a photos folder of its own, and Claude Code looks only in that one. For Claude Desktop, attach them to the message. Load the course again to see the model."))];
		if (!PhotoCopied.IsEmpty()) Ph->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Wrap(PhotoCopied, 12, FSlateColor(PhotoCopied.StartsWith(TEXT("Copied")) ? FLinearColor(0.40f, 0.86f, 0.48f, 1.f) : Warn), true, 400.f)];
		// (where Claude thinks it goes, to check before it's built)
		Ph->AddSlot().AutoHeight().Padding(0, 12, 0, 6)[Wrap(TEXT("Where Claude thinks it goes"), 13, FSlateColor(Ink), true, 400.f)];
		Ph->AddSlot().AutoHeight()[SNew(SOTGSpotMap).CourseId(Id).GameDir(GameDir).Helper(Helper()).Width(400).Height(260)];
		Out->AddSlot().AutoHeight().Padding(0, 0, 0, 8)[Section(TEXT("Build something from your photos"), Ph)];
	}

	// ---- what it changed, a change set at a time, newest first
	TSharedRef<SVerticalBox> C = SNew(SVerticalBox);
	int32 NArchived = 0, NUndoneShown = 0;
	for (const FAssistSet& S : AssistSets)
	{
		NArchived += S.Archived.IsEmpty() ? 0 : 1;
		NUndoneShown += (!S.Undone.IsEmpty() && S.Archived.IsEmpty()) ? 1 : 0;
	}
	if (!AssistSets.Num()) C->AddSlot().AutoHeight()[Note(bAssistKnown ? TEXT("Your assistant hasn't changed this course yet.") : TEXT("Asking the course helper..."))];
	else if (NArchived == AssistSets.Num() && !bAssistShowArchived) C->AddSlot().AutoHeight()[Note(TEXT("Every change set is archived."))];
	// (the sets taken back put away at once: they change nothing any more)
	if (NUndoneShown > 1)
		C->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 0, 0, 4)[Button(FString::Printf(TEXT("Archive the %d taken back"), NUndoneShown), [this]() { AssistArchive(TEXT("undone"), true); }, 11)];
	for (const FAssistSet& S : AssistSets)
	{
		const bool bArchived = !S.Archived.IsEmpty();
		if (bArchived && !bAssistShowArchived) continue;
		const bool bOpen = AssistOpen.Contains(S.Id), bUndone = !S.Undone.IsEmpty();
		const FString SetId = S.Id;
		const int32 NList = S.Changes.Num() + S.Look.Num();
		// (its buttons in a column beside the note: the panel is narrow)
		TSharedRef<SVerticalBox> Btns = SNew(SVerticalBox);
		auto AddBtn = [&Btns](TSharedRef<SWidget> B) { Btns->AddSlot().AutoHeight().HAlign(HAlign_Fill).Padding(0, 0, 0, 4)[B]; };
		AddBtn(Button(bOpen ? TEXT("Hide") : TEXT("List"), [this, SetId]() {
			if (AssistOpen.Contains(SetId)) AssistOpen.Remove(SetId); else AssistOpen.Add(SetId);
			Changed(); }, 11, bOpen));
		TSharedRef<SHorizontalBox> Head = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[Wrap(S.Note.IsEmpty() ? FString(TEXT("No note")) : S.Note, 12, bUndone || bArchived ? FSlateColor(Soft) : FSlateColor(Ink), true, 250.f)]
				+ SVerticalBox::Slot().AutoHeight()[Wrap(FString::Printf(TEXT("%d change%s, %s, %s%s%s"), S.Made, S.Made == 1 ? TEXT("") : TEXT("s"), *S.By, *AssistWhen(S.At), bUndone ? TEXT(" - taken back") : TEXT(""), bArchived ? TEXT(" - archived") : TEXT("")), 11, FSlateColor(Soft), false, 250.f)]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 0, 0)[SNew(SBox).MinDesiredWidth(84)[Btns]];
		int32 Open = (S.Look.Num() && !S.bLookKept && !S.bLookRemoved) ? 1 : 0;
		for (const FAssistItem& I : S.Changes) Open += (!I.bKept && !I.bRemoved) ? 1 : 0;
		if (!bUndone) AddBtn(Button(TEXT("Take back"), [this, SetId]() { AssistUndo(SetId); }, 11));
		AddBtn(Button(bArchived ? TEXT("Unarchive") : TEXT("Archive"), [this, SetId, bArchived]() { AssistArchive(SetId, !bArchived); }, 11));
		C->AddSlot().AutoHeight().Padding(0, 4)[Head];
		if (!bUndone && bOpen && Open > 1)
			C->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(10, 0, 0, 4)[Button(FString::Printf(TEXT("Keep all %d left"), Open), [this, SetId]() { AssistOne(SetId, AssistAll, true); }, 11)];
		if (!bOpen) continue;
		// (one row for the look: it's kept or taken back as one)
		if (S.Look.Num())
		{
			FAssistItem I;
			I.Text = TEXT("The course's look: ") + FString::Join(S.Look, TEXT("; "));
			I.bKept = S.bLookKept; I.bRemoved = S.bLookRemoved;
			C->AddSlot().AutoHeight().Padding(10, 2, 0, 2)[ItemRow(I, FString(), Made, false, bUndone ? FString() : S.Id, AssistLook)];
		}
		const int32 Shown = FMath::Min(S.Changes.Num(), 60);
		for (int32 k = 0; k < Shown; k++)
			C->AddSlot().AutoHeight().Padding(10, 2, 0, 2)[ItemRow(S.Changes[k], FString::Printf(TEXT("%s:%d"), *S.Id, k), AssistTakesOut(S.Changes[k].Type) ? Gone : Made, false, bUndone ? FString() : S.Id, k)];
		if (S.Changes.Num() > Shown) C->AddSlot().AutoHeight().Padding(10, 2, 0, 2)[Note(FString::Printf(TEXT("... and %d more, all marked on the map."), S.Changes.Num() - Shown))];
		if (!NList) C->AddSlot().AutoHeight().Padding(10, 2, 0, 2)[Note(TEXT("Made before the game kept each change: nothing to list."))];
	}
	if (NArchived)
		C->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 6, 0, 0)[Button(bAssistShowArchived ? TEXT("Hide archived") : FString::Printf(TEXT("Show archived (%d)"), NArchived), [this]() { bAssistShowArchived = !bAssistShowArchived; Changed(); }, 11, bAssistShowArchived)];
	Out->AddSlot().AutoHeight()[Section(TEXT("What it changed"), C)];

	if (!bConnectFirst) Out->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[Section(TEXT("Connect your assistant"), K)];
	return Out;
}
