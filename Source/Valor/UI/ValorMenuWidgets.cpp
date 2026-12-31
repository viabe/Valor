#include "UI/ValorMenuWidgets.h"

#include "AbilitySystem/ValorAgentTypes.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"

namespace ValorMenuWidgetUtils
{
	void SetText(UTextBlock* Block, const FString& Text)
	{
		if (Block && !Block->GetText().ToString().Equals(Text, ESearchCase::CaseSensitive))
		{
			Block->SetText(FText::FromString(Text));
		}
	}

	void SetTextOrCollapse(UTextBlock* Block, const FString& Text)
	{
		if (Block)
		{
			SetText(Block, Text);
			const ESlateVisibility Visibility = Text.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible;
			if (Block->GetVisibility() != Visibility)
			{
				Block->SetVisibility(Visibility);
			}
		}
	}

	void SendAction(const UUserWidget& Widget, const FString& Action)
	{
		APlayerController* Owner = Widget.GetOwningPlayer();
		AHUD* HUD = Owner ? Owner->GetHUD() : nullptr;
		if (HUD && !Action.IsEmpty())
		{
			HUD->NotifyHitBoxClick(FName(*Action));
		}
	}

	void SetCollapsed(UWidget* Widget, bool bCollapsed, ESlateVisibility ShownVisibility = ESlateVisibility::SelfHitTestInvisible)
	{
		if (Widget)
		{
			const ESlateVisibility Visibility = bCollapsed ? ESlateVisibility::Collapsed : ShownVisibility;
			if (Widget->GetVisibility() != Visibility)
			{
				Widget->SetVisibility(Visibility);
			}
		}
	}
}

using namespace ValorMenuWidgetUtils;

// === 버튼 ===

void UValorMenuButtonWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (ActionButton)
	{
		ActionButton->OnClicked.AddDynamic(this, &UValorMenuButtonWidget::HandleClicked);
	}
	if (LabelText)
	{
		NormalTextColor = LabelText->GetColorAndOpacity();
	}
}

void UValorMenuButtonWidget::Apply(const FString& Label, const FString& Action, bool bSelected, bool bEnabled)
{
	FValorSettingsButtonView View;
	View.Label = Label;
	View.Action = Action;
	View.bSelected = bSelected;
	if (bApplied && Shown == View && bShownEnabled == bEnabled)
	{
		return;
	}
	bShownEnabled = bEnabled;
	if (ActionButton)
	{
		ActionButton->SetIsEnabled(bEnabled);
	}
	bApplied = false;
	Apply(View);
}

void UValorMenuButtonWidget::Apply(const FValorSettingsButtonView& View)
{
	if (bApplied && Shown == View)
	{
		return;
	}
	const bool bSelectedChanged = !bApplied || Shown.bSelected != View.bSelected;
	Shown = View;
	bApplied = true;

	const bool bSwatch = View.Swatch.A > 0.0f;
	SetTextOrCollapse(LabelText, View.Label);
	if (LabelText)
	{
		LabelText->SetColorAndOpacity(View.bSelected && !bSwatch ? FSlateColor(SelectedTextColor) : NormalTextColor);
	}
	if (SwatchImage)
	{
		SwatchImage->SetVisibility(bSwatch ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		SwatchImage->SetColorAndOpacity(View.Swatch);
	}
	if (ActionButton)
	{
		// 색 견본: 고른 색은 테두리(밝은 판)가 보이고, 아니면 어두운 판.
		ActionButton->SetBackgroundColor(View.bWarning ? WarningColor : (View.bSelected ? SelectedColor : NormalColor));
	}
	if (bSelectedChanged)
	{
		OnSelectedChanged(View.bSelected);
	}
}

void UValorMenuButtonWidget::HandleClicked()
{
	SendAction(*this, Shown.Action);
}

// === 상점 ===

void UValorShopItemWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (ItemButton)
	{
		ItemButton->OnClicked.AddDynamic(this, &UValorShopItemWidget::HandleClicked);
	}
	if (CostText)
	{
		NormalCostColor = CostText->GetColorAndOpacity();
	}
}

void UValorShopItemWidget::Apply(const FValorShopItemView& View)
{
	if (bApplied && Shown == View)
	{
		return;
	}
	const bool bOwnedChanged = !bApplied || Shown.bOwned != View.bOwned;
	Shown = View;
	bApplied = true;

	SetText(NameText, View.Name);
	SetText(CostText, View.Cost);
	const bool bUsable = View.bAffordable || View.bOwned;
	if (CostText)
	{
		CostText->SetColorAndOpacity(bUsable ? NormalCostColor : FSlateColor(TooExpensiveColor));
	}
	if (OwnedMark)
	{
		OwnedMark->SetVisibility(View.bOwned ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (ItemButton)
	{
		ItemButton->SetBackgroundColor(View.bOwned ? OwnedColor : NormalColor);
	}
	SetRenderOpacity(bUsable ? 1.0f : TooExpensiveOpacity);
	if (bOwnedChanged)
	{
		OnOwnedChanged(View.bOwned);
	}
}

void UValorShopItemWidget::HandleClicked()
{
	SendAction(*this, Shown.Action);
}

void UValorShopColumnWidget::Apply(const FValorShopColumnView& View)
{
	SetText(TitleText, View.Title);
	SyncChildren(*this, ItemsBox, Items, View.Items.Num(), ItemClass);
	for (int32 Index = 0; Index < Items.Num(); ++Index)
	{
		Items[Index]->Apply(View.Items[Index]);
	}
}

UValorShopItemWidget* UValorShopColumnWidget::FindItem(const FString& Action) const
{
	for (UValorShopItemWidget* Item : Items)
	{
		if (Item && Item->GetShownView().Action == Action)
		{
			return Item;
		}
	}
	return nullptr;
}

void UValorShopWidget::Apply(const FValorShopView& View)
{
	if (ShownCredits != View.Credits)
	{
		const int32 Old = ShownCredits;
		ShownCredits = View.Credits;
		SetText(CreditsText, FString::FromInt(View.Credits));
		if (Old >= 0)
		{
			OnCreditsChanged(Old, View.Credits);
		}
	}
	if (ShownTimer != View.Timer)
	{
		ShownTimer = View.Timer;
		SetText(TimerText, View.Timer);
	}
	if (ShownCloseKey != View.CloseKey)
	{
		ShownCloseKey = View.CloseKey;
		SetText(HintText, FString::Printf(TEXT("CLICK TO BUY  ·  CLICK AGAIN TO SELL  ·  %s TO CLOSE"), *View.CloseKey));
	}
	SyncChildren(*this, ColumnsBox, Columns, View.Columns.Num(), ColumnClass);
	for (int32 Index = 0; Index < Columns.Num(); ++Index)
	{
		Columns[Index]->Apply(View.Columns[Index]);
	}
}

UValorShopItemWidget* UValorShopWidget::FindItem(const FString& Action) const
{
	for (const UValorShopColumnWidget* Column : Columns)
	{
		if (UValorShopItemWidget* Item = Column ? Column->FindItem(Action) : nullptr)
		{
			return Item;
		}
	}
	return nullptr;
}

// === 점수판 ===

void UValorScoreboardRowWidget::Apply(const FValorScoreboardRowView& View)
{
	if (bApplied && Shown == View)
	{
		return;
	}
	if (!bApplied && UltimateText)
	{
		NormalUltimateColor = UltimateText->GetColorAndOpacity();
	}
	Shown = View;
	bApplied = true;

	SetText(NameText, View.Name);
	SetTextOrCollapse(AgentText, View.Agent);
	SetTextOrCollapse(TagText, View.Tag);
	if (TagText)
	{
		TagText->SetColorAndOpacity(View.bDisconnected ? DisconnectedColor : HighlightColor);
	}
	SetText(UltimateText, View.Ultimate);
	if (UltimateText)
	{
		UltimateText->SetColorAndOpacity(View.bUltimateReady ? FSlateColor(HighlightColor) : NormalUltimateColor);
	}
	SetText(CreditsText, View.Credits);
	SetText(ScoreText, FString::FromInt(View.Score));
	SetText(KillsText, FString::FromInt(View.Kills));
	SetText(DeathsText, FString::FromInt(View.Deaths));
	SetText(AssistsText, FString::FromInt(View.Assists));
	if (RowBackground)
	{
		FLinearColor Color = View.bAlly ? AllyRowColor : EnemyRowColor;
		Color.A = FMath::Clamp(Color.A * (View.bLocal ? LocalRowOpacityScale : 1.0f), 0.0f, 1.0f);
		RowBackground->SetBrushColor(Color);
	}
	SetRenderOpacity(View.bDimmed ? DimmedOpacity : 1.0f);
}

void UValorRoundCellWidget::Apply(const FValorRoundCellView& View)
{
	if (bApplied && Shown == View)
	{
		return;
	}
	Shown = View;
	bApplied = true;
	SetText(ReasonText, View.Reason);
	if (CellBackground)
	{
		CellBackground->SetBrushColor(View.bAllyWon ? AllyWinColor : EnemyWinColor);
	}
}

void UValorScoreboardWidget::Apply(const FValorScoreboardView& View)
{
	SetCollapsed(RoundsGroup, !View.bUsesRounds);
	SetCollapsed(EnemySection, !View.bUsesRounds);
	const FString Round = View.bUsesRounds ? FString::Printf(TEXT("ROUND %d"), View.Round) : FString(TEXT("DEATHMATCH"));
	if (ShownRound != Round)
	{
		ShownRound = Round;
		SetText(RoundText, Round);
	}
	if (ShownAllyScore != View.AllyScore || ShownEnemyScore != View.EnemyScore)
	{
		ShownAllyScore = View.AllyScore;
		ShownEnemyScore = View.EnemyScore;
		SetText(AllyScoreText, FString::FromInt(View.AllyScore));
		SetText(EnemyScoreText, FString::FromInt(View.EnemyScore));
		SetText(AllyTitleText, View.bUsesRounds ? FString::Printf(TEXT("MY TEAM  ·  %d"), View.AllyScore) : FString(TEXT("PLAYERS")));
		SetText(EnemyTitleText, FString::Printf(TEXT("ENEMY TEAM  ·  %d"), View.EnemyScore));
	}
	SetText(ScoreLabelText, View.ScoreLabel);

	SyncChildren(*this, HistoryBox, RoundCells, View.History.Num(), RoundCellClass);
	for (int32 Index = 0; Index < RoundCells.Num(); ++Index)
	{
		RoundCells[Index]->Apply(View.History[Index]);
		if (UHorizontalBoxSlot* CellSlot = Cast<UHorizontalBoxSlot>(RoundCells[Index]->Slot))
		{
			const float Left = Index == 0 ? 0.0f : (View.History[Index].bSideSwitch ? SideSwitchGap : RoundCellGap);
			if (CellSlot->GetPadding().Left != Left)
			{
				CellSlot->SetPadding(FMargin(Left, 0.0f, 0.0f, 0.0f));
			}
		}
	}

	SyncChildren(*this, AllyRowsBox, AllyRows, View.Allies.Num(), RowClass);
	for (int32 Index = 0; Index < AllyRows.Num(); ++Index)
	{
		AllyRows[Index]->Apply(View.Allies[Index]);
	}
	SyncChildren(*this, EnemyRowsBox, EnemyRows, View.bUsesRounds ? View.Enemies.Num() : 0, RowClass);
	for (int32 Index = 0; Index < EnemyRows.Num(); ++Index)
	{
		EnemyRows[Index]->Apply(View.Enemies[Index]);
	}
}

const UValorScoreboardRowWidget* UValorScoreboardWidget::GetRow(bool bAlly, int32 Index) const
{
	const TArray<TObjectPtr<UValorScoreboardRowWidget>>& Rows = bAlly ? AllyRows : EnemyRows;
	return Rows.IsValidIndex(Index) ? Rows[Index].Get() : nullptr;
}

// === 요원 선택 ===

void UValorAgentCardWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (CardButton)
	{
		CardButton->OnClicked.AddDynamic(this, &UValorAgentCardWidget::HandleClicked);
	}
}

void UValorAgentCardWidget::Apply(const FValorAgentCardView& View)
{
	if (bApplied && Shown == View)
	{
		return;
	}
	const bool bMineChanged = !bApplied || Shown.bMine != View.bMine;
	const bool bAgentChanged = !bApplied || Shown.Agent != View.Agent;
	Shown = View;
	bApplied = true;

	SetText(NameText, View.Name);
	SetText(RoleText, View.Role);
	if (RoleText)
	{
		RoleText->SetColorAndOpacity(View.Color);
	}
	SetText(AbilitiesText, FString::Join(View.Abilities, TEXT("\n")));
	SetTextOrCollapse(StatusText, View.Status);
	if (ColorBar)
	{
		ColorBar->SetBrushColor(View.Color);
	}
	if (PortraitImage && bAgentChanged)
	{
		// 미니맵 아이콘을 얼굴로 쓴다(없으면 접는다). 작은 텍스처라 처음 한 번 불러도 된다.
		UTexture2D* Icon = View.Agent ? View.Agent->MinimapIcon.LoadSynchronous() : nullptr;
		PortraitImage->SetVisibility(Icon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (Icon)
		{
			PortraitImage->SetBrushFromTexture(Icon);
		}
	}
	if (CardButton)
	{
		CardButton->SetBackgroundColor(View.bMine ? MineColor : NormalColor);
		CardButton->SetIsEnabled(!View.Action.IsEmpty() || View.bMine);
	}
	SetRenderOpacity(View.bTaken ? TakenOpacity : 1.0f);
	if (bMineChanged)
	{
		OnMineChanged(View.bMine);
	}
}

void UValorAgentCardWidget::HandleClicked()
{
	SendAction(*this, Shown.Action);
}

void UValorAgentTeamRowWidget::Apply(const FValorAgentTeamRowView& View)
{
	if (bApplied && Shown == View)
	{
		return;
	}
	if (!bApplied && NameText)
	{
		NormalNameColor = NameText->GetColorAndOpacity();
	}
	Shown = View;
	bApplied = true;
	SetText(NameText, View.Name);
	if (NameText)
	{
		NameText->SetColorAndOpacity(View.bLocal ? FSlateColor(LocalNameColor) : NormalNameColor);
	}
	SetText(AgentText, View.Agent);
	SetTextOrCollapse(StatusText, View.bLocked ? FString(TEXT("LOCKED")) : FString());
}

void UValorAgentSelectWidget::Apply(const FValorAgentSelectView& View)
{
	if (ShownTimer != View.Timer)
	{
		ShownTimer = View.Timer;
		SetText(TimerText, View.Timer);
	}
	SyncChildren(*this, CardsBox, Cards, View.Cards.Num(), CardClass);
	for (int32 Index = 0; Index < Cards.Num(); ++Index)
	{
		Cards[Index]->Apply(View.Cards[Index]);
	}
	if (LockInButton)
	{
		LockInButton->Apply(View.bLocked ? TEXT("LOCKED IN") : TEXT("LOCK IN"), View.bCanLock ? TEXT("LockIn") : TEXT(""), View.bCanLock || View.bLocked, View.bCanLock);
	}
	SyncChildren(*this, TeamBox, TeamRows, View.Team.Num(), TeamRowClass);
	for (int32 Index = 0; Index < TeamRows.Num(); ++Index)
	{
		TeamRows[Index]->Apply(View.Team[Index]);
	}
	if (!bApplied || bShownLocked != View.bLocked)
	{
		bShownLocked = View.bLocked;
		bApplied = true;
		OnLockedChanged(View.bLocked);
	}
}

UValorAgentCardWidget* UValorAgentSelectWidget::FindCard(const FString& Action) const
{
	for (UValorAgentCardWidget* Card : Cards)
	{
		if (Card && !Action.IsEmpty() && Card->GetShownView().Action == Action)
		{
			return Card;
		}
	}
	return nullptr;
}
