// See OTGBackupLock.h.

#include "App/OTGBackupLock.h"

// (OpenSSL's UI type and the engine's UI namespace share a name)
#define UI UI_ST
THIRD_PARTY_INCLUDES_START
#include <openssl/evp.h>
#include <openssl/rand.h>
THIRD_PARTY_INCLUDES_END
#undef UI

namespace
{
	constexpr int32 LockKey = 32, LockNonce = 12, LockTag = 16, LockHead = 1 + LockNonce;

	TArray<uint8> LockUtf8(const FString& S)
	{
		const FTCHARToUTF8 U(*S);
		return TArray<uint8>(reinterpret_cast<const uint8*>(U.Get()), U.Length());
	}
	TArray<uint8> LockHash(const TArray<TArray<uint8>>& Parts)
	{
		TArray<uint8> Out;
		Out.SetNumZeroed(LockKey);
		EVP_MD_CTX* C = EVP_MD_CTX_new();
		bool bOk = C && EVP_DigestInit_ex(C, EVP_sha256(), nullptr) == 1;
		for (const TArray<uint8>& P : Parts)
		{
			// (each with its length, so no two sets of parts read the same)
			const uint32 N = P.Num();
			const uint8 Len[4] = { uint8(N), uint8(N >> 8), uint8(N >> 16), uint8(N >> 24) };
			bOk = bOk && EVP_DigestUpdate(C, Len, 4) == 1 && (!N || EVP_DigestUpdate(C, P.GetData(), N) == 1);
		}
		bOk = bOk && EVP_DigestFinal_ex(C, Out.GetData(), nullptr) == 1;
		EVP_MD_CTX_free(C);
		return bOk ? Out : TArray<uint8>();
	}
}

TArray<uint8> otg::backuplock::Random(int32 Num)
{
	TArray<uint8> B;
	B.SetNumZeroed(Num);
	return RAND_bytes(B.GetData(), Num) == 1 ? B : TArray<uint8>();
}

FString otg::backuplock::NewCode()
{
	// (without I, L, O and U, so none is misread)
	static const TCHAR* Letters = TEXT("0123456789ABCDEFGHJKMNPQRSTVWXYZ");
	FString S;
	for (uint8 B : Random(20)) S.AppendChar(Letters[B & 31]);
	return S;
}

FString otg::backuplock::TokenOf(const FString& Code)
{
	const TArray<uint8> H = LockHash({ LockUtf8(TEXT("Big Splash Golf backup token")), LockUtf8(Code) });
	return BytesToHex(H.GetData(), H.Num()).ToLower();
}

TArray<uint8> otg::backuplock::KeyOf(const FString& Code)
{
	return LockHash({ LockUtf8(TEXT("Big Splash Golf backup key")), LockUtf8(Code) });
}

TArray<uint8> otg::backuplock::Lock(const TArray<uint8>& Key, const FString& Id, const TArray<uint8>& Open)
{
	if (Key.Num() != LockKey) return {};
	const TArray<uint8> For = LockUtf8(Id);
	// (from the key and the thing itself: another nonce for anything else, and nobody without the key can tell)
	const TArray<uint8> Nonce = LockHash({ LockUtf8(TEXT("Big Splash Golf backup nonce")), Key, For, Open });
	if (Nonce.Num() < LockNonce) return {};
	TArray<uint8> Out;
	Out.SetNumZeroed(LockHead + Open.Num() + LockTag);
	Out[0] = 1;
	FMemory::Memcpy(&Out[1], Nonce.GetData(), LockNonce);
	EVP_CIPHER_CTX* C = EVP_CIPHER_CTX_new();
	int N = 0;
	const bool bOk = C && EVP_EncryptInit_ex(C, EVP_aes_256_gcm(), nullptr, Key.GetData(), &Out[1]) == 1
		&& (!For.Num() || EVP_EncryptUpdate(C, nullptr, &N, For.GetData(), For.Num()) == 1)
		&& (!Open.Num() || EVP_EncryptUpdate(C, &Out[LockHead], &N, Open.GetData(), Open.Num()) == 1)
		&& EVP_EncryptFinal_ex(C, &Out[LockHead + Open.Num()], &N) == 1
		&& EVP_CIPHER_CTX_ctrl(C, EVP_CTRL_GCM_GET_TAG, LockTag, &Out[LockHead + Open.Num()]) == 1;
	EVP_CIPHER_CTX_free(C);
	return bOk ? Out : TArray<uint8>();
}

bool otg::backuplock::Unlock(const TArray<uint8>& Key, const FString& Id, const TArray<uint8>& Locked, TArray<uint8>& Open)
{
	Open.Reset();
	const int32 Num = Locked.Num() - LockHead - LockTag;
	if (Key.Num() != LockKey || Num < 0 || Locked[0] != 1) return false;
	const TArray<uint8> For = LockUtf8(Id);
	TArray<uint8> Tag(&Locked[LockHead + Num], LockTag);
	Open.SetNumZeroed(Num);
	EVP_CIPHER_CTX* C = EVP_CIPHER_CTX_new();
	int N = 0;
	uint8 End[16];
	const bool bOk = C && EVP_DecryptInit_ex(C, EVP_aes_256_gcm(), nullptr, Key.GetData(), &Locked[1]) == 1
		&& (!For.Num() || EVP_DecryptUpdate(C, nullptr, &N, For.GetData(), For.Num()) == 1)
		&& (!Num || EVP_DecryptUpdate(C, Open.GetData(), &N, &Locked[LockHead], Num) == 1)
		&& EVP_CIPHER_CTX_ctrl(C, EVP_CTRL_GCM_SET_TAG, LockTag, Tag.GetData()) == 1
		&& EVP_DecryptFinal_ex(C, End, &N) == 1;
	EVP_CIPHER_CTX_free(C);
	if (!bOk) Open.Reset();
	return bOk;
}

FString otg::backuplock::Sha256(const TArray<TArray<uint8>>& Parts)
{
	uint8 D[LockKey];
	EVP_MD_CTX* C = EVP_MD_CTX_new();
	bool bOk = C && EVP_DigestInit_ex(C, EVP_sha256(), nullptr) == 1;
	for (const TArray<uint8>& P : Parts) bOk = bOk && (!P.Num() || EVP_DigestUpdate(C, P.GetData(), P.Num()) == 1);
	bOk = bOk && EVP_DigestFinal_ex(C, D, nullptr) == 1;
	EVP_MD_CTX_free(C);
	return bOk ? BytesToHex(D, LockKey).ToLower() : FString();
}

FString otg::backuplock::Scramble(const TArray<uint8>& Key, const FString& Id)
{
	if (Key.Num() != LockKey) return FString();
	const TArray<uint8> H = LockHash({ LockUtf8(TEXT("Big Splash Golf backup name")), Key, LockUtf8(Id) });
	return BytesToHex(H.GetData(), H.Num()).ToLower().Left(32);
}

FString otg::backuplock::CourseNumber(const FString& Map)
{
	const TArray<uint8> H = LockHash({ LockUtf8(TEXT("Big Splash Golf course")), LockUtf8(Map) });
	return BytesToHex(H.GetData(), H.Num()).ToLower().Left(32);
}
