// See OTGProTeeLink.h.

#include "LaunchMonitor/OTGProTeeLink.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/DateTime.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#include <thread>
#include <type_traits>

#if PLATFORM_WINDOWS
#define PROTEE_CDECL __cdecl
#else
#define PROTEE_CDECL
#endif

namespace
{
	constexpr double kMpsToMph = 2.2369362920544;

	enum EProTeeSimStatus : int32
	{
		ProTee_NotReady = 0,
		ProTee_ReadyForShot = 1,
		ProTee_ShotReceived = 2,
	};

	enum EProTeeHandedness : int32
	{
		ProTee_HandNone = 0,
		ProTee_HandRight = 1,
		ProTee_HandLeft = 2,
	};

	using FMsgCb = void (PROTEE_CDECL*)(const char*, int32);
	using FBallCb = void (PROTEE_CDECL*)(FProTeeBallData);
	using FClubCb = void (PROTEE_CDECL*)(FProTeeClubData);

	struct FProTeeApi
	{
		void* Handle = nullptr;
		FString LoadedPath;

		int32 (PROTEE_CDECL* Connect)(const char* Identifier) = nullptr;
		void (PROTEE_CDECL* Disconnect)() = nullptr;
		void (PROTEE_CDECL* UpdateGameData)(int32 Status, int32 CurrentClub, int32 CurrentHandedness, const char* PlayerName, const char* PlayerEmail) = nullptr;
		int32 (PROTEE_CDECL* RegisterMessageCallback)(FMsgCb Cb) = nullptr;
		void (PROTEE_CDECL* UnregisterMessageCallback)(int32 Id) = nullptr;
		int32 (PROTEE_CDECL* RegisterStatusUpdateCallback)(FMsgCb Cb) = nullptr;
		void (PROTEE_CDECL* UnregisterStatusUpdateCallback)(int32 Id) = nullptr;
		int32 (PROTEE_CDECL* RegisterBallDataCallback)(FBallCb Cb) = nullptr;
		void (PROTEE_CDECL* UnregisterBallDataCallback)(int32 Id) = nullptr;
		int32 (PROTEE_CDECL* RegisterClubDataCallback)(FClubCb Cb) = nullptr;
		void (PROTEE_CDECL* UnregisterClubDataCallback)(int32 Id) = nullptr;

		bool IsReady() const
		{
			return Handle && Connect && Disconnect && UpdateGameData
				&& RegisterMessageCallback && UnregisterMessageCallback
				&& RegisterStatusUpdateCallback && UnregisterStatusUpdateCallback
				&& RegisterBallDataCallback && UnregisterBallDataCallback
				&& RegisterClubDataCallback && UnregisterClubDataCallback;
		}
	};

	// Process-lifetime DLL table: .NET NativeAOT DLLs cannot be safely unloaded and reloaded in the same process
	FCriticalSection GApiLock;
	FProTeeApi GApi;

	// Active client guard for cdecl callbacks (no user-data pointer in SDK signatures)
	FCriticalSection GActiveLock;
	FOTGProTeeLinkClient* GActiveClient = nullptr;

	// The DLL has one connection: whose it is (FOTGProTeeConnect::Id, 0 none), held through Connect() and Disconnect()
	FCriticalSection GSessionLock;
	uint32 GSessionOwner = 0;
	std::atomic<uint32> GNextId { 0 };

	bool LoadApi(const FString& Path, FString& OutError)
	{
		FScopeLock L(&GApiLock);
		if (GApi.IsReady()) return true;
#if !PLATFORM_WINDOWS
		(void)Path;
		OutError = TEXT("ProTee Link (ProTeeConnector.dll) is only available on Windows");
		return false;
#else
		if (Path.IsEmpty() || !FPaths::FileExists(Path))
		{
			OutError = FString::Printf(TEXT("ProTeeConnector.dll not found. Place it in %s"), *FOTGProTeeLinkClient::DefaultDllFolder());
			return false;
		}
		void* H = FPlatformProcess::GetDllHandle(*Path);
		if (!H)
		{
			OutError = FString::Printf(TEXT("Could not load %s"), *Path);
			return false;
		}
		FProTeeApi A;
		A.Handle = H;
		A.LoadedPath = Path;
		auto Bind = [&](auto& Fn, const TCHAR* Name) -> bool {
			Fn = reinterpret_cast<std::remove_reference_t<decltype(Fn)>>(FPlatformProcess::GetDllExport(H, Name));
			if (!Fn) OutError = FString::Printf(TEXT("ProTeeConnector.dll is missing export '%s'"), Name);
			return Fn != nullptr;
		};
		const bool bOk = Bind(A.Connect, TEXT("Connect"))
			&& Bind(A.Disconnect, TEXT("Disconnect"))
			&& Bind(A.UpdateGameData, TEXT("UpdateGameData"))
			&& Bind(A.RegisterMessageCallback, TEXT("RegisterMessageCallback"))
			&& Bind(A.UnregisterMessageCallback, TEXT("UnregisterMessageCallback"))
			&& Bind(A.RegisterStatusUpdateCallback, TEXT("RegisterStatusUpdateCallback"))
			&& Bind(A.UnregisterStatusUpdateCallback, TEXT("UnregisterStatusUpdateCallback"))
			&& Bind(A.RegisterBallDataCallback, TEXT("RegisterBallDataCallback"))
			&& Bind(A.UnregisterBallDataCallback, TEXT("UnregisterBallDataCallback"))
			&& Bind(A.RegisterClubDataCallback, TEXT("RegisterClubDataCallback"))
			&& Bind(A.UnregisterClubDataCallback, TEXT("UnregisterClubDataCallback"));
		if (!bOk)
		{
			// (a bad/incomplete DLL that never initialized NativeAOT can be released; a loaded valid one stays open)
			FPlatformProcess::FreeDllHandle(H);
			return false;
		}
		GApi = A;
		return true;
#endif
	}

	TOptional<double> JsonNum(const TSharedPtr<FJsonObject>& O, const TCHAR* Key)
	{
		double V = 0;
		if (O && O->HasField(Key) && O->TryGetNumberField(Key, V) && FMath::IsFinite(V)) return V;
		return {};
	}
}

FString FOTGProTeeLinkClient::DefaultDllFolder()
{
	const FString Docs = FPlatformProcess::UserDir();
	const FString Old = FPaths::Combine(Docs, TEXT("OpenTeeGolf"));
	const FString Base = IFileManager::Get().DirectoryExists(*Old) ? Old : FPaths::Combine(Docs, TEXT("Big Splash Golf"));
	return FPaths::Combine(Base, TEXT("ProTeeLink"));
}

FString FOTGProTeeLinkClient::FindDll(const FString& OverridePath)
{
	if (!OverridePath.IsEmpty() && FPaths::FileExists(OverridePath)) return OverridePath;
	const FString Docs = FPlatformProcess::UserDir();
	const TArray<FString> Candidates = {
		FPaths::Combine(Docs, TEXT("Big Splash Golf/ProTeeLink/ProTeeConnector.dll")),
		FPaths::Combine(Docs, TEXT("OpenTeeGolf/ProTeeLink/ProTeeConnector.dll")),
		FPaths::Combine(FPaths::LaunchDir(), TEXT("ProTeeLink/ProTeeConnector.dll")),
		FPaths::Combine(FPaths::LaunchDir(), TEXT("bridges/ProTeeConnector.dll")),
		FPaths::Combine(FPaths::ProjectDir(), TEXT("ProTeeLink/ProTeeConnector.dll")),
		FPaths::Combine(FPaths::ProjectDir(), TEXT("../../ProTeeLink/ProTeeConnector.dll")),
	};
	for (const FString& P : Candidates)
		if (FPaths::FileExists(P)) return FPaths::ConvertRelativePathToFull(P);
	return FString();
}

int32 FOTGProTeeLinkClient::ClubEnum(const FString& Club)
{
	const FString C = Club.ToUpper();
	if (C == TEXT("PT")) return 1;
	if (C == TEXT("I2")) return 2;
	if (C == TEXT("I3")) return 3;
	if (C == TEXT("I4")) return 4;
	if (C == TEXT("I5")) return 5;
	if (C == TEXT("I6")) return 6;
	if (C == TEXT("I7")) return 7;
	if (C == TEXT("I8")) return 8;
	if (C == TEXT("I9")) return 9;
	if (C == TEXT("PW")) return 10;
	if (C == TEXT("LW")) return 11;
	if (C == TEXT("GW") || C == TEXT("AW")) return 12;
	if (C == TEXT("SW")) return 13;
	if (C == TEXT("H2")) return 14;
	if (C == TEXT("H3")) return 15;
	if (C == TEXT("H4")) return 16;
	if (C == TEXT("H5")) return 17;
	if (C == TEXT("H6")) return 18;
	if (C == TEXT("H7")) return 19;
	if (C == TEXT("H8")) return 20;
	if (C == TEXT("H9")) return 21;
	if (C == TEXT("W2")) return 22;
	if (C == TEXT("W3")) return 23;
	if (C == TEXT("W4")) return 24;
	if (C == TEXT("W5")) return 25;
	if (C == TEXT("W6")) return 26;
	if (C == TEXT("W7")) return 27;
	if (C == TEXT("W8")) return 28;
	if (C == TEXT("W9")) return 29;
	if (C == TEXT("DR") || C == TEXT("MD")) return 30;
	return 0;
}

FOTGProTeeLinkClient::FOTGProTeeLinkClient(TSharedRef<FOTGLMOutbox> InOut, const FString& InDllOverride, const FString& InLogPath)
	: Out(InOut), DllOverride(InDllOverride), LogPath(InLogPath)
{
}

FOTGProTeeLinkClient::~FOTGProTeeLinkClient()
{
	Stop();
}

void FOTGProTeeLinkClient::Log(const FString& Line)
{
	FScopeLock L(&LogLock);
	if (!LogFile || LogFile->TotalSize() > 5000000) return;
	const FTCHARToUTF8 U(*(FDateTime::Now().ToString(TEXT("%H:%M:%S.%s ")) + Line + TEXT("\n")));
	LogFile->Serialize((void*)U.Get(), U.Length());
	LogFile->Flush();
}

bool FOTGProTeeLinkClient::Start()
{
	if (bActive) return true;
	if (!LogPath.IsEmpty())
	{
		FScopeLock L(&LogLock);
		LogFile.Reset(IFileManager::Get().CreateFileWriter(*LogPath, FILEWRITE_AllowRead));
	}
	Log(FString::Printf(TEXT("Big Splash Golf ProTee Link log, %s"), *FDateTime::Now().ToString(TEXT("%Y-%m-%d"))));

	const FString DllPath = FindDll(DllOverride);
	FString Err;
	if (!LoadApi(DllPath, Err))
	{
		Log(TEXT("DLL error: ") + Err);
		UE_LOG(LogOTGLM, Warning, TEXT("ProTee Link: %s"), *Err);
		Out->Update([&](FOTGLMDeviceState& D) {
			D.bConnected = false;
			D.Ready = 0;
			D.State = TEXT("error");
			D.Text = TEXT("ProTeeConnector.dll not found");
			D.Error = Err;
			D.Device = TEXT("ProTee VX");
		});
		return false;
	}

	{
		FScopeLock L(&GActiveLock);
		GActiveClient = this;
	}
	MsgHandle = GApi.RegisterMessageCallback(&FOTGProTeeLinkClient::StaticMessage);
	StatusHandle = GApi.RegisterStatusUpdateCallback(&FOTGProTeeLinkClient::StaticStatusUpdate);
	BallHandle = GApi.RegisterBallDataCallback(&FOTGProTeeLinkClient::StaticBallData);
	ClubHandle = GApi.RegisterClubDataCallback(&FOTGProTeeLinkClient::StaticClubData);

	bStopping = false;
	bActive = true;
	bConnected = false;
	bGameStateDirty = true;
	bShotReceivedPending = false;
	ClearReconnect();
	Retries = 0;
	Connecting = MakeShared<FOTGProTeeConnect, ESPMode::ThreadSafe>();
	Connecting->Client = this;
	Connecting->Id = ++GNextId;

	Log(FString::Printf(TEXT("Loaded %s (handles msg=%d status=%d ball=%d club=%d)"), *GApi.LoadedPath, MsgHandle, StatusHandle, BallHandle, ClubHandle));
	Out->Update([](FOTGLMDeviceState& D) {
		D.bConnected = false;
		D.Ready = 0;
		D.State = TEXT("connecting");
		D.Text = TEXT("Waiting for ProTee Labs (ProTee Link)...");
		D.Error.Reset();
		D.Device = TEXT("ProTee VX");
	});

	LaunchConnect(false);
	return true;
}

void FOTGProTeeLinkClient::ScheduleReconnect()
{
	FScopeLock L(&ReconnectLock);
	if (bStopping.load()) return;
	// 5 s, then twice as long each time, up to a minute: each try asks ProTee's server to check the game
	NextReconnectAt = FPlatformTime::Seconds() + FMath::Min(60.0, 5.0 * (1 << FMath::Min(Retries, 4)));
	bReconnectNeeded = true;
}

void FOTGProTeeLinkClient::ClearReconnect()
{
	FScopeLock L(&ReconnectLock);
	bReconnectNeeded = false;
	NextReconnectAt = 0;
}

void FOTGProTeeLinkClient::Connected()
{
	FScopeLock L(&ReconnectLock);
	bReconnectNeeded = false;
	NextReconnectAt = 0;
	Retries = 0;
}

void FOTGProTeeLinkClient::LaunchConnect(bool bReconnect)
{
	const TSharedRef<FOTGProTeeConnect, ESPMode::ThreadSafe> Job = Connecting.ToSharedRef();
	{
		FScopeLock L(&Job->Lock);
		Job->bInFlight = true;
	}
	std::thread([Job, bReconnect]() { RunConnect(Job, bReconnect); }).detach();
}

void FOTGProTeeLinkClient::RunConnect(const TSharedRef<FOTGProTeeConnect, ESPMode::ThreadSafe>& Job, bool bReconnect)
{
	// (one at a time: a client started while a stopped one's Connect() is still going waits here for it)
	FScopeLock Session(&GSessionLock);
	auto Cancelled = [&Job]() { FScopeLock L(&Job->Lock); return Job->bCancelled; };
	if (!Cancelled())
	{
		if (GSessionOwner != 0) GApi.Disconnect();
		GSessionOwner = Job->Id;
		{
			FScopeLock L(&Job->Lock);
			// (that Disconnect() can report itself as a lost connection: it's being connected right now)
			if (!Job->bCancelled) Job->Client->ClearReconnect();
		}
		const int32 Rc = GApi.Connect("Big Splash Golf");
		FScopeLock L(&Job->Lock);
		if (!Job->bCancelled)
		{
			Job->Client->Log(FString::Printf(TEXT("%s(\"Big Splash Golf\") -> %d"), bReconnect ? TEXT("Reconnect") : TEXT("Connect"), Rc));
			if (Rc != 0) Job->Client->ScheduleReconnect();
			Job->bInFlight = false;
			return;
		}
	}
	// Stopped meanwhile: Stop() left the disconnecting to this thread
	if (GSessionOwner == Job->Id)
	{
		GApi.Disconnect();
		GSessionOwner = 0;
	}
}

void FOTGProTeeLinkClient::Stop()
{
	if (!bActive) return;
	bStopping = true;
	bActive = false;
	bConnected = false;
	ClearReconnect();

	if (GApi.IsReady())
	{
		if (MsgHandle >= 0) { GApi.UnregisterMessageCallback(MsgHandle); MsgHandle = -1; }
		if (StatusHandle >= 0) { GApi.UnregisterStatusUpdateCallback(StatusHandle); StatusHandle = -1; }
		if (BallHandle >= 0) { GApi.UnregisterBallDataCallback(BallHandle); BallHandle = -1; }
		if (ClubHandle >= 0) { GApi.UnregisterClubDataCallback(ClubHandle); ClubHandle = -1; }
	}
	{
		FScopeLock L(&GActiveLock);
		if (GActiveClient == this) GActiveClient = nullptr;
	}
	// A Connect() still going can take as long as the network does, so it isn't waited for here: its own
	// thread disconnects when it returns, and no longer touches this object
	bool bInFlight = false;
	{
		FScopeLock L(&Connecting->Lock);
		Connecting->bCancelled = true;
		Connecting->Client = nullptr;
		bInFlight = Connecting->bInFlight;
	}
	if (bInFlight) Log(TEXT("Stopped while connecting"));
	else
	{
		FScopeLock Session(&GSessionLock);
		if (GSessionOwner == Connecting->Id)
		{
			GApi.Disconnect();
			GSessionOwner = 0;
		}
		Log(TEXT("Disconnected"));
	}
	Connecting.Reset();
	Out->Update([](FOTGLMDeviceState& D) {
		D.bConnected = false;
		D.Ready = 0;
		D.State = TEXT("off");
		D.Text = TEXT("disconnected");
		D.BallOffsetRightM = NAN; D.BallOffsetForwardM = NAN; D.BallOffsetUpM = NAN;
	});
	{
		FScopeLock L(&LogLock);
		if (LogFile) { LogFile->Close(); LogFile.Reset(); }
	}
}

void FOTGProTeeLinkClient::SetGameState(bool bReadyForShot, const FString& Club, const FString& Handed)
{
	if (bWantReady == bReadyForShot && ClubCode == Club && HandedCode == Handed) return;
	bWantReady = bReadyForShot;
	ClubCode = Club;
	HandedCode = Handed;
	bGameStateDirty = true;
	if (bActive && bConnected)
	{
		SendGameData(bWantReady ? ProTee_ReadyForShot : ProTee_NotReady);
		bGameStateDirty = false;
	}
}

void FOTGProTeeLinkClient::SendGameData(int32 SimStatus)
{
	if (!bActive || !GApi.IsReady()) return;
	const int32 Club = ClubEnum(ClubCode);
	const int32 Hand = HandedCode == TEXT("LH") ? ProTee_HandLeft : ProTee_HandRight;
	GApi.UpdateGameData(SimStatus, Club, Hand, "", "");
	Log(FString::Printf(TEXT("game -> Labs UpdateGameData(status=%d, club=%s[%d], hand=%s[%d])"), SimStatus, *ClubCode, Club, *HandedCode, Hand));
}

void FOTGProTeeLinkClient::Tick(double Now)
{
	if (!bActive || !GApi.IsReady()) return;

	if (bShotReceivedPending.exchange(false))
	{
		SendGameData(ProTee_ShotReceived);
	}
	const FOTGLMDeviceState St = Out->Read();
	if (St.bConnected && !bConnected)
	{
		bConnected = true;
		bGameStateDirty = true;
	}
	else if (!St.bConnected && bConnected)
	{
		bConnected = false;
	}
	if (bConnected && bGameStateDirty)
	{
		SendGameData(bWantReady ? ProTee_ReadyForShot : ProTee_NotReady);
		bGameStateDirty = false;
	}
	bool bDue = false, bInFlight = false;
	{
		FScopeLock L(&Connecting->Lock);
		bInFlight = Connecting->bInFlight;
	}
	if (!bInFlight)
	{
		FScopeLock L(&ReconnectLock);
		if (bReconnectNeeded && Now >= NextReconnectAt)
		{
			bReconnectNeeded = false;
			Retries++;
			bDue = true;
		}
	}
	if (bDue)
	{
		LaunchConnect(true);
	}
}

// ------------------------------------------------------------------ SDK callbacks (background threads)

void FOTGProTeeLinkClient::StaticMessage(const char* Data, int32 Length)
{
	FScopeLock L(&GActiveLock);
	if (GActiveClient) GActiveClient->HandleMessage(Data, Length, false);
}

void FOTGProTeeLinkClient::StaticStatusUpdate(const char* Data, int32 Length)
{
	FScopeLock L(&GActiveLock);
	if (GActiveClient) GActiveClient->HandleMessage(Data, Length, true);
}

void FOTGProTeeLinkClient::StaticBallData(FProTeeBallData Data)
{
	FScopeLock L(&GActiveLock);
	if (GActiveClient) GActiveClient->HandleBallData(Data);
}

void FOTGProTeeLinkClient::StaticClubData(FProTeeClubData Data)
{
	FScopeLock L(&GActiveLock);
	if (GActiveClient) GActiveClient->HandleClubData(Data);
}

void FOTGProTeeLinkClient::HandleMessage(const char* Data, int32 Length, bool bStatusUpdate)
{
	if (!Data || Length <= 0) return;
	const FUTF8ToTCHAR Conv(reinterpret_cast<const UTF8CHAR*>(Data), Length);
	const FString Json(Conv.Length(), Conv.Get());

	// Deduplicate repeated identical status updates in the log
	{
		FScopeLock L(&LogLock);
		if (Json == LastStatusLog) { StatusRepeats++; }
		else
		{
			if (StatusRepeats > 0 && LogFile && LogFile->TotalSize() <= 5000000)
			{
				const FTCHARToUTF8 Rep(*(FDateTime::Now().ToString(TEXT("%H:%M:%S.%s ")) + FString::Printf(TEXT("  (and %d more the same)\n"), StatusRepeats)));
				LogFile->Serialize((void*)Rep.Get(), Rep.Length());
			}
			StatusRepeats = 0;
			LastStatusLog = Json;
			if (LogFile && LogFile->TotalSize() <= 5000000)
			{
				const FTCHARToUTF8 U(*(FDateTime::Now().ToString(TEXT("%H:%M:%S.%s ")) + FString(bStatusUpdate ? TEXT("status -> ") : TEXT("msg -> ")) + Json + TEXT("\n")));
				LogFile->Serialize((void*)U.Get(), U.Length());
				LogFile->Flush();
			}
		}
	}

	TSharedPtr<FJsonObject> Msg;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Msg) || !Msg)
	{
		// Real ProTeeConnector.dll sends plain-text connector state strings on StatusUpdateCallback
		// (e.g. "VALIDATING", "WAITING FOR CONNECTION", "CONNECTING", "CONNECTED", "READY FOR SHOT",
		// "NOT READY", "DISCONNECTED", "CONNECT_ERROR", "VALIDATION FAILED", "INVALID IDENTIFIER").
		const FString Raw = Json.TrimStartAndEnd();
		const FString Up = Raw.ToUpper();
		if (Up.IsEmpty()) return;

		bool bScheduleReconnect = false;
		bool bNowConnected = false;
		Out->Update([&](FOTGLMDeviceState& D) {
			D.Device = TEXT("ProTee VX");
			D.LastText = Raw;
			if (Up == TEXT("READY FOR SHOT"))
			{
				D.bConnected = true;
				D.Ready = 1;
				D.State = TEXT("ready");
				D.Text = TEXT("ready");
				D.Error.Reset();
				bNowConnected = true;
			}
			else if (Up == TEXT("NOT READY"))
			{
				D.bConnected = true;
				D.Ready = 0;
				D.State = TEXT("connected");
				D.Text = TEXT("connected, not ready");
				D.Error.Reset();
				D.BallOffsetRightM = NAN; D.BallOffsetForwardM = NAN; D.BallOffsetUpM = NAN;
				bNowConnected = true;
			}
			else if (Up == TEXT("CONNECTED"))
			{
				D.bConnected = true;
				D.State = D.Ready == 1 ? TEXT("ready") : TEXT("connected");
				D.Text = D.Ready == 1 ? TEXT("ready") : TEXT("connected, not ready");
				D.Error.Reset();
				bNowConnected = true;
			}
			else if (Up == TEXT("VALIDATING") || Up == TEXT("WAITING FOR CONNECTION") || Up == TEXT("CONNECTING"))
			{
				D.bConnected = false;
				D.Ready = 0;
				D.State = TEXT("connecting");
				D.Text = Up == TEXT("VALIDATING") ? TEXT("Validating ProTee Link...")
					: Up == TEXT("CONNECTING") ? TEXT("Connecting to ProTee Labs...")
					: TEXT("Waiting for ProTee Labs (ProTee Link)...");
				D.Error.Reset();
				D.BallOffsetRightM = NAN; D.BallOffsetForwardM = NAN; D.BallOffsetUpM = NAN;
			}
			else if (Up.Contains(TEXT("VALIDATION FAILED")) || Up.Contains(TEXT("INVALID IDENTIFIER")))
			{
				D.bConnected = false;
				D.Ready = 0;
				D.State = TEXT("error");
				D.Text = Raw;
				D.Error = FString::Printf(TEXT("ProTee Link %s"), *Raw);
				D.BallOffsetRightM = NAN; D.BallOffsetForwardM = NAN; D.BallOffsetUpM = NAN;
			}
			else if (Up.Contains(TEXT("DISCONNECT")) || Up.Contains(TEXT("ERROR")) || Up.Contains(TEXT("FAIL")))
			{
				D.bConnected = false;
				D.Ready = 0;
				D.State = TEXT("connecting");
				D.Text = TEXT("Waiting for ProTee Labs (ProTee Link)...");
				D.BallOffsetRightM = NAN; D.BallOffsetForwardM = NAN; D.BallOffsetUpM = NAN;
				bScheduleReconnect = true;
			}
		});
		if (bNowConnected) Connected();
		else if (bScheduleReconnect) ScheduleReconnect();
		return;
	}

	FString Type, Text;
	Msg->TryGetStringField(TEXT("messageType"), Type);
	Msg->TryGetStringField(TEXT("message"), Text);
	bool bReady = false;
	const bool bHasReady = Msg->TryGetBoolField(TEXT("launchMonitorIsReadyForShot"), bReady);
	const TOptional<double> RightM = JsonNum(Msg, TEXT("ballOffsetRight"));
	const TOptional<double> ForwardM = JsonNum(Msg, TEXT("ballOffsetForward"));
	const TOptional<double> UpM = JsonNum(Msg, TEXT("ballOffsetUp"));

	const FString Low = Text.ToLower();
	const bool bLost = !bReady && (Low.Contains(TEXT("disconnect")) || Low.Contains(TEXT("closed")) || Low.Contains(TEXT("lost")) || Low.Contains(TEXT("failed")));

	bool bNowConnected = false;
	Out->Update([&](FOTGLMDeviceState& D) {
		D.Device = TEXT("ProTee VX");
		if (!Text.IsEmpty()) D.LastText = Text;
		if (bLost)
		{
			D.bConnected = false;
			D.Ready = 0;
			D.State = TEXT("connecting");
			D.Text = TEXT("Waiting for ProTee Labs (ProTee Link)...");
			D.BallOffsetRightM = NAN; D.BallOffsetForwardM = NAN; D.BallOffsetUpM = NAN;
		}
		else if (bStatusUpdate || bHasReady || Type.Equals(TEXT("StatusUpdate"), ESearchCase::IgnoreCase))
		{
			D.bConnected = true;
			bNowConnected = true;
			D.Ready = bReady ? 1 : 0;
			D.State = bReady ? TEXT("ready") : TEXT("connected");
			D.Text = bReady ? TEXT("ready") : TEXT("connected, not ready");
			D.Error.Reset();
			if (bReady && RightM.IsSet() && ForwardM.IsSet() && UpM.IsSet())
			{
				D.BallOffsetRightM = *RightM;
				D.BallOffsetForwardM = *ForwardM;
				D.BallOffsetUpM = *UpM;
			}
			else if (!bReady)
			{
				D.BallOffsetRightM = NAN; D.BallOffsetForwardM = NAN; D.BallOffsetUpM = NAN;
			}
		}
	});
	if (bLost) ScheduleReconnect();
	else if (bNowConnected) Connected();
}

void FOTGProTeeLinkClient::HandleBallData(const FProTeeBallData& Raw)
{
	Log(FString::Printf(TEXT("ball #%d raw: speed=%.3f m/s, vla=%.2f, hla=%.2f, total=%.0f, axis=%.2f, back=%.0f, side=%.0f"),
		Raw.ShotNumber, Raw.BallSpeed, Raw.LaunchAngle, Raw.LaunchDirection, Raw.TotalSpin, Raw.SpinAxis, Raw.BackSpin, Raw.SideSpin));

	if (!FMath::IsFinite(Raw.BallSpeed) || Raw.BallSpeed <= 0) return;

	FOTGBallData D;
	D.Speed = Raw.BallSpeed * kMpsToMph;
	D.VLA = Raw.LaunchAngle;
	D.HLA = Raw.LaunchDirection;
	D.TotalSpin = Raw.TotalSpin;
	D.SpinAxis = Raw.SpinAxis;
	D.BackSpin = Raw.BackSpin;
	D.SideSpin = Raw.SideSpin;

	const FOTGShot S = OTGToShot(D, TEXT("proteelink"), TEXT("ProTee VX"), Raw.ShotNumber);
	if (S.SpeedMph <= 0) return;

	{
		FScopeLock L(&ShotLock);
		const FString Key = FString::Printf(TEXT("%d|%.2f|%.2f|%.2f"), S.ShotNumber, S.SpeedMph, S.VLA, S.HLA);
		const double Now = FPlatformTime::Seconds();
		if (Key == LastKey && Now - LastKeyAt < 5.0)
		{
			Log(TEXT("  (duplicate ball data ignored)"));
			return;
		}
		LastKey = Key;
		LastKeyAt = Now;
		LastShotNumber = S.ShotNumber;
		LastBallSpeedMph = S.SpeedMph;
	}

	bShotReceivedPending = true;
	Out->Shot(S);
	Log(FString::Printf(TEXT("  -> shot #%d: %s"), S.ShotNumber, *OTGShotLine(S)));
}

void FOTGProTeeLinkClient::HandleClubData(const FProTeeClubData& Raw)
{
	Log(FString::Printf(TEXT("club #%d raw: speed=%.3f m/s, face=%.2f, path=%.2f, aoa=%.2f, loft=%.2f, lie=%.2f, impact=(%.4f, %.4f) m"),
		Raw.ShotNumber, Raw.ClubSpeed, Raw.FaceAngle, Raw.SwingPath, Raw.AttackAngle, Raw.DynamicLoft, Raw.Lie, Raw.HorizontalImpactPoint, Raw.VerticalImpactPoint));

	FOTGClubData C;
	C.bValid = true;
	C.SpeedMph = FMath::IsFinite(Raw.ClubSpeed) && Raw.ClubSpeed > 0 ? Raw.ClubSpeed * kMpsToMph : NAN;
	// Live ProTee VX + ProTee Labs 1.12.26.0 outputs standard golf signs (+ right / - left, matching HLA & SpinAxis),
	// despite ProTeeLinkReference.pdf p. 13 describing them inverted.
	C.FaceToTarget = FMath::IsFinite(Raw.FaceAngle) ? Raw.FaceAngle : NAN;
	C.Path = FMath::IsFinite(Raw.SwingPath) ? Raw.SwingPath : NAN;
	C.AngleOfAttack = FMath::IsFinite(Raw.AttackAngle) ? Raw.AttackAngle : NAN;
	C.Loft = FMath::IsFinite(Raw.DynamicLoft) ? Raw.DynamicLoft : NAN;
	C.DynamicLie = FMath::IsFinite(Raw.Lie) ? Raw.Lie : NAN;
	C.ImpactHorizontalMm = FMath::IsFinite(Raw.HorizontalImpactPoint) ? Raw.HorizontalImpactPoint * 1000.0 : NAN;
	C.ImpactVerticalMm = FMath::IsFinite(Raw.VerticalImpactPoint) ? Raw.VerticalImpactPoint * 1000.0 : NAN;

	{
		FScopeLock L(&ShotLock);
		if (Raw.ShotNumber == LastShotNumber && FMath::IsFinite(LastBallSpeedMph) && FMath::IsFinite(C.SpeedMph) && C.SpeedMph > 1.0)
			C.SmashFactor = LastBallSpeedMph / C.SpeedMph;
	}

	FOTGClubDataUpdate U;
	U.Source = TEXT("proteelink");
	U.ShotNumber = Raw.ShotNumber;
	U.Club = C;
	Out->ClubUpdate(U);
}
