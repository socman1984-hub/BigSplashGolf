// Drawing the putt-putt (see OTGMiniGolf.h): the lawn, the lanes, the boards, the signs, the
// features (windmill, tunnel) and the surroundings.

#include "Round/OTGMiniGolf.h"

#include "Algo/Reverse.h"
#include "Async/ParallelFor.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Font.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Course/OTGCourseData.h"
#include "Course/OTGCourseSubsystem.h"
#include "Physics/OTGBallPhysics.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "World/OTGCourseParts.h"
#include "World/OTGScenery.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGMiniGolf, Log, All);

#include "Round/OTGMiniGolfLayout.h"

namespace
{
	// (a piece's front turned to the player on the tee: +X of it down the page, the level's +Y)
	const FQuat ToPlayer(FVector::UpVector, HALF_PI);

	// A made mesh in the Big Splash set's own material: Kind 4 is turf (its woven pile), 0 plain (make_furniture.py). False without it
	bool Cloth(UProceduralMeshComponent* P, int32 Section, const FMeshOut& M, const FLinearColor& C, double Repeat, int32 Kind = 4)
	{
		UStaticMesh* Of = FOTGScenery::Furniture(TEXT("MiniBoard"));
		if (!Of) return false;
		TArray<FVector2D> UV = M.UV, Finish, Kinds;
		for (FVector2D& U : UV) U *= Repeat;
		Finish.Init(FVector2D(Kind == 4 ? 0.95 : 0.4, 0), UV.Num());
		Kinds.Init(FVector2D(Kind, 0), UV.Num());
		TArray<FLinearColor> Col;
		Col.Init(FLinearColor(FMath::Pow(C.R, 1 / 2.2f), FMath::Pow(C.G, 1 / 2.2f), FMath::Pow(C.B, 1 / 2.2f)), UV.Num());
		P->CreateMeshSection_LinearColor(Section, M.V, M.T, M.N, UV, Finish, Kinds, TArray<FVector2D>(), Col, TArray<FProcMeshTangent>(), false);
		P->SetMaterial(Section, Of->GetMaterial(0));
		return true;
	}
}

bool AOTGMiniGolf::Put(const FString& Name, const FVector& At, const FQuat& Q, const FLinearColor& Enamel, const FVector& Scale)
{
	const FString Key = Name + FString::Printf(TEXT(" %08x"), Enamel.ToFColor(true).ToPackedARGB());
	FPieces* P = Pieces.Find(Key);
	if (!P)
	{
		UStaticMesh* M = FOTGScenery::Furniture(TEXT("Mini") + Name);
		if (!M) return false;
		P = &Pieces.Add(Key);
		P->Mesh = M;
		P->Enamel = Enamel;
	}
	P->Xfs.Add(FTransform(Q, At, Scale));
	return true;
}

void AOTGMiniGolf::StandAll()
{
	for (const auto& KV : Pieces)
	{
		UHierarchicalInstancedStaticMeshComponent* C = NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
		C->SetStaticMesh(KV.Value.Mesh);
		C->SetNumCustomDataFloats(6);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetMobility(EComponentMobility::Movable);
		C->SetupAttachment(RootComponent);
		C->RegisterComponent();
		C->AddInstances(KV.Value.Xfs, false, true);
		FOTGScenery::DressFurniture(C, FLinearColor(.117f, .054f, .023f), KV.Value.Enamel);
	}
	Pieces.Reset();
}

// The lawn: mown in stripes inside the fence, rougher beyond, rising gently to the trees (not under
// the lanes' felt); and a wide meadow round it all
void AOTGMiniGolf::BuildLawn()
{
	const double Cell = 0.3;
	const double X0 = GridX0, Z0 = GridZ0;
	const int32 NI = FMath::FloorToInt32((GridX1 - X0) / Cell), NJ = FMath::FloorToInt32((GridZ1 - Z0) / Cell);
	FMeshOut Sec[3];
	TArray<int32> Ids[3];
	for (TArray<int32>& A : Ids) A.Init(-1, (NI + 1) * (NJ + 1));
	auto Vert = [&](int32 S, int32 I, int32 J) {
		int32& Id = Ids[S][J * (NI + 1) + I];
		if (Id < 0)
		{
			const double X = X0 + I * Cell, Z = Z0 + J * Cell;
			const FVector3d N = Normal(X, Z);
			Id = Sec[S].Vert(W(X, HeightAt(X, Z) - 0.008, Z), FVector(N.X, -N.Z, N.Y));
		}
		return Id;
	};
	const TArray<FMiniHole>& All = Holes();
	for (int32 J = 0; J < NJ; J++)
		for (int32 I = 0; I < NI; I++)
		{
			const double X = X0 + I * Cell, Z = Z0 + J * Cell, CX = X + Cell / 2, CZ = Z + Cell / 2;
			// (under a lane's felt: left out)
			bool bUnder = false;
			for (const FMiniHole& M : All)
				if (CX > M.Min.X && CX < M.Max.X && CZ > M.Min.Y && CZ < M.Max.Y && InPoly(M.LaneAbs, X, Z) && InPoly(M.LaneAbs, X + Cell, Z) && InPoly(M.LaneAbs, X, Z + Cell) && InPoly(M.LaneAbs, X + Cell, Z + Cell))
					bUnder = true;
			if (bUnder) continue;
			const bool bLawn = CX >= LawnMin.X && CX <= LawnMax.X && CZ >= LawnMin.Y && CZ <= LawnMax.Y;
			const int32 S = !bLawn ? 2 : (FMath::FloorToInt32((CX - LawnMin.X) / 1.75) & 1);
			const int32 A = Vert(S, I, J), B = Vert(S, I + 1, J), C = Vert(S, I, J + 1), Dd = Vert(S, I + 1, J + 1);
			Sec[S].Tri(A, B, Dd, FVector::UpVector);
			Sec[S].Tri(A, Dd, C, FVector::UpVector);
		}
	UProceduralMeshComponent* P = NewProc();
	const FLinearColor Colours[3] = { Hex(0x4a8a3a), Hex(0x55963f), Hex(0x4a7f38) };
	const FLinearColor Grass[3] = { FLinearColor(.034f, .088f, .018f), FLinearColor(.047f, .112f, .025f), FLinearColor(.034f, .074f, .018f) };
	bool bCloth = false;
	for (int32 S = 0; S < 3; S++)
	{
		if (Cloth(P, S, Sec[S], Grass[S], 0.8)) { bCloth = true; continue; }
		P->CreateMeshSection_LinearColor(S, Sec[S].V, Sec[S].T, Sec[S].N, Sec[S].UV, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
		P->SetMaterial(S, Mat(Colours[S]));
	}
	// the meadow beyond, out to the horizon
	// (ours: turf for 300 m round, and the plain slab well under it: right under, it shaded the woods' floor black)
	if (bCloth)
	{
		FMeshOut M;
		// (round the lawn's own ground, not under it: the ponds are lower)
		auto Fill = [&](double FX0, double FX1, double FZ0, double FZ1) {
			const int32 NX = FMath::CeilToInt32((FX1 - FX0) / 20), NZ = FMath::CeilToInt32((FZ1 - FZ0) / 20);
			const double DX = (FX1 - FX0) / NX, DZ = (FZ1 - FZ0) / NZ;
			for (int32 J = 0; J < NZ; J++)
				for (int32 I = 0; I < NX; I++)
				{
					const double A = FX0 + I * DX, B = A + DX, C = FZ0 + J * DZ, D = C + DZ;
					M.Quad(W(A, -0.02, C), W(B, -0.02, C), W(B, -0.02, D), W(A, -0.02, D), FVector::UpVector);
				}
		};
		const double In = 0.5;   // (a little under its edge)
		Fill(GridX0 - 300, GridX1 + 300, GridZ0 - 300, GridZ0 + In);
		Fill(GridX0 - 300, GridX1 + 300, GridZ1 - In, GridZ1 + 300);
		Fill(GridX0 - 300, GridX0 + In, GridZ0 + In, GridZ1 - In);
		Fill(GridX1 - In, GridX1 + 300, GridZ0 + In, GridZ1 - In);
		UProceduralMeshComponent* Round = NewProc();
		Cloth(Round, 0, M, Grass[2], 0.8);
		Round->SetCastShadow(false);
	}
	const FVector Mid = W((GridX0 + GridX1) / 2, bCloth ? -1.5 : -0.07, (GridZ0 + GridZ1) / 2);
	Box(Mid, FVector(600000, 600000, 10), FRotator::ZeroRotator, bCloth ? Grass[2] * 0.85f : Hex(0x4a8a35));
}

// The felt: each lane cut into 10 cm squares (clipped to its outline), every corner on the ground,
// so it follows the ramps, humps and banks
void AOTGMiniGolf::BuildLanes()
{
	const FLinearColor Felt = Hex(0x23803d);
	UProceduralMeshComponent* P = NewProc();
	FMeshOut M;
	const double C = 0.1;
	for (const FMiniHole& H : Holes())
	{
		for (double Z = FMath::FloorToDouble(H.Min.Y / C) * C; Z < H.Max.Y; Z += C)
			for (double X = FMath::FloorToDouble(H.Min.X / C) * C; X < H.Max.X; X += C)
			{
				const TArray<P2> Piece = ClipBox(H.LaneAbs, X, Z, X + C, Z + C);
				if (Piece.Num() < 3 || FMath::Abs(Area(Piece)) < 1e-8) continue;
				TArray<int32> Tris;
				Triangulate(Piece, Tris);
				TArray<int32> Ids;
				for (const P2& Q : Piece)
				{
					const FVector3d N = Normal(Q.X, Q.Y);
					Ids.Add(M.Vert(W(Q.X, HeightAt(Q.X, Q.Y) + 0.004, Q.Y), FVector(N.X, -N.Z, N.Y)));
				}
				for (int32 k = 0; k + 2 < Tris.Num(); k += 3) M.Tri(Ids[Tris[k]], Ids[Tris[k + 1]], Ids[Tris[k + 2]], FVector::UpVector);
			}
	}
	if (!Cloth(P, 0, M, FLinearColor(.018f, .090f, .030f), 2))
	{
		P->CreateMeshSection_LinearColor(0, M.V, M.T, M.N, M.UV, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
		P->SetMaterial(0, Mat(Felt));
	}
	P->SetCastShadow(false);
}

// The boards, in the hole's colour with a white cap, in pieces that follow the ground; posts with a
// coloured band; the blocks
void AOTGMiniGolf::BuildBoards()
{
	const FLinearColor White = Hex(0xf2f0ea);
	UInstancedStaticMeshComponent* Caps = Ism(CubeMesh, White);
	UInstancedStaticMeshComponent* PostIsm = Ism(CylinderMesh, White);
	for (const FMiniHole& H : Holes())
	{
		UInstancedStaticMeshComponent* Boards = Ism(CubeMesh, H.Colour);
		for (const FLaneEdge& E : Edges(H.LaneAbs))
		{
			const double Len = (E.B - E.A).Size();
			const int32 K = FMath::Max(1, FMath::CeilToInt32(Len / 0.4));
			for (int32 s = 0; s < K; s++)
			{
				const P2 Off = E.N * (WallT / 2);
				const P2 Q0 = E.A + (E.B - E.A) * (double(s) / K) + Off, Q1 = E.A + (E.B - E.A) * (double(s + 1) / K) + Off;
				const double Ext = (s == 0 ? WallT / 2 : 0) + (s == K - 1 ? WallT / 2 : 0);
				const FVector A = W(Q0.X, HeightAt(Q0.X, Q0.Y), Q0.Y), B = W(Q1.X, HeightAt(Q1.X, Q1.Y), Q1.Y);
				const FVector Along = (B - A).GetSafeNormal();
				const FQuat Q = FRotationMatrix::MakeFromXZ(Along, FVector::UpVector).ToQuat();
				const FVector Up = Q.GetUpVector();
				// (each side's first and last piece reach past the corner to meet the next side)
				const double L = (B - A).Size() + Ext * 100;
				const FVector Mid = (A + B) / 2;
				if (Put(TEXT("Board"), Mid, Q, H.Colour, FVector(L / 100, 1, 1))) continue;
				Boards->AddInstance(FTransform(Q, Mid + Up * ((WallUp - WallDown) / 2 * 100), FVector(L / 100, WallT, WallUp + WallDown)), true);
				Caps->AddInstance(FTransform(Q, Mid + Up * (WallUp * 100 + 0.6), FVector(L / 100, WallT + 0.012, 0.012)), true);
			}
		}
		UInstancedStaticMeshComponent* Band = Ism(CylinderMesh, H.Colour);
		for (const P2& Q : H.Posts)
		{
			const P2 A = H.Abs(Q);
			const FVector G = W(A.X, HeightAt(A.X, A.Y), A.Y);
			if (Put(TEXT("Post"), G, FQuat::Identity, H.Colour)) continue;
			PostIsm->AddInstance(FTransform(FQuat::Identity, G + FVector(0, 0, 7), FVector(0.12, 0.12, 0.24)), true);
			Band->AddInstance(FTransform(FQuat::Identity, G + FVector(0, 0, 12), FVector(0.124, 0.124, 0.06)), true);
		}
		// the blocks: their outline from below the felt to the boards' height
		for (const TArray<P2>& B : H.Blocks)
		{
			TArray<P2> A;
			double G0 = 1e9;
			for (const P2& Q : B) { A.Add(H.Abs(Q)); G0 = FMath::Min(G0, HeightAt(A.Last().X, A.Last().Y)); }
			if (Area(A) < 0) Algo::Reverse(A);
			FMeshOut M;
			const double Y0 = G0 - 0.03, Y1 = G0 + WallUp + 0.01;
			TArray<int32> Tris;
			Triangulate(A, Tris);
			TArray<int32> Top;
			for (const P2& Q : A) Top.Add(M.Vert(W(Q.X, Y1, Q.Y), FVector::UpVector));
			for (int32 k = 0; k + 2 < Tris.Num(); k += 3) M.Tri(Top[Tris[k]], Top[Tris[k + 1]], Top[Tris[k + 2]], FVector::UpVector);
			for (const FLaneEdge& E : Edges(A))
				M.Quad(W(E.A.X, Y0, E.A.Y), W(E.B.X, Y0, E.B.Y), W(E.B.X, Y1, E.B.Y), W(E.A.X, Y1, E.A.Y), FVector(E.N.X, -E.N.Y, 0));
			UProceduralMeshComponent* P = NewProc();
			if (Cloth(P, 0, M, H.Colour, 1, 0)) continue;
			P->CreateMeshSection_LinearColor(0, M.V, M.T, M.N, M.UV, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
			P->SetMaterial(0, Mat(H.Colour));
		}
	}
}

// A sign on two posts, turned to face a spot: lines of text (the first big), Wm x Hm, its bottom
// Lift above the ground, a coloured stripe along its top
void AOTGMiniGolf::Sign(double X, double Z, double FaceX, double FaceZ, const TArray<FString>& Lines, double Wm, double Hm, double Lift, const FLinearColor& Stripe)
{
	const double G = HeightAt(X, Z);
	const FVector Base = W(X, G, Z);
	const FVector To = W(FaceX, G, FaceZ) - Base;
	const FRotator Rot(0, To.Rotation().Yaw, 0);
	const FVector Fwd = Rot.Vector(), Side = FRotationMatrix(Rot).GetUnitAxis(EAxis::Y);
	const FLinearColor Wood = Hex(0x6b4a2e), Board = Hex(0xf6f3ea);
	// (the Big Splash signs, a hole's and the big one: their stripe's across the top of the board, and the words go on the cream)
	const bool bBig = Wm > 2;
	const bool bOurs = Put(bBig ? TEXT("Welcome") : TEXT("Sign"), Base, Rot.Quaternion(), Stripe);
	const double Top = bBig ? 262 : 82, High = bBig ? 116 : 41, Wide = bBig ? 380 : 63;
	for (const double S : { -1.0, 1.0 })
		if (!bOurs) Box(Base + Side * (S * Wm * 40) + FVector(0, 0, (Lift + Hm * 0.5) * 50), FVector(5, 5, (Lift + Hm * 0.5) * 100), Rot, Wood);
	const FVector Centre = Base + FVector(0, 0, (Lift + Hm / 2) * 100);
	if (!bOurs) Box(Centre, FVector(4, Wm * 100, Hm * 100), Rot, Board);
	if (!bOurs) Box(Centre + FVector(0, 0, Hm * 50 - 4), FVector(4.6, Wm * 100 + 1, 8), Rot, Stripe);
	const double Big = Hm * 100 * (Lines.Num() > 2 ? 0.34 : 0.4), Small = Big * 0.5;
	double Y = Hm * 50 - 10;
	double Down = Top;
	for (int32 i = 0; i < Lines.Num(); i++)
	{
		// (ours: as big as fits across and down)
		double Size = i == 0 ? Big : Small;
		if (bOurs) Size = FMath::Min(i == 0 ? High * (Lines.Num() > 2 ? 0.44 : 0.55) : High * (Lines.Num() > 2 ? 0.23 : 0.26), Wide / (0.56 * FMath::Max(1, Lines[i].Len())));
		UTextRenderComponent* T = NewObject<UTextRenderComponent>(this);
		T->SetupAttachment(RootComponent);
		T->SetText(FText::FromString(Lines[i]));
		T->SetHorizontalAlignment(EHTA_Center);
		T->SetVerticalAlignment(EVRTA_TextTop);
		T->SetWorldSize(Size);
		T->SetTextRenderColor(FColor(40, 40, 44));
		T->SetCastShadow(false);
		T->SetRelativeLocationAndRotation(bOurs ? Base + Fwd * (bBig ? 4.9 : 2.5) + FVector(0, 0, Down) : Centre + Fwd * 2.6 + FVector(0, 0, Y), Rot);
		T->RegisterComponent();
		Y -= Size * 1.05;
		Down -= Size * 1.06;
	}
}

void AOTGMiniGolf::BuildFeatures()
{
	const TArray<FMiniHole>& All = Holes();
	for (int32 i = 0; i < All.Num(); i++)
	{
		const FMiniHole& H = All[i];
		// the tee mat
		if (!Put(TEXT("TeeMat"), W(H.At.X, HeightAt(H.At.X, H.At.Y) + 0.004, H.At.Y - 0.05), ToPlayer, FLinearColor::Black, FVector(1, 1, 0.35)))
			Box(W(H.At.X, HeightAt(H.At.X, H.At.Y) + 0.0045, H.At.Y - 0.05), FVector(50, 34, 0.3), FRotator::ZeroRotator, Hex(0x2b2d2f));
		// the hole's sign beside the lane, facing the tee
		const double SX = H.Min.X - 0.9, SZ = H.At.Y + 1.4;
		Sign(SX, SZ, H.At.X, H.At.Y - 2.6, { FString::FromInt(i + 1), H.Name, FString::Printf(TEXT("Par %d"), H.Par) }, 0.72, 0.5, 0.4, H.Colour);
		if (H.bMill) BuildWindmill(i);
		if (H.bTunnel) BuildTunnel(i);
		if (H.bVolcano)
		{
			// rocks round the crater's rim, outside the boards
			const P2 C = H.Abs(H.VolC);
			for (int32 k = 0; k < 22; k++)
			{
				// (all round but where the lane comes in, from the south)
				const double A = -PI + 0.6 + k * (2 * PI - 1.2) / 21, Wob = 0.06 * FMath::Sin(k * 2.3);
				// (just outside the boards, however wide this one is)
				double R = 1.2;
				while (R < 5 && (InPoly(H.LaneAbs, C.X + FMath::Sin(A) * R, C.Y + FMath::Cos(A) * R) || NearEdge(H.LaneAbs, C.X + FMath::Sin(A) * R, C.Y + FMath::Cos(A) * R) < 0.2)) R += 0.02;
				R += FMath::Abs(Wob);
				const double X = C.X + FMath::Sin(A) * R, Z = C.Y + FMath::Cos(A) * R;
				const double S = 0.16 + 0.07 * FMath::Abs(FMath::Sin(k * 1.7));
				if (Put(FString::Printf(TEXT("Rock%d"), k % 3), W(X, HeightAt(X, Z) + S * 0.18, Z), FQuat(FVector::UpVector, k * 2.1), FLinearColor::Black, FVector(S * 7.6))) continue;
				Shape(SphereMesh, W(X, HeightAt(X, Z) + S * 0.2, Z), FVector(S * 130, S * 110, S * 70), FRotator(0, k * 37, 0), Hex(k % 3 ? 0x5a5550 : 0x6e5f52));
			}
		}
		if (H.bPond)
		{
			TArray<FBox2D> R;
			PondRects(H, R);
			for (const FBox2D& B : R)
			{
				const P2 C = H.Abs(B.GetCenter()), S = B.GetSize();
				if (Put(TEXT("Water"), W(C.X, -0.032 - 0.005, C.Y), FQuat::Identity, FLinearColor::Black, FVector(S.X, S.Y, 1))) continue;
				Box(W(C.X, -0.032 - 0.005, C.Y), FVector(S.X * 100, S.Y * 100, 1), FRotator::ZeroRotator, Hex(0x2a6f9e));
			}
			// lily pads and the bridge: planks across, a beam each side
			for (const P2& L : { P2(-0.75, 4.4), P2(-0.5, 5.6), P2(0.8, 4.3), P2(0.62, 5.75), P2(1.0, 5.1) })
			{
				const P2 A = H.Abs(L);
				if (Put(L.X > 0.6 && L.X < 0.7 ? TEXT("Lotus") : TEXT("Lily"), W(A.X, -0.032, A.Y), FQuat(FVector::UpVector, L.X * 9 + L.Y))) continue;
				Shape(CylinderMesh, W(A.X, -0.031, A.Y), FVector(16, 16, 0.6), FRotator::ZeroRotator, Hex(0x3f8a2f));
			}
			const P2 Pink = H.Abs(P2(0.62, 5.75));
			const bool bOurs = FOTGScenery::Furniture(TEXT("MiniLotus")) != nullptr;
			if (!bOurs) Shape(SphereMesh, W(Pink.X, -0.02, Pink.Y), FVector(5, 5, 3), FRotator::ZeroRotator, Hex(0xf2a0c0));
			for (double Z = H.PondZ0 - 0.06; Z <= H.PondZ1 + 0.06; Z += 0.11)
			{
				const P2 A = H.Abs(P2(0, Z));
				if (Put(TEXT("Plank"), W(A.X, 0, A.Y), ToPlayer, FLinearColor::Black, FVector(1, H.Bridge * 2 + 0.08, 1))) continue;
				Box(W(A.X, 0.0025, A.Y), FVector(H.Bridge * 200 + 8, 9, 0.6), FRotator::ZeroRotator, Hex(0x9a6a3e));
			}
			for (const double S : { -1.0, 1.0 })
			{
				// (a rope rail each side, on the beam)
				const double Long = H.PondZ1 - H.PondZ0 + 0.1;
				const int32 Bays = FMath::Max(1, FMath::RoundToInt32(Long / 0.8));
				for (int32 b = 0; b < Bays && bOurs; b++)
				{
					const P2 A = H.Abs(P2(S * (H.Bridge + 0.055), H.PondZ0 - 0.05 + (b + 0.5) * Long / Bays));
					Put(TEXT("BridgeRail"), W(A.X, 0, A.Y), ToPlayer, FLinearColor::Black, FVector(Long / Bays / 0.8, 1, 1));
				}
				if (bOurs) continue;
				const P2 A = H.Abs(P2(S * (H.Bridge + 0.03), (H.PondZ0 + H.PondZ1) / 2));
				Box(W(A.X, -0.01, A.Y), FVector(4, (H.PondZ1 - H.PondZ0 + 0.2) * 100, 3), FRotator::ZeroRotator, Hex(0x6b4a2e));
			}
		}
	}
	// the flower beds between the holes
	const P2 Beds[] = { P2(-7.3, 4), P2(3.5, 3), P2(-7, 19.5), P2(4.5, 20), P2(-15.2, 12.5), P2(13.5, 12.5), P2(-3, 12.2), P2(8.5, 27.5), P2(-8, 27.8),
		P2(-7, 35), P2(2.6, 35.5), P2(8.4, 33.2), P2(-15.2, 26.5), P2(13.6, 26.5), P2(-8.5, 42.2), P2(3.5, 42.5), P2(13, 40), P2(-15, 40) };
	const FLinearColor Blooms[] = { Hex(0xe53950), Hex(0xffd23f), Hex(0xf3f3f3), Hex(0xb04fd8), Hex(0xff7a3d), Hex(0x3f7fe0) };
	UInstancedStaticMeshComponent* Bush = Ism(SphereMesh, Hex(0x2f6a2a));
	UInstancedStaticMeshComponent* Soil = Ism(CylinderMesh, Hex(0x4a3526), false);
	uint32 Seed = 5;
	auto Rnd = [&Seed]() { Seed = Seed * 1664525u + 1013904223u; return (Seed >> 8) / double(1 << 24); };
	auto Clear = [&](double X, double Z, double D) {
		for (const FMiniHole& M : All) if (InPoly(M.LaneAbs, X, Z) || NearEdge(M.LaneAbs, X, Z) < D) return false;
		return true;
	};
	for (const P2& B : Beds)
	{
		const bool bBed = Clear(B.X, B.Y, 1.5);
		const bool bOurs = FOTGScenery::Furniture(TEXT("MiniFlower")) != nullptr;
		if (bBed && !Put(TEXT("Bed"), W(B.X, HeightAt(B.X, B.Y), B.Y), FQuat::Identity)) Soil->AddInstance(FTransform(FQuat::Identity, W(B.X, HeightAt(B.X, B.Y), B.Y), FVector(2.6, 2.0, 0.03)), true);
		for (int32 k = 0; k < 70; k++)
		{
			const double A = Rnd() * 2 * PI, R = FMath::Sqrt(Rnd()) * 1.1, X = B.X + FMath::Cos(A) * R * 1.3, Z = B.Y + FMath::Sin(A) * R, C = Rnd();
			if (!Clear(X, Z, 0.45)) continue;
			const double Y = HeightAt(X, Z);
			// (planted a colour at a time, in drifts; no closer to the stones than their leaves)
			if (bOurs)
			{
				if (R > 0.95 || (!bBed && k % 2)) continue;
				const int32 Drift = int32(FMath::Frac((A / (2 * PI) + B.X * 0.37 + B.Y * 0.21) + 10) * 3) * 2 + (k % 7 == 0 ? 1 : 0);
				Put(TEXT("Flower"), W(X, Y + (bBed ? 0.05 * (1 - R * 0.6) : 0), Z), FQuat(FVector::UpVector, A * 5), Blooms[(Drift + int32(FMath::Abs(B.X))) % 6], FVector(0.85 + C * 0.4));
				continue;
			}
			Bush->AddInstance(FTransform(FQuat::Identity, W(X, Y + 0.06, Z), FVector(0.26, 0.26, 0.21)), true);
			Ism(SphereMesh, Blooms[FMath::Min(5, int32(C * 6))])->AddInstance(FTransform(FQuat::Identity, W(X + (C - 0.5) * 0.08, Y + 0.17, Z + (C - 0.5) * 0.06), FVector(0.1)), true);
		}
	}
}

// The windmill: a little house astride the lane with the tunnel through it, a roof and four sails
// turning across the tunnel's mouth
void AOTGMiniGolf::BuildWindmill(int32 Index)
{
	const FMiniHole& H = Holes()[Index];
	const double CX = H.At.X, Z0 = H.At.Y + H.MillZ, Z1 = Z0 + H.MillDepth, ZM = (Z0 + Z1) / 2, Half = H.MillHalf, HT = 1.5;
	const double Y = HeightAt(CX, ZM) - 0.02;
	const bool bOurs = Put(TEXT("Mill"), W(CX, HeightAt(CX, ZM), ZM), ToPlayer, FLinearColor(.055f, .16f, .30f), FVector(H.MillDepth / 1.6, 1, 1));
	const FLinearColor Wall = Hex(0x5d8fbf), Trim = Hex(0x7a4a2a), Roof = Hex(0xb8402e), Glass = Hex(0x2d4a66), Cream = Hex(0xf6f3ea);
	auto Block = [&](double X0, double X1, double Y0, double Y1, const FLinearColor& C) {
		Box(W(CX + (X0 + X1) / 2, Y + (Y0 + Y1) / 2, ZM), FVector((X1 - X0) * 100, H.MillDepth * 100, (Y1 - Y0) * 100), FRotator::ZeroRotator, C);
	};
	if (!bOurs)
	{
	Block(-0.9, -Half, 0, HT, Wall);
	Block(Half, 0.9, 0, HT, Wall);
	Block(-Half, Half, 0.26, HT, Wall);
	Block(-0.95, 0.95, HT, HT + 0.08, Trim);
	// (the tunnel's mouth framed in wood)
	Box(W(CX, Y + 0.28, Z0 - 0.01), FVector(Half * 200 + 10, 3, 5), FRotator::ZeroRotator, Trim);
	for (const double S : { -1.0, 1.0 }) Box(W(CX + S * (Half + 0.025), Y + 0.14, Z0 - 0.01), FVector(5, 3, 28), FRotator::ZeroRotator, Trim);
	// the roof: a cone, and the windows and a door on the front
	Shape(ConeMesh, W(CX, Y + HT + 0.08 + 0.5, ZM), FVector(215, H.MillDepth * 100 + 30, 100), FRotator::ZeroRotator, Roof);
	for (const double S : { -1.0, 1.0 })
	{
		Box(W(CX + S * 0.5, Y + 0.95, Z0 - 0.005), FVector(28, 2, 32), FRotator::ZeroRotator, Glass);
		Box(W(CX + S * 0.5, Y + 0.95, Z0 - 0.008), FVector(32, 1, 4), FRotator::ZeroRotator, Cream);
		Box(W(CX + S * 0.5, Y + 0.95, Z1 + 0.005), FVector(28, 2, 32), FRotator::ZeroRotator, Glass);
	}
	}
	// the sails: a hub on the front, each sail reaching to just off the lane
	const double HubY = HeightAt(CX, Z0) + 0.985;
	USceneComponent* Pivot = NewObject<USceneComponent>(this);
	Pivot->SetMobility(EComponentMobility::Movable);
	Pivot->SetupAttachment(RootComponent);
	Pivot->SetRelativeLocation(W(CX, HubY, Z0 - 0.1));
	Pivot->RegisterComponent();
	Sails.Add(Pivot);
	if (bOurs)
	{
		for (const TCHAR* Name : { TEXT("MiniSail"), TEXT("MiniHub") })
		{
			UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
			C->SetStaticMesh(FOTGScenery::Furniture(Name));
			C->SetNumCustomDataFloats(6);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetMobility(EComponentMobility::Movable);
			C->SetupAttachment(Pivot);
			C->RegisterComponent();
			TArray<FTransform> Xfs;
			for (int32 k = 0; k < (C->GetStaticMesh() == FOTGScenery::Furniture(TEXT("MiniSail")) ? 4 : 1); k++) Xfs.Add(FTransform(FQuat(FVector::YAxisVector, k * HALF_PI) * ToPlayer));
			C->AddInstances(Xfs, false, false);
			FOTGScenery::DressFurniture(C, FLinearColor(.117f, .054f, .023f), FLinearColor(.45f, .035f, .022f));
		}
		return;
	}
	for (int32 k = 0; k < 4; k++)
	{
		USceneComponent* Arm = NewObject<USceneComponent>(this);
		Arm->SetMobility(EComponentMobility::Movable);
		Arm->SetupAttachment(Pivot);
		Arm->SetRelativeRotation(FQuat(FVector::YAxisVector, k * HALF_PI));
		Arm->RegisterComponent();
		Box(FVector(0, 0, -47), FVector(15, 2, 78), FRotator::ZeroRotator, Cream, Arm);
		Box(FVector(0, 0, -91), FVector(15, 2.2, 12), FRotator::ZeroRotator, Roof, Arm);
		Box(FVector(0, 0, -48.5), FVector(3, 3, 97), FRotator::ZeroRotator, Trim, Arm);
	}
	Shape(CylinderMesh, FVector(0, -4, 0), FVector(14, 14, 16), FRotator(0, 0, 90), Trim, Pivot);
}

// The tunnel: a stone arch over the lane
void AOTGMiniGolf::BuildTunnel(int32 Index)
{
	const FMiniHole& H = Holes()[Index];
	const double CX = H.At.X, Z0 = H.At.Y + H.TunZ0, Z1 = H.At.Y + H.TunZ1, Outer = 0.82, Inner = 0.72;
	const double Y0 = HeightAt(CX, Z0) - 0.04;
	// (ours: a stone mouth each end, 30 cm deep, and the barrel between them in lengths of about 40)
	if (Put(TEXT("Portal"), W(CX, Y0, Z0), ToPlayer))
	{
		Put(TEXT("Portal"), W(CX, Y0, Z1), ToPlayer.Inverse());
		const double Long = Z1 - Z0 - 0.6;
		const int32 K = FMath::Max(1, FMath::RoundToInt32(Long / 0.4));
		for (int32 k = 0; k < K; k++) Put(TEXT("Barrel"), W(CX, Y0, Z0 + 0.3 + k * Long / K), ToPlayer, FLinearColor::Black, FVector(Long / K / 0.4, 1, 1));
		return;
	}
	FMeshOut M;
	const int32 N = 24;
	auto P = [&](double R, int32 k, double Z) { const double A = PI * k / N; return W(CX + R * FMath::Cos(A), Y0 + R * FMath::Sin(A), Z); };
	for (int32 k = 0; k < N; k++)
	{
		const double A = PI * (k + 0.5) / N;
		const FVector Out(FMath::Cos(A), 0, FMath::Sin(A));
		M.Quad(P(Outer, k, Z0), P(Outer, k + 1, Z0), P(Outer, k + 1, Z1), P(Outer, k, Z1), Out);
		M.Quad(P(Inner, k, Z0), P(Inner, k + 1, Z0), P(Inner, k + 1, Z1), P(Inner, k, Z1), -Out);
		// the ends: the arch's face, toward the player and away
		M.Quad(P(Inner, k, Z0), P(Inner, k + 1, Z0), P(Outer, k + 1, Z0), P(Outer, k, Z0), FVector(0, 1, 0));
		M.Quad(P(Inner, k, Z1), P(Inner, k + 1, Z1), P(Outer, k + 1, Z1), P(Outer, k, Z1), FVector(0, -1, 0));
	}
	UProceduralMeshComponent* Proc = NewProc();
	Proc->CreateMeshSection_LinearColor(0, M.V, M.T, M.N, M.UV, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
	Proc->SetMaterial(0, Mat(Hex(0x8c8780)));
	// (a keystone over the mouth, both ends)
	for (const double Z : { Z0 - 0.02, Z1 + 0.02 }) Box(W(CX, Y0 + Outer - 0.02, Z), FVector(16, 6, 16), FRotator::ZeroRotator, Hex(0x6f6a63));
}

// The fence round the lawn (open at the front for the way in), the welcome sign, the trees and the
// hills beyond
void AOTGMiniGolf::BuildSurroundings()
{
	const FLinearColor Paint = Hex(0xf4f1ea);
	UInstancedStaticMeshComponent* Pickets = Ism(CubeMesh, Paint);
	const P2 Corners[4] = { LawnMin, P2(LawnMax.X, LawnMin.Y), LawnMax, P2(LawnMin.X, LawnMax.Y) };
	const double GateX = -0.75;
	for (int32 s = 0; s < 4; s++)
	{
		const P2 A = Corners[s], B = Corners[(s + 1) % 4];
		const double Len = (B - A).Size();
		const int32 N = FMath::RoundToInt32(Len / 0.22);
		const bool bAlongX = FMath::Abs(B.X - A.X) > FMath::Abs(B.Y - A.Y);
		const FQuat Q = bAlongX ? FQuat::Identity : FQuat(FVector::UpVector, HALF_PI);
		for (int32 k = 0; k <= N; k++)
		{
			const P2 P = A + (B - A) * (double(k) / N);
			if (s == 0 && FMath::Abs(P.X - GateX) < 1.6) continue;   // (the gate)
			// (ours faces out +X; a post every tenth)
			if (Put(k % 10 ? TEXT("Picket") : TEXT("FencePost"), W(P.X, HeightAt(P.X, P.Y), P.Y), Q * ToPlayer)) continue;
			Pickets->AddInstance(FTransform(Q, W(P.X, HeightAt(P.X, P.Y) + 0.33, P.Y), FVector(0.07, 0.025, 0.75)), true);
		}
		// two rails behind the pickets
		auto Rail = [&](double X0, double X1) {
			const P2 Q0 = A + (B - A) * X0, Q1 = A + (B - A) * X1, M = (Q0 + Q1) / 2;
			const double L = (Q1 - Q0).Size() * 100;
			for (const double H : { 0.18, 0.52 })
				if (!Put(TEXT("Rail"), W(M.X, HeightAt(M.X, M.Y) + H, M.Y) + (bAlongX ? FVector(0, (s == 0 ? -1 : 1) * 2.4, 0) : FVector((s == 1 ? -1 : 1) * 2.4, 0, 0)), Q, FLinearColor::Black, FVector(L / 100, 1, 1)))
				Pickets->AddInstance(FTransform(Q, W(M.X, HeightAt(M.X, M.Y) + H, M.Y) + (bAlongX ? FVector(0, (s == 0 ? -1 : 1) * 2.5, 0) : FVector((s == 1 ? 1 : -1) * 2.5, 0, 0)),
					FVector(L / 100, 0.025, 0.05)), true);   // (Q turns it along the side)
		};
		if (s == 0)
		{
			const double G0 = (GateX - 1.6 - A.X) / (B.X - A.X), G1 = (GateX + 1.6 - A.X) / (B.X - A.X);
			Rail(0, G0); Rail(G1, 1);
		}
		else Rail(0, 1);
	}
	// gate posts with a sign over the way in
	for (const double S : { -1.0, 1.0 }) if (!Put(TEXT("GatePost"), W(GateX + S * 1.65, HeightAt(GateX + S * 1.65, LawnMin.Y), LawnMin.Y), ToPlayer)) Box(W(GateX + S * 1.65, 0.6, LawnMin.Y), FVector(12, 12, 120), FRotator::ZeroRotator, Paint);
	// (and the course's name, big, over the far fence: seen down every hole)
	Sign(GateX, LawnMax.Y + 1.6, GateX, LawnMin.Y, { TEXT("PUTT-PUTT"), TEXT("Nine holes  ·  Big Splash Golf") }, 4.2, 1.4, 1.4, Hex(0xd84a3a));

	// trees: a ring round the lawn, thicker further out, and woods on the hills; broadleaves (a
	// trunk and a few round crowns) and firs (stacked cones)
	uint32 Seed = 11;
	auto Rnd = [&Seed]() { Seed = Seed * 1664525u + 1013904223u; return (Seed >> 8) / double(1 << 24); };
	const FLinearColor Leaves[] = { Hex(0x3f7a2e), Hex(0x4c8a34), Hex(0x356b2a), Hex(0x5a9440) };
	const FLinearColor Needles[] = { Hex(0x2a5a33), Hex(0x24503a) };
	UInstancedStaticMeshComponent* Trunks = Ism(CylinderMesh, Hex(0x5b4030));
	auto Tree = [&](double X, double Z, double Ht) {
		const double G = HeightAt(X, Z);
		const FVector Base = W(X, G, Z);
		if (Rnd() < 0.3)
		{
			// a fir
			const double R = Ht * 0.24;
			Trunks->AddInstance(FTransform(FQuat::Identity, Base + FVector(0, 0, Ht * 12), FVector(R * 0.3, R * 0.3, Ht * 0.24)), true);
			UInstancedStaticMeshComponent* C = Ism(ConeMesh, Needles[int32(Rnd() * 2) % 2]);
			for (int32 k = 0; k < 3; k++)
			{
				const double S = 1 - k * 0.26, Hc = Ht * 0.42 * S;
				C->AddInstance(FTransform(FQuat(FVector::UpVector, Rnd() * 6), Base + FVector(0, 0, (Ht * (0.22 + k * 0.24) + Hc / 2) * 100), FVector(R * 2 * S, R * 2 * S, Hc)), true);
			}
			return;
		}
		const double R = Ht * 0.3;
		Trunks->AddInstance(FTransform(FQuat::Identity, Base + FVector(0, 0, Ht * 30), FVector(R * 0.18, R * 0.18, Ht * 0.6)), true);
		UInstancedStaticMeshComponent* C = Ism(SphereMesh, Leaves[int32(Rnd() * 4) % 4]);
		C->AddInstance(FTransform(FQuat::Identity, Base + FVector(0, 0, (Ht - R * 0.9) * 100), FVector(R * 2, R * 2, R * 1.8)), true);
		for (int32 k = 0; k < 3; k++)
		{
			const double A = Rnd() * 2 * PI, S = 0.55 + Rnd() * 0.25;
			C->AddInstance(FTransform(FQuat::Identity, Base + FVector(FMath::Cos(A) * R * 55, FMath::Sin(A) * R * 55, (Ht - R * (1.1 + Rnd() * 0.5)) * 100), FVector(R * 2 * S)), true);
		}
	};
	bool bReal = false;
	const P2 Centre((LawnMin.X + LawnMax.X) / 2, (LawnMin.Y + LawnMax.Y) / 2);
	auto OutOfLawn = [](double X, double Z) { return FMath::Max(FMath::Max(LawnMin.X - X, X - LawnMax.X), FMath::Max(LawnMin.Y - Z, Z - LawnMax.Y)); };
	// the courses' own trees, where the game has them: not as many, and standing a little further back, for their wider crowns
	{
		TArray<FOTGCourseTrees::FPlain> Real;
		uint32 Was = Seed;
		for (int32 k = 0; k < 1100; k++)
		{
			const double X = Centre.X + (Rnd() * 2 - 1) * 75, Z = Centre.Y + (Rnd() * 2 - 1) * 80, D = OutOfLawn(X, Z), Ht = 7 + Rnd() * 8 + FMath::Min(D, 20.0) * 0.3;
			const bool bFir = Rnd() < 0.3;
			if (D < 5 || (Z < LawnMin.Y && Z > LawnMin.Y - 12 && D < 12)) continue;
			if (Rnd() > (D < 14 ? 0.40 : 0.34 * (1 - Smooth(30, 60, D)))) continue;
			Real.Add({ W(X, HeightAt(X, Z), Z), Ht * 100, bFir });
		}
		bReal = FOTGCourseTrees::Plant(this, Real);
		Seed = Was;
	}
	// (close round the fence, thinning out; none just in front of the way in, where the cameras are
	// for the first holes)
	for (int32 k = 0; k < 1400 && !bReal; k++)
	{
		const double X = Centre.X + (Rnd() * 2 - 1) * 75, Z = Centre.Y + (Rnd() * 2 - 1) * 80, D = OutOfLawn(X, Z);
		if (D < 3 || (Z < LawnMin.Y && Z > LawnMin.Y - 12 && D < 12)) continue;
		if (Rnd() > (D < 12 ? 0.55 : 0.32 * (1 - Smooth(30, 60, D)))) continue;
		Tree(X, Z, 6 + Rnd() * 7 + FMath::Min(D, 20.0) * 0.25);
	}
	// hills on the horizon
	for (int32 k = 0; k < 14; k++)
	{
		const double A = k / 14.0 * 2 * PI + Rnd() * 0.3, D = 260 + Rnd() * 160, R = 90 + Rnd() * 120;
		const double X = Centre.X + FMath::Cos(A) * D, Z = Centre.Y + FMath::Sin(A) * D;
		Shape(SphereMesh, W(X, -R * 0.15, Z), FVector(R * 200, R * 170, R * 55), FRotator(0, Rnd() * 90, 0), bReal ? (k & 1 ? FLinearColor(.020f, .042f, .016f) : FLinearColor(.026f, .050f, .019f)) : k & 1 ? Hex(0x4b7f3a) : Hex(0x557f42));
	}
}
