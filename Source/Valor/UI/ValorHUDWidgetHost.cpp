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
#include "UI/ValorMenuViews.h"
#include "UI/ValorMenuWidgets.h"
#include "UI/ValorSettingsMenuView.h"
#include "UI/ValorSettingsWidgets.h"
#include "Blueprint/SlateBlueprintLibrary.h"
#include "Components/Button.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/HUDHitBox.h"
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
	// 겹치는 순서: HUD·시작 화면(0) < 점수판·상점·요원 선택(10) < 설정 창(20).
	constexpr int32 WindowZOrder = 10;
	constexpr int32 SettingsZOrder = 20;

	template <typename WidgetType>
	WidgetType* Ensure(TObjectPtr<WidgetType>& Widget, bool& bTried, const TSoftClassPtr<WidgetType>& WidgetClass, APlayerController* Owner, int32 ZOrder = 0)
	{
		if (!Widget && !bTried && Owner && Owner->IsLocalController())
		{
			bTried = true;
			if (UClass* Class = WidgetClass.LoadSynchronous())
			{
				Widget = CreateWidget<WidgetType>(Owner, Class);
				if (Widget)
				{
					Widget->AddToPlayerScreen(ZOrder);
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

bool AValorHUD::UpdateShopWidget(bool bAllowed)
{
	using namespace ValorHUDWidgetHost;
	const AValorPlayerController* Controller = Cast<AValorPlayerController>(PlayerOwner);
	FValorShopView View;
	const bool bOpen = bAllowed && Controller && ValorMenuViews::BuildShop(*Controller, View);
	if (!bOpen || CVarUseWidgets.GetValueOnGameThread() == 0 || !Ensure(ShopWidget, bShopWidgetTried, ShopWidgetClass, PlayerOwner, WindowZOrder))
	{
		SetShown(ShopWidget, ESlateVisibility::Collapsed);
		return false;
	}
	// 바탕은 클릭을 받지 않고(빈 곳 클릭은 게임으로), 버튼만 받는다.
	SetShown(ShopWidget, ESlateVisibility::SelfHitTestInvisible);
	ShopWidget->Apply(View);
	return true;
}

bool AValorHUD::UpdateScoreboardWidget(bool bShown)
{
	using namespace ValorHUDWidgetHost;
	const AValorPlayerController* Controller = Cast<AValorPlayerController>(PlayerOwner);
	FValorScoreboardView View;
	const bool bOpen = bShown && Controller && ValorMenuViews::BuildScoreboard(*Controller, View);
	if (!bOpen || CVarUseWidgets.GetValueOnGameThread() == 0 || !Ensure(ScoreboardWidget, bScoreboardWidgetTried, ScoreboardWidgetClass, PlayerOwner, WindowZOrder))
	{
		SetShown(ScoreboardWidget, ESlateVisibility::Collapsed);
		return false;
	}
	SetShown(ScoreboardWidget, ESlateVisibility::HitTestInvisible);
	ScoreboardWidget->Apply(View);
	return true;
}

bool AValorHUD::UpdateAgentSelectWidget(bool bAllowed)
{
	using namespace ValorHUDWidgetHost;
	const AValorPlayerController* Controller = Cast<AValorPlayerController>(PlayerOwner);
	FValorAgentSelectView View;
	const bool bOpen = bAllowed && Controller && ValorMenuViews::BuildAgentSelect(*Controller, View);
	if (!bOpen || CVarUseWidgets.GetValueOnGameThread() == 0 || !Ensure(AgentSelectWidget, bAgentSelectWidgetTried, AgentSelectWidgetClass, PlayerOwner, WindowZOrder))
	{
		SetShown(AgentSelectWidget, ESlateVisibility::Collapsed);
		return false;
	}
	SetShown(AgentSelectWidget, ESlateVisibility::SelfHitTestInvisible);
	AgentSelectWidget->Apply(View);
	return true;
}

bool AValorHUD::UpdateSettingsWidget()
{
	using namespace ValorHUDWidgetHost;
	const AValorPlayerController* Controller = Cast<AValorPlayerController>(PlayerOwner);
	if (!Controller || !Controller->IsSettingsOpen() || CVarUseWidgets.GetValueOnGameThread() == 0
		|| !Ensure(SettingsWidget, bSettingsWidgetTried, SettingsWidgetClass, PlayerOwner, SettingsZOrder))
	{
		SetShown(SettingsWidget, ESlateVisibility::Collapsed);
		return false;
	}
	SetShown(SettingsWidget, ESlateVisibility::SelfHitTestInvisible);
	SettingsWidget->Apply(ValorSettingsMenu::BuildView(*Controller));
	return true;
}

void AValorHUD::HideMenuWidgets()
{
	for (UUserWidget* Widget : {static_cast<UUserWidget*>(ShopWidget), static_cast<UUserWidget*>(ScoreboardWidget), static_cast<UUserWidget*>(AgentSelectWidget),
			 static_cast<UUserWidget*>(SettingsWidget)})
	{
		ValorHUDWidgetHost::SetShown(Widget, ESlateVisibility::Collapsed);
	}
}

bool AValorHUD::FindClickableAction(const FString& Action, FVector2D& OutViewportPixel, FVector2D* OutAbsolute) const
{
	// 위젯 창: 보이는 창에서 그 이름의 버튼(누를 수 있는 것만).
	UButton* Button = nullptr;
	if (SettingsWidget && SettingsWidget->IsVisible())
	{
		UValorMenuButtonWidget* Found = SettingsWidget->FindButton(Action);
		Button = Found ? Found->GetButton() : nullptr;
	}
	else
	{
		if (!Button && ShopWidget && ShopWidget->IsVisible())
		{
			UValorShopItemWidget* Item = ShopWidget->FindItem(Action);
			Button = Item ? Item->GetButton() : nullptr;
		}
		if (!Button && AgentSelectWidget && AgentSelectWidget->IsVisible())
		{
			if (UValorAgentCardWidget* Card = AgentSelectWidget->FindCard(Action))
			{
				Button = Card->GetButton();
			}
			else if (UValorMenuButtonWidget* LockIn = AgentSelectWidget->GetLockInButton(); LockIn && LockIn->GetAction() == Action)
			{
				Button = LockIn->GetButton();
			}
		}
	}
	if (Button)
	{
		if (!Button->GetIsEnabled() || !Button->IsVisible())
		{
			return false;
		}
		// 버튼 가운데(위젯 좌표) → 뷰포트 픽셀.
		const FGeometry& Geometry = Button->GetCachedGeometry();
		FVector2D PixelPosition;
		FVector2D ViewportPosition;
		USlateBlueprintLibrary::LocalToViewport(const_cast<AValorHUD*>(this), Geometry, Geometry.GetLocalSize() * 0.5, PixelPosition, ViewportPosition);
		OutViewportPixel = PixelPosition;
		if (OutAbsolute)
		{
			*OutAbsolute = FVector2D(Geometry.GetAbsolutePositionAtCoordinates(FVector2D(0.5, 0.5)));
		}
		return Geometry.GetLocalSize().X > 0.0;
	}

	// 캔버스 창: 클릭 영역 가운데(영역 좌표를 꺼낼 수 없어 화면을 훑는다).
	const FHUDHitBox* Box = GetHitBoxWithName(FName(*Action));
	const ULocalPlayer* LocalPlayer = PlayerOwner ? PlayerOwner->GetLocalPlayer() : nullptr;
	if (!Box || !LocalPlayer || !LocalPlayer->ViewportClient)
	{
		return false;
	}
	FVector2D ViewportSize;
	LocalPlayer->ViewportClient->GetViewportSize(ViewportSize);
	FVector2D Sum = FVector2D::ZeroVector;
	int32 Count = 0;
	for (int32 Y = 0; Y < ViewportSize.Y; Y += 4)
	{
		for (int32 X = 0; X < ViewportSize.X; X += 4)
		{
			if (Box->Contains(FVector2D(X, Y)))
			{
				Sum += FVector2D(X, Y);
				++Count;
			}
		}
	}
	if (Count == 0)
	{
		return false;
	}
	OutViewportPixel = Sum / Count;
	return true;
}

void AValorHUD::ShowHUD()
{
	Super::ShowHUD();
	if (!bShowHUD)
	{
		// 숨긴 동안에는 DrawHUD가 불리지 않는다. 다시 켜면 다음 프레임에 갱신이 되돌린다.
		ValorHUDWidgetHost::SetShown(HUDWidget, ESlateVisibility::Collapsed);
		ValorHUDWidgetHost::SetShown(MainMenuWidget, ESlateVisibility::Collapsed);
		HideMenuWidgets();
	}
}

void AValorHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (UUserWidget* Widget : {static_cast<UUserWidget*>(HUDWidget), static_cast<UUserWidget*>(MainMenuWidget), static_cast<UUserWidget*>(ShopWidget),
			 static_cast<UUserWidget*>(ScoreboardWidget), static_cast<UUserWidget*>(AgentSelectWidget), static_cast<UUserWidget*>(SettingsWidget)})
	{
		if (Widget)
		{
			Widget->RemoveFromParent();
		}
	}
	Super::EndPlay(EndPlayReason);
}
