#pragma once
#include "World/OTGSceneryMesh.h"
#include "Misc/Paths.h"

namespace otg::scenery
{
	// The Blender exports already use the course's metre scale and Y-up
	// glTF axes. Bake poses into the same component as the cart equipment.
	inline FModel Person(const TCHAR* Role)
	{
		FModel Mesh;
		const FString File=FPaths::ProjectDir()/TEXT("CoursePeople")/(FString(Role)+TEXT(".glb"));
		if (!ReadGlb(File,Mesh) || Mesh.Normals.Num()!=Mesh.Positions.Num() || Mesh.Colors.Num()!=Mesh.Positions.Num())
		{
			UE_LOG(LogTemp,Warning,TEXT("Missing or incomplete course character %s"),*File);
			return {};
		}
		return Mesh;
	}

	inline void AddPassenger(FModel& Driver)
	{
		FModel Passenger=Person(TEXT("Passenger"));
		const int32 Base=Driver.Positions.Num();
		Driver.Positions.Append(MoveTemp(Passenger.Positions));
		Driver.Normals.Append(MoveTemp(Passenger.Normals));
		Driver.Colors.Append(MoveTemp(Passenger.Colors));
		Driver.Indices.Reserve(Driver.Indices.Num()+Passenger.Indices.Num());
		for (int32 Index : Passenger.Indices) Driver.Indices.Add(Base+Index);
	}
}
