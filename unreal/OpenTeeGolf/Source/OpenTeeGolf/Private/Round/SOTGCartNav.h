#pragma once
#include "Engine/Texture2D.h"
#include "Widgets/SLeafWidget.h"
#include "Rendering/DrawElements.h"
#include "UObject/StrongObjectPtr.h"

// North-up, one metre per pixel. Rebuild the background only when the
// vehicle leaves the middle of the map. Icons update at driving speed.
class SOTGCartNav final : public SLeafWidget
{
	using V2=FVector2D;
	static constexpr int32 W=240,H=166;
	V2 Center=V2::ZeroVector, Cart=V2::ZeroVector, Heading=V2::ZeroVector;
	V2 Flag=V2::ZeroVector,Ball=V2::ZeroVector;
	TOptional<V2> Charger;
	FSlateBrush Map;
	TStrongObjectPtr<UTexture2D> Tiles;
public:
	SLATE_BEGIN_ARGS(SOTGCartNav) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&) {}
	FVector2D ComputeDesiredSize(float) const override { return V2(W,H); }

	void Refresh(V2 P,V2 Axis,V2 Pin,V2 At,TOptional<V2> Station,TFunctionRef<otg::Surface(V2)> Surface)
	{
		Cart=P; Heading=Axis; Flag=Pin; Ball=At; Charger=Station;
		Invalidate(EInvalidateWidgetReason::Paint);
		if (Tiles.IsValid() && (Center-P).Size()<42.) return;
		Center=P;
		Tiles.Reset(UTexture2D::CreateTransient(W,H,PF_B8G8R8A8));
		Tiles->SRGB=true;
		Tiles->NeverStream=true;
		auto& Mip=Tiles->GetPlatformData()->Mips[0].BulkData;
		auto* Pixels=static_cast<FColor*>(Mip.Lock(LOCK_READ_WRITE));
		using S=otg::Surface;
		for (int32 Y=0;Y<H;++Y)
		for (int32 X=0;X<W;++X)
		{
			FColor C;
			switch (Surface(Center+V2(X-W/2,Y-H/2)))
			{
			case S::Water: C={39,109,144}; break;
			case S::Tee: C={106,171,109}; break;
			case S::Fringe: case S::Green: C={147,201,114}; break;
			case S::Fairway: case S::FirstCut: C={75,138,92}; break;
			case S::Path: C={174,180,159}; break;
			case S::Sand: C={221,201,149}; break;
			case S::Rough: C={47,101,76}; break;
			default: C={32,73,60}; break;
			}
			Pixels[Y*W+X]=C;
		}
		Mip.Unlock();
		Tiles->UpdateResource();
		Map.SetResourceObject(Tiles.Get());
		Map.DrawAs=ESlateBrushDrawType::Image;
		Map.ImageSize=V2(W,H);
	}

	int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& Out,
		int32 Layer,const FWidgetStyle&,bool) const override
	{
		if (!Tiles.IsValid()) return Layer;
		const auto Geo=G.ToPaintGeometry();
		FSlateDrawElement::MakeBox(Out,Layer,Geo,&Map);
		const V2 Car=Cart-Center+V2(W/2,H/2);
		auto Locate=[&](V2 Point)
		{
			const auto D=Point-Cart;
			const double Scale=FMath::Max3(1.,FMath::Abs(D.X)/(D.X<0. ? Car.X-12. : W-12.-Car.X),
				FMath::Abs(D.Y)/(D.Y<0. ? Car.Y-15. : H-12.-Car.Y));
			return Car+D/Scale;
		};
		auto Line=[&](const TArray<V2>& Points,FLinearColor Color,float Width)
		{
			FSlateDrawElement::MakeLines(Out,++Layer,Geo,Points,ESlateDrawEffect::None,Color,true,Width);
		};
		const FLinearColor White=FLinearColor::White, Ink(.005f,.023f,.018f);
		const V2 F=Locate(Flag);
		Line({Car,F},FLinearColor(1.f,1.f,.85f,.58f),1.4f);
		Line({F,F+V2(0,-13)},White,2.f);
		Line({F+V2(1,-11),F+V2(9,-9),F+V2(1,-7)},FLinearColor(1.f,.065f,.023f),4.f);
		if (Charger)
		{
			auto D=Locate(*Charger);
			// Hold the badge just outside the vehicle icon when parked,
			// keeping its bearing and connecting it to the actual position.
			if ((D-Car).Size()<22.)
			{
				const auto Mark=D;
				D=Car+(D-Car).GetSafeNormal()*22.;
				Line({Mark,D},FLinearColor(.45f,1.f,.18f),1.5f);
			}
			Line({D-V2(0,3),D+V2(0,3)},Ink,16.f);
			Line({D+V2(2,-6),D+V2(-3,0),D+V2(3,0),D+V2(-2,6)},FLinearColor(.45f,1.f,.18f),2.4f);
		}
		if ((Cart-Ball).Size()>10.)
		{
			const auto B=Locate(Ball);
			Line({B-V2(0,.6),B+V2(0,.6)},White,6.f);
		}
		const V2 Side(-Heading.Y,Heading.X);
		const TArray<V2> Arrow={Car-Heading*7+Side*6,Car+Heading*9,Car-Heading*7-Side*6,Car-Heading*4,Car-Heading*7+Side*6};
		Line(Arrow,Ink,5.f);
		Line(Arrow,FLinearColor(.22f,1.f,.94f),2.8f);
		return Layer;
	}
};
