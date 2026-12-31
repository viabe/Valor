#pragma once

#include "Blueprint/UserWidget.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Framework/Application/SlateApplication.h"

/** 위젯을 확인하는 도구들이 같이 쓰는 함수. */
namespace ValorWidgetTool
{
	// Slate 절대 좌표 한 점을 실제 마우스처럼 누른다(그 자리 맨 위 위젯이 받는다).
	inline bool ClickAbsolute(const FVector2D& Center)
	{
		if (!FSlateApplication::IsInitialized())
		{
			return false;
		}
		FSlateApplication& Slate = FSlateApplication::Get();
		const FModifierKeysState Modifiers;
		// 앱이 비활성(다른 창을 쓰는 중)이면 버튼이 마우스를 붙잡지 못해 클릭이 완성되지 않는다.
		// 진짜 클릭은 창을 먼저 활성화하므로 여기서도 같은 알림을 먼저 보낸다.
		if (!Slate.IsActive())
		{
			Slate.OnApplicationActivationChanged(true);
		}
		Slate.ProcessMouseMoveEvent(FPointerEvent(0, Center, Slate.GetLastCursorPos(), TSet<FKey>(), EKeys::Invalid, 0.0f, Modifiers));
		Slate.ProcessMouseButtonDownEvent(nullptr, FPointerEvent(0, Center, Center, TSet<FKey>({EKeys::LeftMouseButton}), EKeys::LeftMouseButton, 0.0f, Modifiers));
		Slate.ProcessMouseButtonUpEvent(FPointerEvent(0, Center, Center, TSet<FKey>(), EKeys::LeftMouseButton, 0.0f, Modifiers));
		return true;
	}

	// 위젯 가운데를 실제 마우스처럼 누른다(Slate 입력 경로: 가려졌거나 비활성이면 눌리지 않는다). 화면에 없으면 false.
	inline bool ClickWidget(const UUserWidget* Owner, const TCHAR* Name)
	{
		const UWidget* Widget = Owner ? Owner->GetWidgetFromName(FName(Name)) : nullptr;
		if (!Widget || Widget->GetCachedGeometry().GetLocalSize().IsNearlyZero())
		{
			return false;
		}
		return ClickAbsolute(FVector2D(Widget->GetCachedGeometry().GetAbsolutePositionAtCoordinates(FVector2D(0.5, 0.5))));
	}

	inline FString GetText(const UUserWidget* Owner, const TCHAR* Name)
	{
		const UTextBlock* Block = Owner ? Cast<UTextBlock>(Owner->GetWidgetFromName(FName(Name))) : nullptr;
		return Block ? Block->GetText().ToString() : FString(TEXT("(없음)"));
	}

	// 부모까지 모두 보이는가.
	inline bool IsShown(const UUserWidget* Owner, const TCHAR* Name)
	{
		const UWidget* Widget = Owner ? Owner->GetWidgetFromName(FName(Name)) : nullptr;
		if (!Widget || !Owner->IsVisible())
		{
			return false;
		}
		for (const UWidget* Current = Widget; Current; Current = Current->GetParent())
		{
			if (Current->GetVisibility() == ESlateVisibility::Collapsed || Current->GetVisibility() == ESlateVisibility::Hidden)
			{
				return false;
			}
		}
		return true;
	}
}
