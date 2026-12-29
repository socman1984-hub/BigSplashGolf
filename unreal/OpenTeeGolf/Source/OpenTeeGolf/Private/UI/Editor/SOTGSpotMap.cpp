// The little map of where the assistant thinks something goes (see SOTGSpotMap.h).

#include "UI/Editor/SOTGSpotMap.h"

#include "App/OTGHelperSubsystem.h"
#include "Course/OTGTextures.h"
#include "UI/OTGUi.h"
#include "Dom/JsonObject.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Engine/Engine.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Styling/CoreStyle.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Text/STextBlock.h"

using namespace otg::ui;

struct SOTGSpotMap::FState
{
	struct FSpot { FString Id, What, Why, Near, Answer; FVector2D P = FVector2D::ZeroVector; double Width = 1, Depth = 1, Facing = 0; bool bPlaced = false; };
	struct FHole { int32 N = 0; FVector2D Tee = FVector2D::ZeroVector, Green = FVector2D::ZeroVector; };
	FString CourseId, GameDir, Pick, Said, Sig;
	TArray<FSpot> Spots;
	TArray<FHole> Holes;
	bool bKnown = false, bMoving = false, bPhotoTried = false;
	// the photo: its north-west corner and its size, course metres
	TStrongObjectPtr<UTexture2D> Photo;
	TSharedPtr<FSlateBrush> Brush;
	double X0 = 0, Z1 = 0, SizeM = 0;
	FVector2D Shift = FVector2D::ZeroVector, Applied = FVector2D::ZeroVector;
	// the view: its middle, and pixels a metre
	FVector2D Mid = FVector2D::ZeroVector;
	double Scale = 2;

	const FSpot* Now() const
	{
		const FSpot* F = Spots.FindByPredicate([this](const FSpot& X) { return X.Id == Pick; });
		return F ? F : Spots.Num() ? &Spots[0] : nullptr;
	}
	void Frame(const FSpot& F, float InH)
	{
		// (room round it for what the player knows it by: at least 90 m up the map)
		Mid = F.P;
		Scale = InH / FMath::Max(90.0, 4 * FMath::Max(F.Width, F.Depth));
	}
	void LoadPhoto()
	{
		if (bPhotoTried || GameDir.IsEmpty()) return;
		bPhotoTried = true;
		auto Json = [this](const TCHAR* Name) {
			FString Text;
			TSharedPtr<FJsonObject> J;
			if (FFileHelper::LoadFileToString(Text, *FPaths::Combine(GameDir, Name))) FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J);
			return J;
		};
		const TSharedPtr<FJsonObject> J = Json(TEXT("course.json"));
		const TSharedPtr<FJsonObject>* O = nullptr;
		if (!J.IsValid() || !J->TryGetObjectField(TEXT("courseOrigin"), O) || !J->TryGetNumberField(TEXT("sizeMetres"), SizeM) || SizeM <= 0) return;
		(*O)->TryGetNumberField(TEXT("x"), X0);
		(*O)->TryGetNumberField(TEXT("z"), Z1);
		if (const TSharedPtr<FJsonObject> Sh = Json(TEXT("photo_shift.json")); Sh.IsValid()) { Sh->TryGetNumberField(TEXT("x"), Applied.X); Sh->TryGetNumberField(TEXT("z"), Applied.Y); }
		UTexture2D* T = otg::LoadTexture(FPaths::Combine(GameDir, TEXT("photo.jpg")), otg::ETexKind::Photo, 4096, GetTransientPackage());
		if (!T) return;
		Photo.Reset(T);
		Brush = MakeShared<FSlateBrush>();
		Brush->SetResourceObject(T);
		Brush->ImageSize = FVector2D(1024, 1024);
	}
};

namespace
{
	// (the course looked at last, for as long as a map shows it)
	TWeakPtr<SOTGSpotMap::FState> LastState;

	const TCHAR* Compass(double Deg)
	{
		static const TCHAR* Names[] = { TEXT("north"), TEXT("north-east"), TEXT("east"), TEXT("south-east"), TEXT("south"), TEXT("south-west"), TEXT("west"), TEXT("north-west") };
		return Names[((FMath::RoundToInt32(Deg / 45.0) % 8) + 8) % 8];
	}

	// The picture: the photo, the holes near, the outline and its front
	class SOTGSpotCanvas : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SOTGSpotCanvas) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&, TSharedPtr<SOTGSpotMap::FState> In, TFunction<void(const FVector2D&)> InPlace)
		{
			S = In; OnPlace = MoveTemp(InPlace);
			SetClipping(EWidgetClipping::ClipToBounds);
		}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(300, 200); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 L, const FWidgetStyle&, bool) const override
		{
			const FVector2D Size = G.GetLocalSize();
			auto At = [&](const FVector2D& P) { return FVector2D((P.X - S->Mid.X) * S->Scale + Size.X / 2, Size.Y / 2 - (P.Y - S->Mid.Y) * S->Scale); };
			auto Line = [&](int32 Layer, TArray<FVector2f> Pts, const FLinearColor& C, float Wd) { FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), MoveTemp(Pts), ESlateDrawEffect::None, C, true, Wd); };
			FSlateDrawElement::MakeBox(Out, L, G.ToPaintGeometry(), FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, FLinearColor(0.04f, 0.08f, 0.05f, 1.f));
			if (S->Brush.IsValid())
			{
				const FVector2D A = At(FVector2D(S->X0, S->Z1) + S->Shift - S->Applied);
				const double Px = S->SizeM * S->Scale;
				FSlateDrawElement::MakeBox(Out, L + 1, G.ToPaintGeometry(FVector2D(Px, Px), FSlateLayoutTransform(A)), S->Brush.Get(), ESlateDrawEffect::None, FLinearColor::White);
			}
			auto Words = [&](const FString& T, const FVector2D& P, const FLinearColor& C) {
				const FSlateFontInfo F = Font(11, "Bold");
				FSlateDrawElement::MakeText(Out, L + 5, G.ToPaintGeometry(FVector2D(400, 20), FSlateLayoutTransform(P + FVector2D(1, 1))), T, F, ESlateDrawEffect::None, FLinearColor(0, 0, 0, 0.9f));
				FSlateDrawElement::MakeText(Out, L + 6, G.ToPaintGeometry(FVector2D(400, 20), FSlateLayoutTransform(P)), T, F, ESlateDrawEffect::None, C);
			};
			for (const SOTGSpotMap::FState::FHole& Ho : S->Holes)
			{
				Words(FString::Printf(TEXT("%d green"), Ho.N), At(Ho.Green) - FVector2D(20, 8), FLinearColor::White);
				Words(FString::Printf(TEXT("%d tee"), Ho.N), At(Ho.Tee) - FVector2D(14, 8), FLinearColor(1, 1, 1, 0.75f));
			}
			const SOTGSpotMap::FState::FSpot* Now = S->Now();
			for (const SOTGSpotMap::FState::FSpot& Q : S->Spots)
			{
				const bool bOn = Now == &Q;
				const FLinearColor C = !bOn ? FLinearColor(1, 1, 1, 0.6f) : Q.Answer.IsEmpty() ? FLinearColor(1.f, 0.82f, 0.29f, 1.f) : FLinearColor(0.40f, 0.95f, 0.48f, 1.f);
				const double A = FMath::DegreesToRadians(Q.Facing);
				// (x east, z north: its front, and its right as you look at the front from inside)
				const FVector2D F(FMath::Sin(A), FMath::Cos(A)), R(F.Y, -F.X);
				// (never too small to see: 10 px a side at least)
				const double Hw = FMath::Max(Q.Width / 2, 5 / S->Scale), Hd = FMath::Max(Q.Depth / 2, 5 / S->Scale);
				const FVector2D K[4] = { Q.P + R * Hw + F * Hd, Q.P - R * Hw + F * Hd, Q.P - R * Hw - F * Hd, Q.P + R * Hw - F * Hd };
				TArray<FVector2f> Box;
				for (int32 i = 0; i < 5; i++) Box.Add(FVector2f(At(K[i % 4])));
				Line(L + 2, Box, FLinearColor(0, 0, 0, 0.8f), 5.f);
				Line(L + 3, Box, C, 2.5f);
				if (!bOn) continue;
				// the arrow out of its front
				const FVector2D From = At(Q.P + F * Hd), Dir(F.X, -F.Y), Side(-Dir.Y, Dir.X), Tip = From + Dir * 30;
				for (int32 Pass = 0; Pass < 2; Pass++)
				{
					const FLinearColor Cc = Pass ? C : FLinearColor(0, 0, 0, 0.8f);
					const float Wd = Pass ? 2.5f : 5.f;
					Line(L + 2 + Pass, { FVector2f(From), FVector2f(Tip) }, Cc, Wd);
					Line(L + 2 + Pass, { FVector2f(Tip - Dir * 10 + Side * 7), FVector2f(Tip), FVector2f(Tip - Dir * 10 - Side * 7) }, Cc, Wd);
				}
				Words(TEXT("Front"), Tip + Dir * 14 - FVector2D(16, 8), C);
			}
			// north is up, and how far 20 yards is
			Words(TEXT("N"), FVector2D(Size.X - 20, 4), FLinearColor::White);
			const double Yd = 20 * 0.9144 * S->Scale;
			if (Yd < Size.X * 0.7)
			{
				Line(L + 4, { FVector2f(10, Size.Y - 10), FVector2f(10 + Yd, Size.Y - 10) }, FLinearColor(0, 0, 0, 0.8f), 5.f);
				Line(L + 5, { FVector2f(10, Size.Y - 10), FVector2f(10 + Yd, Size.Y - 10) }, FLinearColor::White, 2.f);
				Words(TEXT("20 yards"), FVector2D(10, Size.Y - 30), FLinearColor::White);
			}
			return L + 6;
		}
		virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent& E) override
		{
			if (E.GetEffectingButton() != EKeys::LeftMouseButton && E.GetEffectingButton() != EKeys::RightMouseButton) return FReply::Unhandled();
			bDown = true; Moved = 0;
			return FReply::Handled().CaptureMouse(SharedThis(this));
		}
		virtual FReply OnMouseMove(const FGeometry& G, const FPointerEvent& E) override
		{
			if (!bDown || !HasMouseCapture()) return FReply::Unhandled();
			const FVector2D D = FVector2D(E.GetCursorDelta()) / G.Scale;
			Moved += D.Size();
			if (Moved > 4) S->Mid += FVector2D(-D.X, D.Y) / S->Scale;
			return FReply::Handled();
		}
		virtual FReply OnMouseButtonUp(const FGeometry& G, const FPointerEvent& E) override
		{
			if (!bDown) return FReply::Unhandled();
			bDown = false;
			if (Moved <= 4 && S->bMoving && E.GetEffectingButton() == EKeys::LeftMouseButton && OnPlace) OnPlace(World(G, E));
			return FReply::Handled().ReleaseMouseCapture();
		}
		virtual FReply OnMouseWheel(const FGeometry& G, const FPointerEvent& E) override
		{
			// (what's under the mouse stays there)
			const FVector2D Was = World(G, E);
			S->Scale = FMath::Clamp(S->Scale * FMath::Pow(1.2, double(E.GetWheelDelta())), 0.15, 20.0);
			S->Mid += Was - World(G, E);
			return FReply::Handled();
		}
		virtual FCursorReply OnCursorQuery(const FGeometry&, const FPointerEvent&) const override { return FCursorReply::Cursor(S->bMoving ? EMouseCursor::Crosshairs : EMouseCursor::GrabHand); }

	private:
		FVector2D World(const FGeometry& G, const FPointerEvent& E) const
		{
			const FVector2D P = FVector2D(G.AbsoluteToLocal(E.GetScreenSpacePosition())), Size = G.GetLocalSize();
			return FVector2D((P.X - Size.X / 2) / S->Scale + S->Mid.X, (Size.Y / 2 - P.Y) / S->Scale + S->Mid.Y);
		}
		TSharedPtr<SOTGSpotMap::FState> S;
		TFunction<void(const FVector2D&)> OnPlace;
		bool bDown = false;
		double Moved = 0;
	};
}

void SOTGSpotMap::Construct(const FArguments& Args)
{
	W = Args._Width; H = Args._Height; Helper = Args._Helper;
	S = LastState.Pin();
	if (!S.IsValid() || S->CourseId != Args._CourseId)
	{
		S = MakeShared<FState>();
		S->CourseId = Args._CourseId;
		LastState = S;
	}
	S->GameDir = Args._GameDir;
	Rebuild();
	Refresh();
	// (testing, -spottest: That's right, then moved by a click up and left of the map's middle, then turned;
	// each logged and photographed - Saved/Screenshots/spot_<n>.png - then the game closed)
	if (FParse::Param(FCommandLine::Get(), TEXT("spottest")))
		RegisterActiveTimer(3.f, FWidgetActiveTimerDelegate::CreateLambda([this, Step = 0](double, float) mutable {
			const FState::FSpot* Now = S->Now();
			if (!Now || !Canvas.IsValid()) return EActiveTimerReturnType::Continue;
			UE_LOG(LogTemp, Display, TEXT("spottest %d: %s at %.1f, %.1f facing %.1f, answer '%s'"), Step, *Now->What, Now->P.X, Now->P.Y, Now->Facing, *Now->Answer);
			if (GEngine) GEngine->Exec(nullptr, *FString::Printf(TEXT("OTG.Shot spot_%d"), Step));
			const double Turned = Now->Facing + 15;
			switch (Step++)
			{
			case 0: Post(TEXT("right")); break;
			case 1:
			{
				S->bMoving = true;
				const FGeometry& G = Canvas->GetCachedGeometry();
				const FVector2D P = FVector2D(G.LocalToAbsolute(G.GetLocalSize() * 0.25));
				auto Ev = [&]() { return FPointerEvent(0, P, P, TSet<FKey>{ EKeys::LeftMouseButton }, EKeys::LeftMouseButton, 0, FModifierKeysState()); };
				Canvas->OnMouseButtonDown(G, Ev()); Canvas->OnMouseButtonUp(G, Ev());
				break;
			}
			case 2: Post(TEXT("move"), nullptr, &Turned); break;
			case 3: break;   // (its picture taken as the frame ends)
			default: FPlatformMisc::RequestExit(false, TEXT("spottest")); return EActiveTimerReturnType::Stop;
			}
			return EActiveTimerReturnType::Continue;
		}));
	RegisterActiveTimer(4.f, FWidgetActiveTimerDelegate::CreateLambda([this](double, float) { Refresh(); return EActiveTimerReturnType::Continue; }));
}

void SOTGSpotMap::Refresh()
{
	UOTGHelperSubsystem* He = Helper.Get();
	if (!He || bAsking || S->CourseId.IsEmpty()) return;
	bAsking = true;
	TWeakPtr<SOTGSpotMap> Weak = SharedThis(this);
	He->Get(FString::Printf(TEXT("/api/courses/%s/assistant"), *S->CourseId), [Weak](int32 Code, TSharedPtr<FJsonValue> J, const FString&) {
		TSharedPtr<SOTGSpotMap> Self = Weak.Pin();
		if (!Self.IsValid()) return;
		Self->bAsking = false;
		if (Code != 200 || !J.IsValid() || J->Type != EJson::Object) return;
		FState& St = *Self->S;
		const TSharedPtr<FJsonObject> O = J->AsObject();
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		auto Pair = [](const TSharedPtr<FJsonObject>& Q, const TCHAR* Key, FVector2D& P) {
			const TArray<TSharedPtr<FJsonValue>>* V = nullptr;
			if (Q->TryGetArrayField(Key, V) && V->Num() == 2) P = FVector2D((*V)[0]->AsNumber(), (*V)[1]->AsNumber());
		};
		TArray<FState::FSpot> Spots;
		FString Sig = TEXT("known ");
		if (O->TryGetArrayField(TEXT("spots"), A))
			for (const TSharedPtr<FJsonValue>& V : *A)
			{
				const TSharedPtr<FJsonObject> Q = V.IsValid() && V->Type == EJson::Object ? V->AsObject() : nullptr;
				if (!Q.IsValid()) continue;
				FState::FSpot P;
				Q->TryGetStringField(TEXT("id"), P.Id);
				Q->TryGetStringField(TEXT("what"), P.What);
				Q->TryGetStringField(TEXT("why"), P.Why);
				Q->TryGetStringField(TEXT("near"), P.Near);
				Q->TryGetStringField(TEXT("answer"), P.Answer);
				Q->TryGetNumberField(TEXT("x"), P.P.X);
				Q->TryGetNumberField(TEXT("z"), P.P.Y);
				Q->TryGetNumberField(TEXT("width"), P.Width);
				Q->TryGetNumberField(TEXT("depth"), P.Depth);
				Q->TryGetNumberField(TEXT("facing"), P.Facing);
				Q->TryGetBoolField(TEXT("placed"), P.bPlaced);
				Sig += FString::Printf(TEXT("%s %.1f %.1f %.1f %s %d|"), *P.Id, P.P.X, P.P.Y, P.Facing, *P.Answer, P.bPlaced);
				Spots.Add(MoveTemp(P));
			}
		if (Sig == St.Sig) return;
		St.Sig = Sig;
		St.bKnown = true;
		St.Holes.Reset();
		if (O->TryGetArrayField(TEXT("holes"), A))
			for (const TSharedPtr<FJsonValue>& V : *A)
				if (V.IsValid() && V->Type == EJson::Object)
				{
					FState::FHole Ho;
					V->AsObject()->TryGetNumberField(TEXT("n"), Ho.N);
					Pair(V->AsObject(), TEXT("tee"), Ho.Tee);
					Pair(V->AsObject(), TEXT("green"), Ho.Green);
					St.Holes.Add(Ho);
				}
		Pair(O, TEXT("photoShift"), St.Shift);
		// (one marked since: shown at once)
		const bool bNew = Spots.Num() && !St.Spots.ContainsByPredicate([&](const FState::FSpot& X) { return X.Id == Spots[0].Id; });
		St.Spots = MoveTemp(Spots);
		if (St.Spots.Num()) St.LoadPhoto();
		if (bNew) { St.Pick = St.Spots[0].Id; St.Said.Reset(); St.bMoving = false; St.Frame(St.Spots[0], Self->H); }
		Self->Rebuild();
	});
}

void SOTGSpotMap::Post(const TCHAR* Do, const FVector2D* At, const double* Facing)
{
	UOTGHelperSubsystem* He = Helper.Get();
	const FState::FSpot* Now = S->Now();
	if (!He || !Now) return;
	const TSharedRef<FJsonObject> B = MakeShared<FJsonObject>();
	B->SetStringField(TEXT("id"), Now->Id);
	B->SetStringField(TEXT("do"), Do);
	if (At) { B->SetNumberField(TEXT("x"), At->X); B->SetNumberField(TEXT("z"), At->Y); }
	if (Facing) B->SetNumberField(TEXT("facing"), *Facing);
	FString Text;
	FJsonSerializer::Serialize(B, TJsonWriterFactory<>::Create(&Text));
	TWeakPtr<SOTGSpotMap> Weak = SharedThis(this);
	const bool bGone = FCString::Strcmp(Do, TEXT("remove")) == 0;
	He->Request(TEXT("POST"), FString::Printf(TEXT("/api/courses/%s/assistant/spot"), *S->CourseId), Text, [Weak, bGone](int32 Code, TSharedPtr<FJsonValue> J, const FString&) {
		TSharedPtr<SOTGSpotMap> Self = Weak.Pin();
		if (!Self.IsValid()) return;
		if (Code == 200) Self->S->Said = bGone ? TEXT("") : TEXT("Now tell Claude you've checked the spot, and it carries on.");
		else
		{
			FString Why;
			if (J.IsValid() && J->Type == EJson::Object) J->AsObject()->TryGetStringField(TEXT("error"), Why);
			Self->S->Said = TEXT("!") + (Why.IsEmpty() ? FString::Printf(TEXT("The course helper said %d"), Code) : Why);
		}
		Self->S->Sig.Reset();   // (drawn again whatever comes back)
		Self->Refresh();
	});
}

void SOTGSpotMap::Rebuild()
{
	auto Say = [this](const FString& T, int32 Size, const FLinearColor& C, bool bBold = false) -> TSharedRef<SWidget> {
		return SNew(STextBlock).Font(bBold ? Font(Size, "Bold") : Font(Size)).ColorAndOpacity(C).WrapTextAt(W).Text(FText::FromString(T));
	};
	const FState::FSpot* Now = S->Now();
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	if (!Now)
	{
		V->AddSlot().AutoHeight()[Say(S->bKnown ? TEXT("Nothing to check yet. When Claude has worked out where it goes, a little map of the spot shows here.") : TEXT("Asking the course helper..."), 13, Soft)];
		ChildSlot[V];
		return;
	}
	if (S->Spots.Num() > 1)
	{
		TArray<FString> Ids;
		for (const FState::FSpot& Q : S->Spots) Ids.Add(Q.Id);
		TWeakPtr<FState> Ws = S;
		V->AddSlot().AutoHeight().Padding(0, 0, 0, 6)[Dropdown(Ids, Now->Id,
			[Ws](const FString& I) { const TSharedPtr<FState> P = Ws.Pin(); const FState::FSpot* Q = P.IsValid() ? P->Spots.FindByPredicate([&](const FState::FSpot& X) { return X.Id == I; }) : nullptr; return Q ? Q->What : I; },
			[this](const FString& I) { S->Pick = I; S->Said.Reset(); S->bMoving = false; if (const FState::FSpot* Q = S->Now()) S->Frame(*Q, H); Rebuild(); }, 12)];
	}
	V->AddSlot().AutoHeight()[Say(Now->What, 14, Ink, true)];
	V->AddSlot().AutoHeight().Padding(0, 2, 0, 6)[Say(FString::Printf(TEXT("%s, its front facing %s"), *Now->Near, Compass(Now->Facing)), 12, Soft)];
	V->AddSlot().AutoHeight()
	[
		SNew(SBox).WidthOverride(W).HeightOverride(H)
		[SAssignNew(Canvas, SOTGSpotCanvas, S, [this](const FVector2D& P) { S->bMoving = false; Post(TEXT("move"), &P); })]
	];
	if (!Now->Why.IsEmpty()) V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Say(TEXT("Why there: ") + Now->Why, 12, Soft)];
	const FLinearColor Good(0.40f, 0.86f, 0.48f, 1.f);
	if (Now->bPlaced) V->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[Say(TEXT("It's on the course now. Load the course again to see it."), 12, Good, true)];
	else
	{
		const double Facing = Now->Facing;
		auto TurnBy = [this, Facing](double D) { const double F = Facing + D; Post(TEXT("move"), nullptr, &F); };
		V->AddSlot().AutoHeight().Padding(0, 8, 0, 0)
		[
			SNew(SWrapBox).PreferredSize(W)
			+ SWrapBox::Slot().Padding(0, 0, 6, 6)[Button(TEXT("That's right"), [this]() { S->bMoving = false; Post(TEXT("right")); }, 12, true)]
			+ SWrapBox::Slot().Padding(0, 0, 6, 6)[Button(S->bMoving ? TEXT("Cancel") : TEXT("Move it"), [this]() { S->bMoving = !S->bMoving; Rebuild(); }, 12, S->bMoving)]
			+ SWrapBox::Slot().Padding(0, 0, 6, 6)[Button(TEXT("Turn left"), [TurnBy]() { TurnBy(-15); }, 12)]
			+ SWrapBox::Slot().Padding(0, 0, 6, 6)[Button(TEXT("Turn right"), [TurnBy]() { TurnBy(15); }, 12)]
			+ SWrapBox::Slot()[Button(TEXT("Remove"), [this]() { S->bMoving = false; Post(TEXT("remove")); }, 12)]
		];
		const FString Line = S->bMoving ? FString(TEXT("Click the map where its middle goes.")) : !S->Said.IsEmpty() ? S->Said
			: Now->Answer == TEXT("right") ? FString(TEXT("You said this is right.")) : Now->Answer == TEXT("moved") ? FString(TEXT("You put it here.")) : FString(TEXT("Is this the place? Drag the map to look round, and use the mouse wheel to zoom."));
		const bool bBad = Line.StartsWith(TEXT("!"));
		V->AddSlot().AutoHeight().Padding(0, 2, 0, 0)[Say(bBad ? Line.Mid(1) : Line, 12, bBad ? Warn : S->bMoving ? Gold : Now->Answer.IsEmpty() ? Soft : Good, true)];
	}
	ChildSlot[V];
}
