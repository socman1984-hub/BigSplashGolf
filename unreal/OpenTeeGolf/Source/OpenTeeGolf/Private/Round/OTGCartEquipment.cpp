#include "Round/OTGCartEquipment.h"
#include "Components/SpotLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace otg::cart
{
	void FHardware::AddPost(AActor& Owner,const FVector& Base)
	{
		auto* Post=NewObject<UProceduralMeshComponent>(&Owner);
		Post->SetCanEverAffectNavigation(false);
		Post->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Post->SetCullDistance(15000.f);
		Post->SetWorldLocation(Base);
		Post->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/BigSplashCars/Materials/M_BS_ChargePost.M_BS_ChargePost")));
		TArray<FVector> P,N;
		TArray<FLinearColor> C;
		TArray<int32> I;
		// Each face gets its own normal so the edges read at a distance.
		auto Face=[&](FVector A,FVector B,FVector D,FLinearColor Color)
		{
			const int32 K=P.Num();
			const FVector Normal=(D^B).GetSafeNormal();
			P.Append({A,A+B,A+D,A+B+D});
			for (int32 J=0;J<4;++J) { C.Add(Color); N.Add(Normal); }
			I.Append({K,K+1,K+2,K+2,K+1,K+3});
		};
		auto Box=[&](FVector O,FVector Size,FLinearColor Color)
		{
			const FVector X(Size.X,0.,0.),Y(0.,Size.Y,0.),Z(0.,0.,Size.Z);
			const FVector A=O-Size*.5;
			Face(A,X,Y,Color); Face(A+Z,Y,X,Color);
			Face(A,Y,Z,Color); Face(A+X,Z,Y,Color);
			Face(A,Z,X,Color); Face(A+Y,X,Z,Color);
		};
		const FLinearColor Dark(.016f,.025f,.03f,0.f), Green(.015f,.23f,.12f,0.f), Glow(.16f,1.f,.47f,1.f);
		Box({0,0,0},{56,56,16},{.21f,.22f,.23f,0.f});
		Box({0,0,12},{38,38,10},Dark);
		Box({0,0,62},{26,26,92},Green);
		Box({0,0,119},{35,35,51},Dark);
		Box({0,0,145},{36,36,5},Glow);
		Box({0,0,150},{39,39,6},Dark);
		for (int32 J=0;J<4;++J)
		{
			const FQuat Rot(FVector::UpVector,J*UE_HALF_PI);
			const FVector A=Rot.RotateVector({17.7,0,118});
			const FVector U=Rot.RotateVector({0,1,0}), V(0,0,1);
			Face(A+V*13,U*5,-U*10-V*14,Glow);
			Face(A+V*2-U*5,U*10,-V*4,Glow);
			Face(A-V*13-U*5,U*5,U*10+V*14,Glow);
		}
		// Coiled lead beside the holster.
		Box({19,0,94},{12,10,18},Dark);
		for (int32 J=0;J<36;++J)
		{
			const double T=J*UE_TWO_PI/36.;
			Box({20,12*FMath::Sin(T),72+24*FMath::Cos(T)},{4,5,6},Dark);
		}
		Post->CreateMeshSection_LinearColor(0,P,I,N,{},C,{},false);
		Post->RegisterComponent();
		Posts.Add(Post);
	}

	void FHardware::Update(AActor& Owner,const FVector& Base,const FQuat& Q,bool Light,bool Mirror,double Dt)
	{
		if (Light && Lamps.IsEmpty())
		{
			for (int32 I=0;I<2;++I)
			{
				auto* Lamp=NewObject<USpotLightComponent>(&Owner);
				Lamp->SetMobility(EComponentMobility::Movable);
				Lamp->SetCastShadows(false);
				Lamp->SetIntensityUnits(ELightUnits::Candelas);
				Lamp->SetIntensity(510.f);
				Lamp->SetInnerConeAngle(8.f);
				Lamp->SetOuterConeAngle(27.f);
				Lamp->SetAttenuationRadius(2650.f);
				Lamp->SetLightColor(FLinearColor(1.f,.87f,.66f));
				Lamp->RegisterComponent();
				Lamps.Add(Lamp);
			}
		}
		for (int32 I=0;I<Lamps.Num();++I) if (auto* Lamp=Lamps[I].Get())
		{
			const double Side=I ? 1. : -1.;
			Lamp->SetVisibility(Light);
			if (Light) Lamp->SetWorldLocationAndRotation(Base+Q.RotateVector({125,40*Side,60}),Q*FRotator(-4.,Side*5.,0.).Quaternion());
		}
		if (!Mirror) { CaptureIn=0.; return; }
		if (!Rear.IsValid())
		{
			auto* Target=NewObject<UTextureRenderTarget2D>(&Owner);
			Target->InitCustomFormat(512,144,PF_B8G8R8A8,false);
			Target->UpdateResourceImmediate(true);
			auto* Camera=NewObject<USceneCaptureComponent2D>(&Owner);
			Camera->bCaptureEveryFrame=false;
			Camera->bCaptureOnMovement=false;
			Camera->TextureTarget=Target;
			Camera->FOVAngle=99.f;
			Camera->CaptureSource=ESceneCaptureSource::SCS_FinalColorLDR;
			Camera->ShowFlags.SetMotionBlur(false);
			Camera->ShowFlags.SetTemporalAA(false);
			Camera->ShowFlags.SetDynamicShadows(false);
			Camera->ShowFlags.SetScreenSpaceReflections(false);
			Camera->MaxViewDistanceOverride=12500.f;
			Camera->LODDistanceFactor=3.f;
			Camera->RegisterComponent();
			Rear=Camera;
			MirrorBrush.SetResourceObject(Target);
			MirrorBrush.DrawAs=ESlateBrushDrawType::Image;
			MirrorBrush.Mirroring=ESlateBrushMirrorType::Horizontal;
			MirrorBrush.ImageSize=FVector2D(384,108);
		}
		CaptureIn-=Dt;
		if (CaptureIn<=0.)
		{
			CaptureIn=1./12.;
			Rear->SetWorldLocationAndRotation(Base+Q.RotateVector({-131,0,155}),Q*FRotator(-7.,180.,0.).Quaternion());
			Rear->CaptureScene();
		}
	}

	void FHardware::Clear()
	{
		for (auto& Lamp : Lamps) if (Lamp.IsValid()) Lamp->DestroyComponent();
		for (auto& Post : Posts) if (Post.IsValid()) Post->DestroyComponent();
		if (Rear.IsValid()) Rear->DestroyComponent();
		MirrorBrush.SetResourceObject(nullptr);
	}
}
