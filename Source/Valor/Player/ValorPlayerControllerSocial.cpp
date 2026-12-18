#include "Player/ValorPlayerController.h"

#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"

// 음소거(7-6). 선언과 설명은 ValorPlayerController.h "음소거".

void AValorPlayerController::SetChatMuted(const FString& PlayerName, bool bMuted)
{
	if (bMuted)
	{
		MutedChatNames.Add(PlayerName);
	}
	else
	{
		MutedChatNames.Remove(PlayerName);
	}
}

void AValorPlayerController::SetPingMuted(const FString& PlayerName, bool bMuted)
{
	if (bMuted)
	{
		MutedPingNames.Add(PlayerName);
	}
	else
	{
		MutedPingNames.Remove(PlayerName);
	}
}

void AValorPlayerController::ClearMutes()
{
	MutedChatNames.Reset();
	MutedPingNames.Reset();
}

void AValorPlayerController::ValorMute(const FString& PlayerName)
{
	// 지금 있는 사람만(오타로 아무도 아닌 이름을 막지 않게). 대소문자는 무시하고 찾는다.
	const AGameStateBase* GameState = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	FString Found;
	if (GameState)
	{
		for (const APlayerState* Other : GameState->PlayerArray)
		{
			if (Other && Other != PlayerState && Other->GetPlayerName().Equals(PlayerName, ESearchCase::IgnoreCase))
			{
				Found = Other->GetPlayerName();
				break;
			}
		}
	}
	if (Found.IsEmpty())
	{
		ClientMessage(FString::Printf(TEXT("No other player named '%s'."), *PlayerName));
		return;
	}
	const bool bMute = !IsChatMuted(Found) || !IsPingMuted(Found);
	SetChatMuted(Found, bMute);
	SetPingMuted(Found, bMute);
	ClientMessage(FString::Printf(TEXT("%s %s (chat and pings)."), *Found, bMute ? TEXT("muted") : TEXT("unmuted")));
}

void AValorPlayerController::ValorUnmuteAll()
{
	ClearMutes();
	ClientMessage(TEXT("All players unmuted."));
}

void AValorPlayerController::ValorChatFilter(int32 Enable)
{
	if (Enable == 0 || Enable == 1)
	{
		::ValorChatFilter::SetEnabled(Enable == 1);
	}
	ClientChatNotice_Implementation(::ValorChatFilter::IsEnabled() ? TEXT("CHAT FILTER ON") : TEXT("CHAT FILTER OFF"));
}
