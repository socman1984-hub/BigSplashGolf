// Shared daylight controls for Ultra Dynamic Sky, Meridian and the level sun.
#pragma once
#include "CoreMinimal.h"

class UDirectionalLightComponent;

namespace otg::lighting
{
	bool Photographic();
	void ContactShadows(UDirectionalLightComponent* Sun);

	// Clear daylight, evaluated from the current sky each time the weather or clock changes.
	struct FDaylight
	{
		float Amount;
		float Direct;
		float Fill;
		float SourceAngle;
		float TreeLift;
	};
	FDaylight DaylightAt(double Elevation, float CloudDim, double Haze, bool bRaining);
}
