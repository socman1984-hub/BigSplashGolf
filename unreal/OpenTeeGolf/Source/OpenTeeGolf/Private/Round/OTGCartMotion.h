#pragma once
#include "CoreMinimal.h"

namespace otg::cart
{
	// Fractions across the four tire contact patches. Grade is rise/run
	// in the cart's forward and right directions.
	struct FGround
	{
		double Grade=0., Bank=0., Wet=0., Hard=0., Sand=0., Rough=0.;
		double Grip() const
		{
			return FMath::Lerp(6.25-3.45*Wet-.9*Rough,8.65-2.1*Wet,Hard)*(1.-.35*Sand);
		}
	};

	// Metres, seconds, radians. X east and Y south as in the level.
	struct FMotion
	{
		FVector2D P = FVector2D::ZeroVector;
		double Yaw=0., Speed=0., Steer=0., Wheel=0., Slide=0.;
		double Accel=0., Lateral=0., Load=0., Slip=0., TipTime=0.;
		int32 Tipped=0;
		// World-space momentum is independent of which way the chassis
		// faces after the inside wheels lift.
		static constexpr double Landing=.64;
		FVector2D SkidVelocity=FVector2D::ZeroVector;
		double RollTime=0., YawRate=0.;
		double TipFraction() const { return FMath::SmoothStep(0.,Landing,RollTime); }
		FVector2D Forward() const { return {FMath::Cos(Yaw), FMath::Sin(Yaw)}; }
		FVector2D Velocity() const
		{
			const auto U=Forward();
			return Tipped ? SkidVelocity : U*Speed+FVector2D(-U.Y,U.X)*Slide;
		}
		void Stop()
		{
			Speed=Slide=Accel=Lateral=Load=Slip=TipTime=YawRate=0.;
			SkidVelocity=FVector2D::ZeroVector;
		}

		void CoastOnSide(double H,const FGround& Ground,TFunctionRef<bool(const FMotion&)> Clear)
		{
			const bool Down=RollTime>=Landing;
			RollTime=FMath::Min(RollTime+H,Landing+1.);
			if (SkidVelocity.IsNearlyZero()) return;
			const auto U=Forward();
			const FVector2D Side(-U.Y,U.X);
			const double Drag=Down ? FMath::Lerp(6.6,5.2,Ground.Hard)+Ground.Sand*3.-Ground.Wet*1.6 : 2.45;
			const auto Downhill=-9.81*(U*Ground.Grade+Side*Ground.Bank);
			const double SpeedNow=SkidVelocity.Size();
			const double Remaining=FMath::Max(0.,SpeedNow-H*Drag);
			const auto V=(SkidVelocity+H*Downhill).GetSafeNormal()*Remaining;
			FMotion Next=*this;
			Next.P+=(SkidVelocity+V)*(.5*H);
			Next.Yaw=FMath::UnwindRadians(Yaw+YawRate*H);
			Next.YawRate*=FMath::Exp(-H*(Down ? 5. : 2.7));
			// Side and roof contact dissipate some momentum, then the
			// remaining slide ends through surface friction alone.
			Next.SkidVelocity=V*(!Down && RollTime>=Landing ? .68 : 1.);
			Next.Speed=Next.SkidVelocity|Next.Forward();
			Next.Slide=Next.SkidVelocity|FVector2D(-Next.Forward().Y,Next.Forward().X);
			Next.Slip=FMath::Min(1.,Remaining*.42);
			Next.Wheel=FMath::UnwindRadians(Wheel+Next.Speed*H/.23*(1.-TipFraction()));
			if (Clear(Next)) *this=Next;
			else Stop();
			if (Remaining<.03) Stop();
		}

		void Step(double Dt, double Throttle, double Turn, bool Brake, double Limit,
			TFunctionRef<bool(const FMotion&)> Clear, double Power=1., FGround Ground={})
		{
			// Keep footprint checks under 18 cm even on downhill runs.
			const double Time=FMath::Clamp(Dt,0.,.25);
			const int32 N=FMath::Max(1,FMath::CeilToInt(Time*65.));
			const double H=Time/N;
			const double Gravity=9.81/FMath::Sqrt(1.+Ground.Grade*Ground.Grade+Ground.Bank*Ground.Bank);
			const double Grip=Ground.Grip();
			const double Resistance=.82-.35*Ground.Hard+1.6*Ground.Sand+.47*Ground.Rough;
			for (int32 i=0;i<N;++i)
			{
				if (Tipped) { CoastOnSide(H,Ground,Clear); continue; }
				Steer=FMath::FInterpConstantTo(Steer,Turn*(.55-.035*FMath::Abs(Speed)),H,1.85);
				const double Old=Speed;
				const double Direction=Throttle<0. ? -1. : 1.;
				const double Grade=Ground.Grade*Gravity;
				const bool Driving=!Brake && Power>0. && FMath::Abs(Throttle)>.01;
				const bool Changing=Driving && Speed*Direction<-.05;
				const double Goal=(Throttle<0. ? 3.6 : Limit)*Power*FMath::Abs(Throttle);
				const double Motor=3.25*Power*FMath::Abs(Throttle);
				Load=0.;
				if (!Driving || Changing)
				{
					// Static resistance holds gentle slopes. The brake holds a
					// stopped cart even where coasting would roll it backwards.
					const double Drag=Brake ? Grip : Changing ? FMath::Min(5.5,Grip) : Resistance+.045*FMath::Abs(Speed);
					Speed=FMath::FInterpConstantTo(Speed-Grade*H,0.,H,Drag);
					if (Brake && Old*Speed<=0.) Speed=0.;
				}
				else
				{
					const double Target=FMath::Max(0.,Goal-Direction*Grade*.86);
					const double Rate=Speed*Direction>Target ? 2.6+Resistance : Motor-Direction*Grade;
					Speed=FMath::FInterpConstantTo(Speed,Direction*Target,H,FMath::Clamp(Rate,0.,Grip));
					Load=FMath::Clamp(.18*FMath::Abs(Throttle)+((Speed-Old)/H+Grade)*Direction/4.,0.,1.);
				}
				Speed=FMath::Clamp(Speed,-5.,10.5);
				Accel=(Speed-Old)/H;

				// Braking consumes some of the grip otherwise available
				// for turning. Excess cornering force pushes the rear out.
				const double Demand=Speed*Speed*FMath::Tan(Steer)/1.66;
				const double Available=Grip*(Brake ? .48 : 1.);
				const double Cross=Ground.Bank*Gravity;
				const double Force=FMath::Clamp(Demand+Cross,-Available,Available);
				Lateral=Force-Cross;
				const double Excess=Demand+Cross-Force;
				const double Drift=-Cross*FMath::Clamp(FMath::Abs(Speed)*.055,0.,.44)*(1.+Ground.Wet);
				Slide+=(Drift-.41*Excess-Slide)*(1.-FMath::Exp(-H*(5.-2.*Ground.Wet)));
				Slide=FMath::Clamp(Slide,-3.,3.);
				if (FMath::Abs(Speed)<.05) Slide=0.;
				Slip=FMath::Clamp(FMath::Abs(Excess)*.19+FMath::Abs(Slide)*.18+(Brake && FMath::Abs(Speed)>1. ? .32 : 0.),0.,1.);
				if (!Speed) continue;

				FMotion Next=*this;
				const double Travel=Speed*H;
				const double Angle=Travel*FMath::Tan(Steer)/1.66*FMath::Min(1.,Available/FMath::Max(.01,FMath::Abs(Demand)));
				Next.Yaw+=Angle*.5;
				const auto U=Next.Forward();
				const auto Rear=P-Forward()*.84+U*Travel+FVector2D(-U.Y,U.X)*(Slide*H);
				Next.Yaw=FMath::UnwindRadians(Next.Yaw+Angle*.5);
				Next.P=Rear+Next.Forward()*.84;
				Next.Wheel=FMath::UnwindRadians(Wheel+Travel/.23);
				if (!Clear(Next)) { Stop(); break; }
				*this=Next;
				// Narrow track, high centre of gravity. Tires generally slide
				// first on turf. Require sustained load on the outside wheels.
				const double Unload=Force/Gravity;
				if (FMath::Abs(Unload)>.76 && FMath::Abs(Speed)>6.5 && !Brake)
					TipTime=FMath::Sign(Unload)*FMath::Max(0.,FMath::Sign(Unload)*TipTime+H);
				else TipTime=FMath::FInterpConstantTo(TipTime,0.,H,3.);
				if (FMath::Abs(TipTime)>.46)
				{
					SkidVelocity=Velocity();
					Tipped=TipTime>0. ? 1 : -1;
					YawRate=H>0. ? Angle/H : 0.;
					Load=Accel=Lateral=0.;
				}
			}
		}
	};
}
