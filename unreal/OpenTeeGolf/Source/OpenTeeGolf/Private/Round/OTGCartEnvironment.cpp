#include "Round/OTGCartEnvironment.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace otg::cart
{
	static constexpr int32 Capacity=288;

	void FSpray::Emit(const FVector& At,const FVector& Forward,int32 Side,EKind Kind,double Speed,double Dt)
	{
		const bool Water=Kind==EKind::Water, Sand=Kind==EKind::Sand, Grass=Kind==EKind::Grass;
		if (FMath::Abs(Speed)<.35) return;
		const double V=FMath::Min(8.,FMath::Abs(Speed));
		const double Rate=Water ? 32. : Sand ? 35. : Grass ? 5. : 8.;
		const int32 N=FMath::Min(32,FMath::FloorToInt(Rate*V*Dt+Random.FRand()));
		const FVector Out(-Forward.Y*Side,Forward.X*Side,0.);
		for (int32 I=0; I<N && Flecks.Num()<Capacity; ++I)
		{
			const FVector Start=At+Out*Random.FRandRange(-5,8)+FVector(0,0,4);
			const FVector Vel=Out*Random.FRandRange(12,32)*V-Forward*Speed*Random.FRandRange(5,45)
				+FVector(0,0,Random.FRandRange(45,126)+V*Random.FRandRange(9,32));
			FLinearColor Color=Water ? FLinearColor(.55f,.79f,.94f) : Sand ? FLinearColor(.72f,.50f,.24f) :
				Grass ? FLinearColor(.11f,.21f,.018f) : FLinearColor(.12f,.058f,.019f);
			Color*=Random.FRandRange(.5f,1.3f);
			Color.A=Water ? .52f : .91f;
			Flecks.Add({Start,Vel,Color,At.Z,Random.FRandRange(.65f,Water ? 1.9f : 1.65f),0.,
				Random.FRandRange(.32f,.65f),Grass ? 3.5 : Water ? 2.3 : 1.25});
		}
	}

	void FSpray::Update(AActor& Owner,const FVector& Eye,double Dt)
	{
		if (!Flecks.Num() && !Showing) return;
		if (!Mesh.IsValid())
		{
			auto* Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/BigSplashCars/Materials/M_BS_CartSpray.M_BS_CartSpray"));
			if (!Mat) { Flecks.Reset(); return; }
			auto* C=NewObject<UProceduralMeshComponent>(&Owner);
			C->SetCanEverAffectNavigation(false);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(false);
			C->SetMaterial(0,Mat);
			C->RegisterComponent();
			Mesh=C;
			Points.SetNumZeroed(4*Capacity);
			Colors.SetNumZeroed(4*Capacity);
			Indices.Reset();
			for (int32 I=0;I<4*Capacity;I+=4) Indices.Append({I,I+1,I+2,I+2,I+1,I+3});
		}
		const FVector Origin=Flecks.Num() ? Flecks[0].P : FVector::ZeroVector;
		// Recenter the single small mesh so unused triangles do not inflate its bounds.
		Mesh->SetWorldLocation(Origin);
		Dt=FMath::Clamp(Dt,0.,.12);
		for (int32 I=Flecks.Num()-1;I>=0;--I)
		{
			auto& F=Flecks[I];
			F.Age+=Dt;
			F.P+=F.V*Dt;
			F.V.Z-=981.*Dt;
			if (F.P.Z<F.Ground || F.Age>=F.Life) Flecks.RemoveAtSwap(I);
		}
		if (Flecks.IsEmpty())
		{
			Showing=false;
			Mesh->SetVisibility(false);
			return;
		}
		int32 K=0;
		for (auto& F : Flecks)
		{
			const FVector P=F.P-Origin;
			const FVector N=(Eye-F.P).GetSafeNormal();
			const FVector U=(N^F.V).GetSafeNormal()*F.Radius, V=(U^N)*F.Aspect;
			FLinearColor Tint=F.Tint;
			Tint.A*=float(FMath::Min(1.,(F.Life-F.Age)*9.));
			Points[K]=P-U; Points[K+1]=P+V; Points[K+2]=P-V; Points[K+3]=P+U;
			for (int32 J=0;J<4;++J) Colors[K++]=Tint;
		}
		for (;K<Points.Num();++K) Points[K]=FVector::ZeroVector;
		if (!Showing) Mesh->SetVisibility(true);
		Showing=true;
		if (!Mesh->GetNumSections()) Mesh->CreateMeshSection_LinearColor(0,Points,Indices,{},{},Colors,{},false);
		else Mesh->UpdateMeshSection_LinearColor(0,Points,{},{},Colors,{});
	}
	void FSpray::Clear()
	{
		if (Mesh.IsValid()) Mesh->DestroyComponent();
		Flecks.Reset();
		Showing=false;
	}
}
