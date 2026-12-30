#include "UI/ValorMainMenuWidget.h"

#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Framework/Application/SlateApplication.h"
#include "Player/ValorPlayerController.h"
#include "Session/ValorSessionSubsystem.h"
#include "Widgets/SViewport.h"

namespace ValorMainMenuWidgetHelpers
{
	// 버튼이 키보드 초점을 가져가면 Esc·글자 키가 컨트롤러에 오지 않는다.
	// 이 위젯이 떠 있는 창으로 돌려준다(PIE는 창이 여럿이라 "게임 뷰포트"가 다른 창일 수 있다).
	void ReturnFocusToGame(const UUserWidget& Widget)
	{
		const ULocalPlayer* Player = Widget.GetOwningLocalPlayer();
		const TSharedPtr<SViewport> Viewport = Player && Player->ViewportClient ? Player->ViewportClient->GetGameViewportWidget() : nullptr;
		if (Viewport && FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().SetAllUserFocus(Viewport);
		}
	}
}

FString FValorMainMenuView::FormatConnecting(const FString& Address, bool bStartingLocalServer)
{
	return bStartingLocalServer
		? FString(TEXT("이 PC에 서버를 준비하고 있습니다. 준비되면 바로 들어갑니다."))
		: FString::Printf(TEXT("%s 에 접속하고 있습니다."), *Address);
}

FValorMainMenuView FValorMainMenuView::Build(const AValorPlayerController& Controller, const UValorSessionSubsystem* Session)
{
	FValorMainMenuView View;
	View.PlayerName = Controller.GetMenuNameText();
	View.bConnecting = Session && Session->IsConnecting();
	if (View.bConnecting)
	{
		View.Status = FormatConnecting(Session->GetConnectingAddress(), Session->IsLocalServerRunning());
		return View;
	}
	// 입력 오류(컨트롤러)가 먼저, 없으면 접속 실패·끊김 이유(세션).
	View.Status = Controller.GetMenuMessage().IsEmpty() && Session ? Session->GetLastError() : Controller.GetMenuMessage();
	View.bError = !View.Status.IsEmpty();
	return View;
}

void UValorMainMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	NormalStatusColor = StatusText ? StatusText->GetColorAndOpacity() : FSlateColor(FLinearColor::White);

	for (UButton* Locked : {RecordButton.Get(), AgentsButton.Get(), ArmoryButton.Get(), StoreButton.Get()})
	{
		if (Locked)
		{
			Locked->SetIsEnabled(false);
		}
	}
	if (PlayButton)
	{
		PlayButton->OnClicked.AddDynamic(this, &UValorMainMenuWidget::HandlePlay);
	}
	if (ServerButton)
	{
		ServerButton->OnClicked.AddDynamic(this, &UValorMainMenuWidget::HandleServer);
	}
	if (SettingsButton)
	{
		SettingsButton->OnClicked.AddDynamic(this, &UValorMainMenuWidget::HandleSettings);
	}
	if (QuitButton)
	{
		QuitButton->OnClicked.AddDynamic(this, &UValorMainMenuWidget::HandleQuit);
	}
	if (StatusButton)
	{
		StatusButton->OnClicked.AddDynamic(this, &UValorMainMenuWidget::HandleStatusButton);
	}
}

void UValorMainMenuWidget::Apply(const FValorMainMenuView& View)
{
	if (bApplied && Shown == View)
	{
		return;
	}
	const bool bConnectingChanged = !bApplied || Shown.bConnecting != View.bConnecting;
	Shown = View;
	bApplied = true;

	if (PlayerNameText)
	{
		PlayerNameText->SetText(FText::FromString(View.PlayerName));
	}
	if (PlayButton)
	{
		PlayButton->SetIsEnabled(!View.bConnecting);
	}
	if (StatusPanel)
	{
		// 안의 버튼은 눌려야 하므로 SelfHitTestInvisible.
		StatusPanel->SetVisibility(View.Status.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	}
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(View.Status));
		StatusText->SetColorAndOpacity(View.bError ? FSlateColor(ErrorColor) : NormalStatusColor);
	}
	if (StatusButtonText)
	{
		StatusButtonText->SetText(FText::FromString(View.bConnecting ? TEXT("취소") : TEXT("확인")));
	}
	if (bConnectingChanged)
	{
		OnConnectingChanged(View.bConnecting);
	}
}

AValorPlayerController* UValorMainMenuWidget::GetValorController() const
{
	return Cast<AValorPlayerController>(GetOwningPlayer());
}

void UValorMainMenuWidget::HandlePlay()
{
	ValorMainMenuWidgetHelpers::ReturnFocusToGame(*this);
	if (AValorPlayerController* Controller = GetValorController())
	{
		Controller->MenuPlay();
	}
}

void UValorMainMenuWidget::HandleServer()
{
	ValorMainMenuWidgetHelpers::ReturnFocusToGame(*this);
	if (AValorPlayerController* Controller = GetValorController())
	{
		Controller->SetMenuServerPageOpen(true);
	}
}

void UValorMainMenuWidget::HandleSettings()
{
	ValorMainMenuWidgetHelpers::ReturnFocusToGame(*this);
	if (AValorPlayerController* Controller = GetValorController())
	{
		Controller->SetSettingsOpen(true);
	}
}

void UValorMainMenuWidget::HandleQuit()
{
	if (AValorPlayerController* Controller = GetValorController())
	{
		Controller->MenuQuit();
	}
}

void UValorMainMenuWidget::HandleStatusButton()
{
	ValorMainMenuWidgetHelpers::ReturnFocusToGame(*this);
	AValorPlayerController* Controller = GetValorController();
	if (!Controller)
	{
		return;
	}
	if (Shown.bConnecting)
	{
		Controller->MenuCancelJoin();
	}
	else
	{
		Controller->DismissMenuMessage();
	}
}
