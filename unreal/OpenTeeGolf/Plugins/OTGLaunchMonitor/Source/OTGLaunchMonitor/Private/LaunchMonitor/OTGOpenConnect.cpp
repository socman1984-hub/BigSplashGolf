// See OTGOpenConnect.h (server.js, "OpenConnect (TCP 921)").

#include "OTGOpenConnect.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "HAL/RunnableThread.h"
#include "IPAddress.h"
#include "Misc/DateTime.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Sockets.h"
#include "SocketSubsystem.h"

namespace
{
	TOptional<double> Num(const TSharedPtr<FJsonObject>& O, const TCHAR* Key)
	{
		double V;
		if (O && O->HasField(Key) && O->TryGetNumberField(Key, V)) return V;
		// (numbers sent as text)
		FString S;
		if (O && O->TryGetStringField(Key, S) && S.IsNumeric()) return FCString::Atod(*S);
		return {};
	}
	FString Escape(const FString& S) { return S.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\"")); }
}

FOTGOpenConnectServer::FOTGOpenConnectServer(int32 InPort, TSharedRef<FOTGLMOutbox> InOut)
	: Port(InPort), Out(InOut)
{
	Thread = FRunnableThread::Create(this, TEXT("OTG OpenConnect"), 0, TPri_Normal);
}

FOTGOpenConnectServer::~FOTGOpenConnectServer()
{
	if (Thread)
	{
		Thread->Kill(true);
		delete Thread;
	}
	FlushRepeats();
	if (LogFile) LogFile->Close();
}

void FOTGOpenConnectServer::SetPlayer(const FString& InHanded, const FString& InClub, double InDistance)
{
	FScopeLock L(&PlayerLock);
	Handed = InHanded;
	Club = ClubCode(InClub);
	Distance = InDistance;
	bPlayerChanged = true;
}

void FOTGOpenConnectServer::SetInfo(const FString& Json)
{
	FScopeLock L(&PlayerLock);
	if (Json == Info && !bInfoAgain) return;
	bInfoAgain = false;
	Info = Json;
	bInfoChanged = true;
}

void FOTGOpenConnectServer::SendResult(const FString& Json)
{
	FScopeLock L(&PlayerLock);
	Results.Enqueue(Json);
	bInfoAgain = true;
}

FString FOTGOpenConnectServer::InfoJson()
{
	{
		FScopeLock L(&PlayerLock);
		if (!Info.IsEmpty()) return Info;
	}
	return PlayerJson(false);
}

FString FOTGOpenConnectServer::PlayerJson(bool bOgs)
{
	FScopeLock L(&PlayerLock);
	if (bOgs)
	{
		// OpenGolfSim's club ids put the number first (W3 -> 3W, H4 -> 4H, I7 -> 7I); DR, PW..LW, PT as they are.
		// (distance: OpenGolfSim's is the club's, in metres; the game's nearest is the distance to the target)
		FString Id = Club;
		if (Id.Len() == 2 && (Id[0] == 'W' || Id[0] == 'H' || Id[0] == 'I') && FChar::IsDigit(Id[1])) Id = FString::Printf(TEXT("%c%c"), Id[1], Id[0]);
		return FString::Printf(TEXT("{\"type\":\"player\",\"data\":{\"playerId\":\"1\",\"handed\":\"%s\",\"club\":{\"name\":\"%s\",\"id\":\"%s\",\"distance\":%g,\"handedness\":\"%s\"}}}\n"),
			*Escape(Handed), *Escape(Id), *Escape(Id), FMath::RoundToDouble(Distance * 0.9144 * 10) / 10, *Escape(Handed));
	}
	return FString::Printf(TEXT("{\"Code\":201,\"Message\":\"Player Information\",\"Player\":{\"Handed\":\"%s\",\"Club\":\"%s\",\"DistanceToTarget\":%g}}"),
		*Escape(Handed), *Escape(Club), Distance);
}

// One listening socket, on every address or on 127.0.0.1 only; null (and the reason reported) if it can't
FSocket* FOTGOpenConnectServer::Open(bool bLoopback)
{
	ISocketSubsystem* SS = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	TSharedRef<FInternetAddr> Addr = SS->CreateInternetAddr();
	if (bLoopback) Addr->SetLoopbackAddress();
	else Addr->SetAnyAddress();
	Addr->SetPort(Port);
	FSocket* S = SS->CreateSocket(NAME_Stream, TEXT("OTG OpenConnect"), Addr->GetProtocolType());
	if (!S) return nullptr;
	// (no address reuse: a second program on the port must fail here, not share it)
	if (!S->Bind(*Addr) || !S->Listen(8))
	{
		const ESocketErrors E = SS->GetLastErrorCode();
		S->Close();
		SS->DestroySocket(S);
		const bool bTaken = E == SE_EADDRINUSE || E == SE_EACCES;   // (EACCES: the other program holds it for itself alone)
		const FString Why = bTaken ? FString::Printf(TEXT("Port %d is in use by another program"), Port)
			: FString::Printf(TEXT("Can't listen on port %d: %s"), Port, SS->GetSocketError(E));
		bool bNew = false;
		Out->Update([&](FOTGLMDeviceState& D) { bNew = D.PortError != Why; D.PortError = Why; });
		if (bNew)
		{
			Log(Why);
			if (bTaken) { UE_LOG(LogOTGLM, Warning, TEXT("Port %d is already in use. Close any other simulator or connector using it so Big Splash Golf can receive shots through OpenConnect."), Port); }
			else { UE_LOG(LogOTGLM, Warning, TEXT("%s"), *Why); }
		}
		return nullptr;
	}
	S->SetNonBlocking(true);
	return S;
}

bool FOTGOpenConnectServer::Listen()
{
	// Windows lets another program listen on 127.0.0.1 at a port held here on every address, and sends it
	// everything from this PC: a simulator's connector took VTrack's shots that way, with no error on
	// either side. So hold 127.0.0.1 too. (Elsewhere every address already covers it, and a second would fail.)
#if PLATFORM_WINDOWS
	const bool Kinds[] = { true, false };
#else
	const bool Kinds[] = { false };
#endif
	for (const bool bLoopback : Kinds)
	{
		FSocket* S = Open(bLoopback);
		if (!S) { CloseListeners(); return false; }
		Listeners.Add(S);
	}
	Out->Update([](FOTGLMDeviceState& D) { D.PortError.Reset(); });
	UE_LOG(LogOTGLM, Display, TEXT("OpenConnect listener on port %d (point FS Golf here)"), Port);
	Log(FString::Printf(TEXT("listening on port %d"), Port));
	return true;
}

void FOTGOpenConnectServer::CloseListeners()
{
	for (FSocket* S : Listeners) { S->Close(); ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->DestroySocket(S); }
	Listeners.Reset();
}

void FOTGOpenConnectServer::Publish()
{
	Out->Update([&](FOTGLMDeviceState& D) {
		D.Clients = Clients.Num();
		D.bConnected = Clients.Num() > 0;
		D.Ready = Clients.Num() > 0 && bReady ? 1 : 0;
		D.Device = Device;
		D.State = Clients.Num() ? TEXT("connected") : TEXT("waiting");
	});
}

uint32 FOTGOpenConnectServer::Run()
{
	ISocketSubsystem* SS = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	double NextTry = 0;
	LogFile.Reset(IFileManager::Get().CreateFileWriter(*FPaths::Combine(FPaths::ProjectLogDir(), TEXT("port921-log.txt")), FILEWRITE_AllowRead));
	Log(FString::Printf(TEXT("Big Splash Golf port %d log (FS Golf, rela, the MLM2PRO Connector, VX Connector, the R50 Connector), %s"), Port, *FDateTime::Now().ToString(TEXT("%Y-%m-%d"))));
	Publish();
	while (bRunning)
	{
		// (keeps trying, so closing the other program is enough)
		if (!Listeners.Num() && FPlatformTime::Seconds() >= NextTry && !Listen()) NextTry = FPlatformTime::Seconds() + 5;
		for (FSocket* Listener : Listeners)
		{
			bool bPending = false;
			while (Listener->HasPendingConnection(bPending) && bPending)
			{
				TSharedRef<FInternetAddr> From = SS->CreateInternetAddr();
				FSocket* C = Listener->Accept(*From, TEXT("OTG OpenConnect client"));
				if (!C) break;
				C->SetNonBlocking(true);
				C->SetNoDelay(true);
				FClient& Cl = Clients.AddDefaulted_GetRef();
				Cl.Sock = C;
				Cl.Addr = From->ToString(true);
				UE_LOG(LogOTGLM, Display, TEXT("Launch monitor connected from %s"), *Cl.Addr);
				FlushRepeats();
				Log(FString::Printf(TEXT("%s connected"), *Cl.Addr));
				SendJson(Cl, PlayerJson(false));   // (its dialect isn't known until it speaks)
				Publish();
			}
		}
		if (bPlayerChanged)
		{
			bPlayerChanged = false;
			const FString P = PlayerJson(false), Ogs = PlayerJson(true);
			for (FClient& C : Clients) if (!C.bExtended) SendJson(C, C.bOgs ? Ogs : P);
		}
		// (a ball's result before the next stroke's information)
		for (FString R; Results.Dequeue(R); )
			for (FClient& C : Clients) if (C.bExtended) SendJson(C, R);
		if (bInfoChanged)
		{
			bInfoChanged = false;
			const FString P = InfoJson();
			for (FClient& C : Clients) if (C.bExtended) SendJson(C, P);
		}
		for (int32 i = Clients.Num() - 1; i >= 0; i--)
		{
			Read(Clients[i]);
			if (!Clients[i].Sock)
			{
				UE_LOG(LogOTGLM, Display, TEXT("Launch monitor disconnected (%s)"), *Clients[i].Addr);
				FlushRepeats();
				Log(FString::Printf(TEXT("%s disconnected"), *Clients[i].Addr));
				Clients.RemoveAt(i);
				Publish();
			}
		}
		FPlatformProcess::Sleep(0.01f);
	}
	for (FClient& C : Clients) if (C.Sock) { C.Sock->Close(); SS->DestroySocket(C.Sock); }
	Clients.Reset();
	CloseListeners();
	return 0;
}

void FOTGOpenConnectServer::Read(FClient& C)
{
	uint8 Buf[8192];
	for (;;)
	{
		int32 N = 0;
		if (!C.Sock->Recv(Buf, sizeof(Buf), N))
		{
			C.Sock->Close();
			ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->DestroySocket(C.Sock);
			C.Sock = nullptr;
			return;
		}
		if (N <= 0) break;
		C.Buf.Append(Buf, N);
	}
	// Messages arrive as back-to-back JSON objects with no delimiter; split on balanced braces
	int32 Depth = 0, Start = -1, Consumed = 0;
	bool bStr = false, bEsc = false;
	for (int32 i = 0; i < C.Buf.Num(); i++)
	{
		const uint8 Ch = C.Buf[i];
		if (bStr)
		{
			if (bEsc) bEsc = false;
			else if (Ch == '\\') bEsc = true;
			else if (Ch == '"') bStr = false;
			continue;
		}
		if (Ch == '"') bStr = true;
		else if (Ch == '{') { if (Depth++ == 0) Start = i; }
		else if (Ch == '}' && Depth > 0 && --Depth == 0)
		{
			const FUTF8ToTCHAR Text((const UTF8CHAR*)(C.Buf.GetData() + Start), i + 1 - Start);
			Consumed = i + 1;
			Handle(C, FString(Text.Length(), Text.Get()));
			if (!C.Sock) return;
		}
	}
	C.Buf.RemoveAt(0, Consumed);
	if (Depth == 0)
	{
		int32 Brace = C.Buf.Find('{');
		C.Buf.RemoveAt(0, Brace == INDEX_NONE ? C.Buf.Num() : Brace);
	}
	if (C.Buf.Num() > 1000000) C.Buf.Reset();
}

void FOTGOpenConnectServer::Log(const FString& Line)
{
	if (!LogFile || LogFile->TotalSize() > 5000000) return;
	const FTCHARToUTF8 U(*(FDateTime::Now().ToString(TEXT("%H:%M:%S.%s ")) + Line + TEXT("\n")));
	LogFile->Serialize((void*)U.Get(), U.Length());
	LogFile->Flush();
}

void FOTGOpenConnectServer::FlushRepeats()
{
	if (Repeats > 0) Log(FString::Printf(TEXT("  (and %d more the same)"), Repeats));
	Repeats = 0;
}

// (a connector's heartbeat every second or so: logged once, then counted until something changes)
void FOTGOpenConnectServer::LogIn(const FClient& C, const FString& Json)
{
	const FString Line = C.Addr + TEXT(" -> game ") + Json;
	if (Line == LastIn) { Repeats++; return; }
	FlushRepeats();
	LastIn = Line;
	Log(Line);
}

void FOTGOpenConnectServer::SendJson(FClient& C, const FString& Json)
{
	if (!C.Sock) return;
	// (the game's answers to heartbeats aren't logged: one per heartbeat, always the same)
	if (!Json.Contains(TEXT("Heartbeat received"))) { FlushRepeats(); LastIn.Reset(); Log(TEXT("game -> ") + C.Addr + TEXT(" ") + Json.TrimEnd()); }
	const FTCHARToUTF8 U(*Json);
	int32 Sent = 0;
	C.Sock->Send((const uint8*)U.Get(), U.Length(), Sent);
}

void FOTGOpenConnectServer::Handle(FClient& C, const FString& Json)
{
	LogIn(C, Json);
	TSharedPtr<FJsonObject> Msg;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Msg) || !Msg)
	{
		Log(TEXT("  (not JSON the game can read)"));
		UE_LOG(LogOTGLM, Warning, TEXT("Bad JSON from launch monitor"));
		return;
	}
	FString Id;
	if (Msg->TryGetStringField(TEXT("DeviceID"), Id) && !Id.IsEmpty() && Id != Device) { Device = Id; Publish(); }
	// OpenGolfSim's own messages (rela set to "OpenGolfSim"): {"type":"device",
	// "status":"ready"|"busy"} and {"type":"shot","unit":"imperial"|"metric","shot":{ballSpeed,
	// verticalLaunchAngle, horizontalLaunchAngle, spinSpeed, spinAxis}}; nothing is answered. The first
	// one marks the connector as speaking that dialect, and it's told the club again in it.
	FString Type;
	Msg->TryGetStringField(TEXT("type"), Type);
	if (!Type.IsEmpty() && !C.bOgs)
	{
		C.bOgs = true;
		SendJson(C, PlayerJson(true));
	}
	if (Type == TEXT("device"))
	{
		FString St;
		Msg->TryGetStringField(TEXT("status"), St);
		const bool bNow = St == TEXT("ready");
		if (bNow != bReady) { bReady = bNow; Publish(); }
		return;
	}
	const TSharedPtr<FJsonObject>* OgsP = nullptr;
	if (Type == TEXT("shot") && Msg->TryGetObjectField(TEXT("shot"), OgsP))
	{
		const TSharedPtr<FJsonObject> Sh = *OgsP;
		FString Unit;
		Msg->TryGetStringField(TEXT("unit"), Unit);
		FOTGBallData D;
		D.Speed = Num(Sh, TEXT("ballSpeed"));
		if (D.Speed.IsSet() && Unit == TEXT("metric")) D.Speed = *D.Speed * 2.2369363; // m/s
		D.VLA = Num(Sh, TEXT("verticalLaunchAngle"));
		D.HLA = Num(Sh, TEXT("horizontalLaunchAngle"));
		D.TotalSpin = Num(Sh, TEXT("spinSpeed"));
		D.SpinAxis = Num(Sh, TEXT("spinAxis"));
		Play(C, D, -1, false);
		return;
	}
	bool bMore = false;
	if (Msg->TryGetBoolField(TEXT("ExtendedInfo"), bMore) && bMore != C.bExtended)
	{
		C.bExtended = bMore;
		if (bMore) SendJson(C, InfoJson());
	}
	const TSharedPtr<FJsonObject>* OptsP = nullptr;
	TSharedPtr<FJsonObject> Opts = Msg->TryGetObjectField(TEXT("ShotDataOptions"), OptsP) ? *OptsP : MakeShared<FJsonObject>();
	bool B;
	bool bChanged = false;
	if (Opts->TryGetBoolField(TEXT("LaunchMonitorIsReady"), B) && B != bReady) { bReady = B; bChanged = true; }
	if (Opts->TryGetBoolField(TEXT("LaunchMonitorBallDetected"), B) && B != bBallDetected) { bBallDetected = B; bChanged = true; }
	if (bChanged) Publish();
	const TSharedPtr<FJsonObject>* BallP = nullptr;
	bool bHeartbeat = false, bHasBall = true, bHasClub = false;
	Opts->TryGetBoolField(TEXT("IsHeartBeat"), bHeartbeat);
	Opts->TryGetBoolField(TEXT("ContainsBallData"), bHasBall);
	Opts->TryGetBoolField(TEXT("ContainsClubData"), bHasClub);
	auto ReadClub = [](const TSharedPtr<FJsonObject>& Cl) {
		FOTGClubData Club;
		Club.bValid = true;
		auto Get = [&](const TCHAR* K) { TOptional<double> V = Num(Cl, K); return V.IsSet() ? *V : NAN; };
		Club.SpeedMph = Get(TEXT("Speed"));
		Club.AngleOfAttack = Get(TEXT("AngleOfAttack"));
		Club.FaceToTarget = Get(TEXT("FaceToTarget"));
		Club.Path = Get(TEXT("Path"));
		Club.Loft = Get(TEXT("Loft"));
		Club.SmashFactor = Get(TEXT("SmashFactor"));
		return Club;
	};
	if (bHeartbeat || !bHasBall || !Msg->TryGetObjectField(TEXT("BallData"), BallP))
	{
		// Split packet: delayed club data alone (e.g. VX Connector / ProTee Labs) -> enrich the live shot instead of dropping it
		const TSharedPtr<FJsonObject>* ClubOnlyP = nullptr;
		if (!bHeartbeat && (bHasClub || !Opts->HasField(TEXT("ContainsClubData"))) && Msg->TryGetObjectField(TEXT("ClubData"), ClubOnlyP))
		{
			const TOptional<double> ShotNo = Num(Msg, TEXT("ShotNumber"));
			FOTGClubDataUpdate U;
			U.Source = TEXT("launch-monitor");
			U.ShotNumber = ShotNo.IsSet() ? int32(*ShotNo) : -1;
			U.Club = ReadClub(*ClubOnlyP);
			Out->ClubUpdate(U);
			Log(FString::Printf(TEXT("  club data #%d to the game"), U.ShotNumber));
			SendJson(C, TEXT("{\"Code\":200,\"Message\":\"Club data received\"}"));
			return;
		}
		SendJson(C, TEXT("{\"Code\":200,\"Message\":\"Heartbeat received\"}"));
		return;
	}
	const TSharedPtr<FJsonObject> Ball = *BallP;
	FOTGBallData D;
	D.Speed = Num(Ball, TEXT("Speed"));
	D.VLA = Num(Ball, TEXT("VLA"));
	D.HLA = Num(Ball, TEXT("HLA"));
	D.BackSpin = Num(Ball, TEXT("BackSpin"));
	D.SideSpin = Num(Ball, TEXT("SideSpin"));
	D.TotalSpin = Num(Ball, TEXT("TotalSpin"));
	D.SpinAxis = Num(Ball, TEXT("SpinAxis"));
	D.CarryYd = Num(Ball, TEXT("CarryDistance"));
	const TSharedPtr<FJsonObject>* ClubP = nullptr;
	if (Msg->TryGetObjectField(TEXT("ClubData"), ClubP)) D.Club = ReadClub(*ClubP);
	const TOptional<double> ShotNo = Num(Msg, TEXT("ShotNumber"));
	Play(C, D, ShotNo.IsSet() ? int32(*ShotNo) : -1, true);
}

// A shot from either kind of connector, to the game (bAnswer: OpenConnect's replies)
void FOTGOpenConnectServer::Play(FClient& C, const FOTGBallData& D, int32 ShotNo, bool bAnswer)
{
	FOTGShot S = OTGToShot(D, TEXT("launch-monitor"), Device, ShotNo);
	if (S.SpeedMph <= 0)
	{
		if (bAnswer) SendJson(C, TEXT("{\"Code\":501,\"Message\":\"Ball speed missing\"}"));
		else Log(TEXT("  (no ball speed: not played)"));
		return;
	}
	// Some connectors resend a shot; ignore exact duplicates within a few seconds
	const FString Key = FString::Printf(TEXT("%d|%g|%g|%g"), S.ShotNumber, S.SpeedMph, S.VLA, S.HLA);
	const double Now = FPlatformTime::Seconds();
	if (Key == LastKey && Now - LastKeyAt < 5)
	{
		Log(TEXT("  (the same shot again: not played twice)"));
		if (bAnswer) SendJson(C, TEXT("{\"Code\":200,\"Message\":\"Shot received successfully\"}"));
		return;
	}
	LastKey = Key;
	LastKeyAt = Now;
	Out->Shot(S);
	Log(FString::Printf(TEXT("  shot %d to the game: %.1f mph, VLA %.1f, HLA %.1f, spin %.0f, axis %.1f"), S.ShotNumber, S.SpeedMph, S.VLA, S.HLA, S.TotalSpin, S.SpinAxis));
	if (bAnswer) SendJson(C, TEXT("{\"Code\":200,\"Message\":\"Shot received successfully\"}"));
}
