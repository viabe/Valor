#include "Session/ValorLanTypes.h"

namespace ValorLanRules
{
	FString SanitizeServerName(const FString& Raw)
	{
		FString Result;
		for (const TCHAR Char : Raw.ToUpper())
		{
			if (Result.Len() >= MaxNameLength)
			{
				break;
			}
			if ((Char >= TEXT('A') && Char <= TEXT('Z')) || (Char >= TEXT('0') && Char <= TEXT('9')) || Char == TEXT(' ') || Char == TEXT('_') || Char == TEXT('-'))
			{
				Result.AppendChar(Char);
			}
		}
		Result.TrimStartAndEndInline();
		return Result.IsEmpty() ? FString(TEXT("VALOR SERVER")) : Result;
	}

	FString BuildStatus(bool bUsesRounds, EValorRoundPhase Phase, int32 RoundNumber, int32 ScoreA, int32 ScoreB)
	{
		if (!bUsesRounds)
		{
			return TEXT("DEATHMATCH");
		}
		if (Phase == EValorRoundPhase::WaitingToStart && RoundNumber <= 0)
		{
			return TEXT("LOBBY");
		}
		if (Phase == EValorRoundPhase::AgentSelect)
		{
			return TEXT("AGENT SELECT");
		}
		if (Phase == EValorRoundPhase::MatchEnd)
		{
			return FString::Printf(TEXT("MATCH END  %d:%d"), ScoreA, ScoreB);
		}
		return FString::Printf(TEXT("ROUND %d  %d:%d"), FMath::Max(RoundNumber, 1), ScoreA, ScoreB);
	}

	FString FormatRow(const FValorLanServer& Server)
	{
		return FString::Printf(TEXT("%s   %d/%d   %s   %d MS"), *Server.Name, Server.Players, Server.MaxPlayers, *Server.Status, Server.PingMs);
	}
}
