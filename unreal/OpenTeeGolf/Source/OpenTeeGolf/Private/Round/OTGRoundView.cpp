// Showing the round (see OTGRound.h): the ball, the aim marker, the tracer, and the cameras - the hole
// from above the tee, behind the ball at address, following it in flight.

#include "Round/OTGRound.h"
#include "Round/OTGRoundCamera.h"
#include "Tracer/OTGShotTracerComponent.h"
#include "World/OTGRuntimeCourse.h"
#include "App/OTGHelperSubsystem.h"
#include "App/OTGPrefs.h"
#include "Containers/Ticker.h"
#include "Round/OTGMiniGolf.h"

#include "Camera/CameraActor.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/SkyLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/Texture2D.h"
#include "Minimap/SOTGMinimap.h"
#include "UI/Hud/SOTGPanels.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Course/OTGCourseData.h"
#include "OTGLaunchMonitorSubsystem.h"
#include "ProceduralMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "UI/Hud/SOTGHud.h"
#include "UI/Hud/SOTGRange.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGRound, Log, All);

#include "Round/OTGRoundShared.h"

// ------------------------------------------------------------------ showing it

namespace { constexpr double TeeLiftCm = 3.4; }   // (a teed-up ball's bottom above the ground)

FVector AOTGRound::World(const otg::V3& P) const
{
	return Data->CourseToWorld(FVector(P.x, P.y, P.z));
}

FVector AOTGRound::BallWorld(const otg::V3& P) const
{
	const float K = BallMesh->GetComponentScale().X / 0.0427f;
	// (on the tee spot, before it's hit: sat on the tee)
	const FVector Tee = TeeMesh ? TeeMesh->GetComponentLocation() - FVector(0, 0, 1.5) : FVector::ZeroVector;
	const bool bTeed = TeeMesh && TeeMesh->IsVisible() && FVector::Dist2D(World(P), Tee) < 3.0;
	const FVector At = World(P);
	if (PuttingCup->IsVisible() && FVector::DistSquared2D(At, PuttingCup->GetComponentLocation()) < 5.4 * 5.4)
	{
		// The simulator sinks the ball 3 cm towards the pin centre. Map that
		// drop onto the visible cup and stop the ball alongside the stick.
		// Auto-putts already end 6 cm below the surface.
		const FVector Cup = PuttingCup->GetComponentLocation();
		const double Drop = World(Pin()).Z - At.Z;
		if (Drop > 0 && (Res.result == "holed" || Drop >= 5.9))
		{
			const double T = FMath::Min(Drop / 3.0, 1.0);
			FVector Entry = Camera.ShotFrom - Cup;
			if (Res.result == "holed" && Res.points.size() >= 9)
			{
				const auto& A = Res.points[Res.points.size() - 9]; // before dropIntoCup's eight samples
				Entry = World(otg::V3{A.x, A.y, A.z}) - Cup;
			}
			const FVector Side = Entry.SizeSquared2D() < 0.001 ? FVector::RightVector : Entry.GetSafeNormal2D();
			const double Radius = FMath::Lerp(FMath::Max(FVector::Dist2D(At, Cup), 2.88), 2.88, T);
			return Cup + Side * Radius + FVector(0, 0, FMath::Lerp(2.135 * K, -9.05, T));
		}
	}
	return At + FVector(0, 0, BallSitsCm(P) * K + (bTeed ? TeeLiftCm : 0.0));
}

void AOTGRound::Plugged(const otg::V3& At, double Deep)
{
	Plugs.RemoveAll([&At](const FPlugged& O) { return Dist(O.At, At) < 0.02; });
	if (Deep <= 0) return;
	if (Plugs.Num() >= 64) Plugs.RemoveAt(0);
	Plugs.Add({ At, FMath::Min(Deep, 1.0) });
}

double AOTGRound::PlugAt(const otg::V3& P) const
{
	for (const FPlugged& O : Plugs) if (Dist(O.At, P) < 0.02 && FMath::Abs(O.At.y - P.y) < 0.02) return O.Deep;
	return 0;
}

void AOTGRound::PlaceBall(const otg::V3& P)
{
	BallShown = P;
	// (its peg under it on the tee shot, wherever on the tee it was put - its own player's tee, too)
	if (TeeMesh && TeeHeadMesh && !bMini && !bRange && !PracticeSpot && Strokes == 0 && Lie == otg::Surface::Tee && Dist(P, Ball) < 0.01)
	{
		TeeMesh->SetWorldLocation(World(P) + FVector(0, 0, 1.5));
		TeeHeadMesh->SetWorldLocation(World(P) + FVector(0, 0, 3.0));
	}
	BallMesh->SetWorldLocation(BallWorld(P));
}

void AOTGRound::ShowAim()
{
	const otg::V3 A = AimPoint();
	// (putting: the spot at the hole's distance along the aim, a short stick there and a line to it)
	if (OnGreen())
	{
		AimMesh->SetVisibility(true);
		AimMesh->SetWorldLocation(World(A) + FVector(0, 0, 3));
		AimMesh->SetWorldScale3D(FVector(0.1, 0.1, 0.03));
		ShowPuttAimLine();
		HudView.UpdateHudInfo();
		return;
	}
	if (PuttAimLine) PuttAimLine->ClearInstances();
	const double R = FMath::Max(0.8, AimDist * 0.012); // metres
	AimMesh->SetVisibility(true);
	AimMesh->SetWorldLocation(World(A) + FVector(0, 0, 3));
	AimMesh->SetWorldScale3D(FVector(R * 2, R * 2, 0.03));
	HudView.UpdateHudInfo();
}

void AOTGRound::UpdateTracer(int32 Upto, const FVector& Head)
{
	// The path so far (the level's cm), drawn by the tracer (Plugins/OTGShotTracer) as a ribbon facing the camera
	TArray<FVector> Path;
	const std::vector<otg::PathPoint>& Pts = Res.points;
	if (!Pts.empty() && !TracerFrom(otg::V3{ Pts[0].x, Pts[0].y, Pts[0].z })) { TracerMesh->Clear(); return; }
	if (Res.hasCarryPoint && AnimT >= Res.carryPoint.t)
	{
		// down: drawn once more to where it landed, then left to fade (Tick)
		if (TracerLandedAt >= 0) return;
		int32 C = 0;
		while (C < int32(Pts.size()) && Pts[C].t <= Res.carryPoint.t) C++;
		for (int32 i = 0; i < C; i++) Path.Add(World(otg::V3{ Pts[i].x, Pts[i].y, Pts[i].z }));
		TracerMesh->Draw(Path, World(otg::V3{ Res.carryPoint.x, Res.carryPoint.y, Res.carryPoint.z }), Camera.CamPos);
		TracerLandedAt = RoundTime;
		return;
	}
	for (int32 i = 0; i < Upto && i < int32(Pts.size()); i++) Path.Add(World(otg::V3{ Pts[i].x, Pts[i].y, Pts[i].z }));
	TracerMesh->Draw(Path, Head, Camera.CamPos);
}

bool AOTGRound::TracerFrom(const otg::V3& Start) const
{
	if (bRange || bMini) return true;   // (the range and mini golf: as ever)
	constexpr double NearGreenM = 30.0 / M_TO_YD;   // (30 yards from the pin)
	return Dist(Start, Pin()) > NearGreenM;
}

void AOTGRound::ClearTracer()
{
	TracerMesh->Clear();
	TracerLandedAt = -1;
}

double FOTGRoundCamera::OffsetNow() const { return otg::prefs::BallOffsetFor(Round->Putting()) / 100.0; }

double FOTGRoundCamera::AsideWant() const
{
	return otg::prefs::AimMiddle() && !Round->Replay.bOn && !Round->Replay.bWatch ? OffsetNow() : 0.0;
}

double FOTGRoundCamera::AddressLensWant() const
{
	return Round->bMini || Round->OnGreen() || Round->Replay.bOn || Round->Replay.bWatch ? 60.0 : otg::prefs::ReadyViewLens();
}

FVector FOTGRoundCamera::EaseLook(const FVector& Look) const
{
	if (Aside == 0 || bChasing || Round->Replay.bOn || Round->AnimT >= 1.2) return Look;
	const FVector D = Look - CamPos;
	const double Left = 1.0 - FMath::SmoothStep(0.0, 1.2, FMath::Max(0.0, Round->AnimT));
	return CamPos + D.RotateAngleAxis(FRotator::NormalizeAxis(AsideYaw - D.Rotation().Yaw) * Left, FVector::UpVector);
}

void FOTGRoundCamera::AddressView(bool bSnap)
{
	ResetLens();
	// Behind the ball, looking along the aim (lower and closer for a putt)
	const FVector B = Round->World(Round->Ball);
	const FVector D(FMath::Sin(Round->Heading), -FMath::Cos(Round->Heading), 0);
	if (Round->OnGreen())
	{
		CamGoal = B - D * 260 + FVector(0, 0, 120);
		CamLook = B + D * 300;
	}
	else
	{
		CamGoal = B - D * 350 + FVector(0, 0, 135);
		CamLook = B + D * 700;
	}
	AddressLens = AddressLensWant();
	if (AddressLens != 60.0)
	{
		// A wider lens, turned up so the ball stays as far down the picture as it was: what's gained is all
		// above it, so the horizon comes down and there's more sky
		const double Back = FVector::DotProduct(B - CamGoal, D), Up = CamGoal.Z - B.Z, Reach = FVector::DotProduct(CamLook - CamGoal, D);
		const double Below = FMath::Atan2(Up, Back), Was = Below - FMath::Atan2(Up, Reach);
		const double Now = FMath::Atan(FMath::Tan(Was) * FMath::Tan(FMath::DegreesToRadians(AddressLens / 2)) / FMath::Tan(FMath::DegreesToRadians(30.0)));
		CamLook.Z = CamGoal.Z - FMath::Tan(Below - Now) * Reach;
	}
	Aside = AsideWant();
	if (Aside != 0)
	{
		// The aim in the middle of the picture, the ball off to a side: the camera over the other way, turned to
		// the aim. A is how far over puts the ball that share of the width across (its depth in the picture
		// changes with the turn, so by steps). Too near a putt would need a big turn: a point further along
		// the line's used then, the cup a little to the ball's side of the middle
		const double Back = FVector::DotProduct(B - CamGoal, D), Up = CamGoal.Z - B.Z, Ahead = FVector::DotProduct(CamLook - B, D);
		const double LookZ = CamLook.Z;
		const double Pitch = FMath::Atan2(CamGoal.Z - LookZ, Back + Ahead), K = FMath::Abs(Aside) * 2 * FMath::Tan(FMath::DegreesToRadians(AddressLens / 2));
		double A = 0, Turn = 0;
		for (double T = FMath::Max(300.0, Round->AimDist * 100); T < 1e6; T *= 1.25)
		{
			A = Turn = 0;
			for (int32 i = 0; i < 30 && Turn < 1.2; i++)
			{
				const double Depth = (Back * FMath::Cos(Turn) + A * FMath::Sin(Turn)) * FMath::Cos(Pitch) + Up * FMath::Sin(Pitch);
				A = K * Depth * (Back + T) / (T * FMath::Cos(Turn));
				Turn = FMath::Atan2(A, Back + T);
			}
			if (Turn < FMath::DegreesToRadians(20.0)) break;
		}
		const double Side = Aside > 0 ? 1 : -1;
		CamGoal -= FVector::CrossProduct(FVector::UpVector, D) * (A * Side);
		const FVector Face = D.RotateAngleAxis(FMath::RadiansToDegrees(Turn) * Side, FVector::UpVector);
		CamLook = FVector(CamGoal.X, CamGoal.Y, LookZ) + Face * (Back + Ahead);
		AsideYaw = Face.Rotation().Yaw;
	}
	// (the putt-putt: the windmill or the tunnel in the way - the camera over it, looking down at the ball, or
	// low behind a ball that stopped inside)
	bInside = false;
	if (Round->bMini)
		if (const AOTGMiniGolf* M = AOTGMiniGolf::In(Round->GetWorld()); M && M->ClearView(B, CamGoal, B, bInside)) CamLook = B + D * (bInside ? 200 : 80);
	CamSpeed = 2.5f;
	OverviewLeft = 0;
	OrbitCentre = B;
	OrbitGoal = CamGoal;   // (UpdateCamera swings round the ball to it, not across)
	if (bSnap) { CamPos = CamGoal; CamLookNow = CamLook; bShiftSnap = true; }
}

void FOTGRoundCamera::OverviewView()
{
	if (Round->bMini)
	{
		// (the putt-putt: the whole hole - tee, turn and cup - from above behind the tee)
		const FOTGHole& H = Round->Hole();
		FBox Box(ForceInit);
		for (const FVector& Q : H.Path) Box += Round->World(Round->OnGround(Q.X, Q.Z));
		Box += Round->World(Round->Ball);
		const FVector Mid = Box.GetCenter();
		const double L = FMath::Max(Box.GetSize().X, Box.GetSize().Y);
		FVector D = FVector(Mid.X - Round->World(Round->Ball).X, Mid.Y - Round->World(Round->Ball).Y, 0).GetSafeNormal();
		if (D.IsNearlyZero()) D = FVector(FMath::Sin(Round->Heading), -FMath::Cos(Round->Heading), 0);
		CamPos = CamGoal = Mid - D * (L * 0.55 + 200) + FVector(0, 0, L * 0.7 + 280);
		CamLookNow = CamLook = Mid;
		OverviewLeft = 2.8;
		return;
	}
	// The hole from high behind the tee, looking down at where it's aimed, then down to the ball
	const FVector B = Round->World(Round->Ball);
	const FVector D(FMath::Sin(Round->Heading), -FMath::Cos(Round->Heading), 0);
	const double Ahead = FMath::Min(Round->AimDist, 200.0) * 100;
	CamPos = CamGoal = B - D * 2600 + FVector(0, 0, 1800);
	CamLookNow = CamLook = Round->World(Round->OnGround(Round->Ball.x + FMath::Sin(Round->Heading) * Ahead / 100, Round->Ball.z + FMath::Cos(Round->Heading) * Ahead / 100));
	OverviewLeft = 2.8;
}

void FOTGRoundCamera::ResetFlight()
{
	ResetLens();
	const FString Mode = FParse::Param(FCommandLine::Get(), TEXT("drilltest")) ? FString(TEXT("live")) : otg::prefs::CameraGet(TEXT("Coverage"));
	bBroadcast = !Round->bRange && !Round->bMini && (Mode == TEXT("live") || Mode == TEXT("full") || (Mode == TEXT("replays") && Round->Replay.bOn));
	FlightTopZ = ShotFrom.Z;
	PinLean = 0;
	bChasing = false;
	bStand = false;
	const FRotator Address = (CamLook - CamGoal).Rotation();
	StandYaw = Address.Yaw;
	StandPitch = Address.Pitch;
	StandLevel = FMath::Max(-1.0, Address.Pitch);
	StandTurn = 0;
	ChaseDir = FVector::ZeroVector;
	ApexAt = -1;
	ChaseSide = 0;
	ChaseSideSign = 0;
	bFrameSolved = bFrameFits = false;
	bFraming = bDown = bPastPin = bFrameAround = false;
	FrameIn = 0;
	bChip = false;
}

FVector FOTGRoundCamera::Steady(const FVector& Ball, float Dt)
{
	const auto& P = Round->Res.points;
	const double T = Round->AnimT, Carry = Round->Res.hasCarryPoint ? Round->Res.carryPoint.t : 0;
	// (how far off the ground it comes at the lowest within 3/4 second: nothing for a bounce; a bridge's height on a bridge)
	double Lift = 1e30;
	for (const otg::PathPoint& Q : P)
	{
		if (Q.t < FMath::Max(Carry, T - 0.75)) continue;
		if (Q.t > T + 0.75 && Lift < 1e29) break;
		const double G = Round->Course.HeightAt(Q.x, Q.z);
		if (FMath::IsFinite(G)) Lift = FMath::Min(Lift, Q.y - G);
	}
	const FVector C = Round->Data->WorldToCourse(Ball);
	const double G = Round->Course.HeightAt(C.X, C.Z);
	// (at rest past the end of its path: where it is)
	const bool bOver = P.empty() || T >= P.back().t;
	const double Want = bOver || Lift > 1e29 || !FMath::IsFinite(G) ? Ball.Z : Round->Data->CourseToWorld(FVector(C.X, G + Lift, C.Z)).Z;
	if (!bDown) { bDown = true; SteadyZ = Ball.Z; LandFrom = CamPos; }
	SteadyZ += (Want - SteadyZ) * (1.0 - FMath::Exp(-Dt * 8.0));
	return FVector(Ball.X, Ball.Y, SteadyZ);
}

void FOTGRoundCamera::EaseToFrame(const FVector& Ball, float Dt)
{
	FrameIn += (1.0 - FrameIn) * (1.0 - FMath::Exp(-Dt * 3.0));
	CamGoal = FMath::Lerp(Follow, Framed, FrameIn);
	// (still carried on by its speed past where it'll stop: it stays there - but 6 m off a ball that spun back)
	const double Behind = FVector::DotProduct(CamPos - CamGoal, FramePath), Room = FVector::DotProduct(Ball - CamGoal, FramePath) - 600;
	if (Behind > 0 && Room > 0) CamGoal += FramePath * FMath::Min(Behind, Room);
}

void FOTGRoundCamera::PlanFrame(double Back, double Up, double Side)
{
	const FVector Stop = Round->World(Round->Res.rest);
	// (as high over the ball as the chase will be: never lower than where it was hit from)
	const FVector Ask(Back, Up + FMath::Max(0.0, ShotFrom.Z - Stop.Z), Side);
	if (bFrameSolved && FrameRest.Equals(Stop, 1.0) && FrameAsk.Equals(Ask, 0.1)) return;
	const auto& P = Round->Res.points;
	const int32 Last = int32(P.size()) - 1;
	int32 K = Last;
	if (Round->Res.hasCarryPoint) for (K = 0; K < Last && P[K].t < Round->Res.carryPoint.t; K++) {}
	auto At = [&](int32 I) { return Round->World(otg::V3{ P[I].x, P[I].y, P[I].z }); };
	FVector In = Last > 0 ? (At(FMath::Max(K, 1)) - At(FMath::Max(0, K - 10))) * FVector(1, 1, 0) : ChaseDir;
	FramePath = In.IsNearlyZero(1.0) ? ChaseDir : In.GetSafeNormal();
	FrameRest = Stop;
	FrameAsk = Ask;
	SolveFrame(Stop, FramePath, Ask.X, Ask.Y, Side);
	bFrameSolved = true;
}

FVector FOTGRoundCamera::StandLook(const FVector& Ball, float Dt)
{
	const FRotator To = (Ball - CamPos).Rotation();
	const double Off = FRotator::NormalizeAxis(To.Yaw - StandYaw), Half = FMath::RadiansToDegrees(HalfViewV());
	// (level, out over the range - up after a high ball, and round after a wide one, no more than it takes)
	const double Turn = FMath::Sign(Off) * FMath::Max(0.0, FMath::Abs(Off) - 20.0);
	const double Pitch = FMath::Clamp(StandLevel, To.Pitch - (Half - 5.0), To.Pitch + (Half - 5.0));
	const double K = 1.0 - FMath::Exp(-Dt * 5.0);
	StandTurn += (Turn - StandTurn) * K;
	StandPitch += (Pitch - StandPitch) * K;
	return CamPos + FRotator(StandPitch, StandYaw + StandTurn, 0).Vector() * 1000.0;
}

double FOTGRoundCamera::HalfViewV() const
{
	FVector2D Vp(16, 9);
	if (UGameViewportClient* GV = Round->GetWorld()->GetGameViewport()) { GV->GetViewportSize(Vp); if (Vp.X < 1 || Vp.Y < 1) Vp = FVector2D(16, 9); }
	return FMath::Atan(FMath::Tan(FMath::DegreesToRadians(30.0)) * Vp.Y / Vp.X);
}

void FOTGRoundCamera::SolveFrame(const FVector& Rest, const FVector& Path, double Back0, double Height0, double Side)
{
	const double Started = FPlatformTime::Seconds();
	const FVector Foot = Round->World(Round->Pin());
	const FVector PinMid = Foot + FVector(0, 0, 100);
	// (the two no further apart in the picture than this, so both stand clear of its edges)
	const double MaxYaw = 34.0, MaxPitch = FMath::Max(10.0, FMath::RadiansToDegrees(HalfViewV()) * 2 - 9.0);
	auto EyeFor = [&](double Back, double Up) { return Rest - Path * Back + FVector::CrossProduct(FVector::UpVector, Path) * Side + FVector(0, 0, Up); };
	// how far (degrees) the ball and the pin are past fitting in the picture together
	auto Over = [&](const FVector& Eye, const FVector& Ball) {
		const FRotator A = (Ball - Eye).Rotation(), B = (PinMid - Eye).Rotation();
		return FMath::Max(0.0, FMath::Abs(FRotator::NormalizeAxis(B.Yaw - A.Yaw)) - MaxYaw) + FMath::Max(0.0, FMath::Abs(B.Pitch - A.Pitch) - MaxPitch);
	};
	// a tree's crown (or a bush) at a spot
	std::vector<const otg::Tree*> Near;
	auto InLeaves = [&](const FVector& W) {
		const FVector C = Round->Data->WorldToCourse(W);
		Near.clear();
		Round->Trees.Near(C.X, C.Z, Near);
		for (const otg::Tree* T : Near)
		{
			const double R = FMath::Sqrt(FMath::Square(C.X - T->x) + FMath::Square(C.Z - T->z));
			if (T->cone)
			{
				const double H = C.Y - T->coneBase;
				if (H >= 0 && H < T->coneH && R < T->coneR * (1 - H / T->coneH) + 0.3) return true;
			}
			else if (T->rh > 0 && T->rv > 0 && FMath::Square(R / T->rh) + FMath::Square((C.Y - T->cy) / T->rv) < 1.1) return true;
		}
		return false;
	};
	auto Blocked = [&](const FVector& Eye, const FVector& To, bool& bGround) {
		const double L = FVector::Dist(Eye, To), Step = FMath::Max(200.0, L / 80);
		for (double S = Step; S < L - 150; S += Step)
		{
			const FVector W = Eye + (To - Eye) * (S / L), C = Round->Data->WorldToCourse(W);
			const double G = Round->Course.HeightAt(C.X, C.Z);
			if (FMath::IsFinite(G) && C.Y < G) { bGround = true; return true; }
			if (InLeaves(W)) return true;
		}
		return false;
	};
	// Back along the ball's path and higher, the least out of the way first - so one that ran just past the pin
	// is watched from a little further back. One too far past it or too wide of it for that: left where it is
	struct FTry { double Back, Up, Cost; };
	TArray<FTry> Tries;
	// (no further back than where the camera's got to, and 5 m more to slow down in: it only ever goes forward)
	const double Room = FMath::Max(0.0, FVector::DotProduct(Rest - (LandFrom + Path * 500), Path) - Back0) / 100;
	for (double B : { 0.0, 3.0, 6.0, 10.0, 14.0, 19.0, 24.0, 30.0, 36.0, 43.0, 50.0, 60.0, 72.0, 86.0 })
	{
		if (B > Room) break;
		for (double U : { 0.0, 2.5, 6.0 })
		{
			FTry T{ Back0 + B * 100, Height0 + U * 100, 0 };
			T.Cost = 2.0 * B + 3.0 * U + 20.0 * Over(EyeFor(T.Back, T.Up), Rest);
			Tries.Add(T);
		}
	}
	Tries.Sort([](const FTry& A, const FTry& B) { return A.Cost < B.Cost; });
	// (then what's in the way: the ball hidden where it stops, the camera in a tree, the pin behind a rise or trees)
	FTry Best = Tries[0];
	double BestCost = 1e30;
	for (const FTry& T : Tries)
	{
		if (T.Cost >= BestCost) break;
		const FVector Eye = EyeFor(T.Back, T.Up);
		double Cost = T.Cost;
		bool bGround = false;
		if (InLeaves(Eye)) Cost += 50;
		if (Blocked(Eye, Rest + FVector(0, 0, 20), bGround)) Cost += 50;
		bGround = false;
		if (Cost < BestCost && Blocked(Eye, Foot + FVector(0, 0, 170), bGround)) Cost += bGround ? 40 : 25;
		if (Cost < BestCost) { BestCost = Cost; Best = T; }
	}
	const double Out = Over(EyeFor(Best.Back, Best.Up), Rest);
	bFrameFits = Out <= 8.0;
	if (!bFrameFits) Best = FTry{ Back0, Height0, 0 };
	// (the pin off to a side of it: round the ball the shorter way, as far as it takes to face them both - a quarter turn at the most, or it would cut across the ball)
	bFrameAround = false;
	if (!bFrameFits)
	{
		const double Way = FVector::CrossProduct(Path, (Foot - Rest) * FVector(1, 1, 0)).Z > 0 ? 1 : -1;
		for (double A = 10; A <= 90 && !bFrameAround; A += 5)
		{
			const FVector Dir = Path.RotateAngleAxis(A * Way, FVector::UpVector);
			FVector Eye = Rest - Dir * Back0 + FVector(0, 0, Height0);
			const FVector C = Round->Data->WorldToCourse(Eye);
			const double G = Round->Course.HeightAt(C.X, C.Z);
			if (!FMath::IsFinite(G)) continue;
			Eye.Z = FMath::Max(Eye.Z, Round->Data->CourseToWorld(FVector(C.X, G, C.Z)).Z + 200);
			bool bGround = false;
			if (Over(Eye, Rest) > 0 || InLeaves(Eye) || Blocked(Eye, Rest + FVector(0, 0, 20), bGround) || Blocked(Eye, Foot + FVector(0, 0, 170), bGround)) continue;
			bFrameAround = bFrameFits = true;
			FrameEye = Eye;
			UE_LOG(LogOTGRound, Display, TEXT("The camera at the landing: %.0f degrees round the ball"), A);
		}
	}
	FrameBack = Best.Back;
	FrameHeight = Best.Up;
	UE_LOG(LogOTGRound, Display, TEXT("The camera at the landing: %.0f m back, %.1f m up, over by %.1f%s (%.1f ms)"), Best.Back / 100, Best.Up / 100, Out, bFrameFits ? TEXT("") : TEXT(": the ball only"), (FPlatformTime::Seconds() - Started) * 1000);
}

// (testing, -cameratest, or -cameratest=<n>,<n> for some of them: shots played that land short of the pin, past it, wide of it and from the tee, with
// the camera set off at different times; each photographed at its top, as it lands and as it stops (camera_<n>_top,
// _land, _rest, and the next shot's view, _next), and the log says how much of its time on the ground had the ball and the pin both in the
// picture. The settings put back after, the game closed)
void FOTGRoundCamera::StartTest()
{
	struct FCase { const TCHAR* What; double Yards; double Aim; const TCHAR* Club; const TCHAR* Start; const TCHAR* Distance; const TCHAR* Shot = nullptr; int32 Slope = 0; };   // (Slope: from the lowest ground that far from the pin, -1, or the highest, 1)
	static const TArray<FCase> Cases = {
		{ TEXT("at the pin"), 150, 0, TEXT("I7"), TEXT("top"), TEXT("usual") },
		{ TEXT("25 yards past"), 130, 0, TEXT("I6"), TEXT("top"), TEXT("usual") },
		{ TEXT("60 yards past"), 110, 0, TEXT("I5"), TEXT("top"), TEXT("usual") },
		{ TEXT("wide right"), 150, 12, TEXT("I7"), TEXT("top"), TEXT("usual") },
		{ TEXT("wide left, followed at once"), 150, -18, TEXT("I7"), TEXT("hit"), TEXT("usual") },
		{ TEXT("a chip"), 30, 0, TEXT("SW"), TEXT("top"), TEXT("usual") },
		{ TEXT("a short chip"), 15, 0, TEXT("PW"), TEXT("top"), TEXT("usual") },
		{ TEXT("a pitch, close"), 70, 4, TEXT("LW"), TEXT("1"), TEXT("close") },
		{ TEXT("from the tee"), 0, 0, TEXT("DR"), TEXT("top"), TEXT("usual") },
		{ TEXT("from the tee, very far"), 0, 8, TEXT("DR"), TEXT("2"), TEXT("veryfar") },
		{ TEXT("followed on its way down"), 170, 5, TEXT("I6"), TEXT("down"), TEXT("usual") },
		{ TEXT("watched from where it was hit"), 150, 0, TEXT("I7"), TEXT("stay"), TEXT("usual") },
		{ TEXT("a wedge over the green"), 93, 0, TEXT("PW"), TEXT("top"), TEXT("usual"), TEXT("OTG.LM.TestShot 95 25 0 9000 0") },
		{ TEXT("a wedge well over it"), 75, 0, TEXT("GW"), TEXT("top"), TEXT("usual"), TEXT("OTG.LM.TestShot 95 25 2 9000 0") },
		{ TEXT("a thinned chip over the green"), 25, 0, TEXT("SW"), TEXT("top"), TEXT("usual"), TEXT("OTG.LM.TestShot 50 24 1 5000 0") },
		{ TEXT("a chip up to the green"), 30, 0, TEXT("SW"), TEXT("top"), TEXT("usual"), TEXT("OTG.LM.TestShot 47 42 0 5000 0"), -1 },
		{ TEXT("a chip down to the green"), 30, 0, TEXT("SW"), TEXT("top"), TEXT("usual"), nullptr, 1 },
		{ TEXT("a long iron"), 185, 0, TEXT("I4"), TEXT("top"), TEXT("usual") },
		{ TEXT("a long iron, followed at once"), 205, 3, TEXT("I4"), TEXT("hit"), TEXT("usual") },
	};
	struct FRun { int32 I = 0, Step = 0, Frames = 0, Both = 0, BallOut = 0, Swaps = 0; bool bSaw = false, bNext = false; double At = 0, Ahead = -1e30, Backed = 0, UpMin = 1e30, UpMax = -1e30, ZFrom = 0, Jump = 0, WasZ = 0, LeanAir = 0, LagLand = 0, Still = 0, Rose = 0, Fell = 0, GroundZ = 0, BallHop = 0; bool bTop = false, bLand = false, bRest = false; FString Start, Distance; };
	TSharedRef<FRun> T = MakeShared<FRun>();
	T->At = FPlatformTime::Seconds() + 10;
	T->Start = otg::prefs::CameraGet(TEXT("Start"));
	T->Distance = otg::prefs::CameraGet(TEXT("Distance"));
	TWeakObjectPtr<AOTGRound> Weak(Round);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak, T](float) {
		AOTGRound* R = Weak.Get();
		if (!R) return false;
		const double Now = FPlatformTime::Seconds();
		if (Now < T->At) return true;
		auto Photo = [&](const TCHAR* When) { if (GEngine) GEngine->Exec(R->GetWorld(), *FString::Printf(TEXT("OTG.Shot camera_%d_%s"), T->I, When)); };
		if (T->Step == 0)
		{
			if (T->I >= Cases.Num())
			{
				otg::prefs::CameraSet(TEXT("Start"), T->Start);
				otg::prefs::CameraSet(TEXT("Distance"), T->Distance);
				UE_LOG(LogOTGRound, Display, TEXT("cameratest: done"));
				FPlatformMisc::RequestExit(false, TEXT("cameratest"));
				return false;
			}
			if (R->IsHeld()) { T->At = Now + 1; return true; }
			FString Only;
			if (FParse::Value(FCommandLine::Get(), TEXT("cameratest="), Only, false) && !(TEXT(",") + Only + TEXT(",")).Contains(FString::Printf(TEXT(",%d,"), T->I))) { T->I++; return true; }
			const FCase& C = Cases[T->I];
			R->GoToHoleNow(R->HoleIndex);   // (the hole from the start again: every shot from its tee's line)
			R->Flyover.Stop(true);
			if (C.Slope)
			{
				double Best = -1e30;
				otg::V3 From = R->Ball;
				for (int32 A = 0; A < 36; A++)
				{
					const double Yaw = A * UE_DOUBLE_PI / 18, M = C.Yards / M_TO_YD;
					const otg::V3 Q = R->OnGround(R->Pin().x + FMath::Sin(Yaw) * M, R->Pin().z + FMath::Cos(Yaw) * M);
					if (FMath::IsFinite(Q.y) && Playable(R->Course.SurfaceAt(Q.x, Q.z)) && Q.y * C.Slope > Best) { Best = Q.y * C.Slope; From = Q; }
				}
				R->Ball = From;
				UE_LOG(LogOTGRound, Display, TEXT("cameratest %d: the pin is %.1f m over the ball"), T->I, R->Pin().y - From.y);
			}
			if (C.Yards > 0) R->DropNearPin(C.Yards);
			R->SetClub(C.Club);
			R->AimBy(C.Aim);
			R->Camera.AddressView(true);
			otg::prefs::CameraSet(TEXT("Start"), C.Start);
			otg::prefs::CameraSet(TEXT("Distance"), C.Distance);
			T->Frames = T->Both = T->BallOut = T->Swaps = 0;
			T->bSaw = T->bNext = false; T->Ahead = -1e30; T->Backed = 0; T->UpMin = 1e30; T->UpMax = -1e30; T->Jump = T->LagLand = T->Still = T->LeanAir = T->Rose = T->Fell = T->BallHop = 0;
			T->bTop = T->bLand = T->bRest = false;
			T->Step = 1; T->At = Now + 3;
		}
		else if (T->Step == 1)
		{
			if (R->Phase != AOTGRound::EPhase::Ready) return true;
			if (Cases[T->I].Shot) GEngine->Exec(R->GetWorld(), Cases[T->I].Shot);
			else R->TestShot();
			T->Step = 2;
		}
		else if (R->Phase == AOTGRound::EPhase::Flying && R->bHasRes)
		{
			const FVector Ball = R->BallMesh->GetComponentLocation();
			const bool bDown = R->Res.hasCarryPoint && R->AnimT >= R->Res.carryPoint.t;
			const FRotator View = (R->Camera.CamLookNow - R->Camera.CamPos).Rotation();
			const double Tx = FMath::Tan(FMath::DegreesToRadians(30.0)), Ty = FMath::Tan(R->Camera.HalfViewV());
			auto In = [&](const FVector& W) { const FVector V = View.UnrotateVector(W - R->Camera.CamPos); return V.X > 0 && FMath::Abs(V.Y / V.X / Tx) < 1 && FMath::Abs(V.Z / V.X / Ty) < 1; };
			const bool bBall = In(Ball), bPin = In(R->PinWorld() + FVector(0, 0, 100));
			if (!bBall) T->BallOut++;
			// (once it's after the ball: how often the pin came into the picture or left it, and how far it went back)
			if (R->Camera.bChasing)
			{
				if (bPin != T->bSaw) T->Swaps++;
				const double Ahead = FVector::DotProduct(R->Camera.CamPos - R->Camera.ShotFrom, (R->World(R->Res.rest) - R->Camera.ShotFrom).GetSafeNormal2D());
				T->Ahead = FMath::Max(T->Ahead, Ahead);
				T->Backed = FMath::Max(T->Backed, T->Ahead - Ahead);
				// (and how high it was over the ground)
				const FVector Eye = R->Camera.CamPos, Ec = R->Data->WorldToCourse(Eye);
				const double Up = Ec.Y - R->Course.HeightAt(Ec.X, Ec.Z);
				if (T->UpMax < -1e29) T->ZFrom = T->WasZ = Eye.Z;
				T->UpMin = FMath::Min(T->UpMin, Up); T->UpMax = FMath::Max(T->UpMax, Up);
				T->Jump = FMath::Max(T->Jump, FMath::Abs(Eye.Z - T->WasZ) / 100 / FMath::Max(0.001, double(R->GetWorld()->GetDeltaSeconds()))); T->WasZ = Eye.Z;
			}
			T->bSaw = bPin;
			if (!bDown && R->Camera.bChasing)
			{
				// (seconds of the flight the camera was after the ball but hardly moving, past its first half second)
				if (R->AnimT > R->Camera.ApexAt + 0.5 && R->Camera.ApexAt >= 0 && FVector::Dist2D(R->Camera.CamPos, R->Camera.CamGoal) * R->Camera.CamSpeed < 200) T->Still += R->GetWorld()->GetDeltaSeconds();
				T->LagLand = FVector::Dist2D(R->Camera.CamPos, Ball) / 100;
			}
			if (!bDown) { T->LeanAir = FMath::Max(T->LeanAir, R->Camera.PinLean); T->GroundZ = R->Camera.CamPos.Z; }
			else
			{
				// (the bounces: how far the camera went up and down, and how high the ball hopped)
				const double Dz = R->Camera.CamPos.Z - T->GroundZ;
				(Dz > 0 ? T->Rose : T->Fell) += FMath::Abs(Dz); T->GroundZ = R->Camera.CamPos.Z;
				const FVector Bc = R->Data->WorldToCourse(Ball);
				T->BallHop = FMath::Max(T->BallHop, Bc.Y - R->Course.HeightAt(Bc.X, Bc.Z));
			}
			if (bDown) { T->Frames++; T->Both += bBall && bPin; }
			if (R->Camera.ApexAt >= 0 && R->AnimT > R->Camera.ApexAt + 0.5 && !T->bTop) { T->bTop = true; Photo(TEXT("top")); }
			if (bDown && !T->bLand) { T->bLand = true; Photo(TEXT("land")); }
		}
		else
		{
			if (T->bNext)
			{
				// (the next shot's view, settled: does it face the way it's aimed?)
				const FVector Look = R->Camera.CamLookNow - R->Camera.CamPos, Aim(FMath::Sin(R->Heading), -FMath::Cos(R->Heading), 0);
				const double Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Look.GetSafeNormal2D(), Aim), -1.0, 1.0)));
				UE_LOG(LogOTGRound, Display, TEXT("cameratest %d: the next shot's view %.0f degrees off its aim, looking %.0f degrees up: %s"), T->I, Off, Look.Rotation().Pitch, Off < 15 && Look.Rotation().Pitch > -15 ? TEXT("right") : TEXT("WRONG"));
				Photo(TEXT("next"));
				T->I++; T->Step = 0; T->At = Now + 1;
				return true;
			}
			if (R->Phase == AOTGRound::EPhase::Resting && R->PhaseTimer > 0.3) return true;
			Photo(TEXT("rest"));
			const FCase& C = Cases[T->I];
			auto Fits = [&](const FVector& W) { const FVector V = (R->Camera.CamLookNow - R->Camera.CamPos).Rotation().UnrotateVector(W - R->Camera.CamPos); return V.X > 0 && FMath::Abs(V.Y / V.X / FMath::Tan(FMath::DegreesToRadians(30.0))) < 1 && FMath::Abs(V.Z / V.X / FMath::Tan(R->Camera.HalfViewV())) < 1; };
			UE_LOG(LogOTGRound, Display, TEXT("cameratest %d: at the end, the ball %s, the pin %s"), T->I, Fits(R->BallMesh->GetComponentLocation()) ? TEXT("in view") : TEXT("OUT"), Fits(R->PinWorld() + FVector(0, 0, 100)) ? TEXT("in view") : TEXT("OUT"));
			UE_LOG(LogOTGRound, Display, TEXT("cameratest %d, %s: ball and pin both in the picture %d of %d frames after it landed; the ball out of it %d frames of the flight; stopped %.0f m from the pin, camera %.0f m from the ball"),
				T->I, C.What, T->Both, T->Frames, T->BallOut, Dist(R->Res.rest, R->Pin()), FVector::Dist(R->Camera.CamPos, R->BallMesh->GetComponentLocation()) / 100);
			UE_LOG(LogOTGRound, Display, TEXT("cameratest %d: after the ball, the pin came or went %d times, the camera went back %.1f m"), T->I, T->Swaps, T->Backed / 100);
			UE_LOG(LogOTGRound, Display, TEXT("cameratest %d: after the ball, the camera %.2f to %.2f m over the ground, %+.2f m higher at the end than it set off, %.1f m/s up or down at the most"), T->I, T->UpMin, T->UpMax, (R->Camera.CamPos.Z - T->ZFrom) / 100, T->Jump);
			UE_LOG(LogOTGRound, Display, TEXT("cameratest %d: turned to the pin %.2f in the air, stood still %.1f s of it, %.0f m behind the ball as it landed; after the landing the ball hopped %.1f m, the camera went up %.2f m and down %.2f m"), T->I, T->LeanAir, T->Still, T->LagLand, T->BallHop, T->Rose / 100, T->Fell / 100);
			T->bNext = true; T->At = Now + 4;
		}
		return true;
	}));
}

double FOTGRoundCamera::FloorAlong(const FVector& At, const FVector& Dir) const
{
	// (the nearest counting most: a bunker's lip or a bank's edge is a rise, not a jolt)
	const AOTGRuntimeCourse* RC = CourseOf(Round->GetWorld());
	double Sum = 0, Weight = 0;
	for (int32 I = -6; I <= 6; I++)
	{
		const FVector W = At + Dir * (I * 50.0), C = Round->Data->WorldToCourse(W);
		const double G = Round->Course.HeightAt(C.X, C.Z);
		if (!FMath::IsFinite(G)) continue;
		double Z = Round->Data->CourseToWorld(FVector(C.X, G, C.Z)).Z;
		if (RC) Z = FMath::Max(Z, RC->WaterTopAt(W));
		const double K = 7 - FMath::Abs(I);
		Sum += Z * K;
		Weight += K;
	}
	return Weight > 0 ? Sum / Weight : At.Z - ChipUp;
}

void FOTGRoundCamera::UpdateCamera(float Dt)
{
	const float K = 1.f - FMath::Exp(-Dt * CamSpeed);
	if (Round->Phase != AOTGRound::EPhase::Flying && CamGoal.Equals(OrbitGoal, 1.0))
	{
		// Turning to a new aim behind the ball: round the ball, the shorter way, keeping the
		// camera's height and distance from it (in a straight line, a big turn cut low across the ball)
		auto Swing = [&](FVector& Now, const FVector& Goal) {
			const FVector A = Now - OrbitCentre, G = Goal - OrbitCentre;
			double Yaw = FMath::Atan2(A.Y, A.X);
			const double YawG = FMath::Atan2(G.Y, G.X);
			Yaw += FMath::FindDeltaAngleRadians(Yaw, YawG) * K;
			const double R = FMath::Lerp(FVector2D(A).Size(), FVector2D(G).Size(), double(K));
			const double Z = FMath::Lerp(A.Z, G.Z, double(K));
			Now = OrbitCentre + FVector(FMath::Cos(Yaw) * R, FMath::Sin(Yaw) * R, Z);
		};
		Swing(CamPos, CamGoal);
		Swing(CamLookNow, CamLook);
	}
	else
	{
		CamPos += (CamGoal - CamPos) * K;
		// (after a chip: as high over the ground it's crossing as it stood, not cutting through the bank to where it's going)
		if (bChip && CamGoal.Equals(ChipGoal, 0.1)) CamPos.Z = FloorAlong(CamPos, ChipDir) + ChipUp;
		if (Round->Phase != AOTGRound::EPhase::Flying) CamLookNow += (CamLook - CamLookNow) * K;
	}
	// (never under the ground)
	const FVector C = Round->Data->WorldToCourse(CamPos);
	const double G = Round->Course.HeightAt(C.X, C.Z);
	if (FMath::IsFinite(G))
	{
		// (a metre: lower, following the ball in, it skimmed the grass)
		const double MinZ = Round->Data->CourseToWorld(FVector(C.X, G, C.Z)).Z + (bInside ? 15 : bLow ? 32 : 100);
		if (CamPos.Z < MinZ) CamPos.Z = MinZ;
	}
	// (nor under the water: there's nothing to see down there)
	if (const AOTGRuntimeCourse* RC = CourseOf(Round->GetWorld()))
		CamPos.Z = FMath::Max(CamPos.Z, RC->WaterTopAt(CamPos) + 60);
	if (Cam) Cam->SetActorLocationAndRotation(CamPos, (CamLookNow - CamPos).Rotation());
}

void FOTGRoundCamera::UpdateShift(float Dt)
{
	const bool bReady = Round->Phase == AOTGRound::EPhase::Ready;
	// (views the camera cuts to: the shift goes at once with them; the free view and the chase glide away)
	const bool bCut = Round->Flyover.bOn || Round->Replay.bOn || OverviewLeft > 0 || bCutAway;
	const bool bHere = !bCut && !bFreeView && (bReady || !bChasing);
	// (the setting changed: the view behind the ball again)
	if (bReady && !bCut && !bFreeView && (Aside != AsideWant() || AddressLens != AddressLensWant())) AddressView(false);
	const double Want = bHere && !otg::prefs::AimMiddle() ? OffsetNow() : 0.0;
	if (bCut || bShiftSnap) Shift = Want;
	else Shift += (Want - Shift) * (1.0 - FMath::Exp(-Dt * 3.0));
	if (FMath::Abs(Want - Shift) < 1e-4) Shift = Want;
	// (the lens the same way, a little slower: it closes in as the camera sets off after the ball)
	const double WantLens = bHere ? AddressLens : 60.0;
	if (bCut || bShiftSnap) Lens = WantLens;
	else Lens += (WantLens - Lens) * (1.0 - FMath::Exp(-Dt * 2.0));
	if (FMath::Abs(WantLens - Lens) < 0.01) Lens = WantLens;
	if (Cam && !bCutAway) Cam->GetCameraComponent()->SetFieldOfView(float(Lens));   // (a broadcast camera has its own)
	bShiftSnap = false;
	if (UOTGRoundCameraComponent* C = Cam ? Cast<UOTGRoundCameraComponent>(Cam->GetCameraComponent()) : nullptr) C->Shift = Shift;
}

void FOTGRoundCamera::ResetLens()
{
	bBroadcast = bLow = bCutAway = false;
	if (Cam) Cam->GetCameraComponent()->SetFieldOfView(60.f);
}

// Fixed tripods, tracking the actual ball rather than steering along the recorded
// path. Use the finish of the replay, which may be on another hole entirely.
bool FOTGRoundCamera::Broadcast(const FVector& B, bool bPutt)
{
	if (!bBroadcast || bFreeView || !Cam || Round->AnimT < 0) return false;
	const auto& Res = Round->Res;
	const FVector Rest = Round->World(Res.rest);
	const FVector Axis = (Rest - ShotFrom).GetSafeNormal2D();
	if (Axis.IsNearlyZero()) return false;
	const FVector Side(-Axis.Y, Axis.X, 0);
	const double Length = FVector::Dist2D(Rest, ShotFrom);
	const double T = Round->AnimT;
	const double LandT = Res.hasCarryPoint ? Res.carryPoint.t : 0;
	const bool Sand = Round->Replay.bOn ? Round->Replay.Playing.Lie.Contains(TEXT("sand")) || Round->Replay.Playing.Lie.Contains(TEXT("bunker")) :
		Round->Undo && Round->Undo->Lie == otg::Surface::Sand;
	const bool Close = !Round->Replay.bOn || Round->Replay.Playing.Hole == Round->Hole().Number;
	const FVector Cup = Close ? Round->World(Round->Pin()) : Rest;
	const bool Green = FVector::Dist2D(Cup, Rest) < 1800;
	FVector Eye, Look = B;
	float Fov = 48.f;
	bLow = false;
	if (bPutt)
	{
		// Dolly down the line before cutting to the reverse angle at the cup.
		bLow = true;
		if (Length > 500 && FVector::Dist2D(B, Rest) > 370)
			Eye = B - Axis * 240 + Side * 67 + FVector(0,0,48);
		else
		{
			Eye = Rest + Axis * 210 - Side * 115 + FVector(0,0,42);
			if (FVector::Dist2D(Cup, Rest) < 110) Look = FMath::Lerp(B, Cup, .25);
			Fov = 39;
		}
	}
	else if (Sand && T < .32)
	{
		Eye = ShotFrom - Axis * 185 + Side * 315 + FVector(0,0,112);
		Fov = 54;
	}
	else if (LandT < 1.65 || T >= LandT - .78)
	{
		// Across the flag for an approach. Keep the missed green in frame, too.
		const FVector Anchor = Green ? FMath::Lerp(Rest, Cup, .48) : Rest;
		const double Back = Green ? 1370. : 2050.;
		Eye = Anchor + Axis * Back + Side * (Green ? 780. : 1300.) + FVector(0,0,Green ? 156. : 385.);
		if (Green) Look = FMath::Lerp(B, Cup, .38 * FMath::Clamp(1. - FVector::Dist(B, Cup)/2300., 0., 1.));
		Fov = Green ? 54 : 43;
	}
	else if (T > FMath::Min(.85, LandT * .26))
	{
		// Long lens on a stationary tower off the fairway. Reverse sides on replay.
		Eye = ShotFrom + Axis * (.66 * Length) + Side * (Round->Replay.bOn ? -4600. : 4600.) + FVector(0,0,850);
		Fov = float(FMath::Clamp(33. - FVector::Dist(B, Eye) * .00125, 14., 30.));
	}
	else return false;
	// Anchor to the local terrain and lift the tripod over banks in the sightline.
	auto FloorZ = [&](const FVector& W) {
		const auto Q = Round->Data->WorldToCourse(W);
		const double H = Round->Course.HeightAt(Q.X, Q.Z);
		return FMath::IsFinite(H) ? Round->Data->CourseToWorld(FVector(Q.X,H,Q.Z)).Z : W.Z;
	};
	const double Offset = bPutt ? 44. : Sand && T < .32 ? 112. : LandT >= 1.65 && T < LandT - .78 ? 850. : Green ? 156. : 385.;
	Eye.Z = FloorZ(Eye) + Offset;
	for (int32 I = 1; I < 9; ++I)
	{
		const double K = I / 9.;
		const FVector At = FMath::Lerp(Eye, B, K);
		Eye.Z += FMath::Max(0., FloorZ(At) + 16. * (1.-K) - At.Z) / (1.-K);
	}
	CamGoal = CamPos = Eye;
	CamLookNow = CamLook = Look;
	Cam->GetCameraComponent()->SetFieldOfView(Fov);
	bCutAway = true;
	return true;
}
