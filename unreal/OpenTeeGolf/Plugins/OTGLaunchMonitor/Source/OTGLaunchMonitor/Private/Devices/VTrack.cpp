// Laon's VTrack (overhead), through its own PC program, VTrack ToolKit.
// Not confirmed: that ToolKit sends shots as OpenConnect to port 921, and that it can start this game.

#include "Devices/OTGLMDeviceKinds.h"

class FOTGVTrackDevice : public FOTGOpenConnectDevice
{
	virtual FOTGLaunchMonitorInfo Info(int32 Port) const override
	{
		FOTGLaunchMonitorInfo I;
		I.Id = TEXT("vtrack");
		I.Name = TEXT("VTrack");
		I.bExperimental = true;
		I.Steps = {
			TEXT("Close any other simulator software, and connect the VTrack in VTrack ToolKit on this PC."),
			FString::Printf(TEXT("In ToolKit, open Options > Play. Under Simulator, choose one that takes shots through OpenConnect (port %d)."), Port),
			TEXT("Set Game Path to this game's program if ToolKit lets you, and click Launch."),
		};
		I.Note = TEXT("Not yet tried with a real VTrack, and we don't know yet if ToolKit can send its shots here. If none arrive, send us port921-log.txt on the Discord.");
		I.Link = TEXT("https://swingcraft.golf/vtrack-setup/");
		I.LinkText = TEXT("VTrack's setup guide");
		I.ClubData = EOTGLMAbility::Unknown;
		I.Putts = EOTGLMAbility::Unknown;
		return I;
	}
	virtual FString Sender() const override { return TEXT("VTrack ToolKit"); }
};
OTG_LAUNCH_MONITOR(FOTGVTrackDevice, 87)
