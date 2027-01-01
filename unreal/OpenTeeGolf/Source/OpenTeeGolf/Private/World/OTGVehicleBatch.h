#pragma once

#include "Components/InstancedStaticMeshComponent.h"

// These vehicles move within a stationary component. Temporal AA needs the
// previous world pose of each instance, including when several share a mesh.
struct FOTGVehicleBatch
{
	UInstancedStaticMeshComponent* Mesh;
	TArray<FTransform> Previous, Current;

	explicit FOTGVehicleBatch(UInstancedStaticMeshComponent* InMesh) : Mesh(InMesh)
	{
		Mesh->SetHasPerInstancePrevTransforms(true);
	}

	int32 Add(const FTransform& Pose)
	{
		Current.Add(Pose);
		Previous.Add(Pose);
		return Mesh->AddInstance(Pose,true);
	}

	void Set(int32 Index, const FTransform& Pose, bool Teleport=false)
	{
		Previous[Index]=Teleport ? Pose : Current[Index];
		Current[Index]=Pose;
	}

	void Submit()
	{
		if (!Current.IsEmpty())
			Mesh->BatchUpdateInstancesTransforms(0,Current,Previous,true,true);
	}
};
