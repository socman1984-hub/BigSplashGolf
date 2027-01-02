// Stand-in ProTeeConnector.dll for unreal/tests/launchmonitor/lm_check.mjs (proteelink run).
// Exports the exact cdecl C ABI of ProTee United's ProTee Link Open SDK (ProTeeLinkReference.pdf)
// so headless Unreal can test DLL loading, callback threading, m/s -> mph conversion, FaceAngle /
// SwingPath (+ right / - left, verified on live ProTee VX + ProTee Labs 1.12.26.0), delayed
// ClubData enrichment, and UpdateGameData calls without ProTee Labs or a real VX attached.

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>

#ifdef _WIN32
#define PROTEE_EXPORT extern "C" __declspec(dllexport)
#define PROTEE_CDECL __cdecl
#else
#define PROTEE_EXPORT extern "C" __attribute__((visibility("default")))
#define PROTEE_CDECL
#endif

struct ConnectorBallData
{
	int32_t ShotNumber;
	double BallSpeed;        // m/s
	double LaunchDirection;  // deg (+ right)
	double LaunchAngle;      // deg
	double TotalSpin;        // rpm
	double SpinAxis;         // deg (+ right)
	double BackSpin;         // rpm
	double SideSpin;         // rpm (+ clockwise / right)
};
static_assert(sizeof(ConnectorBallData) == 64 && offsetof(ConnectorBallData, BallSpeed) == 8, "ConnectorBallData ABI");

struct ConnectorClubData
{
	int32_t ShotNumber;
	double ClubSpeed;             // m/s
	double FaceAngle;             // deg (+ right, - left)
	double SwingPath;             // deg (+ in-to-out / L->R, - out-to-in / R->L)
	double AttackAngle;           // deg
	double DynamicLoft;           // deg
	double Lie;                   // deg
	double HorizontalImpactPoint; // m (+ right)
	double VerticalImpactPoint;   // m (+ up)
};
static_assert(sizeof(ConnectorClubData) == 72 && offsetof(ConnectorClubData, ClubSpeed) == 8, "ConnectorClubData ABI");

using MessageCallback = void (PROTEE_CDECL*)(const char* data, int32_t length);
using BallDataCallback = void (PROTEE_CDECL*)(ConnectorBallData data);
using ClubDataCallback = void (PROTEE_CDECL*)(ConnectorClubData data);

namespace
{
	std::mutex GLock;
	MessageCallback GMsgCb = nullptr;
	MessageCallback GStatusCb = nullptr;
	BallDataCallback GBallCb = nullptr;
	ClubDataCallback GClubCb = nullptr;
	std::atomic<bool> GRunning { false };
	std::thread GWorker;
	std::string GLogPath;

	long long NowMs()
	{
		return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
	}

	void Record(const std::string& Line)
	{
		if (GLogPath.empty())
		{
			const char* Env = std::getenv("PROTEE_MOCK_LOG");
			if (Env && *Env) GLogPath = Env;
		}
		if (GLogPath.empty()) return;
		std::ofstream Out(GLogPath, std::ios::app);
		if (Out) Out << Line << "\n";
	}
}

PROTEE_EXPORT int32_t PROTEE_CDECL RegisterMessageCallback(MessageCallback cb)
{
	std::lock_guard<std::mutex> L(GLock);
	GMsgCb = cb;
	return 1;
}

PROTEE_EXPORT void PROTEE_CDECL UnregisterMessageCallback(int32_t)
{
	std::lock_guard<std::mutex> L(GLock);
	GMsgCb = nullptr;
}

PROTEE_EXPORT int32_t PROTEE_CDECL RegisterStatusUpdateCallback(MessageCallback cb)
{
	std::lock_guard<std::mutex> L(GLock);
	GStatusCb = cb;
	return 2;
}

PROTEE_EXPORT void PROTEE_CDECL UnregisterStatusUpdateCallback(int32_t)
{
	std::lock_guard<std::mutex> L(GLock);
	GStatusCb = nullptr;
}

PROTEE_EXPORT int32_t PROTEE_CDECL RegisterBallDataCallback(BallDataCallback cb)
{
	std::lock_guard<std::mutex> L(GLock);
	GBallCb = cb;
	return 3;
}

PROTEE_EXPORT void PROTEE_CDECL UnregisterBallDataCallback(int32_t)
{
	std::lock_guard<std::mutex> L(GLock);
	GBallCb = nullptr;
}

PROTEE_EXPORT int32_t PROTEE_CDECL RegisterClubDataCallback(ClubDataCallback cb)
{
	std::lock_guard<std::mutex> L(GLock);
	GClubCb = cb;
	return 4;
}

PROTEE_EXPORT void PROTEE_CDECL UnregisterClubDataCallback(int32_t)
{
	std::lock_guard<std::mutex> L(GLock);
	GClubCb = nullptr;
}

PROTEE_EXPORT void PROTEE_CDECL UpdateGameData(int32_t status, int32_t club, int32_t handed, const char*, const char*)
{
	Record("UPDATE " + std::to_string(status) + " " + std::to_string(club) + " " + std::to_string(handed));
}

PROTEE_EXPORT int32_t PROTEE_CDECL Connect(const char* identifier)
{
	Record(std::string("CONNECT ") + (identifier ? identifier : "") + " @" + std::to_string(NowMs()));
	// (PROTEE_MOCK_SLOW_MS: the first Connect() takes this long, as on a slow network; PROTEE_MOCK_FAIL: every one fails)
	static std::atomic<bool> First { true };
	const char* Slow = std::getenv("PROTEE_MOCK_SLOW_MS");
	if (First.exchange(false) && Slow) std::this_thread::sleep_for(std::chrono::milliseconds(std::atoi(Slow)));
	Record("CONNECT RETURNS @" + std::to_string(NowMs()));
	if (std::getenv("PROTEE_MOCK_FAIL")) return -1;
	if (GWorker.joinable()) { GRunning = false; GWorker.join(); }
	GRunning = true;
	GWorker = std::thread([]() {
		auto SleepMs = [](int ms) {
			for (int i = 0; i < ms && GRunning.load(); i += 50)
				std::this_thread::sleep_for(std::chrono::milliseconds(50));
		};
		SleepMs(1200);
		if (!GRunning.load()) return;
		{
			std::lock_guard<std::mutex> L(GLock);
			if (GStatusCb)
			{
				const char* S1 = "VALIDATING";
				GStatusCb(S1, static_cast<int32_t>(std::strlen(S1)));
				const char* S2 = "CONNECTED";
				GStatusCb(S2, static_cast<int32_t>(std::strlen(S2)));
			}
		}
		SleepMs(300);
		if (!GRunning.load()) return;
		{
			std::lock_guard<std::mutex> L(GLock);
			if (GMsgCb)
			{
				const char* Json = "{\"messageType\":\"StatusUpdate\",\"launchMonitorIsReadyForShot\":true,\"message\":\"LM status changed\",\"ballOffsetRight\":0.041,\"ballOffsetForward\":0.055,\"ballOffsetUp\":0.015}";
				GMsgCb(Json, static_cast<int32_t>(std::strlen(Json)));
			}
		}
		SleepMs(2000);
		if (!GRunning.load()) return;
		{
			std::lock_guard<std::mutex> L(GLock);
			if (GBallCb)
			{
				ConnectorBallData B{};
				B.ShotNumber = 101;
				B.BallSpeed = 65.0;       // ~145.40 mph
				B.LaunchDirection = -1.2; // deg (+ right)
				B.LaunchAngle = 12.5;     // deg
				B.TotalSpin = 2600.0;
				B.SpinAxis = 3.5;
				B.BackSpin = 2595.0;
				B.SideSpin = 159.0;
				GBallCb(B);
			}
		}
		// Delayed club data (350 ms later, same ShotNumber = 101; + right / - left matching live ProTee VX)
		SleepMs(350);
		if (!GRunning.load()) return;
		{
			std::lock_guard<std::mutex> L(GLock);
			if (GClubCb)
			{
				ConnectorClubData C{};
				C.ShotNumber = 101;
				C.ClubSpeed = 45.0;             // ~100.66 mph
				C.FaceAngle = 1.5;              // +1.5 deg open/right
				C.SwingPath = 2.0;              // +2.0 deg in-to-out/right
				C.AttackAngle = 2.5;
				C.DynamicLoft = 14.0;
				C.Lie = 1.2;
				C.HorizontalImpactPoint = 0.008;  // +8.0 mm right
				C.VerticalImpactPoint = -0.004;   // -4.0 mm low
				GClubCb(C);
			}
		}
		// Second shot: putt (no club data)
		SleepMs(2500);
		if (!GRunning.load()) return;
		{
			std::lock_guard<std::mutex> L(GLock);
			if (GBallCb)
			{
				ConnectorBallData B{};
				B.ShotNumber = 102;
				B.BallSpeed = 3.2;        // ~7.16 mph putt
				B.LaunchDirection = 0.4;
				B.LaunchAngle = 1.5;
				B.TotalSpin = 120.0;
				B.SpinAxis = 0.0;
				B.BackSpin = 120.0;
				B.SideSpin = 0.0;
				GBallCb(B);
			}
		}
	});
	return 0;
}

PROTEE_EXPORT void PROTEE_CDECL Disconnect()
{
	GRunning = false;
	if (GWorker.joinable()) GWorker.join();
	Record("DISCONNECT");
}
