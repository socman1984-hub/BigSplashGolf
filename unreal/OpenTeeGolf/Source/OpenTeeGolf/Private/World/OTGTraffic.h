#pragma once
#include "World/OTGTrafficFlow.h"
#include "World/OTGVehicleBatch.h"

class AActor;
class UActorComponent;

struct FOTGTraffic : otg::traffic::FFlow
{
	struct FInstance
	{
		int32 Group=INDEX_NONE, Index=INDEX_NONE;
		double Distance=0., Roll[4]={};
	};
	struct FModel
	{
		double Front=0.,Rear=0.,Radius=0.,HalfTrack=0.;
		// Body, shared tire, then the four brake calipers (FL, FR, RL, RR).
		TArray<FOTGVehicleBatch> Parts;
		void Pose(FInstance& Car,const otg::traffic::FLane& Lane,double At);
	};
	// Refreshed by the scenery tick. These stay out of the ball collider.
	TArray<otg::traffic::FBody> OnCourse,Pedestrians;
	TArray<FInstance> Instances;
	TArray<UActorComponent*> Components;
	TArray<FModel> Groups;
	bool Surveyed=false;
	void CollectParking(AActor& Course);
};
