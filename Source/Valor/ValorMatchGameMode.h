#pragma once

#include "CoreMinimal.h"
#include "ValorGameMode.h"
#include "AbilitySystem/ValorAgentTypes.h"
#include "ValorMatchTypes.h"
#include "Player/ValorBotTypes.h"
#include "ValorMatchGameMode.generated.h"

class AValorGameState;
class AValorPlayerState;

/**
 * 경쟁전 규칙(서버 전용): 두 팀, 라운드 상태 머신, 경제(크레딧·상점), 스파이크(설치·해체·폭발).
 *
 * 라운드 흐름: 접속 대기(PreMatchDelay) → [구매 30초 → 교전 100초 → 라운드 종료 7초] 반복 → 경기 종료 15초 → 새 경기.
 *   - 라운드 시작: 모든 플레이어를 팀 스폰에 새로 스폰한다. 살아남은 사람은 총·실드를 그대로 가져가고, 죽은 사람은 기본 무장(칼, 권총 BP가 생기면 클래식)이다.
 *   - 승리 조건: 상대 팀 전멸(설치 뒤 공격 전멸은 제외), 시간 종료(설치 전, 수비 승), 해체(수비 승), 폭발(공격 승).
 *   - 13승 선승, 12라운드 뒤 공수 교대(경제 초기화), 12:12면 연장전(2점 차, 매 라운드 공수 교대, 크레딧 5000).
 * 경제: 시작 800, 승리 3000, 패배 1900/2400/2900(연패), 적 처치 200, 상한 9000. 구매 단계에서만 사고, 이번 라운드에 산 것은 되팔 수 있다.
 * 왜 GameMode인가: 규칙은 서버만 알고 바꾼다. 결과(단계·점수·크레딧·팀)만 GameState/PlayerState로 복제하고,
 *   클라는 그 값으로 화면(HUD)과 예측(구매 단계 이동·발사 금지)을 맞춘다.
 * 트레이드오프:
 *   - 구매 단계에도 움직이고 쏠 수 있다(발로란트). 맵에 스폰 장벽이 아직 없으므로 지금은 구매 단계에 상대 스폰까지 갈 수 있다.
 *   - 죽은 뒤에는 시체 시점에 머문다(아군 관전은 이후).
 *   - 팀별 스폰이 없는 맵(태그 없는 PlayerStart)은 시작점을 서로 먼 두 무리로 나누고, 하나뿐이면 그 앞쪽에 상대 스폰을 만든다.
 */
UCLASS()
class VALOR_API AValorMatchGameMode : public AValorGameMode
{
	GENERATED_BODY()

public:
	AValorMatchGameMode();

	// URL 옵션으로 단계 시간을 바꿀 수 있다(개발·자동 테스트용): ?BuyTime=5?RoundTime=20?RoundEndTime=3?MatchEndTime=5?PreMatchTime=1
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void InitGameState() override;
	virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;
	virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;
	virtual void Logout(AController* Exiting) override;
	virtual void SetPlayerDefaults(APawn* PlayerPawn) override;

	// === 상점(서버). PlayerController의 서버 RPC가 부른다. 성공하면 true ===
	bool TryBuyWeapon(AController* Buyer, TSubclassOf<class AValorWeaponBase> WeaponClass);
	bool TryBuyShield(AController* Buyer, int32 ShieldIndex);
	bool TrySellWeapon(AController* Buyer, TSubclassOf<class AValorWeaponBase> WeaponClass);
	bool TrySellShield(AController* Buyer, int32 ShieldIndex);
	bool TryBuyAbility(AController* Buyer, EValorAbilitySlot Slot);
	bool TrySellAbility(AController* Buyer, EValorAbilitySlot Slot);

	// 개발용: 궁극기 포인트를 정한다.
	void DebugSetUltimatePoints(AController* Target, int32 Points);

	// 대기실(?Lobby=1, 데디 서버): 시간 제한 없이 기다리다 사람이 MinPlayers명 모이면 카운트다운(LobbyCountdown초) 뒤 시작.
	//   카운트다운 중에 인원이 줄면 다시 기다린다. 방장이 없으므로 서버 규칙으로 시작한다(개발 중에는 ValorSkipPhase로 바로 시작).
	bool IsWaitingInLobby() const { return bLobby && CurrentPhase == EValorRoundPhase::WaitingToStart; }

	// 에디터 PIE 전용: 시작 화면에 있는 창이 하나라도 있으면 경기 시작을 미루고, 모두 플레이를 누르면 시작한다.
	void UpdateStartScreenHold();

	// 요원 선택 단계(서버). 고르기는 같은 팀이 확정한 요원이면 거부, 확정은 고른 요원이 있어야 한다.
	bool TrySelectAgent(AController* Player, TSubclassOf<class UValorAgentDefinition> AgentClass);
	bool TryLockAgent(AController* Player);
	const TArray<TSubclassOf<class UValorAgentDefinition>>& GetAvailableAgents() const { return AvailableAgents; }

	// 요원 바꾸기(이름으로, AvailableAgents에서 찾음). 충전은 그 요원의 경제 초기화 상태로, 지금 캐릭터의 스킬도 바로 바꾼다.
	bool SetAgentByName(AController* Target, const FString& AgentName);

	// 개발용: 지금 단계를 바로 끝낸다(단계 타이머가 끝난 것과 같다).
	void DebugSkipPhase();

	// 개발용: 봇 한 명을 팀에 넣는다(None이면 인원이 적은 팀). 대기·구매 단계면 바로 스폰, 아니면 다음 라운드.
	// 행동·실력은 지금 봇 설정(BotBehavior·BotSkill)을 따른다. 기본은 Idle(허수아비).
	void AddBot(EValorTeam Team);

	// 연습용 봇(6-6): 모든 봇(지금 있는 봇 + 앞으로 넣을 봇)의 행동·실력. 콘솔 ValorBotMode/ValorBotSkill, URL ?BotMode=Fight?BotSkill=Hard.
	void SetBotBehavior(EValorBotBehavior NewBehavior);
	void SetBotSkill(EValorBotSkill NewSkill);
	EValorBotBehavior GetBotBehavior() const { return BotBehavior; }
	EValorBotSkill GetBotSkill() const { return BotSkill; }

	// === 재접속(7-2) ===
	// 경기 중에 나간 사람의 자리(경기 기록)를 경기가 끝날 때까지 남겨 둔다. 같은 온라인 ID로 다시 들어오면 되돌린다.
	// 확인용(도구): 보관 중인 사람 수, 이름으로 찾기.
	int32 GetDisconnectedPlayerCount() const { return DisconnectedPlayers.Num(); }
	const AValorPlayerState* FindDisconnectedPlayer(const FString& PlayerName) const;
	// 접속이 끊겨 캐릭터를 치우기 직전(AValorPlayerController::PawnLeavingGame). 구매 단계면 지금 장비를 남길 수 있게 기록한다.
	void HandlePawnLeavingGame(AController& Leaving);
	// 나간 사람의 캐릭터를 그 자리에 남긴다(8-1, 규칙 ValorMatchRules::ShouldKeepAbandonedPawn). 남겼으면 true(컨트롤러만 떼고 캐릭터는 치우지 않는다).
	// 남은 캐릭터는 그 라운드 동안 팀 생존자로 세고, 죽으면 보관 기록에 사망이 적힌다. 같은 라운드에 돌아오면 이어받는다.
	bool TryAbandonPawn(AController& Leaving);
	// 확인용(도구): 이름으로 남은 캐릭터 찾기.
	class AValorCharacter* FindAbandonedPawn(const FString& OwnerName) const;

	// === 대기실 팀 바꾸기(7-7) ===
	// 상대 팀으로 옮긴다(서버 RPC가 부른다). 규칙은 ValorLobbyRules: 0라운드 대기 중에만, 한 팀 5명까지.
	// 옮기면 새 팀 스폰에 다시 세운다. 결과·이유는 그 사람의 채팅 창에 안내로 보낸다.
	void HandleTeamSwitchRequest(AController* Player);

	// 맵 고르기(9-5, ValorMatchGameModeMapVote.cpp): 경기 끝 투표. Index는 0부터, 범위 밖이면 무시. 다시 고르면 바뀐다.
	void HandleMapVote(AController* Player, int32 Index);
	const TArray<FString>& GetMapPool() const { return MapPool; }

	// === 항복 투표(7-3) ===
	// 플레이어의 표(서버 RPC가 부른다). 우리 팀 투표가 없으면 찬성은 새 투표를 시작한다(시작한 사람은 찬성).
	// 시작할 수 없으면 이유를 그 사람에게만 알린다. 규칙은 ValorSurrenderRules.
	void HandleSurrenderVote(AController* Voter, bool bYes);
	// 확인용(도구): 팀 투표가 진행 중인가, 그 팀이 마지막으로 투표한 반.
	bool IsSurrenderVoteActive(EValorTeam Team) const;
	int32 GetSurrenderUsedPeriod(EValorTeam Team) const;

	// === 스파이크(서버, AValorSpike가 부른다) ===
	// 설치: 교전 → 설치 단계(폭발까지 SpikeDetonationSeconds), 공격 팀 전원 +PlantBonus.
	void HandleSpikePlanted(class AValorCharacter* Planter);
	// 해체: 수비 승.
	void HandleSpikeDefused(class AValorCharacter* Defuser);

	// 팀 배정(테스트용 공개): 인원이 적은 팀, 같으면 TeamA.
	static EValorTeam PickTeamForNewPlayer(int32 CountA, int32 CountB);

	// 태그 없는 시작점 나누기(테스트용 공개): 서로 가장 먼 두 점을 기준으로 가까운 쪽 무리(0 또는 1)에 넣는다.
	static void SplitSpawnGroups(const TArray<FVector>& Locations, TArray<int32>& OutGroups);

protected:
	virtual float GetRespawnDelayAfterDeath() const override { return -1.0f; }
	virtual AValorPlayerState* ResolveVictimState(AValorCharacter& Victim) const override;
	virtual void OnCharacterKilled(AValorCharacter* Victim, AController* VictimController, AValorPlayerState* VictimState, AValorPlayerState* KillerState, bool bSelfKill) override;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Timing", meta=(ClampMin="0.0"))
	float PreMatchDelaySeconds = 3.0f;

	// ?Lobby=1이면 대기 단계에 시간을 걸지 않고 인원을 기다린다. ?MinPlayers=, ?LobbyCountdown=으로 바꾼다.
	bool bLobby = false;
	int32 LobbyMinPlayers = 2;
	float LobbyCountdownSeconds = 10.0f;

	// 사람 수가 바뀔 때(접속·나감) 카운트다운을 걸거나 푼다.
	void UpdateLobbyCountdown();

	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Timing", meta=(ClampMin="1.0"))
	float BuyPhaseSeconds = 30.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Timing", meta=(ClampMin="1.0"))
	float RoundSeconds = 100.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Timing", meta=(ClampMin="1.0"))
	float RoundEndSeconds = 7.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Timing", meta=(ClampMin="1.0"))
	float MatchEndSeconds = 15.0f;

	// 설치 뒤 폭발까지(초). URL ?SpikeTime=로 바꿀 수 있다.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Timing", meta=(ClampMin="1.0"))
	float SpikeDetonationSeconds = 45.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Rounds", meta=(ClampMin="1"))
	int32 RoundsPerHalf = 12;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Rounds", meta=(ClampMin="1"))
	int32 RoundsToWin = 13;

	// 항복 투표를 시작할 수 있는 첫 라운드. URL ?SurrenderRound=로 바꿀 수 있다.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Surrender", meta=(ClampMin="1"))
	int32 SurrenderMinRound = ValorSurrenderRules::DefaultMinRound;

	// 잠수 감지(8-2): 이만큼(초) 입력이 없으면 내보낸다. 0이면 끔(기본). URL ?AfkSeconds=90.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Afk", meta=(ClampMin="0.0"))
	float AfkKickSeconds = 0.0f;

	// 투표 시간(초). URL ?SurrenderVoteTime=로 바꿀 수 있다.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Surrender", meta=(ClampMin="1.0"))
	float SurrenderVoteSeconds = ValorSurrenderRules::DefaultVoteSeconds;

	// 경제 초기화 라운드(1라운드, 후반 첫 라운드)의 시작 크레딧. 상점에 권총이 없는 동안(권총 에셋 전)은
	// 가장 싼 총을 하나 살 수 있도록 그 값까지 올려 준다(ValorMatchRules::ComputeEconomyResetCredits, 지금 버키 850).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Economy", meta=(ClampMin="0"))
	int32 StartingCredits = 800;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Economy", meta=(ClampMin="0"))
	int32 OvertimeCredits = 5000;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Economy", meta=(ClampMin="0"))
	int32 KillReward = 200;

	// === 요원·스킬 ===
	// 요원 선택을 끈 경기에서 받는 요원. 기본은 Brimstone.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Agent")
	TSubclassOf<class UValorAgentDefinition> DefaultAgentClass;

	// 경기 시작 전에 요원 선택 단계를 둔다(끄면 모두 기본 요원으로 바로 시작).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Agent")
	bool bUseAgentSelect = true;

	// 요원 선택 시간(초). URL ?SelectTime=으로 바꿀 수 있다.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Agent", meta=(ClampMin="1.0"))
	float AgentSelectSeconds = 30.0f;

	// 고를 수 있는 요원(요원 선택·개발 명령 ValorAgent).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Agent")
	TArray<TSubclassOf<class UValorAgentDefinition>> AvailableAgents;

	// 궁극기 포인트: 처치·사망·설치·해체 각 1점.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Agent", meta=(ClampMin="0"))
	int32 UltimatePointsPerEvent = 1;

	// 스파이크를 설치하면 공격 팀 전원이 받는다(라운드를 져도 받는다).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Economy", meta=(ClampMin="0"))
	int32 PlantBonus = 300;

	// === 스파이크 ===
	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Spike")
	TSubclassOf<class AValorSpike> SpikeClass;

	// 폭발 반경(cm). 안에 있는 캐릭터는 팀과 관계없이 죽는다.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Spike", meta=(ClampMin="0.0"))
	float DetonationRadiusCm = 2500.0f;

	// 맵에 스파이크 지점(AValorSpikeSite)이 없으면 수비 스폰 양옆에 임시 지점 A·B를 만든다(시스템 확인용).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Spike")
	bool bCreateFallbackSpikeSites = true;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Spike", meta=(ClampMin="100.0"))
	float FallbackSiteOffsetCm = 700.0f;

	// 구매 단계에 이동을 묶는다(기본 끔: 발로란트처럼 구매 단계에도 움직인다. 스폰 장벽이 없는 맵에서 돌진을 막고 싶을 때 켠다).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Match")
	bool bFreezePlayersDuringBuyPhase = false;

	// 구매 단계에 사격을 막는다(기본 끔).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Match")
	bool bBlockFireDuringBuyPhase = false;

	// 라운드 시작에 바닥의 총(떨어진 총, 맵에 놓인 총 모두)을 없앤다. 맵에 놓인 총은 경제를 깨므로 경기 모드에서는 지운다.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Match")
	bool bRemoveWeaponPickupsEachRound = true;

	// 팀별 스폰: PlayerStart의 Player Start Tag가 이 이름이면 그쪽 스폰이다.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Spawn")
	FName AttackStartTag = TEXT("Attack");

	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Spawn")
	FName DefenseStartTag = TEXT("Defense");

	// 시작점이 하나뿐인 맵에서 상대 스폰을 만들 거리(그 시작점의 앞쪽).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Spawn", meta=(ClampMin="200.0"))
	float FallbackSideSeparationCm = 2000.0f;

	// 같은 스폰에 선 팀원 사이 간격(옆으로).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Match|Spawn", meta=(ClampMin="60.0"))
	float TeammateSpawnSpacingCm = 120.0f;

private:
	AValorGameState* GetValorGameState() const;
	void GetMatchPlayers(TArray<AController*>& OutControllers) const;
	int32 CountPlayers(EValorTeam Team) const;
	int32 CountAlivePlayers(EValorTeam Team) const;

	void SetPhase(EValorRoundPhase NewPhase, float DurationSeconds);
	void HandlePhaseTimerExpired();
	void BeginRound();
	void StartCombatPhase();
	void EndRound(EValorTeam Winner, EValorRoundEndReason Reason);
	void ResetMatch();
	// 경기를 접고 처음(경기 시작 전)으로 되돌린다: 점수·기록·라운드 물체를 치우고 남은 사람을 팀 스폰에 다시 세운다.
	// 대기실 서버의 경기 끝, 사람이 모두 나간 서버에서 쓴다. 대기실이면 다시 인원을 기다리고, 아니면 다음 사람이 들어올 때 시작한다.
	void ReturnToWaiting(const TCHAR* Reason);
	// 누가 나간 다음 프레임(나간 컨트롤러가 목록에서 빠진 뒤): 사람이 아무도 없으면 경기를 접는다.
	void HandlePlayerLeft();

	// 재접속(7-2): 나가는 사람의 기록을 보관용 PlayerState(복제하지 않음, 점수판 목록 밖)로 남긴다.
	void SaveDisconnectedPlayer(AController& Exiting);
	// 같은 온라인 ID의 보관 기록이 있으면 새 PlayerState로 되돌리고 true.
	bool RestoreDisconnectedPlayer(AValorPlayerState& PlayerState);
	void ClearDisconnectedPlayers();
	// 점수판용 복제 목록(AValorGameState::DisconnectedPlayers)을 보관 기록에 맞춘다(7-7). 보관 기록이 바뀌는 곳마다 부른다.
	void RefreshDisconnectedView();
	// 팀 자리 수: 접속 중인 사람 + 그 팀의 보관 기록(나간 사람의 자리를 새로 온 사람이 채우지 않는다).
	int32 CountTeamSlots(EValorTeam Team) const;
	// 라운드 시작 준비(구매 기록 지우기, 스킬 충전, 경제 초기화·연장전 크레딧). 접속 중인 사람과 보관 기록이 같이 쓴다.
	void PrepareStateForRound(AValorPlayerState& PlayerState, bool bEconomyReset, bool bOvertime) const;
	void CheckElimination();

	// 항복 투표(7-3). 팀마다 하나.
	struct FSurrenderVoteState
	{
		bool bActive = false;
		FString CallerName;
		double EndTime = 0.0;
		// 이 팀이 마지막으로 투표한 반(-1이면 아직 없음).
		int32 UsedPeriod = -1;
		// 표(접속 중인 사람의 PlayerState → 찬성). 나간 사람의 표는 세지 않는다.
		TArray<TPair<TWeakObjectPtr<APlayerState>, bool>> Votes;
		FTimerHandle TimerHandle;
	};
	FSurrenderVoteState SurrenderVoteA;
	FSurrenderVoteState SurrenderVoteB;
	FSurrenderVoteState* GetSurrenderVote(EValorTeam Team);
	const FSurrenderVoteState* GetSurrenderVote(EValorTeam Team) const;
	// 투표할 수 있는 사람: 접속 중인 그 팀 사람(봇 제외).
	void GetSurrenderVoters(EValorTeam Team, TArray<class AValorPlayerController*>& OutVoters) const;
	// 표를 다시 세서 통과·실패를 정하고 팀에 알린다(표, 접속·나감, 시간 끝).
	void UpdateSurrenderVote(EValorTeam Team, bool bTimeExpired = false);
	void HandleSurrenderVoteExpired(EValorTeam Team);
	// 팀 사람에게 지금 투표 상태를 보낸다(Result는 끝난 투표의 결과).
	void SendSurrenderVote(EValorTeam Team, EValorSurrenderResult Result) const;
	void SendSurrenderVoteTo(class AValorPlayerController& Voter, EValorSurrenderResult Result) const;
	// 진행 중인 투표를 끝낸다(경기 끝·새 경기). bResetUsage면 반 사용 기록도 지운다.
	void CancelSurrenderVotes(bool bResetUsage);
	// 통과: 경기를 끝내고 상대 팀 승리.
	void ConcedeMatch(EValorTeam SurrenderingTeam);

	// 라운드 기록·MVP(8-4, ValorMatchGameModeSummary.cpp): 라운드 시작 점수를 적어 두고, 라운드 끝에 기록 한 칸, 경기 끝에 MVP.
	void SnapshotRoundStartScores();
	void RecordRoundSummary(EValorTeam Winner, EValorRoundEndReason Reason);
	void FinishMatchSummary(EValorTeam Winner);
	void GatherSummaryPlayers(TArray<AValorPlayerState*>& OutPlayers) const;
	TMap<TWeakObjectPtr<AValorPlayerState>, int32> RoundStartCombatScores;

	// 사격장(8-6, ValorMatchGameModeRange.cpp): ?Range=1이면 요원 선택·라운드 없이 끝나지 않는 구매 단계.
	// 크레딧 9000 유지, 스킬·궁극기 채움, 죽으면 2초 뒤 다시, 봇 ?Bots=N(기본 3, 상대 팀).
	void InitRangeOptions(const FString& Options);
	void BeginRange();
	void RefillRange();
	void HandleRangeDeath(AController* VictimController);
	void RespawnInRange(TWeakObjectPtr<AController> Controller);
	bool bPracticeRange = false;
	int32 RangeBotCount = 3;
	FTimerHandle RangeRefillTimerHandle;

	bool IsRoundLive() const { return CurrentPhase == EValorRoundPhase::Combat || CurrentPhase == EValorRoundPhase::SpikePlanted; }

	// 스킬: 요원 지정(없으면 기본 요원), 라운드 시작 충전, 궁극기 포인트, 캐릭터에 스킬 부여.
	void EnsureAgent(AValorPlayerState& PlayerState) const;
	void BeginAgentSelect();
	void FinishAgentSelect();
	TArray<const UClass*> GetAgentsLockedByTeam(EValorTeam Team, const AValorPlayerState* Except) const;
	void LockFallbackAgent(AValorPlayerState& PlayerState) const;
	void RefreshAbilityChargesForRound(AValorPlayerState& PlayerState, bool bEconomyReset) const;
	void AddUltimatePoints(AValorPlayerState* PlayerState, int32 Points) const;
	void GrantAgentAbilities(class AValorCharacter& Character) const;

	// 스파이크: 지점 확인(없으면 임시 지점), 이전 스파이크 정리, 공격 팀 한 명에게 지급.
	void EnsureSpikeSites();
	void SetupSpikeForRound();

	// 스폰
	void RebuildSpawnBases();
	FTransform FindSpawnTransform(EValorTeamSide Side, int32 IndexInSide) const;
	void SpawnForRound(AController* Controller, int32 IndexInSide, bool bKeepLoadout);
	// 캐릭터가 지금 가진 장비(주·보조무기, 실드).
	static struct FValorCarriedLoadout CaptureLoadout(const class AValorCharacter& Character);

	// 상점 공통 검사: 구매 단계 + 살아 있는 캐릭터 + PlayerState.
	bool GetBuyContext(AController* Buyer, class AValorCharacter*& OutCharacter, AValorPlayerState*& OutPlayerState) const;
	void SetShield(class AValorCharacter& Character, float Shield, float MaxShield) const;
	void RefundWeaponPurchaseInSlot(class AValorCharacter& Character, AValorPlayerState& PlayerState, uint8 SlotValue);

	FTimerHandle PhaseTimerHandle;
	EValorRoundPhase CurrentPhase = EValorRoundPhase::WaitingToStart;
	bool bMatchScheduled = false;
	// PIE 시작 화면 때문에 시작을 미루는 중(UpdateStartScreenHold).
	bool bHeldByStartScreen = false;
	int32 RoundNumber = 0;
	int32 ScoreA = 0;
	int32 ScoreB = 0;
	int32 LossStreakA = 0;
	int32 LossStreakB = 0;

	// 라운드 시작 때 팀에 사람이 있었나(혼자 연습할 때 빈 팀을 전멸로 치지 않는다).
	bool bTeamAHadPlayers = false;
	bool bTeamBHadPlayers = false;

	TArray<FTransform> AttackSpawnBases;
	TArray<FTransform> DefenseSpawnBases;

	// 재접속(7-2): 경기 중에 나간 사람의 기록. 경기를 접거나 새 경기를 시작하면 지운다.
	UPROPERTY(Transient)
	TArray<TObjectPtr<AValorPlayerState>> DisconnectedPlayers;

	// 나간 사람이 남긴 캐릭터(8-1). 다음 라운드 시작·경기 정리에 치운다.
	TArray<TWeakObjectPtr<AValorCharacter>> AbandonedPawns;

	// 잠수 감지(8-2): 1초마다 사람마다 잠수 시간을 보고 경고·내보내기.
	FTimerHandle AfkTimerHandle;
	void CheckAfkPlayers();

	// 맵 고르기(9-5). MapPool은 ?MapPool=에서 있는 맵만. 투표 칸은 경로, GameState에는 이름과 표 수.
	void InitMapPool(const FString& Options);
	void StartMapVote();
	void RefreshMapVoteCounts();
	// 투표가 있었으면 이긴 맵으로 서버를 옮기고 true.
	bool TravelToVotedMap();
	TArray<FString> MapPool;
	TArray<FString> MapVoteOptionPaths;
	TMap<TWeakObjectPtr<AController>, int32> MapVotes;
	AValorPlayerState* FindDisconnectedPlayerById(const FUniqueNetIdRepl& UniqueId) const;
	// 남은 캐릭터를 모두 치운다. bCaptureLoadout이면 살아 있는 캐릭터의 장비를 그 사람의 보관 기록으로 옮긴다(살아남은 사람처럼 다음 라운드에 가져간다).
	void ClearAbandonedPawns(bool bCaptureLoadout);
	// 돌아온 사람의 살아 있는 캐릭터를 목록에서 꺼낸다(없으면 nullptr).
	AValorCharacter* TakeAbandonedPawn(const FUniqueNetIdRepl& UniqueId);

	int32 BotCount = 0;
	EValorBotBehavior BotBehavior = EValorBotBehavior::Idle;
	EValorBotSkill BotSkill = EValorBotSkill::Normal;
	// 봇 무빙·조준 난수 시드(봇마다 다르게, 경기마다 같은 순서).
	int32 BotSeedCounter = 0;

	void ApplyBotConfigToAll();
};
