// What the round tells a launch monitor's connector that asks for more ("ExtendedInfo", port 921): who's to
// hit, where from, at what and off what slope - sent before each stroke and as the aim's changed - and where
// each ball finished. The messages are for others to build on: docs/connectors.md says what each part means,
// so change both together and only add to them. The connection is the launch monitor plugin's (OTGOpenConnect.h).

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "OTGConnectorInfo.generated.h"

class AOTGRound;

// The round read for it (Round/OTGRoundFeed.cpp)
struct FOTGRoundConnector
{
	void Watch(const AOTGRound* Round, TArray<FString>& Results);            // (each frame: the 203s due)
	static bool Ready(const AOTGRound* Round);                              // (this computer's player to hit)
	static void Info(const AOTGRound* Round, FString& Player, FString& Rest);   // (the 201's fields, ready to hit)

private:
	static FString RoundId(const AOTGRound* Round);
	TWeakObjectPtr<const AOTGRound> Seen;
	bool bFlying = false, bTheirs = false;   // (the shot in the air: another computer's, online)
	int32 Side = -1, Hole = -1, Stroke = 0;
	FString PlayerId;
};

UCLASS()
class UOTGConnectorInfo : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

private:
	bool Tick(float Dt);
	FTSTicker::FDelegateHandle TickHandle;
	TWeakObjectPtr<AOTGRound> Round;
	FOTGRoundConnector Told;
	FString Last;
	double NextLook = 0, NextInfo = 0;
};
