#include "UI/ValorSettingsWidgets.h"

#include "Components/HorizontalBoxSlot.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "Player/ValorPlayerController.h"
#include "Rendering/DrawElements.h"
#include "Settings/ValorUserSettings.h"
#include "Styling/CoreStyle.h"
#include "UI/ValorCrosshairShapes.h"
#include "UI/ValorMenuWidgets.h"

using namespace ValorMenuWidgetUtils;

namespace ValorSettingsWidgetHelpers
{
	void SetGroupShown(UWidget* Widget, bool bShown)
	{
		if (Widget)
		{
			const ESlateVisibility Visibility = bShown ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed;
			if (Widget->GetVisibility() != Visibility)
			{
				Widget->SetVisibility(Visibility);
			}
		}
	}

	// 가로 칸에 C++이 넣은 위젯 사이에 틈을 주고, bFill이면 남는 너비를 똑같이 나눈다(켬/끔, 키 두 칸).
	void Arrange(UWidget* Child, bool bFirst, float Gap, bool bFill)
	{
		if (UHorizontalBoxSlot* BoxSlot = Child ? Cast<UHorizontalBoxSlot>(Child->Slot) : nullptr)
		{
			const FMargin Padding(bFirst ? 0.0f : Gap, 0.0f, 0.0f, 0.0f);
			if (BoxSlot->GetPadding() != Padding)
			{
				BoxSlot->SetPadding(Padding);
			}
			const ESlateSizeRule::Type Rule = bFill ? ESlateSizeRule::Fill : ESlateSizeRule::Automatic;
			if (BoxSlot->GetSize().SizeRule != Rule)
			{
				BoxSlot->SetSize(FSlateChildSize(Rule));
			}
			BoxSlot->SetVerticalAlignment(VAlign_Center);
		}
	}

	void ApplyButtons(UUserWidget& Owner, UPanelWidget* Box, TArray<TObjectPtr<UValorMenuButtonWidget>>& Pool, const TArray<FValorSettingsButtonView>& Views,
		TSubclassOf<UValorMenuButtonWidget> Class, float Gap = 8.0f, bool bFill = false)
	{
		SyncChildren(Owner, Box, Pool, Views.Num(), Class);
		for (int32 Index = 0; Index < Pool.Num(); ++Index)
		{
			Pool[Index]->Apply(Views[Index]);
			Arrange(Pool[Index], Index == 0, Gap, bFill);
		}
	}

	UValorMenuButtonWidget* FindIn(const TArray<TObjectPtr<UValorMenuButtonWidget>>& Pool, const FString& Action)
	{
		for (UValorMenuButtonWidget* Button : Pool)
		{
			if (Button && Button->GetAction() == Action)
			{
				return Button;
			}
		}
		return nullptr;
	}
}

using namespace ValorSettingsWidgetHelpers;

// === 항목 한 줄 ===

void UValorSettingsRowWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (ValueSlider)
	{
		ValueSlider->OnValueChanged.AddDynamic(this, &UValorSettingsRowWidget::HandleSliderChanged);
		ValueSlider->OnMouseCaptureEnd.AddDynamic(this, &UValorSettingsRowWidget::HandleSliderReleased);
	}
}

void UValorSettingsRowWidget::Apply(const FValorSettingsRowView& View)
{
	// 끄는 중인 막대는 위치를 덮어쓰지 않는다(값은 손을 따라가고, 단위에 맞춘 값은 글자로 보인다).
	const bool bDragging = ValueSlider && ValueSlider->HasMouseCapture();
	if (bApplied && Shown == View)
	{
		return;
	}
	Shown = View;
	bApplied = true;

	const bool bHeader = View.Type == EValorSettingsRowType::Header;
	SetGroupShown(HeaderGroup, bHeader);
	SetGroupShown(ItemGroup, !bHeader);
	SetText(HeaderText, View.Label);
	SetText(LabelText, View.Label);

	const bool bFloat = View.Type == EValorSettingsRowType::Float;
	SetGroupShown(FloatGroup, bFloat);
	if (bFloat && View.Buttons.Num() >= 2)
	{
		if (FloatMinusButton)
		{
			FloatMinusButton->Apply(View.Buttons[0]);
		}
		if (FloatPlusButton)
		{
			FloatPlusButton->Apply(View.Buttons[1]);
		}
		SetText(FloatValueText, View.Value);
		if (ValueSlider && !bDragging && ValueSlider->GetValue() != View.Fraction)
		{
			ValueSlider->SetValue(View.Fraction);
		}
	}

	const bool bChoice = View.Type == EValorSettingsRowType::Choice;
	SetGroupShown(ChoiceGroup, bChoice);
	if (bChoice && View.Buttons.Num() >= 2)
	{
		if (ChoiceMinusButton)
		{
			ChoiceMinusButton->Apply(View.Buttons[0]);
		}
		if (ChoicePlusButton)
		{
			ChoicePlusButton->Apply(View.Buttons[1]);
		}
		SetText(ChoiceValueText, View.Value);
	}

	const bool bColor = View.Type == EValorSettingsRowType::Color;
	const bool bButtons = View.Type == EValorSettingsRowType::Bool || View.Type == EValorSettingsRowType::Key || bColor;
	SetGroupShown(ButtonsBox, bButtons);
	SetTextOrCollapse(ColorValueText, bColor ? View.Value : FString());
	if (bButtonsAreSwatches != bColor)
	{
		// 견본과 글자 버튼은 다른 위젯이라 종류가 바뀌면 다시 만든다.
		SyncChildren(*this, ButtonsBox, Buttons, 0, ButtonClass);
		bButtonsAreSwatches = bColor;
	}
	const TArray<FValorSettingsButtonView> NoButtons;
	ApplyButtons(*this, ButtonsBox, Buttons, bButtons ? View.Buttons : NoButtons, bColor && SwatchClass ? SwatchClass : ButtonClass, bColor ? 4.0f : 6.0f, !bColor);
}

UValorMenuButtonWidget* UValorSettingsRowWidget::FindButton(const FString& Action) const
{
	for (UValorMenuButtonWidget* Button : {FloatMinusButton.Get(), FloatPlusButton.Get(), ChoiceMinusButton.Get(), ChoicePlusButton.Get()})
	{
		if (Button && Button->GetAction() == Action && Button->IsVisible())
		{
			return Button;
		}
	}
	return FindIn(Buttons, Action);
}

void UValorSettingsRowWidget::HandleSliderChanged(float Value)
{
	ValorSettingsMenu::SetFloatFraction(Shown.Id, Value);
}

void UValorSettingsRowWidget::HandleSliderReleased()
{
	ValorSettingsMenu::SaveSettings();
}

// === 열 ===

void UValorSettingsColumnWidget::Apply(const TArray<FValorSettingsRowView>& InRows)
{
	SyncChildren(*this, RowsBox, Rows, InRows.Num(), RowClass);
	for (int32 Index = 0; Index < Rows.Num(); ++Index)
	{
		Rows[Index]->Apply(InRows[Index]);
	}
}

UValorSettingsRowWidget* UValorSettingsColumnWidget::FindRow(FName Id) const
{
	for (UValorSettingsRowWidget* Row : Rows)
	{
		if (Row && Row->GetShownView().Id == Id && Row->GetShownView().Type != EValorSettingsRowType::Header)
		{
			return Row;
		}
	}
	return nullptr;
}

UValorMenuButtonWidget* UValorSettingsColumnWidget::FindButton(const FString& Action) const
{
	for (UValorSettingsRowWidget* Row : Rows)
	{
		if (UValorMenuButtonWidget* Button = Row ? Row->FindButton(Action) : nullptr)
		{
			return Button;
		}
	}
	return nullptr;
}

// === 플레이어 줄 ===

void UValorSettingsPlayerRowWidget::Apply(const FValorSettingsPlayerRowView& View)
{
	if (bApplied && Shown == View)
	{
		return;
	}
	Shown = View;
	bApplied = true;
	SetText(NameText, View.Name);
	if (NameText)
	{
		NameText->SetColorAndOpacity(View.bEnemy ? EnemyNameColor : AllyNameColor);
	}
	SetText(TeamText, View.Team);
	if (ChatButton)
	{
		ChatButton->Apply(View.Chat);
	}
	if (PingButton)
	{
		PingButton->Apply(View.Ping);
	}
}

UValorMenuButtonWidget* UValorSettingsPlayerRowWidget::FindButton(const FString& Action) const
{
	for (UValorMenuButtonWidget* Button : {ChatButton.Get(), PingButton.Get()})
	{
		if (Button && Button->GetAction() == Action)
		{
			return Button;
		}
	}
	return nullptr;
}

// === 조준선 미리보기 ===

int32 UValorCrosshairPreviewWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 MaxLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	// 게임 화면과 같은 크기: 조준선 값은 1080p 픽셀이고 화면 높이에 비례한다. 위젯 좌표는 UI 배율이 곱해진 단위라 픽셀을 그 배율로 나눈다.
	FVector2D ViewportSize(1920.0, 1080.0);
	if (GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->GetViewportSize(ViewportSize);
	}
	const float PixelsPerUnit = FMath::Max(AllottedGeometry.Scale, KINDA_SMALL_NUMBER);
	const float GameScale = static_cast<float>(ViewportSize.Y) / 1080.0f;
	const FVector2D Center = AllottedGeometry.GetLocalSize() * 0.5;

	TArray<FValorCrosshairRect> Rects;
	const UValorUserSettings& Settings = UValorUserSettings::Get();
	if (Profile == 2)
	{
		ValorCrosshairShapes::AddSniperDot(Settings.GetSniperCrosshair(), 0.0f, 0.0f, GameScale, ValorSettingsMenu::SniperBaseDotSize, Rects);
	}
	else if (Profile == 1 && !Settings.GetAdsCrosshair())
	{
		ValorCrosshairShapes::AddAdsDot(Settings.GetCrosshair(), 0.0f, 0.0f, GameScale, ValorSettingsMenu::AdsDotSize, Rects);
	}
	else
	{
		ValorCrosshairShapes::AddCrosshair(Profile == 1 ? *Settings.GetAdsCrosshair() : Settings.GetCrosshair(), 0.0f, 0.0f, GameScale, 0.0f, 0.0f, Rects);
	}

	const FSlateBrush* White = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
	const int32 DrawLayer = MaxLayer + 1;
	for (const FValorCrosshairRect& Rect : Rects)
	{
		// 픽셀 경계에 맞춰야 2px 선이 번지지 않는다(캔버스 DrawRect2D와 같다).
		const FVector2D Position = Center + FVector2D(FMath::RoundToFloat(Rect.X), FMath::RoundToFloat(Rect.Y)) / PixelsPerUnit;
		const FVector2D Size = FVector2D(FMath::Max(1.0f, FMath::RoundToFloat(Rect.Width)), FMath::Max(1.0f, FMath::RoundToFloat(Rect.Height))) / PixelsPerUnit;
		FSlateDrawElement::MakeBox(OutDrawElements, DrawLayer, AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(Position)), White, ESlateDrawEffect::None,
			Rect.Color * InWidgetStyle.GetColorAndOpacityTint());
	}
	return DrawLayer;
}

// === 설정 창 ===

void UValorSettingsWidget::Apply(const FValorSettingsView& View)
{
	if (ShownTab != View.Tab)
	{
		ShownTab = View.Tab;
		OnTabChanged(View.Tab);
	}
	ApplyButtons(*this, TabsBox, Tabs, View.Tabs, ButtonClass);
	ApplyButtons(*this, TopButtonsBox, TopButtons, View.TopButtons, ButtonClass);

	SyncChildren(*this, ColumnsBox, Columns, View.Columns.Num(), ColumnClass);
	for (int32 Index = 0; Index < Columns.Num(); ++Index)
	{
		Columns[Index]->Apply(View.Columns[Index]);
		Arrange(Columns[Index], Index == 0, 28.0f, true);
		if (UHorizontalBoxSlot* ColumnSlot = Cast<UHorizontalBoxSlot>(Columns[Index]->Slot))
		{
			ColumnSlot->SetVerticalAlignment(VAlign_Top);
		}
	}

	SetGroupShown(CrosshairGroup, View.bCrosshairTab);
	const TArray<FValorSettingsButtonView> None;
	ApplyButtons(*this, ProfilesBox, Profiles, View.bCrosshairTab ? View.Profiles : None, ButtonClass);
	ApplyButtons(*this, CodeButtonsBox, CodeButtons, View.bCrosshairTab ? View.CodeButtons : None, ButtonClass);
	for (UValorCrosshairPreviewWidget* Preview : {DarkPreview.Get(), LightPreview.Get()})
	{
		if (Preview)
		{
			Preview->SetProfile(View.CrosshairProfile);
		}
	}

	SetGroupShown(PlayersGroup, View.bPlayersTab);
	SetGroupShown(NoPlayersText, View.bPlayersTab && View.Players.Num() == 0);
	SyncChildren(*this, PlayersBox, PlayerRows, View.bPlayersTab ? View.Players.Num() : 0, PlayerRowClass);
	for (int32 Index = 0; Index < PlayerRows.Num(); ++Index)
	{
		PlayerRows[Index]->Apply(View.Players[Index]);
	}

	if (HintText && !bHintColorSaved)
	{
		NormalHintColor = HintText->GetColorAndOpacity();
		bHintColorSaved = true;
	}
	SetTextOrCollapse(HintText, View.Hint);
	if (HintText && bHintIsMessage != View.bMessage)
	{
		bHintIsMessage = View.bMessage;
		HintText->SetColorAndOpacity(View.bMessage ? FSlateColor(MessageColor) : NormalHintColor);
	}
	SetText(FooterText, View.Footer);
}

UValorMenuButtonWidget* UValorSettingsWidget::FindButton(const FString& Action) const
{
	for (const TArray<TObjectPtr<UValorMenuButtonWidget>>* Pool : {&Tabs, &TopButtons, &Profiles, &CodeButtons})
	{
		if (UValorMenuButtonWidget* Button = FindIn(*Pool, Action))
		{
			return Button;
		}
	}
	for (const UValorSettingsColumnWidget* Column : Columns)
	{
		if (UValorMenuButtonWidget* Button = Column ? Column->FindButton(Action) : nullptr)
		{
			return Button;
		}
	}
	for (const UValorSettingsPlayerRowWidget* Row : PlayerRows)
	{
		if (UValorMenuButtonWidget* Button = Row ? Row->FindButton(Action) : nullptr)
		{
			return Button;
		}
	}
	return nullptr;
}

UValorSettingsRowWidget* UValorSettingsWidget::FindRow(FName Id) const
{
	for (const UValorSettingsColumnWidget* Column : Columns)
	{
		if (UValorSettingsRowWidget* Row = Column ? Column->FindRow(Id) : nullptr)
		{
			return Row;
		}
	}
	return nullptr;
}

bool UValorSettingsWidget::TryCapture(const FKey& Key) const
{
	AValorPlayerController* Controller = Cast<AValorPlayerController>(GetOwningPlayer());
	return Controller && Controller->TryCaptureSettingsKey(Key);
}

FReply UValorSettingsWidget::NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (TryCapture(InMouseEvent.GetEffectingButton()))
	{
		return FReply::Handled();
	}
	return Super::NativeOnPreviewMouseButtonDown(InGeometry, InMouseEvent);
}

FReply UValorSettingsWidget::NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetWheelDelta() != 0.0f && TryCapture(InMouseEvent.GetWheelDelta() > 0.0f ? EKeys::MouseScrollUp : EKeys::MouseScrollDown))
	{
		return FReply::Handled();
	}
	return Super::NativeOnMouseWheel(InGeometry, InMouseEvent);
}
