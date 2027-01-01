#pragma once
#include "CoreMinimal.h"
#include "Physics/OTGBallPhysics.h"

class AOTGRound;

// The round owns the wheel paths. A small pool of projected textures covers
// just the nearby tiles, including when the golfer revisits an earlier hole.
struct FOTGCartTracks
{
	FOTGCartTracks();
	static bool Enabled();
	static void SetEnabled(bool Show);
	static float Pressure(otg::Surface Surface, double Speed, double Steer, double Wet, bool Brake);

	void Mark(FVector A, FVector B, double Distance, float Strength, bool Sand);
	void Update(AOTGRound& Owner, FVector Eye);
private:
	struct FStroke
	{
		FVector2f A,B;
		float Distance, Strength;
		bool Sand;
	};
	struct FTile
	{
		TArray<FStroke> Strokes;
		double Z=0.;
		int32 Slot=INDEX_NONE;
	};
	struct FSlot
	{
		class UDecalComponent* Decal=nullptr;
		class UTexture2D* Texture=nullptr;
		TArray<FColor> Pixels;
		int32 Drawn=0;
		void Paint(const FTile& Tile);
	};
	TStrongObjectPtr<class UMaterialInterface> Material;
	TMap<FIntPoint,FTile> Tiles;
	TArray<FSlot> Slots;
	TArray<FIntPoint> Active;
	TArray<int32> Free;
	FIntPoint LastCell{MAX_int32,MAX_int32};
	bool Changed=true, Visible=true;
};
