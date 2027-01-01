// The strip between the last grass and the breakers. Follow the ground's own
// triangles, so even a near-vertical bluff can meet the turf without gaps.
#include "World/OTGRuntimeCourse.h"
#include "Physics/OTGBallPhysics.h"
#include "World/OTGCourseShared.h"
#include "World/OTGScenery.h"
#include "World/OTGStructures.h"

// The ocean renderer continues past the rectangular limit of sea.glb.
// There the export stops carving the bed and the survey can be within
// centimetres of sea level. Keep troughs from exposing that straight seam.
void FOTGCourseGround::ExtendSeabed()
{
	const auto& Data = *Course->Data;
	const int32 N = Data.HeightSamples;
	if (N < 3 || GroundHeights.Num() != N*N || Data.HeightRange <= 0 || Data.MetresPerSample <= 0) return;
	otg::FGlbMesh Sea;
	if (!otg::ReadGlb(FPaths::Combine(Data.ExportDir, TEXT("sea.glb")), Sea) || Sea.Positions.IsEmpty()) return;
	const double Level = Sea.Positions[0].Y, Scale = Data.HeightRange/65535.;
	const double Step = Data.MetresPerSample;
	// Only submerged ground connected to a deep part of the mapped sea.
	// A short distance transform keeps the original waterline intact.
	TArray<uint8> Depth;
	Depth.Init(0, N*N);
	TArray<int32> Queue;
	auto Visit = [&](int32 K)
	{
		if (Depth[K] || GroundHeights[K]*Scale >= Level-.015) return;
		Depth[K] = 255;
		Queue.Add(K);
	};
	for (const FVector3f& V : Sea.Positions)
	{
		const int32 X = FMath::RoundToInt(V.X/Step), Y = FMath::RoundToInt(V.Z/Step);
		if (X >= 0 && Y >= 0 && X < N && Y < N && GroundHeights[Y*N+X]*Scale < Level-2.) Visit(Y*N+X);
	}
	for (int32 I=0; I<Queue.Num(); ++I)
	{
		const int32 K = Queue[I];
		if (K%N) Visit(K-1);
		if (K%N < N-1) Visit(K+1);
		if (K >= N) Visit(K-N);
		if (K < N*N-N) Visit(K+N);
	}
	if (Queue.IsEmpty()) return;
	for (int32 Dir : {1,-1})
		for (int32 K = Dir > 0 ? 0 : N*N-1; K >= 0 && K < N*N; K += Dir)
		{
			if (!Depth[K]) continue;
			if (K%N != (Dir > 0 ? 0 : N-1)) Depth[K] = FMath::Min<int32>(Depth[K],Depth[K-Dir]+1);
			if (K-Dir*N >= 0 && K-Dir*N < N*N) Depth[K] = FMath::Min<int32>(Depth[K],Depth[K-Dir*N]+1);
		}
	for (int32 K : Queue)
	{
		const double Floor = Level - 4.3*FMath::SmoothStep(1.,16.,Depth[K]*Step);
		if (GroundHeights[K]*Scale > Floor) GroundHeights[K] = FMath::Max(0,FMath::RoundToInt(Floor/Scale));
	}
}

namespace
{
	struct FCoastPoint
	{
		double Ground = 0, Z = 0, Light = 0, Sand = 0;
		bool Exposed = false;
	};

	// The cliffs' look at a spot (FOTGStructures::Coast), blended where one stretch meets the next
	struct FCliff
	{
		FVector3f Rock = FVector3f(.176f, .139f, .106f);   // (the game's own: M_Coast's pale ledges)
		float Layered = 0, Blocky = 0, Columns = 0, Plants = 0, RockFoot = 0;
		float Broken() const { return Layered + Blocky + Columns; }
	};
	struct FCliffs
	{
		struct FOne { FCliff Look; FVector2D At; double Radius; };
		TArray<FOne> All;
		bool bBroken = false;

		// Regional: what the material multiplies every coast by, taken out of a colour that was asked for
		FCliffs(const FOTGStructures& S, FVector2D Origin, FLinearColor Regional)
		{
			// (a photo's colour is the rock in the sun: about this much of it is the rock's own)
			constexpr float Own = .36f;
			for (const FOTGCoastLook& C : S.Coast)
			{
				FOne& O = All.AddDefaulted_GetRef();
				O.At = FVector2D(C.X - Origin.X, Origin.Y - C.Z);
				O.Radius = C.Radius;
				if (!C.Rock.IsEmpty())
				{
					// (and a photo's colours are stronger than the thing itself)
					FLinearColor L = FLinearColor(FColor::FromHex(C.Rock.Mid(1)));
					L = L.Desaturate(.12f);
					O.Look.Rock = FVector3f(L.R / FMath::Max(.05f, Regional.R), L.G / FMath::Max(.05f, Regional.G), L.B / FMath::Max(.05f, Regional.B)) * Own;
				}
				(C.Face == TEXT("layered") ? O.Look.Layered : C.Face == TEXT("columns") ? O.Look.Columns : O.Look.Blocky) = C.Face == TEXT("smooth") ? 0.f : C.Broken;
				O.Look.Plants = C.Plants;
				O.Look.RockFoot = C.bRockFoot;
				bBroken |= O.Look.Broken() > 0.f;
			}
		}
		FCliff At(FVector2D P) const
		{
			FCliff L;
			for (const FOne& O : All)
			{
				const float W = O.Radius > 0 ? 1.f - FMath::SmoothStep(.7f, 1.f, float((P - O.At).Size() / O.Radius)) : 1.f;
				if (W <= 0) continue;
				L.Rock = FMath::Lerp(L.Rock, O.Look.Rock, W);
				L.Layered = FMath::Lerp(L.Layered, O.Look.Layered, W); L.Blocky = FMath::Lerp(L.Blocky, O.Look.Blocky, W); L.Columns = FMath::Lerp(L.Columns, O.Look.Columns, W);
				L.Plants = FMath::Lerp(L.Plants, O.Look.Plants, W); L.RockFoot = FMath::Lerp(L.RockFoot, O.Look.RockFoot, W);
			}
			return L;
		}
	};

	float Hash(int32 X, int32 Y, int32 Z)
	{
		uint32 H = uint32(X) * 73856093u ^ uint32(Y) * 19349663u ^ uint32(Z) * 83492791u;
		H = (H ^ (H >> 13)) * 1274126177u;
		return float((H ^ (H >> 16)) & 0xffff) / 65535.f;
	}
	// The block a spot is in: how far out it stands (0-1), less near the joint with the next
	float Block(const FVector& P, bool bFlat)
	{
		const FIntVector C(FMath::FloorToInt32(P.X), FMath::FloorToInt32(P.Y), bFlat ? 0 : FMath::FloorToInt32(P.Z));
		double A = 1.e9, B = 1.e9;
		FIntVector Of = C;
		for (int32 K = bFlat ? 0 : -1; K <= (bFlat ? 0 : 1); ++K)
			for (int32 J = -1; J <= 1; ++J)
				for (int32 I = -1; I <= 1; ++I)
				{
					const FIntVector N(C.X + I, C.Y + J, C.Z + K);
					const FVector Q(N.X + Hash(N.X, N.Y, N.Z), N.Y + Hash(N.Y, N.Z, N.X + 7), bFlat ? P.Z : N.Z + Hash(N.Z, N.X, N.Y + 19));
					const double D = (Q - P).Size();
					if (D < A) { B = A; A = D; Of = N; } else B = FMath::Min(B, D);
				}
		return Hash(Of.X + 31, Of.Y, Of.Z) * .72f + .28f * float(FMath::SmoothStep(.02, .22, B - A));
	}
	// How far the rock stands out of the plain slope, metres (never in: the turf is under it)
	double Relief(const FVector& P, const FCliff& L)
	{
		const double Fine = FMath::PerlinNoise3D(P / 1.7) * .5 + .5, Wide = FMath::PerlinNoise3D(P / 7.3) * .5 + .5;
		double Out = 0;
		if (L.Blocky > 0) Out += L.Blocky * (1.15 * Block(P / FVector(2.9, 2.9, 2.1), false) + .42 * Block(P / 1.15, false));
		if (L.Columns > 0)
		{
			// (each broken off at its own heights)
			const FVector Q(P.X / 1.75, P.Y / 1.75, 0);
			const float Step = Hash(FMath::FloorToInt32(Q.X * .8), FMath::FloorToInt32(Q.Y * .8), FMath::FloorToInt32((P.Z + 3. * Wide) / 5.2));
			Out += L.Columns * (1.7 * Block(FVector(P.X / 4.8 + 9., P.Y / 4.8, 0), true) + .8 * Block(Q, true) + .5 * Step);
		}
		if (L.Layered > 0)
		{
			const double Bed = (P.Z + .15 * P.X - .08 * P.Y + 1.5 * Wide) / 1.05;
			const int32 N = FMath::FloorToInt32(Bed);
			const double Edge = FMath::SmoothStep(0., .16, Bed - N) * (1. - FMath::SmoothStep(.86, 1., Bed - N));
			Out += L.Layered * (Edge * (.25 + 1.1 * Hash(N, 3, 11)) + .35 * Block(P / FVector(2.6, 2.6, 1.05), false));
		}
		return Out + L.Broken() * (.32 * Fine + .75 * Wide);
	}

	// The height grid has one point a metre across but none down a face: a cliff 20 m high was a few long
	// triangles. Its long edges are split until they're short, then the rock pushed out of the slope.
	// An edge is split by its own two ends alone, so the sections either side of a seam still meet
	struct FRockVertex
	{
		FVector P, N;             // (metres, z up from still water)
		FVector4f Mask;           // (light, sand, height, how broken)
		FCliff Look;
		float Loose = 0;          // (how much of the relief it takes: none in sand, at the rim or on the flat)
	};
	void BreakFace(TArray<FRockVertex>& V, TArray<int32>& Tris, double Longest)
	{
		for (int32 Pass = 0; Pass < 6; ++Pass)
		{
			TMap<uint64, int32> Mid;
			TArray<int32> Out;
			Out.Reserve(Tris.Num() * 2);
			auto Split = [&](int32 A, int32 B) {
				if (A > B) Swap(A, B);
				const uint64 Key = uint64(A) << 32 | uint32(B);
				if (const int32* Had = Mid.Find(Key)) return *Had;
				int32 M = INDEX_NONE;
				if (FMath::Max(V[A].Loose, V[B].Loose) > .03f && FVector::DistSquared(V[A].P, V[B].P) > Longest * Longest)
				{
					FRockVertex X;
					const FRockVertex& S = V[A]; const FRockVertex& T = V[B];
					X.P = (S.P + T.P) * .5; X.N = (S.N + T.N).GetSafeNormal(); X.Mask = (S.Mask + T.Mask) * .5f; X.Loose = (S.Loose + T.Loose) * .5f;
					X.Look.Rock = (S.Look.Rock + T.Look.Rock) * .5f;
					X.Look.Layered = (S.Look.Layered + T.Look.Layered) * .5f; X.Look.Blocky = (S.Look.Blocky + T.Look.Blocky) * .5f; X.Look.Columns = (S.Look.Columns + T.Look.Columns) * .5f;
					X.Look.Plants = (S.Look.Plants + T.Look.Plants) * .5f;
					M = V.Add(X);
				}
				Mid.Add(Key, M);
				return M;
			};
			for (int32 T = 0; T < Tris.Num(); T += 3)
			{
				int32 C[3] = { Tris[T], Tris[T+1], Tris[T+2] }, M[3];
				int32 N = 0;
				for (int32 E = 0; E < 3; ++E) { M[E] = Split(C[E], C[(E+1)%3]); N += M[E] != INDEX_NONE; }
				if (N == 0) Out.Append({ C[0], C[1], C[2] });
				else if (N == 3) Out.Append({ C[0], M[0], M[2], M[0], C[1], M[1], M[2], M[1], C[2], M[0], M[1], M[2] });
				else
				{
					// (turned so the first edge is a split one, and with two the last isn't)
					int32 R = 0;
					while (M[R] == INDEX_NONE || (N == 2 && M[(R+1)%3] == INDEX_NONE)) ++R;
					const int32 A = C[R], B = C[(R+1)%3], D = C[(R+2)%3], AB = M[R], BD = M[(R+1)%3];
					if (N == 1) Out.Append({ A, AB, D, AB, B, D });
					else Out.Append({ AB, B, BD, A, AB, BD, A, BD, D });
				}
			}
			const bool bDone = Out.Num() == Tris.Num();
			Tris = MoveTemp(Out);
			if (bDone) break;
		}
		for (FRockVertex& X : V)
		{
			if (X.Loose <= 0) continue;
			const FVector Dir = (FVector(X.N.X, X.N.Y, 0).GetSafeNormal() + FVector(0, 0, .12)) * X.Loose;
			const double Out = Relief(X.P, X.Look);
			X.P += Dir * Out;
			const float B = X.Look.Broken();
			X.Mask.X = FMath::Lerp(X.Mask.X, float(FMath::SmoothStep(.25, 2.5, Out / FMath::Max(.15f, B))), FMath::Min(1.f, X.Loose * 1.5f));
		}
	}

	// The wave front runs along the intersection of the finished beach
	// and still water, including the boulders projecting into the sea.
	// The export's sea polygon alone misses those little inlets.
	otg::FGlbMesh SurfStrip(const TArray<FCoastPoint>& Points, const TArray<double>& Shape,
		int32 Stride, int32 Pad, int32 Margin, int32 X, int32 Y, int32 W, int32 H, double Step, double SeaM)
	{
		struct FSample
		{
			double Dist = 1.e6, Rock = 0.;
			int32 Index = INDEX_NONE;
		};
		TArray<FSample> Field;
		Field.SetNum(Points.Num());
		const int32 Start = Pad*(Stride+1);
		constexpr double Level = .03; // sea surface lift in metres
		bool Any = false;
		for (int32 J=-Margin; J<=H+Margin; ++J)
			for (int32 I=-Margin; I<=W+Margin; ++I)
			{
				const int32 K = Start+J*Stride+I;
				if (!Points[K].Exposed || Shape[K] > Level) continue;
				for (int32 L : {K-1,K+1,K-Stride,K+Stride})
				{
					if (Shape[L] <= Level || !Points[L].Exposed) continue;
					const double T = (Level-Shape[K]) / (Shape[L]-Shape[K]);
					const double Rock = 1.-Points[L].Sand;
					if (Field[K].Dist > T*Step) Field[K] = {T*Step, Rock};
					if (Field[L].Dist > (1.-T)*Step) Field[L] = {(1.-T)*Step, Rock};
					Any = true;
				}
			}
		otg::FGlbMesh Mesh;
		if (!Any) return Mesh;
		// Extend distance and shore type together. Overlap tiles by the
		// width of the incoming breaker so crests don't jump at seams.
		for (int32 Dir : {1,-1})
			for (int32 J=-Margin; J<=H+Margin; ++J)
				for (int32 I=-Margin; I<=W+Margin; ++I)
				{
					const int32 K = Start + (Dir>0 ? J : H-J)*Stride + (Dir>0 ? I : W-I);
					auto Relax = [&](int32 Offset, double Length)
					{
						const FSample& Neighbour = Field[K-Dir*Offset];
						if (Neighbour.Dist + Length < Field[K].Dist)
							Field[K] = {Neighbour.Dist + Length, Neighbour.Rock};
					};
					Relax(1,Step); Relax(Stride,Step);
					Relax(Stride-1,Step*UE_SQRT_2); Relax(Stride+1,Step*UE_SQRT_2);
				}
		auto Vertex = [&](int32 K)
		{
			FSample& V = Field[K];
			if (V.Index != INDEX_NONE) return V.Index;
			const double D = Shape[K] > Level ? -V.Dist : V.Dist;
			const double Rock = (4.*V.Rock + Field[K-1].Rock + Field[K+1].Rock + Field[K-Stride].Rock + Field[K+Stride].Rock)/8.;
			// The last few centimetres keep the thin return flow above
			// the sand. UV0 carries signed metres and hardness, UV1.x
			// the shore's elevation above water for the uprush limit.
			V.Index = Mesh.Positions.Emplace((X+K%Stride-Pad)*Step, SeaM + FMath::Max(Level, Shape[K]) + .035, (Y+K/Stride-Pad)*Step);
			Mesh.Colors.Emplace(D, Rock, Shape[K]-Level, 1.f);
			return V.Index;
		};
		auto InRange = [&](int32 K)
		{
			return Shape[K] <= Level ? Field[K].Dist < 14. :
				Points[K].Exposed && Field[K].Dist < 9. && Shape[K] < 3.;
		};
		for (int32 J=0; J<H; ++J)
			for (int32 I=0; I<W; ++I)
			{
				const int32 K = Start+J*Stride+I;
				if (!InRange(K) && !InRange(K+1) && !InRange(K+Stride) && !InRange(K+Stride+1)) continue;
				const int32 A=Vertex(K), B=Vertex(K+1), C=Vertex(K+Stride), D=Vertex(K+Stride+1);
				Mesh.Indices.Append({A,C,B, B,C,D});
			}
		return Mesh;
	}
}

bool FOTGCourseWater::BuildCoast(const FSeaGrid& Grid, double Level)
{
	UMaterialInterface* Material = Load<UMaterialInterface>(TEXT("M_Coast"));
	if (!Material) return false;
	if (const auto* Region=FOTGScenery::For(Course)) Material=Region->RegionalStone(Material);

	const auto& Data = *Course->Data;
	const double Step = Data.MetresPerSample, SeaM = Level * .01;
	const auto* Site = FOTGScenery::For(Course);
	const FCliffs Cliffs(Data.Structures, FVector2D(Data.HeightX0, Data.HeightZ1), Site ? Site->Profile().Rock : FLinearColor::White);
	Course->Turf.CliffShrubs.Reset();
	const FVector2D Min = Grid.C - Grid.Half;
	const int32 Size = Grid.Size;
	auto DistanceM = [&](FVector2D P)
	{
		const double X = (P.X * 100. - Min.X) / Grid.CellX - .5;
		const double Y = (P.Y * 100. - Min.Y) / Grid.CellY - .5;
		const int32 I = FMath::FloorToInt(X), J = FMath::FloorToInt(Y);
		if (I < 0 || J < 0 || I >= Size-1 || J >= Size-1) return 1.e6;
		const int32 K = J*Size + I;
		const auto& D = Grid.FromWater;
		return FMath::BiLerp(double(D[K]), double(D[K+1]), double(D[K+Size]), double(D[K+Size+1]), X-I, Y-J);
	};
	auto Height = [&](FVector2D P) { return Course->Ground.GroundAt(P.X*100., P.Y*100.) * .01 - SeaM; };
	// Local relief separates shelves at the foot of bluffs from open
	// beaches. Sample inland as well as across the beach, ignoring the
	// steep drop on the submerged side of the exported waterline.
	auto Rise = [&](FVector2D P, double Radius, double H)
	{
		const FVector2D X(Radius,0), Y(0,Radius);
		const FVector2D A = (X+Y)*UE_INV_SQRT_2, B = (X-Y)*UE_INV_SQRT_2;
		auto High = [&](FVector2D Axis) { return FMath::Max(Height(P+Axis), Height(P-Axis)); };
		return FMath::Max(FMath::Max(High(X), High(Y)), FMath::Max(High(A), High(B))) - FMath::Max(H,0.);
	};
	UMaterialInterface* Surf = EwsSea && !FParse::Param(FCommandLine::Get(), TEXT("nosurf"))
		&& FPackageName::DoesPackageExist(FString(Runtime) / TEXT("M_Surf")) ? Load<UMaterialInterface>(TEXT("M_Surf")) : nullptr;
	auto Sample = [&](int32 I, int32 J)
	{
		const FVector2D P(I*Step,J*Step);
		const double H = Height(P);
		FCoastPoint V;
		V.Ground = H;
		V.Z = H - .52;
		if (H < -2.8 || H > 38.) return V;
		const double D = DistanceM(P);
		if (D > 59.) return V;
		const double Noise = FMath::PerlinNoise2D(P/16.);
		const double Chip = FMath::PerlinNoise2D(P/3.4);
		// Require a drop as well as a rise. Gentle uphill rough beyond
		// a tee can have just as much rise as the toe of a cliff.
		const FVector2D X(3.,0), Y(0,3.);
		const double Low = FMath::Min(FMath::Min(Height(P+X), Height(P-X)), FMath::Min(Height(P+Y), Height(P-Y)));
		const double Drop = (H - FMath::Max(Low,0.)) / 3.;
		const double Up = Rise(P, 3., H) / 3.;
		const double Grade = FMath::Max(Drop, Up);
		const double LocalRise = Rise(P, Step, H) / Step;
		// Include ledges part way down a face. At the crest, where the
		// ground levels off, stop below the skyline and leave a grass lip.
		const double Back = Rise(P, 8., H);
		const bool Shelf = D < 20. && H < 7.5 && Back > 1.35 && H > 0.;
		using S = otg::Surface;
		const S Lie = S(Data.SurfaceCodeAt(Data.HeightX0 + P.X, Data.HeightZ1 - P.Y));
		if (Lie != S::None && Lie != S::Oob && Lie != S::Water && Lie != S::Rough && Lie != S::DeepRough &&
			Lie != S::Native && !(Lie == S::Sand && D < 14. && (Grade > .75 || Shelf))) return V;
		const double Beach = 1.95 + .58*Noise + .18*Chip;
		const double Edge = .43 + .085*Noise;
		// On broad tidal flats follow the first rise in the land. Ending
		// midway across a flat lets isolated wave crests poke through it.
		const double Flat = 1. - FMath::SmoothStep(.18, .85, H);
		const double Inland = 23. + 6.*Noise + 24.*Flat - D;
		if (H > Beach && !Shelf)
		{
			if (D > 16. + 1.55*H + 5.*Noise || Grade < Edge || (Drop < .24 && Up < .75)) return V;
			if (LocalRise < .28 && Back < 1.7 && Drop < 1.6) return V;
		}
		else if (Inland < -1.5 && !Shelf) return V;
		const double Headland = FMath::SmoothStep(3., 12., Rise(P, 18., H));
		const double Face = FMath::SmoothStep(.23, .59, Grade + .08*Noise);

		// Low ledges break into isolated outcrops in the wash. Tilt the
		// beds with the material's strata, recessing the broken joints.
		const double Reef = FMath::SmoothStep(.13, .58, Noise + .54*Chip + .52*Headland - .045*D);
		const double Rock = FMath::Max(Face, Reef);
		const double Bed = (H + .15*P.X - .08*P.Y)*.36 + .4*Noise + .13*Chip;
		const double Phase = Bed - FMath::FloorToDouble(Bed);
		const double Lip = FMath::SmoothStep(.04,.25,Phase) - Phase;
		const double Crack = 1.-FMath::SmoothStep(.02,.17,FMath::Abs(FMath::PerlinNoise2D(P/6.) + .26*Chip));
		const double Block = FMath::Clamp(.53 + .54*Noise + .44*Chip + .36*Lip - .33*Crack, 0., 1.);
		// Recess the upper lip into the sod. Larger blocks belong at
		// the base, where fallen stone accumulates in the splash zone.
		const double Toe = 1.-FMath::SmoothStep(.5,4.,H);
		const double LipCover = FMath::SmoothStep(.14, .68, LocalRise);
		const double Lift = Rock * (.10 + Block * (.48*LipCover + Toe*(.48 + .68*Headland)));
		// The survey has stair steps several metres tall. Bring rubble up
		// against their bases, varying its depth along the face.
		const double MeanRise = (LocalRise*Step + Rise(P, 2., H) + Up*3.) / 3.;
		const double Talus = FMath::Max(0., MeanRise-1.35) * (.34 + .24*Block);
		// Some exports flatten a shelf just centimetres above the sea.
		// Give it a gentle swash slope so waves retreat before the grass.
		const double Ramp = FMath::SmoothStep(0., 12., D) * (.82 + .21*Noise) * FMath::SmoothStep(0.,7.,Inland);
		V.Z = (H < 0. ? H : FMath::Max(H, Ramp)) + .05 + Lift + Talus;
		// Intersect the grass at a continuous distance contour between
		// samples instead of tracing the steps of the terrain grid.
		if (H <= Beach && !Shelf)
			V.Z = FMath::Min(V.Z, H + Inland*.115);
		else if (H > Beach && !Shelf)
			V.Z = FMath::Min(V.Z, H + .025 + 1.8*FMath::Max(0., LocalRise-.26));
		if (V.Z < -1.2) return V;
		V.Light = .32 + .55*Block;
		V.Sand = (1.-Rock) * (1.-FMath::SmoothStep(1.4,2.4,H)) * (1. - (Cliffs.All.Num() ? Cliffs.At(P).RockFoot : 0.));
		V.Exposed = V.Z > H;
		return V;
	};

	// Small independent sections for culling. The one-sample rim sinks
	// into the original terrain. UV0 holds light and sand, UV1.x height
	// above water (MeshFromGlb unpacks these from the colour channels).
	// Each relaxation pass needs one neighbouring row. Include another
	// for the slope so adjacent sections agree on both height and normal.
	constexpr int32 Passes = 5;
	const int32 Margin = Surf ? FMath::CeilToInt(16./Step) : 0, Pad = Passes + 1 + Margin;
	const int32 N = Data.HeightSamples - 1, Side = Course->Ground.TileQuads, Stride = Side+1+2*Pad;
	if (Side <= 0) return false;
	TBitArray<>& Coast = Course->Turf.Coast;
	Coast.Init(false, (N+1)*(N+1));
	TArray<FCoastPoint> Points;
	Points.SetNum(Stride*Stride);
	TArray<double> Shape, Next;
	Shape.SetNumUninitialized(Points.Num());
	Next.SetNumUninitialized(Points.Num());
	auto At = [Stride,Pad](int32 I, int32 J) { return (J+Pad)*Stride + I+Pad; };
	TArray<int32> Index;
	int32 Triangles = 0, SurfTriangles = 0;
	for (int32 Y = 0; Y < N; Y += Side)
		for (int32 X = 0; X < N; X += Side)
		{
			const int32 W = FMath::Min(Side,N-X), H = FMath::Min(Side,N-Y);
			const FVector2D Mid((X+W*.5)*Step,(Y+H*.5)*Step);
			if (!Course->Ground.GroundDrawnAt(Mid.X*100.,Mid.Y*100.) || DistanceM(Mid) > 72. + Step*Side*.8) continue;
			bool Any = false;
			for (int32 J=-Pad; J<=H+Pad; ++J)
				for (int32 I=-Pad; I<=W+Pad; ++I)
				{
					const int32 K = At(I,J);
					FCoastPoint& V = Points[K];
					V = Sample(X+I,Y+J);
					// The buried rim only closes the mesh. Don't let it
					// pull the face down or tilt its normals at the crest.
					Shape[K] = FMath::Max(V.Z, V.Ground);
					if (V.Exposed)
					{
						if (I>=0 && J>=0 && I<=W && J<=H) Coast[(Y+J)*(N+1)+X+I] = true;
						Any = true;
					}
				}
			if (!Any) continue;
			// Round survey steps with a binomial filter, constrained above
			// the terrain. Leave the sand ramp and waterline in place.
			for (int32 R=Passes+Margin; R>Margin; --R)
			{
				for (int32 J=-R; J<=H+R; ++J)
					for (int32 I=-R; I<=W+R; ++I)
					{
						const int32 K = At(I,J);
						const FCoastPoint& V = Points[K];
						Next[K] = Shape[K];
						if (!V.Exposed) continue;
						auto Row = [&](int32 C) { return Shape[C-1] + 2.*Shape[C] + Shape[C+1]; };
						const double Mean = (Row(K-Stride) + 2.*Row(K) + Row(K+Stride)) / 16.;
						const double Weight = (1.-V.Sand) * FMath::SmoothStep(.15,1.6,V.Ground);
						Next[K] = FMath::Lerp(Shape[K], FMath::Max(V.Ground+.055, Mean), Weight);
					}
				Swap(Shape,Next);
			}
			if (Surf)
			{
				const auto Strip = SurfStrip(Points,Shape,Stride,Pad,Margin,X,Y,W,H,Step,SeaM);
				if (!Strip.Indices.IsEmpty())
				{
					auto* Waves = MeshFromGlb(Course,Strip,Data.LevelOrigin,0,true,Surf);
					Waves->SetCastShadow(false);
					Waves->SetHiddenInSceneCapture(true);
					Waves->SetBoundsScale(1.1f);
					Course->Parts.Add(Waves);
					SurfTriangles += Strip.Indices.Num()/3;
				}
			}
			otg::FGlbMesh G;
			Index.Init(INDEX_NONE,Points.Num());
			auto Vertex = [&](int32 K)
			{
				if (Index[K] != INDEX_NONE) return Index[K];
				const FCoastPoint& V = Points[K];
				const double Px = (X+K%Stride-Pad)*Step, Py = (Y+K/Stride-Pad)*Step;
				double Z = V.Exposed ? Shape[K] : V.Z;
				// At the grass lip, cut the ground along a filtered contour
				// instead of outlining individual exposed grid points. Keep
				// the hidden side submerged and retain projecting ledges.
				if (V.Ground > 2. && Z < V.Ground + .4)
				{
					constexpr int32 Kernel[] = {1,4,6,4,1};
					int32 Cover = 0;
					for (int32 J=-2; J<=2; ++J)
						for (int32 I=-2; I<=2; ++I)
							if (Points[K+J*Stride+I].Exposed)
								Cover += Kernel[J+2]*Kernel[I+2];
					const double Edge = .45 * (Cover/256. - .54);
					const double Offset = V.Exposed ? Edge : FMath::Min(-.015, Edge);
					const double Blend = FMath::SmoothStep(2.,3.,V.Ground)
						* (1. - FMath::SmoothStep(.09,.4,Z-V.Ground))
						* (1. - FMath::SmoothStep(.8,1.,Cover/256.));
					Z = FMath::Lerp(Z, V.Ground + Offset, Blend);
				}
				Index[K] = G.Positions.Emplace(Px, SeaM + Z, Py);
				G.Colors.Emplace(V.Light,V.Sand,Z,1.f);
				// Centred slopes don't favour either diagonal of a quad.
				auto Slope = [&](int32 Across, int32 Along)
				{
					auto Delta = [&](int32 C) { return Shape[C-Across] - Shape[C+Across]; };
					return (Delta(K-Along) + 2.*Delta(K) + Delta(K+Along)) / (8.*Step);
				};
				G.Normals.Add(FVector3f(Slope(1,Stride), 1.f, Slope(Stride,1)).GetSafeNormal());
				return Index[K];
			};
			for (int32 J=0; J<H; ++J)
				for (int32 I=0; I<W; ++I)
				{
					const int32 K = At(I,J);
					if (!Points[K].Exposed && !Points[K+1].Exposed && !Points[K+Stride].Exposed && !Points[K+Stride+1].Exposed) continue;
					const int32 A=Vertex(K), B=Vertex(K+1), C=Vertex(K+Stride), D=Vertex(K+Stride+1);
					G.Indices.Append({A,C,B, B,C,D});
				}
			if (G.Indices.IsEmpty()) continue;
			TArray<FVector4f> Extra;
			if (!Cliffs.bBroken)
				for (const FVector3f& P : G.Positions) { const FCliff L = Cliffs.At(FVector2D(P.X, P.Z)); Extra.Add(FVector4f(L.Rock, L.Plants)); }
			TArray<FRockVertex> Rock;
			if (Cliffs.All.Num())
			{
				Rock.SetNum(G.Positions.Num());
				for (int32 I=0; I<Rock.Num(); ++I)
				{
					FRockVertex& V = Rock[I];
					const FVector3f& P = G.Positions[I], &Up = G.Normals[I];
					const FLinearColor C(G.Colors[I].R, G.Colors[I].G, G.Colors[I].B);
					V.P = FVector(P.X, P.Z, P.Y - SeaM); V.N = FVector(Up.X, Up.Z, Up.Y);
					V.Look = Cliffs.At(FVector2D(P.X, P.Z));
					V.Mask = FVector4f(C.R, C.G, C.B, FMath::Min(1.f, V.Look.Broken()));
					const FCoastPoint& Under = Points[FMath::RoundToInt(P.Z/Step-Y+Pad)*Stride + FMath::RoundToInt(P.X/Step-X)+Pad];
					V.Loose = Under.Exposed && V.Look.Broken() > 0 ? float((1.-FMath::SmoothStep(.55, .87, V.N.Z)) * (1.-Under.Sand)) : 0.f;
					// Shrubs keep to the gentler ledges above the spray, in patches
					if (Under.Exposed && V.Look.Plants > 0 && Under.Ground > 3.5 && V.N.Z > .38 && P.X >= X*Step && P.Z >= Y*Step && P.X < (X+W)*Step && P.Z < (Y+H)*Step)
					{
						const double Patch = FMath::PerlinNoise2D(FVector2D(P.X, P.Z) / 9.) * .5 + .5;
						if (Hash(FMath::RoundToInt32(P.X*10), FMath::RoundToInt32(P.Z*10), 5) < V.Look.Plants * .16 * FMath::SmoothStep(.35, .65, Patch))
							Course->Turf.CliffShrubs.Emplace(P.X*100., P.Z*100., .38 + .4*Hash(FMath::RoundToInt32(P.X*10), 9, FMath::RoundToInt32(P.Z*10)));
					}
				}
			}
			if (Cliffs.bBroken)
			{
				BreakFace(Rock, G.Indices, .8);
				G.Positions.Reset(); G.Normals.Reset(); G.Colors.Reset();
				for (const FRockVertex& V : Rock)
				{
					G.Positions.Emplace(V.P.X, V.P.Z + SeaM, V.P.Y);
					G.Normals.Emplace(V.N.X, V.N.Z, V.N.Y);
					G.Colors.Emplace(V.Mask.X, V.Mask.Y, V.Mask.Z, V.Mask.W);
					Extra.Add(FVector4f(V.Look.Rock, V.Look.Plants));
				}
			}
			else for (auto& C : G.Colors) C.A = 0.f;
			Course->Parts.Add(MeshFromGlb(Course,G,Data.LevelOrigin,0,true,Material,false,false,&Extra));
			Triangles += G.Indices.Num()/3;
		}
	// (the bushes were planted before the sea was made)
	if (Course->Turf.CliffShrubs.Num()) Course->Trees.BuildBushes();
	UE_LOG(LogTemp, Display, TEXT("Sea: coastal rock and sand, %d triangles, surf %d, %d looks, %d shrubs"), Triangles, SurfTriangles, Cliffs.All.Num(), Course->Turf.CliffShrubs.Num());
	return Triangles > 0;
}
