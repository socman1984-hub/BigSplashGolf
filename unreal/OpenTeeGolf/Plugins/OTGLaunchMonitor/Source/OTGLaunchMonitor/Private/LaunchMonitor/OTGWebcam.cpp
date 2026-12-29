// See OTGWebcam.h.

#include "OTGWebcam.h"

#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "HAL/RunnableThread.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "LaunchMonitor/OTGLMOutbox.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/ScopeLock.h"
#include "Modules/ModuleManager.h"

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace
{
#if PLATFORM_WINDOWS
	template <typename T> void Release(T*& P) { if (P) { P->Release(); P = nullptr; } }

	// Media Foundation up for the calling thread while this lives (COM too)
	struct FMfScope
	{
		bool bCom = false, bMf = false;
		FMfScope()
		{
			const HRESULT Hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
			bCom = SUCCEEDED(Hr);   // (RPC_E_CHANGED_MODE: already up another way - fine, nothing to undo)
			bMf = SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE));
		}
		~FMfScope()
		{
			if (bMf) MFShutdown();
			if (bCom) CoUninitialize();
		}
	};

	FString AttrString(IMFActivate* A, const GUID& Key)
	{
		WCHAR* S = nullptr;
		UINT32 N = 0;
		FString Out;
		if (SUCCEEDED(A->GetAllocatedString(Key, &S, &N)) && S) { Out = FString(S); CoTaskMemFree(S); }
		return Out;
	}
#endif

	const TCHAR* FileId = TEXT("file:");   // (a test video's ID: this and its path)

	// A camera's JPEG as a whole one. Cameras may leave out the Huffman tables (Motion JPEG means the
	// standard ones), which not everything that opens a .jpg puts up with: they're put in. Empty: not a JPEG
	TArray<uint8> WholeJpeg(const uint8* D, int32 N)
	{
		static const uint8 Tables[] = {
			0xFF, 0xC4, 0x01, 0xA2,
			0x00, 0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11,
			0x10, 0, 2, 1, 3, 3, 2, 4, 3, 5, 5, 4, 4, 0, 0, 1, 0x7D,
			0x01, 0x02, 0x03, 0x00, 0x04, 0x11, 0x05, 0x12, 0x21, 0x31, 0x41, 0x06, 0x13, 0x51, 0x61, 0x07, 0x22, 0x71, 0x14, 0x32, 0x81, 0x91, 0xA1, 0x08,
			0x23, 0x42, 0xB1, 0xC1, 0x15, 0x52, 0xD1, 0xF0, 0x24, 0x33, 0x62, 0x72, 0x82, 0x09, 0x0A, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x25, 0x26, 0x27, 0x28,
			0x29, 0x2A, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4A, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59,
			0x5A, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6A, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7A, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89,
			0x8A, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9A, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7, 0xA8, 0xA9, 0xAA, 0xB2, 0xB3, 0xB4, 0xB5, 0xB6,
			0xB7, 0xB8, 0xB9, 0xBA, 0xC2, 0xC3, 0xC4, 0xC5, 0xC6, 0xC7, 0xC8, 0xC9, 0xCA, 0xD2, 0xD3, 0xD4, 0xD5, 0xD6, 0xD7, 0xD8, 0xD9, 0xDA, 0xE1, 0xE2,
			0xE3, 0xE4, 0xE5, 0xE6, 0xE7, 0xE8, 0xE9, 0xEA, 0xF1, 0xF2, 0xF3, 0xF4, 0xF5, 0xF6, 0xF7, 0xF8, 0xF9, 0xFA,
			0x01, 0, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11,
			0x11, 0, 2, 1, 2, 4, 4, 3, 4, 7, 5, 4, 4, 0, 1, 2, 0x77,
			0x00, 0x01, 0x02, 0x03, 0x11, 0x04, 0x05, 0x21, 0x31, 0x06, 0x12, 0x41, 0x51, 0x07, 0x61, 0x71, 0x13, 0x22, 0x32, 0x81, 0x08, 0x14, 0x42, 0x91,
			0xA1, 0xB1, 0xC1, 0x09, 0x23, 0x33, 0x52, 0xF0, 0x15, 0x62, 0x72, 0xD1, 0x0A, 0x16, 0x24, 0x34, 0xE1, 0x25, 0xF1, 0x17, 0x18, 0x19, 0x1A, 0x26,
			0x27, 0x28, 0x29, 0x2A, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4A, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58,
			0x59, 0x5A, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6A, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7A, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87,
			0x88, 0x89, 0x8A, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9A, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7, 0xA8, 0xA9, 0xAA, 0xB2, 0xB3, 0xB4,
			0xB5, 0xB6, 0xB7, 0xB8, 0xB9, 0xBA, 0xC2, 0xC3, 0xC4, 0xC5, 0xC6, 0xC7, 0xC8, 0xC9, 0xCA, 0xD2, 0xD3, 0xD4, 0xD5, 0xD6, 0xD7, 0xD8, 0xD9, 0xDA,
			0xE2, 0xE3, 0xE4, 0xE5, 0xE6, 0xE7, 0xE8, 0xE9, 0xEA, 0xF2, 0xF3, 0xF4, 0xF5, 0xF6, 0xF7, 0xF8, 0xF9, 0xFA };
		static_assert(sizeof(Tables) == 420, "the four standard Huffman tables");
		TArray<uint8> Out;
		if (N < 4 || D[0] != 0xFF || D[1] != 0xD8) return Out;
		// (marker to marker up to where the picture itself starts)
		bool bTables = false;
		int32 i = 2;
		while (i + 4 <= N && D[i] == 0xFF && D[i + 1] != 0xDA)
		{
			if (D[i + 1] == 0xFF) { i++; continue; }
			if (D[i + 1] == 0xC4) bTables = true;
			i += 2 + (int32(D[i + 2]) << 8 | D[i + 3]);
		}
		if (i + 4 > N || D[i] != 0xFF) return Out;
		Out.Reserve(N + int32(sizeof(Tables)));
		Out.Append(D, i);
		if (!bTables) Out.Append(Tables, int32(sizeof(Tables)));
		Out.Append(D + i, N - i);
		return Out;
	}
}

TArray<FOTGWebcam::FCamera> FOTGWebcam::List()
{
	TArray<FCamera> Out;
#if PLATFORM_WINDOWS
	FString File;
	if (FParse::Value(FCommandLine::Get(), TEXT("swingfile="), File)) Out.Add({ FileId + File, TEXT("Test video") });
	FMfScope Mf;
	if (!Mf.bMf) return Out;
	IMFAttributes* Attr = nullptr;
	if (FAILED(MFCreateAttributes(&Attr, 1))) return Out;
	Attr->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
	IMFActivate** Devices = nullptr;
	UINT32 Count = 0;
	if (SUCCEEDED(MFEnumDeviceSources(Attr, &Devices, &Count)))
	{
		for (UINT32 i = 0; i < Count; i++)
		{
			FCamera C;
			C.Id = AttrString(Devices[i], MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK);
			C.Name = AttrString(Devices[i], MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME);
			if (!C.Id.IsEmpty()) Out.Add(C);
			Devices[i]->Release();
		}
		CoTaskMemFree(Devices);
	}
	Attr->Release();
#endif
	return Out;
}

FOTGWebcam::FOTGWebcam(const FString& InId)
	: Id(InId)
{
	Images = &FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
}

FOTGWebcam::~FOTGWebcam()
{
	Shutdown();
}

void FOTGWebcam::Start()
{
	// (ahead of the game's own work: a fast camera has a picture every 5 ms, and one not taken in time is lost.
	// There's little to do for each)
	if (!Thread) Thread = FRunnableThread::Create(this, TEXT("OTG webcam"), 0, TPri_AboveNormal);
}

void FOTGWebcam::Shutdown()
{
	bRunning = false;
	if (!Thread) return;
	Thread->Kill(true);
	delete Thread;
	Thread = nullptr;
}

FString FOTGWebcam::GetError() const
{
	FScopeLock L(&Lock);
	return Error;
}

void FOTGWebcam::SetError(const FString& E)
{
	FScopeLock L(&Lock);
	if (E != Error && !E.IsEmpty()) UE_LOG(LogOTGLM, Warning, TEXT("Webcam: %s"), *E);
	Error = E;
}

void FOTGWebcam::Recent(double From, double To, TArray<TArray<uint8>>& OutJpegs, TArray<double>& OutAt) const
{
	// (the pictures' bytes copied with the lock let go: the camera isn't held up)
	TArray<TSharedPtr<const TArray<uint8>>> Found;
	{
		FScopeLock L(&Lock);
		for (const FKept& K : Kept)
			if (K.At >= From && K.At <= To) { Found.Add(K.Jpeg); OutAt.Add(K.At); }
	}
	OutJpegs.Reserve(OutJpegs.Num() + Found.Num());
	for (const TSharedPtr<const TArray<uint8>>& J : Found) OutJpegs.Add(*J);
}

void FOTGWebcam::Keep(TArray<uint8>&& Jpeg, double At)
{
	FKept K;
	K.At = At;
	K.Jpeg = MakeShared<const TArray<uint8>>(MoveTemp(Jpeg));
	FScopeLock L(&Lock);
	Kept.Add(MoveTemp(K));
	int32 Old = 0;
	while (Old < Kept.Num() && Kept[Old].At < At - 6.5) Old++;
	if (Old) Kept.RemoveAt(0, Old);
	Serial++;
}

void FOTGWebcam::Picture(const uint8* Top, int32 Pitch, int32 W, int32 H, double At)
{
	// (halved while it's over 960 wide: a swing needs no more, and it keeps the JPEGs small)
	const int32 Step = W > 960 ? 2 : 1;
	const int32 OW = W / Step, OH = H / Step;
	TArray<FColor> Px;
	Px.SetNumUninitialized(OW * OH);
	for (int32 y = 0; y < OH; y++)
	{
		const uint8* Row = Top + int64(y * Step) * Pitch;
		for (int32 x = 0; x < OW; x++)
		{
			const uint8* P = Row + x * Step * 4;
			Px[y * OW + x] = FColor(P[2], P[1], P[0], 255);
		}
	}
	TSharedPtr<IImageWrapper> J = Images ? Images->CreateImageWrapper(EImageFormat::JPEG) : nullptr;
	if (!J.IsValid() || !J->SetRaw(Px.GetData(), Px.Num() * 4, OW, OH, ERGBFormat::BGRA, 8)) return;
	const TArray64<uint8>& Bytes = J->GetCompressed(80);
	Keep(TArray<uint8>(Bytes.GetData(), int32(Bytes.Num())), At);
}

uint32 FOTGWebcam::Run()
{
#if PLATFORM_WINDOWS
	FMfScope Mf;
	if (!Mf.bMf) { SetError(TEXT("Windows Media Foundation isn't available")); return 0; }
	while (bRunning)
	{
		IMFAttributes* Attr = nullptr;
		IMFMediaSource* Source = nullptr;
		IMFSourceReader* Reader = nullptr;
		IMFAttributes* ReaderAttr = nullptr;
		auto Done = [&]() { Release(Reader); Release(ReaderAttr); if (Source) Source->Shutdown(); Release(Source); Release(Attr); };
		// the camera, by its link (or a test video)
		const bool bFile = Id.StartsWith(FileId);
		bool bOk = bFile || (SUCCEEDED(MFCreateAttributes(&Attr, 2))
			&& SUCCEEDED(Attr->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID))
			&& SUCCEEDED(Attr->SetString(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK, *Id))
			&& SUCCEEDED(MFCreateDeviceSource(Attr, &Source)));
		if (!bOk) { SetError(TEXT("the webcam isn't there (unplugged, or another program has it)")); Done(); FPlatformProcess::Sleep(2.f); continue; }
		// a reader that turns whatever the camera sends (YUV, MJPG) into BGRA
		bOk = SUCCEEDED(MFCreateAttributes(&ReaderAttr, 1))
			&& SUCCEEDED(ReaderAttr->SetUINT32(MF_SOURCE_READER_ENABLE_ADVANCED_VIDEO_PROCESSING, 1))
			&& SUCCEEDED(bFile ? MFCreateSourceReaderFromURL(*Id.Mid(FCString::Strlen(FileId)), ReaderAttr, &Reader) : MFCreateSourceReaderFromMediaSource(Source, ReaderAttr, &Reader));
		if (!bOk) { SetError(TEXT("couldn't read from the webcam")); Done(); FPlatformProcess::Sleep(2.f); continue; }
		const DWORD Stream = DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM);
		// (its own format with the most pictures a second, up to 1280 x 720 but not tiny - then the biggest,
		// then JPEG, which is kept as it comes. H.264 only if there's nothing else: it's slow to start)
		bool bJpeg = false;
		double AskedFps = 0;
		{
			IMFMediaType* Best = nullptr;
			double BestScore = -1;
			for (DWORD i = 0;; i++)
			{
				IMFMediaType* T = nullptr;
				if (FAILED(Reader->GetNativeMediaType(Stream, i, &T))) break;
				UINT32 W = 0, H = 0, N = 0, D = 1;
				MFGetAttributeSize(T, MF_MT_FRAME_SIZE, &W, &H);
				MFGetAttributeRatio(T, MF_MT_FRAME_RATE, &N, &D);
				const double Fps = D ? double(N) / D : 0;
				GUID Sub = {};
				T->GetGUID(MF_MT_SUBTYPE, &Sub);
				const bool bJ = Sub == MFVideoFormat_MJPG, bH26 = Sub == MFVideoFormat_H264 || Sub == MFVideoFormat_HEVC;
				const double Score = (W <= 1280 && H <= 720 ? 1e9 : 0) + (H >= 360 ? 1e8 : 0) - (bH26 ? 5e7 : 0)
					+ FMath::RoundToDouble(FMath::Min(Fps, 260.0)) * 1e5 + double(W) * H / 100.0 + (bJ ? 1 : 0);
				if (Score > BestScore) { BestScore = Score; Release(Best); Best = T; bJpeg = bJ && W <= 1280 && H <= 720; AskedFps = Fps; }
				else T->Release();
			}
			if (Best) { if (FAILED(Reader->SetCurrentMediaType(Stream, nullptr, Best))) bJpeg = false; Best->Release(); }
			else bJpeg = false;
		}
		IMFMediaType* Out = nullptr;
		bOk = bJpeg || (SUCCEEDED(MFCreateMediaType(&Out))
			&& SUCCEEDED(Out->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video))
			&& SUCCEEDED(Out->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32))
			&& SUCCEEDED(Reader->SetCurrentMediaType(Stream, nullptr, Out)));
		Release(Out);
		UINT32 W = 0, H = 0;
		LONG Stride = 0;
		if (bOk)
		{
			IMFMediaType* Cur = nullptr;
			if (SUCCEEDED(Reader->GetCurrentMediaType(Stream, &Cur)))
			{
				MFGetAttributeSize(Cur, MF_MT_FRAME_SIZE, &W, &H);
				UINT32 S = 0;
				if (SUCCEEDED(Cur->GetUINT32(MF_MT_DEFAULT_STRIDE, &S))) Stride = LONG(S);
				Cur->Release();
			}
		}
		if (!bOk || !W || !H) { SetError(TEXT("the webcam won't give pictures the game can use")); Done(); FPlatformProcess::Sleep(2.f); continue; }
		if (!Stride) Stride = -LONG(W * 4);   // (RGB32 is stored bottom row first unless it says otherwise)
		SetError(FString());
		UE_LOG(LogOTGLM, Display, TEXT("Webcam: %ux%u at %.0f pictures a second%s"), W, H, AskedFps, bJpeg ? TEXT(", its own JPEGs") : TEXT(""));
		// pictures, one after another, until stopped or the camera goes. Each timed by the camera's own
		// clock, set against the game's by the promptest arrival: at 180 a second they come in bunches
		double Offset = 0, LastAt = 0;
		bool bTimed = false;
		while (bRunning)
		{
			DWORD Flags = 0;
			LONGLONG Ts = 0;
			IMFSample* Sample = nullptr;
			const HRESULT Read = Reader->ReadSample(Stream, 0, nullptr, &Flags, &Ts, &Sample);
			if (bFile && SUCCEEDED(Read) && (Flags & MF_SOURCE_READERF_ENDOFSTREAM))
			{
				// (the test video again from its start)
				Release(Sample);
				PROPVARIANT Zero = {};
				Zero.vt = VT_I8;
				bTimed = false;
				if (SUCCEEDED(Reader->SetCurrentPosition(GUID_NULL, Zero))) continue;
			}
			if (FAILED(Read) || (Flags & (MF_SOURCE_READERF_ERROR | MF_SOURCE_READERF_ENDOFSTREAM)))
			{
				Release(Sample);
				SetError(TEXT("the webcam stopped (unplugged?)"));
				break;
			}
			if (!Sample) continue;
			double Now = FPlatformTime::Seconds();
			const double Clock = double(Ts) * 1e-7;
			if (bFile && bTimed && Clock + Offset > Now)
			{
				// (a file comes as fast as it's read: held to its own speed)
				FPlatformProcess::Sleep(float(Clock + Offset - Now));
				Now = Clock + Offset;
			}
			if (!bTimed || Now - Clock < Offset) { Offset = Now - Clock; bTimed = true; }
			double At = Clock + Offset;
			// (a camera whose clock jumps or stands still: the time it came in)
			if (Now - At > 0.25 || At <= LastAt) { Offset = Now - Clock; At = Now; }
			LastAt = At;
			{
				IMFMediaBuffer* Buf = nullptr;
				if (SUCCEEDED(Sample->ConvertToContiguousBuffer(&Buf)) && bJpeg)
				{
					BYTE* Data = nullptr;
					DWORD Len = 0;
					if (SUCCEEDED(Buf->Lock(&Data, nullptr, &Len)))
					{
						TArray<uint8> J = WholeJpeg(Data, int32(Len));
						Buf->Unlock();
						if (J.Num()) Keep(MoveTemp(J), At);
					}
					Buf->Release();
				}
				else if (Buf)
				{
					IMF2DBuffer* B2 = nullptr;
					BYTE* Scan0 = nullptr;
					LONG Pitch = 0;
					if (SUCCEEDED(Buf->QueryInterface(IID_PPV_ARGS(&B2))) && SUCCEEDED(B2->Lock2D(&Scan0, &Pitch)))
					{
						Picture(Scan0, int32(Pitch), int32(W), int32(H), At);
						B2->Unlock2D();
					}
					else
					{
						BYTE* Data = nullptr;
						DWORD Len = 0;
						if (SUCCEEDED(Buf->Lock(&Data, nullptr, &Len)))
						{
							if (Len >= DWORD(FMath::Abs(Stride)) * H)
								Picture(Stride < 0 ? Data + int64(-Stride) * (H - 1) : Data, int32(Stride), int32(W), int32(H), At);
							Buf->Unlock();
						}
					}
					Release(B2);
					Buf->Release();
				}
			}
			Sample->Release();
		}
		Done();
		if (bRunning) FPlatformProcess::Sleep(2.f);
	}
#else
	SetError(TEXT("webcams work on Windows only"));
#endif
	return 0;
}
