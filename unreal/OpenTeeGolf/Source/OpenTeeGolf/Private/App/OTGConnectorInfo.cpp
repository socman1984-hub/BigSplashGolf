// See OTGConnectorInfo.h.

#include "App/OTGConnectorInfo.h"
#include "OTGLaunchMonitorSubsystem.h"
#include "Round/OTGRound.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"

void UOTGConnectorInfo::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UOTGLaunchMonitorSubsystem>();
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UOTGConnectorInfo::Tick));
}

void UOTGConnectorInfo::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	Super::Deinitialize();
}

bool UOTGConnectorInfo::Tick(float)
{
	UOTGLaunchMonitorSubsystem* LM = GetGameInstance()->GetSubsystem<UOTGLaunchMonitorSubsystem>();
	UWorld* W = GetGameInstance()->GetWorld();
	if (!LM) return true;
	const double Now = FPlatformTime::Seconds();
	if (Round.IsValid() && Round->GetWorld() != W) Round.Reset();
	if (!Round.IsValid() && W && Now >= NextLook)
	{
		NextLook = Now + 0.25;
		TActorIterator<AOTGRound> It(W);
		if (It) Round = *It;
	}
	TArray<FString> Results;
	Told.Watch(Round.Get(), Results);
	for (const FString& R : Results) LM->SendShotResult(R);

	if (Now < NextInfo) return true;
	NextInfo = Now + 0.2;
	FString Player, Rest;
	if (!Round.IsValid())
	{
		Last.Reset();
		LM->SetRoundInfo(Player, Rest);   // (left: none)
		return true;
	}
	if (!FOTGRoundConnector::Ready(Round.Get())) { Last.Reset(); return true; }
	// (once it's been the same for two looks: not all the way round as the aim's turned)
	FOTGRoundConnector::Info(Round.Get(), Player, Rest);
	const FString Is = Player + Rest;
	if (Is == Last) LM->SetRoundInfo(Player, Rest);
	Last = Is;
	return true;
}
