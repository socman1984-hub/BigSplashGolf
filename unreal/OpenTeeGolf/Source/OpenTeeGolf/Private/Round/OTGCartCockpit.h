#pragma once
#include "Round/OTGCartRide.h"

class UProceduralMeshComponent;

namespace otg::cart
{
	// Glass coordinates are in cm, right and down from the top wiper pin.
	struct FScreen
	{
		struct FDrop { double X,Y,Radius,Life,Speed; };
		enum class EMode { Auto, Slow, Fast, Off };
		EMode Mode=EMode::Auto;
		static constexpr double Park=1.42, Limit=-.93;
		double Phase=0., Angle=Park, Wait=0., Spawn=0.;
		TArray<FDrop> Drops;
		FRandomStream Seed{913};
		const TCHAR* Label() const;
		void Cycle();
		void Step(double Dt,double Rain,double Speed,bool Power);
	};

	struct FCockpit
	{
		FScreen Screen;
		FSpring Heave,Sway,Nod;
		double Throttle=0., Brake=0., Look=0., Board=0.;
		bool Leaving=false;
		bool Transition() const { return Board<1. || Leaving; }
		double Ease() const { return FMath::SmoothStep(0.,1.,Board); }
		void Step(const FMotion& Motion,const FRide& Ride,double Gas,bool FootBrake,double Dt,bool Reset);
		FVector Eye() const;
		FRotator Gaze(double Orbit) const;
		void Draw(AActor& Owner,const FTransform& Body,double Steer,bool InCab);
		void Clear();
	private:
		using FPart=TWeakObjectPtr<UProceduralMeshComponent>;
		FPart Wheel,Column,Wiper,Film,Hands[2],Arms[2],Legs[2],Thighs[2],Feet[2],Pedals[2];
		double LastOpen[2]={};
		FTransform LastGrip[2];
		FVector LastShoulder[2];
		void DrawDriver(AActor& Owner,const FTransform& Body,const FTransform& Spin,int32 Side,double Reach);
		TArray<FPart> Parts;
		int32 DropCount=0;
		void Build(AActor& Owner);
		void Glass(const FTransform& Body,bool InCab);
	};
}
