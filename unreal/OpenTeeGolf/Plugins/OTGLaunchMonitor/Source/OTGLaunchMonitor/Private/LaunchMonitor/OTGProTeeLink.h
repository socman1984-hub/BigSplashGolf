// Native client for the ProTee VX Open SDK (ProTee Link / ProTeeConnector.dll, introduced in
// ProTee Labs v1.12.24 BETA).
//
// ProTeeConnector.dll is a proprietary .NET NativeAOT Windows x64 DLL distributed separately by
// ProTee United (not committed to this repository). It is loaded dynamically at runtime via
// FPlatformProcess::GetDllHandle and kept loaded for the lifetime of the process (NativeAOT DLLs
// cannot be safely unloaded and reloaded in the same process).
//
// Units & sign conventions (ProTeeLinkReference.pdf + live ProTee Labs 1.12.26.0 / ProTee VX):
//   - BallSpeed, ClubSpeed: m/s -> converted to mph (* 2.2369363)
//   - HorizontalImpactPoint, VerticalImpactPoint: metres -> converted to mm (* 1000)
//   - FaceAngle, SwingPath: live ProTee VX + ProTee Labs 1.12.26.0 outputs standard golf signs
//     (+ = right / open / in-to-out, - = left / closed / out-to-in), matching Big Splash Golf
//     directly without negation (note: ProTeeLinkReference.pdf p. 13 describes them inverted).
//   - LaunchDirection, SpinAxis, SideSpin, HorizontalImpactPoint, ballOffsetRight: + = right

#pragma once

#include "CoreMinimal.h"
#include "HAL/CriticalSection.h"
#include "LaunchMonitor/OTGLMOutbox.h"

#include <atomic>
#include <cstddef>

// Exact C ABI structs matching ProTeeConnector.dll ([StructLayout(LayoutKind.Sequential)])
struct FProTeeBallData
{
	int32 ShotNumber;
	double BallSpeed;        // m/s
	double LaunchDirection;  // deg (+ right)
	double LaunchAngle;      // deg
	double TotalSpin;        // rpm
	double SpinAxis;         // deg (+ right)
	double BackSpin;         // rpm
	double SideSpin;         // rpm (+ clockwise / right)
};
static_assert(sizeof(FProTeeBallData) == 64 && offsetof(FProTeeBallData, BallSpeed) == 8, "FProTeeBallData ABI mismatch");

struct FProTeeClubData
{
	int32 ShotNumber;
	double ClubSpeed;             // m/s
	double FaceAngle;             // deg (+ right, - left; verified on live ProTee VX)
	double SwingPath;             // deg (+ in-to-out / right, - out-to-in / left; verified on live ProTee VX)
	double AttackAngle;           // deg
	double DynamicLoft;           // deg
	double Lie;                   // deg (- left higher, + right higher)
	double HorizontalImpactPoint; // m from sweet spot (+ right)
	double VerticalImpactPoint;   // m from sweet spot (+ up)
};
static_assert(sizeof(FProTeeClubData) == 72 && offsetof(FProTeeClubData, ClubSpeed) == 8, "FProTeeClubData ABI mismatch");

class FOTGProTeeLinkClient;

// What a client shares with its background Connect(): that call can outlast the client, as Stop() doesn't
// wait for it. Client is only used under Lock, and only while bCancelled is false.
struct FOTGProTeeConnect
{
	FCriticalSection Lock;
	FOTGProTeeLinkClient* Client = nullptr;
	uint32 Id = 0;
	bool bCancelled = false;
	bool bInFlight = false;
};

class FOTGProTeeLinkClient
{
public:
	FOTGProTeeLinkClient(TSharedRef<FOTGLMOutbox> InOut, const FString& InDllOverride, const FString& InLogPath);
	~FOTGProTeeLinkClient();

	bool Start();
	void Stop();
	void Tick(double Now);

	// Inform ProTee Labs of the current readiness, club and handedness
	void SetGameState(bool bReadyForShot, const FString& Club, const FString& Handed);

	// Where the game looks for ProTeeConnector.dll (first existing path, or empty)
	static FString FindDll(const FString& OverridePath = FString());
	// Default user folder for instructions ("Documents/Big Splash Golf/ProTeeLink")
	static FString DefaultDllFolder();

	// Exact ProTee Link ClubType enum value for a Big Splash Golf club code (DR, W3, I7, PT, ...)
	static int32 ClubEnum(const FString& Club);

private:
	void HandleMessage(const char* Data, int32 Length, bool bStatusUpdate);
	void HandleBallData(const FProTeeBallData& Raw);
	void HandleClubData(const FProTeeClubData& Raw);
	void SendGameData(int32 SimStatus);
	void LaunchConnect(bool bReconnect);
	static void RunConnect(const TSharedRef<FOTGProTeeConnect, ESPMode::ThreadSafe>& Job, bool bReconnect);   // (background thread)
	void ScheduleReconnect();
	void ClearReconnect();
	void Connected();   // (the connection's up: nothing to retry, and the next wait is short again)
	void Log(const FString& Line);

	// Static cdecl trampolines registered with ProTeeConnector.dll
	static void StaticMessage(const char* Data, int32 Length);
	static void StaticStatusUpdate(const char* Data, int32 Length);
	static void StaticBallData(FProTeeBallData Data);
	static void StaticClubData(FProTeeClubData Data);

	TSharedRef<FOTGLMOutbox> Out;
	FString DllOverride;
	FString LogPath;

	bool bActive = false;
	bool bConnected = false;
	bool bWantReady = false;
	bool bGameStateDirty = false;
	std::atomic<bool> bStopping { false };
	std::atomic<bool> bShotReceivedPending { false };

	FCriticalSection ReconnectLock;
	bool bReconnectNeeded = false;
	double NextReconnectAt = 0;
	int32 Retries = 0;   // (since it was last connected: each waits longer)

	TSharedPtr<FOTGProTeeConnect, ESPMode::ThreadSafe> Connecting;

	FString ClubCode = TEXT("DR");
	FString HandedCode = TEXT("RH");

	int32 MsgHandle = -1;
	int32 StatusHandle = -1;
	int32 BallHandle = -1;
	int32 ClubHandle = -1;

	FCriticalSection ShotLock;
	int32 LastShotNumber = -1;
	double LastBallSpeedMph = NAN;
	FString LastKey;
	double LastKeyAt = 0;

	FCriticalSection LogLock;
	TUniquePtr<FArchive> LogFile;
	FString LastStatusLog;
	int32 StatusRepeats = 0;
};
