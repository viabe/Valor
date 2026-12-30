// 항복 투표 창(7-3, AValorHUD의 일부). 투표 상태는 서버가 우리 팀에게만 보낸다(AValorPlayerController::ClientSurrenderVote).

#include "UI/ValorHUD.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "GameFramework/GameStateBase.h"
#include "Player/ValorPlayerController.h"

namespace ValorSurrenderHUD
{
	// 끝난 투표의 결과, 시작할 수 없는 이유를 보여 주는 시간(초).
	constexpr double ResultSeconds = 4.0;
	constexpr double NoticeSeconds = 3.0;
}

void AValorHUD::DrawSurrenderVote(float UIScale)
{
	const AValorPlayerController* ValorController = Cast<AValorPlayerController>(PlayerOwner);
	const UWorld* World = GetWorld();
	if (!ValorController || !World || !GEngine)
	{
		return;
	}

	const double Now = World->GetRealTimeSeconds();
	const FValorSurrenderVoteView& View = ValorController->GetSurrenderVoteView();
	const bool bShowResult = !View.bActive && View.Result != EValorSurrenderResult::None
		&& Now - ValorController->GetSurrenderVoteReceivedTime() <= ValorSurrenderHUD::ResultSeconds;
	const bool bShowNotice = !ValorController->GetSurrenderNotice().IsEmpty() && Now - ValorController->GetSurrenderNoticeTime() <= ValorSurrenderHUD::NoticeSeconds;
	if (!View.bActive && !bShowResult && !bShowNotice)
	{
		return;
	}

	const float X = 24.0f * UIScale;
	// 미니맵이 있으면 그 아래.
	float Y = FMath::Max(Canvas->ClipY * 0.36f, MinimapBottom + (16.0f * UIScale));
	const float BoxWidth = 360.0f * UIScale;
	const float LineHeight = 24.0f * UIScale;
	UFont* Font = GEngine->GetSmallFont();
	const FLinearColor TitleColor(1.0f, 0.85f, 0.45f, 1.0f);

	if (View.bActive)
	{
		const AGameStateBase* BaseGameState = World->GetGameState();
		const float Remaining = BaseGameState ? FMath::Max(View.EndServerTime - static_cast<float>(BaseGameState->GetServerWorldTimeSeconds()), 0.0f) : 0.0f;
		DrawRect2D(FLinearColor(0.05f, 0.05f, 0.07f, 1.0f), X - (8.0f * UIScale), Y - (6.0f * UIScale), BoxWidth, (LineHeight * 3.0f) + (12.0f * UIScale), 0.75f);
		DrawShadowedText(FString::Printf(TEXT("SURRENDER VOTE  -  %s"), *View.CallerName), TitleColor, X, Y, Font, UIScale * 1.1f, 0.0f);
		Y += LineHeight;
		DrawShadowedText(FString::Printf(TEXT("YES %d / %d   |   %d S"), View.YesVotes, View.RequiredVotes, FMath::CeilToInt(Remaining)), FLinearColor::White, X, Y, Font, UIScale, 0.0f);
		Y += LineHeight;
		const FString Prompt = View.MyVote == 0 ? TEXT("F5  YES     F6  NO") : View.MyVote > 0 ? TEXT("YOU VOTED YES") : TEXT("YOU VOTED NO");
		DrawShadowedText(Prompt, View.MyVote == 0 ? FLinearColor(0.75f, 0.95f, 1.0f, 1.0f) : FLinearColor(0.7f, 0.7f, 0.7f, 1.0f), X, Y, Font, UIScale, 0.0f);
		Y += LineHeight * 1.5f;
	}
	else if (bShowResult)
	{
		const bool bPassed = View.Result == EValorSurrenderResult::Passed;
		DrawShadowedText(bPassed ? TEXT("SURRENDER VOTE PASSED") : TEXT("SURRENDER VOTE FAILED"), bPassed ? FLinearColor(1.0f, 0.45f, 0.4f, 1.0f) : TitleColor, X, Y, Font, UIScale * 1.1f, 0.0f);
		Y += LineHeight * 1.5f;
	}

	if (bShowNotice)
	{
		DrawShadowedText(ValorController->GetSurrenderNotice(), FLinearColor(1.0f, 0.7f, 0.55f, 1.0f), X, Y, Font, UIScale, 0.0f);
	}
}
