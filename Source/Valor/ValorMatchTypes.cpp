#include "ValorMatchTypes.h"

#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "Player/ValorPlayerState.h"
#include "ValorCharacter.h"

namespace ValorTeams
{
	EValorTeam GetOpposingTeam(EValorTeam Team)
	{
		switch (Team)
		{
		case EValorTeam::TeamA: return EValorTeam::TeamB;
		case EValorTeam::TeamB: return EValorTeam::TeamA;
		default: return EValorTeam::None;
		}
	}

	EValorTeam GetTeamOf(const AActor* Actor)
	{
		const AValorPlayerState* PlayerState = Cast<AValorPlayerState>(Actor);
		if (!PlayerState)
		{
			if (const APawn* Pawn = Cast<APawn>(Actor))
			{
				PlayerState = Pawn->GetPlayerState<AValorPlayerState>();
				// 나간 사람이 남긴 캐릭터(8-1): 컨트롤러·PlayerState가 없으니 캐릭터에 적어 둔 팀.
				if (!PlayerState)
				{
					const AValorCharacter* Character = Cast<AValorCharacter>(Pawn);
					return Character ? Character->GetAbandonedTeam() : EValorTeam::None;
				}
			}
			else if (const AController* Controller = Cast<AController>(Actor))
			{
				PlayerState = Controller->GetPlayerState<AValorPlayerState>();
			}
		}

		return PlayerState ? PlayerState->GetTeam() : EValorTeam::None;
	}

	bool AreAllies(const AActor* A, const AActor* B)
	{
		const EValorTeam TeamOfA = GetTeamOf(A);
		return TeamOfA != EValorTeam::None && TeamOfA == GetTeamOf(B);
	}
}

namespace ValorMatchRules
{
	int32 ComputeRoundReward(bool bWon, int32 LossStreakIncludingThisRound)
	{
		if (bWon)
		{
			return 3000;
		}

		const int32 Streak = FMath::Clamp(LossStreakIncludingThisRound, 1, 3);
		return 1900 + ((Streak - 1) * 500);
	}

	int32 ClampCredits(int32 Credits, int32 MaxCredits)
	{
		return FMath::Clamp(Credits, 0, MaxCredits);
	}

	EValorTeam GetMatchWinner(int32 ScoreA, int32 ScoreB, int32 RoundsToWin)
	{
		const int32 High = FMath::Max(ScoreA, ScoreB);
		const int32 Low = FMath::Min(ScoreA, ScoreB);
		const bool bOvertime = Low >= RoundsToWin - 1;
		const bool bWon = bOvertime ? (High - Low >= 2) : (High >= RoundsToWin);
		if (!bWon)
		{
			return EValorTeam::None;
		}

		return ScoreA > ScoreB ? EValorTeam::TeamA : EValorTeam::TeamB;
	}

	bool IsOvertimeRound(int32 RoundNumber, int32 RoundsPerHalf)
	{
		return RoundNumber > RoundsPerHalf * 2;
	}

	EValorTeam GetAttackingTeam(int32 RoundNumber, int32 RoundsPerHalf)
	{
		if (IsOvertimeRound(RoundNumber, RoundsPerHalf))
		{
			const int32 OvertimeIndex = RoundNumber - (RoundsPerHalf * 2) - 1;
			return (OvertimeIndex % 2 == 0) ? EValorTeam::TeamA : EValorTeam::TeamB;
		}

		return RoundNumber <= RoundsPerHalf ? EValorTeam::TeamA : EValorTeam::TeamB;
	}

	int32 ComputeEconomyResetCredits(int32 StartingCredits, bool bShopHasSidearms, int32 CheapestWeaponCost)
	{
		if (bShopHasSidearms || CheapestWeaponCost <= 0)
		{
			return StartingCredits;
		}

		return FMath::Max(StartingCredits, CheapestWeaponCost);
	}

	EValorTeam GetEliminationWinner(bool bAttackersEliminated, bool bDefendersEliminated, bool bSpikePlanted, EValorTeam AttackingTeam)
	{
		const EValorTeam DefendingTeam = ValorTeams::GetOpposingTeam(AttackingTeam);
		if (bDefendersEliminated)
		{
			return AttackingTeam;
		}

		if (bAttackersEliminated && !bSpikePlanted)
		{
			return DefendingTeam;
		}

		return EValorTeam::None;
	}

	bool IsEconomyResetRound(int32 RoundNumber, int32 RoundsPerHalf)
	{
		return RoundNumber == 1 || RoundNumber == RoundsPerHalf + 1;
	}

	bool ShouldKeepDisconnectedPlayer(int32 RoundNumber, EValorRoundPhase Phase)
	{
		if (Phase == EValorRoundPhase::WaitingToStart || Phase == EValorRoundPhase::MatchEnd)
		{
			return false;
		}
		return Phase == EValorRoundPhase::AgentSelect || RoundNumber > 0;
	}

	bool ShouldKeepLoadoutOnLeave(EValorRoundPhase Phase)
	{
		return Phase == EValorRoundPhase::BuyPhase;
	}

	bool ShouldKeepAbandonedPawn(EValorRoundPhase Phase)
	{
		return Phase == EValorRoundPhase::BuyPhase || Phase == EValorRoundPhase::Combat || Phase == EValorRoundPhase::SpikePlanted || Phase == EValorRoundPhase::RoundEnd;
	}
}

namespace ValorSurrenderRules
{
	int32 GetVotePeriod(int32 RoundNumber, int32 RoundsPerHalf)
	{
		const int32 Half = FMath::Max(RoundsPerHalf, 1);
		if (RoundNumber <= Half)
		{
			return 0;
		}
		return RoundNumber <= Half * 2 ? 1 : 2;
	}

	bool IsVotePhase(EValorRoundPhase Phase)
	{
		return Phase == EValorRoundPhase::BuyPhase || Phase == EValorRoundPhase::Combat || Phase == EValorRoundPhase::SpikePlanted
			|| Phase == EValorRoundPhase::RoundEnd;
	}

	EValorSurrenderBlock CanStartVote(EValorRoundPhase Phase, int32 RoundNumber, int32 MinRound, int32 UsedPeriod, bool bVoteInProgress, int32 RoundsPerHalf)
	{
		if (!IsVotePhase(Phase) || RoundNumber <= 0)
		{
			return EValorSurrenderBlock::NotInMatch;
		}
		if (bVoteInProgress)
		{
			return EValorSurrenderBlock::InProgress;
		}
		if (RoundNumber < MinRound)
		{
			return EValorSurrenderBlock::TooEarly;
		}
		if (UsedPeriod == GetVotePeriod(RoundNumber, RoundsPerHalf))
		{
			return EValorSurrenderBlock::AlreadyUsed;
		}
		return EValorSurrenderBlock::None;
	}

	EValorSurrenderResult EvaluateVote(int32 YesVotes, int32 NoVotes, int32 EligibleVoters, bool bTimeExpired)
	{
		if (NoVotes > 0)
		{
			return EValorSurrenderResult::Failed;
		}
		if (EligibleVoters > 0 && YesVotes >= EligibleVoters)
		{
			return EValorSurrenderResult::Passed;
		}
		return bTimeExpired || EligibleVoters <= 0 ? EValorSurrenderResult::Failed : EValorSurrenderResult::None;
	}

	FString GetBlockMessage(EValorSurrenderBlock Block, int32 MinRound)
	{
		switch (Block)
		{
		case EValorSurrenderBlock::NotInMatch: return TEXT("YOU CAN ONLY SURRENDER DURING A MATCH");
		case EValorSurrenderBlock::TooEarly: return FString::Printf(TEXT("YOU CAN SURRENDER FROM ROUND %d"), MinRound);
		case EValorSurrenderBlock::AlreadyUsed: return TEXT("YOUR TEAM ALREADY VOTED THIS HALF");
		case EValorSurrenderBlock::InProgress: return TEXT("A SURRENDER VOTE IS ALREADY IN PROGRESS");
		default: return FString();
		}
	}

	bool IsChatCommand(const FString& Text)
	{
		const FString Trimmed = Text.TrimStartAndEnd();
		return Trimmed.Equals(TEXT("/ff"), ESearchCase::IgnoreCase) || Trimmed.Equals(TEXT("/surrender"), ESearchCase::IgnoreCase)
			|| Trimmed.Equals(TEXT("/concede"), ESearchCase::IgnoreCase);
	}
}

namespace ValorAfkRules
{
	bool ShouldCountIdle(EValorRoundPhase Phase, bool bAlive)
	{
		return bAlive && (Phase == EValorRoundPhase::BuyPhase || Phase == EValorRoundPhase::Combat || Phase == EValorRoundPhase::SpikePlanted);
	}

	float GetWarningStart(float KickSeconds, float WarningSeconds)
	{
		return KickSeconds - FMath::Min(WarningSeconds, KickSeconds * 0.5f);
	}

	EValorAfkState Evaluate(float IdleSeconds, float KickSeconds, float WarningSeconds)
	{
		if (KickSeconds <= 0.0f)
		{
			return EValorAfkState::Active;
		}
		if (IdleSeconds >= KickSeconds)
		{
			return EValorAfkState::Kick;
		}
		return IdleSeconds >= GetWarningStart(KickSeconds, WarningSeconds) ? EValorAfkState::Warning : EValorAfkState::Active;
	}

	FString GetKickReason()
	{
		return TEXT("YOU WERE KICKED FOR INACTIVITY (AFK)");
	}
}

namespace ValorLobbyRules
{
	EValorTeamSwitchBlock CanSwitchTeam(EValorRoundPhase Phase, int32 RoundNumber, EValorTeam CurrentTeam, int32 TargetTeamCount, int32 TeamSizeLimit)
	{
		if (Phase != EValorRoundPhase::WaitingToStart || RoundNumber > 0)
		{
			return EValorTeamSwitchBlock::NotInLobby;
		}
		if (CurrentTeam == EValorTeam::None)
		{
			return EValorTeamSwitchBlock::NoTeam;
		}
		return TargetTeamCount >= TeamSizeLimit ? EValorTeamSwitchBlock::TeamFull : EValorTeamSwitchBlock::None;
	}

	FString GetSwitchMessage(EValorTeamSwitchBlock Block, EValorTeam NewTeam)
	{
		const TCHAR* TeamName = NewTeam == EValorTeam::TeamA ? TEXT("TEAM A") : TEXT("TEAM B");
		switch (Block)
		{
		case EValorTeamSwitchBlock::None: return FString::Printf(TEXT("YOU JOINED %s"), TeamName);
		case EValorTeamSwitchBlock::NotInLobby: return TEXT("YOU CAN ONLY SWITCH TEAMS IN THE LOBBY");
		case EValorTeamSwitchBlock::NoTeam: return TEXT("YOU ARE NOT ON A TEAM");
		case EValorTeamSwitchBlock::TeamFull: return FString::Printf(TEXT("%s IS FULL"), TeamName);
		default: return FString();
		}
	}
}

namespace ValorSpikeRules
{
	float AdvancePlant(float Progress, float DeltaSeconds, bool bPlanting)
	{
		return bPlanting ? Progress + DeltaSeconds : 0.0f;
	}

	float GetDeployFraction(float PlantProgress, float PlantSeconds)
	{
		return PlantSeconds > 0.0f ? FMath::Clamp(PlantProgress / PlantSeconds, 0.0f, 1.0f) : 1.0f;
	}

	float SmoothPlantDisplay(float DisplayProgress, float ReplicatedProgress, float DeltaSeconds, float MaxLeadSeconds)
	{
		if (ReplicatedProgress <= 0.0f)
		{
			return 0.0f;
		}
		return FMath::Clamp(DisplayProgress + DeltaSeconds, ReplicatedProgress, ReplicatedProgress + MaxLeadSeconds);
	}

	float AdvanceDropFall(float HeightCm, float& InOutVelocity, float DeltaSeconds, float GravityCm)
	{
		if (HeightCm <= 0.0f)
		{
			InOutVelocity = 0.0f;
			return 0.0f;
		}
		InOutVelocity += GravityCm * DeltaSeconds;
		const float NewHeight = HeightCm - InOutVelocity * DeltaSeconds;
		if (NewHeight <= 0.0f)
		{
			InOutVelocity = 0.0f;
			return 0.0f;
		}
		return NewHeight;
	}

	float AdvanceDefuse(float Progress, float& InOutCheckpoint, float DeltaSeconds, bool bDefusing, float DefuseSeconds)
	{
		if (!bDefusing)
		{
			return InOutCheckpoint;
		}

		const float NewProgress = Progress + DeltaSeconds;
		if (NewProgress >= DefuseSeconds * 0.5f)
		{
			InOutCheckpoint = FMath::Max(InOutCheckpoint, DefuseSeconds * 0.5f);
		}
		return NewProgress;
	}
}

namespace ValorScoreRules
{
	float SumRecentDamage(const TArray<FDamageHit>& Hits, double KillTime, double WindowSeconds)
	{
		float Sum = 0.0f;
		for (const FDamageHit& Hit : Hits)
		{
			if (KillTime - Hit.Time <= WindowSeconds)
			{
				Sum += Hit.Damage;
			}
		}
		return Sum;
	}

	bool QualifiesForDamageAssist(float TotalDamage, float RecentDamage)
	{
		return TotalDamage >= AnyTimeAssistDamage || RecentDamage > RecentAssistDamage;
	}

	bool QualifiesForUtilityAssist(double EffectEndTime, double KillTime)
	{
		return EffectEndTime > 0.0 && KillTime <= EffectEndTime + UtilityAssistGraceSeconds;
	}

	bool QualifiesForHealAssist(double HealEndTime, double KillTime)
	{
		return HealEndTime > 0.0 && KillTime - HealEndTime <= HealAssistSeconds;
	}

	int32 ComputeKillScore(int32 EnemiesAliveBeforeKill)
	{
		return 150 - (20 * (5 - FMath::Clamp(EnemiesAliveBeforeKill, 1, 5)));
	}

	int32 ComputeMultiKillBonus(int32 KillNumberThisRound)
	{
		return KillNumberThisRound >= 2 ? MultiKillBonus : 0;
	}

	int32 ComputeAverageCombatScore(int32 TotalScore, int32 RoundsPlayed)
	{
		return RoundsPlayed > 0 ? FMath::RoundToInt(static_cast<float>(TotalScore) / static_cast<float>(RoundsPlayed)) : TotalScore;
	}
}
