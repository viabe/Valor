// 위젯(UMG)을 화면에 올리고 값을 넘긴다(AValorHUD의 일부).
//
// 위젯 블루프린트가 없거나 Valor.HUD.UMG 0이면 예전 캔버스 화면이 그대로 나온다.
// 위젯은 캔버스보다 위에 그려진다: 겹치는 창이 열리면 ValorHUDViews::ApplyVisibility가 묶음을 숨긴다.

#include "UI/ValorHUD.h"

#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Player/ValorPlayerController.h"
#include "Player/ValorPlayerState.h"
#include "Session/ValorSessionSubsystem.h"
#include "UI/ValorHUDView.h"
#include "UI/ValorHUDWidget.h"
#include "UI/ValorMainMenuWidget.h"
#include "ValorGameState.h"

DEFINE_LOG_CATEGORY_STATIC(LogValorHUDWidget, Log, All);

namespace ValorHUDWidgetHost
{
	TAutoConsoleVariable<int32> CVarUseWidgets(
		TEXT("Valor.HUD.UMG"),
		1,
		TEXT("1이면 시작 화면과 인게임 HUD를 위젯 블루프린트로 그린다. 0이면 예전 캔버스 화면."),
		ECVF_Default);

	// 처음 한 번 불러와 화면에 올린다. 파일이 없으면 다시 찾지 않는다(매 프레임 디스크를 뒤지지 않게).
	template <typename WidgetType>
	WidgetType* Ensure(TObjectPtr<WidgetType>& Widget, bool& bTried, const TSoftClassPtr<WidgetType>& WidgetClass, APlayerController* Owner)
	{
		if (!Widget && !bTried && Owner && Owner->IsLocalController())
		{
			bTried = true;
			if (UClass* Class = WidgetClass.LoadSynchronous())
			{
				Widget = CreateWidget<WidgetType>(Owner, Class);
				if (Widget)
				{
					Widget->AddToPlayerScreen();
				}
			}
			else
			{
				UE_LOG(LogValorHUDWidget, Warning, TEXT("위젯 블루프린트가 없어 캔버스 화면을 씁니다: %s"), *WidgetClass.ToString());
			}
		}
		return Widget;
	}

	void SetShown(UUserWidget* Widget, ESlateVisibility Visibility)
	{
		if (Widget && Widget->GetVisibility() != Visibility)
		{
			Widget->SetVisibility(Visibility);
		}
	}
}

bool AValorHUD::UpdateHUDWidget()
{
	using namespace ValorHUDWidgetHost;
	// PIE 시작 화면은 맵을 바꾸지 않고 게임으로 넘어가므로 여기서 걷는다.
	SetShown(MainMenuWidget, ESlateVisibility::Collapsed);

	const AValorPlayerController* Controller = Cast<AValorPlayerController>(PlayerOwner);
	if (CVarUseWidgets.GetValueOnGameThread() == 0 || !Controller || !Ensure(HUDWidget, bHUDWidgetTried, HUDWidgetClass, PlayerOwner))
	{
		SetShown(HUDWidget, ESlateVisibility::Collapsed);
		return false;
	}

	// 전부 HitTestInvisible: 마우스는 아래 캔버스 창(상점 등)의 클릭 영역으로 간다.
	SetShown(HUDWidget, ESlateVisibility::HitTestInvisible);
	HUDWidget->Apply(ValorHUDViews::Build(*Controller, ShouldShowScoreboard(), bAbilityMapVisible));

	const AValorPlayerState* PlayerState = Controller->GetPlayerState<AValorPlayerState>();
	if (const AValorGameState* GameState = GetWorld()->GetGameState<AValorGameState>())
	{
		HUDWidget->UpdateKillFeed(*GameState, PlayerState ? PlayerState->GetTeam() : EValorTeam::None, PlayerState ? PlayerState->GetPlayerName() : FString());
	}
	return true;
}

bool AValorHUD::UpdateStartScreen()
{
	using namespace ValorHUDWidgetHost;
	const AValorPlayerController* Controller = Cast<AValorPlayerController>(PlayerOwner);
	if (CVarUseWidgets.GetValueOnGameThread() == 0 || !Controller || !Ensure(MainMenuWidget, bMainMenuWidgetTried, MainMenuWidgetClass, PlayerOwner))
	{
		SetShown(MainMenuWidget, ESlateVisibility::Collapsed);
		return false;
	}

	// 서버 화면과 설정 창은 캔버스라 위젯 아래에 깔린다. 열려 있는 동안 숨긴다.
	const bool bServerPage = Controller->IsMenuServerPageOpen();
	SetShown(MainMenuWidget, bServerPage || Controller->IsSettingsOpen() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	MainMenuWidget->Apply(FValorMainMenuView::Build(*Controller, UValorSessionSubsystem::Get(this)));
	return !bServerPage;
}

void AValorHUD::ShowHUD()
{
	Super::ShowHUD();
	if (!bShowHUD)
	{
		// 숨긴 동안에는 DrawHUD가 불리지 않는다. 다시 켜면 다음 프레임에 갱신이 되돌린다.
		ValorHUDWidgetHost::SetShown(HUDWidget, ESlateVisibility::Collapsed);
		ValorHUDWidgetHost::SetShown(MainMenuWidget, ESlateVisibility::Collapsed);
	}
}

void AValorHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (UUserWidget* Widget : {static_cast<UUserWidget*>(HUDWidget), static_cast<UUserWidget*>(MainMenuWidget)})
	{
		if (Widget)
		{
			Widget->RemoveFromParent();
		}
	}
	Super::EndPlay(EndPlayReason);
}
