#pragma once
#include "World/OTGTrafficFlow.h"
#include "World/OTGVehicleBatch.h"

class AActor;
class UActorComponent;

struct FOTGTraffic : otg::traffic::FFlow
{
	struct FInstance { int32 Group, Index; double Distance; };
	// Refreshed by the scenery tick. These stay out of the ball collider.
	TArray<otg::traffic::FBody> OnCourse,Pedestrians;
	TArray<FInstance> Instances;
	TArray<UActorComponent*> Components;
	TArray<FOTGVehicleBatch> Groups;
	bool Surveyed=false;
	void CollectParking(AActor& Course);
};
