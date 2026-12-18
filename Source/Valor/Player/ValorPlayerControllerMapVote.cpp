// 맵 고르기(9-5, AValorPlayerController의 일부). 서버 판정은 AValorMatchGameMode::HandleMapVote.

#include "Player/ValorPlayerController.h"

#include "Engine/World.h"
#include "GameFramework/PlayerInput.h"
#include "ValorGameState.h"
#include "ValorMatchGameMode.h"

void AValorPlayerController::VoteMap(int32 Index)
{
	const AValorGameState* ValorGameState = GetWorld() ? GetWorld()->GetGameState<AValorGameState>() : nullptr;
	if (!ValorGameState || ValorGameState->GetRoundPhase() != EValorRoundPhase::MatchEnd || !ValorGameState->GetMapVoteOptions().IsValidIndex(Index))
	{
		return;
	}
	MyMapVote = Index;
	MyMapVoteOptions = ValorGameState->GetMapVoteOptions();
	ServerVoteMap(Index);
}

int32 AValorPlayerController::GetMyMapVote() const
{
	const AValorGameState* ValorGameState = GetWorld() ? GetWorld()->GetGameState<AValorGameState>() : nullptr;
	return ValorGameState && ValorGameState->GetMapVoteOptions() == MyMapVoteOptions ? MyMapVote : INDEX_NONE;
}

void AValorPlayerController::ValorVoteMap(int32 Number)
{
	VoteMap(Number - 1);
}

void AValorPlayerController::ServerVoteMap_Implementation(int32 Index)
{
	if (AValorMatchGameMode* MatchGameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AValorMatchGameMode>() : nullptr)
	{
		MatchGameMode->HandleMapVote(this, Index);
	}
}

bool AValorPlayerController::HandleMapVoteKey(const FInputKeyParams& Params)
{
	if (!IsLocalController() || Params.Event != IE_Pressed || bSettingsOpen || IsChatOpen())
	{
		return false;
	}
	const AValorGameState* ValorGameState = GetWorld() ? GetWorld()->GetGameState<AValorGameState>() : nullptr;
	if (!ValorGameState || ValorGameState->GetRoundPhase() != EValorRoundPhase::MatchEnd || ValorGameState->GetMapVoteOptions().IsEmpty())
	{
		return false;
	}
	static const FKey Keys[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::NumPadOne, EKeys::NumPadTwo, EKeys::NumPadThree };
	for (int32 KeyIndex = 0; KeyIndex < UE_ARRAY_COUNT(Keys); ++KeyIndex)
	{
		if (Params.Key == Keys[KeyIndex])
		{
			VoteMap(KeyIndex % 3);
			return true;
		}
	}
	return false;
}
