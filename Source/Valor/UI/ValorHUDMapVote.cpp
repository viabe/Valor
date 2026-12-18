// 맵 고르기(9-5, AValorHUD의 일부). 경기 끝 결과 화면 아래에 다음 맵 투표 칸.

#include "UI/ValorHUD.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Player/ValorPlayerController.h"
#include "ValorGameState.h"

void AValorHUD::DrawMapVote(float CenterX, float UIScale)
{
	const AValorPlayerController* ValorController = Cast<AValorPlayerController>(PlayerOwner);
	const AValorGameState* ValorGameState = GetWorld() ? GetWorld()->GetGameState<AValorGameState>() : nullptr;
	if (!ValorController || !ValorGameState || !Canvas || !GEngine || ValorGameState->GetRoundPhase() != EValorRoundPhase::MatchEnd)
	{
		return;
	}
	const TArray<FString>& Options = ValorGameState->GetMapVoteOptions();
	const TArray<int32>& Counts = ValorGameState->GetMapVoteCounts();
	if (Options.IsEmpty())
	{
		return;
	}

	const int32 Mine = ValorController->GetMyMapVote();
	const float BoxWidth = 220.0f * UIScale;
	const float BoxHeight = 64.0f * UIScale;
	const float Gap = 14.0f * UIScale;
	const float TotalWidth = (BoxWidth * Options.Num()) + (Gap * (Options.Num() - 1));
	const float Top = Canvas->ClipY * 0.80f;
	DrawShadowedText(TEXT("VOTE FOR THE NEXT MAP  (1 / 2 / 3)"), FLinearColor::White, CenterX, Top - (30.0f * UIScale), GEngine->GetMediumFont(), UIScale, 0.5f);
	for (int32 Index = 0; Index < Options.Num(); ++Index)
	{
		const float Left = CenterX - (TotalWidth * 0.5f) + (Index * (BoxWidth + Gap));
		const bool bMine = Index == Mine;
		DrawRect2D(bMine ? FLinearColor(0.1f, 0.45f, 0.4f, 1.0f) : FLinearColor(0.06f, 0.08f, 0.1f, 1.0f), Left, Top, BoxWidth, BoxHeight, 0.85f);
		DrawShadowedText(FString::Printf(TEXT("%d  %s"), Index + 1, *Options[Index]), FLinearColor::White, Left + (BoxWidth * 0.5f), Top + (8.0f * UIScale),
			GEngine->GetMediumFont(), UIScale, 0.5f);
		const int32 Votes = Counts.IsValidIndex(Index) ? Counts[Index] : 0;
		DrawShadowedText(FString::Printf(TEXT("%d VOTE%s%s"), Votes, Votes == 1 ? TEXT("") : TEXT("S"), bMine ? TEXT("  (YOU)") : TEXT("")),
			FLinearColor(0.8f, 0.85f, 0.9f, 1.0f), Left + (BoxWidth * 0.5f), Top + (36.0f * UIScale), GEngine->GetSmallFont(), UIScale, 0.5f);
	}
}
