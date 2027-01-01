#include "World/OTGTrafficFlow.h"

namespace otg::traffic
{
	void FFlow::PlanStops()
	{
		// Index only the cells crossed by each intersection. Many terrain
		// samples can share one stop at a wide or oblique crossing.
		TMap<FIntPoint,TArray<int32>> Grid;
		for (int32 J=0; J<Junctions.Num(); ++J)
		{
			const auto& Cross=Junctions[J];
			const V2 R(Cross.Radius,Cross.Radius);
			const auto A=Cell(Cross.P-R), B=Cell(Cross.P+R);
			for (int32 X=A.X; X<=B.X; ++X) for (int32 Y=A.Y; Y<=B.Y; ++Y)
				Grid.FindOrAdd(FIntPoint(X,Y)).Add(J);
		}
		for (auto& Road : Lanes)
		{
			Road.Stops.Reset();
			for (int32 I=0; I<Road.Keys.Num(); ++I)
			{
				const FVector P=Road.Keys[I].GetLocation()*.01;
				const auto* Near=Grid.Find(Cell(V2(P)));
				if (!Near) continue;
				for (int32 J : *Near)
				{
					const auto& Cross=Junctions[J];
					if (FMath::Abs(P.Z-Cross.Z)>2.5 || (V2(P)-Cross.P).SizeSquared()>FMath::Square(Cross.Radius)) continue;
					if (!Road.Stops.IsEmpty() && I<=Road.Stops.Last().Exit+3.)
						Road.Stops.Last().Exit=I+3.5;
					else Road.Stops.Add({J,FMath::Max(0.,I-.75),I+3.5});
					break;
				}
			}
			// Some map segments begin inside a junction. Start traffic
			// beyond it, so a loop never spawns on the crossing itself.
			while (!Road.Stops.IsEmpty() && Road.Stops[0].Line<3.5)
			{
				const int32 Skip=FMath::CeilToInt(Road.Stops[0].Exit);
				if (Skip+2>=Road.Keys.Num()) { Road.Keys.Reset(); break; }
				Road.Keys.RemoveAt(0,Skip);
				Road.Stops.RemoveAt(0);
				for (auto& Stop : Road.Stops) { Stop.Line-=Skip; Stop.Exit-=Skip; }
			}
		}
		Lanes.RemoveAll([](const FLane& L){ return L.Keys.Num()<2; });
	}

	bool FFlow::AddCar(int32 Lane, double S, double HalfLength, double HalfWidth)
	{
		const auto& Road=Lanes[Lane];
		FCar Car;
		Car.Lane=Lane;
		Car.Body.HalfLength=HalfLength;
		Car.Body.HalfWidth=HalfWidth;
		// Start clear of the box. Even the first cars seen on load must stop.
		for (const auto& Stop : Road.Stops)
		{
			if (S>Stop.Exit) { ++Car.Next; continue; }
			S=FMath::Min(S,FMath::Max(0.,Stop.Line-HalfLength-1.));
			break;
		}
		Car.Body=Car.At(Road,S);
		if (Blocked(Car.Body) || (Cart && Cart->Touches(Car.Body,1.))) return false;
		Car.Distance=S;
		Cars.Add(Car);
		return true;
	}

	bool FFlow::CartNear(const FJunction& J) const
	{
		if (!Cart || FMath::Abs(Cart->Z-J.Z)>2.5) return false;
		const V2 D=J.P-Cart->P;
		const double T=FMath::Clamp((D|CartVelocity)/FMath::Max(.01,CartVelocity.SizeSquared()),0.,1.6);
		return (D-CartVelocity*T).SizeSquared()<FMath::Square(J.Radius+2.);
	}

	double FFlow::CartLimit(const FCar& Car, const FLane& Lane) const
	{
		if (!Cart || (Cart->P-Car.Body.P).SizeSquared()>55.*55.) return UE_BIG_NUMBER;
		// Sweep the cart in its actual direction of travel (including
		// reverse). Sample the car's lane ahead, following bends.
		const double Speed=CartVelocity.Size();
		const double Ahead=FMath::Min(Lane.Length()-Car.Distance, 10.+Car.Speed*Car.Speed/8.);
		for (double S=0.; S<=Ahead; S+=.85)
		{
			const FBody Future=Car.At(Lane,Car.Distance+S);
			if (Future.Touches(*Cart,.38)) return FMath::Max(0.,S-2.);
			if (Speed<.2) continue;
			FBody Swept=*Cart;
			const double Horizon=FMath::Clamp(S/FMath::Max(3.,Car.Speed)+.45,.5,2.);
			Swept.P+=CartVelocity*(Horizon*.5);
			Swept.HalfLength+=Speed*Horizon*.5;
			if (Future.Touches(Swept,.4)) return FMath::Max(0.,S-2.);
		}
		return UE_BIG_NUMBER;
	}

	void FFlow::Advance(double Dt)
	{
		if (!Visible || Cars.IsEmpty() || Dt<=0.) return;
		const double Time=FMath::Min(Dt,.25);
		const int32 Count=FMath::CeilToInt(Time*30.);
		for (int32 I=0; I<Count; ++I) Step(Time/Count);
	}

	void FFlow::Step(double Dt)
	{
		for (int32 I=0; I<Cars.Num(); ++I)
		{
			auto& Car=Cars[I];
			const auto& Lane=Lanes[Car.Lane];
			double Room=CartLimit(Car,Lane);
			for (int32 K=0; K<Cars.Num(); ++K)
			{
				const auto& Lead=Cars[K];
				if (K==I || Lead.Lane!=Car.Lane || Lead.Distance<=Car.Distance) continue;
				const double Gap=Lead.Distance-Car.Distance-Car.Body.HalfLength-Lead.Body.HalfLength;
				Room=FMath::Min(Room,Gap-1.7-.65*Car.Speed+Lead.Speed*Lead.Speed/10.);
			}
			FJunction* Cross=nullptr;
			const FStop* Stop=Lane.Stops.IsValidIndex(Car.Next) ? &Lane.Stops[Car.Next] : nullptr;
			if (Stop)
			{
				Cross=&Junctions[Stop->Junction];
				const double ToLine=Stop->Line-Car.Body.HalfLength-.55-Car.Distance;
				if (Cross->Owner!=I)
				{
					if (ToLine<=.05 && Car.Speed<=.05)
					{
						if (!Car.Ticket) Car.Ticket=NextTicket++;
						Car.Waiting+=Dt;
						if (Car.Waiting>=1. && Cross->Owner==INDEX_NONE && Room>1. && !CartNear(*Cross))
						{
							// Earlier arrivals have priority, including simultaneous
							// stops (stable car order breaks ties).
							bool First=true;
							for (const auto& Other : Cars)
								if (Other.Ticket && Other.Ticket<Car.Ticket &&
									Lanes[Other.Lane].Stops[Other.Next].Junction==Stop->Junction) { First=false; break; }
							if (First) { Cross->Owner=I; Car.Ticket=0; }
						}
					}
					if (Cross->Owner!=I) Room=FMath::Min(Room,ToLine);
				}
			}
			// Leave enough distance for a full stop. A final footprint test
			// protects against a sudden cart turn or blocked lane restart.
			const double Free=FMath::Max(Room,0.);
			const double Goal=FMath::Min(Lane.Speed,FMath::Sqrt(8.*Free));
			const double Speed=FMath::FInterpConstantTo(Car.Speed,Goal,Dt,Goal<Car.Speed ? 5.5 : 2.6);
			double Next=Car.Distance+FMath::Min(Free,Speed*Dt);
			const bool Wrap=Next>=Lane.Length();
			if (Wrap) Next=0.;
			const FBody Body=Car.At(Lane,Next);
			if (Blocked(Body,I) || (Cart && Body.Touches(*Cart,Wrap ? 3. : .25)))
			{
				Car.Speed=0.;
				continue;
			}
			Car.Speed=Wrap || Free<=Speed*Dt ? 0. : Speed;
			Car.Distance=Next;
			Car.Body=Body;
			if (Cross && Cross->Owner==I && (Wrap || Next>Stop->Exit))
			{
				Cross->Owner=INDEX_NONE;
				++Car.Next;
				Car.Waiting=0.;
			}
			if (Wrap) { Car.Next=0; Car.Waiting=0.; Car.Ticket=0; }
		}
	}
}
