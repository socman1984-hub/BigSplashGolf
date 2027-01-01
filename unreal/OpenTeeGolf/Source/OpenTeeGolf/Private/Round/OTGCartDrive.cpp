// Exploration is a camera and a separate vehicle. The round keeps its ball,
// lie, heading, turn and undo history throughout.
#include "Round/OTGRound.h"
#include "Round/OTGCartRide.h"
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
	double NextClink=0.;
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
		Body.SetCustomData(0,{.009f,.126f,.078f,.37f,.08f,Hide ? 0.f : float(Damage.Front),
			Hide ? 0.f : float(Damage.Rear),Hide ? 0.f : float(Damage.Left),Hide ? 0.f : float(Damage.Right),
			Hide ? 0.f : float(Damage.Wear()),Hide ? 0.f : float(Loose),
			float(Ride.BagsX.X),float(Ride.BagsY.X),float((Ride.Corners[2].V-Ride.Corners[0].V)*1.2)},false);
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
			Body.P-=otg::traffic::Side(Body.Axis)*(At.Tipped*1.51);
			Body.HalfWidth=1.;
		}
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
		if (!FMath::IsFinite(H)) return false;
		if (auto* Flow=Traffic())
		{
			const auto Body=Footprint(At);
			otg::traffic::FBody Other;
			if (Flow->Blocked(Body,INDEX_NONE,&Other))
			{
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
				if (Lie == otg::Surface::Water || Lie == otg::Surface::None ||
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
			C->NumCustomDataFloats = Parts.IsEmpty() ? 14 : 5;
			if (Parts.IsEmpty())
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
						+ SHorizontalBox::Slot().AutoWidth()[SAssignNew(SpeedLabel,STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",17)).ColorAndOpacity(FLinearColor(.47f,1.f,.69f))]
						+ SHorizontalBox::Slot().AutoWidth().Padding(24,0,0,0)[SAssignNew(DistanceLabel,STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",17)).ColorAndOpacity(FLinearColor::White)]
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SAssignNew(ConditionLabel,STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",15)).Visibility(EVisibility::Collapsed)]
					+ SVerticalBox::Slot().AutoHeight().Padding(0,6,0,0)[SAssignNew(HelpLabel,STextBlock).Text(FText::FromString(Help)).Font(FCoreStyle::GetDefaultFontStyle("Regular",13)).ColorAndOpacity(FLinearColor(.78f,.84f,.82f))]
				]
			]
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
		Blocked = FMath::Max(0., Blocked-Dt);
		Clock+=Dt;
		Delivery=FMath::Max(0.,Delivery-Dt);
		Shock*=FMath::Exp(-8.*Dt);
		const double Power=Damage.Power(Mode,Clock);
		Turn=FMath::Clamp(Turn+Damage.Steering(Mode,M.Wheel),-1.,1.);
		const FMotion Before=M;
		const auto Ground=Contact().Ground;
		const double Limit=7.2+1.3*Ground.Hard-4.2*Ground.Sand-1.25*Ground.Rough;
		if (Disabled()) M.Stop();
		else M.Step(Dt,Gas,Turn,Brake,Limit,[&](const FMotion& Next) {
			if (Fits(Next)) return true;
			if (Strike) Crash(Next.Velocity().Size(),*Strike);
			Blocked=.75;
			return false;
		},Power,Ground);
		if (M.Tipped && !Before.Tipped)
		{
			Crash(FMath::Max(6.5,FMath::Abs(Before.Speed)),{0.,-.55*M.Tipped});
			Seat=false;
		}
		Publish(true);
		Tracks(Before,Brake);

		const auto ContactNow=Contact();
		Ride.Step(ContactNow,M,Dt,Teleport);
		const V2 U=M.Forward(), V(-U.Y,U.X);
		const FQuat Road=FRotationMatrix::MakeFromZX(FVector(-U*Ride.Grade-V*Ride.Bank,1.),FVector(U,0.)).ToQuat();
		const double Tip=M.Tipped*UE_HALF_PI*FMath::SmoothStep(0.,1.,Ride.Tip);
		const FQuat Axles=Road*FQuat(FVector::ForwardVector,Tip);
		const FQuat Q=Axles*FQuat(FVector::RightVector,-Ride.Pitch.X)*FQuat(FVector::ForwardVector,Ride.Roll.X);
		const FVector Pivot(0.,-63.*M.Tipped,0.);
		const FVector Base=R.Data->CourseToWorld({M.P.X,Ride.Z+.018,-M.P.Y})+Road.RotateVector(Pivot)-Axles.RotateVector(Pivot);
		const bool Running=!Disabled() && !M.Tipped;
		const double Jolt=FMath::Max(Ride.Bump,FMath::Abs(Ride.Pitch.V)*1.25);
		const bool Clink=Running && Clock>=NextClink && Jolt>.28 && (FMath::Abs(M.Speed)>.45 || Brake);
		if (Clink)
		{
			NextClink=Clock+FMath::FRandRange(.34f,.64f);
			R.Sounds.CartNoise(Base,2.+4.*Jolt,true);
		}
		R.Sounds.DriveAudio(M,ContactNow.Ground,Running && Power>0. && Gas<-.05 && !Brake,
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
			const FQuat Roll = FQuat(FVector::ForwardVector,-M.Wheel) * FQuat(FVector::UpVector,I%2 ? UE_PI : 0.);
			Parts[1].Set(I,FTransform(Facing*Roll,Hub,Flat ? FVector(1.15,.74,.74) : FVector::OneVector),Teleport);
		}
		for (auto& Part : Parts) Part.Submit();
		Teleport=false;
		if (PC.IsInputKeyDown(EKeys::RightMouseButton))
		{
			float Dx, Dy;
			PC.GetInputMouseDelta(Dx,Dy);
			Orbit = FMath::UnwindRadians(Orbit + Dx*.006);
		}
		else Orbit *= FMath::Exp(-6.*Dt);
		ViewYaw += FMath::UnwindRadians(M.Yaw+Orbit-ViewYaw)*(1.-FMath::Exp(-10.*Dt));
		const FVector Ahead(FMath::Cos(ViewYaw),FMath::Sin(ViewYaw),0.);
		FVector Eye = Base - Ahead*675 + FVector(0,0,340);
		const FVector C = R.Data->WorldToCourse(Eye);
		const double EyeGround = Height({C.X,-C.Z});
		if (FMath::IsFinite(EyeGround)) Eye.Z = FMath::Max(Eye.Z,R.Data->CourseToWorld({C.X,EyeGround,C.Z}).Z+110.);
		FVector Target = Base + Ahead*155 + FVector(0,0,86);
		if (Seat && !M.Tipped)
		{
			Eye = Base + Q.RotateVector(FVector(-40,-26,144));
			Target = Eye + Q.RotateVector({1000.*FMath::Cos(Orbit),1000.*FMath::Sin(Orbit),-100.});
		}
		Eye+=Shock*Q.RotateVector({-19.*FMath::Sin(Clock*39.),5.*FMath::Sin(Clock*53.),7.*FMath::Cos(Clock*42.)});
		R.Camera.CamPos = Eye;
		R.Camera.CamLookNow = Target;
		const float Fov = Seat ? 86.f : 72.f;
		R.Camera.Cam->GetCameraComponent()->SetFieldOfView(Fov);
		FRotator View=(Target-Eye).Rotation();
		if (Seat && !M.Tipped) View.Roll=Q.Rotator().Roll*.55;
		R.Camera.Cam->SetActorLocationAndRotation(Eye,View);
		const bool Metric = otg::units::Metric();
		ConditionLabel->SetVisibility(Show || Delivery>0. ? EVisibility::Visible : EVisibility::Collapsed);
		if (Show || Delivery>0.)
		{
			const TCHAR* Status=Mode==EMode::Cosmetic ? TEXT("Cosmetic wear") :
				Disabled() ? TEXT("Motor disabled") : Stalled ? TEXT("Motor cutout") :
				Damage.Health<20 ? TEXT("Limp mode") : Damage.Health<40 ? TEXT("Motor fault") :
				Damage.Health<60 ? TEXT("Reduced power") : Damage.Health<80 ? TEXT("Steering pull") : TEXT("Body scuffs");
			const FString Label=Show ? FString::Printf(TEXT("Cart  %d%%    •    %s%s"),Damage.Health,Status,Damage.AnyFlat() ? TEXT("    •    Flat tire") : TEXT("")) :
				TEXT("Clubhouse  •  Replacement cart delivered");
			ConditionLabel->SetText(FText::FromString(Label));
			ConditionLabel->SetColorAndOpacity(Damage.Health<40 ? FLinearColor(1.f,.33f,.21f) : FLinearColor(1.f,.78f,.34f));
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
	if (IsDriving()) { LeaveCart(true); return; }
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
	else Drive->Damage=Fleet->Condition;
	if (!Drive->Spawn()) { HudView.Toast(TEXT("Couldn't place a cart near this ball")); return; }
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
	Cart->Publish(false);
	Sounds.StopDriveAudio();
	if (GEngine && GEngine->GameViewport && Cart->Panel) GEngine->GameViewport->RemoveViewportWidgetContent(Cart->Panel.ToSharedRef());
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
}

void AOTGRound::CartControl(const FString& Command)
{
#if !UE_BUILD_SHIPPING
	// Exercise the same contact and recovery path on courses with no
	// parked vehicles near the tee. Supply a speed and local contact.
	if (Cart && Command==TEXT("telemetry"))
	{
		const auto& M=Cart->M;
		const auto& Ride=Cart->Ride;
		UE_LOG(LogTemp,Display,TEXT("Drive stats: speed %.2f side %.2f grade %.3f pitch %.3f roll %.3f bump %.3f tip %d health %d"),
			M.Speed,M.Slide,Ride.Grade,Ride.Pitch.X,Ride.Roll.X,Ride.Bump,M.Tipped,Cart->Damage.Health);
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
	if (!Cart) return;
	if (Cart->Disabled() && (Command==TEXT("reset") || Command==TEXT("replace")))
	{
		LeaveCart(true);
		ToggleCart();
		return;
	}
	if (Command == TEXT("camera")) Cart->Seat = !Cart->Seat;
	else if (Command == TEXT("reset"))
	{
		if (!Cart->Fits(Cart->Home)) { Cart->Blocked=1.; return; }
		Sounds.StopDriveAudio();
		Cart->M = Cart->Home;
		Cart->Ride={};
		Cart->Shock=Cart->NextClink=0.;
		Cart->Teleport=true;
		Cart->Publish(true);
		Cart->ViewYaw = Cart->M.Yaw;
		Cart->Orbit = Cart->Blocked = 0;
		Cart->Input.Reset();
	}
	else Cart->Input = Command;
}
