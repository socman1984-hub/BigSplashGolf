#pragma once
#include "CoreMinimal.h"
#include "Round/OTGCartEnvironment.h"

namespace otg::cart
{
	enum class EMode { Off, Cosmetic, Realistic };
	EMode DamageMode();
	void SetDamageMode(EMode Mode);

	struct FCondition
	{
		int32 Health=100;
		FSoil TiresCoat[4];
		double Front=0., Rear=0., Left=0., Right=0., Pull=0.;
		double Tires[4]={};

		bool Disabled(EMode Mode) const { return Mode==EMode::Realistic && Health==0; }
		double Wear() const { return (100-Health)*.01; }
		bool Flat(int32 I) const { return Tires[I]>=1.; }
		bool AnyFlat() const { return Flat(0)||Flat(1)||Flat(2)||Flat(3); }

		// Contact in the cart frame, metres from centre (forward, right).
		// Use closing speed before the obstacle response zeros the motor.
		int32 Impact(EMode Mode,double Speed,FVector2D Contact)
		{
			if (Mode==EMode::Off || Health==0 || FMath::Abs(Speed)<.85) return 0;
			const bool Side=FMath::Abs(Contact.X)<1.04 && FMath::Abs(Contact.Y)>.45;
			const int32 Loss=FMath::Clamp(FMath::RoundToInt(Speed*Speed*(Side ? .33 : .59)),1,Health);
			Health-=Loss;
			const bool Nose=Contact.X>=0., Starboard=Contact.Y>=0.;
			auto Dent=[](double& Amount,double Change) { Amount=FMath::Min(1.,Amount+Change); };
			Dent(Nose ? Front : Rear,Loss*(Side ? .003 : .018));
			if (FMath::Abs(Contact.Y)>.2) Dent(Starboard ? Right : Left,Loss*(Side ? .032 : .013));
			const double Bias=FMath::Clamp(Contact.Y/.55,-1.,1.);
			Pull=FMath::Clamp(Pull+(Nose ? .003 : .0008)*Loss*(FMath::Abs(Bias)<.12 ? .23 : Bias),-.145,.145);
			if (FMath::Abs(Contact.Y)>.30 && FMath::Abs(Contact.X)>.45)
			{
				const int32 I=(Nose ? 0 : 2)+(Starboard ? 1 : 0);
				Dent(Tires[I],Loss*(Side ? .05 : .027));
			}
			return Loss;
		}

		double Power(EMode Mode,double Seconds) const
		{
			if (Mode!=EMode::Realistic) return 1.;
			if (!Health) return 0.;
			// A failing controller cuts out briefly, then catches again.
			const double Cycle=FMath::Fmod(Seconds,3.2);
			if (Health<40 && Cycle<(Health<20 ? .84 : .36)) return 0.;
			const double Motor=Health>=60 ? 1. : Health>=40 ? .8 : Health>=20 ? .65 : .46;
			return FMath::Min(Motor,AnyFlat() ? .68 : 1.);
		}
		double Steering(EMode Mode,double Wheel) const
		{
			if (Mode!=EMode::Realistic || !Health) return 0.;
			const double Limp=Health<40 ? .038*FMath::Sin(2.*Wheel) : 0.;
			const double Tug=(Flat(1)||Flat(3) ? .06 : 0.)-(Flat(0)||Flat(2) ? .06 : 0.);
			return (Health<80 ? Pull : 0.)+Limp+Tug;
		}
	};
}

struct FOTGCartFleet
{
	otg::cart::FCondition Condition;
	int32 Retired=0;
	double Battery=1.;
	TArray<FVector2D> Stations;
	bool AwaitingReplacement=false;
};
