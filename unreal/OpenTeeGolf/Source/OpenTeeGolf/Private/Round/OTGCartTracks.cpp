#include "Round/OTGCartTracks.h"
#include "Round/OTGRound.h"
#include "Components/DecalComponent.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/ConfigCacheIni.h"
#include "RHI.h"

namespace
{
	// Matches M_CartTracks in build_course.py. Coordinates below are cm.
	constexpr int32 PixelsPerSide=256;
	constexpr double TileCm=640., PixelCm=TileCm/PixelsPerSide;
	FIntPoint TileOf(FVector2D P)
	{
		return {FMath::FloorToInt32(P.X/TileCm),FMath::FloorToInt32(P.Y/TileCm)};
	}
}

FOTGCartTracks::FOTGCartTracks()
	: Material(LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/OpenTeeGolf/Game/Runtime/M_CartTracks.M_CartTracks")))
{
}

bool FOTGCartTracks::Enabled()
{
	bool Show=true;
	if (GConfig) GConfig->GetBool(TEXT("OpenTeeGolf"),TEXT("CartTireTracks"),Show,GGameUserSettingsIni);
	return Show;
}

void FOTGCartTracks::SetEnabled(bool Show)
{
	if (!GConfig) return;
	GConfig->SetBool(TEXT("OpenTeeGolf"),TEXT("CartTireTracks"),Show,GGameUserSettingsIni);
	GConfig->Flush(false,GGameUserSettingsIni);
}

float FOTGCartTracks::Pressure(otg::Surface Surface,double Speed,double Steer,double Wet,bool Brake)
{
	using S=otg::Surface;
	const double Moisture=FMath::Clamp(Wet,0.,1.);
	if (Surface==S::Sand) return .56f;
	if (Surface!=S::Tee && Surface!=S::Fairway && Surface!=S::Green && Surface!=S::FirstCut &&
		Surface!=S::Fringe && Surface!=S::Rough && Surface!=S::DeepRough && Surface!=S::Native) return 0;
	// Centripetal acceleration on a 1.66 m wheelbase. Wet grass loses
	// traction sooner. A hard stop can scrub the turf even going straight.
	const double Lateral=Speed*Speed*FMath::Abs(FMath::Tan(Steer))/1.66;
	const double Load=FMath::Max(Lateral,Brake ? Speed*1.08 : 0.);
	const double Slip=FMath::SmoothStep(3.8-1.6*Moisture,7.6-2.*Moisture,Load);
	return float(.235+.065*Moisture+.43*Slip);
}

void FOTGCartTracks::Mark(FVector A,FVector B,double Distance,float Strength,bool Sand)
{
	const FVector2D P(A), Q(B), Pad(18.,18.);
	const auto Lo=TileOf(P.ComponentMin(Q)-Pad), Hi=TileOf(P.ComponentMax(Q)+Pad);
	for (int32 X=Lo.X; X<=Hi.X; ++X) for (int32 Y=Lo.Y; Y<=Hi.Y; ++Y)
	{
		const FIntPoint K(X,Y);
		auto& Tile=Tiles.FindOrAdd(K);
		if (!Tile.Strokes.Num()) { Changed=true; Tile.Z=A.Z; }
		const FVector2D Base(X*TileCm,Y*TileCm);
		Tile.Strokes.Add({FVector2f(P-Base),FVector2f(Q-Base),float(Distance*100.),Strength,Sand});
	}
}

void FOTGCartTracks::FSlot::Paint(const FTile& Tile)
{
	if (Drawn==Tile.Strokes.Num()) return;
	int32 X0=PixelsPerSide,Y0=PixelsPerSide,X1=-1,Y1=-1;
	if (Drawn==0)
	{
		Pixels.SetNumUninitialized(PixelsPerSide*PixelsPerSide);
		FMemory::Memzero(Pixels.GetData(),Pixels.Num()*sizeof(FColor));
		X0=Y0=0; X1=Y1=PixelsPerSide-1;
	}
	for (;Drawn<Tile.Strokes.Num();++Drawn)
	{
		const auto& S=Tile.Strokes[Drawn];
		const FVector2D A(S.A),B(S.B),D=B-A;
		const double L=D.Size();
		if (L<.01) continue;
		auto Low=[](double V){ return FMath::Max(0,FMath::FloorToInt32((V-17.)/PixelCm)); };
		auto High=[](double V){ return FMath::Min(PixelsPerSide-1,FMath::FloorToInt32((V+17.)/PixelCm)); };
		const int32 Left=Low(FMath::Min(A.X,B.X)),Right=High(FMath::Max(A.X,B.X));
		const int32 Top=Low(FMath::Min(A.Y,B.Y)),Bottom=High(FMath::Max(A.Y,B.Y));
		if (Right<Left || Bottom<Top) continue;
		X0=FMath::Min(X0,Left); X1=FMath::Max(X1,Right);
		Y0=FMath::Min(Y0,Top); Y1=FMath::Max(Y1,Bottom);
		for (int32 Y=Top;Y<=Bottom;++Y) for (int32 X=Left;X<=Right;++X)
		{
			const FVector2D P((X+.5)*PixelCm,(Y+.5)*PixelCm);
			const double Along=((P-A)|D)/L;
			const double End=FMath::Max(-Along,Along-L);
			if (End>2.) continue;
			const double Cross=FMath::Abs((P-A)^D)/L;
			const double Noise=FMath::Frac((X*17+Y*43+X*Y*3)*.618034);
			const double R=Cross+1.55*(Noise-.5);
			const double Feather=1.-FMath::SmoothStep(0.,2.,End);
			// Alternating tread blocks, a shallow centre groove and two
			// raised lips. Grass only shows tread during a real slide.
			const double Block=.5+.5*FMath::Cos((Along+S.Distance+Cross*.65)*UE_TWO_PI/10.);
			const double Tread=(.60+.40*Block)*(1.-.2*(1.-FMath::SmoothStep(0.,2.,Cross)));
			const double Width=S.Sand ? 10. : 10.+S.Strength*4.;
			const double Rut=(1.-FMath::SmoothStep(Width*.62,Width,R))*Feather;
			auto& Pixel=Pixels[Y*PixelsPerSide+X];
			// The texture uses a colour sampler. Max coverage avoids dark
			// dots at joins and keeps repeated passes from turning black.
			const double Wear=Rut*S.Strength*(.85+.15*Noise);
			const double Lip=Feather*(1.-FMath::SmoothStep(.3,3.6,FMath::Abs(R-10.5)));
			const FColor Ink=(S.Sand ? FLinearColor(0,float(Wear*Tread),float(Lip*(.085+.07*Noise))) :
				FLinearColor(float(Wear*(S.Strength>.3 ? .62+.38*Tread : 1.)),0,0)).ToFColorSRGB();
			Pixel.R=FMath::Max(Pixel.R,Ink.R);
			Pixel.G=FMath::Max(Pixel.G,Ink.G);
			Pixel.B=FMath::Max(Pixel.B,Ink.B);
		}
	}
	if (X1<X0 || Y1<Y0) return;
	// Initialise the first mip before exposing the decal to the renderer.
	// A transient texture created without data has uninitialised storage.
	if (!Texture)
	{
		Texture=UTexture2D::CreateTransient(PixelsPerSide,PixelsPerSide,PF_B8G8R8A8);
		Texture->SRGB=true;
		Texture->NeverStream=true;
		Texture->AddressX=Texture->AddressY=TA_Clamp;
		auto& Mip=Texture->GetPlatformData()->Mips[0].BulkData;
		FMemory::Memcpy(Mip.Lock(LOCK_READ_WRITE),Pixels.GetData(),Pixels.Num()*sizeof(FColor));
		Mip.Unlock();
		Texture->UpdateResource();
		return;
	}
	// Only upload the changed patch. The render thread owns this copy.
	const int32 W=X1-X0+1,H=Y1-Y0+1,Pitch=W*sizeof(FColor);
	auto* Copy=static_cast<uint8*>(FMemory::Malloc(Pitch*H));
	for (int32 Row=0; Row<H; ++Row)
		FMemory::Memcpy(Copy+Row*Pitch,&Pixels[(Y0+Row)*PixelsPerSide+X0],Pitch);
	Texture->UpdateTextureRegions(0,1,new FUpdateTextureRegion2D(X0,Y0,0,0,W,H),Pitch,sizeof(FColor),Copy,
		[](uint8* Src,const FUpdateTextureRegion2D* Region){ FMemory::Free(Src); delete Region; });
}

void FOTGCartTracks::Update(AOTGRound& Owner,FVector Eye)
{
	if (Tiles.IsEmpty() || !Material.IsValid() || Material->IsCompiling()) return;
	const bool On=Enabled();
	if (Visible!=On)
	{
		for (auto K : Active) Slots[Tiles[K].Slot].Decal->SetVisibility(On);
		Visible=On;
		Changed=true;
	}
	if (!On) return;
	const auto Cell=TileOf(FVector2D(Eye));
	if (LastCell!=Cell || Changed)
	{
		LastCell=Cell;
		Changed=false;
		constexpr int32 Reach=5;
		for (int32 I=Active.Num()-1; I>=0; --I)
		{
			const auto D=Active[I]-Cell;
			if (D.X*D.X+D.Y*D.Y<=Reach*Reach) continue;
			auto& Tile=Tiles[Active[I]];
			Free.Add(Tile.Slot);
			Slots[Tile.Slot].Decal->SetVisibility(false);
			Tile.Slot=INDEX_NONE;
			Active.RemoveAtSwap(I);
		}
		for (int32 X=-Reach; X<=Reach; ++X) for (int32 Y=-Reach; Y<=Reach; ++Y)
		{
			if (X*X+Y*Y>Reach*Reach) continue;
			const auto K=Cell+FIntPoint(X,Y);
			auto* Tile=Tiles.Find(K);
			if (!Tile || Tile->Slot!=INDEX_NONE) continue;
			if (Free.IsEmpty())
			{
				auto* Decal=NewObject<UDecalComponent>(&Owner);
				auto* MID=UMaterialInstanceDynamic::Create(Material.Get(),Decal);
				Free.Add(Slots.Num());
				auto& Fresh=Slots.AddDefaulted_GetRef();
				Fresh.Decal=Decal;
				Fresh.Paint(*Tile);
				MID->SetTextureParameterValue(TEXT("Tracks"),Fresh.Texture);
				Decal->SetDecalMaterial(MID);
				Decal->DecalSize=FVector(315.,TileCm*.5,TileCm*.5);
				Decal->SetFadeScreenSize(.003f);
				Decal->SetSortOrder(2);
				Decal->RegisterComponent();
			}
			else Slots[Free.Last()].Drawn=0;
			Tile->Slot=Free.Pop();
			auto& Slot=Slots[Tile->Slot];
			Slot.Decal->SetWorldLocationAndRotation(FVector((K.X+.5)*TileCm,(K.Y+.5)*TileCm,Tile->Z),FRotator(-90,0,0));
			Slot.Decal->SetVisibility(true);
			Active.Add(K);
		}
	}
	for (auto K : Active)
	{
		auto& Tile=Tiles[K];
		Slots[Tile.Slot].Paint(Tile);
	}
}
