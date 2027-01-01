#pragma once

#include "CoreMinimal.h"

// World metres (east, south), with road elevation kept separately. The ball
// collider stays independent of these moving vehicles.
namespace otg::traffic
{
	using V2 = FVector2D;
	inline V2 Side(V2 Axis) { return {-Axis.Y,Axis.X}; }

	struct FBody
	{
		V2 P = V2::ZeroVector, Axis = V2(1,0);
		double Z = 0, HalfLength = 1.28, HalfWidth = .66;
		double Reach(V2 N) const
		{
			return FMath::Abs(Axis|N)*HalfLength + FMath::Abs(Side(Axis)|N)*HalfWidth;
		}
		bool Touches(const FBody& Other, double Gap=0.) const
		{
			const V2 D=Other.P-P;
			if (FMath::Abs(Z-Other.Z)>1.9 || D.SizeSquared()>FMath::Square(HalfLength+HalfWidth+Other.HalfLength+Other.HalfWidth+Gap)) return false;
			for (V2 N : {Axis,Side(Axis),Other.Axis,Side(Other.Axis)})
				if (FMath::Abs(D|N)>Reach(N)+Other.Reach(N)+Gap) return false;
			return true;
		}
	};

	struct FJunction
	{
		V2 P;
		double Z, Radius;
		int32 Owner=INDEX_NONE;
	};
	struct FStop
	{
		int32 Junction;
		double Line, Exit;
	};
	struct FLane
	{
		TArray<FTransform> Keys;
		TArray<FStop> Stops;
		double Speed=0;
		double Length() const { return Keys.Num()-1; }
		FTransform At(double S) const
		{
			const double T=FMath::Clamp(S,0.,Length());
			const int32 I=FMath::Min(int32(T),Keys.Num()-2);
			FTransform Pose;
			Pose.Blend(Keys[I],Keys[I+1],T-I);
			return Pose;
		}
	};
	struct FCar
	{
		int32 Lane=0, Next=0;
		double Distance=0, Speed=0, Waiting=0;
		uint64 Ticket=0;
		FBody Body;

		FBody At(const FLane& Road, double S) const
		{
			const FTransform Pose=Road.At(S);
			const FVector P=Pose.GetLocation()*.01;
			// Local +Y is the nose of the imported car.
			return {V2(P),V2(Pose.GetUnitAxis(EAxis::Y)).GetSafeNormal(),P.Z,Body.HalfLength,Body.HalfWidth};
		}
	};

	struct FFlow
	{
		TArray<FLane> Lanes;
		TArray<FCar> Cars;
		TArray<FJunction> Junctions;
		TOptional<FBody> Cart;
		V2 CartVelocity=V2::ZeroVector;
		bool Visible=true;
		uint64 NextTicket=1;

		// Parked cars sit in small groups. Only visit adjacent cells when
		// checking a footprint, even if a car park has hundreds of bays.
		TMap<FIntPoint,TArray<FBody>> Parked;
		static FIntPoint Cell(V2 P) { return {FMath::FloorToInt32(P.X/10.),FMath::FloorToInt32(P.Y/10.)}; }
		TArray<FBody> Wrecks;
		bool HitsParked(const FBody& Body,FBody* Contact=nullptr) const
		{
			for (const auto& Wreck : Wrecks)
				if (Body.Touches(Wreck,.06)) { if (Contact) *Contact=Wreck; return true; }
			if (Parked.IsEmpty()) return false;
			const auto K=Cell(Body.P);
			for (int32 X=-1; X<=1; ++X) for (int32 Y=-1; Y<=1; ++Y)
				if (const auto* Nearby=Parked.Find(K+FIntPoint(X,Y)))
					for (const auto& Other : *Nearby) if (Body.Touches(Other,.06)) { if (Contact) *Contact=Other; return true; }
			return false;
		}
		bool Blocked(const FBody& Body, int32 Self=INDEX_NONE,FBody* Contact=nullptr) const
		{
			if (HitsParked(Body,Contact)) return true;
			if (Visible) for (int32 I=0; I<Cars.Num(); ++I)
				if (Self!=I && Body.Touches(Cars[I].Body,.1)) { if (Contact) *Contact=Cars[I].Body; return true; }
			return false;
		}

		void PlanStops();
		bool AddCar(int32 Lane, double S, double HalfLength, double HalfWidth);
		void Advance(double Dt);
	private:
		bool CartNear(const FJunction& J) const;
		double CartLimit(const FCar& Car, const FLane& Lane) const;
		void Step(double Dt);
	};
}
