#pragma once
#include "Round/OTGCartMotion.h"

class UProceduralMeshComponent;
class AActor;

namespace otg::cart
{
	struct FSoil
	{
		float Mud=0, Grass=0, Sand=0;
		void Travel(double Distance,double Wet,bool Turf,bool Bunker,bool Rough,double Water)
		{
			// Rates per metre. Water rinses old dirt, grass brushes loose sand off.
			auto Coat=[&](float& Amount,double Collect,double Shed)
			{
				const double Rate=Collect+Shed;
				if (Rate>0.) Amount=float(FMath::Lerp(double(Amount),Collect/Rate,1.-FMath::Exp(-Rate*Distance)));
			};
			Coat(Mud,Turf ? Wet*(Rough ? .06 : .032) : 0.,.002+Water*.09);
			Coat(Grass,Turf ? (Rough ? .043 : .009)*(1.+Wet) : 0.,.009+Water*.22);
			Coat(Sand,Bunker ? .19 : 0.,Bunker ? 0. : .036+Water*.27);
		}
	};

	struct FDig
	{
		double Depth=0., Spin=0., Released=0.;
		int32 Stuck=0;
		void Step(double Dt,const FMotion& M,const FGround& G,double Gas,bool Brake,bool Deep)
		{
			Dt=FMath::Clamp(Dt,0.,.25);
			const bool Powered=!Brake && FMath::Abs(Gas)>.1;
			const int32 Dir=Gas<0. ? -1 : 1;
			if (G.Sand<.75 || M.Tipped) { *this=FDig(); return; }
			if (Stuck)
			{
				// Unload the driven wheels by rocking back the way we came.
				if (Powered && Dir!=Stuck) Depth=FMath::Max(0.,Depth-1.8*Dt);
				if (Depth<=.15) { Stuck=0; Released=1.4; }
			}
			else
			{
				Released=FMath::Max(0.,Released-Dt);
				const bool Digging=Deep && Released<=0. && Powered && (FMath::Abs(M.Speed)<1.35 || Dir*G.Grade>.09 || M.Slip>.34);
				Depth=FMath::Clamp(Depth+Dt*(Digging ? .9*FMath::Abs(Gas) : -.42),0.,1.);
				if (Depth>=1.) Stuck=Dir;
			}
			if (Powered) Spin=FMath::UnwindRadians(Spin+Dt*Gas*(4.+16.*Depth));
		}
	};

	struct FSpray
	{
		enum class EKind { Sand, Water, Mud, Grass };
		void Emit(const FVector& At,const FVector& Forward,int32 Side,EKind Kind,double Speed,double Dt);
		void Update(AActor& Owner,const FVector& Eye,double Dt);
		void Clear();
		int32 Count() const { return Flecks.Num(); }
	private:
		struct FFleck { FVector P,V; FLinearColor Tint; double Ground,Radius,Age,Life,Aspect; };
		TArray<FFleck> Flecks;
		FRandomStream Random{32890};
		TWeakObjectPtr<UProceduralMeshComponent> Mesh;
		TArray<FVector> Points;
		TArray<int32> Indices;
		TArray<FLinearColor> Colors;
		bool Showing=false;
	};
}
