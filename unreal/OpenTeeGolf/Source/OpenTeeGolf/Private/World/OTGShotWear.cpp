// Local, cosmetic traces of a shot. All lengths here are world centimetres.
#include "World/OTGScenery.h"
#include "World/OTGCourseShared.h"
#include "World/OTGSceneryMesh.h"
#include "Round/OTGRound.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Kismet/KismetMaterialLibrary.h"

void FOTGScenery::Shot(AOTGRuntimeCourse* Owner,AOTGRound& Player,bool Landing)
{
	using namespace otg::scenery;
	using S=otg::Surface;
	auto* Site=Owner ? Owner->Scenery.Get() : nullptr;
	const auto& Path=Player.Res.points;
	if (!Site || Player.Replay.bOn) return;
	if (!Landing)
	{
		Site->Track=ETrack::None;
		Site->NextSample=0;
	}
	if (Path.size()<2) return;
	const auto& Hit=Player.Res.carryPoint;
	const S Lie=Landing ? Player.Course.SurfaceAt(Hit.x,Hit.z) : Player.Lie;
	const bool Sand=Lie==S::Sand;
	const bool Pitch=Landing && Lie==S::Green;
	const bool Turf=Lie==S::Fairway || Lie==S::FirstCut || Lie==S::Rough || Lie==S::Fringe || Lie==S::Tee;
	const auto& Launch=Player.LastShot;
	if (Landing)
	{
		if ((!Pitch && !Sand) || Hit.t<.23 || !Player.Res.hasCarryPoint) return;
	}
	else if (!Sand && (!Turf || Launch.VLA<8 || Launch.SpeedMph<14 ||
		(Lie==S::Tee && Launch.VLA<19 && Launch.BackSpin<4000))) return;

	// Only the speed into the slope compresses the turf. A soft, damp
	// green takes a small bruise even from a shorter chip.
	V Point=Player.Camera.ShotFrom,Travel;
	const double Wet=FMath::Clamp(Player.RainFx.Wet,0.f,1.f);
	double Power=FMath::Clamp(Launch.SpeedMph/96.,.25,1.);
	if (Landing)
	{
		Point=Player.World({Hit.x,Hit.y,Hit.z});
		if (Pitch && FVector::DistSquared2D(Point,Player.World(Player.Pin()))<64.) return;
		const otg::PathPoint* Prev=nullptr;
		for (const auto& P : Path)
		{
			if (P.t>Hit.t-.035) break;
			Prev=&P;
		}
		if (!Prev) return;
		Travel=Point-Player.World({Prev->x,Prev->y,Prev->z});
		const auto Normal=Player.Course.NormalAt(Hit.x,Hit.z);
		const double Into=((Prev->x-Hit.x)*Normal.x+(Prev->y-Hit.y)*Normal.y+
			(Prev->z-Hit.z)*Normal.z)/(Hit.t-Prev->t);
		if (Into<(Pitch ? 4.1-1.35*Wet : 1.8)) return;
		Power=FMath::Clamp(Into/23.,.12,1.);
	}
	else Travel=Player.World({Path[1].x,Path[1].y,Path[1].z})-Point;
	const V Aim=Travel.GetSafeNormal2D();
	if (Aim.IsNearlyZero()) return;
	FRandomStream R(Player.Online.ShotSeed^(Landing ? 91247:481));
	const double Length=Landing ? (Sand ? 4.+Power*3.:1.35+Power*2.65+Wet*.6) :
		(Sand ? 14.+Power*8.:8.+Power*7.);
	if (!Landing) Point+=Aim*Length*(Sand ? .21:.56);
	const auto Local=V2(Point-Owner->Data->LevelOrigin)*.01;
	if (!Owner->Ground.GroundDrawnAt(Local.X*100.,Local.Y*100.)) return;
	const V GroundPoint=Site->Ground(Local);
	if (FMath::Abs(Point.Z-GroundPoint.Z)>13.) return;
	Point=GroundPoint;
	// World-space marks follow the ground at every LOD. Keep only the
	// nearest six in the shader, with the rest retained for return visits.
	Site->Mark(Point,Aim,Sand ? -Length:Length);
	if (!Landing && Sand)
	{
		const V Side=Z^Aim;
		const double Hand=Player.HitterLeftHanded() ? -1.:1.;
		// Two planted shoes and their last steps, clipped to the bunker.
		auto Trace=[&](V P,double Radius,float Kind) {
			for (const auto& Offset : {Aim,-Aim,Side,-Side})
			{
				const auto Q=Player.Data->WorldToCourse(P+Offset*Radius);
				if (Player.Course.SurfaceAt(Q.X,Q.Z)!=S::Sand) return;
			}
			Site->Mark(P,Aim,-Radius,Kind);
		};
		for (double Sign : {-1.,1.})
		{
			Trace(Point+Side*Hand*68.+Aim*(Sign*24.-5.),16.,10.f);
			Trace(Point+Side*Hand*(121.+Sign*25.)-Aim*(48.+Sign*8.),16.,10.f);
		}
		Trace(Point-Aim*95.-Side*Hand*23.,58.,20.f);
	}
	(Landing ? Site->LandingMark:Site->LaunchMark)=Point;
	if (!Landing && !Sand && Player.TurfContact)
	{
		UKismetMaterialLibrary::SetVectorParameterValue(&Player,Player.TurfContact,TEXT("TornTurf"),C(Point.X,Point.Y,Point.Z));
		UKismetMaterialLibrary::SetVectorParameterValue(&Player,Player.TurfContact,TEXT("CutAxis"),C(Aim.X,Aim.Y,Length));
	}
	if (!Pitch) Site->Scatter(Point,Aim,Power*(1.-.38*Wet),Sand,Landing,R);
	UE_LOG(LogTemp,Display,TEXT("Shot wear: %s at %s, %.1f cm"),Pitch ? TEXT("pitch mark") : Sand ?
		(Landing ? TEXT("sand landing"):TEXT("sand splash")) : TEXT("divot"),*Point.ToString(),Length*2.);
}

void FOTGScenery::Plug(AOTGRuntimeCourse* Owner,AOTGRound& Player,double Deep,double Size)
{
	auto* Site=Owner ? Owner->Scenery.Get():nullptr;
	auto* Lip=Site ? Site->PlugRim.Get():nullptr;
	if (!Lip) return;
	const bool Show=Deep>.05;
	if (Lip->IsVisible()!=Show) Lip->SetVisibility(Show);
	if (!Show) return;
	// Flat to the bunker's slope, and turned its own way at each spot.
	const auto& P=Player.BallShown;
	const auto N=Player.Course.NormalAt(P.x,P.z);
	const FVector Foot=Player.World(P),Up=(Player.World({P.x+N.x,P.y+N.y,P.z+N.z})-Foot).GetSafeNormal();
	const FQuat Turn=FQuat::FindBetweenNormals(FVector::UpVector,Up)*FQuat(FVector::UpVector,FMath::Frac(P.x*7.31+P.z*3.17)*2.*UE_DOUBLE_PI);
	Lip->SetWorldTransform(FTransform(Turn,Foot,FVector(Size,Size,Size*(.25+.75*Deep))));
}

void FOTGScenery::Scatter(FVector P,FVector Axis,double Strength,bool Sand,bool Landing,FRandomStream& R)
{
	using namespace otg::scenery;
	const V Side=Z^Axis;
	ChipStart=Elapsed;
	bSandLaunch=Sand && !Landing;
	for (int32 I=0;I<Chips.Num();++I)
	{
		auto& Chip=Chips[I];
		auto* Mesh=Chip.Mesh.Get();
		if (!Mesh) continue;
		const bool Show=Sand==(I>=8) && (!Landing || I%2==0);
		Mesh->SetVisibility(Show);
		if (!Show) {Chip.Life=0;continue;}
		const double K=(Landing ? .39:1.)*(.45+.55*Strength);
		// A low, fast sheet in front of the club and a taller curtain
		// rising from the cut. A ball dropping into sand splashes radially.
		const bool High=bSandLaunch && I%3!=0;
		const double Up=K*(High ? R.FRandRange(355.,620.) : R.FRandRange(95.,Sand ? 340.:235.));
		const double Forward=Landing ? R.FRandRange(-220.,290.) :
			High ? R.FRandRange(55.,245.) : R.FRandRange(100.,Sand ? 460.:325.);
		const double Spread=Landing ? 240. : Sand ? 156.:95.;
		Chip.Origin=P+Side*R.FRandRange(-3.,3.)+Z*1.3;
		Chip.Velocity=Axis*(K*Forward)+Side*R.FRandRange(-Spread,Spread)*K+Z*Up;
		Chip.Life=2.*Up/980.+.16;
		Chip.Spin=R.FRandRange(-840.,840.);
		Mesh->SetWorldScale3D(V(Sand ? R.FRandRange(.74,1.52) : R.FRandRange(.54,1.31)));
	}
	UpdateChips();
}

void FOTGScenery::UpdateMarks(const FVector& Eye)
{
	if (!Course.GroundMat || Marks.IsEmpty()) return;
	const V2 Here(Eye);
	if (!bRefreshMarks && (Here-MarkEye).SizeSquared()<10000.) return;
	bRefreshMarks=false;
	MarkEye=Here;
	constexpr int32 Slots=6;
	double Distances[Slots];
	FLinearColor Nearby[Slots];
	for (int32 I=0;I<Slots;++I)
	{
		Distances[I]=FMath::Square(3600.);
		Nearby[I]=FLinearColor::Transparent;
	}
	for (const auto& Mark : Marks)
	{
		double Dist2=(Here-V2(Mark.R,Mark.G)).SizeSquared();
		if (Dist2>=Distances[Slots-1]) continue;
		FLinearColor Trace=Mark;
		for (int32 I=0;I<Slots;++I)
			if (Dist2<Distances[I])
			{
				Swap(Distances[I],Dist2);
				Swap(Nearby[I],Trace);
			}
	}
	static const FName Names[Slots]={TEXT("ShotTrace0"),TEXT("ShotTrace1"),TEXT("ShotTrace2"),
		TEXT("ShotTrace3"),TEXT("ShotTrace4"),TEXT("ShotTrace5")};
	for (int32 I=0;I<Slots;++I)
		Course.GroundMat->SetVectorParameterValue(Names[I],Nearby[I]);
}

void FOTGScenery::UpdateChips()
{
	const double Real=Elapsed-ChipStart;
	const bool Slow=bSandLaunch && Round.IsValid() && Round->Camera.bBroadcast && !Round->Replay.bOn && !Round->Online.bOn
		&& Round->Phase==AOTGRound::EPhase::Flying && Round->AnimT>=0;
	const double T=Slow ? FMath::Min(Real,Round->AnimT) : Real;
	const double Horizontal=bSandLaunch ? (1.-FMath::Exp(-1.5*T))/1.5 : T;
	bool Active=false;
	for (auto& Chip : Chips)
	{
		auto* Mesh=Chip.Mesh.Get();
		if (!Mesh || Chip.Life<=0.) continue;
		// Air drag slows the plume's spread. Retire clumps at the actual
		// bunker face so they don't emerge again through the far side.
		const FVector P=Chip.Origin+FVector(Chip.Velocity.X*Horizontal,Chip.Velocity.Y*Horizontal,
			Chip.Velocity.Z*T-490.*T*T);
		const V2 Local(P-Course.Data->LevelOrigin);
		if (T>=Chip.Life || (T>.03 && P.Z<=Course.Data->LevelOrigin.Z+Course.Ground.GroundAt(Local.X,Local.Y)))
		{
			Mesh->SetVisibility(false);
			Chip.Life=0.;
			continue;
		}
		Active=true;
		Mesh->SetWorldLocationAndRotation(P,FRotator(T*Chip.Spin,Chip.Velocity.Rotation().Yaw,T*Chip.Spin*.66));
	}
	if (!Active) ChipStart=-1.;
}

void FOTGScenery::Mark(FVector P,FVector Axis,double Size,float Kind)
{
	// A circular history across all holes. The shader only sees the nearest six.
	constexpr int32 Limit=512;
	const FLinearColor Trace(P.X,P.Y,FMath::Atan2(Axis.Y,Axis.X)+Kind,Size);
	if (Marks.Num()<Limit) Marks.Add(Trace);
	else Marks[NextMark]=Trace;
	NextMark=(NextMark+1)%Limit;
	bRefreshMarks=true;
}

void FOTGScenery::Roll(AOTGRuntimeCourse* Owner,AOTGRound& Player,int32 SampleCount)
{
	auto* Site=Owner ? Owner->Scenery.Get():nullptr;
	if (!Site || !Owner->GroundMat || Site->NextSample>=SampleCount) return;
	using S=otg::Surface;
	// Keep separate histories so a long putt can't erase a bunker track.
	// See roll_segments in build_course.py. Each vector holds two world XYs.
	static const FName Names[][8]={
		{TEXT("DewRoll0"),TEXT("DewRoll1"),TEXT("DewRoll2"),TEXT("DewRoll3"),
		 TEXT("DewRoll4"),TEXT("DewRoll5"),TEXT("DewRoll6"),TEXT("DewRoll7")},
		{TEXT("SandRoll0"),TEXT("SandRoll1"),TEXT("SandRoll2"),TEXT("SandRoll3"),
		 TEXT("SandRoll4"),TEXT("SandRoll5"),TEXT("SandRoll6"),TEXT("SandRoll7")}};
	const bool Dew=Player.RainFx.Dew*(1.f-Player.RainFx.Wet)>.02f;
	// Consume the actual contact samples even during a skipped flight. An
	// airborne bounce breaks the line, however close it came to the ground.
	for (;Site->NextSample<SampleCount;++Site->NextSample)
	{
		const auto& P=Player.Res.points[Site->NextSample];
		if (P.air) { Site->Track=ETrack::None; continue; }
		const S Lie=Player.Course.SurfaceAt(P.x,P.z);
		const bool Sand=Lie==S::Sand;
		if (!Sand && (!Dew || (Lie!=S::Green && Lie!=S::Fairway && Lie!=S::Tee)))
		{
			Site->Track=ETrack::None;
			continue;
		}
		const ETrack Kind=Sand ? ETrack::Sand:ETrack::Dew;
		const V2 End(Player.World({P.x,P.y,P.z}));
		if (Site->Track!=Kind || (End-Site->TrackEnd).SizeSquared()>10000.)
		{
			Site->Track=Kind;
			Site->TrackStart=Site->TrackEnd=End;
			Site->TrackAxis=V2::ZeroVector;
			continue;
		}
		const V2 Step=End-Site->TrackEnd;
		if (Step.SizeSquared()<.36) continue;
		// Start a new chord at a bend or reversal (e.g. backspin).
		const V2 Delta=End-Site->TrackStart;
		if (Delta.SizeSquared()>90000. || FMath::Abs(Site->TrackAxis^Delta)>2.4 ||
			(Site->TrackAxis|Step)<0.)
		{
			Site->TrackStart=Site->TrackEnd;
			Site->TrackAxis=V2::ZeroVector;
		}
		int32& Slot=Sand ? Site->SandSlot:Site->DewSlot;
		if (Site->TrackAxis.IsZero())
		{
			UE_LOG(LogTemp,Verbose,TEXT("Shot wear: %s track at %s, dew %.2f"),Sand ? TEXT("sand"):TEXT("dew"),
				*Site->TrackStart.ToString(),Player.RainFx.Dew);
			Slot=(Slot+1)%UE_ARRAY_COUNT(Names[0]);
			Site->TrackAxis=Step.GetSafeNormal();
		}
		Site->TrackEnd=End;
		const V2 A=Site->TrackStart;
		const FName Name=Names[Sand][Slot];
		const FLinearColor Segment(A.X,A.Y,End.X,End.Y);
		Owner->GroundMat->SetVectorParameterValue(Name,Segment);
		if (!Sand)
		{
			// The optional close-up blades use the same mown_finish shader.
			const FString Param=Name.ToString();
			Owner->SetGrassParam(TEXT("green"),Param,Segment);
			Owner->SetGrassParam(TEXT("fairway"),Param,Segment);
		}
	}
}
