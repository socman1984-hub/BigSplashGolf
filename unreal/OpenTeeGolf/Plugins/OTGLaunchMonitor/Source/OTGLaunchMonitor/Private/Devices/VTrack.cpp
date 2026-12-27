// Laon's VTrack (overhead), through rēlā (docs.rela.golf), which opens VTrack ToolKit and passes its shots on.
// The steps are a player's, who got them working with a real VTrack (27 Dec 2026).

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
			TEXT("Open rēlā. In it, set the device setting to Socket Relay and turn off Auto Launch for the simulator."),
			FString::Printf(TEXT("In rēlā, the simulator connection goes to this PC (127.0.0.1), port %d."), Port),
			TEXT("Search for the VTrack in rēlā. It opens VTrack ToolKit by itself."),
			TEXT("Start this game after that. If it's already open, wait a few seconds for it to connect."),
		};
		I.Note = TEXT("One player has it working with a real VTrack. If it connects but no shots come, send us port921-log.txt on the Discord.");
		I.Link = TEXT("https://docs.rela.golf");
		I.LinkText = TEXT("rēlā's instructions");
		I.ClubData = EOTGLMAbility::Yes;
		I.Putts = EOTGLMAbility::Unknown;
		return I;
	}
	virtual FString Sender() const override { return TEXT("VTrack"); }
};
OTG_LAUNCH_MONITOR(FOTGVTrackDevice, 87)
