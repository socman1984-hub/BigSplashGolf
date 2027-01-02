// Exploration is a camera and a separate vehicle. The round keeps its ball,
// lie, heading, turn and undo history throughout.
#include "Round/OTGRound.h"
#include "Round/OTGCartRide.h"
#include "Round/OTGCartEquipment.h"
#include "Round/OTGCartCockpit.h"
#include "Round/SOTGCartNav.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SOverlay.h"
#include "Round/OTGCartDamage.h"
#include "Misc/ConfigCacheIni.h"
#include "Materials/MaterialInterface.h"
#include "Round/OTGCartTracks.h"
#include "World/OTGRuntimeCourse.h"
#include "World/OTGTraffic.h"
#include "EngineUtils.h"
#include "App/OTGKeys.h"
#include "App/OTGAddOns.h"
#include "Course/OTGCourseData.h"
#include "UI/Hud/SOTGHud.h"
#include "UI/OTGUnits.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Text/STextBlock.h"

namespace otg::cart
{
	EMode DamageMode()
	{
		int32 Mode=int32(EMode::Realistic);
		if (GConfig) GConfig->GetInt(TEXT("OpenTeeGolf"),TEXT("CartDamageMode"),Mode,GGameUserSettingsIni);
		return EMode(FMath::Clamp(Mode,0,2));
	}

	void SetDamageMode(EMode Mode)
	{
		if (!GConfig) return;
		GConfig->SetInt(TEXT("OpenTeeGolf"),TEXT("CartDamageMode"),int32(Mode),GGameUserSettingsIni);
		GConfig->Flush(false,GGameUserSettingsIni);
	}
}

struct FOTGCartDrive
{
	using FMotion = otg::cart::FMotion;
	using V2 = FVector2D;
	AOTGRound& R;
	FMotion M, Home;
	otg::cart::FRide Ride;
	otg::cart::FEquipment Equip;
	otg::cart::FHardware Hardware;
	otg::cart::FCockpit Cab;
	TSharedPtr<STextBlock> EquipmentHelp;
#if !UE_BUILD_SHIPPING
	bool InspectPedals=false;
#endif
	TSharedPtr<SOTGCartNav> Nav;
	TSharedPtr<SBox> NavPanel,MirrorPanel;
	TSharedPtr<STextBlock> NavTitle,NavInfo,PowerLabel,Controls,ChargeHint;
	TSharedPtr<SProgressBar> Meter;
	bool Braking=false;
	double NoticeUntil=0., HornDue=0., ExitStarted=0.;
	FString Notice;
	TOptional<V2> Nearest() const
	{
		TOptional<V2> Pick;
		for (const auto& P : R.Fleet->Stations)
			if (!Pick || (P-M.P).SizeSquared()<(*Pick-M.P).SizeSquared()) Pick=P;
		return Pick;
	}
	bool NearCharger() const
	{
		const auto Point=Nearest();
		return Point && (*Point-M.P).Size()<=5.;
	}
	void Stations()
	{
		if (R.Fleet->Stations.IsEmpty())
		{
			for (int32 Index : {0,9})
			{
				if (!R.Data->Holes.IsValidIndex(Index)) continue;
				const auto& Hole=R.Data->Holes[Index];
				const auto T=R.TeeOf(Hole,R.TeeName);
				const V2 Tee(T.x,-T.z);
				const auto Aim=Hole.Aims.Num() ? Hole.Aims[0] : Hole.GreenCenter;
				const V2 U=(V2(Aim.X,-Aim.Z)-Tee).GetSafeNormal(), V(-U.Y,U.X);
				// Try either side of the tee, then further out if the first
				// positions are on a path, steep bank or in the trees.
				for (double Offset : {6.6,-6.6,9.,-9.,12.,-12.,16.,-16.})
				{
					FMotion Test;
					Test.P=Tee+U*2.7+V*Offset;
					const auto S=R.Course.SurfaceAt(Test.P.X,-Test.P.Y);
					if (S==otg::Surface::Path || S==otg::Surface::Sand || S==otg::Surface::Green ||
						S==otg::Surface::Tee || (Test.P-M.P).Size()<2. || !Fits(Test)) continue;
					R.Fleet->Stations.Add(Test.P);
					break;
				}
			}
			Strike.Reset(); Shore.Reset(); Vehicle=false;
		}
		for (auto P : R.Fleet->Stations)
			Hardware.AddPost(R,R.Data->CourseToWorld({P.X,Height(P),-P.Y}));
	}
	void Notify(const FString& Text) { Notice=Text; NoticeUntil=Clock+2.2; }
	void EquipmentCommand(const FString& Op)
	{
		if (Op==TEXT("gps")) { Equip.GPS=!Equip.GPS; return; }
		if (Op==TEXT("mirror")) { Equip.Mirror=!Equip.Mirror; return; }
		if (M.Tipped || Disabled()) return;
		if (Op==TEXT("wipers"))
		{
			Cab.Screen.Cycle();
			Notify(FString::Printf(TEXT("Wipers  •  %s"),Cab.Screen.Label()));
			return;
		}
		if (Op==TEXT("park")) { Equip.Park(); return; }
		if (Op==TEXT("charge"))
		{
			if (!Equip.Plug(NearCharger(),M.Velocity().Size()))
				Notify(!NearCharger() ? TEXT("Park within 5 m of a charger") : M.Velocity().Size()>.12 ? TEXT("Stop to connect") : TEXT("Battery full"));
			return;
		}
		if (Equip.Battery<=0.) return;
		if (Op==TEXT("lights")) Equip.Lights=!Equip.Lights;
		if (Op==TEXT("signal-left")) Equip.Indicate(-1);
		if (Op==TEXT("signal-right")) Equip.Indicate(1);
		if (Op==TEXT("horn") && Clock>=HornDue)
		{
			HornDue=Clock+.37;
			R.Sounds.CartHorn(R.Data->CourseToWorld({M.P.X,Height(M.P)+.65,-M.P.Y}));
		}
	}
	void Instruments(bool Metric,bool Running)
	{
		const V2 Ball(R.Ball.x,-R.Ball.z);
		const auto Pin=R.Pin();
		const V2 Flag(Pin.x,-Pin.z);
		const auto Charger=Nearest();
		const TCHAR* Unit=Metric ? TEXT("m") : TEXT("yd");
		const double Scale=Metric ? 1. : 1.093613;
		MirrorPanel->SetVisibility(Equip.Mirror && Running ? EVisibility::Visible : EVisibility::Collapsed);
		NavPanel->SetVisibility(Equip.GPS ? EVisibility::Visible : EVisibility::Collapsed);
		if (Equip.GPS)
		{
			Nav->Refresh(M.P,M.Forward(),Flag,Ball,Charger,[&](V2 P){return R.Course.SurfaceAt(P.X,-P.Y);});
			NavTitle->SetText(FText::FromString(FString::Printf(TEXT("HOLE %02d     PAR %d                   N ↑"),R.Hole().Number,R.Hole().Par)));
			const FString Post=Charger ? FString::Printf(TEXT("Charge  %.0f %s"),(*Charger-M.P).Size()*Scale,Unit) : TEXT("");
			NavInfo->SetText(FText::FromString(FString::Printf(TEXT("Pin  %.0f %s      %s"),(Flag-M.P).Size()*Scale,Unit,*Post)));
		}
		const FLinearColor Mint(.26f,1.f,.58f), Amber(1.f,.62f,.16f);
		Meter->SetPercent(float(Equip.Battery));
		Meter->SetFillColorAndOpacity(Equip.Battery<=.15 ? Amber : Mint);
		PowerLabel->SetText(FText::FromString(FString::Printf(TEXT("Battery  %.1f%%"),Equip.Battery*100.)));
		PowerLabel->SetColorAndOpacity(Equip.Battery<=.15 ? Amber : Mint);
		const FString Direction=Equip.Signal==0 ? TEXT("") : Equip.Signal<0 ? TEXT("◀ LEFT    ") : TEXT("RIGHT ▶    ");
		Controls->SetColorAndOpacity(Equip.Flash() ? Amber : Mint);
		Controls->SetText(FText::FromString(Direction+(Equip.Lights ? TEXT("LIGHTS    ") : TEXT(""))+(Equip.Parking ? TEXT("PARK") : TEXT(""))));
		FString Status;
		if (Running)
		{
			if (Clock<NoticeUntil) Status=Notice;
			else if (Equip.Charging) Status=TEXT("Charging  •  C  Disconnect     P  Drive");
			else if (Equip.Battery<=0.) Status=NearCharger() ? TEXT("Battery empty  •  C  Charge") : TEXT("Battery empty  •  R  Tow to charger");
			else if (Equip.Parking) Status=NearCharger() ? TEXT("P  Release brake     C  Charge") : TEXT("P  Release parking brake");
			else if (NearCharger() && Equip.Battery<.9995 && FMath::Abs(M.Speed)<.12) Status=TEXT("Charging station nearby  •  C  Connect");
			else if (Equip.Battery<=.15) Status=TEXT("Low battery  •  G  Charger map");
		}
		ChargeHint->SetText(FText::FromString(Status));
		ChargeHint->SetVisibility(Status.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible);
	}

	double NextClink=0.;
	otg::cart::FDig Dig;
	otg::cart::FSpray Spray;
	TOptional<V2> Shore;
	double Flood=0., FloodDirection=0., NextSplash=0., LastShore=-1.;
	int32 PuddleWheels=0;
	void EnterWater(const FMotion& At)
	{
		if (!Shore || FMath::Abs(At.Speed)<.65 || Clock-LastShore<.7) return;
		LastShore=Clock;
		const double Dir=FMath::Sign(At.Speed);
		const auto U=At.Forward();
		const auto Q=Shore.GetValue()+U*(Dir*.45);
		const FVector Hit=R.Data->CourseToWorld({Q.X,Height(M.P),-Q.Y});
		R.WaterFx.AddRipple(Hit,FVector(At.Velocity(),-2.));
		// A slow approach stops at the lip. Require sustained open water
		// beyond the front axle so a shallow ditch can't retire the cart.
		if (Mode!=EMode::Realistic || FMath::Abs(At.Speed)<3.) return;
		for (double Distance : {1.45,2.15})
		{
			const V2 Ahead=M.P+U*(Dir*Distance);
			if (R.Course.SurfaceAt(Ahead.X,-Ahead.Y)!=otg::Surface::Water) return;
		}
		FloodDirection=Dir;
		Damage.Health=0;
		Seat=false;
		Shock=.65;
		UE_LOG(LogTemp,Display,TEXT("Cart flooded at %.2f m/s"),At.Speed);
	}

	void TerrainFx(double Dt,const FMotion& Before,const otg::cart::FContact& ContactNow,double Gas)
	{
		using S=otg::Surface;
		using K=otg::cart::FSpray::EKind;
		const double Distance=(M.P-Before.P).Size();
		const auto U=M.Forward(), V=otg::traffic::Side(U);
		const double Wet=ContactNow.Ground.Wet;
		PuddleWheels=0;
		const bool Spinning=Dig.Stuck && FMath::Abs(Gas)>.1;
		for (int32 I=0;I<4 && !M.Tipped && (Distance>.0001 || Spinning);++I)
		{
			const int32 Side=I%2 ? 1 : -1;
			const V2 P=M.P+U*(I<2 ? .82 : -.84)+V*(Side*.5);
			const auto Lie=R.Course.SurfaceAt(P.X,-P.Y);
			const bool Bunker=Lie==S::Sand, Rough=Lie==S::Rough || Lie==S::DeepRough || Lie==S::Native;
			const bool Turf=Rough || Lie==S::Fairway || Lie==S::Tee || Lie==S::Green || Lie==S::Fringe || Lie==S::FirstCut;
			// Standing water on saturated ground collects in local hollows.
			double Film=0.;
			if (Wet>.47 && !Bunker)
			{
				const double Z=ContactNow.Z[I];
				const double Rim=(Height(P+U)+Height(P-U)+Height(P+V)+Height(P-V))*.25;
				if (FMath::IsFinite(Rim))
					Film=FMath::SmoothStep(.47,1.,Wet)*FMath::SmoothStep(-.003,.025,Rim-Z);
			}
			const double Speed=Spinning && I>=2 ? Gas*4. : M.Speed;
			auto& Dirt=Damage.TiresCoat[I];
			Dirt.Travel(Distance+(Spinning && I>=2 ? Dt*1.5 : 0.),Wet,Turf,Bunker,Rough,Film);
			const FVector At=R.Data->CourseToWorld({P.X,ContactNow.Z[I]+.02,-P.Y});
			if (Bunker) Spray.Emit(At,FVector(U,0.),Side,K::Sand,Speed*(I<2 ? .45 : 1.25),Dt);
			if (Turf && I>=2)
			{
				Spray.Emit(At,FVector(U,0.),Side,K::Grass,Speed*(Rough ? 1. : .23),Dt);
				Spray.Emit(At,FVector(U,0.),Side,K::Mud,Speed*Wet,Dt);
			}
			if (Film>.08)
			{
				++PuddleWheels;
				Spray.Emit(At,FVector(U,0.),Side,K::Water,Speed*Film,Dt);
				if (Clock>=NextSplash && Film*FMath::Abs(Speed)>2.)
				{
					R.Sounds.Splash(At,FMath::Abs(Speed)*.5);
					NextSplash=Clock+.48;
				}
			}
		}
		Spray.Update(R,R.Camera.Cam->GetActorLocation(),Dt);
	}

	otg::cart::FContact Contact() const
	{
		using S=otg::Surface;
		otg::cart::FContact C;
		const V2 U=M.Forward(), V(-U.Y,U.X);
		C.Ground.Wet=FMath::Clamp(double(R.RainFx.Wet),0.,1.);
		for (int32 I=0;I<4;++I)
		{
			const V2 P=M.P+U*(I<2 ? .82 : -.84)+V*(I%2 ? .5 : -.5);
			C.Z[I]=Height(P);
			if (!FMath::IsFinite(C.Z[I])) C.Z[I]=Height(M.P);
			switch (R.Course.SurfaceAt(P.X,-P.Y))
			{
			case S::Path: C.Ground.Hard+=.25; C.Texture[I]=.002; break;
			case S::Sand: C.Ground.Sand+=.25; C.Texture[I]=.018; break;
			case S::Rough: case S::Native: case S::DeepRough: case S::Oob:
				C.Ground.Rough+=.25; C.Texture[I]=.026; break;
			default: C.Texture[I]=.009; break;
			}
		}
		C.Measure();
		return C;
	}
	bool Seat = false, Pad = false;
	double ViewYaw = 0, Orbit = 0, Blocked = 0;
	FString Input;
	TArray<FOTGVehicleBatch> Parts;
	bool Teleport=true;
	TSharedPtr<SWidget> Panel;
	TSharedPtr<STextBlock> SpeedLabel, DistanceLabel;
	EVisibility HudWas = EVisibility::Visible;
	TWeakObjectPtr<AOTGRuntimeCourse> CourseActor;
	double WheelDistance[4]={};
	using EMode=otg::cart::EMode;
	const EMode Mode=otg::cart::DamageMode();
	otg::cart::FCondition Damage;
	TSharedPtr<STextBlock> ConditionLabel,HelpLabel;
	TOptional<V2> Strike;
	double Shock=0., Clock=1., NextRattle=0., Delivery=0.;
	bool Vehicle=false, Stalled=false;
	bool Disabled() const { return Damage.Disabled(Mode); }

	void Crash(double Speed,V2 Local)
	{
		if (FMath::Abs(Speed)<.85 || Disabled()) return;
		const int32 Loss=Damage.Impact(Mode,Speed,Local);
		Shock=FMath::Min(1.,FMath::Abs(Speed)/7.);
		const auto Pos=R.Data->CourseToWorld({M.P.X,Height(M.P)+.5,-M.P.Y});
		R.Sounds.CartNoise(Pos,Speed);
		UE_LOG(LogTemp,Display,TEXT("Cart impact %.1f m/s, local %s, lost %d, condition %d"),Speed,*Local.ToString(),Loss,Damage.Health);
	}

	void Wear(UInstancedStaticMeshComponent& Body)
	{
		// Same channels on the paint, glass and badge keep the pieces joined.
		const bool Hide=Mode==EMode::Off;
		const double Loose=Disabled() ? 0. : FMath::Max(0.,Damage.Wear()-.59)*FMath::Sin(Clock*43.)*FMath::Abs(M.Speed)*.58;
		otg::cart::FSoil Film;
		for (const auto& C : Damage.TiresCoat)
		{
			Film.Mud+=C.Mud*.25f;
			Film.Grass+=C.Grass*.25f;
			Film.Sand+=C.Sand*.25f;
		}
		Body.SetCustomData(0,{.009f,.126f,.078f,.37f,.08f,Hide ? 0.f : float(Damage.Front),
			Hide ? 0.f : float(Damage.Rear),Hide ? 0.f : float(Damage.Left),Hide ? 0.f : float(Damage.Right),
			Hide ? 0.f : float(Damage.Wear()),Hide ? 0.f : float(Loose),
			float(Ride.BagsX.X),float(Ride.BagsY.X),float((Ride.Corners[2].V-Ride.Corners[0].V)*1.2),
			Film.Mud,Film.Grass,Film.Sand,0.f,Equip.Lights ? 14.f : 0.f,
			Braking ? 12.f : Equip.Lights ? 1.5f : 0.f,float(Equip.Flash()),1.f},false);
	}
	explicit FOTGCartDrive(AOTGRound& In) : R(In)
	{
		for (TActorIterator<AOTGRuntimeCourse> It(In.GetWorld()); It; ++It) { CourseActor=*It; break; }
	}
	FOTGTraffic* Traffic() const { return CourseActor.IsValid() ? CourseActor->Traffic.Get() : nullptr; }
	otg::traffic::FBody Footprint(const FMotion& At) const
	{
		const auto Pos=R.Data->CourseToWorld({At.P.X,Height(At.P),-At.P.Y})*.01;
		otg::traffic::FBody Body{V2(Pos),At.Forward(),Pos.Z};
		if (At.Tipped)
		{
			// Resting on the side, the canopy extends outward from the tires.
			Body.P-=otg::traffic::Side(Body.Axis)*(At.Tipped*1.51*At.TipFraction());
			Body.HalfWidth=.66+.34*At.TipFraction();
		}
		else if (FloodDirection) Body.P+=Body.Axis*(FloodDirection*.92*FMath::SmoothStep(0.,1.,Flood));
		return Body;
	}
	void Publish(bool On)
	{
		if (auto* Flow=Traffic())
		{
			if (On) Flow->Cart=Footprint(M);
			else Flow->Cart.Reset();
			Flow->CartVelocity=On ? M.Velocity() : V2::ZeroVector;
		}
	}
	void Tracks(const FMotion& Before, bool Brake)
	{
		const double Step=(M.P-Before.P).Size();
		if (Step<.001 || !FOTGCartTracks::Enabled()) return;
		if (!R.CartTracks) R.CartTracks=MakeShared<FOTGCartTracks>();
		for (int32 WheelIndex=0; WheelIndex<4; ++WheelIndex)
		{
			if (M.Tipped && (M.RollTime>=FMotion::Landing || (WheelIndex%2 ? 1 : -1)==M.Tipped)) continue;
			const double X=WheelIndex<2 ? .82 : -.84, Y=WheelIndex%2 ? .5 : -.5;
			auto Wheel=[&](const FMotion& At){ return At.P+At.Forward()*X+otg::traffic::Side(At.Forward())*Y; };
			const auto Start=Wheel(Before), End=Wheel(M);
			const double Travel=(End-Start).Size();
			const int32 N=FMath::Max(1,FMath::CeilToInt(Travel/.16));
			auto World=[&](V2 P) { return R.Data->CourseToWorld({P.X,Height(P),-P.Y}); };
			for (int32 I=0; I<N; ++I)
			{
				const auto A=FMath::Lerp(Start,End,double(I)/N), B=FMath::Lerp(Start,End,double(I+1)/N);
				const V2 P=(A+B)*.5;
				const auto Lie=R.Course.SurfaceAt(P.X,-P.Y);
				const float Strength=FOTGCartTracks::Pressure(Lie,FMath::Max(FMath::Abs(Before.Speed),FMath::Abs(M.Speed)),M.Steer,R.RainFx.Wet,Brake);
				if (Strength>0) R.CartTracks->Mark(World(A),World(B),WheelDistance[WheelIndex]+Travel*I/N,
					FMath::Max(Strength,float(.69*M.Slip)),Lie==otg::Surface::Sand);
			}
			WheelDistance[WheelIndex]+=Travel;
		}
	}

	double Height(V2 P) const { return R.Course.HeightAt(P.X, -P.Y); }
	bool Fits(const FMotion& At)
	{
		const V2 U = At.Forward(), V(-U.Y, U.X);
		const double H = Height(At.P);
		Vehicle=false;
		Strike.Reset();
		Shore.Reset();
		if (!FMath::IsFinite(H)) return false;
		for (const auto& Post : R.Fleet->Stations)
		{
			const auto D=Post-At.P;
			if (FMath::Abs(D|U)<1.36 && FMath::Abs(D|V)<.83)
			{
				Strike=V2(D|U,D|V);
				return false;
			}
		}
		if (auto* Flow=Traffic())
		{
			const auto Body=Footprint(At);
			otg::traffic::FBody Other;
			auto Contact=[&](const auto& Site){ return Body.Touches(Site,.18); };
			// Stop short of people. Vehicle impacts still use the cart's damage model.
			if (Flow->Pedestrians.ContainsByPredicate(Contact)) return false;
			const auto* Occupant=Flow->OnCourse.FindByPredicate(Contact);
			if (Occupant || Flow->Blocked(Body,INDEX_NONE,&Other))
			{
				if (Occupant) Other=*Occupant;
				Vehicle=true;
				// Closest point on the other vehicle, projected into our frame.
				const auto D=Body.P-Other.P, N=otg::traffic::Side(Other.Axis);
				const auto Offset=Other.Axis*FMath::Clamp(D|Other.Axis,-Other.HalfLength,Other.HalfLength)
					+N*FMath::Clamp(D|N,-Other.HalfWidth,Other.HalfWidth)-D;
				Strike=V2(Offset|U,Offset|V);
				return false;
			}
		}
		for (double Side : {-.55, 0., .55})
		{
			const V2 A = At.P + V * Side;
			for (double Along : {-1., 0., 1.})
			{
				const V2 Q = A + U * Along;
				const auto Lie = R.Course.SurfaceAt(Q.X, -Q.Y);
				if (Lie==otg::Surface::Water) { Shore=Q; return false; }
				if (Lie == otg::Surface::None ||
					!(FMath::Abs(Height(Q) - H) < .44)) return false;
			}
		}
		// Cross the full body width at the bumper, axles and centre. Include
		// the sides so a trunk cannot slip in while steering in reverse.
		auto Hit = [&](V2 A, V2 B) {
			otg::Hit Contact;
			if (!R.Collider.Cast({A.X,H+.51,-A.Y}, {B.X,H+.51,-B.Y}, true, Contact)) return false;
			const auto D=V2(Contact.point.x,-Contact.point.z)-At.P;
			Strike=V2(D|U,D|V);
			return true;
		};
		for (double Along : {-1.15, -.72, 0., .72, 1.15})
		{
			const V2 A = At.P + U * Along;
			if (Hit(A - V * .63, A + V * .63)) return false;
		}
		for (double Side : {-.63, .63})
		{
			const V2 A = At.P + V * Side;
			if (Hit(A - U * 1.15, A + U * 1.15)) return false;
		}
		return true;
	}

	void CoatTire(UInstancedStaticMeshComponent& Wheels,int32 I)
	{
		const auto& Dirt=Damage.TiresCoat[I];
		Wheels.SetCustomData(I,{.009f,.126f,.078f,.37f,.08f,0.f,0.f,0.f,0.f,0.f,0.f,0.f,0.f,0.f,
			Dirt.Mud,Dirt.Grass,Dirt.Sand,1.f},false);
	}

	bool Spawn()
	{
		M.Yaw = R.Heading - UE_HALF_PI;
		const V2 U = M.Forward(), V(-U.Y,U.X), Ball(R.Ball.x,-R.Ball.z);
		bool Found = false;
		for (double Radius : {3.6, 6., 10., 16., 25., 40.})
		{
			for (int32 I=0; I<16; ++I)
			{
				const double A = I * UE_PI / 8.;
				M.P = Ball + (V * FMath::Cos(A) + U * FMath::Sin(A)) * Radius;
				if (Fits(M)) { Found = true; break; }
			}
			if (Found) break;
		}
		if (!Found) return false;
		Pad = otg::addons::On(TEXT("gamepad"));
		Home = M;
		ViewYaw = M.Yaw;

		for (const TCHAR* S : {TEXT("Body"), TEXT("Wheel"), TEXT("HubFL"), TEXT("HubFR"), TEXT("HubRL"), TEXT("HubRR")})
		{
			const FString Name = FString(TEXT("SM_BS_GolfCart")) + S;
			UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/BigSplashCars/Drive/%s.%s"), *Name, *Name));
			if (!Mesh) { for (auto& Part : Parts) Part.Mesh->DestroyComponent(); return false; }
			auto* C = NewObject<UInstancedStaticMeshComponent>(&R);
			C->SetMobility(EComponentMobility::Movable);
			C->SetStaticMesh(Mesh);
			C->SetReceivesDecals(false);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCanEverAffectNavigation(false);
			C->NumCustomDataFloats = Parts.IsEmpty() ? 22 : Parts.Num()==1 ? 18 : 5;
			if (Parts.Num()<2)
			{
				for (int32 Slot=0; Slot<Mesh->GetStaticMaterials().Num(); ++Slot)
				{
					const auto* Original=Mesh->GetMaterial(Slot);
					if (!Original) continue;
					const FString NameOfMat=Original->GetName().Replace(TEXT("M_BS_"),TEXT("M_BS_Damaged"));
					const FString Path=TEXT("/Game/BigSplashCars/Materials/")+NameOfMat+TEXT(".")+NameOfMat;
					if (auto* Mat=LoadObject<UMaterialInterface>(nullptr,*Path)) C->SetMaterial(Slot,Mat);
				}
				C->SetBoundsScale(1.15f);
			}
			FOTGVehicleBatch Batch(C);
			for (int32 I=0; I<(Parts.Num()==1 ? 4 : 1); ++I)
			{
				Batch.Add(FTransform::Identity);
				if (Parts.IsEmpty()) Wear(*C);
				else if (Parts.Num()==1) CoatTire(*C,I);
				else C->SetCustomData(I,{.009f,.126f,.078f,.37f,.08f},false);
			}
			C->RegisterComponent();
			Parts.Add(MoveTemp(Batch));
		}
		return true;
	}

	void Dashboard()
	{
		const FString Keys = otg::keys::Names(TEXT("cart"));
		const FString Help = FString::Printf(TEXT("W / S  Drive & reverse      A / D  Steer      Space  Brake      RMB  Look      V  View      R  Reset      %sEsc  Return"),
			Keys.IsEmpty() ? TEXT("") : *(Keys + TEXT(" / ")));
		Panel = SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(20,0,20,26).Visibility(EVisibility::HitTestInvisible)
		[
			SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(.006f,.023f,.022f,.91f)).Padding(FMargin(24,12))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,8,0)
						[SNew(SBox).WidthOverride(76).HeightOverride(9)[SAssignNew(Meter,SProgressBar).Percent(1.f)]]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,22,0)[SAssignNew(PowerLabel,STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",13))]
						+ SHorizontalBox::Slot().AutoWidth()[SAssignNew(SpeedLabel,STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",17)).ColorAndOpacity(FLinearColor(.47f,1.f,.69f))]
						+ SHorizontalBox::Slot().AutoWidth().Padding(24,0,0,0)[SAssignNew(DistanceLabel,STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",17)).ColorAndOpacity(FLinearColor::White)]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16,0,0,0)[SAssignNew(Controls,STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",13))]
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SAssignNew(ChargeHint,STextBlock).ColorAndOpacity(FLinearColor(1.f,.81f,.46f)).Font(FCoreStyle::GetDefaultFontStyle("Bold",14))]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SAssignNew(ConditionLabel,STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",15)).Visibility(EVisibility::Collapsed)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0,6,0,0)[SAssignNew(HelpLabel,STextBlock).Text(FText::FromString(Help)).Font(FCoreStyle::GetDefaultFontStyle("Regular",13)).ColorAndOpacity(FLinearColor(.78f,.84f,.82f))]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,4,0,0)
					[SAssignNew(EquipmentHelp,STextBlock).Text(FText::FromString(TEXT("L  Lights      Z / X  Signals      H  Horn      P  Park      C  Charge      M  Mirror      G  GPS      B  Wipers"))).Font(FCoreStyle::GetDefaultFontStyle("Regular",12)).ColorAndOpacity(FLinearColor(.56f,.74f,.68f))]
				]
			]
		];
		TSharedPtr<SWidget> BasePanel=Panel;
		const auto* White=FCoreStyle::Get().GetBrush("WhiteBrush");
		const FLinearColor Dark(.006f,.023f,.022f,.94f), Mint(.47f,1.f,.69f);
		Panel=SNew(SOverlay).Visibility(EVisibility::HitTestInvisible)
			+ SOverlay::Slot()[BasePanel.ToSharedRef()]
			+ SOverlay::Slot().VAlign(VAlign_Top).HAlign(HAlign_Right).Padding(18)
			[
				SAssignNew(NavPanel,SBox)
				[
					SNew(SBorder).BorderImage(White).BorderBackgroundColor(Dark).Padding(7)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(5,2,5,7)
						[SAssignNew(NavTitle,STextBlock).ColorAndOpacity(Mint).Font(FCoreStyle::GetDefaultFontStyle("Bold",12))]
						+ SVerticalBox::Slot().AutoHeight()[SAssignNew(Nav,SOTGCartNav)]
						+ SVerticalBox::Slot().AutoHeight().Padding(5,7,5,2)
						[SAssignNew(NavInfo,STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",12))]
					]
				]
			]
			+ SOverlay::Slot().VAlign(VAlign_Top).HAlign(HAlign_Center).Padding(0,17)
			[
				SAssignNew(MirrorPanel,SBox).Visibility(EVisibility::Collapsed).WidthOverride(396).HeightOverride(120)
				[SNew(SBorder).BorderImage(White).BorderBackgroundColor(Dark).Padding(6)[SNew(SImage).Image(&Hardware.MirrorBrush)]]
			];
		GEngine->GameViewport->AddViewportWidgetContent(Panel.ToSharedRef(), 12);
	}

	void Tick(float Dt, APlayerController& PC)
	{
		auto Down = [&](FKey A, FKey B) { return int32(PC.IsInputKeyDown(A) || PC.IsInputKeyDown(B)); };
		double Gas = Down(EKeys::W,EKeys::Up) - Down(EKeys::S,EKeys::Down);
		double Turn = Down(EKeys::D,EKeys::Right) - Down(EKeys::A,EKeys::Left);
		bool Brake = PC.IsInputKeyDown(EKeys::SpaceBar);
		if (Pad)
		{
			auto Axis = [&](FKey K) { const double V = PC.GetInputAnalogKeyState(K); return FMath::Abs(V) > .16 ? V : 0.; };
			if (!Turn) Turn = Axis(EKeys::Gamepad_LeftX);
			if (!Gas) Gas = Axis(EKeys::Gamepad_LeftY);
			Brake |= PC.IsInputKeyDown(EKeys::Gamepad_FaceButton_Bottom);
		}
		if (Input == TEXT("forward") || Input == TEXT("left") || Input == TEXT("right")) Gas = 1;
		if (Input == TEXT("reverse")) Gas = -1;
		if (Input == TEXT("left")) Turn = -1;
		if (Input == TEXT("right")) Turn = 1;
		Brake |= Input == TEXT("brake");
		const bool FootBrake=Brake || Cab.Leaving;
		Brake |= Equip.Parking;
		if (Cab.Leaving)
		{
			Brake=true;
			Gas=Turn=0.;
			if (M.Velocity().Size()<.25) Cab.Board=FMath::Max(0.,Cab.Board-Dt/.83);
		}
		else if (Gas!=0. || Turn!=0. || Brake || M.Tipped || Disabled()) Cab.Board=1.;
		else Cab.Board=FMath::Min(1.,Cab.Board+Dt/1.06);
		Blocked = FMath::Max(0., Blocked-Dt);
		Clock+=Dt;
		Delivery=FMath::Max(0.,Delivery-Dt);
		Shock*=FMath::Exp(-8.*Dt);
		const double Power=Equip.Battery>0. ? Damage.Power(Mode,Clock) : 0.;
		Turn=FMath::Clamp(Turn+Damage.Steering(Mode,M.Wheel),-1.,1.);
		const FMotion Before=M;
		const auto Ground=Contact().Ground;
		const double Drive=Disabled() || M.Tipped || Brake || Power<=0. ? 0. : Gas;
		const V2 Probe=M.P+M.Forward()*(Drive<0. ? -1.7 : 1.7);
		const bool Deep=Ground.Sand>=.75 && R.Course.SurfaceAt(Probe.X,-Probe.Y)==otg::Surface::Sand;
		Dig.Step(Dt,M,Ground,Drive,Brake,Deep);
		const double Limit=(7.2+1.3*Ground.Hard-4.2*Ground.Sand-1.25*Ground.Rough)*(1.-.75*Dig.Depth);
		if ((Disabled() && !M.Tipped) || Dig.Stuck) M.Stop();
		else M.Step(Dt,Gas,Turn,Brake,Limit,[&](const FMotion& Next) {
			if (Fits(Next)) return true;
			if (Strike) Crash(Next.Velocity().Size(),*Strike);
			else if (Shore && !Next.Tipped) EnterWater(Next);
			Blocked=.75;
			return false;
		},Power*(Deep && Dig.Released<=0. && FMath::Abs(M.Speed)<1.35 ? .29 : 1.),Ground);
		if (M.Tipped && !Before.Tipped)
		{
			Crash(FMath::Max(6.5,FMath::Abs(Before.Speed)),{0.,-.55*M.Tipped});
			Seat=false;
		}
		if (Before.RollTime<FMotion::Landing && M.RollTime>=FMotion::Landing)
		{
			Shock=.43;
			R.Sounds.CartNoise(R.Data->CourseToWorld({M.P.X,Height(M.P),-M.P.Y}),Before.Velocity().Size());
		}
		Publish(true);
		Tracks(Before,Brake);

		const auto ContactNow=Contact();
		Ride.Step(ContactNow,M,Dt,Teleport);
		TerrainFx(Dt,Before,ContactNow,Drive);
		if (FloodDirection) Flood=FMath::Min(1.,Flood+Dt*1.3);
		const V2 U=M.Forward(), V(-U.Y,U.X);
		const FQuat Road=FRotationMatrix::MakeFromZX(FVector(-U*Ride.Grade-V*Ride.Bank,1.),FVector(U,0.)).ToQuat();
		const double Rebound=FMath::Max(0.,M.RollTime-FMotion::Landing);
		const double Tip=M.Tipped*(UE_HALF_PI*Ride.Tip-.085*FMath::Abs(FMath::Sin(Rebound*19.))*FMath::Exp(-7.*Rebound));
		const double Sink=FloodDirection*FMath::SmoothStep(0.,1.,Flood);
		const FQuat Axles=Road*FQuat(FVector::ForwardVector,Tip)*FQuat(FVector::RightVector,.29*Sink);
		const FQuat Q=Axles*FQuat(FVector::RightVector,-Ride.Pitch.X)*FQuat(FVector::ForwardVector,Ride.Roll.X);
		const FVector Pivot(0.,-63.*M.Tipped,0.);
		const FVector Base=R.Data->CourseToWorld({M.P.X,Ride.Z+.018-.19*Flood-.075*Dig.Depth,-M.P.Y})
			+FVector(U,0.)*(Sink*92.)+Road.RotateVector(Pivot)-Axles.RotateVector(Pivot);
		const bool Running=!Disabled() && !M.Tipped;
		Equip.Update(Dt,(M.P-Before.P).Size(),Running ? M.Load : 0.,M.Steer,NearCharger());
		if (!Running) { Equip.Lights=false; Equip.Indicate(0); Equip.Charging=false; }
		Braking=Running && Equip.Battery>0. && (Brake || M.Speed*Gas<-.1);
		Hardware.Update(R,Base,Q,Equip.Lights,Equip.Mirror && Running,Dt);
		const double Jolt=FMath::Max(Ride.Bump,FMath::Abs(Ride.Pitch.V)*1.25);
		const bool Clink=Running && Clock>=NextClink && Jolt>.28 && (FMath::Abs(M.Speed)>.45 || Brake);
		if (Clink)
		{
			NextClink=Clock+FMath::FRandRange(.34f,.64f);
			R.Sounds.CartNoise(Base,2.+4.*Jolt,true);
		}
		FMotion Audible=M;
		if (Dig.Stuck && Drive!=0.) { Audible.Speed=Drive*3.; Audible.Load=1.; Audible.Slip=1.; }
		R.Sounds.DriveAudio(Audible,ContactNow.Ground,Running && Power>0. && Gas<-.05 && !Brake,
			Clink ? Jolt : 0.,Seat);
		if (Power==0. && !Stalled && !Disabled() && Gas!=0.) R.Sounds.CartNoise(Base,M.Speed,false,true);
		Stalled=Power==0.;
		if (Damage.Health<60 && Mode==EMode::Realistic && FMath::Abs(M.Speed)>1. && Clock>=NextRattle)
		{
			R.Sounds.CartNoise(Base,M.Speed,true);
			NextRattle=Clock+FMath::FRandRange(.45f,1.25f);
		}
		const bool Show=Mode!=EMode::Off && Damage.Health<100;
		const double RollTilt=Show ? .035*(int32(Damage.Flat(0))+int32(Damage.Flat(2))-int32(Damage.Flat(1))-int32(Damage.Flat(3))) : 0.;
		const FQuat Body = Q * FQuat(FVector::ForwardVector,RollTilt) * FQuat(FVector::UpVector,-UE_HALF_PI);
		Cab.Step(M,Ride,Equip.Parking ? 0. : Gas,FootBrake,Dt,Teleport);
		Cab.Screen.Step(Dt,R.Weather.RainMm,M.Speed,Running && Equip.Battery>0.);
		const bool InCab=(Seat || Cab.Board<1.) && !M.Tipped && !FloodDirection;
		Cab.Draw(R,FTransform(Q*FQuat(FVector::ForwardVector,RollTilt),Base),M.Steer,InCab);
		Wear(*Parts[0].Mesh);
		Parts[0].Set(0,FTransform(Body,Base),Teleport);
		for (int32 I=0; I<4; ++I)
		{
			const bool Flat=Show && Damage.Flat(I);
			const double Cant=Show ? Damage.Tires[I]*(I%2 ? -.14 : .14) : 0.;
			const double X=I<2 ? .82 : -.84, Y=I%2 ? .5 : -.5;
			const double Extension=FMath::Clamp(Ride.Hub[I]-Ride.Z-X*Ride.Grade-Y*Ride.Bank,-.105,.105);
			const FVector Hub=Base+Axles.RotateVector(FVector(100.*X,100.*Y,(Flat ? 17. : 23.)+100.*Extension));
			const FQuat Facing = Axles * FQuat(FVector::UpVector,(I<2 ? M.Steer : 0.)-UE_HALF_PI) * FQuat(FVector::RightVector,Cant);
			Parts[2+I].Set(0,FTransform(Facing,Hub),Teleport);
			CoatTire(*Parts[1].Mesh,I);
			const FQuat Roll = FQuat(FVector::ForwardVector,-M.Wheel-(I>=2 ? Dig.Spin : 0.)) * FQuat(FVector::UpVector,I%2 ? UE_PI : 0.);
			Parts[1].Set(I,FTransform(Facing*Roll,Hub,Flat ? FVector(1.15,.74,.74) : FVector::OneVector),Teleport);
		}
		for (auto& Part : Parts) Part.Submit();
		Teleport=false;
		const FVector2D Stick=Pad ? V2(PC.GetInputAnalogKeyState(EKeys::Gamepad_RightX),
			PC.GetInputAnalogKeyState(EKeys::Gamepad_RightY)) : V2::ZeroVector;
		if (!Cab.Transition() && PC.IsInputKeyDown(EKeys::RightMouseButton))
		{
			float Dx, Dy;
			PC.GetInputMouseDelta(Dx,Dy);
			Orbit = FMath::UnwindRadians(Orbit + Dx*.006);
			if (Seat) Cab.Look=FMath::Clamp(Cab.Look+Dy*.24,-56.,42.);
		}
		else if (!Cab.Transition() && Stick.SizeSquared()>.16*.16)
		{
			Orbit=FMath::UnwindRadians(Orbit+Stick.X*2.1*Dt);
			if (Seat) Cab.Look=FMath::Clamp(Cab.Look+Stick.Y*96.*Dt,-56.,42.);
		}
#if !UE_BUILD_SHIPPING
		else if (InspectPedals && Seat && !Cab.Transition())
			Cab.Look=FMath::FInterpConstantTo(Cab.Look,-41.,Dt,96.);
#endif
		else { Orbit *= FMath::Exp(-6.*Dt); Cab.Look*=FMath::Exp(-7.*Dt); }
		ViewYaw += FMath::UnwindRadians(M.Yaw+Orbit-ViewYaw)*(1.-FMath::Exp(-10.*Dt));
		const FVector Ahead(FMath::Cos(ViewYaw),FMath::Sin(ViewYaw),0.);
		FVector Eye = Base - Ahead*675 + FVector(0,0,340);
		const FVector C = R.Data->WorldToCourse(Eye);
		const double EyeGround = Height({C.X,-C.Z});
		if (FMath::IsFinite(EyeGround)) Eye.Z = FMath::Max(Eye.Z,R.Data->CourseToWorld({C.X,EyeGround,C.Z}).Z+110.);
		FVector Target = Base + Ahead*155 + FVector(0,0,86);
		const auto Gaze=Cab.Gaze(Orbit);
		if (InCab)
		{
			Eye = Base + Q.RotateVector(Cab.Eye());
			Target = Eye + Q.RotateVector(Gaze.Vector()*1000.);
		}
		Eye+=Shock*Q.RotateVector({-19.*FMath::Sin(Clock*39.),5.*FMath::Sin(Clock*53.),7.*FMath::Cos(Clock*42.)});
		R.Camera.CamPos = Eye;
		R.Camera.CamLookNow = Target;
		const float Fov = InCab ? 96.f : 72.f;
		R.Camera.Cam->GetCameraComponent()->SetFieldOfView(Fov);
		FRotator View=(Target-Eye).Rotation();
		if (InCab) View.Roll=Q.Rotator().Roll*.55+Gaze.Roll;
		R.Camera.Cam->SetActorLocationAndRotation(Eye,View);
		const bool Metric = otg::units::Metric();
		Instruments(Metric,Running);
		Panel->SetVisibility(Cab.Board<1. && !M.Tipped && !Disabled() ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
		const bool Compact=InCab && !Disabled();
		HelpLabel->SetVisibility(Compact ? EVisibility::Collapsed : EVisibility::Visible);
		EquipmentHelp->SetVisibility(Compact ? EVisibility::Collapsed : EVisibility::Visible);
		ConditionLabel->SetVisibility(Show || Delivery>0. ? EVisibility::Visible : EVisibility::Collapsed);
		if (Show || Delivery>0.)
		{
			const TCHAR* Status=Mode==EMode::Cosmetic ? TEXT("Cosmetic wear") :
				FloodDirection ? TEXT("Motor flooded") : Disabled() ? TEXT("Motor disabled") : Stalled ? TEXT("Motor cutout") :
				Damage.Health<20 ? TEXT("Limp mode") : Damage.Health<40 ? TEXT("Motor fault") :
				Damage.Health<60 ? TEXT("Reduced power") : Damage.Health<80 ? TEXT("Steering pull") : TEXT("Body scuffs");
			const FString Label=Show ? FString::Printf(TEXT("Cart  %d%%    •    %s%s"),Damage.Health,Status,Damage.AnyFlat() ? TEXT("    •    Flat tire") : TEXT("")) :
				TEXT("Clubhouse  •  Replacement cart delivered");
			ConditionLabel->SetText(FText::FromString(Label));
			ConditionLabel->SetColorAndOpacity(Damage.Health<40 ? FLinearColor(1.f,.33f,.21f) : FLinearColor(1.f,.78f,.34f));
		}
		if (Dig.Stuck && !Disabled())
		{
			SpeedLabel->SetText(FText::FromString(TEXT("Stuck in sand")));
			DistanceLabel->SetText(FText::FromString(Dig.Stuck>0 ? TEXT("Hold reverse to back out    •    R  Reset") : TEXT("Hold forward to get out    •    R  Reset")));
			return;
		}
		if (M.Tipped && !Disabled())
		{
			SpeedLabel->SetText(FText::FromString(TEXT("Cart tipped")));
			DistanceLabel->SetText(FText::FromString(TEXT("R  Return upright at the ball     Esc  Leave cart")));
			return;
		}
		if (Disabled())
		{
			SpeedLabel->SetText(FText::FromString(TEXT("Clubhouse")));
			DistanceLabel->SetText(FText::FromString(R.Fleet->Retired>=2 ? TEXT("That's three carts. Please check in after your round.") : TEXT("Your cart is out of service.")));
			HelpLabel->SetText(FText::FromString(TEXT("R  Call a replacement at the ball       Esc  Leave cart and continue playing")));
			return;
		}
		const double Dist = (M.P - V2(R.Ball.x,-R.Ball.z)).Size();
		SpeedLabel->SetText(FText::FromString(FString::Printf(TEXT("%s  %.0f %s"), M.Speed<0 ? TEXT("R") : Brake ? TEXT("BRAKE") : TEXT("D"), FMath::Abs(M.Speed)*(Metric ? 3.6 : 2.23694), Metric ? TEXT("km/h") : TEXT("mph"))));
		DistanceLabel->SetText(FText::FromString(FString::Printf(TEXT("%.0f %s from ball%s"), Dist*(Metric ? 1. : 1.09361), Metric ? TEXT("m") : TEXT("yd"), Blocked>0 ? (Vehicle ? TEXT("    •    Vehicle contact") : TEXT("    •    Blocked")) : TEXT(""))));
	}
};

bool AOTGRound::NeedsReplacementCart() const
{
	return Fleet && Fleet->AwaitingReplacement;
}

void AOTGRound::ToggleCart()
{
	if (IsDriving())
	{
		if (Cart->Cab.Leaving || Cart->M.Tipped || Cart->Disabled() || Cart->FloodDirection)
			LeaveCart(true);
		else
		{
			Cart->Cab.Leaving=true;
			Cart->ExitStarted=Cart->Clock;
			Cart->Orbit=Cart->Cab.Look=0.;
			Cart->Input.Reset();
		}
		return;
	}
	if (!Data || !Camera.Cam || !Hud || !GEngine || !GEngine->GameViewport || IsHeld() || bPaused || Camera.bFreeView) return;
	if (bRange || bMini || Online.bOn || Replay.bWatch)
	{
		HudView.Toast(TEXT("Drive a cart in offline course play or practice"));
		return;
	}
	if (Phase != EPhase::Ready || Ghost.Waiting() || Replay.bOn || Swing.Stage || Stick.bOn ||
		bScorecard || IsMovingOnTee() || bPickingSpot || Hud->IsDesignerShown() || Hud->IsShotSettingsShown() || Hud->IsReplayListShown())
	{
		HudView.Toast(TEXT("Return to the ball before driving"));
		return;
	}
	if (!Fleet) Fleet=MakeShared<FOTGCartFleet>();
	auto Drive = MakeShared<FOTGCartDrive>(*this);
	if (NeedsReplacementCart()) Drive->Delivery=3.;
	else
	{
		Drive->Damage=Fleet->Condition;
		Drive->Equip.Battery=Fleet->Battery;
	}
	if (!Drive->Spawn()) { HudView.Toast(TEXT("Couldn't place a cart near this ball")); return; }
	Drive->Stations();
	Flyover.Stop(true);
	DropStick();
	Fleet->AwaitingReplacement=false;
	Cart = Drive;
	Cart->Publish(true);
	Cart->HudWas = Hud->GetVisibility();
	Hud->SetVisibility(EVisibility::Collapsed);
	Cart->Dashboard();
	UE_LOG(LogTemp, Display, TEXT("Cart ready at %s"), *Cart->M.P.ToString());
}

void AOTGRound::LeaveCart(bool Restore)
{
	if (!Cart) return;
	Cart->Spray.Clear();
	Cart->Publish(false);
	Sounds.StopDriveAudio();
	if (GEngine && GEngine->GameViewport && Cart->Panel) GEngine->GameViewport->RemoveViewportWidgetContent(Cart->Panel.ToSharedRef());
	Cart->Hardware.Clear();
	Cart->Cab.Clear();
	Fleet->Battery=Cart->Equip.Battery;
	Fleet->Condition=Cart->Damage;
	if (Cart->Disabled())
	{
		// Registered parts belong to the round, so they stay in place as a
		// parked obstacle until the round actor goes away.
		if (auto* Flow=Cart->Traffic()) Flow->Wrecks.Add(Cart->Footprint(Cart->M));
		for (auto& Part : Cart->Parts)
		{
			Part.Previous=Part.Current;
			Part.Submit();
		}
		++Fleet->Retired;
		Fleet->AwaitingReplacement=true;
	}
	else for (auto& Part : Cart->Parts) if (IsValid(Part.Mesh)) Part.Mesh->DestroyComponent();
	if (Hud) Hud->SetVisibility(Cart->HudWas);
	UE_LOG(LogTemp, Display, TEXT("Cart parked at %s, ball %.2f %.2f, strokes %d"), *Cart->M.P.ToString(), Ball.x,Ball.z,Strokes);
	Cart.Reset();
	if (Restore) { Camera.AddressView(true); ShowAim(); }
}

void AOTGRound::DriveCart(float Dt)
{
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) Cart->Tick(Dt,*PC);
	if (Cart->Cab.Leaving && (Cart->Cab.Board<=0. || Cart->Clock-Cart->ExitStarted>3.5 || Cart->M.Tipped || Cart->Disabled() || Cart->FloodDirection))
		LeaveCart(true);
}

void AOTGRound::CartControl(const FString& Command)
{
#if !UE_BUILD_SHIPPING
	// Exercise the same contact and recovery path on courses with no
	// parked vehicles near the tee. Supply a speed and local contact.
	if (Cart && Command==TEXT("pedals")) { Cart->InspectPedals=!Cart->InspectPedals; return; }
	if (Cart && Command.StartsWith(TEXT("battery=")))
	{
		Cart->Equip.Battery=FMath::Clamp(FCString::Atod(*Command.Mid(8))*.01,0.,1.);
		return;
	}
	if (Cart && Command==TEXT("telemetry"))
	{
		const auto& M=Cart->M;
		const auto& Ride=Cart->Ride;
		const auto& E=Cart->Equip;
		UE_LOG(LogTemp,Display,TEXT("Equipment: %.3f%% park %d charging %d near %d lights %d brake %d signal %d mirror %d GPS %d stations %d"),
			E.Battery*100.,E.Parking,E.Charging,Cart->NearCharger(),E.Lights,Cart->Braking,E.Signal,E.Mirror,E.GPS,Fleet->Stations.Num());
		const auto& Cab=Cart->Cab;
		UE_LOG(LogTemp,Display,TEXT("Cockpit: seated %.2f steering %.2f gas %.2f brake %.2f head %.3f rain %.2f drops %d wipers %s %.2f"),
			Cab.Board,M.Steer,Cab.Throttle,Cab.Brake,Cab.Heave.X,Weather.RainMm,Cab.Screen.Drops.Num(),Cab.Screen.Label(),Cab.Screen.Angle);
		const auto& Soil=Cart->Damage.TiresCoat[2];
		UE_LOG(LogTemp,Display,TEXT("Terrain stats: sand %.2f dig %.2f stuck %d mud %.2f grass %.2f debris %d flooded %.2f puddle tires %d"),
			Soil.Sand,Cart->Dig.Depth,Cart->Dig.Stuck,Soil.Mud,Soil.Grass,Cart->Spray.Count(),Cart->Flood,Cart->PuddleWheels);
		UE_LOG(LogTemp,Display,TEXT("Drive stats: speed %.2f side %.2f grade %.3f pitch %.3f roll %.3f bump %.3f tip %d health %d"),
			M.Speed,M.Slide,Ride.Grade,Ride.Pitch.X,Ride.Roll.X,Ride.Bump,M.Tipped,Cart->Damage.Health);
		UE_LOG(LogTemp,Display,TEXT("Cart position %.2f %.2f roll %.3f velocity %.2f"),M.P.X,M.P.Y,M.RollTime,M.Velocity().Size());
		return;
	}
	if (Cart && Command.StartsWith(TEXT("impact=")))
	{
		TArray<FString> Values;
		Command.Mid(7).ParseIntoArray(Values,TEXT(","));
		if (Values.Num()==3)
		{
			Cart->Crash(FCString::Atod(*Values[0]),{FCString::Atod(*Values[1]),FCString::Atod(*Values[2])});
			Cart->M.Stop();
			Cart->Input.Reset();
		}
		return;
	}
	if (Command == TEXT("tracks-off") || Command == TEXT("tracks-on"))
	{
		FOTGCartTracks::SetEnabled(Command == TEXT("tracks-on"));
		return;
	}
#endif
	if (!Cart || Cart->Cab.Leaving) return;
	if (Cart->Disabled() && (Command==TEXT("reset") || Command==TEXT("replace")))
	{
		LeaveCart(true);
		ToggleCart();
		return;
	}
	if (Command==TEXT("lights") || Command==TEXT("park") || Command==TEXT("charge") || Command==TEXT("horn")
		|| Command==TEXT("wipers") || Command==TEXT("signal-left") || Command==TEXT("signal-right") || Command==TEXT("gps") || Command==TEXT("mirror"))
	{
		Cart->EquipmentCommand(Command);
		return;
	}
	if (Command == TEXT("camera"))
	{
		Cart->Seat=!Cart->Seat;
		Cart->Cab.Look=0.;
		Cart->Equip.Mirror=Cart->Seat;
	}
	else if (Command == TEXT("reset"))
	{
		auto Destination=Cart->Home;
		const bool Tow=Cart->Equip.Battery<=0.;
		if (Tow)
		{
			bool Found=false;
			if (const auto Station=Cart->Nearest())
			{
				for (int32 I=0;I<16;++I)
				{
					Destination.Yaw=I*UE_PI/8.;
					Destination.P=*Station-Destination.Forward()*3.2;
					if (Cart->Fits(Destination)) { Found=true; break; }
				}
			}
			if (!Found)
			{
				Cart->Equip.Battery=.08;
				Cart->Notify(TEXT("Mobile service  •  8% reserve charge"));
				Destination=Cart->Home;
			}
		}
		if (!Cart->Fits(Destination)) { Cart->Blocked=1.; return; }
		Sounds.StopDriveAudio();
		Cart->Equip.Charging=false;
		Cart->Equip.Parking=Tow;
		Cart->Equip.Indicate(0);
		Cart->M = Destination;
		Cart->Ride={};
		Cart->Dig={};
		Cart->Spray.Clear();
		Cart->Shock=Cart->NextClink=0.;
		Cart->Teleport=true;
		Cart->Publish(true);
		Cart->ViewYaw = Cart->M.Yaw;
		Cart->Orbit = Cart->Blocked = 0;
		Cart->Input.Reset();
	}
	else Cart->Input = Command;
}
