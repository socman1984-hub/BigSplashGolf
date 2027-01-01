#pragma once
#include "World/OTGTrafficFlow.h"
#include "World/OTGVehicleBatch.h"

class AActor;
class UActorComponent;

struct FOTGTraffic : otg::traffic::FFlow
{
	struct FInstance { int32 Group, Index; double Distance; };
	TArray<FInstance> Instances;
	TArray<UActorComponent*> Components;
	TArray<FOTGVehicleBatch> Groups;
	bool Surveyed=false;
	void CollectParking(AActor& Course);
};
