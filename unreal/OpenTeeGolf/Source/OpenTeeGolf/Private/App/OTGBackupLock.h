// How the online backup keeps players' names, rounds and range games unreadable on the server: they're
// locked here with a key only the player's sync code opens, and the server gets neither.
//
//  - The sync code is made here: 20 letters and digits, 100 random bits.
//  - TokenOf(code) is what the server is told instead, to know the account by. The code can't be worked
//    out from it, nor the key.
//  - The account's own key (32 random bytes) locks what's sent. The server keeps it only locked by the code
//    (KeyOf), as the account's "box", for the player's other PCs. A new code locks the same key again, so
//    nothing need be sent anew.
//
// AES-256-GCM: a thing changed on the way, or put in another's place (Id: "round/<file>"), doesn't open.

#pragma once

#include "CoreMinimal.h"

namespace otg::backuplock
{
	// (n random bytes, good enough for keys. Empty: none to be had)
	TArray<uint8> Random(int32 Num);
	FString NewCode();
	FString TokenOf(const FString& Code);
	TArray<uint8> KeyOf(const FString& Code);
	// A 1, the nonce, what's locked and its tag. The same thing locks the same each time, so the server can
	// tell it's no change. Empty: it couldn't
	TArray<uint8> Lock(const TArray<uint8>& Key, const FString& Id, const TArray<uint8>& Open);
	// (false: not locked with this key, or not this thing)
	bool Unlock(const TArray<uint8>& Key, const FString& Id, const TArray<uint8>& Locked, TArray<uint8>& Open);
}
