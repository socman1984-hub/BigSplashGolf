#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Round/OTGCartRide.h"
#include "Round/OTGCartCockpit.h"
#include "Round/OTGCartAudio.h"
#include "Round/OTGCartEquipment.h"
#include "Audio.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Round/OTGCartDamage.h"
#include "Round/OTGCartTracks.h"
#include "World/OTGTraffic.h"
#include "World/OTGRoadRoutes.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGCartCockpitTest,"OpenTeeGolf.Round.CartCockpit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOTGCartCockpitTest::RunTest(const FString&)
{
	using namespace otg::cart;
	FScreen Glass;
	Glass.Step(.2,0.,5.,true);
	TestTrue(TEXT("Dry auto stays parked"),Glass.Angle==FScreen::Park && Glass.Drops.IsEmpty());
	Glass.Step(.2,2.5,5.,true);
	TestTrue(TEXT("Rain starts auto and leaves beads"),Glass.Angle<FScreen::Park && Glass.Drops.Num()>0);
	const double Stopped=Glass.Angle;
	Glass.Step(.2,2.5,0.,false);
	TestEqual(TEXT("No motor with flat battery"),Glass.Angle,Stopped);
	Glass=FScreen();
	Glass.Cycle();
	Glass.Drops={{0.,30.,.2,5.,0.},{0.,60.,.2,5.,0.}};
	for (int32 I=0;I<3;++I) Glass.Step(.25,0.,0.,true);
	TestTrue(TEXT("Blade clears swept area only"),Glass.Drops.Num()==1 && Glass.Drops[0].Y==60.);
	Glass.Cycle(); Glass.Cycle();
	for (int32 I=0;I<6;++I) Glass.Step(.25,0.,0.,true);
	TestTrue(TEXT("Switch off returns blade to rest"),Glass.Mode==FScreen::EMode::Off && Glass.Angle==FScreen::Park);
	for (int32 I=0;I<40;++I) Glass.Step(.25,10.,10.,true);
	TestTrue(TEXT("Storm bead count bounded"),Glass.Drops.Num()<=1300 && Glass.Drops.Num()>0);
	for (int32 I=0;I<40;++I) Glass.Step(.25,0.,0.,true);
	TestTrue(TEXT("Glass dries"),Glass.Drops.IsEmpty());

	FCockpit Cab;
	FRide Ride;
	FMotion M;
	const auto Door=Cab.Eye();
	Cab.Board=1.;
	TestTrue(TEXT("Seat behind wheel and inside left post"),Door.Y< -60. && Cab.Eye().Y> -50. && Cab.Eye().X<0.);
	M.Speed=3.;
	Ride.Corners[0].V=.7;
	Cab.Step(M,Ride,1.,false,.2,true);
	TestTrue(TEXT("Suspension reaches the head and gas presses"),Cab.Heave.X<0. && Cab.Throttle>.99 && Cab.Brake==0.);
	Ride={};
	Cab.Step(M,Ride,-1.,false,.2,false);
	TestTrue(TEXT("Opposite input brakes before reversing"),Cab.Brake>.99 && Cab.Throttle==0.);
	M.Speed=-2.;
	Cab.Step(M,Ride,-1.,false,.2,false);
	TestTrue(TEXT("Reverse uses accelerator"),Cab.Throttle>.99 && Cab.Brake==0.);
	Cab.Step(M,Ride,1.,true,.2,false);
	TestTrue(TEXT("Brake overrides throttle"),Cab.Brake>.99 && Cab.Throttle==0.);
	for (int32 I=0;I<10;++I) Cab.Step(M,Ride,0.,false,.2,false);
	TestTrue(TEXT("No idle head drift"),FMath::Abs(Cab.Heave.X)<.001 && Cab.Brake==0.);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGCartTest,"OpenTeeGolf.Round.Cart",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FOTGCartTest::RunTest(const FString&)
{
	using namespace otg::cart;
	auto Free=[](const FMotion&){ return true; };
	FMotion M;
	for (int32 I=0; I<60; ++I) M.Step(.1,1.,0.,false,7.2,Free);
	TestTrue(TEXT("Speed limit and wheel motion"),FMath::IsNearlyEqual(M.Speed,7.2) && M.P.X>30. && M.Wheel!=0.);
	M.Step(.25,1.,1.,false,7.2,Free);
	TestTrue(TEXT("Right turn"),M.P.Y>0. && M.Yaw>0.);
	for (int32 I=0; I<7; ++I) M.Step(.2,1.,0.,true,7.2,Free);
	TestTrue(TEXT("Brake takes priority"),M.Speed==0. && M.Steer==0.);
	const double X=M.P.X;
	M.Step(.2,-1.,1.,false,7.2,Free);
	TestTrue(TEXT("Reverse"),M.Speed<0. && M.P.X<X);
	M=FMotion();
	M.Speed=8.5;
	M.Step(.25,1.,0.,false,8.5,[](const FMotion& F){return F.P.X<.7 || F.P.X>1.;});
	TestTrue(TEXT("Does not skip a narrow obstacle"),M.P.X<.7 && M.P.X>.45 && M.Speed==0.);
	M.Step(.2,-1.,0.,false,8.5,Free);
	TestTrue(TEXT("Back out of obstruction"),M.Speed<0.);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGRoadTest,"OpenTeeGolf.Round.Roads",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FOTGRoadTest::RunTest(const FString&)
{
	using namespace otg::roads;
	TArray<FWay> Ways;
	Trace(300.,[](V2 P){
		return P.X>10 && P.X<290 && (FMath::Abs(P.Y-47.)<3.6 || FMath::Abs(P.Y-128.)<1.8 ||
			(P.Y>180 && P.Y<250 && P.X<120));
	},Ways);
	TestEqual(TEXT("One public road, no drive or parking lot"),Ways.Num(),1);
	if (Ways.Num())
	{
		TestTrue(TEXT("Continuous road"),Ways[0].Points.Num()>80);
		for (V2 P : Ways[0].Points) TestTrue(TEXT("Centred on pavement"),FMath::Abs(P.Y-47.)<.6);
	}
	Ways.Reset();
	TSharedPtr<FJsonObject> Net;
	const FString Json=TEXT(R"({"roads":[{"kind":"primary","width":8,"lanes":2,"oneway":true,"pts":[[-90,80],[75,-40]]},
		{"kind":"service","width":7,"pts":[[1,2],[3,4]]},{"width":6,"pts":[[0,0],null]}]})");
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Net)) return false;
	Read(*Net,{-100.,100.},Ways);
	TestEqual(TEXT("Skip service and malformed roads"),Ways.Num(),1);
	if (Ways.Num())
	{
		TestTrue(TEXT("Keep mapped direction and lane count"),Ways[0].OneWay && Ways[0].Lanes==2);
		TestTrue(TEXT("North goes up"),Ways[0].Points[0].Equals(V2(10.,20.)) && Ways[0].Points[1].Equals(V2(175.,140.)));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGTrafficTest,"OpenTeeGolf.Round.Traffic",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FOTGTrafficTest::RunTest(const FString&)
{
	using namespace otg::traffic;
	auto Route=[](bool Vertical) {
		FLane Road;
		Road.Speed=14.5;
		for (int32 I=-60; I<=60; ++I)
			Road.Keys.Emplace(FRotator(0,Vertical ? 0 : -90,0),Vertical ? FVector(0,I*100.,0) : FVector(I*100.,0,0));
		return Road;
	};
	FFlow Flow;
	Flow.Lanes.Add(Route(false));
	Flow.Lanes.Add(Route(true));
	Flow.Junctions.Add({V2::ZeroVector,0.,5.});
	Flow.PlanStops();
	if (!TestEqual(TEXT("One gate per crossing"),Flow.Lanes[0].Stops.Num(),1)) return false;
	if (!Flow.AddCar(0,25.,2.4,1.) || !Flow.AddCar(1,22.,2.4,1.) || !Flow.AddCar(0,10.,2.4,1.)) return false;
	TestFalse(TEXT("Occupied lane spawn rejected"),Flow.AddCar(0,25.,2.4,1.));
	Flow.Cart=FBody{{0,0},{1,0},0};
	for (int32 I=0; I<40; ++I) Flow.Advance(.25);
	TestTrue(TEXT("Cars wait for cart and queue without overlap"),Flow.Cars[0].Speed==0. && Flow.Cars[1].Speed==0. &&
		Flow.Cars[0].Body.P.X < -7. && Flow.Cars[1].Body.P.Y < -7. && Flow.Cars[2].Distance+5.<Flow.Cars[0].Distance);
	TestTrue(TEXT("Both have stopped at their lines"),Flow.Cars[0].Waiting>1. && Flow.Cars[1].Waiting>1.);
	Flow.Cart.Reset();
	Flow.Advance(.1);
	TestEqual(TEXT("First arrival proceeds"),Flow.Junctions[0].Owner,0);
	bool Contact=false, Crossed[3]={};
	for (int32 I=0; I<140; ++I)
	{
		Flow.Advance(.1);
		for (int32 K=0; K<3; ++K)
		{
			Crossed[K]|=Flow.Cars[K].Distance>68.;
			Contact|=Flow.Blocked(Flow.Cars[K].Body,K);
		}
	}
	TestFalse(TEXT("Crossing, following and looping stay clear"),Contact);
	TestTrue(TEXT("All three clear the intersection"),Crossed[0] && Crossed[1] && Crossed[2]);

	FFlow Single;
	Single.Lanes.Add(Route(false));
	if (!Single.AddCar(0,15.,2.4,1.)) return false;
	auto& Car=Single.Cars[0];
	Car.Speed=14.;
	Single.Cart=FBody{{-30.,-5.},{0,1},0};
	Single.CartVelocity=V2(0.,4.);
	Single.Advance(.25);
	TestTrue(TEXT("Brake before the approaching cart enters the lane"),Car.Speed<14.);
	Single.Cart=FBody{{-29.,0.},{0,1},0};
	Single.CartVelocity=V2::ZeroVector;
	for (int32 I=0; I<16; ++I) Single.Advance(.25);
	TestTrue(TEXT("Stopped short of stationary cart"),Car.Speed==0. && Car.Body.P.X < -32.);
	TestTrue(TEXT("Cart cannot drive into the side of a car"),Single.Blocked({Car.Body.P+V2(0.,1.6),{0,1},0}));
	TestFalse(TEXT("Bridge above road is clear"),Single.Blocked({Car.Body.P,{1,0},5.}));
	Single.Cart.Reset();
	Single.Advance(.25);
	TestTrue(TEXT("Accelerate when clear"),Car.Speed>0.);
	Single.Visible=false;
	TestFalse(TEXT("Hidden moving cars have no collision"),Single.Blocked(Car.Body));
	Single.Parked.FindOrAdd(FFlow::Cell(Car.Body.P)).Add(Car.Body);
	TestTrue(TEXT("Parked cars remain solid"),Single.Blocked(Car.Body));

	FFlow Reverse;
	Reverse.Lanes.Add(Route(false));
	if (!Reverse.AddCar(0,15.,2.4,1.)) return false;
	Reverse.Cars[0].Speed=14.;
	Reverse.Cart=FBody{{-30.,5.},{0,1},0};
	Reverse.CartVelocity=V2(0.,-4.);
	Reverse.Advance(.25);
	TestTrue(TEXT("Also yield to a cart reversing into the road"),Reverse.Cars[0].Speed<14.);

	FFlow Partial;
	Partial.Lanes.Add(Route(false));
	Partial.Junctions.Add({{-60,0},0.,5.});
	Partial.Junctions.Add({{0,0},0.,5.});
	Partial.PlanStops();
	TestTrue(TEXT("Lane starting in junction spawns beyond it and still stops at the next"),
		Partial.AddCar(0,0.,2.4,1.) && Partial.Cars[0].Body.P.X>-52. &&
		Partial.Lanes[0].Stops.Num()==1 && Partial.Lanes[0].Stops[0].Junction==1);

	FFlow Stop;
	Stop.Lanes.Add(Route(false));
	Stop.Junctions=Flow.Junctions;
	Stop.Junctions[0].Owner=INDEX_NONE;
	Stop.PlanStops();
	if (!Stop.AddCar(0,50.,2.4,1.)) return false;
	for (int32 I=0; I<20 && !Stop.Cars[0].Ticket; ++I) Stop.Advance(.1);
	TestTrue(TEXT("Full stop even with no cross traffic"),Stop.Cars[0].Ticket!=0 && Stop.Cars[0].Speed==0.);
	Stop.Advance(.25);
	TestTrue(TEXT("Dwell at the stop line"),Stop.Cars[0].Speed==0.);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGCartEquipmentTest,"OpenTeeGolf.Round.CartEquipment",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOTGCartEquipmentTest::RunTest(const FString&)
{
	using namespace otg::cart;
	FEquipment E;
	E.Indicate(-1);
	TestTrue(TEXT("Left flashes immediately"),E.Flash()==-1);
	E.Update(.5,2.,.3,-.25,false);
	TestTrue(TEXT("Dark phase"),E.Signal==-1 && E.Flash()==0);
	E.Update(.35,1.,.3,0.,false);
	TestTrue(TEXT("Straightening cancels signal"),E.Signal==0);
	E.Indicate(1); E.Indicate(1);
	TestTrue(TEXT("Repeat cancels signal"),!E.Signal);
	E.Lights=true;
	E.Update(60.,250.,.8,0.,false);
	TestTrue(TEXT("Travel and lights consume charge"),E.Battery<.98);
	TestFalse(TEXT("No charging on the move"),E.Plug(true,1.));
	TestFalse(TEXT("No charging away from post"),E.Plug(false,0.));
	E.Battery=.20;
	TestTrue(TEXT("Connecting sets the brake"),E.Plug(true,0.) && E.Parking);
	E.Update(5.,0.,0.,0.,true);
	TestTrue(TEXT("Charge accumulates"),FMath::IsNearlyEqual(E.Battery,.40));
	E.Park();
	TestTrue(TEXT("Releasing brake disconnects"),!E.Parking && !E.Charging);
	E.Plug(true,0.);
	E.Update(30.,0.,0.,0.,true);
	TestTrue(TEXT("Full charge stops and remains parked"),E.Battery==1. && E.Parking && !E.Charging);
	E.Indicate(1);
	E.Battery=.00001;
	E.Update(1.,0.,0.,0.,true);
	TestTrue(TEXT("Flat battery cuts lights"),!E.Battery && !E.Lights && !E.Signal);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGCartTerrainTest,"OpenTeeGolf.Round.CartTerrain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOTGCartTerrainTest::RunTest(const FString&)
{
	using namespace otg::cart;
	auto Free=[](const FMotion&) { return true; };
	auto Run=[&](FMotion M,FGround G,double Gas,double Turn,bool Brake,int32 Frames)
	{
		for (int32 I=0;I<Frames;++I) M.Step(.02,Gas,Turn,Brake,7.2+1.3*G.Hard,Free,1.,G);
		return M;
	};
	FGround Hill,Wet,Path,Side;
	Hill.Grade=.19; Wet.Wet=1.; Path.Hard=1.; Side.Bank=.18;
	const auto Uphill=Run({},Hill,1.,0.,false,260);
	TestTrue(TEXT("Climbing costs speed"),Uphill.Speed>2. && Uphill.Speed<6.5);
	TestTrue(TEXT("Roll back when released"),Run({},Hill,0.,0.,false,55).Speed<-.3);
	TestTrue(TEXT("Hold on incline"),Run({},Hill,0.,0.,true,55).Speed==0.);
	Hill.Grade=-.19;
	FMotion Fast;
	Fast.Speed=7.2;
	TestTrue(TEXT("Gains speed freewheeling downhill"),Run(Fast,Hill,0.,0.,false,55).Speed>Fast.Speed);
	TestTrue(TEXT("Wet braking distance"),Run(Fast,Wet,0.,0.,true,150).P.X>1.6*Run(Fast,{},0.,0.,true,150).P.X);
	TestTrue(TEXT("Drifts down a side slope"),Run(Fast,Side,1.,0.,false,50).P.Y<-.1);
	const auto Slide=Run(Fast,Wet,1.,1.,false,60);
	TestTrue(TEXT("Wet slide instead of rollover"),Slide.Slide<-.5 && !Slide.Tipped && Slide.Slip>.5);
	const auto Over=Run(Fast,Path,1.,1.,false,65);
	TestTrue(TEXT("Sustained high grip tip carries momentum"),Over.Tipped==1 && Over.RollTime>=FMotion::Landing && Over.Speed>1.);
	const auto Rest=Run(Over,Path,1.,-1.,true,110);
	TestTrue(TEXT("Slides after touchdown"),(Rest.P-Over.P).Size()>.45 && Rest.Speed==0.);
	TestTrue(TEXT("Throttle cannot restart a tipped cart"),Run(Rest,Path,1.,0.,false,55).P==Rest.P);
	auto Wall=Over;
	Wall.Step(.2,1.,1.,false,8.5,[&](const FMotion& At){ return (At.P-Over.P).Size()<.25; },1.,Path);
	TestTrue(TEXT("Slide respects obstacles"),Wall.Speed==0. && (Wall.P-Over.P).Size()<.25);
	TestTrue(TEXT("Brief turn stays upright"),!Run(Fast,Path,1.,1.,false,16).Tipped);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGCartEnvironmentTest,"OpenTeeGolf.Round.CartEnvironment",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOTGCartEnvironmentTest::RunTest(const FString&)
{
	using namespace otg::cart;
	FSoil Dirt;
	Dirt.Travel(20.,.9,true,false,true,0.);
	TestTrue(TEXT("Wet rough transfers grass and mud"),Dirt.Grass>.4 && Dirt.Mud>.3);
	const double Mud=Dirt.Mud;
	Dirt.Travel(18.,1.,false,false,false,1.);
	TestTrue(TEXT("Water washes mud off"),Dirt.Mud<Mud*.3);
	Dirt.Travel(10.,0.,false,true,false,0.);
	TestTrue(TEXT("Bunker sand sticks"),Dirt.Sand>.7);
	FGround Sand;
	Sand.Sand=1.;
	FDig Rut;
	FMotion Drive;
	for (int32 I=0;I<75;++I) Rut.Step(.02,Drive,Sand,1.,false,true);
	TestTrue(TEXT("Wheelspin digs in"),Rut.Stuck==1);
	for (int32 I=0;I<35;++I) Rut.Step(.02,Drive,Sand,-1.,false,true);
	TestTrue(TEXT("Rock out in reverse"),Rut.Stuck==0 && Rut.Released>0.);
	Rut={};
	Drive.Speed=3.;
	for (int32 I=0;I<120;++I) Rut.Step(.02,Drive,Sand,1.,false,true);
	TestTrue(TEXT("Momentum carries cart across sand"),Rut.Stuck==0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGCartRideTest,"OpenTeeGolf.Round.CartSuspension",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOTGCartRideTest::RunTest(const FString&)
{
	using namespace otg::cart;
	FRide Ride;
	FContact C;
	FMotion M;
	Ride.Step(C,M,.02,true);
	C.Z[0]=.07;
	C.Measure();
	Ride.Step(C,M,.02,false);
	TestTrue(TEXT("One raised tire, body follows behind"),Ride.Hub[0]==.07 && Ride.Hub[1]==0. && Ride.Z>0. && Ride.Z<C.Mean());
	M.Accel=-6.; M.Lateral=4.;
	for (int32 I=0;I<15;++I) Ride.Step(C,M,.02,false);
	TestTrue(TEXT("Nose dips and weight rolls out"),Ride.Pitch.X<-.03 && Ride.Roll.X>.03 && Ride.BagsX.X>.5);
	M.Stop();
	for (int32 I=0;I<130;++I) Ride.Step(C,M,.02,false);
	TestTrue(TEXT("Settles at rest"),FMath::Abs(Ride.Pitch.X)+FMath::Abs(Ride.Roll.X)+FMath::Abs(Ride.Z-C.Mean())<.001);
	Ride.Step({},M,.02,true);
	TestTrue(TEXT("Reset clears spring travel"),Ride.Z==0. && Ride.Bump==0.);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGCartAudioTest,"OpenTeeGolf.Round.CartAudio",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOTGCartAudioTest::RunTest(const FString&)
{
	using namespace otg::cart;
	FDriveSynth Synth;
	FMotion M;
	FGround G;
	TArray<int16> Samples;
	auto Segment=[&](double Speed,bool Reverse)
	{
		M.Speed=Speed;
		const int32 N=otg::sound::Rate;
		const int32 Start=Samples.AddUninitialized(N);
		Synth.Render(MakeArrayView(Samples.GetData()+Start,N),M,G,Reverse);
		int32 Peak=0;
		for (int32 I=Start+N/2;I<Start+N;++I) Peak=FMath::Max(Peak,FMath::Abs(int32(Samples[I])));
		return Peak;
	};
	TestEqual(TEXT("Silent at rest"),Segment(0.,false),0);
	M.Load=1.;
	TestTrue(TEXT("Motor and tires"),Segment(3.,false)>500);
	G.Hard=1.;
	Segment(8.,false);
	G.Hard=0.; G.Sand=1.; Synth.Squeak=.8f;
	Segment(3.,false);
	M.Load=0.;
	TestEqual(TEXT("Silent after stop"),Segment(0.,false),0);
	TestTrue(TEXT("Reverse buzzer at rest"),Segment(0.,true)>1000);
	Segment(-3.,true);
	TestEqual(TEXT("Reverse releases"),Segment(0.,false),0);
	if (FParse::Param(FCommandLine::Get(),TEXT("CartSoundPreview")))
	{
		TArray<uint8> Wave;
		SerializeWaveFile(Wave,reinterpret_cast<const uint8*>(Samples.GetData()),Samples.Num()*sizeof(int16),1,otg::sound::Rate);
		TestTrue(TEXT("Saved preview"),FFileHelper::SaveArrayToFile(Wave,*(FPaths::ProjectSavedDir()/TEXT("CartDrivePreview.wav"))));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGVehicleMotionTest,"OpenTeeGolf.Round.VehicleMotion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FOTGVehicleMotionTest::RunTest(const FString&)
{
	auto* Mesh=NewObject<UInstancedStaticMeshComponent>();
	Mesh->SetCanEverAffectNavigation(false);
	FOTGVehicleBatch Batch(Mesh);
	const FTransform Start(FVector(500.,100.,0.)), Moved(FVector(545.,100.,0.)), Wrapped(FVector(-2700.,0.,0.));
	Batch.Add(Start);
	Batch.Add(Moved);
	Batch.Set(0,Moved);
	Batch.Set(1,Wrapped,true);
	Batch.Submit();
	FTransform Pose;
	TestTrue(TEXT("Moving vehicle retains last pose"),Mesh->GetInstancePrevTransform(0,Pose,true) && Pose.Equals(Start));
	TestTrue(TEXT("Current pose advances"),Mesh->GetInstanceTransform(0,Pose,true) && Pose.Equals(Moved));
	TestTrue(TEXT("Lane loop has no streak"),Mesh->GetInstancePrevTransform(1,Pose,true) && Pose.Equals(Wrapped));
	Batch.Set(0,Moved);
	Batch.Submit();
	TestTrue(TEXT("Stopping clears motion"),Mesh->GetInstancePrevTransform(0,Pose,true) && Pose.Equals(Moved));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGRoadWheelTest,"OpenTeeGolf.Round.RoadWheels",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FOTGRoadWheelTest::RunTest(const FString&)
{
	FOTGTraffic::FModel Model;
	Model.Front=142.;
	Model.Rear=-140.;
	Model.HalfTrack=79.;
	Model.Radius=33.8;
	for (int32 I=0;I<6;++I)
	{
		auto* Mesh=NewObject<UInstancedStaticMeshComponent>();
		Mesh->SetCanEverAffectNavigation(false);
		Model.Parts.Emplace(Mesh);
	}
	FOTGTraffic::FInstance Car;
	otg::traffic::FLane Lane;
	const double Quarter=Model.Radius*UE_DOUBLE_HALF_PI;
	for (int32 I=0;I<10;++I) Lane.Keys.Emplace(FVector(0.,Quarter*I,0.));
	Model.Pose(Car,Lane,0.);
	Model.Pose(Car,Lane,1.);
	const auto& Wheels=Model.Parts[1];
	for (int32 I=0;I<4;++I)
	{
		const auto& Wheel=Wheels.Current[I];
		const FVector Centre(I%2 ? -79.:79.,Quarter+(I<2 ? 142.:-140.),33.8);
		TestTrue(TEXT("Wheel stays on the axle"),Wheel.GetLocation().Equals(Centre));
		TestTrue(TEXT("Top of both left and right tires rolls forward"),
			Wheel.GetUnitAxis(EAxis::Z).Equals(FVector::RightVector,1.e-5));
		TestTrue(TEXT("Brake does not roll"),Model.Parts[2+I].Current[0].GetRotation().IsIdentity());
	}
	Model.Pose(Car,Lane,1.);
	TestTrue(TEXT("Stopped wheel holds its phase"),Wheels.Previous[0].Equals(Wheels.Current[0]));
	Model.Pose(Car,Lane,0.);
	TestTrue(TEXT("Loop resets wheel motion history"),Wheels.Previous[0].Equals(Wheels.Current[0]));
	TestTrue(TEXT("Teleport adds no spin"),FMath::IsNearlyEqual(Car.Roll[0],UE_DOUBLE_HALF_PI,1.e-5));

	for (int32 I=0;I<Lane.Keys.Num();++I)
	{
		const double A=.05*I;
		Lane.Keys[I]=FTransform(FQuat(FVector::UpVector,A),FVector(2000.*(FMath::Cos(A)-1.),2000.*FMath::Sin(A),0.));
	}
	FOTGTraffic::FInstance Turning;
	Model.Pose(Turning,Lane,3.);
	Model.Pose(Turning,Lane,4.);
	TestTrue(TEXT("Outside wheels cover more ground"),Turning.Roll[0]>Turning.Roll[1]);
	const auto& Body=Model.Parts[0].Current[1];
	TestTrue(TEXT("Steer front wheels only"),!Model.Parts[2].Current[1].RotationEquals(Body) &&
		Model.Parts[4].Current[1].RotationEquals(Body));
	TestTrue(TEXT("Each car retains four wheels"),Wheels.Current.Num()==8 && Wheels.Current[0].Equals(Wheels.Previous[0]));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGCartDamageTest,"OpenTeeGolf.Round.CartDamage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FOTGCartDamageTest::RunTest(const FString&)
{
	using namespace otg::cart;
	constexpr auto Real=EMode::Realistic;
	const FVector2D Corner(1.15,-.55);
	FCondition Cart, Slow;
	TestEqual(TEXT("No wear when disabled in settings"),Cart.Impact(EMode::Off,8.,Corner),0);
	TestTrue(TEXT("Speed sets damage"),Cart.Impact(Real,7.2,Corner)>Slow.Impact(Real,2.,Corner));
	TestTrue(TEXT("Nose and driver's side take the hit"),Cart.Front>0 && Cart.Left>0 && Cart.Rear==0 && Cart.Right==0);
	TestTrue(TEXT("Steering pulls left"),Cart.Steering(Real,0)<0);
	Cart.Impact(Real,6.,Corner);
	TestTrue(TEXT("Corner hits flatten the affected tire"),Cart.Flat(0) && !Cart.Flat(1) && !Cart.Flat(2));
	TestTrue(TEXT("Loss of power"),Cart.Power(Real,1.)<1.);
	Cart.Impact(Real,6.,Corner);
	TestTrue(TEXT("Intermittent power"),Cart.Power(Real,.1)==0 && Cart.Power(Real,1.)>0);
	Cart.Impact(Real,3.6,Corner);
	TestTrue(TEXT("Limp mode"),Cart.Health<20 && Cart.Power(Real,1.)<.5);
	for (int32 I=0; I<8; ++I) Cart.Impact(Real,-3.,{-1.15,.5});
	TestTrue(TEXT("Disabled in both gears"),Cart.Disabled(Real) && Cart.Health==0 && Cart.Power(Real,1.)==0);
	FCondition Cosmetic;
	for (int32 I=0; I<6; ++I) Cosmetic.Impact(EMode::Cosmetic,8.,Corner);
	TestTrue(TEXT("Cosmetic damage never affects handling"),Cosmetic.Health==0 && !Cosmetic.Disabled(EMode::Cosmetic) &&
		Cosmetic.Steering(EMode::Cosmetic,1.)==0 && Cosmetic.Power(EMode::Cosmetic,.1)==1.);
	FMotion Drive;
	Drive.Speed=7.;
	FCondition Bumper;
	auto Wall=[&](const FMotion& At){
		if (At.P.X<.5) return true;
		Bumper.Impact(Real,At.Speed,{1.15,0.});
		return false;
	};
	Drive.Step(.1,1.,0.,false,7.2,Wall);
	const int32 After=Bumper.Health;
	for (int32 I=0; I<60; ++I) Drive.Step(.1,1.,0.,false,7.2,Wall);
	TestTrue(TEXT("Holding throttle into a wall does not farm hits"),After<100 && Bumper.Health==After);
	Drive.Step(.2,-1.,0.,false,7.2,Wall);
	TestTrue(TEXT("Back away from crash"),Drive.Speed<0.);
	otg::traffic::FFlow Traffic;
	Traffic.Wrecks.Add({{12,4},{1,0},0});
	TestTrue(TEXT("Replacement avoids the wreck"),Traffic.Blocked({{13,4},{1,0},0}) && !Traffic.Blocked({{18,4},{1,0},0}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOTGTireTest,"OpenTeeGolf.Round.TireTracks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FOTGTireTest::RunTest(const FString&)
{
	using S=otg::Surface;
	auto Mark=[](S Sfc,double Speed,double Steer,double Wet=0.,bool Brake=false){
		return FOTGCartTracks::Pressure(Sfc,Speed,Steer,Wet,Brake);
	};
	const float Normal=Mark(S::Fairway,7.,0.);
	TestTrue(TEXT("Turf compresses and sand takes a stronger track"),Normal>0 && Mark(S::Sand,1.,0.)>Normal);
	TestTrue(TEXT("Fast bend scuffs more than a slow one"),Mark(S::Rough,7.,.30)>Mark(S::Rough,2.,.5));
	TestTrue(TEXT("Wet turf and hard braking leave stronger tracks"),Mark(S::Tee,6.,.2,1.)>Mark(S::Tee,6.,.2) &&
		Mark(S::Green,7.,0.,0.,true)>Normal);
	TestTrue(TEXT("No marks on paths, water or outside the course"),Mark(S::Path,7.,.45)==0 && Mark(S::Water,5.,0.)==0 && Mark(S::Oob,7.,0.)==0);
	return true;
}
#endif
