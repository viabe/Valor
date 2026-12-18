#include "ValorMatchGameMode.h"

#include "GameFramework/Controller.h"
#include "Player/ValorPlayerState.h"
#include "ValorGameState.h"
#include "ValorMatchSummary.h"

DEFINE_LOG_CATEGORY_STATIC(LogValorMatchSummary, Log, All);

// 라운드 기록·MVP(8-4). 선언과 설명은 ValorMatchGameMode.h "라운드 기록·MVP", 규칙은 ValorMatchSummary.h.

void AValorMatchGameMode::GatherSummaryPlayers(TArray<AValorPlayerState*>& OutPlayers) const
{
	// 경기에 든 사람(봇 포함)과 나가 있는 사람(7-2, 자리가 남아 있으므로 경기 MVP 후보).
	TArray<AController*> Controllers;
	GetMatchPlayers(Controllers);
	for (AController* Controller : Controllers)
	{
		if (AValorPlayerState* PlayerState = Controller ? Controller->GetPlayerState<AValorPlayerState>() : nullptr)
		{
			OutPlayers.AddUnique(PlayerState);
		}
	}
	for (AValorPlayerState* Disconnected : DisconnectedPlayers)
	{
		if (Disconnected)
		{
			OutPlayers.AddUnique(Disconnected);
		}
	}
}

void AValorMatchGameMode::SnapshotRoundStartScores()
{
	RoundStartCombatScores.Reset();
	TArray<AValorPlayerState*> Players;
	GatherSummaryPlayers(Players);
	for (AValorPlayerState* PlayerState : Players)
	{
		RoundStartCombatScores.Add(PlayerState, PlayerState->GetCombatScore());
	}
}

void AValorMatchGameMode::RecordRoundSummary(EValorTeam Winner, EValorRoundEndReason Reason)
{
	AValorGameState* ValorGameState = GetValorGameState();
	if (!ValorGameState)
	{
		return;
	}

	// 라운드 MVP: 이번 라운드에 얻은 전투 점수(지금 - 라운드 시작). 라운드 중에 처음 들어온 사람(시작 점수가 없음)은 빼고 본다.
	TArray<AValorPlayerState*> Players;
	GatherSummaryPlayers(Players);
	TArray<FValorMvpCandidate> Candidates;
	for (AValorPlayerState* PlayerState : Players)
	{
		const int32* StartScore = RoundStartCombatScores.Find(PlayerState);
		if (!StartScore)
		{
			continue;
		}
		FValorMvpCandidate& Candidate = Candidates.AddDefaulted_GetRef();
		Candidate.Name = PlayerState->GetPlayerName();
		Candidate.Team = PlayerState->GetTeam();
		Candidate.CombatScore = PlayerState->GetCombatScore() - *StartScore;
	}

	FValorRoundRecord Record;
	Record.Winner = Winner;
	Record.Reason = Reason;
	Record.AttackingTeam = ValorGameState->GetAttackingTeam();
	const int32 Mvp = ValorMatchSummary::PickMvp(Candidates);
	if (Mvp != INDEX_NONE)
	{
		Record.MvpName = Candidates[Mvp].Name;
		Record.MvpTeam = Candidates[Mvp].Team;
	}
	ValorGameState->AddRoundRecord(Record);
	UE_LOG(LogValorMatchSummary, Log, TEXT("라운드 %d 기록: 승리 %d, MVP %s(%d점)"), ValorGameState->GetRoundHistory().Num(), static_cast<int32>(Winner),
		Record.MvpName.IsEmpty() ? TEXT("없음") : *Record.MvpName, Mvp != INDEX_NONE ? Candidates[Mvp].CombatScore : 0);
}

void AValorMatchGameMode::FinishMatchSummary(EValorTeam Winner)
{
	AValorGameState* ValorGameState = GetValorGameState();
	if (!ValorGameState)
	{
		return;
	}

	// 경기 MVP는 이긴 팀 1등, 팀 MVP는 진 팀 1등(경기 전체 전투 점수 기준).
	TArray<AValorPlayerState*> Players;
	GatherSummaryPlayers(Players);
	TArray<FValorMvpCandidate> Candidates;
	for (AValorPlayerState* PlayerState : Players)
	{
		FValorMvpCandidate& Candidate = Candidates.AddDefaulted_GetRef();
		Candidate.Name = PlayerState->GetPlayerName();
		Candidate.Team = PlayerState->GetTeam();
		Candidate.CombatScore = PlayerState->GetCombatScore();
		Candidate.Kills = PlayerState->GetKills();
		Candidate.Deaths = PlayerState->GetDeaths();
	}
	const int32 MatchMvp = ValorMatchSummary::PickMvp(Candidates, Winner);
	const int32 TeamMvp = ValorMatchSummary::PickMvp(Candidates, ValorTeams::GetOpposingTeam(Winner));
	ValorGameState->SetMatchMvps(MatchMvp != INDEX_NONE ? Candidates[MatchMvp].Name : FString(), TeamMvp != INDEX_NONE ? Candidates[TeamMvp].Name : FString());
	UE_LOG(LogValorMatchSummary, Log, TEXT("경기 MVP %s, 팀 MVP %s"), *ValorGameState->GetMatchMvpName(), *ValorGameState->GetTeamMvpName());
}
