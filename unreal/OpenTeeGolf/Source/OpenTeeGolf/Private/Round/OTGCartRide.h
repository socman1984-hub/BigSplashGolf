#pragma once
#include "Round/OTGCartMotion.h"

namespace otg::cart
{
	struct FContact
	{
		FGround Ground;
		double Z[4]={}, Texture[4]={};
		double Mean() const { return (Z[0]+Z[1]+Z[2]+Z[3])*.25; }
		void Measure()
		{
			Ground.Grade=(Z[0]+Z[1]-Z[2]-Z[3])/3.32;
			Ground.Bank=(Z[1]+Z[3]-Z[0]-Z[2])*.5;
		}
	};

	struct FSpring
	{
		double X=0., V=0.;
		void Step(double Goal,double H,double Frequency,double Damping)
		{
			V+=(Frequency*Frequency*(Goal-X)-2.*Damping*Frequency*V)*H;
			X+=V*H;
		}
	};

	struct FRide
	{
		FSpring Corners[4], Pitch, Roll, BagsX, BagsY;
		double Hub[4]={}, Z=0., Grade=0., Bank=0., Bump=0., Tip=0.;
		double LastTexture[4]={};

		void Step(const FContact& C,const FMotion& M,double Dt,bool Reset)
		{
			if (Reset) *this=FRide();
			const int32 N=FMath::Max(1,FMath::CeilToInt(FMath::Clamp(Dt,0.,.25)*120.));
			const double H=FMath::Clamp(Dt,0.,.25)/N;
			Bump=0.;
			for (int32 I=0;I<4;++I)
			{
				// Continuous small irregularities anchored to distance, no vibration at rest.
				const double Phase=M.Wheel*7.+I*2.43;
				Hub[I]=C.Z[I]+C.Texture[I]*(.6*FMath::Sin(Phase)+.4*FMath::Sin(Phase*.429));
				auto& Spring=Corners[I];
				if (Reset) Spring.X=Hub[I];
				const double Edge=Reset ? 0. : (C.Texture[I]-LastTexture[I])*FMath::Min(1.,FMath::Abs(M.Speed)/5.);
				Spring.V+=Edge*18.;
				LastTexture[I]=C.Texture[I];
				Bump=FMath::Max(Bump,FMath::Abs(Edge)*50.);
				// Feed the vertical velocity of the ground into the damper
				// so a steady climb does not compress the suspension.
				const double Rise=C.Ground.Grade*M.Speed+C.Ground.Bank*M.Slide;
				Spring.V-=Rise;
				for (int32 J=0;J<N;++J)
				{
					Spring.X+=Rise*H;
					Spring.Step(Hub[I]-Rise*H*(N-J-1),H,18.,.54);
				}
				Spring.V+=Rise;
				Spring.X=FMath::Clamp(Spring.X,Hub[I]-.085,Hub[I]+.085);
				Bump=FMath::Max(Bump,FMath::Abs(Spring.V-Rise)*1.6);
			}
			for (int32 J=0;J<N;++J)
			{
				Pitch.Step(FMath::Clamp(M.Accel*.008,-.067,.045),H,13.,.61);
				Roll.Step(FMath::Clamp(M.Lateral*.012,-.105,.105),H,11.,.58);
				BagsX.Step(M.Lateral*.28,H,14.,.32);
				BagsY.Step(-M.Accel*.23,H,15.,.36);
				if (M.Tipped) Tip=FMath::Min(1.,Tip+H/.68);
			}
			Z=(Corners[0].X+Corners[1].X+Corners[2].X+Corners[3].X)*.25;
			Grade=(Corners[0].X+Corners[1].X-Corners[2].X-Corners[3].X)/3.32;
			Bank=(Corners[1].X+Corners[3].X-Corners[0].X-Corners[2].X)*.5;
			Bump=FMath::Clamp(Bump,0.,1.);
		}
	};
}
