#include "Round/OTGCartCockpit.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace otg::cart
{
	const TCHAR* FScreen::Label() const
	{
		switch (Mode)
		{
			case EMode::Slow: return TEXT("Slow");
			case EMode::Fast: return TEXT("Fast");
			case EMode::Off: return TEXT("Off");
			default: return TEXT("Auto");
		}
	}

	void FScreen::Cycle()
	{
		Mode=EMode((int32(Mode)+1)%4);
		Wait=0.;
	}

	void FScreen::Step(double Dt,double Rain,double Speed,bool Power)
	{
		// Substep so a long frame still clears both sides at reversal.
		const double Rate=Rain>.05 ? FMath::Min(1.,.16+Rain*.18) : 0.;
		for (double Left=FMath::Clamp(Dt,0.,.25);Left>0.;)
		{
			const double H=FMath::Min(Left,1./60.);
			Left-=H;
			const bool Auto=Mode==EMode::Auto;
			const bool Run=Auto ? Rate>0. : Mode!=EMode::Off;
			const double Prev=Angle;
			Wait-=H;
			if (Power && (Phase>0. || (Run && Wait<=0.)))
			{
				Phase+=H*(Auto ? .56+.66*Rate : Mode==EMode::Fast ? 1.28 : .68);
				if (Phase>=1.) { Phase=0.; Wait=Auto ? 2.3*FMath::Square(1.-Rate) : 0.; }
				Angle=FMath::Lerp(Park,Limit,.5-.5*FMath::Cos(Phase*UE_TWO_PI));
			}
			for (int32 I=Drops.Num()-1;I>=0;--I)
			{
				auto& D=Drops[I];
				D.Y+=H*D.Speed;
				D.Life-=H;
				const double R2=D.X*D.X+D.Y*D.Y;
				const double A=FMath::Atan2(D.X,D.Y);
				if (D.Y>87. || D.Life<=0. || (R2>25. && R2<1600. && Prev!=Angle &&
					A>=FMath::Min(Prev,Angle)-.025 && A<=FMath::Max(Prev,Angle)+.025))
					Drops.RemoveAtSwap(I,1,EAllowShrinking::No);
			}
			Spawn+=H*Rate*(255.+18.*FMath::Abs(Speed));
			while (Spawn>=1.)
			{
				Spawn-=1.;
				if (Drops.Num()>=1300) continue;
				const double R=.09+.39*FMath::Square(Seed.FRand());
				Drops.Add({Seed.FRandRange(-33.f,61.f),Seed.FRandRange(.9f,86.f),R,
					Seed.FRandRange(2.f,8.f),R>.37 ? Seed.FRandRange(2.f,12.f) : .06});
			}
		}
	}

	void FCockpit::Step(const FMotion& Motion,const FRide& Ride,double Gas,bool FootBrake,double Dt,bool Reset)
	{
		if (Reset) { Heave={}; Sway={}; Nod={}; Look=0.; }
		const double Rise=Ride.Grade*Motion.Speed+Ride.Bank*Motion.Slide;
		double Bounce=0.;
		for (auto& C : Ride.Corners) Bounce+=C.V-Rise;
		// Isolate the driver's head from the chassis. A constant grade has no heave.
		for (double Left=FMath::Clamp(Dt,0.,.25);Left>0.;)
		{
			const double H=FMath::Min(Left,1./120.);
			Left-=H;
			Heave.Step(FMath::Clamp(-Bounce*1.65,-2.,2.),H,18.,.55);
			Sway.Step(FMath::Clamp(-Motion.Lateral*.42,-3.,3.),H,10.,.68);
			Nod.Step(FMath::Clamp(-Motion.Accel*.38,-2.5,2.5),H,12.,.62);
		}
		const bool Stopping=FootBrake || Motion.Speed*Gas<-.1;
		Throttle=FMath::FInterpConstantTo(Throttle,Stopping ? 0. : FMath::Abs(Gas),Dt,7.);
		Brake=FMath::FInterpConstantTo(Brake,Stopping ? 1. : 0.,Dt,9.);
	}

	FVector FCockpit::Eye() const
	{
		const double T=Ease(), Duck=FMath::Sin(T*UE_PI);
		return FVector(-51.+Nod.X+23.*Duck,-27.+Sway.X-84.*(1.-T),144.+Heave.X+18.*(1.-T)-24.*Duck);
	}

	FRotator FCockpit::Gaze(double Orbit) const
	{
		const double T=Ease();
		return FRotator(-15.-Nod.X*.42+Look-13.*(1.-T)-11.*FMath::Sin(T*UE_PI),
			FMath::RadiansToDegrees(Orbit)+62.*(1.-T),Sway.X*.37-6.*FMath::Sin(T*UE_PI));
	}

	namespace cockpit
	{
		using V=FVector;
		using C=FLinearColor;
		const C Rubber(.012f,.016f,.019f,.72f), Charcoal(.038f,.046f,.052f,.52f), Silver(.32f,.36f,.37f,.24f),
			Pearl(.83f,.82f,.75f,.58f), Bone(.53f,.54f,.49f,.65f), Navy(.014f,.043f,.067f,.72f),
			Teal(.015f,.21f,.15f,.49f), Stitch(.22f,.32f,.33f,.7f), Cloth(.066f,.083f,.092f,.8f);
		const V Hub(22,-27,99), Pin(47,-14,173);
		const FQuat Tilt(V::RightVector,.80);
		const V Down(.225,0,-.9744), Out(.9744,0,.225);

		// Rigid groups are built once in the frame of their joint. Profile
		// rings along X provide smooth normals and tapered leather/cloth seams.
		struct FShape
		{
			TArray<V> P,N;
			TArray<C> Color;
			TArray<int32> Indices;
			void Ring(V At,V Y,V Z,double R,double Slope,C Tint,int32 Count,bool First)
			{
				const V Axis=(Y^Z).GetSafeNormal();
				const int32 Start=P.Num();
				for (int32 I=0;I<Count;++I)
				{
					const double A=I*UE_TWO_PI/Count;
					const double Cos=FMath::Cos(A), Sin=FMath::Sin(A);
					P.Add(At+R*(Y*Cos+Z*Sin));
					N.Add((Y*(Cos/Y.SizeSquared())+Z*(Sin/Z.SizeSquared())-Axis*Slope).GetSafeNormal());
					Color.Add(Tint);
					if (First) continue;
					const int32 K=Start+I,J=Start+(I+1)%Count;
					Indices.Append({K-Count,K,J,J,J-Count,K-Count});
				}
			}
			void Rod(C Tint,V A,V B,double R,double End=0.,int32 Count=12)
			{
				V D=(B-A).GetSafeNormal(),Y,Z;
				D.FindBestAxisVectors(Y,Z);
				Z=D^Y;
				if (!End) End=R;
				Ring(A,Y,Z,0.,30.,Tint,Count,true);
				Ring(A,Y,Z,R,0.,Tint,Count,false);
				Ring(B,Y,Z,End,0.,Tint,Count,false);
				Ring(B,Y,Z,0.,-30.,Tint,Count,false);
			}
			void Oval(C Tint,V At,V Size,int32 Count=16)
			{
				for (int32 I=0;I<=10;++I)
				{
					const double A=(I-5)*UE_DOUBLE_PI/10.;
					Ring(At+V(Size.X*FMath::Sin(A),0,0),V(0,Size.Y,0),V(0,0,Size.Z),
						FMath::Cos(A),-FMath::Tan(A)/Size.X,Tint,Count,I==0);
				}
			}
			void Rim(C Tint,double Radius,double Tube,double X,double Start=0.,double Arc=UE_TWO_PI,int32 Steps=96)
			{
				for (int32 I=0;I<=Steps;++I)
				{
					const double A=Start+Arc*I/Steps;
					const V Radial(0,FMath::Sin(A),FMath::Cos(A));
					Ring(V(X,0,0)+Radius*Radial,Radial,V::ForwardVector,Tube,0.,Tint,14,I==0);
				}
			}
			void Finish(UProceduralMeshComponent& Mesh)
			{
				Mesh.CreateMeshSection_LinearColor(0,P,Indices,N,{},Color,{},false,false);
				*this=FShape();
			}
		};

		void MakeWheel(FShape& B)
		{
			B.Rim(Rubber,16.6,1.62,0.);
			B.Rim(Charcoal,15.44,.19,-1.09);
			B.Rim(Teal,16.6,1.66,0.,-.067,.134,8);
			for (int32 S : {-1,1})
			{
				B.Rim(Silver,16.6,1.65,0.,S*.085-.012,.024,3);
				for (int32 I=0;I<22;++I)
					B.Rim(Stitch,15.45,.22,-1.12,S*(.14+I*.046),.021,2);
			}
			for (double A : {1.72,-1.72,UE_DOUBLE_PI})
			{
				V Axis(0,FMath::Sin(A),FMath::Cos(A));
				B.Rod(Charcoal,Axis*3.+V(1,0,0),Axis*16.,2.5,1.45);
				B.Rod(Silver,Axis*4.+V(-1.35,0,0),Axis*15.+V(-1.25,0,0),.64,.32);
			}
			B.Rod(Rubber,{-1,0,0},{4,0,0},5.35,3.6,36);
			B.Oval(Charcoal,{-1,0,0},{1.1,5.1,5.1},42);
			B.Rim(Silver,2.35,.11,-2.);
			B.Oval(Teal,{-2.08,0,0},{.16,2.24,2.24},36);
			// Pin and cup emblem.
			B.Rod(Pearl,{-2.28,-.45,-1.2},{-2.28,-.45,1.38},.09);
			B.Rod(Pearl,{-2.28,-.45,.93},{-2.28,1.18,.93},.49,.03);
			B.Oval(Pearl,{-2.26,-.45,-1.18},{.08,.88,.17});
		}

		void Shoe(FShape& B)
		{
			// Shoe and pedal share the ankle pivot so the sole stays in contact.
			B.Oval(Rubber,{6,0,-3.85},{13.7,4.95,1.65});
			B.Oval(Pearl,{6,0,-3.12},{13.8,5.1,1.73});
			B.Oval(Bone,{6,0,-.91},{13.35,5.,3.5});
			B.Oval(Pearl,{11.3,0,-.74},{7.9,4.96,3.});
			B.Oval(Navy,{.4,0,1.2},{6.75,4.82,4.15});
			for (int32 I=0;I<5;++I)
			{
				double X=3.7+I*1.56, Z=4.3-I*.48;
				for (double S : {-1.,1.})
					B.Rod(Pearl,{X,S*2.6,Z-.64},{X+.84,-S*.1,Z},.21);
			}
			for (int32 I=0;I<6;++I)
				B.Rod(Charcoal,{9.+I*1.6,-3.8,-5.6},{9.+I*1.6,3.8,-5.6},.64);
		}
	}

	void FCockpit::Build(AActor& Owner)
	{
		using namespace cockpit;
		auto* Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/BigSplashCars/Materials/M_BS_Cockpit.M_BS_Cockpit"));
		auto* Bead=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/BigSplashCars/Materials/M_BS_Raindrop.M_BS_Raindrop"));
		FShape B;
		auto Make=[&](FPart& Part,bool Glass=false)
		{
			auto* Mesh=NewObject<UProceduralMeshComponent>(&Owner);
			Mesh->SetMobility(EComponentMobility::Movable);
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->SetCanEverAffectNavigation(false);
			Mesh->SetReceivesDecals(false);
			Mesh->SetCastShadow(false);
			Mesh->SetMaterial(0,Glass ? Bead : Mat);
			if (Glass) Mesh->SetTranslucentSortPriority(3);
			else B.Finish(*Mesh);
			Mesh->RegisterComponent();
			Part=Mesh;
			Parts.Add(Part);
		};
		MakeWheel(B); Make(Wheel);
		B.Rod(Rubber,Hub,{44,-27,71},3.1,5.2,28);
		B.Rod(Charcoal,Pin-Out*2.,Pin+Out*3.,1.6);
		Make(Column);
		B.Rod(Charcoal,Out*2.,Down*26.+Out*2.,.68,.45);
		B.Rod(Silver,Down*23.+Out*2.,Down*23.+Out*.6,1.05);
		B.Rod(Rubber,Down*5.+Out*.78,Down*40.+Out*.78,.57);
		B.Rod(Charcoal,Down*6.+Out*1.43,Down*39.+Out*1.43,.39);
		Make(Wiper);
		Make(Film,true);
		for (int32 I=0;I<2;++I)
		{
			const double Width=I ? 5.45 : 6.35;
			for (int32 J=-4;J<=4;++J)
			{
				B.Rod(Rubber,{J*1.41,-Width,0},{J*1.41,Width,0},.96);
				B.Rod(Charcoal,{J*1.41,-Width,.84},{J*1.41,Width,.84},.22);
			}
			B.Rod(Charcoal,{0,0,0},{2,0,-8},1.55);
			Make(Pedals[I]);
			Shoe(B); Make(Feet[I]);
			B.Rod(Cloth,{0,0,0},{1,0,0},7.6,4.9,28);
			B.Oval(Cloth,{0,0,0},{.165,7.65,7.64});
			B.Rod(Pearl,{.9,0,0},{1.06,0,0},4.1,3.74,20);
			Make(Legs[I]);
			B.Rod(Cloth,{0,0,0},{1,0,0},9.52,7.56,28);
			B.Oval(Cloth,{.94,0,0},{.22,7.84,7.87});
			B.Oval(Cloth,{.75,0,0},{.12,8.25,8.33});
			Make(Thighs[I]);
		}
	}

	void FCockpit::Glass(const FTransform& Body,bool InCab)
	{
		using namespace cockpit;
		Wiper->SetWorldTransform(FTransform(FQuat(Out,Screen.Angle),Pin)*Body);
		const int32 Count=Screen.Drops.Num();
		Film->SetVisibility(InCab && Count>0);
		if (!InCab || !Count) return;
		// Reuse the topology of a fixed pool of quads. Inactive drops
		// collapse to a point, with no pixel work.
		const int32 Capacity=FMath::Max(FMath::DivideAndRoundUp(Count,256)*256,DropCount);
		TArray<V> P;
		TArray<FLinearColor> Colors;
		P.SetNumZeroed(Capacity*4);
		Colors.SetNumZeroed(Capacity*4);
		for (int32 I=0;I<Count;++I)
		{
			auto& D=Screen.Drops[I];
			const V Center=Down*D.Y+V(0,D.X,0);
			const V H(0,D.Radius,0), L=Down*D.Radius*(1.12+.036*D.Speed);
			P[4*I]=Center-H-L; P[4*I+1]=Center+H-L;
			P[4*I+2]=Center+H+L; P[4*I+3]=Center-H+L;
			for (int32 J=0;J<4;++J) Colors[4*I+J].A=FMath::Min(1.,D.Life*3.);
		}
		Film->SetWorldTransform(FTransform(Pin+Out*.55)*Body);
		if (Capacity!=DropCount)
		{
			TArray<FVector2D> UV;
			TArray<int32> Idx;
			for (int32 K=0;K<Capacity*4;K+=4)
			{
				UV.Append({{0,0},{1,0},{1,1},{0,1}});
				Idx.Append({K,K+1,K+2,K,K+2,K+3});
			}
			Film->CreateMeshSection_LinearColor(0,P,Idx,{},UV,Colors,{},false,false);
			DropCount=Capacity;
		}
		else Film->UpdateMeshSection_LinearColor(0,P,{},{},Colors,{},false);
	}

	void FCockpit::Draw(AActor& Owner,const FTransform& Body,double Steer,bool InCab)
	{
		using namespace cockpit;
		if (Parts.IsEmpty()) Build(Owner);
		Glass(Body,InCab);
		Column->SetWorldTransform(Body);
		const FTransform Spin(Tilt*FQuat(V::ForwardVector,-Steer*2.09),Hub);
		Wheel->SetWorldTransform(Spin*Body);
		auto Limb=[&](FPart& Part,V A,V B)
		{
			Part->SetWorldTransform(FTransform((B-A).Rotation(),A,V((B-A).Size(),1,1))*Body);
		};
		for (int32 I=0;I<2;++I)
		{
			const double S=I ? 1. : -1.;
			const double Reach=FMath::SmoothStep(.32+I*.12,.9+I*.09,Board);
			const double StepIn=FMath::SmoothStep(I ? .12 : .3,I ? .75 : .86,Board);
			const bool Visible=InCab && Reach>0.;
			if (Visible) DrawDriver(Owner,Body,Spin,I,Reach);
			if (Hands[I].IsValid())
			{
				Hands[I]->SetVisibility(Visible);
				Arms[I]->SetVisibility(Visible);
			}
			Thighs[I]->SetVisibility(InCab && StepIn>0.);
			const double Press=I ? Throttle : Brake;
			const FRotator Angle(43.-13.*Press,0.,0.);
			const V Heel(29.+Press*2.,-27.+S*7.4,39.);
			Pedals[I]->SetWorldTransform(FTransform(Angle,Heel+Angle.RotateVector({12,0,-6.9}))*Body);
			Feet[I]->SetVisibility(InCab && StepIn>0.);
			Legs[I]->SetVisibility(InCab && StepIn>0.);
			if (!InCab) continue;
			const V Foot=Heel+V(-28.*(1.-StepIn),-39.*(1.-StepIn),4.*FMath::Sin(StepIn*UE_PI));
			Feet[I]->SetWorldTransform(FTransform(Angle,Foot)*Body);
			const V Knee(-2.+2.*Press,-27.+S*12.-33.*(1.-StepIn),79.-Press*2.);
			const V Hip(-52.,-27.+S*9.8-73.*(1.-Ease()),87.);
			Limb(Legs[I],Knee,Foot);
			Limb(Thighs[I],Hip,Knee);
		}
	}

	void FCockpit::Clear()
	{
		for (auto& Part : Parts) if (Part.IsValid()) Part->DestroyComponent();
		Parts.Reset();
	}
}
