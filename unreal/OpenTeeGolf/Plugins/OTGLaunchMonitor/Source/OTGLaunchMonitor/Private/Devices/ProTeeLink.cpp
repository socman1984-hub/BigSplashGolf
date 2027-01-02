// Native ProTee VX integration through the ProTee VX Open SDK (ProTee Link / ProTeeConnector.dll,
// introduced in ProTee Labs v1.12.24 BETA).

#include "Devices/OTGLMDevice.h"
#include "LaunchMonitor/OTGProTeeLink.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

class FOTGProTeeLinkDevice : public FOTGLMDevice
{
public:
	virtual FOTGLaunchMonitorInfo Info(int32) const override
	{
		FOTGLaunchMonitorInfo I;
		I.Id = TEXT("proteelink");
		I.Name = TEXT("ProTee VX (ProTee Link)");
		I.Short = TEXT("ProTee VX");
		I.bExperimental = true;
		I.bCanDisconnect = true;
		I.Steps = {
			TEXT("Update ProTee Labs to v1.12.24 or newer (BETA or release with ProTee Link Open SDK)."),
			FString::Printf(TEXT("Download the ProTee VX Open SDK and copy ProTeeConnector.dll into %s."), *FOTGProTeeLinkClient::DefaultDllFolder()),
			TEXT("In ProTee Labs, under Settings > Game Options, choose ProTee Link as the game connector."),
			TEXT("Start or reconnect here: Big Splash Golf connects directly to ProTee Labs without port 921 or VX Connector."),
		};
		I.Note = TEXT("Connects through ProTee Link, using ProTee United's Open SDK (beta, Windows x64), which you download from ProTee. Big Splash Golf is not supported, approved or certified by ProTee United, and a ProTee update can stop this working. For help with this connection, contact Big Splash Golf, not ProTee.");
		I.Link = TEXT("https://csc.protee-united.com/hc/en-us/articles/32807169914652-ProTee-VX-Open-SDK-Third-Party-Software-Integration-and-Support-Policy");
		I.LinkText = TEXT("Get ProTee Link SDK");
		I.ClubData = EOTGLMAbility::Yes;
		I.Putts = EOTGLMAbility::Yes;
		I.Camera = EOTGLMAbility::No;
		I.SettingsTitle = TEXT("ProTee Link");
		{
			FOTGLMSetting S;
			S.Kind = FOTGLMSetting::EKind::Tick;
			S.Key = TEXT("ProTeeArmOnTurn");
			S.Label = TEXT("Only ready on my turn");
			S.Help = TEXT("Tells ProTee Labs NotReady between shots and while paused.");
			S.bAtOnce = true;
			I.Settings.Add(S);
		}
		return I;
	}

	virtual void Load() override
	{
		GConfig->GetBool(OTGLMSection, TEXT("ProTeeArmOnTurn"), bArmOnTurn, GGameUserSettingsIni);
		FString S;
		if (FParse::Value(FCommandLine::Get(), TEXT("proteedll="), S, false)) DllOverride = S;
	}

	virtual void Save() const override
	{
		GConfig->SetBool(OTGLMSection, TEXT("ProTeeArmOnTurn"), bArmOnTurn, GGameUserSettingsIni);
	}

	virtual double Get(const FString& Key) const override
	{
		if (Key == TEXT("ProTeeArmOnTurn")) return bArmOnTurn ? 1 : 0;
		return 0;
	}

	virtual void Set(const TMap<FString, double>& Values) override
	{
		const bool bWas = bArmOnTurn;
		for (const TPair<FString, double>& V : Values)
			if (V.Key == TEXT("ProTeeArmOnTurn")) bArmOnTurn = V.Value != 0;
		if (bArmOnTurn != bWas) TurnChanged();
	}

	virtual void Start() override
	{
		Client = MakeShared<FOTGProTeeLinkClient>(Out, DllOverride, FPaths::Combine(FPaths::ProjectLogDir(), TEXT("proteelink-log.txt")));
		Client->SetGameState(!bArmOnTurn || Player->bTurn, Player->Club, Player->Handed);
		Client->Start();
	}

	virtual void Stop() override
	{
		if (Client) { Client->Stop(); Client.Reset(); }
		FOTGLMDevice::Stop();
	}

	virtual void Tick(double Now) override
	{
		if (Client) Client->Tick(Now);
	}

	virtual void PlayerChanged() override
	{
		if (Client) Client->SetGameState(!bArmOnTurn || Player->bTurn, Player->Club, Player->Handed);
	}

	virtual void TurnChanged() override
	{
		if (Client) Client->SetGameState(!bArmOnTurn || Player->bTurn, Player->Club, Player->Handed);
	}

	virtual void Fill(FOTGLaunchMonitorStatus& S, const FOTGLMDeviceState&, int32) const override
	{
		const FOTGLMDeviceState D = Out->Read();
		S.bConnected = D.bConnected;
		S.bReady = D.bConnected && D.Ready == 1;
		S.Device = D.Device.IsEmpty() ? TEXT("ProTee VX") : D.Device;
		S.State = D.State;
		S.Text = D.Text.IsEmpty() ? (S.bReady ? TEXT("ready") : S.bConnected ? TEXT("connected, not ready") : TEXT("Waiting for ProTee Labs (ProTee Link)...")) : D.Text;
		S.Error = D.Error;
		S.DeviceText = D.LastText;
		S.BallOffsetRightM = D.BallOffsetRightM;
		S.BallOffsetForwardM = D.BallOffsetForwardM;
		S.BallOffsetUpM = D.BallOffsetUpM;
	}

private:
	bool bArmOnTurn = true;
	FString DllOverride;
	TSharedPtr<FOTGProTeeLinkClient> Client;
};
OTG_LAUNCH_MONITOR(FOTGProTeeLinkDevice, 65)
