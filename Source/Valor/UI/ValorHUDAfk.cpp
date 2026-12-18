// 잠수 경고(8-2, AValorHUD의 일부). 서버가 경고를 보내면(AValorPlayerController::ClientAfkWarning) 내보낼 때까지 남은 초를 보인다.

#include "UI/ValorHUD.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "GameFramework/GameStateBase.h"
#include "Player/ValorPlayerController.h"

void AValorHUD::DrawAfkWarning(float CenterX, float CenterY, float UIScale)
{
	const AValorPlayerController* ValorController = Cast<AValorPlayerController>(PlayerOwner);
	const AGameStateBase* BaseGameState = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	if (!ValorController || !BaseGameState || !GEngine || ValorController->GetAfkKickServerTime() < 0.0f)
	{
		return;
	}

	const float Remaining = FMath::Max(ValorController->GetAfkKickServerTime() - static_cast<float>(BaseGameState->GetServerWorldTimeSeconds()), 0.0f);
	const float Y = CenterY * 0.42f;
	const float BoxWidth = 620.0f * UIScale;
	const float BoxHeight = 56.0f * UIScale;
	DrawRect2D(FLinearColor(0.35f, 0.02f, 0.02f, 1.0f), CenterX - (BoxWidth * 0.5f), Y - (8.0f * UIScale), BoxWidth, BoxHeight, 0.8f);
	DrawShadowedText(FString::Printf(TEXT("INACTIVE  -  YOU WILL BE KICKED IN %d S"), FMath::CeilToInt(Remaining)), FLinearColor(1.0f, 0.45f, 0.4f, 1.0f), CenterX, Y,
		GEngine->GetMediumFont(), UIScale, 0.5f);
	DrawShadowedText(TEXT("MOVE OR PRESS ANY KEY TO STAY"), FLinearColor::White, CenterX, Y + (24.0f * UIScale), GEngine->GetSmallFont(), UIScale, 0.5f);
}
