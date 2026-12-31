#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/ValorSettingsMenuView.h"
#include "ValorSettingsWidgets.generated.h"

class UPanelWidget;
class USlider;
class UTextBlock;
class UValorMenuButtonWidget;

/**
 * 설정 창 위젯(WBP_ValorSettings)과 그 줄들. 값과 클릭 이름은 ValorSettingsMenu::BuildView가 만든다(캔버스 설정 창과 같은 항목 표).
 * 이름 규칙·갱신 방식은 ValorMenuWidgets.h와 같다.
 */

/** 항목 한 줄. 종류(머리줄·막대·켬끔·키·선택지·색)에 맞는 묶음만 보인다. */
UCLASS(Abstract)
class VALOR_API UValorSettingsRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Apply(const FValorSettingsRowView& View);
	const FValorSettingsRowView& GetShownView() const { return Shown; }
	UValorMenuButtonWidget* FindButton(const FString& Action) const;
	USlider* GetSlider() const { return ValueSlider; }

protected:
	virtual void NativeOnInitialized() override;

	// === 머리줄 ===
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> HeaderGroup;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> HeaderText;

	// === 항목 ===
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> ItemGroup;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> LabelText;

	// 막대: [-] 막대 [+] 값.
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> FloatGroup;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UValorMenuButtonWidget> FloatMinusButton;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<USlider> ValueSlider;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UValorMenuButtonWidget> FloatPlusButton;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> FloatValueText;

	// 선택지: [<] 값 [>].
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> ChoiceGroup;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UValorMenuButtonWidget> ChoiceMinusButton;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> ChoiceValueText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UValorMenuButtonWidget> ChoicePlusButton;

	// 켬끔·키 두 칸·색 견본: 버튼을 ButtonClass(색은 SwatchClass)로 만들어 넣는다.
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UPanelWidget> ButtonsBox;

	// 색 항목 옆 지금 색 글자(#FFFFFF).
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> ColorValueText;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Valor|Classes")
	TSubclassOf<UValorMenuButtonWidget> ButtonClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Valor|Classes")
	TSubclassOf<UValorMenuButtonWidget> SwatchClass;

private:
	UFUNCTION()
	void HandleSliderChanged(float Value);

	UFUNCTION()
	void HandleSliderReleased();

	UPROPERTY(Transient)
	TArray<TObjectPtr<UValorMenuButtonWidget>> Buttons;

	FValorSettingsRowView Shown;
	bool bApplied = false;
	// 버튼 칸이 색 견본으로 만들어졌나(종류가 바뀌면 다시 만든다).
	bool bButtonsAreSwatches = false;
};

/** 항목 한 열. */
UCLASS(Abstract)
class VALOR_API UValorSettingsColumnWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Apply(const TArray<FValorSettingsRowView>& Rows);
	UValorSettingsRowWidget* FindRow(FName Id) const;
	UValorMenuButtonWidget* FindButton(const FString& Action) const;

protected:
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UPanelWidget> RowsBox;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Valor|Classes")
	TSubclassOf<UValorSettingsRowWidget> RowClass;

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UValorSettingsRowWidget>> Rows;
};

/** 플레이어 탭 한 줄(채팅·핑 음소거). */
UCLASS(Abstract)
class VALOR_API UValorSettingsPlayerRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Apply(const FValorSettingsPlayerRowView& View);
	UValorMenuButtonWidget* FindButton(const FString& Action) const;

protected:
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> NameText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> TeamText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UValorMenuButtonWidget> ChatButton;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UValorMenuButtonWidget> PingButton;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors")
	FLinearColor AllyNameColor = FLinearColor(0.35f, 0.95f, 0.8f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors")
	FLinearColor EnemyNameColor = FLinearColor(1.0f, 0.45f, 0.42f, 1.0f);

private:
	FValorSettingsPlayerRowView Shown;
	bool bApplied = false;
};

/**
 * 조준선 미리보기: 자기 칸 가운데에 지금 고치는 조준선(기본 / 조준 / 저격 점)을 게임과 같은 크기로 그린다.
 * 배경은 블루프린트가 깐다(어두운 칸, 밝은 칸 위에 하나씩).
 */
UCLASS(Abstract)
class VALOR_API UValorCrosshairPreviewWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	// 0 기본, 1 조준, 2 저격.
	void SetProfile(int32 InProfile) { Profile = InProfile; }

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	int32 Profile = 0;
};

/** 설정 창(WBP_ValorSettings). 메인 메뉴와 게임 중 모두 같은 창이다. */
UCLASS(Abstract)
class VALOR_API UValorSettingsWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Apply(const FValorSettingsView& View);

	// 도구·테스트: 이 Action을 가진 버튼, 이 Id의 항목 줄.
	UValorMenuButtonWidget* FindButton(const FString& Action) const;
	UValorSettingsRowWidget* FindRow(FName Id) const;
	int32 GetShownTab() const { return ShownTab; }

protected:
	// 키를 기다리는 중이면 마우스 버튼·휠을 키로 묶는다(위젯이 받은 클릭은 컨트롤러 InputKey까지 가지 않는다).
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UPanelWidget> TabsBox;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UPanelWidget> TopButtonsBox;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UPanelWidget> ColumnsBox;

	// 조준선 탭에서만 보인다.
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> CrosshairGroup;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UValorCrosshairPreviewWidget> DarkPreview;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UValorCrosshairPreviewWidget> LightPreview;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UPanelWidget> ProfilesBox;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UPanelWidget> CodeButtonsBox;

	// 플레이어 탭에서만 보인다.
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> PlayersGroup;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UPanelWidget> PlayersBox;

	// 다른 사람이 없을 때.
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> NoPlayersText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> HintText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> FooterText;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Valor|Classes")
	TSubclassOf<UValorMenuButtonWidget> ButtonClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Valor|Classes")
	TSubclassOf<UValorSettingsColumnWidget> ColumnClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Valor|Classes")
	TSubclassOf<UValorSettingsPlayerRowWidget> PlayerRowClass;

	// 마지막 결과(키 바뀜, 코드 복사 등) 글자 색. 평소 안내는 블루프린트에서 칠한 색.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors")
	FLinearColor MessageColor = FLinearColor(0.88f, 0.45f, 0.06f, 1.0f);

	UFUNCTION(BlueprintImplementableEvent, Category="Valor|Events")
	void OnTabChanged(int32 NewTab);

private:
	bool TryCapture(const FKey& Key) const;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UValorMenuButtonWidget>> Tabs;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UValorMenuButtonWidget>> TopButtons;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UValorSettingsColumnWidget>> Columns;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UValorMenuButtonWidget>> Profiles;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UValorMenuButtonWidget>> CodeButtons;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UValorSettingsPlayerRowWidget>> PlayerRows;

	int32 ShownTab = -1;
	bool bHintIsMessage = false;
	bool bHintColorSaved = false;
	FSlateColor NormalHintColor;
};
