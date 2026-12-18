#include "Session/ValorLanSubsystem.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerState.h"
#include "HAL/PlatformProcess.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "OnlineSessionSettings.h"
#include "OnlineSubsystemUtils.h"
#include "TimerManager.h"
#include "UObject/UObjectGlobals.h"
#include "ValorGameState.h"

DEFINE_LOG_CATEGORY_STATIC(LogValorLan, Log, All);

UValorLanSubsystem* UValorLanSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine && WorldContextObject ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UValorLanSubsystem>() : nullptr;
}

void UValorLanSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	PostLoadMapHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UValorLanSubsystem::HandlePostLoadMap);
}

void UValorLanSubsystem::Deinitialize()
{
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadMapHandle);
	StopAdvertising();
	if (IOnlineSessionPtr Sessions = Online::GetSessionInterface(GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr))
	{
		Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindCompleteHandle);
	}
	Super::Deinitialize();
}

// ======================================================================================
// 서버: 알리기
// ======================================================================================

void UValorLanSubsystem::HandlePostLoadMap(UWorld* LoadedWorld)
{
	const UGameInstance* GameInstance = GetGameInstance();
	if (!LoadedWorld || !GameInstance || LoadedWorld != GameInstance->GetWorld() || LoadedWorld->GetNetMode() != NM_DedicatedServer)
	{
		return;
	}
	if (!bAdvertising)
	{
		StartAdvertising(*LoadedWorld);
		return;
	}
	// 서버가 맵을 옮기면(9-5 맵 투표) 세션은 그대로 두고 고치는 타이머만 새 월드로.
	if (AdvertisedWorld.Get() != LoadedWorld)
	{
		AdvertisedWorld = LoadedWorld;
		LastPlayers = -1;
		LastStatus.Reset();
		LoadedWorld->GetTimerManager().SetTimer(UpdateTimerHandle, FTimerDelegate::CreateUObject(this, &UValorLanSubsystem::UpdateAdvertisement), 2.0f, true);
	}
}

void UValorLanSubsystem::StartAdvertising(UWorld& World)
{
	IOnlineSessionPtr Sessions = Online::GetSessionInterface(&World);
	if (!Sessions)
	{
		UE_LOG(LogValorLan, Warning, TEXT("온라인 세션 인터페이스가 없어 같은 망에 알리지 않습니다"));
		return;
	}

	const FString RequestedName = World.URL.GetOption(TEXT("ServerName="), TEXT(""));
	ServerName = ValorLanRules::SanitizeServerName(RequestedName.IsEmpty() ? FString(FPlatformProcess::ComputerName()) : RequestedName);

	FOnlineSessionSettings Settings;
	Settings.bIsLANMatch = true;
	Settings.bIsDedicated = true;
	Settings.bShouldAdvertise = true;
	Settings.bUsesPresence = false;
	Settings.bAllowJoinInProgress = true;
	Settings.NumPublicConnections = ValorLanRules::DefaultMaxPlayers;
	Settings.Set(ValorLanRules::NameKey, ServerName, EOnlineDataAdvertisementType::ViaOnlineService);
	Settings.Set(ValorLanRules::StatusKey, FString(TEXT("LOBBY")), EOnlineDataAdvertisementType::ViaOnlineService);
	Settings.Set(ValorLanRules::PlayersKey, 0, EOnlineDataAdvertisementType::ViaOnlineService);
	if (!Sessions->CreateSession(0, NAME_GameSession, Settings))
	{
		UE_LOG(LogValorLan, Warning, TEXT("LAN 세션을 만들지 못했습니다"));
		return;
	}
	bAdvertising = true;
	AdvertisedWorld = &World;
	LastPlayers = -1;
	LastStatus.Reset();
	World.GetTimerManager().SetTimer(UpdateTimerHandle, FTimerDelegate::CreateUObject(this, &UValorLanSubsystem::UpdateAdvertisement), 2.0f, true);
	UE_LOG(LogValorLan, Log, TEXT("같은 망에 알림: %s"), *ServerName);
}

void UValorLanSubsystem::StopAdvertising()
{
	if (!bAdvertising)
	{
		return;
	}
	bAdvertising = false;
	UWorld* World = AdvertisedWorld.Get();
	if (World)
	{
		World->GetTimerManager().ClearTimer(UpdateTimerHandle);
	}
	if (IOnlineSessionPtr Sessions = Online::GetSessionInterface(World))
	{
		Sessions->DestroySession(NAME_GameSession);
	}
}

void UValorLanSubsystem::UpdateAdvertisement()
{
	UWorld* World = AdvertisedWorld.Get();
	const AValorGameState* GameState = World ? World->GetGameState<AValorGameState>() : nullptr;
	IOnlineSessionPtr Sessions = Online::GetSessionInterface(World);
	FOnlineSessionSettings* Settings = Sessions ? Sessions->GetSessionSettings(NAME_GameSession) : nullptr;
	if (!GameState || !Settings)
	{
		return;
	}
	int32 Players = 0;
	for (const APlayerState* Player : GameState->PlayerArray)
	{
		Players += Player && !Player->IsABot() ? 1 : 0;
	}
	const FString Status = ValorLanRules::BuildStatus(GameState->UsesRounds(), GameState->GetRoundPhase(), GameState->GetRoundNumber(),
		GameState->GetTeamScore(EValorTeam::TeamA), GameState->GetTeamScore(EValorTeam::TeamB));
	if (Players == LastPlayers && Status == LastStatus)
	{
		return;
	}
	LastPlayers = Players;
	LastStatus = Status;
	Settings->Set(ValorLanRules::StatusKey, Status, EOnlineDataAdvertisementType::ViaOnlineService);
	Settings->Set(ValorLanRules::PlayersKey, Players, EOnlineDataAdvertisementType::ViaOnlineService);
	Sessions->UpdateSession(NAME_GameSession, *Settings, false);
	UE_LOG(LogValorLan, Log, TEXT("알림 고침: %d명, %s"), Players, *Status);
}

// ======================================================================================
// 클라: 찾기
// ======================================================================================

void UValorLanSubsystem::FindLanServers()
{
	if (bSearching)
	{
		return;
	}
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	IOnlineSessionPtr Sessions = Online::GetSessionInterface(World);
	if (!Sessions)
	{
		bHasSearched = true;
		return;
	}
	Search = MakeShared<FOnlineSessionSearch>();
	Search->bIsLanQuery = true;
	Search->MaxSearchResults = 20;
	Search->PingBucketSize = 50;
	Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindCompleteHandle);
	FindCompleteHandle = Sessions->AddOnFindSessionsCompleteDelegate_Handle(FOnFindSessionsCompleteDelegate::CreateUObject(this, &UValorLanSubsystem::HandleFindSessionsComplete));
	bSearching = true;
	if (!Sessions->FindSessions(0, Search.ToSharedRef()))
	{
		bSearching = false;
		bHasSearched = true;
		Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindCompleteHandle);
	}
}

void UValorLanSubsystem::HandleFindSessionsComplete(bool bWasSuccessful)
{
	bSearching = false;
	bHasSearched = true;
	++CompletedSearchCount;
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	IOnlineSessionPtr Sessions = Online::GetSessionInterface(World);
	if (Sessions)
	{
		Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindCompleteHandle);
	}
	Servers.Reset();
	if (!Search.IsValid() || !Sessions)
	{
		return;
	}
	for (const FOnlineSessionSearchResult& Result : Search->SearchResults)
	{
		FValorLanServer Server;
		// Valor 서버가 아닌 세션(이름 키 없음)은 뺀다.
		if (!Result.Session.SessionSettings.Get(ValorLanRules::NameKey, Server.Name) || !Sessions->GetResolvedConnectString(Result, NAME_GamePort, Server.Address))
		{
			continue;
		}
		Result.Session.SessionSettings.Get(ValorLanRules::StatusKey, Server.Status);
		Result.Session.SessionSettings.Get(ValorLanRules::PlayersKey, Server.Players);
		Server.MaxPlayers = Result.Session.SessionSettings.NumPublicConnections;
		Server.PingMs = Result.PingInMs;
		Servers.Add(Server);
	}
	UE_LOG(LogValorLan, Log, TEXT("같은 망 서버 %d개 찾음"), Servers.Num());
}
