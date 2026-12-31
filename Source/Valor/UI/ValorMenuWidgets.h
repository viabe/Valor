#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/PanelWidget.h"
#include "UI/ValorMenuViews.h"
#include "UI/ValorSettingsMenuView.h"
#include "ValorMenuWidgets.generated.h"

class UBorder;
class UButton;
class UImage;
class UPanelWidget;
class UTextBlock;

/**
 * 상점·점수판·요원 선택 창 위젯의 C++ 부모(설정 창은 ValorSettingsWidgets.h). HUD 위젯(ValorHUDWidget.h)과 같은 규칙이다.
 *
 * 이름 규칙: BindWidgetOptional 변수와 같은 이름의 위젯에 값이 들어간다. 없으면 그 값만 안 보인다.
 * 줄·칸(상품, 점수판 줄, 요원 카드 등)은 클래스 기본값의 ...Class로 고른 위젯을 C++이 만들어 칸(...Box)에 넣는다.
 * 클릭: 버튼이 가진 Action 이름을 AValorHUD::NotifyHitBoxClick에 넘긴다(캔버스 창과 같은 처리).
 * 갱신: AValorHUD가 매 프레임 값을 넘기고, 지난 값과 다른 것만 화면에 쓴다.
 */

/** 글자 하나 달린 버튼(탭, +/-, 켬/끔, 키, LOCK IN 등). 색 견본도 이것으로 그린다. */
UCLASS(Abstract)
class VALOR_API UValorMenuButtonWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Apply(const FValorSettingsButtonView& View);
	void Apply(const FString& Label, const FString& Action, bool bSelected, bool bEnabled = true);

	const FString& GetAction() const { return Shown.Action; }
	UButton* GetButton() const { return ActionButton; }

protected:
	virtual void NativeOnInitialized() override;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UButton> ActionButton;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> LabelText;

	// 색 견본일 때만 보인다(조준선 색).
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UImage> SwatchImage;

	// 버튼 판에 곱하는 색. 판 그림은 흰색 계열이라 이 색이 그대로 보인다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors")
	FLinearColor NormalColor = FLinearColor(0.06f, 0.075f, 0.11f, 0.95f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors")
	FLinearColor SelectedColor = FLinearColor(0.88f, 0.45f, 0.06f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors")
	FLinearColor WarningColor = FLinearColor(0.6f, 0.08f, 0.08f, 1.0f);

	// 고른 상태의 글자 색(밝은 판 위).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors")
	FLinearColor SelectedTextColor = FLinearColor(0.008f, 0.012f, 0.022f, 1.0f);

	UFUNCTION(BlueprintImplementableEvent, Category="Valor|Events")
	void OnSelectedChanged(bool bSelected);

private:
	UFUNCTION()
	void HandleClicked();

	FValorSettingsButtonView Shown;
	bool bShownEnabled = true;
	bool bApplied = false;
	FSlateColor NormalTextColor;
};

// === 상점 ===

/** 상품 한 칸(총·실드·스킬). */
UCLASS(Abstract)
class VALOR_API UValorShopItemWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Apply(const FValorShopItemView& View);
	const FValorShopItemView& GetShownView() const { return Shown; }
	UButton* GetButton() const { return ItemButton; }

protected:
	virtual void NativeOnInitialized() override;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UButton> ItemButton;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> NameText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> CostText;

	// 가진 것(또는 되팔 수 있는 것)에만 보인다.
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> OwnedMark;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors")
	FLinearColor NormalColor = FLinearColor(0.06f, 0.075f, 0.11f, 0.95f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors")
	FLinearColor OwnedColor = FLinearColor(0.1f, 0.32f, 0.3f, 0.95f);

	// 돈이 모자란 칸의 값 글자.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors")
	FLinearColor TooExpensiveColor = FLinearColor(1.0f, 0.35f, 0.35f, 1.0f);

	// 돈이 모자란 칸 전체 투명도.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors", meta=(ClampMin="0.0", ClampMax="1.0"))
	float TooExpensiveOpacity = 0.5f;

	UFUNCTION(BlueprintImplementableEvent, Category="Valor|Events")
	void OnOwnedChanged(bool bOwned);

private:
	UFUNCTION()
	void HandleClicked();

	FValorShopItemView Shown;
	bool bApplied = false;
	FSlateColor NormalCostColor;
};

/** 상점 한 열(분류 이름 + 상품들). */
UCLASS(Abstract)
class VALOR_API UValorShopColumnWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Apply(const FValorShopColumnView& View);
	UValorShopItemWidget* FindItem(const FString& Action) const;

protected:
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> TitleText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UPanelWidget> ItemsBox;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Valor|Classes")
	TSubclassOf<UValorShopItemWidget> ItemClass;

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UValorShopItemWidget>> Items;
};

/** 상점 창(WBP_ValorShop). */
UCLASS(Abstract)
class VALOR_API UValorShopWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Apply(const FValorShopView& View);
	// 도구·테스트: 이 Action의 상품 칸.
	UValorShopItemWidget* FindItem(const FString& Action) const;

protected:
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> CreditsText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> TimerText;

	// 사용법(닫는 키 포함).
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> HintText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UPanelWidget> ColumnsBox;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Valor|Classes")
	TSubclassOf<UValorShopColumnWidget> ColumnClass;

	UFUNCTION(BlueprintImplementableEvent, Category="Valor|Events")
	void OnCreditsChanged(int32 OldCredits, int32 NewCredits);

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UValorShopColumnWidget>> Columns;

	int32 ShownCredits = -1;
	FString ShownTimer;
	FString ShownCloseKey;
};

// === 점수판 ===

/** 점수판 한 줄. */
UCLASS(Abstract)
class VALOR_API UValorScoreboardRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Apply(const FValorScoreboardRowView& View);
	const FValorScoreboardRowView& GetShownView() const { return Shown; }

protected:
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UBorder> RowBackground;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> NameText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> AgentText;

	// MVP / DISCONNECTED / MUTED(없으면 접힌다).
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> TagText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> UltimateText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> CreditsText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> ScoreText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> KillsText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> DeathsText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> AssistsText;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors")
	FLinearColor AllyRowColor = FLinearColor(0.1f, 0.32f, 0.3f, 0.55f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors")
	FLinearColor EnemyRowColor = FLinearColor(0.35f, 0.08f, 0.08f, 0.55f);

	// 내 줄은 이 배율만큼 진하게.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors", meta=(ClampMin="0.0", ClampMax="3.0"))
	float LocalRowOpacityScale = 1.7f;

	// 죽었거나 나간 사람의 줄 투명도.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors", meta=(ClampMin="0.0", ClampMax="1.0"))
	float DimmedOpacity = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors")
	FLinearColor HighlightColor = FLinearColor(1.0f, 0.78f, 0.25f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors")
	FLinearColor DisconnectedColor = FLinearColor(1.0f, 0.55f, 0.45f, 1.0f);

private:
	FValorScoreboardRowView Shown;
	bool bApplied = false;
	FSlateColor NormalUltimateColor;
};

/** 라운드 기록 한 칸. */
UCLASS(Abstract)
class VALOR_API UValorRoundCellWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Apply(const FValorRoundCellView& View);

protected:
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UBorder> CellBackground;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> ReasonText;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors")
	FLinearColor AllyWinColor = FLinearColor(0.1f, 0.5f, 0.45f, 0.85f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors")
	FLinearColor EnemyWinColor = FLinearColor(0.6f, 0.12f, 0.12f, 0.85f);

private:
	FValorRoundCellView Shown;
	bool bApplied = false;
};

/** 점수판(WBP_ValorScoreboard). 점수판 키를 누르고 있는 동안과 경기 끝에 보인다. 클릭은 받지 않는다. */
UCLASS(Abstract)
class VALOR_API UValorScoreboardWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Apply(const FValorScoreboardView& View);
	int32 GetRowCount() const { return AllyRows.Num() + EnemyRows.Num(); }
	const UValorScoreboardRowWidget* GetRow(bool bAlly, int32 Index) const;

protected:
	// 라운드제에서만 보이는 부분(점수·라운드 기록·상대 팀).
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> RoundsGroup;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> RoundText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> AllyScoreText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> EnemyScoreText;

	// 라운드 기록 칸이 쌓이는 칸(Horizontal Box).
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UPanelWidget> HistoryBox;

	// 머리줄의 점수 열 이름(ACS / SCORE).
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> ScoreLabelText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> AllyTitleText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UPanelWidget> AllyRowsBox;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> EnemySection;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> EnemyTitleText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UPanelWidget> EnemyRowsBox;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Valor|Classes")
	TSubclassOf<UValorScoreboardRowWidget> RowClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Valor|Classes")
	TSubclassOf<UValorRoundCellWidget> RoundCellClass;

	// 공수가 바뀐 라운드 앞 틈(픽셀).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Valor|Layout")
	float SideSwitchGap = 12.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Valor|Layout")
	float RoundCellGap = 3.0f;

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UValorScoreboardRowWidget>> AllyRows;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UValorScoreboardRowWidget>> EnemyRows;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UValorRoundCellWidget>> RoundCells;

	FString ShownRound;
	int32 ShownAllyScore = -1;
	int32 ShownEnemyScore = -1;
};

// === 요원 선택 ===

/** 요원 카드(누르면 고른다). */
UCLASS(Abstract)
class VALOR_API UValorAgentCardWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Apply(const FValorAgentCardView& View);
	const FValorAgentCardView& GetShownView() const { return Shown; }
	UButton* GetButton() const { return CardButton; }

protected:
	virtual void NativeOnInitialized() override;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UButton> CardButton;

	// 요원 색 띠.
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UBorder> ColorBar;

	// 요원 얼굴(요원 정의의 미니맵 아이콘). 없으면 접힌다.
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UImage> PortraitImage;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> NameText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> RoleText;

	// 스킬 네 줄(한 글자 칸에 줄바꿈으로).
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> AbilitiesText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors")
	FLinearColor NormalColor = FLinearColor(0.06f, 0.075f, 0.11f, 0.95f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors")
	FLinearColor MineColor = FLinearColor(0.1f, 0.32f, 0.3f, 0.98f);

	// 아군이 확정한 카드 전체 투명도.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors", meta=(ClampMin="0.0", ClampMax="1.0"))
	float TakenOpacity = 0.4f;

	UFUNCTION(BlueprintImplementableEvent, Category="Valor|Events")
	void OnMineChanged(bool bMine);

private:
	UFUNCTION()
	void HandleClicked();

	FValorAgentCardView Shown;
	bool bApplied = false;
};

/** 팀원 선택 상황 한 줄. */
UCLASS(Abstract)
class VALOR_API UValorAgentTeamRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Apply(const FValorAgentTeamRowView& View);

protected:
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> NameText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> AgentText;

	// LOCKED / (없으면 접힌다).
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors")
	FLinearColor LocalNameColor = FLinearColor(0.35f, 0.95f, 0.8f, 1.0f);

private:
	FValorAgentTeamRowView Shown;
	bool bApplied = false;
	FSlateColor NormalNameColor;
};

/** 요원 선택 창(WBP_ValorAgentSelect). */
UCLASS(Abstract)
class VALOR_API UValorAgentSelectWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Apply(const FValorAgentSelectView& View);
	UValorAgentCardWidget* FindCard(const FString& Action) const;
	UValorMenuButtonWidget* GetLockInButton() const { return LockInButton; }
	int32 GetCardCount() const { return Cards.Num(); }
	const UValorAgentCardWidget* GetCard(int32 Index) const { return Cards.IsValidIndex(Index) ? Cards[Index] : nullptr; }

protected:
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> TimerText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UPanelWidget> CardsBox;

	// 고른 요원이 있고 아직 확정하지 않았을 때만 누를 수 있다.
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UValorMenuButtonWidget> LockInButton;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UPanelWidget> TeamBox;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Valor|Classes")
	TSubclassOf<UValorAgentCardWidget> CardClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Valor|Classes")
	TSubclassOf<UValorAgentTeamRowWidget> TeamRowClass;

	UFUNCTION(BlueprintImplementableEvent, Category="Valor|Events")
	void OnLockedChanged(bool bLocked);

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UValorAgentCardWidget>> Cards;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UValorAgentTeamRowWidget>> TeamRows;

	FString ShownTimer;
	bool bShownLocked = false;
	bool bApplied = false;
};

namespace ValorMenuWidgetUtils
{
	// 칸(Box) 안의 줄 위젯 수를 Count로 맞춘다(모자라면 Class로 만들고, 남으면 지운다). 이미 있는 줄은 그대로 둔다.
	template <typename WidgetType>
	void SyncChildren(UUserWidget& Owner, UPanelWidget* Box, TArray<TObjectPtr<WidgetType>>& Pool, int32 Count, TSubclassOf<WidgetType> Class)
	{
		if (!Box || !Class)
		{
			Count = 0;
		}
		while (Pool.Num() > Count)
		{
			if (WidgetType* Last = Pool.Pop())
			{
				Last->RemoveFromParent();
			}
		}
		while (Pool.Num() < Count)
		{
			WidgetType* Child = CreateWidget<WidgetType>(&Owner, Class);
			if (!Child)
			{
				break;
			}
			Box->AddChild(Child);
			Pool.Add(Child);
		}
	}

	VALOR_API void SetText(UTextBlock* Block, const FString& Text);
	VALOR_API void SetTextOrCollapse(UTextBlock* Block, const FString& Text);
	// 이 Action을 HUD의 클릭 처리로 넘긴다(캔버스 클릭 영역과 같은 이름).
	VALOR_API void SendAction(const UUserWidget& Widget, const FString& Action);
}
