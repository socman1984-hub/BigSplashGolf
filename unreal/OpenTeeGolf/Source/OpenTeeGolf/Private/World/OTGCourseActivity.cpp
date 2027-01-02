// Small moving details, in metres when modelling, centimetres when placed.
#include "World/OTGScenery.h"
#include "World/OTGCourseShared.h"
#include "World/OTGCoursePeople.h"
#include "Round/OTGRound.h"
#include "World/OTGTraffic.h"
#include "Camera/PlayerCameraManager.h"

namespace otg::scenery
{
	static FModel Mallard(bool Drake)
	{
		FModel M;
		const C Brown(.114f,.067f,.032f),Head=Drake ? C(.008f,.069f,.044f):Brown;
		const C Side=Drake ? C(.34f,.313f,.259f):C(.196f,.128f,.068f);
		M.Oval({0,0,.043},{.243,.104,.101},Side);
		M.Oval({.129,0,.081},{.112,.095,.104},Drake ? C(.119f,.033f,.016f):Brown);
		M.Oval({-.086,0,.11},{.166,.078,.048},Brown*.56f);
		M.Rod({.158,0,.132},{.187,0,.225},.063,.047,Head);
		if (Drake) M.Rod({.165,0,.159},{.168,0,.169},.061,.059,Cream);
		M.Oval({.202,0,.239},{.072,.058,.061},Head);
		M.Oval({.288,0,.224},{.066,.029,.013},Drake ? C(.68f,.406f,.04f):C(.39f,.124f,.021f));
		for (double S : {-1.,1.})
		{
			M.Oval({.232,.051*S,.25},{.008,.006,.008},Iron*.24f);
			M.Oval({-.056,.074*S,.091},{.154,.028,.057},Side*.57f);
			M.Oval({-.122,.098*S,.083},{.054,.005,.014},C(.023f,.042f,.122f));
			M.Rod({-.17,.036*S,.086},{-.316,.058*S,.156},.047,.005,Drake ? Iron:Brown);
		}
		return M;
	}

	static FModel FlightFeathers(double S)
	{
		FModel M;
		const C Slate(.103f,.093f,.081f);
		M.Face({-.11,0,0},{.107,0,0},{.091,S*.214,.051},{-.12,S*.24,.01},Slate);
		M.Face({-.12,S*.24,.01},{.091,S*.214,.051},{-.026,S*.426,.005},{-.16,S*.356,-.03},Slate*.72f);
		for (int32 I=0;I<6;++I)
		{
			const V Root(-.155+.024*I,S*(.336+.011*I),-.024+.004*I);
			const V End=Root+V(-.059,S*(.073+.008*I),-.024);
			M.Face(Root,Root+X*.035,End+X*.014,End,Iron);
		}
		return M;
	}

	static FModel Leaf(int32 I)
	{
		FModel M;
		const C Pigment=I%2 ? C(.29f,.132f,.028f) : C(.136f,.157f,.036f);
		for (double S : {-1.,1.})
		{
			const V Mid(-.004,S*.022,.006);
			M.Face(-.04*X,.012*X,.047*X+.01*Z,Mid,Pigment);
			M.Face(Mid,.047*X+.01*Z,.012*X,-.04*X,Pigment*.76f);
		}
		M.Rod(-.058*X,-.022*X,.001,.0006,Wood,4);
		return M;
	}

	// Low, reversible autonomous rough mower. The broad cutting deck rides
	// just off the ground. Small tyres and GPS dome read at a distance.
	static FModel Mower()
	{
		FModel M;
		const C Paint(.021f,.089f,.042f),Rubber(.009f,.009f,.008f);
		M.Box({0,0,.14},{1.64,1.76,.12},Paint);
		M.Box({0,0,.28},{1.72,.99,.25},Iron);
		M.Box({0,0,.49},{1.24,.89,.32},Paint);
		M.Box({0,0,.66},{1.18,.83,.04},Paint*1.3f);
		for (double A : {-1.,1.}) for (double B : {-1.,1.})
		{
			const V P(.61*A,.55*B,.24);
			M.Rod(P,P+Y*(B*.23),.24,.24,Rubber,14);
			M.Rod(P+Y*(B*.23),P+Y*(B*.244),.12,.12,Iron*3.f,12);
			M.Box({.61*A,.31*B,.52},{.04,.11,.047},Cream);
		}
		M.Rod({0,0,.64},{0,0,.9},.034,.034,Iron);
		M.Oval({0,0,.917},{.092,.092,.045},Cream);
		return M;
	}

	static FModel Fragment(bool Sand)
	{
		// Build in cm, then export in metres. In metres the squared cross
		// product of a grain's edges falls below GetSafeNormal's tolerance
		// and FModel::Face discards it as a degenerate triangle.
		FModel M;
		if (!Sand)
		{
			M.Oval({0,0,0},{1.9,1.1,.6},C(.041f,.021f,.008f));
			M.Oval({0,0,.5},{1.7,1.2,.3},C(.073f,.116f,.018f));
		}
		else
		{
			// One moving component carries a clump and its halo of fine grains.
			FRandomStream R(4721);
			for (int32 I=0;I<30;++I)
			{
				const double Radius=I<4 ? .45:.23;
				const V P=R.VRand()*R.FRandRange(.2,I<4 ? 1.1:4.9);
				const C Tint=C(.64f,.51f,.32f)*R.FRandRange(.62f,1.24f);
				M.Rod(P,P+Z*Radius*1.65,Radius,Radius*.48,Tint,3);
			}
		}
		for (FVector3f& P : M.Positions) P*=.01f;
		return M;
	}

	// The lip of sand a ball leaves round itself as it buries: an uneven ring, steep on the inside and
	// trailing away outside. In ball radii; its height is for a plugged ball (FOTGScenery::Plug flattens it).
	static FModel PlugLip()
	{
		FModel M;
		constexpr int32 Around=48;
		const double Radii[]={.9,1.16,1.38,1.6,1.84,2.15,2.55,3.05};
		const double Heights[]={-.3,.1,.42,.55,.47,.27,.08,-.12};
		constexpr int32 Rings=UE_ARRAY_COUNT(Radii);
		auto At=[&](int32 I,int32 J)
		{
			const double A=2.*UE_DOUBLE_PI*I/Around;
			const FVector2D Way(FMath::Cos(A),FMath::Sin(A));
			const double Lump=FMath::PerlinNoise2D(Way*1.7+FVector2D(3.1,7.7)),Grain=FMath::PerlinNoise2D(Way*Radii[J]*5.3+FVector2D(11.3,2.9));
			const double R=Radii[J]*(1.+(J>1 ? .13*Lump+.035*Grain:0.));
			const double H=Heights[J]*(Heights[J]>0. ? 1.+.55*Lump+.3*Grain:1.);
			return V(Way.X*R,Way.Y*R,H)*2.135;
		};
		for (int32 J=0;J<Rings;++J) for (int32 I=0;I<Around;++I)
		{
			const V Out=At(I,FMath::Min(J+1,Rings-1))-At(I,FMath::Max(J-1,0)),Along=At(I+1,J)-At(I-1,J);
			const double Speck=FMath::PerlinNoise2D(FVector2D(I*1.37+.5,J*2.71+.5));
			M.Positions.Add(FModel::Export(At(I,J))*.01f);
			M.Normals.Add(FModel::Export((Out^Along).GetSafeNormal()));
			M.Colors.Add(C(.052f,.045f,.024f)*((J<2 ? .55f:J==2 ? .86f:1.f)*(1.f+.22f*float(Speck))));   // (the bunkers' sand, less the sheen this material has and sand hasn't; darker down by the ball)
		}
		for (int32 J=0;J+1<Rings;++J) for (int32 I=0;I<Around;++I)
		{
			// (wound as FModel::Face winds a face seen from above)
			const int32 A=J*Around+I,B=(J+1)*Around+I,D=(J+1)*Around+(I+1)%Around,E=J*Around+(I+1)%Around;
			M.Indices.Append({A,D,B,A,E,D});
		}
		return M;
	}
}

void FOTGScenery::Activity()
{
	using namespace otg::scenery;
	Autumn.Initialize(Seed^73691);
	BuildGroups();
	BuildCircuits();
	// Build shared fragments at load time so a shot never builds a mesh.
	for (int32 I=0;I<30;++I)
	{
		UStaticMeshComponent* Part=nullptr;
		if (I==0 || I==8)
		{
			const auto Shape=Fragment(I==8);
			ensureMsgf(!Shape.Indices.IsEmpty(),TEXT("Empty shot fragment mesh (sand=%d)"),I==8);
			Part=Model(Shape);
		}
		else if (auto* Source=Chips.Last().Mesh.Get())
		{
			Part=NewObject<UStaticMeshComponent>(&Course);
			Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Part->SetStaticMesh(Source->GetStaticMesh());
			Part->SetupAttachment(Course.GetRootComponent());
			Part->RegisterComponent();
			Course.Parts.Add(Part);
		}
		if (Part)
		{
			Part->SetCastShadow(false);
			Part->SetVisibleInRayTracing(false);
			Part->SetVisibility(false);
		}
		Chips.Add({Part,{},{},0.,0.});
	}
	if (auto* Lip=Model(PlugLip()))
	{
		Lip->SetVisibleInRayTracing(false);
		Lip->SetVisibility(false);
		PlugRim=Lip;
	}
	if (!IsDry() && !IsAlpine())
		for (int32 I=0;I<6;++I)
			if (auto* Part=Model(Leaf(I)))
			{
				Part->SetVisibility(false);
				Part->SetCastShadow(false);
				Part->SetVisibleInRayTracing(false);
				Leaves.Add({Part,{},-100.});
			}

	// Stay within the surveyed pond, even on concave banks. Use the actual
	// water component's height, not the terrain at the bottom of the lake.
	const auto Lakes=ReadJson(FPaths::Combine(Course.Data->ExportDir,TEXT("water_bodies.json")));
	if (Lakes && Lakes->Type==EJson::Array)
	for (const auto& Value : Lakes->AsArray())
	{
		const auto Lake=Value->AsObject();
		const TArray<TSharedPtr<FJsonValue>>* Ring=nullptr;
		if (!Lake || Lake->GetStringField(TEXT("type"))!=TEXT("lake") ||
			!Lake->TryGetArrayField(TEXT("points"),Ring) || Ring->Num()<3) continue;
		FBox2D Box(ForceInit);
		for (const auto& Item : *Ring)
			if (const auto Pt=Item->AsObject()) Box+=V2(Pt->GetNumberField(TEXT("x")),Pt->GetNumberField(TEXT("y")))*.01;
		if (!Box.bIsValid || Box.GetSize().GetMin()<15.) continue;
		for (int32 Attempt=0;Attempt<22;++Attempt)
		{
			const V2 P=Box.GetCenter()+Box.GetExtent()*V2(Autumn.FRandRange(-.61,.61),Autumn.FRandRange(-.61,.61));
			bool Clear=true;
			for (int32 I=0;I<=12;++I)
				if (Mask(TEXT("water"),P+V2(I ? 6.5:0.,0).GetRotated(30.*I))<215) {Clear=false;break;}
			if (!Clear) continue;
			V Pond=Ground(P);
			const double Top=Course.WaterTopAt(Pond);
			if (Top<Pond.Z-10. || Top>Pond.Z+1200.) continue;
			Pond.Z=Top;
			const double Phase=Autumn.FRandRange(0.,6.);
			for (int32 J=0;J<2;++J)
			{
				auto* Bird=Model(Mallard(J==0));
				if (!Bird) continue;
				Bird->SetCullDistance(12500);
				Ducks.Add({Bird,Model(FlightFeathers(-1)),Model(FlightFeathers(1)),Pond,Phase+.34*J});
			}
			break;
		}
		if (Ducks.Num()>=10) break;
	}

	// Find a continuous, gently sloping work lane wholly inside the rough.
	// Reject paths, structures, water and playing surfaces along its length.
	for (int32 I=0;I<1800 && Mowers.Num()<3;++I)
	{
		const V2 A(Autumn.FRand()*Land,Autumn.FRand()*Land);
		const V2 D=V2(1.,0.).GetRotated(Autumn.FRand()*360.);
		const V2 Side(-D.Y,D.X);
		if (Mowers.ContainsByPredicate([&](const FMower& M){return (M.A-A).Size()<320.;})) continue;
		bool Safe=true;
		for (int32 J=0;J<=36 && Safe;++J)
		{
			const V2 P=A+D*J;
			if (Mask(TEXT("rough"),P)<150 || !Free(P,1.4) ||
				FMath::Abs(Height(P+D)-Height(P))>.18 || FMath::Abs(Height(P+Side)-Height(P-Side))>.3)
				Safe=false;
		}
		if (Safe) if (auto* Unit=Model(Mower()))
		{
			Unit->SetCullDistance(24500);
			Unit->SetWorldLocationAndRotation(Ground(A),V(D,0).Rotation());
			// Keep the operator outside the deck's swept width and away from play.
			const V2 Stop=A+Side*2.7;
			if (Free(Stop,.7))
			{
				if (auto* Person=Model(otg::scenery::Person(TEXT("Keeper"))))
				{
					Person->SetCullDistance(18000);
					Person->AttachToComponent(Unit,FAttachmentTransformRules::KeepWorldTransform);
					Person->SetAbsolute(true,true,true);
					Person->SetWorldLocationAndRotation(Ground(Stop),V(D-Side,0).Rotation());
				}
			}
			Mowers.Add({Unit,A,A+D*36.,Autumn.FRand()*120.});
		}
	}
	UE_LOG(LogTemp,Display,TEXT("Course activity: %d ducks, %d mowers, %d leaves"),Ducks.Num(),Mowers.Num(),Leaves.Num());
}

void FOTGScenery::AnimateActivity(float Dt)
{
	using namespace otg::scenery;
	auto* PC=Course.GetWorld()->GetFirstPlayerController();
	const V Eye=PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation():Course.Data->LevelOrigin;
	UpdateMarks(Eye);
	const V2 Viewer=V2(Eye-Course.Data->LevelOrigin)*.01;
	const auto Cart=Driver();
	for (auto& Bird : Ducks)
	{
		auto* Body=Bird.Body.Get();
		if (!Body) continue;
		// Depart tangentially, climb into a wide circuit and flare back
		// down to the pond. Never put an airborne shadow on the player.
		double T=FMath::Fmod(Elapsed+Bird.Phase*24.+Bird.FlightOffset,186.);
		if (Cart && T<148. && (V2(Bird.Centre-Course.Data->LevelOrigin)*.01-Cart.GetValue()).Size()<16.)
		{
			Bird.FlightOffset+=148.-T;
			T=148.;
		}
		const double Up=Bird.Left.IsValid() ? FMath::SmoothStep(148.,156.,T)*(1.-FMath::SmoothStep(173.,181.,T)):0.;
		const double A=Bird.Phase+.071*Elapsed+
			(Bird.Left.IsValid() ? 2.*UE_DOUBLE_PI*FMath::SmoothStep(148.,181.,T):0.);
		const double Radius=420.+Up*2550.;
		const double Bob=FMath::Sin(Elapsed*2.8+Bird.Phase);
		const V P=Bird.Centre+V(Radius*FMath::Cos(A),(.62+.38*Up)*Radius*FMath::Sin(A),1.2+Bob*(.48+Breeze)+Up*3210.);
		const V Delta=P-Body->GetComponentLocation();
		const double Yaw=Elapsed>0. && Delta.SizeSquared2D()>.00001 ? Delta.Rotation().Yaw:FMath::RadiansToDegrees(A)+90.;
		const FRotator Attitude(2.*Bob+(T<156.?12.:-3.)*Up,Yaw,-7.*Up);
		Body->SetWorldLocationAndRotation(P,Attitude);
		for (auto* Wing : {Bird.Left.Get(),Bird.Right.Get()}) if (Wing)
		{
			const bool Flying=T>148. && T<181.;
			Wing->SetVisibility(Flying && Body->IsVisible() && FVector::DistSquared(Eye,P)<12500.*12500.);
			if (!Flying) continue;
			const double S=Wing==Bird.Left.Get() ? -1.:1.;
			const double Lift=FMath::SmoothStep(148.,149.,T)*(1.-FMath::SmoothStep(180.,181.,T));
			const double Stroke=13.+42.*FMath::Sin(Elapsed*36.+Bird.Phase);
			Wing->SetWorldScale3D(V(1.,Lift,Lift));
			Wing->SetWorldLocationAndRotation(P+Attitude.RotateVector(V(0,S*6.,11.)),
				Attitude.Quaternion()*FRotator(0,0,S*Stroke).Quaternion());
		}
	}
	if (Course.Traffic)
	{
		Course.Traffic->OnCourse.Reset();
		Course.Traffic->Pedestrians.Reset();
	}
	MoveGroups(Viewer,Dt);
	MoveFleet(Dt);
	ScatterHares();
	const bool Work=Round.IsValid() && (Round->SunHour<0 || (Round->SunHour>=5. && Round->SunHour<11.)) && Round->Weather.RainMm<2.;
	for (auto& Unit : Mowers)
		if (auto* Body=Unit.Body.Get())
		{
			if (Body->IsVisible()!=Work) Body->SetVisibility(Work,true);
			if (!Work) continue;
			// Alternate passes with long stops. Park if play comes close.
			if (Course.Traffic)
			{
				const V Location=Body->GetComponentLocation()*.01;
				const V2 Axis=(Unit.B-Unit.A).GetSafeNormal();
				Course.Traffic->OnCourse.Add({V2(Location),Axis,Location.Z,.9,.91});
				for (const auto& Keeper : Body->GetAttachChildren()) if (Keeper && Keeper->IsVisible())
				{
					const V At=Keeper->GetComponentLocation()*.01;
					Course.Traffic->Pedestrians.Add({V2(At),Axis,At.Z,.52,.52});
				}
			}
			if (Elapsed>0. && (Viewer-(Unit.A+Unit.B)*.5).Size()<57.) continue;
			Unit.Phase=FMath::Fmod(Unit.Phase+Dt,134.);
			const double T=Unit.Phase;
			const double At=FMath::SmoothStep(12.,48.,T)-FMath::SmoothStep(79.,115.,T);
			const V2 P=Unit.A+(Unit.B-Unit.A)*At,Dir=(Unit.B-Unit.A).GetSafeNormal(),Side(-Dir.Y,Dir.X);
			const V2 Gradient=Dir*((Height(P+Dir)-Height(P-Dir))*.5)+Side*((Height(P+Side)-Height(P-Side))*.5);
			Body->SetWorldLocationAndRotation(Ground(P),FRotationMatrix::MakeFromZX(V(-Gradient,1.),V(Dir,0)).ToQuat());
		}

	if (!Leaves.Num() || !Fall()) return;
	if (Elapsed>=NextFall)
	{
		NextFall=Elapsed+Autumn.FRandRange(3.5,10.)/(.46+Breeze);
		// A local search near the camera avoids an emitter on every tree.
		const FIntPoint Tile=Cell(Viewer);
		for (int32 J=0;J<16;++J)
		{
			const auto* Base=Trunks.Find(Tile+FIntPoint(Autumn.RandRange(-3,3),Autumn.RandRange(-3,3)));
			if (!Base || (Viewer-*Base).Size()<5. || (Viewer-*Base).Size()>21.) continue;
			auto& L=Leaves[NextLeaf];
			NextLeaf=(NextLeaf+1)%Leaves.Num();
			L.Centre=Ground(*Base+V2(2.,0.).GetRotated(Autumn.FRand()*360.))+Z*Autumn.FRandRange(348.,625.);
			L.Phase=Elapsed;
			break;
		}
	}
	for (auto& L : Leaves)
		if (auto* Mesh=L.Body.Get())
		{
			const double T=Elapsed-L.Phase;
			if (T>12.) {Mesh->SetVisibility(false);continue;}
			const V Wind=FRotator(0,LastYaw,0).Vector();
			const V P=L.Centre+Wind*(T*(16.+Breeze*219.))+V(47.*FMath::Sin(T*2.7),38.*FMath::Cos(T*3.1),-86.*T+8.*FMath::Sin(T*4.2));
			if (P.Z<=Ground(V2(P-Course.Data->LevelOrigin)*.01).Z || FVector::DistSquared(P,Eye)<260.*260.)
			{
				L.Phase=-100.;
				Mesh->SetVisibility(false);
				continue;
			}
			Mesh->SetVisibility(true);
			Mesh->SetWorldLocationAndRotation(P,FRotator(48.*FMath::Sin(T*5.),T*127.+L.Phase,71.*FMath::Cos(T*3.)));
		}
}

// Reproducible inspection cameras for checking a real shot or an animal.
// No spawning or modification of the play state.
void FOTGScenery::Inspect(UWorld* World,const FString& Feature)
{
	for (TActorIterator<AOTGRuntimeCourse> It(World); It; ++It)
	{
		auto* Site=It->Scenery.Get();
		if (!Site || !Site->Round.IsValid()) continue;
		auto* Player=Site->Round.Get();
		if (Feature.StartsWith(TEXT("traffic")) && It->Traffic)
		{
			const auto& Flow=*It->Traffic;
			const int32 Id=FCString::Atoi(*Feature.Mid(7));
			if (!Flow.Instances.IsValidIndex(Id)) return;
			const auto& Car=Flow.Instances[Id];
			const auto& Model=Flow.Groups[Car.Group];
			const FTransform& Body=Model.Parts[0].Current[Car.Index];
			const FVector Focus=Body.TransformPosition(FVector(0.,0.,Model.Radius+26.));
			UE_LOG(LogTemp,Display,TEXT("Inspect traffic %d %s at %s, %.2f m/s, wheel %.3f rad"),Id,
				*Model.Parts[0].Mesh->GetStaticMesh()->GetName(),*Focus.ToString(),Flow.Cars[Id].Speed,Car.Roll[0]);
			Player->FreeLookAt(Focus,675.,84.,Body.Rotator().Yaw+174.);
			return;
		}
		for (const auto& Run : Site->Circuits)
		{
			const TCHAR* Kind=Run.Job==EJob::Marshal ? TEXT("marshal"):Run.Job==EJob::Golf ? TEXT("golfcart"):
				Run.Job==EJob::Service ? TEXT("maintenance"):TEXT("fairway");
			if (Feature!=Kind || !Run.Crew.IsValid() || !Run.Crew->IsVisible()) continue;
			const auto* Unit=Run.Crew.Get();
			const auto P=Unit->GetComponentLocation();
			UE_LOG(LogTemp,Display,TEXT("Inspect %s at %s, %.1f m/s"),Kind,*P.ToString(),Run.Speed);
			Player->FreeLookAt(P+FVector(0,0,94),815,107,Unit->GetComponentRotation().Yaw+(Run.Job==EJob::Service ? 56.:128.));
			return;
		}
		if (Feature==TEXT("group"))
		{
			for (const auto& G : Site->Groups) if (G.Hole!=Player->HoleIndex)
			{
				Player->FreeLookAt(Site->Ground((G.A+G.B)*.5)+FVector(0,0,81),835,101,FVector(G.A-G.B,0).Rotation().Yaw-94.);
				return;
			}
		}
		if (Feature==TEXT("pond") && Site->Ducks.Num() && Site->Ducks[0].Body.IsValid())
			Player->FreeLookAt(Site->Ducks[0].Body->GetComponentLocation(),580,158,43);
		else if (Feature==TEXT("mower") && Site->Mowers.Num() && Site->Mowers[0].Body.IsValid())
			Player->FreeLookAt(Site->Mowers[0].Body->GetComponentLocation(),1160,280,50);
		else
		{
			const bool Landing=Feature==TEXT("landing");
			const FVector P=Landing ? Site->LandingMark:Site->LaunchMark;
			const auto* CameraFloor=IConsoleManager::Get().FindConsoleVariable(TEXT("OTG.Camera.MinHeight"));
			const double Height=FMath::Max(Landing ? 44.:58.,(CameraFloor ? CameraFloor->GetFloat():1.5f)*100.+6.);
			if (!P.IsZero()) Player->FreeLookAt(P,Landing ? 36.:74.,Height,-30.);
		}
	}
}

#if !UE_BUILD_SHIPPING
static FAutoConsoleCommandWithWorldAndArgs InspectActivity(TEXT("OTG.Scenery.Inspect"),
	TEXT("Inspect strike, landing, pond, mower, marshal, golfcart, maintenance, fairway, group or traffic<index>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args,UWorld* World)
	{
		if (Args.Num()) FOTGScenery::Inspect(World,Args[0]);
	}));
#endif

namespace otg::scenery
{
	static FModel GolfBag(C Shirt)
	{
		FModel M;
		const V Base(0,0,.01),Rim=Base+V(.22,0,.89);
		M.Rod(Base,Rim,.096,.131,Shirt*.6f);
		M.Rod(Rim-Z*.09,Rim,.131,.134,Iron);
		M.Rod(Rim-Z*.148,Rim-Z*.11,.143,.142,Cream);
		for (double S : {-1.,1.}) M.Rod(Rim-Z*.18,Base+V(.45,.18*S,0),.014,.009,Iron);
		for (int32 I=0;I<5;++I)
		{
			const V End=Rim+V(.035*I,(I-2)*.046,.21+.14*(I%2));
			M.Rod(Rim,End,.009,.009,Iron);
			M.Oval(End,{.045,.046,.052},I%2 ? Cream:Iron);
		}
		return M;
	}
}

void FOTGScenery::BuildGroups()
{
	using namespace otg::scenery;
	const auto& D=*Course.Data;
	for (int32 I=0; I<D.Holes.Num() && Groups.Num()<4; ++I)
	{
		const auto& H=D.Holes[I];
		if (!H.Tees.Num()) continue;
		const FVector T=H.Tees.CreateConstIterator()->Value;
		const V2 Green(H.GreenCenter.X-D.HeightX0,D.HeightZ1-H.GreenCenter.Z);
		for (double K : {.57,.74,.42})
		{
			const V2 P=FMath::Lerp(V2(T.X-D.HeightX0,D.HeightZ1-T.Z),Green,K);
			const V2 Axis=(Green-P).GetSafeNormal(), B=P-Axis*4.+V2(-Axis.Y,Axis.X)*2.5;
			auto Clear=[&](V2 Q) {
				return Mask(TEXT("fairway"),Q)>210 && !NearTree(Q,2.) && !Course.Props.UnderHouse(Q)
					&& Course.Ground.GroundDrawnAt(Q.X*100.,Q.Y*100.);
			};
			if (!Clear(P) || !Clear(B) || Groups.ContainsByPredicate([&](const FPair& G){ return (P-G.A).Size()<245.; })) continue;
			auto* A1=Model(Person(TEXT("Address")));
			auto* A2=Model(Person(TEXT("Partner")));
			const FRotator Look=V(Axis,0).Rotation();
			// Plant the feet and club on the local grade. The lead's stance
			// runs parallel to the shot, with the ball out to the side.
			auto PlacePlayer=[&](UStaticMeshComponent* Player,V2 At,bool Lead)->UStaticMeshComponent*
			{
				if (!Player) return nullptr;
				const V2 Right(-Axis.Y,Axis.X);
				const V2 Slope=Axis*(Height(At+Axis*.5)-Height(At-Axis*.5))
					+Right*(Height(At+Right*.5)-Height(At-Right*.5));
				const FQuat Pose=FRotationMatrix::MakeFromZX(V(-Slope,1.),V(Lead ? Right:Axis,0.)).ToQuat();
				Player->SetWorldLocationAndRotation(Ground(At),Pose);
				auto* Head=Model(Person(Lead ? TEXT("AddressHead"):TEXT("PartnerHead")));
				if (Head)
				{
					Head->AttachToComponent(Player,FAttachmentTransformRules::SnapToTargetNotIncludingScale);
					// Local neck pivots in cm from design/course-people/build.py.
					Head->SetRelativeLocation(Lead ? V(17.0092,0,141.9953):V(1,0,153));
				}
				Player->SetVisibility(false,true);
				return Head;
			};
			auto PlaceBag=[&](UStaticMeshComponent* Player,V2 At,C Colour)
			{
				if (Player) if (auto* Bag=Model(GolfBag(Colour)))
				{
					Bag->AttachToComponent(Player,FAttachmentTransformRules::KeepWorldTransform);
					Bag->SetAbsolute(true,true,true);
					Bag->SetWorldLocationAndRotation(Ground(At-Axis*.74+V2(-Axis.Y,Axis.X)*.72),Look);
				}
			};
			PlaceBag(A1,P,C(.055f,.167f,.29f));
			PlaceBag(A2,B,C(.43f,.071f,.036f));
			auto* LeadHead=PlacePlayer(A1,P,true);
			auto* PartnerHead=PlacePlayer(A2,B,false);
			Groups.Add({I,P,B,A1,A2,LeadHead,PartnerHead});
			break;
		}
	}
}

void FOTGScenery::MoveGroups(V2 Viewer,float Dt)
{
	if (!Round.IsValid()) return;
	const auto Cart=Driver();
	for (auto& G : Groups)
	{
		const double Dist=(G.A-Viewer).Size();
		const bool Space=!Cart || (G.Lead.IsValid() && G.Lead->IsVisible()) ||
			((Cart.GetValue()-G.A).Size()>3. && (Cart.GetValue()-G.B).Size()>3.);
		const bool Visible=Space && (Round->IsDriving() || G.Hole!=Round->HoleIndex) && Dist<320. && Round->Weather.RainMm<4.
			&& (Round->SunHour<0 || (Round->SunHour>5. && Round->SunHour<20.));
		for (auto* Body : {G.Lead.Get(),G.Partner.Get()})
			if (Body && Body->IsVisible()!=Visible) Body->SetVisibility(Visible,true);
		if (!Visible) continue;
		const bool Alert=Cart && (G.A-Cart.GetValue()).Size()<21.;
		for (auto* Body : {G.Lead.Get(),G.Partner.Get()})
		{
			if (!Body) continue;
			const bool Lead=Body==G.Lead.Get();
			const auto Location=Body->GetComponentLocation()*.01;
			const V2 Axis=(G.A-G.B).GetSafeNormal();
			if (auto* Head=Lead ? G.LeadHead.Get():G.PartnerHead.Get())
			{
				// Keep the club, feet and ball still. The lead looks up from
				// address, while the other player follows the passing cart.
				double Yaw=Lead ? 0.:14.*FMath::Sin(.36*Elapsed+G.Hole);
				if (Alert)
				{
					const FVector ToCart(Cart.GetValue()-(Lead ? G.A:G.B),0);
					Yaw=Body->GetComponentQuat().UnrotateVector(ToCart).Rotation().Yaw;
					Yaw=FMath::Clamp(Yaw,-67.,67.);
				}
				const FRotator Look(Alert && Lead ? 35.:0.,Yaw,0.);
				Head->SetRelativeRotation(FMath::RInterpTo(Head->GetRelativeRotation(),Look,Dt,4.8f));
			}
			if (Course.Traffic) Course.Traffic->Pedestrians.Add({V2(Location),Axis,Location.Z,.65,.65});
		}
	}
}
