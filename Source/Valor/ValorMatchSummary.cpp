#include "ValorMatchSummary.h"

namespace ValorMatchSummary
{
	int32 PickMvp(const TArray<FValorMvpCandidate>& Candidates, EValorTeam Team)
	{
		int32 Best = INDEX_NONE;
		for (int32 Index = 0; Index < Candidates.Num(); ++Index)
		{
			const FValorMvpCandidate& Candidate = Candidates[Index];
			if (Candidate.CombatScore <= 0 || (Team != EValorTeam::None && Candidate.Team != Team))
			{
				continue;
			}
			if (Best == INDEX_NONE)
			{
				Best = Index;
				continue;
			}
			const FValorMvpCandidate& Current = Candidates[Best];
			const bool bBetter = Candidate.CombatScore != Current.CombatScore ? Candidate.CombatScore > Current.CombatScore
				: Candidate.Kills != Current.Kills ? Candidate.Kills > Current.Kills
				: Candidate.Deaths != Current.Deaths ? Candidate.Deaths < Current.Deaths
				: Candidate.Name.Compare(Current.Name, ESearchCase::IgnoreCase) < 0;
			if (bBetter)
			{
				Best = Index;
			}
		}
		return Best;
	}

	TCHAR GetReasonIcon(EValorRoundEndReason Reason)
	{
		switch (Reason)
		{
		case EValorRoundEndReason::Elimination: return TEXT('E');
		case EValorRoundEndReason::SpikeDefused: return TEXT('D');
		case EValorRoundEndReason::SpikeDetonated: return TEXT('S');
		case EValorRoundEndReason::TimeExpired: return TEXT('T');
		default: return TEXT('?');
		}
	}
}
