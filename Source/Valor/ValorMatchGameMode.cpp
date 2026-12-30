#include "ValorMatchGameMode.h"

#include "AbilitySystem/Abilities/ValorAgentAbility.h"
#include "AbilitySystem/Abilities/ValorAgentKits.h"
#include "Components/ValorAbilityCastComponent.h"
#include "AbilitySystem/Attributes/ValorCombatAttributeSet.h"
#include "AbilitySystem/ValorAbilitySystemComponent.h"
#include "AbilitySystemComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/ValorCombatComponent.h"
#include "Engine/PlayerStartPIE.h"
#include "EngineUtils.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"
#include "Player/ValorBotController.h"
#include "Player/ValorPlayerController.h"
#include "Player/ValorPlayerState.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "ValorCharacter.h"
#include "ValorGameState.h"
#include "Weapons/ValorWeaponBase.h"
#include "World/ValorAbilityActor.h"
#include "World/ValorSpike.h"
#include "World/ValorSpikeSite.h"
#include "World/ValorWeaponPickup.h"

DEFINE_LOG_CATEGORY_STATIC(LogValorMatch, Log, All);

namespace ValorMatchEconomy
{
	// 경제 초기화 라운드의 시작 크레딧: 상점에 권총이 없으면 가장 싼 총 값까지 올린다(권총이 들어오면 저절로 StartingCredits).
	int32 GetEconomyResetCredits(const AValorGameState* ValorGameState, int32 StartingCredits)
	{
		if (!ValorGameState)
		{
			return StartingCredits;
		}

		bool bHasSidearms = false;
		int32 CheapestCost = 0;
		for (const FValorShopWeaponEntry& Entry : ValorGameState->GetShopWeapons())
		{
			bHasSidearms |= Entry.Category == EValorWeaponCategory::Sidearm;
			CheapestCost = CheapestCost > 0 ? FMath::Min(CheapestCost, Entry.Cost) : Entry.Cost;
		}

		return ValorMatchRules::ComputeEconomyResetCredits(StartingCredits, bHasSidearms, CheapestCost);
	}
}

AValorMatchGameMode::AValorMatchGameMode()
{
	// 데스매치 BP(BP_ValorGameMode)와 같은 캐릭터 BP를 쓴다(메시·애님이 연결된 캐릭터). 없으면 C++ 캐릭터로 남는다.
	static ConstructorHelpers::FClassFinder<APawn> CharacterBlueprint(TEXT("/Game/Valor/Character/BP_ValorCharacterBase"));
	if (CharacterBlueprint.Succeeded())
	{
		DefaultPawnClass = CharacterBlueprint.Class;
	}

	// 경기 모드는 사서 쓴다: 주무기·실드 기본 지급 없음(칼, 그리고 권총 BP가 생기면 클래식만).
	StartingWeaponClass = nullptr;
	SpawnShield = 0.0f;

	DefaultAgentClass = UValorAgent_Brimstone::StaticClass();
	AvailableAgents = {UValorAgent_Brimstone::StaticClass(), UValorAgent_Omen::StaticClass(), UValorAgent_Breach::StaticClass(), UValorAgent_Phoenix::StaticClass()};
}

void AValorMatchGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	// ?WinRounds=N: N라운드를 먼저 이기면 경기 끝(기본 13). 전반은 N-1라운드(발로란트 13/12와 같은 비율). 짧은 경기 확인용.
	if (UGameplayStatics::HasOption(Options, TEXT("WinRounds")))
	{
		RoundsToWin = FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("WinRounds"), RoundsToWin), 1, 13);
		RoundsPerHalf = FMath::Max(RoundsToWin - 1, 1);
	}

	auto ReadSeconds = [&Options](const TCHAR* Key, float& InOutSeconds)
	{
		const FString Value = UGameplayStatics::ParseOption(Options, Key);
		if (!Value.IsEmpty())
		{
			InOutSeconds = FMath::Max(FCString::Atof(*Value), 0.1f);
		}
	};
	ReadSeconds(TEXT("PreMatchTime"), PreMatchDelaySeconds);
	bLobby = UGameplayStatics::HasOption(Options, TEXT("Lobby"));
	InitRangeOptions(Options);
	if (UGameplayStatics::HasOption(Options, TEXT("MinPlayers")))
	{
		LobbyMinPlayers = FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("MinPlayers"), LobbyMinPlayers), 1, 10);
	}
	ReadSeconds(TEXT("LobbyCountdown"), LobbyCountdownSeconds);
	ReadSeconds(TEXT("BuyTime"), BuyPhaseSeconds);
	ReadSeconds(TEXT("RoundTime"), RoundSeconds);
	ReadSeconds(TEXT("RoundEndTime"), RoundEndSeconds);
	ReadSeconds(TEXT("MatchEndTime"), MatchEndSeconds);
	ReadSeconds(TEXT("SpikeTime"), SpikeDetonationSeconds);
	ReadSeconds(TEXT("SelectTime"), AgentSelectSeconds);
	ReadSeconds(TEXT("SurrenderVoteTime"), SurrenderVoteSeconds);
	if (UGameplayStatics::HasOption(Options, TEXT("SurrenderRound")))
	{
		SurrenderMinRound = FMath::Max(UGameplayStatics::GetIntOption(Options, TEXT("SurrenderRound"), SurrenderMinRound), 1);
	}

	// 잠수 감지(8-2, ?AfkSeconds=90). 0이면 끔.
	if (UGameplayStatics::HasOption(Options, TEXT("AfkSeconds")))
	{
		AfkKickSeconds = FMath::Max(static_cast<float>(UGameplayStatics::GetIntOption(Options, TEXT("AfkSeconds"), 0)), 0.0f);
	}
	if (AfkKickSeconds > 0.0f)
	{
		GetWorldTimerManager().SetTimer(AfkTimerHandle, this, &AValorMatchGameMode::CheckAfkPlayers, 1.0f, true);
	}

	InitMapPool(Options);

	// 연습용 봇 설정(?BotMode=Fight?BotSkill=Hard). 모르는 값은 무시한다.
	ValorBotRules::ParseBehavior(UGameplayStatics::ParseOption(Options, TEXT("BotMode")), BotBehavior);
	ValorBotRules::ParseSkill(UGameplayStatics::ParseOption(Options, TEXT("BotSkill")), BotSkill);
}

void AValorMatchGameMode::InitGameState()
{
	Super::InitGameState();

	if (AValorGameState* ValorGameState = GetValorGameState())
	{
		ValorGameState->SetUsesRounds(true);
		ValorGameState->SetFreezeDuringBuyPhase(bFreezePlayersDuringBuyPhase);
		ValorGameState->SetBlockFireDuringBuyPhase(bBlockFireDuringBuyPhase);
		ValorGameState->SetRoundPhase(EValorRoundPhase::WaitingToStart, 0.0f);
		ValorGameState->SetAgentRoster(AvailableAgents);
		ValorGameState->SetLobbyMinPlayers(bLobby ? LobbyMinPlayers : 0);
		// 사격장(8-6): 구매 단계에도 움직이고 쏜다.
		ValorGameState->SetPracticeRange(bPracticeRange);
		if (bPracticeRange)
		{
			ValorGameState->SetFreezeDuringBuyPhase(false);
			ValorGameState->SetBlockFireDuringBuyPhase(false);
		}
	}
}

AValorGameState* AValorMatchGameMode::GetValorGameState() const
{
	return GetGameState<AValorGameState>();
}

void AValorMatchGameMode::GetMatchPlayers(TArray<AController*>& OutControllers) const
{
	OutControllers.Reset();
	for (FConstControllerIterator It = GetWorld()->GetControllerIterator(); It; ++It)
	{
		AController* Controller = It->Get();
		const AValorPlayerState* PlayerState = Controller ? Controller->GetPlayerState<AValorPlayerState>() : nullptr;
		if (PlayerState && PlayerState->GetTeam() != EValorTeam::None)
		{
			OutControllers.Add(Controller);
		}
	}
}

int32 AValorMatchGameMode::CountPlayers(EValorTeam Team) const
{
	TArray<AController*> Controllers;
	GetMatchPlayers(Controllers);
	return Controllers.FilterByPredicate([Team](const AController* Controller) { return ValorTeams::GetTeamOf(Controller) == Team; }).Num();
}

int32 AValorMatchGameMode::CountAlivePlayers(EValorTeam Team) const
{
	TArray<AController*> Controllers;
	GetMatchPlayers(Controllers);
	int32 Alive = 0;
	for (const AController* Controller : Controllers)
	{
		const AValorCharacter* Character = Cast<AValorCharacter>(Controller->GetPawn());
		if (ValorTeams::GetTeamOf(Controller) == Team && Character && Character->IsAlive())
		{
			++Alive;
		}
	}
	// 나간 사람이 남긴 캐릭터도 살아 있으면 센다(8-1: 마지막 한 명이 나가도 바로 전멸이 아니다).
	for (const TWeakObjectPtr<AValorCharacter>& Abandoned : AbandonedPawns)
	{
		Alive += Abandoned.IsValid() && Abandoned->IsAlive() && Abandoned->GetAbandonedTeam() == Team ? 1 : 0;
	}
	return Alive;
}

EValorTeam AValorMatchGameMode::PickTeamForNewPlayer(int32 CountA, int32 CountB)
{
	return CountB < CountA ? EValorTeam::TeamB : EValorTeam::TeamA;
}

// ======================================================================================
// 접속
// ======================================================================================

void AValorMatchGameMode::HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer)
{
	AValorPlayerState* PlayerState = NewPlayer ? NewPlayer->GetPlayerState<AValorPlayerState>() : nullptr;
	if (!PlayerState)
	{
		return;
	}

	// 경기 중에 나갔던 사람이면 팀·요원·크레딧·기록을 되돌린다. 처음 온 사람은 인원이 적은 팀(나간 사람의 자리도 센다).
	const bool bRestored = RestoreDisconnectedPlayer(*PlayerState);
	// 같은 라운드에 돌아왔고 남겨 둔 캐릭터가 살아 있으면 이어받는다(8-1).
	AValorCharacter* AbandonedPawn = bRestored ? TakeAbandonedPawn(PlayerState->GetUniqueId()) : nullptr;
	if (!bRestored)
	{
		// 사격장(8-6): 사람은 모두 A 팀(봇이 B 팀 과녁).
		const EValorTeam NewTeam = bPracticeRange ? EValorTeam::TeamA : PickTeamForNewPlayer(CountTeamSlots(EValorTeam::TeamA), CountTeamSlots(EValorTeam::TeamB));
		PlayerState->SetTeam(NewTeam);
		PlayerState->SetCredits(RoundNumber > 0 && ValorMatchRules::IsOvertimeRound(RoundNumber, RoundsPerHalf) ? OvertimeCredits : ValorMatchEconomy::GetEconomyResetCredits(GetValorGameState(), StartingCredits));
		EnsureAgent(*PlayerState);
		RefreshAbilityChargesForRound(*PlayerState, true);
	}
	const EValorTeam Team = PlayerState->GetTeam();
	UE_LOG(LogValorMatch, Log, TEXT("%s %s → %s"), *PlayerState->GetPlayerName(), bRestored ? TEXT("재접속") : TEXT("접속"), Team == EValorTeam::TeamA ? TEXT("TeamA") : TEXT("TeamB"));

	// 첫 플레이어가 들어오면 잠시(다른 접속을 기다리는 시간) 뒤 첫 라운드를 시작한다.
	if (!bMatchScheduled)
	{
		bMatchScheduled = true;
		// 대기실이면 시간 없이(0) 기다린다(아래에서 인원이 차면 카운트다운). HUD는 대기실 안내를 보여 준다.
		SetPhase(EValorRoundPhase::WaitingToStart, bLobby || bHeldByStartScreen ? 0.0f : FMath::Max(PreMatchDelaySeconds, 0.1f));
	}
	UpdateLobbyCountdown();

	// 남겨 둔 캐릭터를 이어받거나, 대기·구매 단계면 바로 팀 스폰에 세우고, 교전 중이면 다음 라운드까지 기다린다(관전).
	if (AbandonedPawn)
	{
		AbandonedPawn->ClearAbandoned();
		NewPlayer->Possess(AbandonedPawn);
		UE_LOG(LogValorMatch, Log, TEXT("  남겨 둔 캐릭터를 이어받음"));
	}
	else if (CurrentPhase == EValorRoundPhase::WaitingToStart || CurrentPhase == EValorRoundPhase::AgentSelect || CurrentPhase == EValorRoundPhase::BuyPhase)
	{
		RebuildSpawnBases();
		const AValorGameState* ValorGameState = GetValorGameState();
		const EValorTeamSide Side = ValorGameState ? ValorGameState->GetSideOfTeam(Team) : EValorTeamSide::Attack;
		// 구매 단계에 나갔다 돌아온 사람은 남겨 둔 장비(CarriedLoadout)를 그대로 받는다. 처음 온 사람은 가져갈 장비가 없다.
		SpawnForRound(NewPlayer, CountPlayers(Team) - 1, true);
		UE_LOG(LogValorMatch, Log, TEXT("  %s 스폰에 세움"), Side == EValorTeamSide::Attack ? TEXT("공격") : TEXT("수비"));
		if (CurrentPhase == EValorRoundPhase::BuyPhase)
		{
			// 이번 라운드 전멸 판정에 넣는다(혼자 남은 팀원이 구매 단계에 나갔다 돌아온 경우 등).
			(Team == EValorTeam::TeamA ? bTeamAHadPlayers : bTeamBHadPlayers) = true;
		}
	}

	// 우리 팀 항복 투표가 진행 중이면 새로 온 사람도 투표한다(필요한 표가 늘고, 새 사람에게 투표 창이 뜬다).
	if (IsSurrenderVoteActive(Team))
	{
		UpdateSurrenderVote(Team);
	}
}

bool AValorMatchGameMode::PlayerCanRestart_Implementation(APlayerController* Player)
{
	// 부활은 라운드 시작에만 한다(관전 중 클릭으로 RestartPlayer가 불리는 엔진 기본 경로를 막는다).
	return false;
}

void AValorMatchGameMode::Logout(AController* Exiting)
{
	Super::Logout(Exiting);

	// 경기 중이면 자리를 남겨 둔다(팀을 지우기 전에 복사한다).
	if (Exiting)
	{
		SaveDisconnectedPlayer(*Exiting);
	}

	// 나간 사람의 팀이 그 사람만 남아 있었다면 전멸로 끝난다. 나간 컨트롤러는 다음 프레임에 목록에서 빠지므로 바로 세지 않는다.
	if (AValorPlayerState* PlayerState = Exiting ? Exiting->GetPlayerState<AValorPlayerState>() : nullptr)
	{
		PlayerState->SetTeam(EValorTeam::None);
	}

	// 나간 사람이 스파이크를 들고 있었으면 그 자리에 떨어진다(스파이크 틱이 소지자 없음을 보고 처리한다).
	if (IsRoundLive())
	{
		CheckElimination();
	}

	// 대기실 인원·빈 서버: 나간 컨트롤러는 다음 프레임에 목록에서 빠지므로 그때 센다.
	GetWorldTimerManager().SetTimerForNextTick(this, &AValorMatchGameMode::HandlePlayerLeft);
}

void AValorMatchGameMode::HandlePlayerLeft()
{
	// 항복 투표: 나간 사람의 표는 빠지고 필요한 표도 준다(남은 사람이 모두 찬성했으면 통과).
	for (const EValorTeam Team : {EValorTeam::TeamA, EValorTeam::TeamB})
	{
		if (IsSurrenderVoteActive(Team))
		{
			UpdateSurrenderVote(Team);
		}
	}

	// 시작 화면에 있던 PIE 창을 닫았으면 남은 창끼리 시작한다.
	UpdateStartScreenHold();

	if (IsWaitingInLobby())
	{
		UpdateLobbyCountdown();
		return;
	}
	// 데디 서버에 사람이 아무도 없으면 경기를 접는다. 그러지 않으면 빈 서버가 혼자 라운드를 돌리고,
	// 다음에 들어온 사람이 남의 경기 중간(점수·라운드가 진행된 상태)에 떨어진다.
	if (bMatchScheduled && GetNumPlayers() == 0)
	{
		ReturnToWaiting(TEXT("사람이 모두 나감"));
	}
}

// ======================================================================================
// 재접속(7-2)
// ======================================================================================

void AValorMatchGameMode::SaveDisconnectedPlayer(AController& Exiting)
{
	AValorPlayerState* PlayerState = Exiting.GetPlayerState<AValorPlayerState>();
	AGameStateBase* BaseGameState = GameState;
	UWorld* World = GetWorld();
	if (!PlayerState || !BaseGameState || !World || World->bIsTearingDown || PlayerState->IsABot() || PlayerState->GetTeam() == EValorTeam::None)
	{
		return;
	}
	if (!ValorMatchRules::ShouldKeepDisconnectedPlayer(RoundNumber, CurrentPhase))
	{
		return;
	}
	// 같은 사람을 알아보는 열쇠는 온라인 ID다(Null 서브시스템도 클라 프로세스마다 ID를 준다). 없으면 남기지 않는다.
	const FUniqueNetIdRepl& UniqueId = PlayerState->GetUniqueId();
	if (!UniqueId.IsValid())
	{
		UE_LOG(LogValorMatch, Warning, TEXT("%s: 온라인 ID가 없어 재접속 자리를 남기지 않습니다"), *PlayerState->GetPlayerName());
		return;
	}

	// 장비: 구매 단계에 나가면 지금 장비와 이번 라운드 구매를 남긴다(돌아오면 그대로 받고, 되팔 수도 있다). 그 밖에는 캐릭터와 함께 없어진다.
	// 장비는 캐릭터를 치우기 직전에 HandlePawnLeavingGame이 CarriedLoadout에 적어 두었다(여기서는 캐릭터가 이미 없다).
	if (!ValorMatchRules::ShouldKeepLoadoutOnLeave(CurrentPhase) || !PlayerState->CarriedLoadout.bValid)
	{
		PlayerState->CarriedLoadout = FValorCarriedLoadout();
		PlayerState->ClearRoundPurchases();
	}

	// 같은 ID의 옛 기록이 남아 있으면(드물다) 새 것으로 바꾼다.
	for (int32 Index = DisconnectedPlayers.Num() - 1; Index >= 0; --Index)
	{
		AValorPlayerState* Old = DisconnectedPlayers[Index];
		if (!Old || Old->GetUniqueId() == UniqueId)
		{
			if (Old)
			{
				Old->SetUniqueId(FUniqueNetIdRepl());
				Old->Destroy();
			}
			DisconnectedPlayers.RemoveAt(Index);
		}
	}

	// 엔진 AGameMode의 비활성 PlayerState와 같은 방법: 복사본을 만들어 점수판 목록에서 빼고 복제하지 않는다.
	AValorPlayerState* Saved = Cast<AValorPlayerState>(PlayerState->Duplicate());
	if (!Saved)
	{
		return;
	}
	BaseGameState->RemovePlayerState(Saved);
	Saved->SetReplicates(false);
	Saved->SetIsInactive(true);
	DisconnectedPlayers.Add(Saved);
	RefreshDisconnectedView();
	UE_LOG(LogValorMatch, Log, TEXT("%s 나감: 자리를 남겨 둠(라운드 %d, 크레딧 %d, 장비 %s)"), *Saved->GetPlayerName(), RoundNumber, Saved->GetCredits(),
		Saved->CarriedLoadout.bValid ? TEXT("남김") : TEXT("없음"));
}

void AValorMatchGameMode::HandlePawnLeavingGame(AController& Leaving)
{
	AValorPlayerState* PlayerState = Leaving.GetPlayerState<AValorPlayerState>();
	const AValorCharacter* Character = Cast<AValorCharacter>(Leaving.GetPawn());
	if (PlayerState && Character && Character->IsAlive() && ValorMatchRules::ShouldKeepLoadoutOnLeave(CurrentPhase))
	{
		PlayerState->CarriedLoadout = CaptureLoadout(*Character);
	}
}

bool AValorMatchGameMode::TryAbandonPawn(AController& Leaving)
{
	// 사격장(8-6)은 늘 구매 단계라 남긴 캐릭터가 치워지지 않는다. 남기지 않는다.
	if (bPracticeRange)
	{
		return false;
	}
	AValorPlayerState* PlayerState = Leaving.GetPlayerState<AValorPlayerState>();
	AValorCharacter* Character = Cast<AValorCharacter>(Leaving.GetPawn());
	const UWorld* World = GetWorld();
	if (!PlayerState || !Character || !World || World->bIsTearingDown || PlayerState->IsABot() || PlayerState->GetTeam() == EValorTeam::None
		|| !PlayerState->GetUniqueId().IsValid() || !Character->IsAlive())
	{
		return false;
	}
	// 보관 기록을 남기는 경우에만(SaveDisconnectedPlayer와 같은 조건 + 라운드 진행 중).
	if (!ValorMatchRules::ShouldKeepDisconnectedPlayer(RoundNumber, CurrentPhase) || !ValorMatchRules::ShouldKeepAbandonedPawn(CurrentPhase))
	{
		return false;
	}
	Character->SetAbandoned(PlayerState->GetTeam(), PlayerState->GetPlayerName(), PlayerState->GetUniqueId());
	Leaving.UnPossess();
	AbandonedPawns.Add(Character);
	UE_LOG(LogValorMatch, Log, TEXT("%s 나감: 캐릭터를 그 자리에 남김"), *PlayerState->GetPlayerName());
	return true;
}

AValorCharacter* AValorMatchGameMode::FindAbandonedPawn(const FString& OwnerName) const
{
	for (const TWeakObjectPtr<AValorCharacter>& Abandoned : AbandonedPawns)
	{
		if (Abandoned.IsValid() && Abandoned->GetAbandonedName() == OwnerName)
		{
			return Abandoned.Get();
		}
	}
	return nullptr;
}

AValorPlayerState* AValorMatchGameMode::FindDisconnectedPlayerById(const FUniqueNetIdRepl& UniqueId) const
{
	if (!UniqueId.IsValid())
	{
		return nullptr;
	}
	for (AValorPlayerState* Saved : DisconnectedPlayers)
	{
		if (Saved && Saved->GetUniqueId() == UniqueId)
		{
			return Saved;
		}
	}
	return nullptr;
}

AValorPlayerState* AValorMatchGameMode::ResolveVictimState(AValorCharacter& Victim) const
{
	if (Victim.IsAbandoned())
	{
		return FindDisconnectedPlayerById(Victim.GetAbandonedOwnerId());
	}
	return Super::ResolveVictimState(Victim);
}

void AValorMatchGameMode::ClearAbandonedPawns(bool bCaptureLoadout)
{
	for (const TWeakObjectPtr<AValorCharacter>& Abandoned : AbandonedPawns)
	{
		AValorCharacter* Character = Abandoned.Get();
		if (!Character)
		{
			continue;
		}
		if (AValorPlayerState* Saved = Character->IsAbandoned() ? FindDisconnectedPlayerById(Character->GetAbandonedOwnerId()) : nullptr)
		{
			Saved->CarriedLoadout = bCaptureLoadout && Character->IsAlive() ? CaptureLoadout(*Character) : FValorCarriedLoadout();
		}
		Character->Destroy();
	}
	AbandonedPawns.Reset();
}

AValorCharacter* AValorMatchGameMode::TakeAbandonedPawn(const FUniqueNetIdRepl& UniqueId)
{
	if (!UniqueId.IsValid())
	{
		return nullptr;
	}
	for (int32 Index = AbandonedPawns.Num() - 1; Index >= 0; --Index)
	{
		AValorCharacter* Character = AbandonedPawns[Index].Get();
		if (Character && Character->IsAbandoned() && Character->GetAbandonedOwnerId() == UniqueId && Character->IsAlive())
		{
			AbandonedPawns.RemoveAt(Index);
			return Character;
		}
	}
	return nullptr;
}

bool AValorMatchGameMode::RestoreDisconnectedPlayer(AValorPlayerState& PlayerState)
{
	const FUniqueNetIdRepl& UniqueId = PlayerState.GetUniqueId();
	if (!UniqueId.IsValid())
	{
		return false;
	}
	const int32 Index = DisconnectedPlayers.IndexOfByPredicate([&UniqueId](const AValorPlayerState* Saved) { return Saved && Saved->GetUniqueId() == UniqueId; });
	if (Index == INDEX_NONE)
	{
		return false;
	}

	AValorPlayerState* Saved = DisconnectedPlayers[Index];
	DisconnectedPlayers.RemoveAt(Index);
	RefreshDisconnectedView();
	Saved->CopyMatchRecordTo(PlayerState);
	// 이름은 클라가 곧 보내지만, 그 전에도 점수판에 원래 이름이 보이도록.
	PlayerState.SetPlayerName(Saved->GetPlayerName());
	Saved->SetUniqueId(FUniqueNetIdRepl());
	Saved->Destroy();

	// 요원: 그사이 같은 팀이 그 요원을 확정했으면 비운다. 요원 선택이 끝난 뒤라면 남은 요원으로 확정한다.
	const UClass* AgentBefore = PlayerState.GetAgentClass();
	if (AgentBefore && GetAgentsLockedByTeam(PlayerState.GetTeam(), &PlayerState).Contains(AgentBefore))
	{
		PlayerState.SetAgentClass(nullptr);
		PlayerState.SetAgentLocked(false);
	}
	if (CurrentPhase != EValorRoundPhase::AgentSelect && !PlayerState.IsAgentLocked())
	{
		LockFallbackAgent(PlayerState);
	}
	EnsureAgent(PlayerState);
	if (PlayerState.GetAgentClass() != AgentBefore)
	{
		RefreshAbilityChargesForRound(PlayerState, true);
	}

	UE_LOG(LogValorMatch, Log, TEXT("%s 재접속: 기록을 되돌림(크레딧 %d, %d/%d/%d, 궁극기 %d, 장비 %s)"), *PlayerState.GetPlayerName(), PlayerState.GetCredits(), PlayerState.GetKills(),
		PlayerState.GetDeaths(), PlayerState.GetAssists(), PlayerState.GetUltimatePoints(), PlayerState.CarriedLoadout.bValid ? TEXT("있음") : TEXT("없음"));
	return true;
}

void AValorMatchGameMode::ClearDisconnectedPlayers()
{
	ClearAbandonedPawns(false);
	for (AValorPlayerState* Saved : DisconnectedPlayers)
	{
		if (Saved)
		{
			// 세션 등록을 지우지 않도록 ID를 먼저 비운다(엔진 AGameMode와 같다).
			Saved->SetUniqueId(FUniqueNetIdRepl());
			Saved->Destroy();
		}
	}
	DisconnectedPlayers.Reset();
	RefreshDisconnectedView();
}

void AValorMatchGameMode::RefreshDisconnectedView()
{
	AValorGameState* ValorGameState = GetValorGameState();
	if (!ValorGameState)
	{
		return;
	}
	TArray<FValorDisconnectedPlayerView> Views;
	for (const AValorPlayerState* Saved : DisconnectedPlayers)
	{
		if (!Saved)
		{
			continue;
		}
		FValorDisconnectedPlayerView& View = Views.AddDefaulted_GetRef();
		View.PlayerName = Saved->GetPlayerName();
		View.Team = Saved->GetTeam();
		View.AgentClass = Saved->GetAgentClass();
		View.Kills = Saved->GetKills();
		View.Deaths = Saved->GetDeaths();
		View.Assists = Saved->GetAssists();
		View.CombatScore = Saved->GetCombatScore();
		View.Credits = Saved->GetCredits();
		View.UltimatePoints = Saved->GetUltimatePoints();
	}
	ValorGameState->SetDisconnectedPlayers(Views);
}

// ======================================================================================
// 잠수 감지(8-2)
// ======================================================================================

void AValorMatchGameMode::CheckAfkPlayers()
{
	UWorld* World = GetWorld();
	const AValorGameState* ValorGameState = GetValorGameState();
	if (!World || !ValorGameState || AfkKickSeconds <= 0.0f)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	TArray<AValorPlayerController*> ToKick;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		AValorPlayerController* Controller = Cast<AValorPlayerController>(It->Get());
		const AValorPlayerState* PlayerState = Controller ? Controller->GetPlayerState<AValorPlayerState>() : nullptr;
		if (!PlayerState || PlayerState->IsABot() || PlayerState->GetTeam() == EValorTeam::None)
		{
			continue;
		}
		const AValorCharacter* Character = Cast<AValorCharacter>(Controller->GetPawn());
		const bool bCount = ValorAfkRules::ShouldCountIdle(CurrentPhase, Character && Character->IsAlive());
		// 세지 않는 동안은 입력이 있는 것으로 친다(라운드가 시작되면 0초부터).
		if (!bCount)
		{
			Controller->ResetActivity(Now);
		}
		const EValorAfkState State = bCount ? ValorAfkRules::Evaluate(static_cast<float>(Now - Controller->GetLastActivityServerTime()), AfkKickSeconds) : EValorAfkState::Active;
		if (State == EValorAfkState::Kick)
		{
			ToKick.Add(Controller);
		}
		else if ((State == EValorAfkState::Warning) != Controller->bAfkWarned)
		{
			Controller->bAfkWarned = State == EValorAfkState::Warning;
			// 서버 월드 시간 기준(클라는 GameState의 서버 시간으로 남은 초를 센다).
			Controller->ClientAfkWarning(Controller->bAfkWarned ? static_cast<float>(Controller->GetLastActivityServerTime() + AfkKickSeconds) : -1.0f);
		}
	}

	for (AValorPlayerController* Controller : ToKick)
	{
		const AValorPlayerState* PlayerState = Controller->GetPlayerState<AValorPlayerState>();
		UE_LOG(LogValorMatch, Log, TEXT("%s: %.0f초 동안 입력이 없어 내보냄"), PlayerState ? *PlayerState->GetPlayerName() : TEXT("?"), AfkKickSeconds);
		// 엔진 KickPlayer는 캐릭터를 바로 지우므로, 나간 사람처럼 먼저 캐릭터를 그 자리에 남긴다(8-1).
		HandlePawnLeavingGame(*Controller);
		TryAbandonPawn(*Controller);
		if (GameSession)
		{
			GameSession->KickPlayer(Controller, FText::FromString(ValorAfkRules::GetKickReason()));
		}
	}
}

// ======================================================================================
// 대기실 팀 바꾸기(7-7)
// ======================================================================================

void AValorMatchGameMode::HandleTeamSwitchRequest(AController* Player)
{
	AValorPlayerState* PlayerState = Player ? Player->GetPlayerState<AValorPlayerState>() : nullptr;
	if (!PlayerState)
	{
		return;
	}
	const EValorTeam CurrentTeam = PlayerState->GetTeam();
	const EValorTeam NewTeam = ValorTeams::GetOpposingTeam(CurrentTeam);
	const EValorTeamSwitchBlock Block = ValorLobbyRules::CanSwitchTeam(CurrentPhase, RoundNumber, CurrentTeam, CountTeamSlots(NewTeam));
	if (Block == EValorTeamSwitchBlock::None)
	{
		PlayerState->SetTeam(NewTeam);
		RebuildSpawnBases();
		SpawnForRound(Player, CountPlayers(NewTeam) - 1, false);
		UE_LOG(LogValorMatch, Log, TEXT("%s 팀 바꿈 → %s"), *PlayerState->GetPlayerName(), NewTeam == EValorTeam::TeamA ? TEXT("TeamA") : TEXT("TeamB"));
	}
	if (AValorPlayerController* ValorController = Cast<AValorPlayerController>(Player))
	{
		ValorController->ClientChatNotice(ValorLobbyRules::GetSwitchMessage(Block, NewTeam));
	}
}

const AValorPlayerState* AValorMatchGameMode::FindDisconnectedPlayer(const FString& PlayerName) const
{
	for (const AValorPlayerState* Saved : DisconnectedPlayers)
	{
		if (Saved && Saved->GetPlayerName() == PlayerName)
		{
			return Saved;
		}
	}
	return nullptr;
}

int32 AValorMatchGameMode::CountTeamSlots(EValorTeam Team) const
{
	int32 Slots = CountPlayers(Team);
	for (const AValorPlayerState* Saved : DisconnectedPlayers)
	{
		Slots += Saved && Saved->GetTeam() == Team ? 1 : 0;
	}
	return Slots;
}

void AValorMatchGameMode::PrepareStateForRound(AValorPlayerState& PlayerState, bool bEconomyReset, bool bOvertime) const
{
	PlayerState.ClearRoundPurchases();
	EnsureAgent(PlayerState);
	RefreshAbilityChargesForRound(PlayerState, bEconomyReset);
	if (bEconomyReset)
	{
		PlayerState.SetCredits(ValorMatchEconomy::GetEconomyResetCredits(GetValorGameState(), StartingCredits));
	}
	else if (bOvertime)
	{
		PlayerState.SetCredits(OvertimeCredits);
	}
}

void AValorMatchGameMode::UpdateStartScreenHold()
{
	const UWorld* World = GetWorld();
	bool bHold = false;
	if (World && World->IsPlayInEditor() && CurrentPhase == EValorRoundPhase::WaitingToStart)
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			const AValorPlayerController* Controller = Cast<AValorPlayerController>(It->Get());
			bHold |= Controller && Controller->IsAtPieStartScreen();
		}
	}
	if (bHold == bHeldByStartScreen)
	{
		return;
	}
	bHeldByStartScreen = bHold;
	if (CurrentPhase != EValorRoundPhase::WaitingToStart || !bMatchScheduled)
	{
		return;
	}
	UE_LOG(LogValorMatch, Log, TEXT("시작 화면: %s"), bHold ? TEXT("모두 플레이를 누를 때까지 기다림") : TEXT("시작"));
	if (bHold)
	{
		SetPhase(EValorRoundPhase::WaitingToStart, 0.0f);
	}
	else if (bLobby)
	{
		UpdateLobbyCountdown();
	}
	else if (GetNumPlayers() > 0)
	{
		// 더 기다릴 사람이 없으므로 접속 대기 없이 곧바로 요원 선택(또는 첫 라운드)으로 넘어간다.
		GetWorldTimerManager().ClearTimer(PhaseTimerHandle);
		HandlePhaseTimerExpired();
	}
}

void AValorMatchGameMode::UpdateLobbyCountdown()
{
	if (!IsWaitingInLobby() || bHeldByStartScreen)
	{
		return;
	}
	const int32 Humans = GetNumPlayers();
	const bool bCountingDown = GetWorldTimerManager().IsTimerActive(PhaseTimerHandle);
	if (Humans >= LobbyMinPlayers && !bCountingDown)
	{
		UE_LOG(LogValorMatch, Log, TEXT("대기실: %d/%d명, %.0f초 뒤 시작"), Humans, LobbyMinPlayers, LobbyCountdownSeconds);
		SetPhase(EValorRoundPhase::WaitingToStart, LobbyCountdownSeconds);
	}
	else if (Humans < LobbyMinPlayers && bCountingDown)
	{
		UE_LOG(LogValorMatch, Log, TEXT("대기실: %d/%d명으로 줄어 다시 기다림"), Humans, LobbyMinPlayers);
		SetPhase(EValorRoundPhase::WaitingToStart, 0.0f);
	}
}

// ======================================================================================
// 항복 투표(7-3)
// ======================================================================================

AValorMatchGameMode::FSurrenderVoteState* AValorMatchGameMode::GetSurrenderVote(EValorTeam Team)
{
	return Team == EValorTeam::TeamA ? &SurrenderVoteA : Team == EValorTeam::TeamB ? &SurrenderVoteB : nullptr;
}

const AValorMatchGameMode::FSurrenderVoteState* AValorMatchGameMode::GetSurrenderVote(EValorTeam Team) const
{
	return Team == EValorTeam::TeamA ? &SurrenderVoteA : Team == EValorTeam::TeamB ? &SurrenderVoteB : nullptr;
}

bool AValorMatchGameMode::IsSurrenderVoteActive(EValorTeam Team) const
{
	const FSurrenderVoteState* Vote = GetSurrenderVote(Team);
	return Vote && Vote->bActive;
}

int32 AValorMatchGameMode::GetSurrenderUsedPeriod(EValorTeam Team) const
{
	const FSurrenderVoteState* Vote = GetSurrenderVote(Team);
	return Vote ? Vote->UsedPeriod : -1;
}

void AValorMatchGameMode::GetSurrenderVoters(EValorTeam Team, TArray<AValorPlayerController*>& OutVoters) const
{
	OutVoters.Reset();
	TArray<AController*> Controllers;
	GetMatchPlayers(Controllers);
	for (AController* Controller : Controllers)
	{
		AValorPlayerController* PlayerController = Cast<AValorPlayerController>(Controller);
		const APlayerState* PlayerState = PlayerController ? PlayerController->PlayerState : nullptr;
		if (PlayerState && !PlayerState->IsABot() && ValorTeams::GetTeamOf(PlayerController) == Team)
		{
			OutVoters.Add(PlayerController);
		}
	}
}

void AValorMatchGameMode::HandleSurrenderVote(AController* Voter, bool bYes)
{
	AValorPlayerController* VoterController = Cast<AValorPlayerController>(Voter);
	APlayerState* VoterState = VoterController ? VoterController->PlayerState : nullptr;
	const EValorTeam Team = ValorTeams::GetTeamOf(VoterController);
	FSurrenderVoteState* Vote = GetSurrenderVote(Team);
	if (!VoterState || !Vote)
	{
		return;
	}

	if (!Vote->bActive)
	{
		// 반대(F6)로는 투표를 시작하지 않는다.
		if (!bYes)
		{
			return;
		}
		const EValorSurrenderBlock Block = ValorSurrenderRules::CanStartVote(CurrentPhase, RoundNumber, SurrenderMinRound, Vote->UsedPeriod, false, RoundsPerHalf);
		if (Block != EValorSurrenderBlock::None)
		{
			VoterController->ClientSurrenderNotice(ValorSurrenderRules::GetBlockMessage(Block, SurrenderMinRound));
			return;
		}

		Vote->bActive = true;
		Vote->CallerName = VoterState->GetPlayerName();
		Vote->UsedPeriod = ValorSurrenderRules::GetVotePeriod(RoundNumber, RoundsPerHalf);
		Vote->EndTime = GetWorld()->GetTimeSeconds() + SurrenderVoteSeconds;
		Vote->Votes.Reset();
		GetWorldTimerManager().SetTimer(Vote->TimerHandle, FTimerDelegate::CreateUObject(this, &AValorMatchGameMode::HandleSurrenderVoteExpired, Team),
			SurrenderVoteSeconds, false);
		UE_LOG(LogValorMatch, Log, TEXT("항복 투표 시작: %s (%s, 라운드 %d)"), *Vote->CallerName, Team == EValorTeam::TeamA ? TEXT("TeamA") : TEXT("TeamB"), RoundNumber);
	}

	// 한 사람은 한 번만 투표한다(바꿀 수 없다).
	const bool bAlreadyVoted = Vote->Votes.ContainsByPredicate([VoterState](const TPair<TWeakObjectPtr<APlayerState>, bool>& Entry) { return Entry.Key.Get() == VoterState; });
	if (!bAlreadyVoted)
	{
		Vote->Votes.Emplace(VoterState, bYes);
		UE_LOG(LogValorMatch, Log, TEXT("  항복 투표: %s %s"), *VoterState->GetPlayerName(), bYes ? TEXT("찬성") : TEXT("반대"));
	}
	UpdateSurrenderVote(Team);
}

void AValorMatchGameMode::HandleSurrenderVoteExpired(EValorTeam Team)
{
	UpdateSurrenderVote(Team, true);
}

void AValorMatchGameMode::UpdateSurrenderVote(EValorTeam Team, bool bTimeExpired)
{
	FSurrenderVoteState* Vote = GetSurrenderVote(Team);
	if (!Vote || !Vote->bActive)
	{
		return;
	}

	// 지금 접속 중인 사람의 표만 센다.
	TArray<AValorPlayerController*> Voters;
	GetSurrenderVoters(Team, Voters);
	int32 YesVotes = 0;
	int32 NoVotes = 0;
	for (const AValorPlayerController* Voter : Voters)
	{
		for (const TPair<TWeakObjectPtr<APlayerState>, bool>& Entry : Vote->Votes)
		{
			if (Entry.Key.Get() == Voter->PlayerState)
			{
				(Entry.Value ? YesVotes : NoVotes) += 1;
			}
		}
	}

	const EValorSurrenderResult Result = ValorSurrenderRules::EvaluateVote(YesVotes, NoVotes, Voters.Num(), bTimeExpired);
	if (Result == EValorSurrenderResult::None)
	{
		SendSurrenderVote(Team, EValorSurrenderResult::None);
		return;
	}

	Vote->bActive = false;
	GetWorldTimerManager().ClearTimer(Vote->TimerHandle);
	UE_LOG(LogValorMatch, Log, TEXT("항복 투표 %s: %s 찬성 %d / %d, 반대 %d%s"), Result == EValorSurrenderResult::Passed ? TEXT("통과") : TEXT("실패"),
		Team == EValorTeam::TeamA ? TEXT("TeamA") : TEXT("TeamB"), YesVotes, Voters.Num(), NoVotes, bTimeExpired ? TEXT(" (시간 끝)") : TEXT(""));
	SendSurrenderVote(Team, Result);
	if (Result == EValorSurrenderResult::Passed)
	{
		ConcedeMatch(Team);
	}
}

void AValorMatchGameMode::SendSurrenderVote(EValorTeam Team, EValorSurrenderResult Result) const
{
	TArray<AValorPlayerController*> Voters;
	GetSurrenderVoters(Team, Voters);
	for (AValorPlayerController* Voter : Voters)
	{
		SendSurrenderVoteTo(*Voter, Result);
	}
}

void AValorMatchGameMode::SendSurrenderVoteTo(AValorPlayerController& Voter, EValorSurrenderResult Result) const
{
	const FSurrenderVoteState* Vote = GetSurrenderVote(ValorTeams::GetTeamOf(&Voter));
	if (!Vote)
	{
		return;
	}

	TArray<AValorPlayerController*> Voters;
	GetSurrenderVoters(ValorTeams::GetTeamOf(&Voter), Voters);
	FValorSurrenderVoteView View;
	View.bActive = Vote->bActive;
	View.CallerName = Vote->CallerName;
	View.RequiredVotes = static_cast<uint8>(FMath::Clamp(Voters.Num(), 0, 255));
	for (const TPair<TWeakObjectPtr<APlayerState>, bool>& Entry : Vote->Votes)
	{
		const APlayerState* EntryState = Entry.Key.Get();
		if (!EntryState)
		{
			continue;
		}
		if (Entry.Value && Voters.ContainsByPredicate([EntryState](const AValorPlayerController* Other) { return Other->PlayerState == EntryState; }))
		{
			++View.YesVotes;
		}
		if (EntryState == Voter.PlayerState)
		{
			View.MyVote = Entry.Value ? 1 : -1;
		}
	}
	// 서버 월드 시간(클라는 GameState의 서버 시간 추정치로 남은 시간을 센다).
	const AGameStateBase* BaseGameState = GameState;
	const double ServerNow = BaseGameState ? BaseGameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	View.EndServerTime = static_cast<float>(ServerNow + FMath::Max(Vote->EndTime - GetWorld()->GetTimeSeconds(), 0.0));
	View.Result = Result;
	Voter.ClientSurrenderVote(View);
}

void AValorMatchGameMode::CancelSurrenderVotes(bool bResetUsage)
{
	for (FSurrenderVoteState* Vote : {&SurrenderVoteA, &SurrenderVoteB})
	{
		const bool bWasActive = Vote->bActive;
		Vote->bActive = false;
		Vote->Votes.Reset();
		GetWorldTimerManager().ClearTimer(Vote->TimerHandle);
		if (bResetUsage)
		{
			Vote->UsedPeriod = -1;
		}
		if (bWasActive)
		{
			// 화면의 투표 창을 닫는다(결과 없이).
			SendSurrenderVote(Vote == &SurrenderVoteA ? EValorTeam::TeamA : EValorTeam::TeamB, EValorSurrenderResult::None);
		}
	}
}

void AValorMatchGameMode::ConcedeMatch(EValorTeam SurrenderingTeam)
{
	AValorGameState* ValorGameState = GetValorGameState();
	const EValorTeam Winner = ValorTeams::GetOpposingTeam(SurrenderingTeam);
	if (!ValorGameState || Winner == EValorTeam::None || !ValorSurrenderRules::IsVotePhase(CurrentPhase))
	{
		return;
	}

	// 점수는 그대로 두고 경기를 끝낸다(결과 화면이 "SURRENDERED"를 보인다). 설치된 스파이크는 터지지 않는다(단계 타이머를 바꾼다).
	ValorGameState->SetMatchWinner(Winner);
	ValorGameState->SetSurrenderedTeam(SurrenderingTeam);
	FinishMatchSummary(Winner);
	UE_LOG(LogValorMatch, Log, TEXT("경기 종료: %s 항복, %s 승리 %d:%d"), SurrenderingTeam == EValorTeam::TeamA ? TEXT("TeamA") : TEXT("TeamB"),
		Winner == EValorTeam::TeamA ? TEXT("TeamA") : TEXT("TeamB"), ScoreA, ScoreB);
	SetPhase(EValorRoundPhase::MatchEnd, MatchEndSeconds);
}

// ======================================================================================
// 라운드 상태 머신
// ======================================================================================

void AValorMatchGameMode::SetPhase(EValorRoundPhase NewPhase, float DurationSeconds)
{
	CurrentPhase = NewPhase;
	// 맵 고르기(9-5): 경기 끝 결과 화면 동안 다음 맵 투표(풀이 둘 이상일 때만).
	if (NewPhase == EValorRoundPhase::MatchEnd)
	{
		StartMapVote();
	}
	// 경기가 끝나면(점수로든 항복으로든) 진행 중인 항복 투표는 의미가 없다.
	if (!ValorSurrenderRules::IsVotePhase(NewPhase))
	{
		CancelSurrenderVotes(false);
	}
	if (AValorGameState* ValorGameState = GetValorGameState())
	{
		ValorGameState->SetRoundPhase(NewPhase, DurationSeconds);
	}

	FTimerManager& TimerManager = GetWorldTimerManager();
	TimerManager.ClearTimer(PhaseTimerHandle);
	if (DurationSeconds > 0.0f)
	{
		TimerManager.SetTimer(PhaseTimerHandle, this, &AValorMatchGameMode::HandlePhaseTimerExpired, DurationSeconds, false);
	}
}

void AValorMatchGameMode::AddBot(EValorTeam Team)
{
	UWorld* World = GetWorld();
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AValorBotController* Bot = World->SpawnActor<AValorBotController>(AValorBotController::StaticClass(), FTransform::Identity, SpawnParameters);
	AValorPlayerState* PlayerState = Bot ? Bot->GetPlayerState<AValorPlayerState>() : nullptr;
	if (!PlayerState)
	{
		if (Bot)
		{
			Bot->Destroy();
		}
		return;
	}

	if (Team == EValorTeam::None)
	{
		Team = PickTeamForNewPlayer(CountTeamSlots(EValorTeam::TeamA), CountTeamSlots(EValorTeam::TeamB));
	}
	PlayerState->SetIsABot(true);
	PlayerState->SetPlayerName(FString::Printf(TEXT("Bot %d"), ++BotCount));
	Bot->SetRandomSeed(++BotSeedCounter * 7919);
	Bot->SetBotConfig(BotBehavior, BotSkill);
	PlayerState->SetTeam(Team);
	PlayerState->SetCredits(ValorMatchEconomy::GetEconomyResetCredits(GetValorGameState(), StartingCredits));
	EnsureAgent(*PlayerState);
	RefreshAbilityChargesForRound(*PlayerState, true);
	UE_LOG(LogValorMatch, Log, TEXT("%s 추가 → %s"), *PlayerState->GetPlayerName(), Team == EValorTeam::TeamA ? TEXT("TeamA") : TEXT("TeamB"));

	if (CurrentPhase == EValorRoundPhase::WaitingToStart || CurrentPhase == EValorRoundPhase::BuyPhase)
	{
		RebuildSpawnBases();
		SpawnForRound(Bot, CountPlayers(Team) - 1, false);
		if (CurrentPhase == EValorRoundPhase::BuyPhase)
		{
			// 이번 라운드 전멸 판정에 넣는다.
			(Team == EValorTeam::TeamA ? bTeamAHadPlayers : bTeamBHadPlayers) = true;
		}
	}
}

void AValorMatchGameMode::SetBotBehavior(EValorBotBehavior NewBehavior)
{
	BotBehavior = NewBehavior;
	ApplyBotConfigToAll();
}

void AValorMatchGameMode::SetBotSkill(EValorBotSkill NewSkill)
{
	BotSkill = NewSkill;
	ApplyBotConfigToAll();
}

void AValorMatchGameMode::ApplyBotConfigToAll()
{
	for (TActorIterator<AValorBotController> It(GetWorld()); It; ++It)
	{
		It->SetBotConfig(BotBehavior, BotSkill);
	}
	UE_LOG(LogValorMatch, Log, TEXT("봇 설정: %s / %s"), ValorBotRules::BehaviorName(BotBehavior), ValorBotRules::SkillName(BotSkill));
}

void AValorMatchGameMode::DebugSkipPhase()
{
	GetWorldTimerManager().ClearTimer(PhaseTimerHandle);
	HandlePhaseTimerExpired();
}

void AValorMatchGameMode::HandlePhaseTimerExpired()
{
	switch (CurrentPhase)
	{
	case EValorRoundPhase::WaitingToStart:
		if (bPracticeRange)
		{
			BeginRange();
		}
		else if (bUseAgentSelect)
		{
			BeginAgentSelect();
		}
		else
		{
			BeginRound();
		}
		break;

	case EValorRoundPhase::AgentSelect:
		FinishAgentSelect();
		BeginRound();
		break;

	case EValorRoundPhase::RoundEnd:
		BeginRound();
		break;

	case EValorRoundPhase::BuyPhase:
		StartCombatPhase();
		break;

	case EValorRoundPhase::SpikePlanted:
	{
		// 폭발: 공격 승. 결과를 먼저 정하고 터뜨린다(폭발로 죽은 사람 때문에 전멸 판정이 먼저 끼어들지 않게).
		const AValorGameState* PlantedGameState = GetValorGameState();
		EndRound(PlantedGameState ? PlantedGameState->GetAttackingTeam() : EValorTeam::TeamA, EValorRoundEndReason::SpikeDetonated);
		if (AValorSpike* Spike = AValorSpike::FindSpike(GetWorld()))
		{
			Spike->Detonate(DetonationRadiusCm);
		}
		break;
	}

	case EValorRoundPhase::Combat:
	{
		// 시간 종료: 수비 승리(스파이크가 설치되지 않았다).
		const AValorGameState* ValorGameState = GetValorGameState();
		const EValorTeam AttackingTeam = ValorGameState ? ValorGameState->GetAttackingTeam() : EValorTeam::TeamA;
		EndRound(ValorTeams::GetOpposingTeam(AttackingTeam), EValorRoundEndReason::TimeExpired);
		break;
	}

	case EValorRoundPhase::MatchEnd:
		// 맵 투표가 있었으면 이긴 맵으로 옮긴다(옮긴 맵에서 같은 옵션으로 다시 대기실).
		if (TravelToVotedMap())
		{
			break;
		}
		// 대기실 서버(데디)는 결과 화면 뒤 대기실로 돌아가 다시 인원을 모은다(나간 사람이 있으면 그만큼 기다린다).
		// 대기실이 아니면(PIE·혼자 연습) 같은 사람으로 바로 새 경기.
		if (bLobby)
		{
			ReturnToWaiting(TEXT("경기 끝"));
		}
		else
		{
			ResetMatch();
		}
		break;

	default:
		break;
	}
}

void AValorMatchGameMode::BeginRound()
{
	AValorGameState* ValorGameState = GetValorGameState();
	if (!ValorGameState)
	{
		return;
	}

	++RoundNumber;
	const bool bEconomyReset = ValorMatchRules::IsEconomyResetRound(RoundNumber, RoundsPerHalf);
	const bool bOvertime = ValorMatchRules::IsOvertimeRound(RoundNumber, RoundsPerHalf);
	const EValorTeam AttackingTeam = ValorMatchRules::GetAttackingTeam(RoundNumber, RoundsPerHalf);
	ValorGameState->SetRoundNumber(RoundNumber, AttackingTeam);
	ValorGameState->SetRoundResult(EValorTeam::None, EValorRoundEndReason::None);
	SnapshotRoundStartScores();

	if (bEconomyReset)
	{
		LossStreakA = 0;
		LossStreakB = 0;
	}

	// 바닥의 총 정리(떨어진 총 + 맵에 놓인 총).
	if (bRemoveWeaponPickupsEachRound)
	{
		for (TActorIterator<AValorWeaponPickup> It(GetWorld()); It; ++It)
		{
			It->Destroy();
		}
	}

	// 컨트롤러가 없는 시체(나간 사람 등)를 치운다. 컨트롤러가 있는 캐릭터는 아래 SpawnForRound가 새로 스폰하며 치운다.
	for (TActorIterator<AValorCharacter> It(GetWorld()); It; ++It)
	{
		if (!It->GetController() && !It->IsAlive())
		{
			It->Destroy();
		}
	}

	RebuildSpawnBases();

	// 지난 라운드의 스킬 물체(연막·벽·투척물 등)를 치운다.
	AValorAbilityActor::DestroyAll(GetWorld());

	// 나간 사람이 남긴 캐릭터(8-1)를 치운다. 살아남았으면 장비를 보관 기록으로(경제 초기화면 아래에서 버린다).
	ClearAbandonedPawns(!bEconomyReset);

	TArray<AController*> Controllers;
	GetMatchPlayers(Controllers);
	int32 AttackIndex = 0;
	int32 DefenseIndex = 0;
	for (AController* Controller : Controllers)
	{
		AValorPlayerState* PlayerState = Controller->GetPlayerState<AValorPlayerState>();
		PrepareStateForRound(*PlayerState, bEconomyReset, bOvertime);

		const bool bAttacker = PlayerState->GetTeam() == AttackingTeam;
		SpawnForRound(Controller, bAttacker ? AttackIndex++ : DefenseIndex++, !bEconomyReset);
	}

	// 나가 있는 사람도 같은 경제를 따른다(후반 초기화·연장전 크레딧). 경제 초기화면 남겨 둔 장비도 없어진다.
	for (AValorPlayerState* Disconnected : DisconnectedPlayers)
	{
		if (Disconnected)
		{
			PrepareStateForRound(*Disconnected, bEconomyReset, bOvertime);
			if (bEconomyReset)
			{
				Disconnected->CarriedLoadout = FValorCarriedLoadout();
			}
		}
	}
	RefreshDisconnectedView();

	bTeamAHadPlayers = CountPlayers(EValorTeam::TeamA) > 0;
	bTeamBHadPlayers = CountPlayers(EValorTeam::TeamB) > 0;

	UE_LOG(LogValorMatch, Log, TEXT("라운드 %d 시작: 공격 %s, 점수 %d:%d%s%s"), RoundNumber, AttackingTeam == EValorTeam::TeamA ? TEXT("TeamA") : TEXT("TeamB"),
		ScoreA, ScoreB, bEconomyReset ? TEXT(", 경제 초기화") : TEXT(""), bOvertime ? TEXT(", 연장전") : TEXT(""));
	EnsureSpikeSites();
	SetupSpikeForRound();
	SetPhase(EValorRoundPhase::BuyPhase, BuyPhaseSeconds);
}

void AValorMatchGameMode::StartCombatPhase()
{
	SetPhase(EValorRoundPhase::Combat, RoundSeconds);
	UE_LOG(LogValorMatch, Log, TEXT("라운드 %d 교전 시작"), RoundNumber);
	CheckElimination();
}

void AValorMatchGameMode::CheckElimination()
{
	const AValorGameState* ValorGameState = GetValorGameState();
	if (!IsRoundLive() || !ValorGameState)
	{
		return;
	}

	// 라운드 시작에 사람이 있던 팀만 전멸로 본다(혼자 연습하면 시간 종료로 끝난다).
	const EValorTeam AttackingTeam = ValorGameState->GetAttackingTeam();
	const bool bAEliminated = bTeamAHadPlayers && CountAlivePlayers(EValorTeam::TeamA) == 0;
	const bool bBEliminated = bTeamBHadPlayers && CountAlivePlayers(EValorTeam::TeamB) == 0;
	const bool bAttackersEliminated = AttackingTeam == EValorTeam::TeamA ? bAEliminated : bBEliminated;
	const bool bDefendersEliminated = AttackingTeam == EValorTeam::TeamA ? bBEliminated : bAEliminated;
	const EValorTeam Winner = ValorMatchRules::GetEliminationWinner(bAttackersEliminated, bDefendersEliminated, CurrentPhase == EValorRoundPhase::SpikePlanted, AttackingTeam);
	if (Winner != EValorTeam::None)
	{
		EndRound(Winner, EValorRoundEndReason::Elimination);
	}
}

void AValorMatchGameMode::EndRound(EValorTeam Winner, EValorRoundEndReason Reason)
{
	AValorGameState* ValorGameState = GetValorGameState();
	if (!ValorGameState || !IsRoundLive() || Winner == EValorTeam::None)
	{
		return;
	}

	(Winner == EValorTeam::TeamA ? ScoreA : ScoreB) += 1;
	const EValorTeam Loser = ValorTeams::GetOpposingTeam(Winner);
	int32& LoserStreak = Loser == EValorTeam::TeamA ? LossStreakA : LossStreakB;
	int32& WinnerStreak = Winner == EValorTeam::TeamA ? LossStreakA : LossStreakB;
	++LoserStreak;
	WinnerStreak = 0;

	// 라운드 보상: 이긴 팀 3000, 진 팀은 연패 보너스.
	TArray<AController*> Controllers;
	GetMatchPlayers(Controllers);
	for (AController* Controller : Controllers)
	{
		AValorPlayerState* PlayerState = Controller->GetPlayerState<AValorPlayerState>();
		const bool bWon = PlayerState->GetTeam() == Winner;
		PlayerState->AddCredits(ValorMatchRules::ComputeRoundReward(bWon, bWon ? 0 : LoserStreak));
	}
	// 나가 있는 사람도 팀의 라운드 보상을 받는다(돌아왔을 때 팀 경제와 맞도록).
	for (AValorPlayerState* Disconnected : DisconnectedPlayers)
	{
		if (Disconnected)
		{
			const bool bWon = Disconnected->GetTeam() == Winner;
			Disconnected->AddCredits(ValorMatchRules::ComputeRoundReward(bWon, bWon ? 0 : LoserStreak));
		}
	}
	RefreshDisconnectedView();

	ValorGameState->SetTeamScores(ScoreA, ScoreB);
	ValorGameState->SetRoundResult(Winner, Reason);
	RecordRoundSummary(Winner, Reason);
	UE_LOG(LogValorMatch, Log, TEXT("라운드 %d 종료: %s 승리(%s), 점수 %d:%d"), RoundNumber, Winner == EValorTeam::TeamA ? TEXT("TeamA") : TEXT("TeamB"),
		*UEnum::GetValueAsString(Reason), ScoreA, ScoreB);

	const EValorTeam MatchWinner = ValorMatchRules::GetMatchWinner(ScoreA, ScoreB, RoundsToWin);
	if (MatchWinner != EValorTeam::None)
	{
		ValorGameState->SetMatchWinner(MatchWinner);
		FinishMatchSummary(MatchWinner);
		UE_LOG(LogValorMatch, Log, TEXT("경기 종료: %s 승리 %d:%d"), MatchWinner == EValorTeam::TeamA ? TEXT("TeamA") : TEXT("TeamB"), ScoreA, ScoreB);
		SetPhase(EValorRoundPhase::MatchEnd, MatchEndSeconds);
		return;
	}

	SetPhase(EValorRoundPhase::RoundEnd, RoundEndSeconds);
}

void AValorMatchGameMode::ReturnToWaiting(const TCHAR* Reason)
{
	UWorld* World = GetWorld();
	GetWorldTimerManager().ClearTimer(PhaseTimerHandle);
	ClearDisconnectedPlayers();
	CancelSurrenderVotes(true);
	RoundNumber = 0;
	ScoreA = 0;
	ScoreB = 0;
	LossStreakA = 0;
	LossStreakB = 0;

	AValorGameState* ValorGameState = GetValorGameState();
	if (ValorGameState)
	{
		ValorGameState->SetTeamScores(0, 0);
		ValorGameState->SetMatchWinner(EValorTeam::None);
		ValorGameState->SetSurrenderedTeam(EValorTeam::None);
		ValorGameState->ClearMatchSummary();
		ValorGameState->SetRoundResult(EValorTeam::None, EValorRoundEndReason::None);
		// 0라운드(경기 전). 공수는 1라운드와 같게 둬서 대기 중 스폰과 1라운드 스폰이 같은 쪽이다.
		ValorGameState->SetRoundNumber(0, ValorMatchRules::GetAttackingTeam(1, RoundsPerHalf));
	}

	// 지난 경기의 물체: 바닥의 총, 스킬 물체, 스파이크, 주인 없는 시체.
	for (TActorIterator<AValorWeaponPickup> It(World); It; ++It)
	{
		It->Destroy();
	}
	AValorAbilityActor::DestroyAll(World);
	for (TActorIterator<AValorSpike> It(World); It; ++It)
	{
		It->Destroy();
	}
	for (TActorIterator<AValorCharacter> It(World); It; ++It)
	{
		if (!It->GetController())
		{
			It->Destroy();
		}
	}

	// 남은 사람(봇 포함): 기록과 경제를 처음으로 돌리고 팀 스폰에 새 캐릭터로 세운다(죽어서 관전 중이던 사람도).
	RebuildSpawnBases();
	TArray<AController*> Controllers;
	GetMatchPlayers(Controllers);
	int32 AttackIndex = 0;
	int32 DefenseIndex = 0;
	for (AController* Controller : Controllers)
	{
		AValorPlayerState* PlayerState = Controller->GetPlayerState<AValorPlayerState>();
		PlayerState->ResetScore();
		PlayerState->SetUltimatePoints(0);
		PlayerState->ClearRoundPurchases();
		PlayerState->SetCredits(ValorMatchEconomy::GetEconomyResetCredits(ValorGameState, StartingCredits));
		EnsureAgent(*PlayerState);
		RefreshAbilityChargesForRound(*PlayerState, true);
		const bool bAttacker = ValorGameState && ValorGameState->GetSideOfTeam(PlayerState->GetTeam()) == EValorTeamSide::Attack;
		SpawnForRound(Controller, bAttacker ? AttackIndex++ : DefenseIndex++, false);
	}

	const int32 Humans = GetNumPlayers();
	UE_LOG(LogValorMatch, Log, TEXT("경기를 접고 처음으로(%s): 남은 사람 %d명"), Reason, Humans);

	// 사람이 없으면 다음 사람이 들어올 때 처음부터 일정을 잡는다(HandleStartingNewPlayer).
	bMatchScheduled = Humans > 0;
	if (bLobby)
	{
		SetPhase(EValorRoundPhase::WaitingToStart, 0.0f);
		UpdateLobbyCountdown();
	}
	else
	{
		SetPhase(EValorRoundPhase::WaitingToStart, Humans > 0 ? FMath::Max(PreMatchDelaySeconds, 0.1f) : 0.0f);
	}
	bHeldByStartScreen = false;
	UpdateStartScreenHold();
}

void AValorMatchGameMode::ResetMatch()
{
	ClearDisconnectedPlayers();
	CancelSurrenderVotes(true);
	RoundNumber = 0;
	ScoreA = 0;
	ScoreB = 0;
	LossStreakA = 0;
	LossStreakB = 0;

	if (AValorGameState* ValorGameState = GetValorGameState())
	{
		ValorGameState->SetTeamScores(0, 0);
		ValorGameState->SetMatchWinner(EValorTeam::None);
		ValorGameState->SetSurrenderedTeam(EValorTeam::None);
		ValorGameState->ClearMatchSummary();
	}

	TArray<AController*> Controllers;
	GetMatchPlayers(Controllers);
	for (AController* Controller : Controllers)
	{
		Controller->GetPlayerState<AValorPlayerState>()->ResetScore();
		Controller->GetPlayerState<AValorPlayerState>()->SetUltimatePoints(0);
	}

	// 새 경기는 요원 선택부터 다시 한다.
	if (bUseAgentSelect)
	{
		BeginAgentSelect();
		return;
	}
	BeginRound();
}

void AValorMatchGameMode::OnCharacterKilled(AValorCharacter* Victim, AController* VictimController, AValorPlayerState* VictimState, AValorPlayerState* KillerState, bool bSelfKill)
{
	// 사격장(8-6): 보상·전멸 없이 잠시 뒤 다시 시작.
	if (bPracticeRange)
	{
		HandleRangeDeath(VictimController);
		return;
	}

	// 적 처치 보상 200. 아군 사격은 막혀 있지만 규칙상으로도 아군·자기 처치는 보상하지 않는다.
	if (KillerState && VictimState && !bSelfKill && KillerState->GetTeam() != EValorTeam::None && KillerState->GetTeam() != VictimState->GetTeam())
	{
		KillerState->AddCredits(KillReward);
		AddUltimatePoints(KillerState, UltimatePointsPerEvent);
		if (const AValorCharacter* KillerCharacter = KillerState->GetPawn<AValorCharacter>())
		{
			KillerCharacter->GetAbilityCastComponent()->NotifyEnemyKilled();
		}
	}

	// 궁극기 포인트: 죽은 사람도 1점(장르 공통 규칙: 지는 쪽도 궁극기를 모은다).
	AddUltimatePoints(VictimState, UltimatePointsPerEvent);

	// 나간 사람이 남긴 캐릭터(8-1): 사망·궁극기는 위에서 보관 기록에 적혔다. 장비는 캐릭터와 함께 없어진다.
	if (Victim && Victim->IsAbandoned() && VictimState)
	{
		VictimState->CarriedLoadout = FValorCarriedLoadout();
		RefreshDisconnectedView();
	}

	CheckElimination();
}

// ======================================================================================
// 스폰
// ======================================================================================

void AValorMatchGameMode::SplitSpawnGroups(const TArray<FVector>& Locations, TArray<int32>& OutGroups)
{
	OutGroups.Init(0, Locations.Num());
	if (Locations.Num() < 2)
	{
		return;
	}

	int32 SeedA = 0;
	int32 SeedB = 1;
	double FarthestDistSq = -1.0;
	for (int32 I = 0; I < Locations.Num(); ++I)
	{
		for (int32 J = I + 1; J < Locations.Num(); ++J)
		{
			const double DistSq = FVector::DistSquared(Locations[I], Locations[J]);
			if (DistSq > FarthestDistSq)
			{
				FarthestDistSq = DistSq;
				SeedA = I;
				SeedB = J;
			}
		}
	}

	for (int32 Index = 0; Index < Locations.Num(); ++Index)
	{
		OutGroups[Index] = FVector::DistSquared(Locations[Index], Locations[SeedB]) < FVector::DistSquared(Locations[Index], Locations[SeedA]) ? 1 : 0;
	}
}

void AValorMatchGameMode::RebuildSpawnBases()
{
	AttackSpawnBases.Reset();
	DefenseSpawnBases.Reset();

	UWorld* World = GetWorld();
	TArray<APlayerStart*> UntaggedStarts;
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		// 에디터 "여기서 플레이" 시작점은 팀 스폰이 아니다.
		if (It->IsA<APlayerStartPIE>())
		{
			continue;
		}

		if (It->PlayerStartTag == AttackStartTag)
		{
			AttackSpawnBases.Add(It->GetActorTransform());
		}
		else if (It->PlayerStartTag == DefenseStartTag)
		{
			DefenseSpawnBases.Add(It->GetActorTransform());
		}
		else
		{
			UntaggedStarts.Add(*It);
		}
	}

	if (AttackSpawnBases.Num() > 0 && DefenseSpawnBases.Num() > 0)
	{
		return;
	}

	// 대체 1: 태그 없는 시작점이 둘 이상이면 서로 먼 두 무리로 나누고, 각 무리는 상대 무리 쪽을 바라보게 한다.
	AttackSpawnBases.Reset();
	DefenseSpawnBases.Reset();
	if (UntaggedStarts.Num() >= 2)
	{
		TArray<FVector> Locations;
		for (const APlayerStart* Start : UntaggedStarts)
		{
			Locations.Add(Start->GetActorLocation());
		}

		TArray<int32> Groups;
		SplitSpawnGroups(Locations, Groups);
		FVector Centers[2] = {FVector::ZeroVector, FVector::ZeroVector};
		int32 Counts[2] = {0, 0};
		for (int32 Index = 0; Index < Locations.Num(); ++Index)
		{
			Centers[Groups[Index]] += Locations[Index];
			++Counts[Groups[Index]];
		}
		Centers[0] /= FMath::Max(Counts[0], 1);
		Centers[1] /= FMath::Max(Counts[1], 1);

		for (int32 Index = 0; Index < Locations.Num(); ++Index)
		{
			const FVector Facing = (Centers[1 - Groups[Index]] - Locations[Index]).GetSafeNormal2D();
			const FTransform SpawnBase(FRotator(0.0f, Facing.Rotation().Yaw, 0.0f), Locations[Index]);
			(Groups[Index] == 0 ? AttackSpawnBases : DefenseSpawnBases).Add(SpawnBase);
		}
		return;
	}

	// 대체 2: 시작점이 하나면 공격은 그 자리, 수비는 그 앞쪽 바닥(벽에 막히면 거리를 줄여 가며 찾는다)에 서로 마주 보게 만든다.
	const FTransform Origin = UntaggedStarts.Num() > 0 ? UntaggedStarts[0]->GetActorTransform() : FTransform::Identity;
	const FVector Forward = Origin.GetRotation().GetForwardVector().GetSafeNormal2D();
	const APawn* PawnDefaults = DefaultPawnClass ? DefaultPawnClass->GetDefaultObject<APawn>() : nullptr;
	const ACharacter* CharacterDefaults = Cast<ACharacter>(PawnDefaults);
	const float HalfHeight = CharacterDefaults && CharacterDefaults->GetCapsuleComponent() ? CharacterDefaults->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 96.0f;

	FVector DefenseLocation = Origin.GetLocation() + (Forward * 300.0f);
	for (float Distance = FallbackSideSeparationCm; Distance >= 300.0f; Distance -= 250.0f)
	{
		const FVector Candidate = Origin.GetLocation() + (Forward * Distance);
		FHitResult FloorHit;
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ValorSpawnFloor), false);
		if (!World->LineTraceSingleByChannel(FloorHit, Candidate + FVector(0.0f, 0.0f, 300.0f), Candidate - FVector(0.0f, 0.0f, 2000.0f), ECC_WorldStatic, QueryParams))
		{
			continue;
		}

		const FVector Standing = FloorHit.ImpactPoint + FVector(0.0f, 0.0f, HalfHeight + 2.0f);
		if (!PawnDefaults || !World->EncroachingBlockingGeometry(PawnDefaults, Standing, FRotator::ZeroRotator))
		{
			DefenseLocation = Standing;
			break;
		}
	}

	const float AttackYaw = Forward.Rotation().Yaw;
	AttackSpawnBases.Add(FTransform(FRotator(0.0f, AttackYaw, 0.0f), Origin.GetLocation()));
	DefenseSpawnBases.Add(FTransform(FRotator(0.0f, AttackYaw + 180.0f, 0.0f), DefenseLocation));
}

FTransform AValorMatchGameMode::FindSpawnTransform(EValorTeamSide Side, int32 IndexInSide) const
{
	const TArray<FTransform>& Bases = Side == EValorTeamSide::Defense ? DefenseSpawnBases : AttackSpawnBases;
	if (Bases.Num() == 0)
	{
		return FTransform::Identity;
	}

	const FTransform& Base = Bases[IndexInSide % Bases.Num()];
	const int32 SlotInBase = IndexInSide / Bases.Num();
	const FVector Right = Base.GetRotation().GetRightVector().GetSafeNormal2D();
	const APawn* PawnDefaults = DefaultPawnClass ? DefaultPawnClass->GetDefaultObject<APawn>() : nullptr;

	// 0, +1, -1, +2, -2 ... 칸 옆으로 비켜 서며, 벽·다른 캐릭터에 겹치지 않는 첫 자리를 쓴다.
	for (int32 Attempt = SlotInBase; Attempt < SlotInBase + 10; ++Attempt)
	{
		const int32 Step = (Attempt % 2 == 1) ? (Attempt + 1) / 2 : -(Attempt / 2);
		const FVector Location = Base.GetLocation() + (Right * (Step * TeammateSpawnSpacingCm));
		if (!PawnDefaults || !GetWorld()->EncroachingBlockingGeometry(PawnDefaults, Location, Base.Rotator()))
		{
			return FTransform(Base.GetRotation(), Location);
		}
	}

	return Base;
}

FValorCarriedLoadout AValorMatchGameMode::CaptureLoadout(const AValorCharacter& Character)
{
	FValorCarriedLoadout Carried;
	if (const UValorCombatComponent* CombatComponent = Character.GetCombatComponent())
	{
		const AValorWeaponBase* Primary = CombatComponent->GetWeaponInSlot(EValorWeaponSlot::Primary);
		const AValorWeaponBase* Secondary = CombatComponent->GetWeaponInSlot(EValorWeaponSlot::Secondary);
		Carried.PrimaryClass = Primary ? Primary->GetClass() : nullptr;
		Carried.SecondaryClass = Secondary ? Secondary->GetClass() : nullptr;
	}
	if (const UAbilitySystemComponent* AbilitySystemComponent = Character.GetAbilitySystemComponent())
	{
		Carried.Shield = AbilitySystemComponent->GetNumericAttribute(UValorCombatAttributeSet::GetShieldAttribute());
		Carried.MaxShield = AbilitySystemComponent->GetNumericAttribute(UValorCombatAttributeSet::GetMaxShieldAttribute());
	}
	Carried.bValid = true;
	return Carried;
}

void AValorMatchGameMode::SpawnForRound(AController* Controller, int32 IndexInSide, bool bKeepLoadout)
{
	AValorPlayerState* PlayerState = Controller ? Controller->GetPlayerState<AValorPlayerState>() : nullptr;
	const AValorGameState* ValorGameState = GetValorGameState();
	if (!PlayerState || !ValorGameState)
	{
		return;
	}

	// 살아남은 캐릭터의 장비를 기록해 두고(새 캐릭터에 SetPlayerDefaults가 다시 지급) 옛 캐릭터는 치운다.
	// 캐릭터가 없으면(관전하던 재접속자) 남겨 둔 장비를 그대로 쓴다. 가져가지 않는 라운드(경제 초기화)면 버린다.
	AValorCharacter* OldCharacter = Cast<AValorCharacter>(Controller->GetPawn());
	if (OldCharacter || !bKeepLoadout)
	{
		PlayerState->CarriedLoadout = FValorCarriedLoadout();
	}
	if (OldCharacter)
	{
		if (bKeepLoadout && OldCharacter->IsAlive())
		{
			PlayerState->CarriedLoadout = CaptureLoadout(*OldCharacter);
		}

		Controller->UnPossess();
		OldCharacter->Destroy();
	}

	const EValorTeamSide Side = ValorGameState->GetSideOfTeam(PlayerState->GetTeam());
	RestartPlayerAtTransform(Controller, FindSpawnTransform(Side, IndexInSide));
}

void AValorMatchGameMode::SetPlayerDefaults(APawn* PlayerPawn)
{
	Super::SetPlayerDefaults(PlayerPawn);

	AValorCharacter* Character = Cast<AValorCharacter>(PlayerPawn);
	AValorPlayerState* PlayerState = Character ? Character->GetPlayerState<AValorPlayerState>() : nullptr;
	if (Character)
	{
		GrantAgentAbilities(*Character);
	}
	if (!PlayerState || !PlayerState->CarriedLoadout.bValid)
	{
		return;
	}

	// 살아남은 장비 다시 지급: 보조무기(기본 클래식을 대신함) → 주무기 순, 가장 좋은 무기를 들고 시작한다. 실드는 남은 양 그대로.
	const FValorCarriedLoadout Carried = PlayerState->CarriedLoadout;
	PlayerState->CarriedLoadout = FValorCarriedLoadout();
	if (UValorCombatComponent* CombatComponent = Character->GetCombatComponent())
	{
		if (Carried.SecondaryClass)
		{
			CombatComponent->GiveWeapon(Carried.SecondaryClass, !Carried.PrimaryClass, true);
		}
		if (Carried.PrimaryClass)
		{
			CombatComponent->GiveWeapon(Carried.PrimaryClass, true, true);
		}
	}

	if (Carried.MaxShield > 0.0f)
	{
		SetShield(*Character, Carried.Shield, Carried.MaxShield);
	}
}

// ======================================================================================
// 상점
// ======================================================================================

bool AValorMatchGameMode::GetBuyContext(AController* Buyer, AValorCharacter*& OutCharacter, AValorPlayerState*& OutPlayerState) const
{
	const AValorGameState* ValorGameState = GetValorGameState();
	OutCharacter = Buyer ? Cast<AValorCharacter>(Buyer->GetPawn()) : nullptr;
	OutPlayerState = Buyer ? Buyer->GetPlayerState<AValorPlayerState>() : nullptr;
	return ValorGameState && ValorGameState->IsBuyPhase() && OutCharacter && OutCharacter->IsAlive() && OutPlayerState && OutCharacter->GetCombatComponent();
}

void AValorMatchGameMode::SetShield(AValorCharacter& Character, float Shield, float MaxShield) const
{
	// 최대치를 먼저 바꿔야 현재치가 잘리지 않는다(PreAttributeChange 클램프).
	if (UAbilitySystemComponent* AbilitySystemComponent = Character.GetAbilitySystemComponent())
	{
		AbilitySystemComponent->SetNumericAttributeBase(UValorCombatAttributeSet::GetMaxShieldAttribute(), MaxShield);
		AbilitySystemComponent->SetNumericAttributeBase(UValorCombatAttributeSet::GetShieldAttribute(), Shield);
	}
}

void AValorMatchGameMode::RefundWeaponPurchaseInSlot(AValorCharacter& Character, AValorPlayerState& PlayerState, uint8 SlotValue)
{
	const EValorWeaponSlot Slot = static_cast<EValorWeaponSlot>(SlotValue);
	UValorCombatComponent* CombatComponent = Character.GetCombatComponent();
	const AValorWeaponBase* Current = CombatComponent ? CombatComponent->GetWeaponInSlot(Slot) : nullptr;
	FValorRoundPurchase Purchase;
	if (Current && PlayerState.TakeWeaponPurchase(Current->GetClass(), Purchase))
	{
		CombatComponent->RemoveWeaponInSlot(Slot);
		PlayerState.AddCredits(Purchase.Cost);
	}
}

bool AValorMatchGameMode::TryBuyWeapon(AController* Buyer, TSubclassOf<AValorWeaponBase> WeaponClass)
{
	AValorCharacter* Character = nullptr;
	AValorPlayerState* PlayerState = nullptr;
	const AValorGameState* ValorGameState = GetValorGameState();
	const FValorShopWeaponEntry* Entry = ValorGameState ? ValorGameState->FindShopWeapon(WeaponClass) : nullptr;
	if (!Entry || !GetBuyContext(Buyer, Character, PlayerState))
	{
		return false;
	}

	UValorCombatComponent* CombatComponent = Character->GetCombatComponent();
	const EValorWeaponSlot Slot = Entry->Category == EValorWeaponCategory::Sidearm ? EValorWeaponSlot::Secondary : EValorWeaponSlot::Primary;
	const AValorWeaponBase* Current = CombatComponent->GetWeaponInSlot(Slot);
	if (Current && Current->GetClass() == WeaponClass)
	{
		return false;
	}

	// 같은 슬롯에 이번 라운드에 산 총이 있으면 그 값은 돌려받는 셈으로 친다(발로란트: 바꿔 사면 앞의 것은 자동 환불).
	int32 RefundableCredits = 0;
	if (Current)
	{
		const TArray<FValorRoundPurchase>& Purchases = PlayerState->GetRoundPurchases();
		const int32 PurchaseIndex = Purchases.FindLastByPredicate([Current](const FValorRoundPurchase& Purchase) { return Purchase.WeaponClass == Current->GetClass(); });
		RefundableCredits = PurchaseIndex != INDEX_NONE ? Purchases[PurchaseIndex].Cost : 0;
	}

	if (PlayerState->GetCredits() + RefundableCredits < Entry->Cost)
	{
		return false;
	}

	if (RefundableCredits > 0)
	{
		RefundWeaponPurchaseInSlot(*Character, *PlayerState, static_cast<uint8>(Slot));
	}

	// 직접 산 총이 아닌(살아남아 가져온·주운) 총은 GiveWeapon의 교체 규칙대로 바닥에 떨어진다.
	PlayerState->AddCredits(-Entry->Cost);
	CombatComponent->GiveWeapon(WeaponClass, true, true);

	FValorRoundPurchase Purchase;
	Purchase.WeaponClass = WeaponClass;
	Purchase.Cost = Entry->Cost;
	PlayerState->AddRoundPurchase(Purchase);
	return true;
}

bool AValorMatchGameMode::TrySellWeapon(AController* Buyer, TSubclassOf<AValorWeaponBase> WeaponClass)
{
	AValorCharacter* Character = nullptr;
	AValorPlayerState* PlayerState = nullptr;
	const AValorGameState* ValorGameState = GetValorGameState();
	const FValorShopWeaponEntry* Entry = ValorGameState ? ValorGameState->FindShopWeapon(WeaponClass) : nullptr;
	if (!Entry || !GetBuyContext(Buyer, Character, PlayerState))
	{
		return false;
	}

	// 산 총을 아직 들고 있을 때만 되판다(버린 총은 되팔 수 없다).
	const EValorWeaponSlot Slot = Entry->Category == EValorWeaponCategory::Sidearm ? EValorWeaponSlot::Secondary : EValorWeaponSlot::Primary;
	const AValorWeaponBase* Current = Character->GetCombatComponent()->GetWeaponInSlot(Slot);
	if (!Current || Current->GetClass() != WeaponClass || !PlayerState->HasPurchasedWeaponThisRound(WeaponClass))
	{
		return false;
	}

	RefundWeaponPurchaseInSlot(*Character, *PlayerState, static_cast<uint8>(Slot));
	return true;
}

bool AValorMatchGameMode::TryBuyShield(AController* Buyer, int32 ShieldIndex)
{
	AValorCharacter* Character = nullptr;
	AValorPlayerState* PlayerState = nullptr;
	const AValorGameState* ValorGameState = GetValorGameState();
	if (!ValorGameState || !ValorGameState->GetShopShields().IsValidIndex(ShieldIndex) || !GetBuyContext(Buyer, Character, PlayerState))
	{
		return false;
	}

	const FValorShieldOffer& Offer = ValorGameState->GetShopShields()[ShieldIndex];
	const UAbilitySystemComponent* AbilitySystemComponent = Character->GetAbilitySystemComponent();
	if (!AbilitySystemComponent)
	{
		return false;
	}

	// 이번 라운드에 산 실드가 있으면 먼저 되돌린 셈으로 계산한다(경량 → 중형으로 바꿔 사기).
	FValorRoundPurchase PreviousShieldPurchase;
	const int32 PreviousIndex = PlayerState->GetRoundPurchases().FindLastByPredicate([](const FValorRoundPurchase& Purchase) { return Purchase.ShieldIndex != INDEX_NONE; });
	if (PreviousIndex != INDEX_NONE)
	{
		PreviousShieldPurchase = PlayerState->GetRoundPurchases()[PreviousIndex];
	}
	const bool bReplacesPurchase = PreviousIndex != INDEX_NONE;
	const float CurrentShield = bReplacesPurchase ? PreviousShieldPurchase.PreviousShield : AbilitySystemComponent->GetNumericAttribute(UValorCombatAttributeSet::GetShieldAttribute());
	const float CurrentMaxShield = bReplacesPurchase ? PreviousShieldPurchase.PreviousMaxShield : AbilitySystemComponent->GetNumericAttribute(UValorCombatAttributeSet::GetMaxShieldAttribute());
	const int32 RefundableCredits = bReplacesPurchase ? PreviousShieldPurchase.Cost : 0;

	if (bReplacesPurchase && PreviousShieldPurchase.ShieldIndex == ShieldIndex)
	{
		return false;
	}

	// 이미 같거나 더 좋은 실드(살아남아 가져온 것)가 있으면 살 필요가 없다.
	if (CurrentShield >= Offer.ShieldAmount || PlayerState->GetCredits() + RefundableCredits < Offer.Cost)
	{
		return false;
	}

	if (bReplacesPurchase)
	{
		FValorRoundPurchase Taken;
		PlayerState->TakeShieldPurchase(PreviousShieldPurchase.ShieldIndex, Taken);
		PlayerState->AddCredits(Taken.Cost);
	}

	PlayerState->AddCredits(-Offer.Cost);
	SetShield(*Character, Offer.ShieldAmount, Offer.ShieldAmount);

	FValorRoundPurchase Purchase;
	Purchase.ShieldIndex = ShieldIndex;
	Purchase.Cost = Offer.Cost;
	Purchase.PreviousShield = CurrentShield;
	Purchase.PreviousMaxShield = CurrentMaxShield;
	PlayerState->AddRoundPurchase(Purchase);
	return true;
}

bool AValorMatchGameMode::TrySellShield(AController* Buyer, int32 ShieldIndex)
{
	AValorCharacter* Character = nullptr;
	AValorPlayerState* PlayerState = nullptr;
	FValorRoundPurchase Purchase;
	if (!GetBuyContext(Buyer, Character, PlayerState) || !PlayerState->TakeShieldPurchase(ShieldIndex, Purchase))
	{
		return false;
	}

	SetShield(*Character, Purchase.PreviousShield, Purchase.PreviousMaxShield);
	PlayerState->AddCredits(Purchase.Cost);
	return true;
}

// ======================================================================================
// 스파이크
// ======================================================================================

void AValorMatchGameMode::EnsureSpikeSites()
{
	UWorld* World = GetWorld();
	if (!bCreateFallbackSpikeSites || TActorIterator<AValorSpikeSite>(World) || DefenseSpawnBases.Num() == 0)
	{
		return;
	}

	// 맵에 지점이 없다: 수비 스폰 양옆 바닥에 임시 지점 A(오른쪽)·B(왼쪽)를 만든다. 한 번 만들면 경기 내내 그대로 둔다.
	const FTransform& DefenseBase = DefenseSpawnBases[0];
	const FVector Right = DefenseBase.GetRotation().GetRightVector().GetSafeNormal2D();
	const TPair<FName, float> Sites[] = {{TEXT("A"), 1.0f}, {TEXT("B"), -1.0f}};
	for (const TPair<FName, float>& SiteInfo : Sites)
	{
		FVector Location = DefenseBase.GetLocation() + (Right * FallbackSiteOffsetCm * SiteInfo.Value);
		FHitResult FloorHit;
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ValorFallbackSite), false);
		for (TActorIterator<AValorCharacter> It(World); It; ++It)
		{
			QueryParams.AddIgnoredActor(*It);
		}
		if (World->LineTraceSingleByChannel(FloorHit, Location + FVector(0.0f, 0.0f, 300.0f), Location - FVector(0.0f, 0.0f, 2000.0f), ECC_WorldStatic, QueryParams))
		{
			Location = FloorHit.ImpactPoint + FVector(0.0f, 0.0f, 100.0f);
		}

		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AValorSpikeSite* Site = World->SpawnActor<AValorSpikeSite>(AValorSpikeSite::StaticClass(), FTransform(DefenseBase.GetRotation(), Location), SpawnParameters))
		{
			Site->SetSiteName(SiteInfo.Key);
			UE_LOG(LogValorMatch, Log, TEXT("맵에 스파이크 지점이 없어 임시 지점 %s를 만듦: %s"), *SiteInfo.Key.ToString(), *Location.ToCompactString());
		}
	}
}

void AValorMatchGameMode::SetupSpikeForRound()
{
	UWorld* World = GetWorld();
	for (TActorIterator<AValorSpike> It(World); It; ++It)
	{
		It->Destroy();
	}

	const AValorGameState* ValorGameState = GetValorGameState();
	if (!ValorGameState)
	{
		return;
	}

	// 공격 팀 중 무작위 한 명이 들고 시작한다.
	TArray<AValorCharacter*> Attackers;
	TArray<AController*> Controllers;
	GetMatchPlayers(Controllers);
	for (AController* Controller : Controllers)
	{
		AValorCharacter* Character = Cast<AValorCharacter>(Controller->GetPawn());
		if (Character && Character->IsAlive() && ValorTeams::GetTeamOf(Controller) == ValorGameState->GetAttackingTeam())
		{
			Attackers.Add(Character);
		}
	}
	if (Attackers.Num() == 0)
	{
		return;
	}

	AValorCharacter* Carrier = Attackers[FMath::RandRange(0, Attackers.Num() - 1)];
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	UClass* ClassToSpawn = SpikeClass ? SpikeClass.Get() : AValorSpike::StaticClass();
	if (AValorSpike* Spike = World->SpawnActor<AValorSpike>(ClassToSpawn, Carrier->GetActorTransform(), SpawnParameters))
	{
		Spike->GiveTo(Carrier);
		UE_LOG(LogValorMatch, Log, TEXT("스파이크 소지: %s"), *GetNameSafe(Carrier->GetPlayerState()));
	}
}

void AValorMatchGameMode::HandleSpikePlanted(AValorCharacter* Planter)
{
	AValorGameState* ValorGameState = GetValorGameState();
	if (CurrentPhase != EValorRoundPhase::Combat || !ValorGameState)
	{
		return;
	}

	SetPhase(EValorRoundPhase::SpikePlanted, SpikeDetonationSeconds);

	// 설치 보너스: 공격 팀 전원(죽은 사람 포함).
	TArray<AController*> Controllers;
	GetMatchPlayers(Controllers);
	for (AController* Controller : Controllers)
	{
		if (ValorTeams::GetTeamOf(Controller) == ValorGameState->GetAttackingTeam())
		{
			Controller->GetPlayerState<AValorPlayerState>()->AddCredits(PlantBonus);
		}
	}

	AddUltimatePoints(Planter ? Planter->GetPlayerState<AValorPlayerState>() : nullptr, UltimatePointsPerEvent);
	const AValorSpike* Spike = AValorSpike::FindSpike(GetWorld());
	UE_LOG(LogValorMatch, Log, TEXT("스파이크 설치: %s, 지점 %s, 폭발까지 %.0f초"), *GetNameSafe(Planter ? Planter->GetPlayerState() : nullptr),
		Spike ? *Spike->GetPlantedSiteName().ToString() : TEXT("?"), SpikeDetonationSeconds);

	// 수비가 이미 전멸했으면 바로 끝난다.
	CheckElimination();
}

void AValorMatchGameMode::HandleSpikeDefused(AValorCharacter* Defuser)
{
	const AValorGameState* ValorGameState = GetValorGameState();
	if (CurrentPhase != EValorRoundPhase::SpikePlanted || !ValorGameState)
	{
		return;
	}

	UE_LOG(LogValorMatch, Log, TEXT("스파이크 해체: %s"), *GetNameSafe(Defuser ? Defuser->GetPlayerState() : nullptr));
	AddUltimatePoints(Defuser ? Defuser->GetPlayerState<AValorPlayerState>() : nullptr, UltimatePointsPerEvent);
	EndRound(ValorTeams::GetOpposingTeam(ValorGameState->GetAttackingTeam()), EValorRoundEndReason::SpikeDefused);
}

// ======================================================================================
// 요원·스킬
// ======================================================================================

void AValorMatchGameMode::EnsureAgent(AValorPlayerState& PlayerState) const
{
	if (!PlayerState.GetAgentClass() && DefaultAgentClass)
	{
		PlayerState.SetAgentClass(DefaultAgentClass);
	}
}

void AValorMatchGameMode::RefreshAbilityChargesForRound(AValorPlayerState& PlayerState, bool bEconomyReset) const
{
	const UValorAgentDefinition* Agent = PlayerState.GetAgent();
	if (!Agent)
	{
		return;
	}

	// 궁극기 칸은 충전이 아니라 포인트를 쓴다. 나머지 칸: 경제 초기화면 무료 충전만, 아니면 가진 것을 유지하되 무료 충전만큼 채운다.
	for (int32 SlotIndex = 0; SlotIndex < ValorAbilityRules::SlotCount; ++SlotIndex)
	{
		const EValorAbilitySlot Slot = static_cast<EValorAbilitySlot>(SlotIndex);
		const FValorAbilitySlotConfig& Config = Agent->GetSlot(Slot);
		if (Config.UltimatePointsRequired > 0)
		{
			continue;
		}
		PlayerState.SetAbilityCharges(Slot, ValorAbilityRules::ChargesAtRoundStart(PlayerState.GetAbilityCharges(Slot), Config.FreeChargesPerRound, Config.MaxCharges, bEconomyReset));
	}
}

void AValorMatchGameMode::AddUltimatePoints(AValorPlayerState* PlayerState, int32 Points) const
{
	const UValorAgentDefinition* Agent = PlayerState ? PlayerState->GetAgent() : nullptr;
	if (Agent && Points > 0)
	{
		PlayerState->SetUltimatePoints(ValorAbilityRules::AddUltimatePoints(PlayerState->GetUltimatePoints(), Points, Agent->Ultimate.UltimatePointsRequired));
	}
}

void AValorMatchGameMode::GrantAgentAbilities(AValorCharacter& Character) const
{
	const AValorPlayerState* PlayerState = Character.GetPlayerState<AValorPlayerState>();
	if (PlayerState)
	{
		// 스폰과 개발용 요원 변경이 모두 여기를 지난다: 스킬과 외형이 늘 같은 요원이 된다.
		Character.SetAgentClass(PlayerState->GetAgentClass());
	}
	const UValorAgentDefinition* Agent = PlayerState ? PlayerState->GetAgent() : nullptr;
	UAbilitySystemComponent* AbilitySystem = Character.GetAbilitySystemComponent();
	if (!Agent || !AbilitySystem)
	{
		return;
	}

	// 캐릭터(ASC)는 스폰마다 새로 만들어지므로 매번 네 칸을 부여한다. 칸은 InputID로 구분한다(C/Q/E/X 입력이 이 번호로 스킬을 찾는다).
	for (int32 SlotIndex = 0; SlotIndex < ValorAbilityRules::SlotCount; ++SlotIndex)
	{
		const EValorAbilitySlot Slot = static_cast<EValorAbilitySlot>(SlotIndex);
		const FValorAbilitySlotConfig& Config = Agent->GetSlot(Slot);
		if (Config.AbilityClass)
		{
			AbilitySystem->GiveAbility(FGameplayAbilitySpec(Config.AbilityClass, 1, UValorAgentAbility::InputIdForSlot(Slot), &Character));
		}
	}
}

bool AValorMatchGameMode::TryBuyAbility(AController* Buyer, EValorAbilitySlot Slot)
{
	AValorCharacter* Character = nullptr;
	AValorPlayerState* PlayerState = nullptr;
	if (!GetBuyContext(Buyer, Character, PlayerState) || !PlayerState->GetAgent())
	{
		return false;
	}

	const FValorAbilitySlotConfig& Config = PlayerState->GetAgent()->GetSlot(Slot);
	const int32 Charges = PlayerState->GetAbilityCharges(Slot);
	if (!ValorAbilityRules::CanBuyCharge(Charges, Config.MaxCharges, Config.Cost, PlayerState->GetCredits()))
	{
		return false;
	}

	PlayerState->AddCredits(-Config.Cost);
	PlayerState->SetAbilityCharges(Slot, Charges + 1);

	FValorRoundPurchase Purchase;
	Purchase.AbilitySlot = static_cast<int32>(Slot);
	Purchase.Cost = Config.Cost;
	PlayerState->AddRoundPurchase(Purchase);
	return true;
}

bool AValorMatchGameMode::TrySellAbility(AController* Buyer, EValorAbilitySlot Slot)
{
	AValorCharacter* Character = nullptr;
	AValorPlayerState* PlayerState = nullptr;
	if (!GetBuyContext(Buyer, Character, PlayerState) || PlayerState->GetAbilityCharges(Slot) <= 0)
	{
		return false;
	}

	// 이번 라운드에 산 충전만, 아직 쓰지 않았을 때 되판다.
	FValorRoundPurchase Purchase;
	if (!PlayerState->TakeAbilityPurchase(Slot, Purchase))
	{
		return false;
	}

	PlayerState->SetAbilityCharges(Slot, PlayerState->GetAbilityCharges(Slot) - 1);
	PlayerState->AddCredits(Purchase.Cost);
	return true;
}

void AValorMatchGameMode::DebugSetUltimatePoints(AController* Target, int32 Points)
{
	if (AValorPlayerState* PlayerState = Target ? Target->GetPlayerState<AValorPlayerState>() : nullptr)
	{
		PlayerState->SetUltimatePoints(Points);
	}
}

bool AValorMatchGameMode::SetAgentByName(AController* Target, const FString& AgentName)
{
	AValorPlayerState* PlayerState = Target ? Target->GetPlayerState<AValorPlayerState>() : nullptr;
	const TSubclassOf<UValorAgentDefinition>* Found = AvailableAgents.FindByPredicate([&AgentName](const TSubclassOf<UValorAgentDefinition>& AgentClass)
	{
		return AgentClass && AgentClass->GetDefaultObject<UValorAgentDefinition>()->DisplayName.ToString().Equals(AgentName, ESearchCase::IgnoreCase);
	});
	if (!PlayerState || !Found)
	{
		return false;
	}

	PlayerState->SetAgentClass(*Found);
	RefreshAbilityChargesForRound(*PlayerState, true);

	// 지금 캐릭터의 스킬 네 칸을 새 요원 것으로 바꾼다(무기 어빌리티는 그대로).
	if (AValorCharacter* Character = Cast<AValorCharacter>(Target->GetPawn()))
	{
		if (UAbilitySystemComponent* AbilitySystem = Character->GetAbilitySystemComponent())
		{
			TArray<FGameplayAbilitySpecHandle> ToClear;
			for (const FGameplayAbilitySpec& Spec : AbilitySystem->GetActivatableAbilities())
			{
				if (Spec.InputID >= UValorAgentAbility::InputIdBase)
				{
					ToClear.Add(Spec.Handle);
				}
			}
			for (const FGameplayAbilitySpecHandle& Handle : ToClear)
			{
				AbilitySystem->ClearAbility(Handle);
			}
		}
		GrantAgentAbilities(*Character);
	}
	return true;
}

// ======================================================================================
// 요원 선택
// ======================================================================================

TArray<const UClass*> AValorMatchGameMode::GetAgentsLockedByTeam(EValorTeam Team, const AValorPlayerState* Except) const
{
	TArray<const UClass*> Taken;
	TArray<AController*> Controllers;
	GetMatchPlayers(Controllers);
	for (const AController* Controller : Controllers)
	{
		const AValorPlayerState* PlayerState = Controller->GetPlayerState<AValorPlayerState>();
		if (PlayerState && PlayerState != Except && PlayerState->GetTeam() == Team && PlayerState->IsAgentLocked() && PlayerState->GetAgentClass())
		{
			Taken.Add(PlayerState->GetAgentClass());
		}
	}
	// 나가 있는 사람의 요원도 그 사람 몫이다(돌아오면 그 요원으로 계속한다).
	for (const AValorPlayerState* Disconnected : DisconnectedPlayers)
	{
		if (Disconnected && Disconnected != Except && Disconnected->GetTeam() == Team && Disconnected->IsAgentLocked() && Disconnected->GetAgentClass())
		{
			Taken.Add(Disconnected->GetAgentClass());
		}
	}
	return Taken;
}

void AValorMatchGameMode::LockFallbackAgent(AValorPlayerState& PlayerState) const
{
	// 고른 요원이 있고 같은 팀이 확정하지 않았으면 그대로, 아니면 남은 요원 중 첫 번째.
	const TArray<const UClass*> Taken = GetAgentsLockedByTeam(PlayerState.GetTeam(), &PlayerState);
	const UClass* Current = PlayerState.GetAgentClass();
	if (!Current || Taken.Contains(Current))
	{
		TArray<const UClass*> Roster;
		for (const TSubclassOf<UValorAgentDefinition>& AgentClass : AvailableAgents)
		{
			Roster.Add(AgentClass.Get());
		}
		const UClass* Fallback = ValorAbilityRules::PickFallbackAgent(Roster, Taken);
		PlayerState.SetAgentClass(const_cast<UClass*>(Fallback));
	}
	PlayerState.SetAgentLocked(true);
}

void AValorMatchGameMode::BeginAgentSelect()
{
	TArray<AController*> Controllers;
	GetMatchPlayers(Controllers);
	// 사람은 아무것도 고르지 않은 상태로 시작한다(기본 요원이 미리 골라져 보이지 않게). 시간이 끝나면 남은 요원이 자동 배정된다.
	for (AController* Controller : Controllers)
	{
		AValorPlayerState* PlayerState = Controller->GetPlayerState<AValorPlayerState>();
		PlayerState->SetAgentLocked(false);
		if (!PlayerState->IsABot())
		{
			PlayerState->SetAgentClass(nullptr);
		}
	}

	// 봇은 남은 요원을 바로 확정한다(사람이 고를 요원을 먼저 가져가지 않도록, 사람이 확정하지 않은 요원 중에서).
	for (AController* Controller : Controllers)
	{
		AValorPlayerState* PlayerState = Controller->GetPlayerState<AValorPlayerState>();
		if (PlayerState->IsABot())
		{
			PlayerState->SetAgentClass(nullptr);
			LockFallbackAgent(*PlayerState);
		}
	}

	UE_LOG(LogValorMatch, Log, TEXT("요원 선택 시작(%.0f초)"), AgentSelectSeconds);
	SetPhase(EValorRoundPhase::AgentSelect, AgentSelectSeconds);
}

void AValorMatchGameMode::FinishAgentSelect()
{
	TArray<AController*> Controllers;
	GetMatchPlayers(Controllers);
	for (AController* Controller : Controllers)
	{
		AValorPlayerState* PlayerState = Controller->GetPlayerState<AValorPlayerState>();
		if (!PlayerState->IsAgentLocked())
		{
			LockFallbackAgent(*PlayerState);
		}
		UE_LOG(LogValorMatch, Log, TEXT("  %s → %s"), *PlayerState->GetPlayerName(), PlayerState->GetAgent() ? *PlayerState->GetAgent()->DisplayName.ToString() : TEXT("?"));
	}
}

bool AValorMatchGameMode::TrySelectAgent(AController* Player, TSubclassOf<UValorAgentDefinition> AgentClass)
{
	AValorPlayerState* PlayerState = Player ? Player->GetPlayerState<AValorPlayerState>() : nullptr;
	if (CurrentPhase != EValorRoundPhase::AgentSelect || !PlayerState || PlayerState->IsAgentLocked()
		|| !AgentClass || !AvailableAgents.Contains(AgentClass)
		|| GetAgentsLockedByTeam(PlayerState->GetTeam(), PlayerState).Contains(AgentClass.Get()))
	{
		return false;
	}

	PlayerState->SetAgentClass(AgentClass);
	RefreshAbilityChargesForRound(*PlayerState, true);
	return true;
}

bool AValorMatchGameMode::TryLockAgent(AController* Player)
{
	AValorPlayerState* PlayerState = Player ? Player->GetPlayerState<AValorPlayerState>() : nullptr;
	if (CurrentPhase != EValorRoundPhase::AgentSelect || !PlayerState || PlayerState->IsAgentLocked() || !PlayerState->GetAgentClass()
		|| GetAgentsLockedByTeam(PlayerState->GetTeam(), PlayerState).Contains(PlayerState->GetAgentClass().Get()))
	{
		return false;
	}

	PlayerState->SetAgentLocked(true);
	UE_LOG(LogValorMatch, Log, TEXT("%s 확정: %s"), *PlayerState->GetPlayerName(), *PlayerState->GetAgent()->DisplayName.ToString());

	// 모두 확정했으면 1초 뒤 바로 시작한다(같은 프레임에 단계를 넘기지 않는다).
	TArray<AController*> Controllers;
	GetMatchPlayers(Controllers);
	const bool bAllLocked = !Controllers.ContainsByPredicate([](const AController* Controller) { return !Controller->GetPlayerState<AValorPlayerState>()->IsAgentLocked(); });
	if (bAllLocked)
	{
		SetPhase(EValorRoundPhase::AgentSelect, 1.0f);
	}
	return true;
}
