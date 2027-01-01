#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Round/OTGCartMotion.h"
#include "Round/OTGCartDamage.h"
#include "Round/OTGCartTracks.h"
#include "World/OTGTrafficFlow.h"
#include "World/OTGVehicleBatch.h"
#include "World/OTGRoadRoutes.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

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
	for (int32 I=0; I<5; ++I) M.Step(.2,1.,0.,true,7.2,Free);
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
