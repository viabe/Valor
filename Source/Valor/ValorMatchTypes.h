#pragma once

#include "CoreMinimal.h"
#include "ValorMatchTypes.generated.h"

class AActor;
class AController;

// 팀. 공격·수비는 팀이 아니라 "이번 라운드에 팀이 맡은 쪽"이다(전반 12라운드 뒤 서로 바뀐다).
UENUM(BlueprintType)
enum class EValorTeam : uint8
{
	None,
	TeamA,
	TeamB
};

UENUM(BlueprintType)
enum class EValorTeamSide : uint8
{
	None,
	Attack,
	Defense
};

// 라운드 진행 단계(서버가 정하고 GameState로 모두에게 복제).
UENUM(BlueprintType)
enum class EValorRoundPhase : uint8
{
	// 데스매치이거나, 경기 모드가 첫 라운드를 시작하기 전(접속 대기). 자유롭게 움직이고 쏠 수 있다.
	WaitingToStart,
	// 요원 선택(경기 시작 전). 움직이거나 쏠 수 없다. 화면에 요원 선택 창이 뜬다.
	AgentSelect,
	// 구매 단계: 스폰에서 움직이지 못하고(스폰 장벽 대신) 쏠 수 없다. 상점이 열린다.
	BuyPhase,
	// 교전.
	Combat,
	// 스파이크 설치 뒤(폭발까지 45초). 남은 시간은 폭발 시각이다.
	SpikePlanted,
	// 라운드 결과가 정해진 뒤 잠시(교전은 계속 가능, 결과는 바뀌지 않음).
	RoundEnd,
	// 경기 종료. 잠시 뒤 새 경기를 시작한다.
	MatchEnd
};

UENUM(BlueprintType)
enum class EValorRoundEndReason : uint8
{
	None,
	Elimination,
	TimeExpired,
	SpikeDetonated,
	SpikeDefused
};

namespace ValorTeams
{
	// 상대 팀. None은 None.
	VALOR_API EValorTeam GetOpposingTeam(EValorTeam Team);

	// 액터(캐릭터·컨트롤러·PlayerState)의 팀. PlayerState가 없으면(테스트 더미 등) None.
	VALOR_API EValorTeam GetTeamOf(const AActor* Actor);

	// 둘 다 팀이 있고 같은 팀이면 아군. 자기 자신은 아군이 아니다(호출 쪽에서 따로 거른다).
	VALOR_API bool AreAllies(const AActor* A, const AActor* B);
}

// 점수판·어시스트 규칙(서버 게임 모드와 테스트가 같이 쓴다).
namespace ValorScoreRules
{
	// 어시스트(13.10 패치 노트, 2026-11-10): 아군이 처치하기 3초 안에 10 넘게 피해, 또는 시점과 상관없이 50 이상 피해.
	constexpr float AnyTimeAssistDamage = 50.0f;
	constexpr float RecentAssistDamage = 10.0f;
	constexpr double RecentAssistSeconds = 3.0;
	// 회복 어시스트(같은 패치): 회복이 끝난 뒤 10초 안에 회복받은 아군이 처치.
	constexpr double HealAssistSeconds = 10.0;
	// 섬광·정찰 어시스트: 효과 중 또는 끝난 뒤 이 시간(초) 안에 처치(공개 수치 없음, 추정).
	constexpr double UtilityAssistGraceSeconds = 1.0;

	// 전투 점수(Riot 미공개, 커뮤니티 분석): 피해 1점당 1점, 처치 150/130/110/90/70(처치 전 남은 적 5/4/3/2/1명),
	// 한 라운드 두 번째 처치부터 처치마다 +50, 피해 없는 어시스트 +25. ACS = 합계 / 라운드 수.
	constexpr int32 MultiKillBonus = 50;
	constexpr int32 NonDamageAssistScore = 25;

	struct FDamageHit
	{
		double Time = 0.0;
		float Damage = 0.0f;
	};

	// 처치 시각 기준 최근 Window초 안에 준 피해 합.
	VALOR_API float SumRecentDamage(const TArray<FDamageHit>& Hits, double KillTime, double WindowSeconds = RecentAssistSeconds);
	VALOR_API bool QualifiesForDamageAssist(float TotalDamage, float RecentDamage);
	VALOR_API bool QualifiesForUtilityAssist(double EffectEndTime, double KillTime);
	VALOR_API bool QualifiesForHealAssist(double HealEndTime, double KillTime);

	// 처치 점수: 처치 직전 살아 있던 적 수(맞은 사람 포함, 1~5로 자름).
	VALOR_API int32 ComputeKillScore(int32 EnemiesAliveBeforeKill);
	// 이번 라운드 몇 번째 처치인지(1부터) → 추가 점수.
	VALOR_API int32 ComputeMultiKillBonus(int32 KillNumberThisRound);
	VALOR_API int32 ComputeAverageCombatScore(int32 TotalScore, int32 RoundsPlayed);
}

// 경기 규칙의 순수 계산(서버 게임 모드와 테스트가 같이 쓴다). 값은 발로란트 경쟁전 기준이다.
namespace ValorMatchRules
{
	// 라운드 보상. 이긴 팀 3000. 진 팀은 연패 수(이번 패배 포함, 1부터)에 따라 1900 / 2400 / 2900(3연패 이상).
	VALOR_API int32 ComputeRoundReward(bool bWon, int32 LossStreakIncludingThisRound);

	// 크레딧 상한(9000)으로 자른다.
	VALOR_API int32 ClampCredits(int32 Credits, int32 MaxCredits = 9000);

	// 경기 승자. 먼저 RoundsToWin(13)을 이기면 승리. 둘 다 RoundsToWin-1(12) 이상이 되면 연장전이라 2점 차가 나야 끝난다.
	VALOR_API EValorTeam GetMatchWinner(int32 ScoreA, int32 ScoreB, int32 RoundsToWin = 13);

	// 이 라운드(1부터)가 연장전인가. 전반·후반 RoundsPerHalf(12)씩을 넘긴 라운드다.
	VALOR_API bool IsOvertimeRound(int32 RoundNumber, int32 RoundsPerHalf = 12);

	// 이 라운드에 공격하는 팀. 전반은 TeamA, 후반은 TeamB, 연장전은 매 라운드 번갈아(첫 연장 라운드는 TeamA).
	VALOR_API EValorTeam GetAttackingTeam(int32 RoundNumber, int32 RoundsPerHalf = 12);

	// 경제 초기화 라운드(1라운드, 후반 첫 라운드)의 시작 크레딧. 상점에 권총이 없으면(권총 에셋 전) 800으로는 실드밖에 못 사므로
	// 가장 싼 총(CheapestWeaponCost)을 하나 살 수 있을 만큼으로 올린다. 권총이 상점에 들어오면 원래 값(StartingCredits)이다.
	VALOR_API int32 ComputeEconomyResetCredits(int32 StartingCredits, bool bShopHasSidearms, int32 CheapestWeaponCost);

	// 전멸 판정의 승자. 설치 전: 먼저 전멸한 팀의 상대가 이긴다. 설치 뒤: 수비 전멸이면 공격 승, 공격 전멸은 끝나지 않는다
	// (수비가 해체해야 이기고, 못 하면 폭발로 공격 승). 끝나지 않으면 None.
	VALOR_API EValorTeam GetEliminationWinner(bool bAttackersEliminated, bool bDefendersEliminated, bool bSpikePlanted, EValorTeam AttackingTeam);

	// 이 라운드 시작에 경제를 초기화하는가(1라운드, 후반 첫 라운드). 초기화하면 크레딧이 시작값이 되고 들고 있던 장비도 없어진다.
	VALOR_API bool IsEconomyResetRound(int32 RoundNumber, int32 RoundsPerHalf = 12);

	// 재접속(7-2): 지금 나간 사람의 자리(경기 기록)를 남겨 두는가. 경기가 진행 중일 때(요원 선택 ~ 마지막 라운드)만.
	// 경기 전 대기실과 경기 끝 결과 화면(곧 대기실로 돌아가 기록을 지운다)에서는 남기지 않는다.
	VALOR_API bool ShouldKeepDisconnectedPlayer(int32 RoundNumber, EValorRoundPhase Phase);

	// 재접속: 나간 사람의 장비(총·실드·이번 라운드 구매)를 남겨 두는가. 구매 단계에 나갔을 때만.
	// 교전 중에 나가면 캐릭터가 사라지며 장비도 없어진다(죽은 것과 같다).
	VALOR_API bool ShouldKeepLoadoutOnLeave(EValorRoundPhase Phase);

	// 나간 사람의 캐릭터를 그 자리에 남기는 단계(8-1): 라운드가 진행 중인 구매·교전·설치 뒤·라운드 결과.
	// 남은 캐릭터는 그 라운드 동안 서 있고(죽을 수 있다) 다음 라운드 시작에 치운다. 돌아오면 이어받는다.
	VALOR_API bool ShouldKeepAbandonedPawn(EValorRoundPhase Phase);
}

// 항복 투표(7-3) 결과. 투표가 끝난 뒤 잠시 화면에 보인다.
UENUM()
enum class EValorSurrenderResult : uint8
{
	None,
	Passed,
	Failed
};

// 항복 투표를 시작할 수 없는 이유(None이면 시작할 수 있다).
UENUM()
enum class EValorSurrenderBlock : uint8
{
	None,
	// 경기 중이 아니다(대기실·요원 선택·경기 끝).
	NotInMatch,
	// 아직 이른 라운드.
	TooEarly,
	// 이번 반(전반·후반·연장전)에 이미 한 번 했다.
	AlreadyUsed,
	// 우리 팀 투표가 이미 진행 중이다.
	InProgress
};

// 한 팀의 항복 투표 상태(서버가 그 팀 사람에게만 Client RPC로 보낸다. 상대 팀은 투표가 있는지 모른다).
USTRUCT()
struct FValorSurrenderVoteView
{
	GENERATED_BODY()

	UPROPERTY()
	bool bActive = false;

	// 투표를 시작한 사람.
	UPROPERTY()
	FString CallerName;

	// 찬성 수 / 필요한 수(접속 중인 우리 팀 사람 전원).
	UPROPERTY()
	uint8 YesVotes = 0;

	UPROPERTY()
	uint8 RequiredVotes = 0;

	// 받는 사람의 표: 0 아직, 1 찬성, -1 반대.
	UPROPERTY()
	int8 MyVote = 0;

	// 투표가 끝나는 서버 월드 시간.
	UPROPERTY()
	float EndServerTime = 0.0f;

	// 끝난 투표의 결과(bActive가 false일 때). 화면이 잠시 보여 준다.
	UPROPERTY()
	EValorSurrenderResult Result = EValorSurrenderResult::None;
};

// 항복 투표 규칙(서버 게임 모드와 테스트가 같이 쓴다). 발로란트 경쟁전 기준.
//   - 채팅 /ff 또는 버튼으로 시작, 시작한 사람은 찬성. F5 찬성, F6 반대. 투표하지 않으면 반대로 친다(시간이 끝나면 실패).
//   - 접속 중인 우리 팀 사람이 모두 찬성해야 한다(나간 사람·봇은 세지 않는다).
//   - 팀마다 반(전반·후반·연장전)에 한 번. 실패해도 쓴 것으로 친다. 5라운드부터.
//   - 통과하면 경기가 바로 끝나고 상대 팀이 이긴다.
namespace ValorSurrenderRules
{
	constexpr int32 DefaultMinRound = 5;
	// 투표 시간(공개 수치 없음, 추정).
	constexpr float DefaultVoteSeconds = 30.0f;

	// 이 라운드가 몇 번째 반인가: 0 전반, 1 후반, 2 연장전.
	VALOR_API int32 GetVotePeriod(int32 RoundNumber, int32 RoundsPerHalf = 12);

	// 투표할 수 있는 단계(구매·교전·설치 뒤·라운드 결과).
	VALOR_API bool IsVotePhase(EValorRoundPhase Phase);

	// 시작할 수 있나. UsedPeriod는 이 팀이 마지막으로 투표한 반(-1이면 아직 없음).
	VALOR_API EValorSurrenderBlock CanStartVote(EValorRoundPhase Phase, int32 RoundNumber, int32 MinRound, int32 UsedPeriod, bool bVoteInProgress, int32 RoundsPerHalf = 12);

	// 진행 중인 투표의 결과: 모두 찬성이면 통과, 반대가 하나라도 있거나 시간이 끝나면 실패, 아니면 None(계속).
	VALOR_API EValorSurrenderResult EvaluateVote(int32 YesVotes, int32 NoVotes, int32 EligibleVoters, bool bTimeExpired);

	// 시작할 수 없을 때 보여 줄 문구.
	VALOR_API FString GetBlockMessage(EValorSurrenderBlock Block, int32 MinRound);

	// 채팅으로 항복 투표를 시작(또는 찬성)하는 명령인가: /ff, /surrender, /concede(대소문자·앞뒤 공백 무시). 이 글은 채팅으로 보내지 않는다.
	VALOR_API bool IsChatCommand(const FString& Text);
}

// 잠수 감지(8-2) 상태.
enum class EValorAfkState : uint8
{
	Active,
	// 곧 내보낸다(화면에 경고).
	Warning,
	// 내보낸다.
	Kick
};

// 잠수 감지(8-2). 서버 URL ?AfkSeconds=N(0이면 끔, 기본 끔). 라운드 중에 살아 있는 사람이 N초 동안 아무 입력이 없으면 내보낸다.
// 마지막 15초(N의 절반보다 길지 않게)는 화면에 경고. 입력: 키·마우스 버튼 누름, 마우스 이동(클라가 1초에 한 번까지 서버에 알린다).
// 나간 사람처럼 자리·캐릭터가 남으므로 다시 들어올 수 있다.
namespace ValorAfkRules
{
	constexpr float DefaultWarningSeconds = 15.0f;

	// 잠수 시간을 세는가: 구매·교전·설치 뒤 단계에 살아 있을 때만(죽어서 관전하거나 요원 선택·결과 화면은 세지 않는다).
	VALOR_API bool ShouldCountIdle(EValorRoundPhase Phase, bool bAlive);

	// 경고를 시작하는 잠수 시간.
	VALOR_API float GetWarningStart(float KickSeconds, float WarningSeconds = DefaultWarningSeconds);

	VALOR_API EValorAfkState Evaluate(float IdleSeconds, float KickSeconds, float WarningSeconds = DefaultWarningSeconds);

	// 내보낼 때 그 사람 메뉴에 보이는 이유.
	VALOR_API FString GetKickReason();
}

// 대기실 팀 바꾸기(7-7)를 할 수 없는 이유(None이면 바꿀 수 있다).
enum class EValorTeamSwitchBlock : uint8
{
	None,
	// 대기실(경기 전 접속 대기)이 아니다.
	NotInLobby,
	// 팀이 없다(관전자 등).
	NoTeam,
	// 옮겨 갈 팀이 꽉 찼다.
	TeamFull
};

// 대기실 팀 바꾸기(7-7). 방장이 없으므로 각자 상대 팀으로 옮긴다. 경기 시작 전(0라운드 대기)에만, 한 팀은 5명까지.
// 인원이 한쪽으로 쏠려도 막지 않는다(발로란트 사용자 설정 게임과 같다. 빈 팀은 전멸로 지지 않는다).
namespace ValorLobbyRules
{
	constexpr int32 MaxTeamSize = 5;

	VALOR_API EValorTeamSwitchBlock CanSwitchTeam(EValorRoundPhase Phase, int32 RoundNumber, EValorTeam CurrentTeam, int32 TargetTeamCount, int32 TeamSizeLimit = MaxTeamSize);

	// 결과 문구(바꿨으면 "YOU JOINED TEAM B", 아니면 이유).
	VALOR_API FString GetSwitchMessage(EValorTeamSwitchBlock Block, EValorTeam NewTeam);
}

// 스파이크 설치·해체 진행 계산(서버 스파이크와 테스트가 같이 쓴다). 값은 발로란트 기준: 설치 4초, 해체 7초(절반 3.5초 지점 저장).
namespace ValorSpikeRules
{
	// 설치: 누르고 있고 조건이 맞으면 쌓이고, 끊기면 처음부터.
	VALOR_API float AdvancePlant(float Progress, float DeltaSeconds, bool bPlanting);

	// 해체: 누르고 있으면 쌓이고, 끊기면 저장 지점(절반을 넘겼으면 절반)으로 돌아간다. InOutCheckpoint를 갱신한다.
	VALOR_API float AdvanceDefuse(float Progress, float& InOutCheckpoint, float DeltaSeconds, bool bDefusing, float DefuseSeconds);

	// 스파이크 모델 펼침 애니메이션 비율(0 = 접힘, 1 = 다 펼침). 설치 진행을 그대로 따른다(애니메이션 길이 = 설치 시간 4초).
	VALOR_API float GetDeployFraction(float PlantProgress, float PlantSeconds);

	// 클라 화면용 설치 진행: 복제 값(초당 몇 번)을 그대로 쓰면 애니메이션이 끊겨 보이므로 로컬 시간으로 앞서 나간다.
	// 복제 값보다 뒤처지면 따라잡고, 최대 MaxLeadSeconds까지만 앞선다. 복제 값이 0(끊김·떨어짐)이면 0.
	VALOR_API float SmoothPlantDisplay(float DisplayProgress, float ReplicatedProgress, float DeltaSeconds, float MaxLeadSeconds = 0.25f);

	// 떨어진 스파이크가 땅으로 떨어지는 높이(cm). 중력으로 내려와 0에서 멈춘다. InOutVelocity(cm/s, 아래가 +)를 갱신한다.
	VALOR_API float AdvanceDropFall(float HeightCm, float& InOutVelocity, float DeltaSeconds, float GravityCm = 980.0f);
}
