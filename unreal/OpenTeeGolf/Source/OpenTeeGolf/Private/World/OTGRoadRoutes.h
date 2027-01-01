#pragma once
#include "CoreMinimal.h"
#include "Algo/Reverse.h"
#include "Dom/JsonObject.h"

// Centre lines in metres from the export's NW corner. Legacy terrain
// includes asphalt for car parks as well as roads, so never just pick
// arbitrary asphalt pixels as waypoints.
namespace otg::roads
{
	using V2 = FVector2D;
	inline V2 Right(V2 D) { return {-D.Y,D.X}; }

	struct FWay
	{
		TArray<V2> Points;
		double Width = 6.;
		int32 Lanes = 2;
		bool OneWay = false, Main = false, Placed = false;
	};

	inline void Read(const FJsonObject& Network, V2 Origin, TArray<FWay>& Ways)
	{
		const TArray<TSharedPtr<FJsonValue>>* Roads;
		if (!Network.TryGetArrayField(TEXT("roads"),Roads)) return;
		int32 Budget = 100000;
		for (const auto& Value : *Roads)
		{
			const TSharedPtr<FJsonObject>* Obj;
			const TArray<TSharedPtr<FJsonValue>>* Points;
			if (!Value->TryGetObject(Obj) || !(*Obj)->TryGetArrayField(TEXT("pts"),Points)) continue;
			FWay Way;
			FString Kind;
			(*Obj)->TryGetStringField(TEXT("kind"),Kind);
			(*Obj)->TryGetBoolField(TEXT("oneway"),Way.OneWay);
			if (Kind == TEXT("service") || Kind == TEXT("living_street") ||
				!(*Obj)->TryGetNumberField(TEXT("width"),Way.Width) ||
				!(Way.Width >= (Way.OneWay ? 3.3 : 5.3) && Way.Width <= 24.)) continue;
			Way.Main = Kind != TEXT("residential") && Kind != TEXT("unclassified");
			const int32 Min = Way.OneWay ? 1 : 2;
			int32 Count = 0;
			(*Obj)->TryGetNumberField(TEXT("lanes"),Count);
			Way.Lanes = FMath::Clamp(Count > 0 ? Count : FMath::RoundToInt(Way.Width/3.6), Min, int32(Way.Width/2.6));
			for (const auto& Point : *Points)
			{
				if (--Budget < 0) return;
				const TArray<TSharedPtr<FJsonValue>>* Pair;
				double X,Z;
				if (!Point->TryGetArray(Pair) || Pair->Num()<2 || !(*Pair)[0]->TryGetNumber(X) ||
					!(*Pair)[1]->TryGetNumber(Z) || !(FMath::Abs(X)<1.e6 && FMath::Abs(Z)<1.e6)) { Way.Points.Reset(); break; }
				Way.Points.Emplace(X-Origin.X,Origin.Y-Z);
			}
			if (Way.Points.Num()>=2) Ways.Add(MoveTemp(Way));
		}
	}

	// Across an older road mask, find the two edges and walk perpendicular
	// to them. Reject wide plazas, short aisles, driveways and abrupt bends.
	inline void Trace(double Land, TFunctionRef<bool(V2)> On, TArray<FWay>& Ways)
	{
		TSet<FIntPoint> Used;
		auto Key = [](V2 P) { return FIntPoint(FMath::FloorToInt(P.X/4.),FMath::FloorToInt(P.Y/4.)); };
		auto Edge = [&](V2 P, V2 N) {
			double D=.5;
			while (D<12. && On(P+N*D)) D+=.5;
			return D-.25;
		};
		int32 Budget=60000;
		for (double Y=4.; Y<Land && Budget>0; Y+=6.)
		for (double X=4.; X<Land && Budget>0; X+=6.)
		{
			V2 P(X,Y);
			if (Used.Contains(Key(P)) || !On(P)) continue;
			--Budget;
			V2 Normal(1,0);
			double Width=100., Offset=0;
			for (int32 I=0; I<16; ++I)
			{
				const V2 N = V2(1,0).GetRotated(I*11.25);
				const double A=Edge(P,N), B=Edge(P,-N);
				if (A+B<Width) { Width=A+B; Normal=N; Offset=(A-B)*.5; }
			}
			if (Width<5.5 || Width>11.) continue;
			P+=Normal*Offset;
			TArray<V2> Path;
			for (double Sign : {-1.,1.})
			{
				V2 At=P, U=Right(Normal)*Sign;
				for (int32 I=0; I<1500 && --Budget>0; ++I)
				{
					V2 Q=At+U*3.;
					if (!On(Q) || Used.Contains(Key(Q))) break;
					const V2 N=Right(U);
					const double A=Edge(Q,N), B=Edge(Q,-N);
					if (FMath::Abs(A+B-Width)>1.35 || FMath::Abs(A-B)>3.2)
					{
						// A side street opens one edge for a few metres. Carry
						// through only when both curbs resume on the same line.
						bool Resume=false;
						for (int32 J=1; J<=4; ++J)
						{
							const V2 Ahead=Q+U*(J*3.);
							if (!On(Ahead) || !On(Ahead+N*1.7) || !On(Ahead-N*1.7)) break;
							const double L=Edge(Ahead,N), R=Edge(Ahead,-N);
							if (FMath::Abs(L+R-Width)<1.1 && FMath::Abs(L-R)<1.6) { Resume=true; break; }
						}
						if (!Resume) break;
						Path.Add(Q);
						At=Q;
						continue;
					}
					Q+=N*((A-B)*.5);
					U=(Q-At).GetSafeNormal();
					Path.Add(Q);
					At=Q;
					if (I>8 && (At-P).SizeSquared()<9.) break;
				}
				if (Sign<0) { Algo::Reverse(Path); Path.Add(P); }
			}
			if (Path.Num()<33) continue;
			FWay Way;
			Way.Main=Width>=6.6;
			Way.Width=Width;
			for (int32 I=0; I<Path.Num(); ++I)
			{
				const FIntPoint K=Key(Path[I]);
				for (int32 A=-1; A<=1; ++A) for (int32 B=-1; B<=1; ++B) Used.Add(K+FIntPoint(A,B));
				Way.Points.Add(I && I+1<Path.Num() ? (Path[I-1]+Path[I]*2.+Path[I+1])*.25 : Path[I]);
			}
			Ways.Add(MoveTemp(Way));
		}
	}
}
