#include "Round/OTGRoundGhost.h"
#include "Round/OTGRound.h"
#include "Camera/CameraActor.h"
#include "Course/OTGCourseData.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Tracer/OTGShotTracerComponent.h"
#include "UI/Hud/SOTGHud.h"

namespace
{
	otg::V3 GhostPoint(const FVector3f& P) { return {P.X,P.Y,P.Z}; }

	// M_Rain is an unlit translucent tint. Hold its UV at full coverage, so the
	// material's opacity slider controls the entire ball instead of a streak.
	void GhostSphere(UProceduralMeshComponent* Mesh)
	{
		TArray<FVector> V;
		TArray<int32> Tri;
		TArray<FVector2D> UV;
		for (int32 I=0; I<=12; ++I)
		{
			const double A = I*UE_DOUBLE_PI/12;
			for (int32 J=0; J<=20; ++J)
			{
				const double B = J*UE_DOUBLE_PI/10;
				V.Add(FVector(FMath::Sin(A)*FMath::Cos(B),FMath::Sin(A)*FMath::Sin(B),FMath::Cos(A))*2.135);
				UV.Add(FVector2D(.5,1));
				if (I && J)
				{
					const int32 K = V.Num()-1;
					Tri.Append({K-22,K-21,K,K-22,K,K-1});
				}
			}
		}
		Mesh->CreateMeshSection(0,V,Tri,{},UV,{}, {},false);
	}
}

bool FOTGRoundGhost::Visible() const
{
	return Active() && Pick.Options.bVisible && Pick.Options.Mode != otg::ghost::EMode::Score && !Round->Replay.bOn && !Round->Replay.bWatch;
}

bool FOTGRoundGhost::HasMarker() const
{
	return Visible() && (bFlying || (Played > 0 && Played < Shots.Num()));
}

bool FOTGRoundGhost::Waiting() const
{
	if (!Active() || Pick.Options.Mode != otg::ghost::EMode::Turns || Round->Replay.bOn) return false;
	const bool bDone = Round->Phase == AOTGRound::EPhase::Holed;
	if (!bDone && (Round->Phase != AOTGRound::EPhase::Ready || Round->Strokes == 0)) return false;
	return bFlying || (Shots.IsValidIndex(Played) && otg::ghost::Away(Played, Shots.Num(),
		Pick.Record->Shots[Shots[Played]].FromPin, Round->DistToPin(), bDone));
}

void FOTGRoundGhost::StartHole()
{
	ReturnCamera();
	Time = 0;
	Played = Before = 0;
	bFlying = false;
	Shots.Reset();
	const int32 H = Pick.Hole(Round->Hole().Number);
	for (int32 I=0; I<Pick.Record->Shots.Num(); ++I)
	{
		const auto& S = Pick.Record->Shots[I];
		if (S.Player == Pick.Player && S.Hole == H) Shots.Add(I);
	}
	if (Pick.Options.bWeather && !Round->bQuietStart)
	{
		auto& W = Round->Weather;
		W = FOTGWeather::Preset(Pick.Record->WeatherKey);
		W.bLive = W.bRelative = false;
		W.TempC = Pick.Record->TempC;
		W.WindMph = W.GustMph = Pick.Record->WindMph;
		if (Shots.Num())
		{
			const auto& S = Pick.Record->Shots[Shots[0]];
			if (S.bConditions)
			{
				W.WindMph = W.GustMph = S.WindMps/.44704;
				W.WindFromMet = S.WindFrom; W.TempC = S.TempC;
				W.Humidity = S.Humidity; W.PressureHpa = S.Pressure;
				W.RainMm = S.Rain; W.Cloud = S.Cloud; W.Fog = S.Fog; W.RecordedWet = S.Wet;
			}
		}
		Round->Scene.ApplyWeatherToScene();
	}
	if (!Ball.IsValid())
	{
		auto* B = NewObject<UProceduralMeshComponent>(Round);
		B->SetupAttachment(Round->GetRootComponent());
		B->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		B->SetCastShadow(false);
		B->SetVisibility(false);
		B->RegisterComponent();
		GhostSphere(B);
		Ball = B;
		auto* T = NewObject<UOTGShotTracerComponent>(Round);
		T->SetupAttachment(Round->GetRootComponent());
		T->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		T->SetCastShadow(false);
		T->RegisterComponent();
		Trail = T;
		if (auto* Base = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/OpenTeeGolf/Game/M_Rain.M_Rain")))
		{
			Material = UMaterialInstanceDynamic::Create(Base,Round);
			B->SetMaterial(0,Material.Get());
		}
		if (auto* Base = LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
		{
			LineMaterial = UMaterialInstanceDynamic::Create(Base,Round);
			T->SetMaterial(0,LineMaterial.Get());
			T->RibbonMaterial = LineMaterial.Get();
		}
	}
	Changed();
}

void FOTGRoundGhost::Changed()
{
	if (Material.IsValid())
	{
		Material->SetVectorParameterValue(TEXT("Tint"),Pick.Options.Ink()*1.6f);
		Material->SetScalarParameterValue(TEXT("Opacity"),Pick.Options.Opacity*.01f);
	}
	if (LineMaterial.IsValid()) LineMaterial->SetVectorParameterValue(TEXT("Color"),Pick.Options.Ink()*1.45f);
	if (Trail.IsValid()) Trail->Clear();
	if (Ball.IsValid()) Ball->SetVisibility(false);
	if (bFlying && Pick.Options.Mode == otg::ghost::EMode::Score) Finish();
	if (!Visible() || !Pick.Options.bFollow || Pick.Options.Mode != otg::ghost::EMode::Turns) ReturnCamera();
	if (Round->Hud) Round->Hud->SetTargetTags({});
	Standings();
}

void FOTGRoundGhost::Disable()
{
	ReturnCamera();
	Pick.Record.Reset();
	bFlying = false;
	if (Trail.IsValid()) Trail->Clear();
	if (Ball.IsValid()) Ball->SetVisibility(false);
	if (Round->Hud)
	{
		Round->Hud->SetTargetTags({});
		Round->Hud->SetStandings(FString(),{},FString());
		if (Round->bScorecard) Round->HudView.ShowScorecard(true);
	}
}

void AOTGRound::ToggleGhost()
{
	if (!Ghost.Active() || Ghost.Pick.Options.Mode == otg::ghost::EMode::Score) return;
	Ghost.Pick.Options.bVisible = !Ghost.Pick.Options.bVisible;
	Ghost.Changed();
	HudView.Toast(Ghost.Pick.Options.bVisible ? TEXT("Ghost visible") : TEXT("Ghost hidden"));
}

void FOTGRoundGhost::Strike()
{
	if (bFlying) Finish();
	Before = Played;
	if (!Shots.IsValidIndex(Played)) return;
	if (Pick.Options.Mode == otg::ghost::EMode::Together) Begin();
	else if (Pick.Options.Mode == otg::ghost::EMode::Score) ++Played;
}

void FOTGRoundGhost::Place()
{
	if (Shots.IsValidIndex(Played)) At = Pick.Record->Shots[Shots[Played]].Start;
	else if (Shots.Num()) At = Pick.Record->Shots[Shots.Last()].Rest;
}

void FOTGRoundGhost::Undo()
{
	ReturnCamera();
	bFlying = false;
	Played = Before;
	Place();
	Changed();
}

void FOTGRoundGhost::Begin()
{
	if (!Shots.IsValidIndex(Played)) return;
	Time = 0;
	bFlying = true;
	UE_LOG(LogTemp,Verbose,TEXT("Ghost: hole %d, swing %d of %d (%s)"),Round->Hole().Number,Played+1,Shots.Num(),*otg::ghost::Modes()[int32(Pick.Options.Mode)]);
	Place();
	Standings();
}

void FOTGRoundGhost::ReturnCamera()
{
	if (bFollowing && Round->Camera.Cam && !Round->Camera.bFreeView)
	{
		const auto& C = Round->Camera;
		C.Cam->SetActorLocationAndRotation(C.CamPos,(C.CamLookNow-C.CamPos).Rotation());
	}
	bFollowing = false;
}

void FOTGRoundGhost::Finish()
{
	if (!Shots.IsValidIndex(Played)) return;
	ReturnCamera();
	++Played;
	bFlying = false;
	Place();
	if (Trail.IsValid()) Trail->Clear();
	if (Ball.IsValid()) Ball->SetVisibility(false);
	if (Pick.Options.Mode == otg::ghost::EMode::Turns && !Waiting())
	{
		if (Round->Phase == AOTGRound::EPhase::Ready && !Round->bPaused) Round->TellLaunchMonitor(true);
		if (Round->Phase == AOTGRound::EPhase::Holed)
			Round->HudView.Banner(TEXT("Hole complete"),News(),2.5f);
	}
	Standings();
}

void FOTGRoundGhost::Tick(float Dt)
{
	if (Round->bPaused || Round->bHeld) return;
	if (Round->Replay.bOn || Round->Flyover.bOn)
	{
		if (Ball.IsValid()) Ball->SetVisibility(false);
		if (Trail.IsValid()) Trail->Clear();
		if (Round->Hud) Round->Hud->SetTargetTags({});
		bFollowing = false;
		return;
	}
	if (!bFlying && Waiting()) Begin();
	int32 Through = 0;
	if (bFlying)
	{
		const bool bTurns = Pick.Options.Mode == otg::ghost::EMode::Turns;
		Time += Dt * (bTurns ? Pick.Options.Speed : 1);
		const auto& S = Pick.Record->Shots[Shots[Played]];
		if ((!bTurns && (Round->Phase == AOTGRound::EPhase::Holed || Round->Phase == AOTGRound::EPhase::Done)) ||
			!otg::ghost::Position(S,Time,At,Through)) Finish();
	}
	Draw(Through);
}

void FOTGRoundGhost::Draw(int32 Through)
{
	if (!Ball.IsValid() || !Trail.IsValid() || !Visible()) return;
	Ball->SetVisibility(HasMarker());
	TArray<SOTGHud::FTargetTag> Tags;
	if (HasMarker())
	{
		const FVector W = Round->World(GhostPoint(At));
		auto& C = Round->Camera;
		FVector Eye = C.EyePos();
		const auto& S = Pick.Record->Shots[Shots[Played]];
		if (bFlying && Pick.Options.Mode == otg::ghost::EMode::Turns && Pick.Options.bFollow && C.Cam && !C.bFreeView && !Round->bScorecard)
		{
			const FVector Start = Round->World(GhostPoint(S.Start));
			const FVector Dir = (Round->World(GhostPoint(S.Rest))-Start).GetSafeNormal2D();
			const double Boom = S.IsPutt() ? 240 : 900;
			Eye = W - Dir*Boom + FVector(0,0,Boom*.48);
			C.Cam->SetActorLocationAndRotation(Eye,(W+Dir*100-Eye).Rotation());
			bFollowing = true;
		}
		const double Scale = FMath::Clamp(FVector::Dist(Eye,W)/1200.,1.,12.);
		Ball->SetWorldScale3D(FVector(Scale));
		Ball->SetWorldLocation(W+FVector(0,0,2.135*Scale));
		if (bFlying && Pick.Options.bTrail && !S.IsPutt())
		{
			TArray<FVector> Path;
			for (int32 I=0; I<=Through; ++I) Path.Add(Round->World(GhostPoint(S.Points[I])));
			// Fade also clips the tail of the ribbon. Keep the whole flight visible.
			Trail->Draw(Path,W,Eye);
		}
		if (!bFlying && Round->Hud && !Round->bScorecard)
		{
			FVector2D Px, Vp(1,1);
			if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(Vp);
			auto* PC = Round->GetWorld()->GetFirstPlayerController();
			if (PC && PC->ProjectWorldLocationToScreen(W,Px,true) && Vp.X > 1 && Px.X>0 && Px.X<Vp.X && Px.Y>0 && Px.Y<Vp.Y)
			{
				SOTGHud::FTargetTag Tag;
				Tag.Screen = Px*(Round->Hud->GetCachedGeometry().GetLocalSize().X/Vp.X);
				Tag.Yards = TEXT("Ghost  ·  ") + (S.IsPutt() ? Round->Putt(S.FromPin) : Round->Len(S.FromPin));
				Tags.Add(Tag);
			}
		}
	}
	if (Round->Hud) Round->Hud->SetTargetTags(Tags);
}
