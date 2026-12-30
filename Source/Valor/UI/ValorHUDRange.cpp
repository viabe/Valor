// 사격장 화면(8-6, AValorHUD의 일부): 왼쪽 가운데에 내 명중 기록. 기록은 컨트롤러가 서버 명중 확인으로 센다(로컬).

#include "UI/ValorHUD.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Player/ValorPlayerController.h"
#include "ValorGameState.h"

void AValorHUD::DrawRangeStats(float UIScale)
{
	const AValorPlayerController* ValorController = Cast<AValorPlayerController>(PlayerOwner);
	const AValorGameState* ValorGameState = GetWorld() ? GetWorld()->GetGameState<AValorGameState>() : nullptr;
	if (!ValorController || !ValorGameState || !ValorGameState->IsPracticeRange() || !GEngine || !Canvas)
	{
		return;
	}

	const FValorRangeStats& Stats = ValorController->GetRangeStats();
	UFont* SmallFont = GEngine->GetSmallFont();
	const float X = 24.0f * UIScale;
	const float Width = 250.0f * UIScale;
	const float LineHeight = 20.0f * UIScale;
	// 미니맵이 있으면 그 아래.
	float Y = FMath::Max(Canvas->ClipY * 0.27f, MinimapBottom + (16.0f * UIScale));
	DrawRect2D(FLinearColor::Black, X - (8.0f * UIScale), Y - (6.0f * UIScale), Width, (LineHeight * 4.0f) + (12.0f * UIScale), 0.45f);
	DrawShadowedText(TEXT("PRACTICE RANGE"), FLinearColor(0.95f, 0.9f, 0.6f, 1.0f), X, Y, SmallFont, UIScale, 0.0f);
	Y += LineHeight;
	DrawShadowedText(Stats.FormatSummary(), FLinearColor::White, X, Y, SmallFont, UIScale, 0.0f);
	Y += LineHeight;
	DrawShadowedText(Stats.FormatLast(), FLinearColor::White, X, Y, SmallFont, UIScale, 0.0f);
	Y += LineHeight;
	DrawShadowedText(TEXT("RESET: ValorRangeReset"), FLinearColor(0.6f, 0.6f, 0.6f, 1.0f), X, Y, SmallFont, UIScale * 0.85f, 0.0f);
}
