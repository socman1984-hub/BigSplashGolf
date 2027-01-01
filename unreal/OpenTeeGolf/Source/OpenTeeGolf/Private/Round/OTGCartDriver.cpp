#include "Round/OTGCartCockpit.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/Actor.h"

namespace otg::cart::driver
{
	using V=FVector;
	using C=FLinearColor;

	// Coordinates in cm at the grip. +X goes through the wheel, +Y
	// radially outwards, +Z along the rim towards the index finger.
	const C Hide(.46f,.427f,.36f,.71f), Edge(.23f,.225f,.20f,.79f), Stitch(.64f,.6f,.51f,.72f),
		Ink(.011f,.021f,.025f,.76f), Skin(.237f,.089f,.052f,.53f), Flush(.253f,.062f,.038f,.52f),
		Nail(.49f,.25f,.173f,.39f), Knit(.012f,.04f,.055f,.86f);
	const V Wrist(-8.4,4.3,-6.7);
	C Shade(C Tint,double Light)
	{
		return C(Tint.R*Light,Tint.G*Light,Tint.B*Light,Tint.A);
	}

	// Each profile has its own orientation, thickness, width and tint.
	// Recompute normals across profiles so the knuckles and wrist blend.
	struct FSurface
	{
		TArray<V> Points,Normals;
		TArray<C> Colors;
		TArray<int32> Faces;
		const bool Left,Initial;
		int32 Start=0;
		FSurface(bool Glove,bool New):Left(Glove),Initial(New) {}
		void Add(V Point,C Color)
		{
			if (Left) Point.Y=-Point.Y;
			Points.Add(Point);
			Colors.Add(Color);
		}
		void End(int32 N)
		{
			Normals.SetNumUninitialized(Points.Num());
			for (int32 K=Start;K<Points.Num();K+=N)
			{
				for (int32 I=0;I<N;++I)
				{
					const int32 A=K+I, B=K+(I+1)%N;
					const V Across=Points[B]-Points[K+(I+N-1)%N];
					const V Along=Points[A+N<Points.Num()?A+N:A]-Points[A-N>=Start?A-N:A];
					Normals[A]=(Left ? Along^Across : Across^Along).GetSafeNormal();
					if (!Initial || K==Start) continue;
					if (Left) Faces.Append({A-N,B-N,A,A,B-N,B});
					else Faces.Append({A-N,A,B-N,A,B,B-N});
				}
			}
			Start=Points.Num();
		}

		void Row(V At,V Back,V Width,C Tint,int32 Count=20)
		{
			for (int32 I=0;I<Count;++I)
			{
				const double A=I*UE_DOUBLE_TWO_PI/Count;
				const V P=At+Back*FMath::Cos(A)+Width*FMath::Sin(A);
				// Contact shadow around the leather rim.
				const double Gap=FMath::Sqrt(P.X*P.X+FMath::Square(P.Y+.03*P.Z*P.Z));
				Add(P,Shade(Tint,.52+.48*FMath::SmoothStep(1.56,2.53,Gap)));
			}
		}

		void Submit(UProceduralMeshComponent& Mesh)
		{
			if (Initial) Mesh.CreateMeshSection_LinearColor(0,Points,Faces,Normals,{},Colors,{},false,false);
			else Mesh.UpdateMeshSection_LinearColor(0,Points,Normals,{},Colors,{},false);
		}

		void Fingers(double Open)
		{
			const C Base=Left ? Hide : Skin;
			// The finger roots describe a shallow arch. Distinct lengths,
			// pad thicknesses and flexion at each joint break up the grip.
			const double Level[]={3.18,1.12,-.99,-2.94};
			const double Size[]={1.,1.035,.966,.84};
			const double Curl[]={2.56,2.83,2.72,2.31};
			for (int32 I=0;I<4;++I)
			{
				const double R=Size[I]*(Left ? 1.06 : 1.);
				const double H=Level[I]-.53*(I==3);
				Row({-3.66,3.2,H-.41},{-.03,.02,0},{0,0,.03},Base);
				Row({-3.34,3.1,H-.28},{-.84,.63,0},{0,0,R*.91},Base);
				for (int32 J=0;J<=32;++J)
				{
					const double T=J/32., A=FMath::Lerp(-.66,Curl[I],T);
					const double Sn=FMath::Sin(A),Cs=FMath::Cos(A);
					const double Z=Level[I]+(.18-.12*I)*Sn-.53*(1.-T)*(I==3);
					const V Radial(Sn,Cs,0);
					const auto Bell=[&](double Center,double Width){return FMath::Exp(-FMath::Square((T-Center)/Width));};
					const double Fold=Bell(.51,.016)+Bell(.78,.014);
					const double Radius=R*(1.08-.285*T+.225*Bell(.18,.155)+.10*Bell(.52,.064)+.045*Bell(.79,.07)-.044*Fold)
						*FMath::Sqrt(1.-FMath::Square(FMath::Max(0.,(T-.916)/.085)));
					const double Depth=1.51+R*(1.08-.25*T+.36*Bell(.16,.19));
					V At=Radial*Depth+V(0,-.03*Z*Z,Z);
					At.X-=.82*FMath::Square(1.-T);
					At.Y+=.82*FMath::Square(1.-T);
					// Straighten from the base joint out, preserving finger length.
					const double Relax=Open*FMath::SmoothStep(.17,.92,T);
					const V Extended(At.X*(1.-T)+T*(5.15-I*.31),2.83-.31*T,Z+(1.5-I)*.47*T);
					At=FMath::Lerp(At,Extended,Relax);
					const C Tint=Left ? Base : FMath::Lerp(Base,Flush,float(.55*Bell(.17,.14)+.35*Bell(.52,.12)));
					const V Normal=FMath::Lerp(Radial,V(.12,.99,0),Relax).GetSafeNormal();
					Row(At,Normal*Radius,V(0,0,Radius*1.025),Shade(Tint,.92-Fold*.31));
					if (J==32) Row(At+V(Cs,-Sn,0)*.04,Normal*.007,V(0,0,.007),Tint);
				}
				End(20);
			}

			// Palm web from index metacarpal to the thumb saddle.
			const V Flat(-.78,.63,0.);
			Row({-6.29,2.51,-4.67},Flat*.23,V(0,0,.26),Base);
			Row({-5.16,2.1,-3.16},Flat*1.44,V(-1.,-.56,2.88),Base);
			Row({-4.28,1.57,-1.86},Flat*1.91,V(-.98,-.94,3.45),Base);
			Row({-3.55,1.54,-.42},Flat*1.87,V(-.64,-1.24,3.16),Base);
			Row({-2.86,1.47,.26},Flat*1.32,V(-.45,-1.26,2.79),Base);
			Row({-2.36,1.21,.47},Flat*.62,V(-.35,-1.18,2.55),Shade(Base,.74));
			Row({-2.14,1.08,.72},Flat*.09,V(-.3,-1.18,2.11),Base);
			End(20);

			// Thenar pad, proximal and distal joints of the opposed thumb.
			const V Up(-.88,-.24,.44),Side(.23,-.97,-.06);
			auto Thumb=[&](V At,double Height,double Width,double Light)
			{
				At.Y+=.37*FMath::SmoothStep(-1.,3.8,At.Z);
				Row(At,Up*Height,Side*Width,Shade(Base,.84*Light),28);
			};
			Thumb({-6.6,2.,-4.65},.46,.5,.66);
			Thumb({-5.63,1.55,-3.81},1.42,1.74,.84);
			Thumb({-4.9,.56,-2.65},1.8,1.94,.9);
			Thumb({-4.29,-.35,-1.44},1.74,1.82,.97);
			Thumb({-3.86,-.96,-.44},1.51,1.61,.9);
			Thumb({-3.67,-1.35,.05},1.4,1.39,.72);
			Thumb({-3.57,-1.46,.29},1.41,1.36,1.);
			Thumb({-3.13,-1.82,1.36},1.28,1.22,1.);
			Thumb({-2.74,-2.12,2.34},1.24,1.17,.97);
			Thumb({-2.63,-2.21,2.56},1.18,1.15,.72);
			Thumb({-2.56,-2.25,2.69},1.2,1.17,.95);
			Thumb({-2.31,-2.39,3.32},1.16,1.14,1.);
			Thumb({-1.97,-2.56,4.14},1.02,1.05,.96);
			Thumb({-1.81,-2.64,4.58},.79,.89,1.);
			Thumb({-1.71,-2.69,4.82},.46,.52,.9);
			Thumb({-1.65,-2.72,4.96},.04,.06,.8);
			End(28);
			if (!Left)
			{
				for (int32 J=0;J<=12;++J)
				{
					const double T=J/12.;
					const V P=FMath::Lerp(V(-2.49,-2.,2.95),V(-1.9,-2.25,4.45),T);
					const double Width=.79*FMath::Pow(.008+4.*T*(1.-T),.24);
					Row(P+Up*(1.12-.225*T),Up*.161,Side*Width,Shade(Nail,J>=11 ? 1.33 : J==0 ? .66 : .95));
				}
				End(20);
			}
		}

		void Arm(V Shoulder,V Elbow)
		{
			// Transport the wrist axes along the bend. Each skin loop runs
			// through both joints without separate caps at elbow or wrist.
			const V Lower=(Wrist-Elbow).GetSafeNormal(),Upper=(Elbow-Shoulder).GetSafeNormal();
			const V Hand=V(.71,-.12,.69).GetSafeNormal();
			const V Outside=V(.0,1.,.18).GetSafeNormal();
			const V Axis=(Hand^Outside).GetSafeNormal();
			const auto Twist=[&](double T,V Direction,double Roll){
				return FQuat(Direction,Roll*T)*FQuat::FindBetweenNormals(Hand,Direction);
			};
			const auto Bell=[](double U,double Center,double Width){
				return FMath::Exp(-FMath::Square((U-Center)/Width));
			};
			constexpr int32 Sides=48;
			auto Loop=[&](V At,V A,V B,C Dye,double T,double Dorsal=0.)
			{
				for (int32 I=0;I<Sides;++I)
				{
					const double Angle=UE_DOUBLE_TWO_PI*I/Sides;
					const double X=FMath::Cos(Angle),Y=FMath::Sin(Angle);
					const double Top=FMath::Max(0.,X);
					const double Vein=Bell(Y,.17+.16*FMath::Sin(9.*T),.054)+.71*Bell(Y,-.42+.18*T,.066);
					const double Ridge=Top*Dorsal*(.036*Vein+.058*Y+.033*FMath::Sin(3.*Angle+2.*T));
					const double Rad=1.+Ridge;
					const double Light=(.86+.14*X)*(1.+.026*FMath::Cos(11.*Angle+5.*T));
					C Tint=Shade(Dye,Light);
					Tint.R*=float(1.-Top*Dorsal*.17*Vein);
					Add(At+(A*X+B*Y)*Rad,Tint);
				}
			};
			for (int32 I=-5;I<=10;++I)
			{
				const double T=FMath::Max(0.,I*.1);
				const V AxisU=FMath::Lerp(Upper,Lower,.5*FMath::SmoothStep(.67,1.,T)).GetSafeNormal();
				const FQuat Q=Twist(1.,AxisU,-.34);
				const V A=Q.RotateVector(Axis^Hand),B=Q.RotateVector(Axis);
				const double R=4.54+1.46*(1.-T)+.85*Bell(T,.52,.24);
				if (I<0)
				{
					// Continue the polo behind the near plane even when the
					// shoulder reaches forward at full steering lock.
					const double L=-I*.2;
					const V Extra=-Upper*(L*20.)+Q.RotateVector(Axis)*(L*4.);
					Loop(Shoulder+Extra,A*(R+L),B*(R+L),Knit,0.);
					continue;
				}
				if (I==7)
				{
					const V Hem=FMath::Lerp(Shoulder,Elbow,.7);
					Loop(Hem-Upper*1.2,A*(R+.24),B*(R+.24),Knit,T);
					Loop(Hem-Upper*1.,A*(R+.31),B*(R+.31),Shade(Knit,.5),T);
					Loop(Hem-Upper*.1,A*(R+.31),B*(R+.31),Knit,T);
					Loop(Hem,A*(R+.12),B*(R+.12),Shade(Skin,.34),T);
				}
				Loop(FMath::Lerp(Shoulder,Elbow,T),A*R,B*(R*1.04),T<.7 ? Knit : Skin,T);
			}
			// Forearm profile, measured from elbow to wrist. Pronator mass
			// occupies the upper third, with a much flatter distal radius.
			auto Forearm=[&](double T,double Thick,double Broad,C Dye,double Relief)
			{
				const V Bend=FMath::Lerp(Upper,Lower,.5+.5*FMath::SmoothStep(0.,.22,T)).GetSafeNormal();
				const V Dir=FMath::Lerp(Bend,Hand,FMath::SmoothStep(.54,1.,T)).GetSafeNormal();
				const FQuat Q=Twist(1.-T,Dir,-.34);
				const V A=Q.RotateVector(Axis^Hand),B=Q.RotateVector(Axis);
				const V At=FMath::Lerp(Elbow,Wrist,T)+(Lower-Hand)*(1.45*Bell(T,.81,.125))
					+B*(.45*Bell(T,.29,.15))+A*(.38*Bell(T,.20,.16));
				Loop(At,A*Thick,B*Broad,Dye,T,Relief);
			};
			for (int32 I=1;I<=40;++I)
			{
				const double T=I/40.;
				const double Thick=4.52-1.93*T+.53*Bell(T,.27,.23)-.14*Bell(T,.87,.09);
				const double Broad=4.68-1.42*T+.67*Bell(T,.27,.24)+.16*Bell(T,.91,.055);
				const double ShadeAtWrist=.89+.09*FMath::Sin(T*UE_DOUBLE_PI)-.16*Bell(T,.94,.013);
				if (Left && I==37) Forearm(T-.005,Thick+.06,Broad+.05,Shade(Skin,.41),.4);
				if (Left && I>=37)
				{
					const double Band=I==37 ? .22 : .36;
					Forearm(T,Thick+Band,Broad+Band,I==37 ? Edge : Hide,0.);
				}
				else Forearm(T,Thick,Broad,Shade(Skin,ShadeAtWrist),.85);
			}
			const C Palm=Left ? Hide : Skin;
			// The back slopes from the wrist to the four metacarpal heads.
			// A soft hollow on the little-finger side leaves room for the rim.
			Loop({-7.71,4.11,-6.02},{.01,2.48,.39},{-2.12,-.42,2.52},Palm,1.,.65);
			Loop({-7.01,3.85,-5.32},{-.08,2.32,.42},{-2.13,-.54,2.66},Palm,1.,.7);
			Loop({-6.27,3.51,-4.49},{-.17,2.24,.42},{-2.14,-.72,2.91},Palm,1.,.78);
			Loop({-5.57,3.23,-3.6},{-.28,2.15,.47},{-2.16,-.85,3.24},Palm,1.,.74);
			Loop({-4.84,3.09,-2.73},{-.32,2.04,.42},{-2.02,-.85,3.72},Palm,1.,.64);
			Loop({-4.01,3.07,-1.96},{-.41,1.95,.4},{-1.81,-.78,4.01},Palm,1.,.53);
			Loop({-3.14,3.15,-1.24},{-.43,1.75,.31},{-1.43,-.51,4.12},Palm,1.,.48);
			Loop({-2.31,3.28,-.72},{-.38,1.53,.22},{-.98,-.19,4.19},Palm,1.,.39);
			Loop({-1.36,3.22,-.32},{-.27,1.33,.12},{-.57,.03,4.07},Palm,1.,.23);
			Loop({-.48,3.01,-.04},{-.21,.94,.02},{-.19,.05,3.71},Shade(Palm,.84),1.);
			Loop({.04,2.9,0.},{0,.15,0},{0,0,3.21},Shade(Palm,.57),1.);
			End(Sides);
		}

		void Closure()
		{
			// Leather wrist tab, inset piping, stitching and punched vents.
			const V U=V(.68,-.17,.71).GetSafeNormal(), N=V(-.55,.75,.39).GetSafeNormal();
			const V W=(U^N).GetSafeNormal(), H=W^U;
			const V At=Wrist+U*1.54+H*2.1;
			auto Patch=[&](V P,double Length,double Width,double Lift,C Tint)
			{
				for (int32 K=0;K<=12;++K)
				{
					const double T=K/6.-1.;
					const double R=FMath::Pow(.001+1.-FMath::Pow(T,4.),.35);
					Row(P+U*(Length*T),H*(Lift*R),W*(Width*R),Tint,16);
				}
				End(16);
			};
			Patch(At,2.17,2.33,.64,Edge);
			Patch(At+H*.17,2.05,2.21,.58,Hide);
			Patch(At+H*.68,1.14,1.1,.17,Ink);
			for (int32 I=-1;I<=1;++I)
				Patch(At+H*.83+W*(I*.39),.46-I*.1,.082,.05,Stitch);
			for (int32 S : {-1,1})
			{
				for (int32 J=-4;J<=4;++J)
					Patch(At+W*(S*1.78)+U*(J*.33)+H*(.38-.004*J*J),.123,.05,.045,Stitch);
			}
			for (int32 I=0;I<3;++I)
				for (int32 K=-1;K<=1;++K)
					Patch(V(-5.56+I*.45,5.24-I*.095,-3.03+.62*I)+W*(K*.58),.104,.104,.094,Ink);
		}
	};
}

namespace otg::cart
{
	void FCockpit::DrawDriver(AActor& Owner,const FTransform& Body,const FTransform& Spin,int32 I,double Reach)
	{
		using namespace driver;
		const bool Left=I==0;
		const double S=Left ? -1. : 1.;
		const FQuat Grip(V::ForwardVector,S*(Left ? .40 : .32));
		FTransform Palm=FTransform(Grip,Grip.RotateVector({0,S*16.6,0}))*Spin;
		const double Height=(Palm.GetLocation().Z-99.)/11.55;
		const double Roll=FMath::Clamp(.52+.54*Height,.46,1.08);
		Palm.SetRotation(Palm.GetRotation()*FQuat(V::UpVector,S*Roll));
		// Withdraw towards the chest before the camera moves out of the seat.
		// The passenger-side hand must clear both knees.
		const double Pull=1.-Reach;
		Palm.AddToTranslation(V(-42.*Pull,-19.*Pull,-10.*Pull+5.*FMath::Sin(Pull*UE_DOUBLE_PI)));
		const bool New=!Hands[I].IsValid();
		if (New)
		{
			auto* Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/BigSplashCars/Materials/M_BS_Driver.M_BS_Driver"));
			auto Create=[&](FPart& Part)
			{
				auto* Mesh=NewObject<UProceduralMeshComponent>(&Owner);
				Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Mesh->SetCanEverAffectNavigation(false);
				Mesh->SetReceivesDecals(false);
				Mesh->SetCastShadow(false);
				Mesh->SetMaterial(0,Mat);
				Mesh->RegisterComponent();
				Part=Mesh;
				Parts.Add(Part);
			};
			Create(Hands[I]);
			Create(Arms[I]);
		}
		const double Open=FMath::SmoothStep(.0,.39,1.-Reach);
		if (New || Open!=LastOpen[I])
		{
			LastOpen[I]=Open;
			FSurface Hand(Left,New);
			Hand.Fingers(Open);
			if (Left) Hand.Closure();
			Hand.Submit(*Hands[I]);
		}

		const V Anchor=Palm.TransformPosition({Wrist.X,S*Wrist.Y,Wrist.Z});
		V Shoulder(-52.,-27.+S*18.-70.*(1.-Ease()),117.);
		// Two-link elbow solve. Lean the shoulder forward for the far grip.
		// The elbow pole stays down and outside, away from the driver's lap.
		constexpr double Upper=35.,Lower=30.;
		const V Direction=(Anchor-Shoulder).GetSafeNormal();
		const double Span=FMath::Clamp(V::Distance(Shoulder,Anchor),12.,Upper+Lower-2.65);
		Shoulder=Anchor-Direction*Span;
		const V Pole=V::VectorPlaneProject(V(0,S*.47,-1),Direction).GetSafeNormal();
		const double Along=(Span*Span+Upper*Upper-Lower*Lower)/(2.*Span);
		const V Elbow=Shoulder+Direction*Along+Pole*FMath::Sqrt(FMath::Max(0.,Upper*Upper-Along*Along));
		if (New || !Palm.Equals(LastGrip[I],.0001) || !Shoulder.Equals(LastShoulder[I],.001))
		{
			auto Local=[&](V P) { V R=Palm.InverseTransformPosition(P); R.Y*=S; return R; };
			FSurface Arm(Left,New);
			Arm.Arm(Local(Shoulder),Local(Elbow));
			Arm.Submit(*Arms[I]);
			LastGrip[I]=Palm;
			LastShoulder[I]=Shoulder;
		}
		Hands[I]->SetWorldTransform(Palm*Body);
		Arms[I]->SetWorldTransform(Palm*Body);
	}
}
