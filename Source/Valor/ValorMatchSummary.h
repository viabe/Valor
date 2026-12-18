#pragma once

#include "CoreMinimal.h"
#include "ValorMatchTypes.h"
#include "ValorMatchSummary.generated.h"

// 라운드 기록 한 칸(8-4). 서버가 라운드가 끝날 때 GameState에 하나씩 쌓고 모두에게 복제한다(점수판 라운드 줄, 결과 화면).
USTRUCT()
struct FValorRoundRecord
{
	GENERATED_BODY()

	UPROPERTY()
	EValorTeam Winner = EValorTeam::None;

	UPROPERTY()
	EValorRoundEndReason Reason = EValorRoundEndReason::None;

	// 이 라운드의 공격 팀(공수가 바뀐 곳에 칸 사이를 띄운다).
	UPROPERTY()
	EValorTeam AttackingTeam = EValorTeam::None;

	// 라운드 MVP: 이 라운드에 전투 점수를 가장 많이 얻은 사람(없으면 빈 이름). 이름으로 두어 나간 사람도 남는다.
	UPROPERTY()
	FString MvpName;

	UPROPERTY()
	EValorTeam MvpTeam = EValorTeam::None;
};

// MVP 후보 한 명(서버가 PlayerState에서 모은다).
struct FValorMvpCandidate
{
	FString Name;
	EValorTeam Team = EValorTeam::None;
	int32 CombatScore = 0;
	int32 Kills = 0;
	int32 Deaths = 0;
};

namespace ValorMatchSummary
{
	// 가장 잘한 사람의 순번(없으면 INDEX_NONE). 전투 점수 → 처치 → 적은 죽음 → 이름 순. 0점 이하는 MVP가 아니다.
	// Team이 None이 아니면 그 팀 사람만 본다.
	VALOR_API int32 PickMvp(const TArray<FValorMvpCandidate>& Candidates, EValorTeam Team = EValorTeam::None);

	// 점수판 라운드 칸 글자: 전멸 E, 해체 D, 폭발 S, 시간 T.
	VALOR_API TCHAR GetReasonIcon(EValorRoundEndReason Reason);
}
