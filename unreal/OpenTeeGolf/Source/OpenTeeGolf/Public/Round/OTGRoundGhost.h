#pragma once

#include "Round/OTGGhost.h"

struct FOTGRoundGhost
{
	AOTGRound* Round = nullptr;
	otg::ghost::FPick Pick;
	TArray<int32> Shots;
	int32 Played = 0, Before = 0, Paired = INDEX_NONE;
	bool bFlying = false, bFollowing = false, bDetails = false;
	double Time = 0;
	FVector3f At = FVector3f::ZeroVector;
	TWeakObjectPtr<class UProceduralMeshComponent> Ball;
	TWeakObjectPtr<class UOTGShotTracerComponent> Trail;
	TWeakObjectPtr<class UMaterialInstanceDynamic> Material;
	TWeakObjectPtr<class UMaterialInstanceDynamic> LineMaterial;
	bool Active() const { return Pick.Valid(); }
	bool Visible() const;
	bool Waiting() const;
	bool HasMarker() const;
	void StartHole();
	void Strike();
	void Undo();
	void Begin();
	void Finish();
	void Tick(float Dt);
	void Changed();
	void Disable();
	void Save(const TSharedPtr<class FJsonObject>& State) const;
	void Load(const TSharedPtr<class FJsonObject>& State);
	void Restore(const TSharedPtr<class FJsonObject>& State);
	void Standings();
	otg::ghost::FResult Result() const;
	FString News() const;
	void Card(struct FOTGCard& Out);
private:
	void Draw(int32 Through);
	void ReturnCamera();
	void Place();
};
