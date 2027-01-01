#pragma once
#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"

class AActor;
class USpotLightComponent;
class USceneCaptureComponent2D;
class UProceduralMeshComponent;
class UTexture2D;

namespace otg::cart
{
	struct FEquipment
	{
		double Battery=1., SignalAge=0.;
		int32 Signal=0;
		bool Lights=false, Parking=false, Charging=false, Turning=false;
		bool GPS=true, Mirror=false;

		void Indicate(int32 Side)
		{
			Signal=Signal==Side ? 0 : Side;
			SignalAge=0.;
			Turning=false;
		}
		int32 Flash() const { return Battery>0. && FMath::Fmod(SignalAge,.8)<.41 ? Signal : 0; }

		void Park()
		{
			Parking=!Parking;
			if (!Parking) Charging=false;
		}
		bool Plug(bool InReach,double Speed)
		{
			if (Charging) { Charging=false; return true; }
			if (!InReach || FMath::Abs(Speed)>.12 || Battery>=1.) return false;
			Charging=Parking=true;
			return true;
		}
		void Update(double Dt,double Travel,double Load,double Steer,bool InReach)
		{
			if (!InReach || !Parking) Charging=false;
			if (Charging)
			{
				// Accelerated for play. Remain parked until explicitly released.
				Battery=FMath::Min(1.,Battery+Dt*.04);
				if (Battery>=1.) Charging=false;
			}
			else
			{
				// Approximately 18 km of level cruising, less under load.
				Battery=FMath::Max(0.,Battery-Travel*(.81+Load)/18000.-Dt*((Lights ? .000045 : 0.)+Load*.000018));
			}
			if (Signal)
			{
				SignalAge+=Dt;
				if (Steer*Signal>.16 && Travel>.001) Turning=true;
				if ((Turning && FMath::Abs(Steer)<.055) || SignalAge>18. || Battery==0.) Indicate(0);
			}
			if (!Battery) Lights=false;
		}
	};

	struct FHardware
	{
		TArray<TWeakObjectPtr<USpotLightComponent>> Lamps;
		TWeakObjectPtr<USceneCaptureComponent2D> Rear;
		TArray<TWeakObjectPtr<UProceduralMeshComponent>> Posts;
		FSlateBrush MirrorBrush;
		double CaptureIn=0.;
		void AddPost(AActor& Owner,const FVector& Base);
		void Update(AActor& Owner,const FVector& Base,const FQuat& Q,bool Light,bool Mirror,double Dt);
		void Clear();
	};
}
