// Public roads and ambient vehicles. Build the paint and the driving lanes
// together, after both the photo survey and the designer's roads have landed.
#include "World/OTGTraffic.h"
#include "World/OTGCourseShared.h"
#include "World/OTGPaving.h"
#include "World/OTGRoadRoutes.h"

static TAutoConsoleVariable<int32> CVarTraffic(TEXT("OTG.Traffic"),1,TEXT("Show ambient road traffic"));
static TAutoConsoleVariable<int32> CVarLeftTraffic(TEXT("OTG.Traffic.Left"),0,TEXT("Drive on the left (set before loading the course)"));

// The split assets use local +Y forward, +X left, with each wheel and
// brake pivot at its own axle centre. All offsets and radii here are cm.
void FOTGTraffic::FModel::Pose(FInstance& Car,const otg::traffic::FLane& Lane,double At)
{
	const FTransform Body=Lane.At(At);
	const bool Spawn=Car.Index==INDEX_NONE;
	const bool Wrapped=At<Car.Distance;
	if (Spawn) Car.Index=Parts[0].Add(Body);
	else Parts[0].Set(Car.Index,Body,Wrapped);

	// Estimate road curvature over several samples to avoid twitching on
	// rasterised roads. The inner front tire turns through a larger angle.
	const FVector Before=Lane.At(At-4.).GetLocation(),After=Lane.At(At+4.).GetLocation();
	const FVector In=Body.GetLocation()-Before,Out=After-Body.GetLocation();
	const double Span=FVector::Dist2D(Before,After);
	const double Curvature=Span>1. ? 2.*(In.X*Out.Y-In.Y*Out.X)/
		(FMath::Max(1.,In.Size2D()*Out.Size2D())*Span):0.;
	for (int32 I=0;I<4;++I)
	{
		const double X=I%2 ? -HalfTrack:HalfTrack;
		const FVector Centre=Body.TransformPosition(FVector(X,I<2 ? Front:Rear,Radius));
		const double Steer=I<2 ? FMath::Clamp(FMath::Atan2((Front-Rear)*Curvature,1.+X*Curvature),-.48,.48):0.;
		const FQuat Facing=Body.GetRotation()*FQuat(FVector::UpVector,Steer);
		const int32 WheelIndex=Car.Index*4+I;
		auto& Tires=Parts[1];
		if (!Spawn && !Wrapped)
		{
			// Use actual displacement, not requested speed or lane sample
			// count. A stopped car holds its phase and a wrap is a teleport.
			const double Travel=FVector::Dist(Centre,Tires.Current[WheelIndex].GetLocation());
			Car.Roll[I]=FMath::Fmod(Car.Roll[I]+Travel/Radius,UE_DOUBLE_TWO_PI);
		}
		const FQuat Roll(FVector::ForwardVector,-Car.Roll[I]);
		const FQuat Side(FVector::UpVector,I%2 ? UE_DOUBLE_PI:0.);
		const FTransform Tire(Facing*Roll*Side,Centre),Brake(Facing,Centre);
		if (Spawn)
		{
			Tires.Add(Tire);
			Parts[2+I].Add(Brake);
		}
		else
		{
			Tires.Set(WheelIndex,Tire,Wrapped);
			Parts[2+I].Set(Car.Index,Brake,Wrapped);
		}
	}
	Car.Distance=At;
}

void FOTGTraffic::CollectParking(AActor& Course)
{
	TInlineComponentArray<UHierarchicalInstancedStaticMeshComponent*> Lots(&Course);
	for (auto* Lot : Lots)
	{
		const UStaticMesh* Mesh=Lot->GetStaticMesh();
		if (!Mesh || !Mesh->GetPathName().StartsWith(TEXT("/Game/BigSplashCars/Meshes/"))) continue;
		const auto Box=Mesh->GetBoundingBox();
		for (int32 I=0; I<Lot->GetInstanceCount(); ++I)
		{
			FTransform Pose;
			if (!Lot->GetInstanceTransform(I,Pose,true)) continue;
			const auto Centre=Pose.TransformPosition(Box.GetCenter())*.01;
			const auto Size=Box.GetExtent()*Pose.GetScale3D()*.01;
			const auto Axis=Pose.GetUnitAxis(Size.Y>Size.X ? EAxis::Y : EAxis::X);
			Parked.FindOrAdd(Cell(FVector2D(Centre))).Add({FVector2D(Centre),FVector2D(Axis).GetSafeNormal(),
				Centre.Z-Size.Z,FMath::Max(Size.X,Size.Y),FMath::Min(Size.X,Size.Y)});
		}
	}
	Surveyed=true;
}

void AOTGRuntimeCourse::BuildTraffic()
{
	using namespace otg::roads;
	if (Traffic) for (auto* C : Traffic->Components) { Parts.Remove(C); C->DestroyComponent(); }
	const auto ActiveCart=Traffic ? Traffic->Cart : TOptional<otg::traffic::FBody>();
	auto NewFlow=MakeShared<FOTGTraffic>();
	if (Traffic) NewFlow->Wrecks=MoveTemp(Traffic->Wrecks);
	Traffic=MoveTemp(NewFlow);
	Traffic->Cart=ActiveCart;
	const auto* Mask = MaskPixels.Find(TEXT("road"));
	if (!otg::paving::Valid(Mask) || LandCm<=0.) return;

	const double Size = LandCm*.01;
	TArray<FWay> Ways;
	bool Yellow = Data->Longitude < -30.;
	if (Data->RoadNetwork)
	{
		Data->RoadNetwork->TryGetBoolField(TEXT("yellowCentre"),Yellow);
		Read(*Data->RoadNetwork,{Data->HeightX0,Data->HeightZ1},Ways);
	}
	else
	{
		const auto* Base = RoadBase ? RoadBase.Get() : Mask;
		Trace(Size,[&](V2 P){ return otg::paving::Sample(Base,P,Size)>=128.; },Ways);
	}
	for (const FOTGPlacedLine& L : Data->Structures.Lines)
	{
		if (L.Kind!=TEXT("road") || L.Look==TEXT("drive") || L.HalfWidth()<2.65) continue;
		FWay Way;
		Way.Width=L.HalfWidth()*2.;
		Way.Main=L.Look==TEXT("main");
		Way.Placed=true;
		for (V2 P : L.Path(2.)) Way.Points.Emplace(P.X-Data->HeightX0,Data->HeightZ1-P.Y);
		Ways.Add(MoveTemp(Way));
	}
	if (!Ways.Num()) return;
	FOTGTraffic& T = *Traffic;
	otg::FGlbMesh Paint,Unused;
	otg::paving::FPlan Plan(Props,*Data,Ground,MaskPixels,Size,Paint,Unused);
	UMaterialInterface* Mat = Load<UMaterialInterface>(TEXT("M_Prop_bridge"));
	int32 Marked = 0;
	auto Flush = [&]() {
		if (Mat && Paint.Indices.Num())
		{
			auto* C = MeshFromGlb(this,Paint,Data->LevelOrigin,0,true,Mat);
			C->SetCastShadow(false);
			C->SetCullDistance(33000.f);
			Parts.Add(C);
			T.Components.Add(C);
		}
		Paint = otg::FGlbMesh();
	};
	// A single distance grid along each road keeps the dash rhythm through
	// vertices. Check the actual mask, including when a map way extends
	// beyond the surveyed land or crosses a lake.
	const double Hand = CVarLeftTraffic.GetValueOnGameThread() ? -1. : 1.;
	int32 Budget = 45000;
	for (const FWay& W : Ways)
	{
		if (Budget<=0) break;
		TArray<V2> Samples;
		double ToNext = 0.;
		for (int32 I=1; I<W.Points.Num() && Budget>0; ++I)
		{
			const V2 A=W.Points[I-1], B=W.Points[I], U=(B-A).GetSafeNormal();
			const double Len=(B-A).Size();
			if (Len<.01) continue;
			// Clip long OSM ways outside the export before walking them.
			double Lo=0., Hi=Len;
			auto Clip = [&](double Start, double Delta) {
				if (FMath::Abs(Delta)<1.e-8) return Start>=0. && Start<=Size;
				double L=-Start/Delta, H=(Size-Start)/Delta;
				if (L>H) Swap(L,H);
				Lo=FMath::Max(L,Lo); Hi=FMath::Min(Hi,H);
				return Lo<=Hi;
			};
			if (!Clip(A.X,U.X) || !Clip(A.Y,U.Y)) { ToNext=0.; continue; }
			if (Lo>0.) ToNext=Lo;
			for (; ToNext<=Hi && Budget>0; ToNext+=1., --Budget) Samples.Add(A+U*ToNext);
			ToNext=Hi<Len ? 0. : ToNext-Len;
		}
		if (Samples.Num()<3) continue;
		// Smooth the small steering corrections from traced pixels. Leave
		// clipped gaps and the ends of a street where the survey put them.
		const TArray<V2> Raw=Samples;
		for (int32 I=3; I+3<Raw.Num(); ++I)
		{
			V2 Centre=Raw[I]*4.;
			bool Continuous=true;
			for (int32 K=1; K<=3; ++K)
			{
				if ((Raw[I-K]-Raw[I+K]).SizeSquared()>FMath::Square(2.1*K)) Continuous=false;
				Centre+=(Raw[I-K]+Raw[I+K])*double(4-K);
			}
			if (Continuous && (Centre/16.-Raw[I]).SizeSquared()<.16) Samples[I]=Centre/16.;
		}
		const double Half=W.Width*.5;
		const double Edge=Half-.34;
		const int32 Each=FMath::Max(1,W.Lanes/2);
		const double Offset=W.OneWay ? Edge*(1.-1./W.Lanes) : Edge*(1.-.5/Each);
		const FLinearColor White(.53f,.52f,.47f), Gold(.67f,.408f,.036f);
		// A real branch has a road-width mouth and continues beyond the
		// shoulder. One short opening through either curb gives a T or X.
		// This works on older maps with no exported street graph too.
		int32 StartMouth=INDEX_NONE;
		for (int32 K=1; K<Samples.Num(); ++K)
		{
			const V2 P=Samples[K], D=(P-Samples[K-1]).GetSafeNormal();
			bool Open=false;
			if (K+1<Samples.Num() && Plan.Clear(P) && Plan.Asphalt(P)>140.)
				for (double Sign : {-1.,1.})
				{
					const V2 N=Right(D)*Sign;
					if (Plan.Asphalt(P+N*(Half+1.))<128.) continue;
					const V2 Q=P+N*(Half+5.);
					if (Plan.Asphalt(Q)>140. && Plan.Asphalt(Q+D*1.65)>125. && Plan.Asphalt(Q-D*1.65)>125.)
					{ Open=true; break; }
				}
			if (Open && StartMouth==INDEX_NONE) StartMouth=K;
			if (Open || StartMouth==INDEX_NONE) continue;
			const int32 Width=K-StartMouth;
			const V2 Centre=(Samples[StartMouth]+Samples[K-1])*.5;
			StartMouth=INDEX_NONE;
			if (Width>24 || T.Junctions.Num()>=1024) continue;
			const FVector At=Data->LevelOrigin*.01+FVector(Centre,Plan.H(Centre));
			const double Radius=FMath::Clamp(FMath::Max(Half+1.4,Width*.5+2.),5.,14.);
			auto* Shared=T.Junctions.FindByPredicate([&](const auto& J){
				return FMath::Abs(J.Z-At.Z)<2.5 && (J.P-V2(At)).SizeSquared()<FMath::Square(J.Radius+Radius+3.);
			});
			if (Shared)
			{
				const double Span=(Shared->P-V2(At)).Size();
				Shared->P=(Shared->P+V2(At))*.5;
				Shared->Radius=FMath::Min(18.,FMath::Max(Shared->Radius,Radius)+Span*.5);
			}
			else T.Junctions.Add({V2(At),At.Z,Radius});
		}

		TArray<FTransform> Along,Back;
		auto Commit = [&]() {
			auto Lane = [&](TArray<FTransform>& Points, bool Reverse) {
				if (Points.Num()>=76)
				{
					if (Reverse) Algo::Reverse(Points);
					auto& Road=T.Lanes.AddDefaulted_GetRef();
					Road.Keys=MoveTemp(Points);
					Road.Speed=W.Main ? 14.5 : 9.5;
				}
				Points.Reset();
			};
			Lane(Along,false);
			Lane(Back,true);
		};
		for (int32 I=1; I+1<Samples.Num(); ++I)
		{
			const V2 A=Samples[I], B=Samples[I+1];
			if (!Plan.Clear(A) || Plan.Asphalt(A)<128. || Props.UnderHouse(A) || (B-A).SizeSquared()>2.25 || (A-Samples[I-1]).SizeSquared()>2.25)
			{ Commit(); continue; }
			const V2 U=(B-Samples[I-1]).GetSafeNormal(), N=Right(U);
			const V2 Nb=I+2<Samples.Num() ? Right((Samples[I+2]-A).GetSafeNormal()) : N;
			const bool Wide = Plan.Asphalt(A+N*(Half+1.))>128. || Plan.Asphalt(A-N*(Half+1.))>128.;
			// Designer roads have their own line switch and paint mesh.
			if (!W.Placed && Mat && Marked<18000 && Plan.Asphalt(B)>=128. && Plan.Clear(B))
			{
				auto Stripe = [&](double D,double Width,FLinearColor C) {
					const V2 P=A+N*D, Q=B+Nb*D;
					if (Plan.Asphalt(P)<126. || Plan.Asphalt(Q)<126.) return;
					const double K=Width*.5;
					Plan.Trim.Face(Plan.Pt(P-N*K,.054),Plan.Pt(P+N*K,.054),Plan.Pt(Q+Nb*K,.054),Plan.Pt(Q-Nb*K,.054),C);
				};
				const bool Dash = I%(Yellow ? 12 : 9)<3;
				if (W.Main && W.Width>=5.8) for (double S : {-1.,1.})
					if (!Wide || Plan.Asphalt(A+N*(S*(Half+1.)))<=128.) Stripe(S*Edge,.115,White);
				if (W.OneWay)
				{
					if (!Wide && Dash) for (int32 J=1; J<W.Lanes; ++J) Stripe(Edge*(2.*J/W.Lanes-1.),.115,White);
				}
				else
				{
					if (Yellow && W.Main) { Stripe(-.11,.105,Gold); Stripe(.11,.105,Gold); }
					else if (!Wide && Dash) Stripe(0.,.12,Yellow ? Gold : White);
					if (Dash) for (int32 J=1; J<Each; ++J) for (double S : {-1.,1.}) Stripe(S*Edge*J/Each,.115,White);
				}
				++Marked;
				if (Paint.Indices.Num()>4600) Flush();
			}
			auto Pose = [&](double Sign,FTransform& Out) {
				const V2 P=A+N*(Offset*Hand*Sign);
				if (Plan.Asphalt(P-N*.91)<119. || Plan.Asphalt(P+N*.91)<119. || !Plan.Clear(P)) return false;
				const double Front=Plan.H(P+U*1.38), Rear=Plan.H(P-U*1.38), L=Plan.H(P-N*.77), R=Plan.H(P+N*.77);
				const V2 Grade=U*((Front-Rear)/2.76)+N*((R-L)/1.54);
				if (!(Grade.SizeSquared()<.09)) return false;
				const FQuat Q=FRotationMatrix::MakeFromZX(FVector(-Grade,1.),FVector(U*Sign,0.)).ToQuat();
				const FVector Base=Data->LevelOrigin+FVector(P,(Front+Rear+L+R)*.25+.025)*100.;
				Out=FTransform(Q*FQuat(FVector::UpVector,-UE_HALF_PI),Base);
				return true;
			};
			FTransform F,R;
			if (!Pose(1.,F) || (!W.OneWay && !Pose(-1.,R))) { Commit(); continue; }
			if (Along.Num() && FVector::DistSquared(F.GetLocation(),Along.Last().GetLocation())>180.*180.) Commit();
			Along.Add(F);
			if (!W.OneWay) Back.Add(R);
		}
		Commit();
		Flush();
	}
	T.Lanes.Sort([](const auto& A,const auto& B) { return A.Keys.Num()>B.Keys.Num(); });
	T.PlanStops();
	for (const auto& Cross : T.Junctions)
		UE_LOG(LogTemp,Verbose,TEXT("Traffic junction at %.0f %.0f %.0f radius %.1f"),Cross.P.X*100.,Cross.P.Y*100.,Cross.Z*100.,Cross.Radius);
	int32 Lines=0;
	for (const auto& Lane : T.Lanes)
		for (const auto& Stop : Lane.Stops)
		{
			if (!Mat || Stop.Line<3.) continue;
			const FTransform Pose=Lane.At(Stop.Line);
			const V2 P((Pose.GetLocation()-Data->LevelOrigin)*.01);
			const V2 Side=V2(Pose.GetUnitAxis(EAxis::X)).GetSafeNormal();
			if (Plan.Asphalt(P+Side*1.05)<125 || Plan.Asphalt(P-Side*1.05)<125) continue;
			Plan.Strip(P-Side*1.05,P+Side*1.05,.32,.062,FLinearColor(.52f,.51f,.46f));
			++Lines;
			if (Lines%32==0) Flush();
		}
	Flush();
	UE_LOG(LogTemp,Display,TEXT("Traffic: %d junctions, %d stop lines"),T.Junctions.Num(),Lines);
	T.CollectParking(*this);
	// Axles, tire radius and outer edge from design/car-sedan/bodies.py.
	// Parked traffic keeps the cheaper single-mesh version.
	struct FSpec { const TCHAR* Name; double Front,Rear,Radius,Outer; };
	const FSpec Models[]={
		{TEXT("Sedan"),142.,-140.,33.8,90.2},
		{TEXT("SUV"),142.,-142.,36.8,92.5},
		{TEXT("Hatchback"),130.,-130.,32.8,88.},
		{TEXT("Pickup"),172.,-156.,38.8,94.},
		{TEXT("Coupe"),136.,-132.,34.5,92.2}
	};
	if (T.Lanes.Num()) for (const auto& Spec : Models)
	{
		TArray<UStaticMesh*,TInlineAllocator<6>> Meshes;
		for (const TCHAR* Part : {TEXT("Body"),TEXT("Wheel"),TEXT("HubFL"),TEXT("HubFR"),TEXT("HubRL"),TEXT("HubRR")})
		{
			const FString Asset=FString::Printf(TEXT("SM_BS_%s%s"),Spec.Name,Part);
			auto* Mesh=LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/BigSplashCars/Drive/%s.%s"),*Asset,*Asset));
			if (!Mesh) break;
			Meshes.Add(Mesh);
		}
		if (Meshes.Num()!=6) continue;
		// The tire's half width is scaled with the radius by build_car.py.
		auto& Model=T.Groups.AddDefaulted_GetRef();
		Model.Front=Spec.Front;
		Model.Rear=Spec.Rear;
		Model.Radius=Spec.Radius;
		Model.HalfTrack=Spec.Outer-11.25*Spec.Radius/33.8;
		for (auto* Mesh : Meshes)
		{
			auto* Group=NewObject<UInstancedStaticMeshComponent>(this);
			Group->SetMobility(EComponentMobility::Movable);
			Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Group->SetCanEverAffectNavigation(false);
			Group->SetReceivesDecals(false);
			Group->SetStaticMesh(Mesh);
			Group->NumCustomDataFloats=5;
			Group->SetCullDistances(34000,41000);
			Group->RegisterComponent();
			Parts.Add(Group);
			T.Components.Add(Group);
			Model.Parts.Emplace(Group);
		}
	}
	FRandomStream Random(3719);
	for (int32 I=0; I<T.Lanes.Num() && T.Groups.Num(); ++I)
	{
		const auto& Lane=T.Lanes[I];
		const int32 Count=FMath::Max(1,FMath::RoundToInt(Lane.Length()/205.));
		const double Start=Random.FRandRange(.15f,.85f);
		for (int32 J=0; J<Count && T.Cars.Num()<72; ++J)
		{
			const int32 Model=Random.RandRange(0,T.Groups.Num()-1);
			auto& Vehicle=T.Groups[Model];
			const double S=(J+Start)*Lane.Length()/Count;
			const auto Ext=Vehicle.Parts[0].Mesh->GetStaticMesh()->GetBoundingBox().GetExtent()*.01;
			if (!T.AddCar(I,S,Ext.Y+.08,Ext.X)) continue;
			auto& Instance=T.Instances.AddDefaulted_GetRef();
			Instance.Group=Model;
			Vehicle.Pose(Instance,Lane,T.Cars.Last().Distance);
			const FColor Colours[]={{231,234,233},{39,55,75},{166,37,26},{91,94,96},{191,195,198},{34,34,35},{26,75,108}};
			const FLinearColor PaintColour(Colours[Random.RandRange(0,UE_ARRAY_COUNT(Colours)-1)]);
			for (int32 Part=0;Part<Vehicle.Parts.Num();++Part)
			{
				const int32 CountForCar=Part==1 ? 4:1;
				for (int32 K=0;K<CountForCar;++K)
					Vehicle.Parts[Part].Mesh->SetCustomData(Instance.Index*CountForCar+K,
						{PaintColour.R,PaintColour.G,PaintColour.B,.56f,.14f},false);
			}
		}
	}
	UE_LOG(LogTemp,Display,TEXT("Roads: %d ways (%s), %d m marked, %d lanes, %d moving cars"),Ways.Num(),Data->RoadNetwork ? TEXT("mapped") : TEXT("mask"),Marked,T.Lanes.Num(),T.Cars.Num());
	T.Parked.Reset();
	T.Surveyed=false;
	for (int32 I=0; I<FMath::Min(4,T.Lanes.Num()); ++I)
	{
		const auto& Lane=T.Lanes[I];
		const FTransform Mid=Lane.At(Lane.Length()*.5);
		UE_LOG(LogTemp,Verbose,TEXT("Traffic lane %d: %.0f m, midpoint %s yaw %.0f"),I,Lane.Length(),*Mid.GetLocation().ToString(),Mid.Rotator().Yaw+90.);
	}
}

void AOTGRuntimeCourse::MoveTraffic(float Dt)
{
	if (!Traffic) return;
	// Scenery places the clubhouse carts after BuildTraffic.
	if (!Traffic->Surveyed) Traffic->CollectParking(*this);
	if (!Traffic->Cars.Num()) return;
	auto& T=*Traffic;
	if (const bool Show=CVarTraffic.GetValueOnGameThread()!=0; T.Visible!=Show)
	{
		// Don't materialise a paused car on top of the player.
		if (Show && T.Cart)
			for (const auto& Car : T.Cars) if (Car.Body.Touches(*T.Cart,.3)) return;
		for (auto& Model : T.Groups) for (auto& Batch : Model.Parts) Batch.Mesh->SetVisibility(Show);
		T.Visible=Show;
	}
	if (!T.Visible) return;
	T.Advance(Dt);
	for (int32 I=0; I<T.Cars.Num(); ++I)
	{
		const auto& Car=T.Cars[I];
		auto& Mesh=T.Instances[I];
		T.Groups[Mesh.Group].Pose(Mesh,T.Lanes[Car.Lane],Car.Distance);
	}
	for (auto& Model : T.Groups) for (auto& Batch : Model.Parts) Batch.Submit();
}
