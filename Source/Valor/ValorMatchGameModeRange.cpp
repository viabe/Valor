#include "ValorMatchGameMode.h"

#include "AbilitySystem/ValorAgentTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Player/ValorBotController.h"
#include "Player/ValorPlayerState.h"
#include "TimerManager.h"
#include "ValorCharacter.h"
#include "ValorGameState.h"
#include "ValorRangeTypes.h"

DEFINE_LOG_CATEGORY_STATIC(LogValorRange, Log, All);

// 사격장(8-6). 선언과 설명은 ValorMatchGameMode.h "사격장", 규칙은 ValorRangeTypes.h.
// 경기 모드 그대로(상점·스킬·봇·킬피드·점수판)에서 단계만 "끝나지 않는 구매 단계"에 둔다. 구매 단계는 쏠 수 있고(기본) 라운드 끝 판정이 없다.

void AValorMatchGameMode::InitRangeOptions(const FString& Options)
{
	bPracticeRange = UGameplayStatics::HasOption(Options, TEXT("Range"));
	if (!bPracticeRange)
	{
		return;
	}
	RangeBotCount = ValorRangeRules::ParseBotCount(UGameplayStatics::ParseOption(Options, TEXT("Bots")));
	bUseAgentSelect = false;
	bLobby = false;
	// 첫 사람이 들어오고 곧 시작한다(다른 사람을 기다릴 필요가 없다). ?PreMatchTime=으로 바꿀 수 있다.
	if (!UGameplayStatics::HasOption(Options, TEXT("PreMatchTime")))
	{
		PreMatchDelaySeconds = 1.0f;
	}
	UE_LOG(LogValorRange, Log, TEXT("사격장: 봇 %d"), RangeBotCount);
}

void AValorMatchGameMode::BeginRange()
{
	AValorGameState* ValorGameState = GetValorGameState();
	if (!ValorGameState)
	{
		return;
	}

	RoundNumber = 1;
	ValorGameState->SetRoundNumber(RoundNumber, EValorTeam::TeamA);
	ValorGameState->SetRoundResult(EValorTeam::None, EValorRoundEndReason::None);

	// 사람은 A 팀 스폰, 봇은 B 팀 스폰(맞은편)에 다시 세운다. 모자란 봇은 더한다(AddBot이 대기 단계라 바로 세운다).
	RebuildSpawnBases();
	TArray<AController*> Controllers;
	GetMatchPlayers(Controllers);
	int32 Bots = 0;
	int32 AttackIndex = 0;
	int32 DefenseIndex = 0;
	for (AController* Controller : Controllers)
	{
		AValorPlayerState* PlayerState = Controller->GetPlayerState<AValorPlayerState>();
		if (PlayerState->IsABot())
		{
			++Bots;
		}
		else
		{
			PlayerState->SetTeam(EValorTeam::TeamA);
		}
		const bool bAttacker = ValorGameState->GetSideOfTeam(PlayerState->GetTeam()) == EValorTeamSide::Attack;
		SpawnForRound(Controller, bAttacker ? AttackIndex++ : DefenseIndex++, false);
	}
	for (; Bots < RangeBotCount; ++Bots)
	{
		AddBot(EValorTeam::TeamB);
	}

	SetPhase(EValorRoundPhase::BuyPhase, 0.0f);
	RefillRange();
	GetWorldTimerManager().SetTimer(RangeRefillTimerHandle, this, &AValorMatchGameMode::RefillRange, ValorRangeRules::RefillIntervalSeconds, true);
	UE_LOG(LogValorRange, Log, TEXT("사격장 시작: 사람·봇 %d명 + 새 봇"), Controllers.Num());
}

void AValorMatchGameMode::RefillRange()
{
	if (!bPracticeRange)
	{
		return;
	}
	TArray<AController*> Controllers;
	GetMatchPlayers(Controllers);
	for (AController* Controller : Controllers)
	{
		AValorPlayerState* PlayerState = Controller->GetPlayerState<AValorPlayerState>();
		if (PlayerState->GetCredits() != ValorRangeRules::Credits)
		{
			PlayerState->SetCredits(ValorRangeRules::Credits);
		}
		// 스킬은 칸마다 최대, 궁극기는 다 모은 상태.
		if (const UValorAgentDefinition* Agent = PlayerState->GetAgent())
		{
			for (int32 SlotIndex = 0; SlotIndex < ValorAbilityRules::SlotCount; ++SlotIndex)
			{
				const EValorAbilitySlot Slot = static_cast<EValorAbilitySlot>(SlotIndex);
				const FValorAbilitySlotConfig& Config = Agent->GetSlot(Slot);
				if (Config.UltimatePointsRequired > 0)
				{
					AddUltimatePoints(PlayerState, Config.UltimatePointsRequired);
				}
				else if (PlayerState->GetAbilityCharges(Slot) != Config.MaxCharges)
				{
					PlayerState->SetAbilityCharges(Slot, Config.MaxCharges);
				}
			}
		}
	}
}

void AValorMatchGameMode::HandleRangeDeath(AController* VictimController)
{
	if (!VictimController)
	{
		return;
	}
	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateUObject(this, &AValorMatchGameMode::RespawnInRange, TWeakObjectPtr<AController>(VictimController)),
		ValorRangeRules::RespawnSeconds, false);
}

void AValorMatchGameMode::RespawnInRange(TWeakObjectPtr<AController> Controller)
{
	AController* Target = Controller.Get();
	const AValorPlayerState* PlayerState = Target ? Target->GetPlayerState<AValorPlayerState>() : nullptr;
	const AValorGameState* ValorGameState = GetValorGameState();
	if (!bPracticeRange || !PlayerState || !ValorGameState || CurrentPhase != EValorRoundPhase::BuyPhase)
	{
		return;
	}
	const AValorCharacter* Current = Cast<AValorCharacter>(Target->GetPawn());
	if (Current && Current->IsAlive())
	{
		return;
	}
	// 같은 편 사람 수만큼 자리를 비켜 세운다(겹치지 않게).
	RebuildSpawnBases();
	const int32 Index = FMath::Max(CountPlayers(PlayerState->GetTeam()) - 1, 0);
	SpawnForRound(Target, Index, false);
	UE_LOG(LogValorRange, Log, TEXT("%s 다시 시작"), *PlayerState->GetPlayerName());
}
