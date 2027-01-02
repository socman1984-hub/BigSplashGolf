// Course life uses the exported terrain in metres, with world-space collision
// footprints shared with the player's cart. No actors participate in ball play.
#include "World/OTGScenery.h"
#include "World/OTGCourseShared.h"
#include "World/OTGCoursePeople.h"
#include "World/OTGTraffic.h"
#include "Round/OTGRound.h"
#include "Algo/BinarySearch.h"
#include "Components/TextRenderComponent.h"

namespace otg::scenery
{
	// Copy the start before growing the array. Adding an element by
	// reference to its own array is unsafe when storage is reallocated.
	static void CloseLoop(TArray<FVector2D>& Points)
	{
		const FVector2D Start=Points[0];
		Points.Add(Start);
	}

	// Include a crossing cart even if it passes through the lane between
	// now and the end of the lookahead. Ignore a cart on a bridge overhead.
	static bool Yield(const traffic::FBody& Unit,const traffic::FBody& Player,FVector2D Velocity,bool Mowing)
	{
		if (FMath::Abs(Unit.Z-Player.Z)>1.9) return false;
		const auto D=Player.P-Unit.P;
		const double Range=Mowing ? 8.:5.;
		if (D.SizeSquared()<Range*Range) return true;
		const auto Side=traffic::Side(Unit.Axis);
		const double Across=Velocity|Side;
		const double Time=FMath::Abs(Across)>.01 ? FMath::Clamp(-(D|Side)/Across,0.,.85):.85;
		for (double T : {0.,Time,.85})
		{
			const auto Future=D+Velocity*T;
			const double Along=Future|Unit.Axis;
			if (Along>0. && Along<Range+4. && FMath::Abs(Future|Side)<3.) return true;
		}
		return false;
	}

	static FModel CartCrew(bool Marshal,bool Service)
	{
		FModel M=Person(Service ? TEXT("Service"):Marshal ? TEXT("Marshal"):TEXT("Driver"));
		const C Amber(.92f,.31f,.015f),Navy(.012f,.036f,.089f);
		if (Service)
		{
			// Enclose the fixed golf rack in a lockable service box.
			M.Box({-1.075,0,.77},{.85,1.23,.12},Iron);
			M.Box({-1.03,0,1.144},{.65,.98,.836},Pine);
			M.Box({-1.03,0,1.563},{.668,1.004,.068},Iron);
			M.Box({-1.362,0,1.16},{.02,.85,.586},Pine*1.46f);
			M.Box({-1.38,0,1.36},{.034,.29,.041},Iron);
			for (double S : {-1.,1.})
			{
				M.Box({-1.03,S*.496,1.354},{.65,.018,.065},Cream);
				M.Box({-1.03,S*.496,1.283},{.65,.018,.064},Amber);
				M.Box({-1.36,S*.408,1.504},{.04,.083,.122},Iron);
				M.Box({-1.494,S*.485,.793},{.02,.124,.068},Amber);
			}
			for (double D : {-.28,.015})
			{
				M.Box({-1.14,D,1.614},{.264,.264,.038},Iron);
				M.Rod({-1.14,D,1.628},{-1.14,D,2.021},.112,.024,Amber);
				M.Rod({-1.14,D,1.82},{-1.14,D,1.884},.073,.061,Cream);
			}
			M.Rod({-1.43,.32,.8},{-1.222,.32,2.13},.019,.019,Wood);
			M.Box({-1.222,.32,2.13},{.055,.43,.047},Iron);
			for (int I=-5;I<=5;++I) M.Box({-1.16,.32+.038*I,2.13},{.13,.012,.012},Iron);
		}
		else if (Marshal)
		{
			M.Box({-.13,0,1.854},{.36,.56,.099},Iron);
			M.Rod({-.13,0,1.9},{-.13,0,2.048},.101,.086,Amber,16);
			for (double S : {-1.,1.})
			{
				M.Box({-.14,.552*S,1.867},{1.2,.037,.164},Navy);
				for (int I : {-9,-8,-7,7,8,9})
					M.Box({-.14+I*.06,.574*S,1.837+.06*(I%2!=0)},{.06,.012,.06},Cream);
			}
		}
		else AddPassenger(M);
		return M;
	}

	static FModel Greenskeeper()
	{
		FModel M=Person(TEXT("Mower"));
		const C Gold(.82f,.44f,.024f),Green(.018f,.153f,.056f),Tire(.009f,.011f,.01f);
		M.Box({0,0,.36},{2.,.99,.25},Iron);
		M.Box({-.69,0,.65},{.85,1.,.48},Green);
		M.Box({-.69,0,.89},{.86,1.,.044},Gold);
		M.Box({-.05,0,.77},{.51,.52,.124},Tire);
		M.Box({-.29,0,.95},{.09,.5,.45},Tire);
		for (double S : {-1.,1.})
		{
			M.Box({-.463,S*.46,1.36},{.073,.071,1.49},Iron);
			for (double D : {-1.,1.})
			{
				const double R=D>0 ? .33:.245;
				const V P(.67*D,.465*S,R);
				M.Rod(P,P+Y*(S*.26),R,R,Tire,20);
				M.Rod(P+Y*(S*.26),P+Y*(S*.27),R*.56,R*.56,Gold,16);
				M.Box({.67*D,.594*S,R*2.+.071},{.79,.37,.068},Green);
			}
		}
		M.Box({-.463,0,2.102},{.073,.992,.078},Iron);
		for (int I=-1;I<=1;++I)
		{
			const V P(I ? .981:1.18,I*.757,.137);
			M.Box(P,{.52,.742,.185},Green);
			M.Rod(P-Y*.368+X*.217,P+Y*.368+X*.217,.105,.105,Iron,14);
			M.Rod(P,P+V(-.67,-I*.46,.23),.053,.053,Gold);
		}
		M.Rod({.66,0,.43},{.437,0,1.09},.043,.028,Iron);
		M.Rod({.437,0,1.09},{.427,0,1.119},.18,.18,Tire,16);
		return M;
	}
}

TOptional<FVector2D> FOTGScenery::Driver() const
{
	if (Course.Traffic && Course.Traffic->Cart)
		return Course.Traffic->Cart->P-V2(Course.Data->LevelOrigin)*.01;
	return {};
}

bool FOTGScenery::ClearLane(V2 P) const
{
	if (!Course.Ground.GroundDrawnAt(P.X*100.,P.Y*100.) || NearTree(P,1.48) || Course.Props.UnderHouse(P)) return false;
	for (const TCHAR* Key : {TEXT("water"),TEXT("road"),TEXT("tee"),TEXT("bunker"),TEXT("green"),TEXT("stream")})
		if (Mask(Key,P)>36.) return false;
	return !Fixtures.ContainsByPredicate([&](const auto& F){return (P-F.Key).SizeSquared()<FMath::Square(1.3+F.Value);});
}

// Search a bounded portion of the path raster from a tee towards the
// preceding green. Keep a connected run even if a road divides the route.
TArray<FVector2D> FOTGScenery::CartPath(V2 Tee,V2 Goal) const
{
	if (!Course.MaskPixels.Contains(TEXT("path"))) return {};
	struct FNode { FIntPoint Cell; int32 Parent,Depth; };
	TArray<FNode> Queue;
	TSet<FIntPoint> Seen;
	auto Point=[](FIntPoint K){return V2(K.X,K.Y);};
	auto Try=[&](FIntPoint K,int32 Parent,int32 Depth)
	{
		const V2 P=Point(K);
		if (Mask(TEXT("path"),P)<75. || Seen.Contains(K)) return;
		Seen.Add(K);
		if (!ClearLane(P) || (Parent>=0 && FMath::Abs(Height(P)-Height(Point(Queue[Parent].Cell)))>.28)) return;
		Queue.Add({K,Parent,Depth});
	};
	const FIntPoint Centre(FMath::RoundToInt(Tee.X),FMath::RoundToInt(Tee.Y));
	for (int R=0;R<=42 && Queue.IsEmpty();++R)
		for (int J=-R;J<=R && Queue.IsEmpty();++J)
			for (FIntPoint Off : {FIntPoint(J,R),FIntPoint(J,-R),FIntPoint(R,J),FIntPoint(-R,J)})
			{
				Try(Centre+Off,-1,0);
				if (!Queue.IsEmpty()) break;
			}
	int32 End=INDEX_NONE;
	double Best=-1.e6;
	for (int32 I=0;I<Queue.Num() && I<1800;++I)
	{
		const auto Node=Queue[I];
		const double Score=.38*Node.Depth-(Point(Node.Cell)-Goal).Size();
		if (Node.Depth>=38 && Score>Best) {Best=Score;End=I;}
		if (Node.Depth>=275) continue;
		for (int A=-1;A<=1;++A) for (int B=-1;B<=1;++B)
			Try(Node.Cell+FIntPoint(A,B),I,Node.Depth+1);
	}
	TArray<V2> Raw,Line;
	for (int I=End;I>=0;I=Queue[I].Parent) Raw.Add(Point(Queue[I].Cell));
	for (int I=Raw.Num()-1;I>=0;--I)
	{
		V2 P(0,0);
		for (int J=-3;J<=3;++J) P+=Raw[FMath::Clamp(I+J,0,Raw.Num()-1)]/7.;
		// Flood fill hugs the verge. Weight the stronger paving pixels on
		// either side so soft edges and wide paths still give a centre.
		const V2 Axis=(Raw[FMath::Max(I-3,0)]-Raw[FMath::Min(I+3,Raw.Num()-1)]).GetSafeNormal();
		const V2 Cross=otg::traffic::Side(Axis);
		double Offset=0.,Weight=0.;
		for (int K=-20;K<=20;++K)
		{
			const double D=.25*K;
			const double W=FMath::Square(Mask(TEXT("path"),P+Cross*D));
			Weight+=W;
			Offset+=D*W;
		}
		if (Weight>0.) P+=Cross*FMath::Clamp(Offset/Weight,-2.,2.);
		Line.Add(P);
	}
	const auto Centres=Line;
	for (int I=2;I+2<Line.Num();++I)
		Line[I]=(Centres[I-2]+Centres[I-1]+Centres[I]+Centres[I+1]+Centres[I+2])*.2;
	return Line;
}

FVector2D FOTGScenery::FCircuit::At(double S) const
{
	const double Length=Distance.Last();
	S=FMath::Fmod(S+Length,Length);
	const int32 I=FMath::Clamp(Algo::UpperBound(Distance,S),1,Distance.Num()-1);
	return FMath::Lerp(Points[I-1],Points[I],(S-Distance[I-1])/(Distance[I]-Distance[I-1]));
}

void FOTGScenery::BuildCircuits()
{
	using namespace otg::scenery;
	const auto& D=*Course.Data;
	if (!Course.Traffic) Course.Traffic=MakeShared<FOTGTraffic>();
	// Share body, rims and rolling wheels. The original materials take the
	// same five per-instance paint values as the player's undamaged cart.
	for (const TCHAR* Part : {TEXT("Body"),TEXT("Wheel"),TEXT("HubFL"),TEXT("HubFR"),TEXT("HubRL"),TEXT("HubRR")})
	{
		const FString Asset=FString(TEXT("SM_BS_GolfCart"))+Part;
		auto* Mesh=LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/BigSplashCars/Drive/%s.%s"),*Asset,*Asset));
		if (!Mesh) break;
		auto* Group=NewObject<UInstancedStaticMeshComponent>(&Course);
		Group->SetMobility(EComponentMobility::Movable);
		Group->SetStaticMesh(Mesh);
		Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Group->SetCanEverAffectNavigation(false);
		Group->SetReceivesDecals(false);
		Group->NumCustomDataFloats=5;
		Group->RegisterComponent();
		Course.Parts.Add(Group);
		Fleet.Add(MakeShared<FOTGVehicleBatch>(Group));
	}

	// Widen the final few metres into turning loops, slowing at each end.
	// On a fairway keep the decks on two adjacent passes the whole way.
	auto Loop=[&](const TArray<V2>& Line,EJob Job,int32 Hole)
	{
		if (Line.Num()<25) return false;
		const bool Mowing=Job==EJob::Mow;
		FCircuit Run;
		Run.Job=Job;
		Run.Hole=Hole;
		const double Radius=Mowing ? 1.7:2.35;
		for (int Sign : {1,-1})
		{
			V2 Axis(1,0);
			for (int J=0;J<Line.Num();++J)
			{
				const int I=Sign>0 ? J:Line.Num()-1-J;
				Axis=(Line[FMath::Min(I+2,Line.Num()-1)]-Line[FMath::Max(I-2,0)]).GetSafeNormal()*Sign;
				const double Width=Mowing ? Radius:Radius*(1.-FMath::SmoothStep(0.,10.,double(FMath::Min(J,Line.Num()-1-J))));
				Run.Points.Add(Line[I]+otg::traffic::Side(Axis)*Width);
			}
			const V2 End=Sign>0 ? Line.Last():Line[0];
			for (int I=1;I<14;++I) Run.Points.Add(End+otg::traffic::Side(Axis).GetRotated(-180.*I/14.)*Radius);
		}
		CloseLoop(Run.Points);
		double S=0.;
		for (int I=0;I<Run.Points.Num();++I)
		{
			const V2 P=Run.Points[I];
			if (!ClearLane(P)) return false;
			if (Mowing)
			{
				for (V2 Off : {V2(1.4,0),V2(-1.4,0),V2(0,1.4),V2(0,-1.4)})
					if (Mask(TEXT("fairway"),P+Off)<160.) return false;
				for (const auto& G : Groups) if ((G.A-P).Size()<10. || (G.B-P).Size()<10.) return false;
			}
			if (I)
			{
				const double Step=(P-Run.Points[I-1]).Size();
				if (Step<.05 || FMath::Abs(Height(P)-Height(Run.Points[I-1]))>Step*.32) return false;
				S+=Step;
			}
			Run.Distance.Add(S);
		}
		// Give each patrol its own stretch, including its turning space.
		for (const auto& Other : Circuits)
			for (int I=0;I<Run.Points.Num();I+=2)
				if (Other.Points.ContainsByPredicate([&](V2 Q){return (Q-Run.Points[I]).SizeSquared()<25.;})) return false;
		Run.Travel=Mowing ? S*.12:FMath::Min(10.,S*.13);
		Run.Stop=S*.5-4.;
		Run.Crew=Model(Mowing ? Greenskeeper():CartCrew(Job==EJob::Marshal,Job==EJob::Service));
		if (!Run.Crew.IsValid()) return false;
		if (Job==EJob::Marshal) for (int SideSign : {-1,1})
		{
			auto* Sign=NewObject<UTextRenderComponent>(&Course);
			Sign->SetMobility(EComponentMobility::Movable);
			Sign->SetupAttachment(Run.Crew.Get());
			Sign->SetText(FText::FromString(TEXT("MARSHAL")));
			Sign->SetWorldSize(13.f);
			Sign->SetHorizontalAlignment(EHTA_Center);
			Sign->SetVerticalAlignment(EVRTA_TextCenter);
			Sign->SetRelativeLocationAndRotation(V(-14.,57.6*SideSign,186.7),FRotator(0.,90.*SideSign,0.));
			Sign->SetCastShadow(false);
			Sign->RegisterComponent();
			Course.Parts.Add(Sign);
		}
		if (!Mowing)
		{
			const C Paint=Job==EJob::Marshal ? C(.76f,.74f,.63f):Job==EJob::Service ? Pine:
				(Hole%2 ? C(.31f,.031f,.015f):C(.013f,.097f,.142f));
			Run.Instance=Fleet[0]->Current.Num();
			for (int I=0;I<Fleet.Num();++I) for (int J=0;J<(I==1 ? 4:1);++J)
			{
				const int Slot=Fleet[I]->Add(FTransform::Identity);
				Fleet[I]->Mesh->SetCustomData(Slot,{Paint.R,Paint.G,Paint.B,.37f,.08f},false);
			}
		}
		UE_LOG(LogTemp,Display,TEXT("Living course: %s hole %d, %.0f m circuit"),Mowing ? TEXT("fairway"):Job==EJob::Marshal ? TEXT("marshal"):Job==EJob::Service ? TEXT("maintenance"):TEXT("golfcart"),Hole+1,S);
		Circuits.Add(MoveTemp(Run));
		return true;
	};

	auto Local=[&](V P){return V2(P.X-D.HeightX0,D.HeightZ1-P.Z);};
	int Carts=0,Workers=0;
	for (int I=0;I<D.Holes.Num();++I)
	{
		const auto& H=D.Holes[I];
		if (!H.Tees.Num()) continue;
		const V2 T=Local(H.Tees.CreateConstIterator()->Value),Green=Local(H.GreenCenter);
		if (Fleet.Num()==6 && Carts<9)
		{
			const V2 Prev=Local(D.Holes[(I+D.Holes.Num()-1)%D.Holes.Num()].GreenCenter);
			auto Path=CartPath(T,Prev);
			const auto Job=Carts==0 ? EJob::Marshal:Carts%4==2 ? EJob::Service:EJob::Golf;
			for (int N=0;Path.Num()>30 && N<6;++N)
			{
				if (Loop(Path,Job,I)) {++Carts;break;}
				Path.RemoveAt(0,4);
				Path.SetNum(Path.Num()-4);
			}
		}
		if (Workers>=4) continue;
		const V2 Axis=(Green-T).GetSafeNormal();
		for (double A : {.42,.63,.31,.74,.53})
		{
			const V2 Mid=FMath::Lerp(T,Green,A);
			if (Mask(TEXT("fairway"),Mid)<170.) continue;
			TArray<V2> Line;
			for (int J=-19;J<=19;++J) Line.Add(Mid+Axis*J);
			if (Loop(Line,EJob::Mow,I)) {++Workers;break;}
		}
	}
	UE_LOG(LogTemp,Display,TEXT("Living course: %d carts, %d fairway mowers, %d groups"),Carts,Workers,Groups.Num());
}

void FOTGScenery::MoveFleet(float Dt)
{
	using namespace otg::scenery;
	if (!Course.Traffic) return;
	auto& Flow=*Course.Traffic;
	const bool Day=Round.IsValid() && (Round->SunHour<0. || (Round->SunHour>=5. && Round->SunHour<20.));
	for (auto& Run : Circuits)
	{
		auto* Crew=Run.Crew.Get();
		if (!Crew) continue;
		const bool Mowing=Run.Job==EJob::Mow;
		const bool Active=Day && Round->Weather.RainMm<(Mowing ? 2.:5.) &&
			(!Mowing || ((Round->SunHour<11. || Round->IsDriving()) && (Round->IsDriving() || Run.Hole!=Round->HoleIndex)));
		const double Length=Run.Distance.Last();
		auto BodyAt=[&](double S)
		{
			const V P=Ground(Run.At(S))*.01;
			return otg::traffic::FBody{V2(P),(Run.At(S+.94)-Run.At(S-.94)).GetSafeNormal(),P.Z,Mowing ? 1.5:1.42,Mowing ? 1.16:.67};
		};
		auto Body=BodyAt(Run.Travel);
		const bool Show=Active && (Crew->IsVisible() || !Flow.Cart || !Body.Touches(*Flow.Cart,.5));
		const bool Changed=Crew->IsVisible()!=Show;
		if (Changed) Crew->SetVisibility(Show,true);
		if (!Show)
		{
			if (!Mowing && (Changed || !Dt))
				for (int I=0;I<Fleet.Num();++I)
				{
					const int Count=I==1 ? 4:1;
					for (int J=0;J<Count;++J) Fleet[I]->Set(Run.Instance*Count+J,FTransform(FQuat::Identity,V::ZeroVector,V::ZeroVector),true);
				}
			continue;
		}
		const double Remaining=Run.Stop-Run.Travel;
		const V2 Ahead=(Run.At(Run.Travel+4.)-Run.At(Run.Travel+2.)).GetSafeNormal();
		const double Cruise=Mowing ? 1.95:Run.Job==EJob::Service ? 3.65:Run.Job==EJob::Marshal ? 4.1:5.3;
		double Target=FMath::Lerp(1.32,Cruise,FMath::SmoothStep(.66,.99,Ahead|Body.Axis));
		if (!Mowing) Target=FMath::Min(Target,FMath::Sqrt(4.*FMath::Max(0.,Remaining)));
		const bool GivingWay=Flow.Cart && Yield(Body,*Flow.Cart,Flow.CartVelocity,Mowing);
		if (GivingWay) Target=0.;
		const bool Moving=Run.Speed>0.;
		if (Run.Wait>0.) {Run.Wait-=Dt;Target=0.;}
		Run.Speed=FMath::FInterpConstantTo(Run.Speed,Target,double(Dt),Target<Run.Speed ? 3.8:1.48);
		const double Step=Run.Speed*Dt;
		const auto Next=BodyAt(Run.Travel+Step);
		if ((Flow.Cart && Next.Touches(*Flow.Cart,.55)) || Flow.Blocked(Next) ||
			Flow.Pedestrians.ContainsByPredicate([&](const auto& Other){return Next.Touches(Other,.9);}) ||
			Flow.OnCourse.ContainsByPredicate([&](const auto& Other){return Next.Touches(Other,.45);}))
			Run.Speed=0.;
		else
		{
			Body=Next;
			Run.Travel+=Step;
			Run.Roll+=Step/.23;
			if (!Mowing && Run.Travel>=Run.Stop-.035)
			{
				Run.Stop+=Length*.5;
				Run.Speed=0.;
				Run.Wait=Run.Job==EJob::Golf ? 12.:Run.Job==EJob::Marshal ? 4.:7.;
			}
			if (Run.Travel>=Length) {Run.Travel-=Length;Run.Stop-=Length;}
		}
		if (Moving && GivingWay && Run.Speed==0.)
			UE_LOG(LogTemp,Verbose,TEXT("Living course: yielding to player on hole %d, %.1f m clearance to centre"),Run.Hole+1,(Body.P-Flow.Cart->P).Size());
		Flow.OnCourse.Add(Body);
		const V2 P=Run.At(Run.Travel),Dir=Body.Axis,Side=otg::traffic::Side(Dir);
		const V2 Slope=Dir*((Height(P+Dir)-Height(P-Dir))*.5)+Side*(Height(P+Side*.5)-Height(P-Side*.5));
		const FQuat Q=FRotationMatrix::MakeFromZX(V(-Slope,1.),V(Dir,0.)).ToQuat();
		const V Base=Ground(P);
		Crew->SetWorldLocationAndRotation(Base,Q);
		if (Mowing) continue;
		const bool Reset=Changed || !Dt;
		Fleet[0]->Set(Run.Instance,FTransform(Q*FQuat(Z,-UE_HALF_PI),Base),Reset);
		const double Steer=FMath::Clamp((Ahead|Side)*.62,-.52,.52);
		for (int I=0;I<4;++I)
		{
			const V Hub=Base+Q.RotateVector(V(I<2 ? 82.:-84.,I%2 ? 50.:-50.,23.));
			const FQuat Facing=Q*FQuat(Z,(I<2 ? Steer:0.)-UE_HALF_PI);
			Fleet[I+2]->Set(Run.Instance,FTransform(Facing,Hub),Reset);
			Fleet[1]->Set(Run.Instance*4+I,FTransform(Facing*FQuat(X,-Run.Roll)*FQuat(Z,I%2 ? UE_PI:0.),Hub),Reset);
		}
	}
	for (auto& Batch : Fleet) Batch->Submit();
}

void FOTGScenery::ScatterHares()
{
	const auto Cart=Driver();
	for (auto& Hare : Hares)
	{
		auto* Body=Hare.Body.Get();
		if (!Body || !Body->IsVisible()) continue;
		const V2 P=V2(Body->GetComponentLocation()-Course.Data->LevelOrigin)*.01;
		if (Cart && Elapsed-Hare.Dash>2.8 && (P-Cart.GetValue()).Size()<12.)
		{
			const V2 Away=(P-Cart.GetValue()).GetSafeNormal();
			for (double Angle : {0.,32.,-32.,64.,-64.})
			{
				const V2 Dir=Away.GetRotated(Angle);
				int N=1;
				while (N<=10 && Free(P+Dir*N,.32)) ++N;
				if (N<5) continue;
				Hare.From=P;
				Hare.To=P+Dir*(N-1);
				Hare.Dash=Elapsed;
				break;
			}
		}
		if (Hare.Dash<0.) continue;
		const double T=FMath::Min(1.,(Elapsed-Hare.Dash)/1.85);
		const FVector Facing(Hare.To-Hare.From,0);
		FVector Place=Ground(FMath::Lerp(Hare.From,Hare.To,T));
		Place.Z+=17.*FMath::Abs(FMath::Sin(T*5.*UE_DOUBLE_PI));
		Body->SetWorldLocationAndRotation(Place,Facing.Rotation());
		if (T>=1.) Hare.Dash=-100.;
	}
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGCourseTrafficTest,"OpenTeeGolf.Round.CourseTraffic",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOTGCourseTrafficTest::RunTest(const FString&)
{
	using namespace otg::scenery;
	TArray<FVector2D> Route={{0.,0.},{0.,2.},{1.,2.},{1.,0.}};
	Route.Shrink();
	CloseLoop(Route);
	TestTrue(TEXT("Closing a patrol survives reallocation"),Route.Num()==5 && Route[0]==Route.Last());
	const otg::traffic::FBody Unit{{0.,0.},{1.,0.},10.};
	otg::traffic::FBody Player{{8.,0.},{-1.,0.},10.};
	const FVector2D Still=FVector2D::ZeroVector;
	TestTrue(TEXT("Stop for a parked cart on the path"),Yield(Unit,Player,Still,false));
	Player.P={6.,5.};
	TestTrue(TEXT("Brake before a fast cart crosses"),Yield(Unit,Player,{0.,-13.},false));
	TestFalse(TEXT("Resume when the crossing clears"),Yield(Unit,Player,{0.,3.},false));
	TestTrue(TEXT("Give a cutting deck extra clearance"),Yield(Unit,Player,Still,true));
	Player.P={-7.,.5};
	TestFalse(TEXT("Can drive away from a following cart"),Yield(Unit,Player,Still,false));
	Player.P={2.,0.};
	TestTrue(TEXT("Close cart is inside safety buffer"),Yield(Unit,Player,Still,false));
	Player.Z+=3.;
	TestFalse(TEXT("Separate levels do not block each other"),Yield(Unit,Player,Still,false));
	return true;
}
#endif

