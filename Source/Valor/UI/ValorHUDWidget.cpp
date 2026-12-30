#include "UI/ValorHUDWidget.h"

#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"

namespace ValorHUDWidgetHelpers
{
	void SetText(UTextBlock* Block, const FString& Text)
	{
		if (Block)
		{
			Block->SetText(FText::FromString(Text));
		}
	}

	// 글자가 없으면 칸째 접는다(옆 위젯이 자리를 채운다).
	void SetTextOrCollapse(UTextBlock* Block, const FString& Text)
	{
		if (Block)
		{
			Block->SetText(FText::FromString(Text));
			Block->SetVisibility(Text.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		}
	}

	void SetShown(UWidget* Widget, bool bShown)
	{
		if (Widget)
		{
			Widget->SetVisibility(bShown ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		}
	}

	void SetFraction(UProgressBar* Bar, int32 Value, int32 Max)
	{
		if (Bar)
		{
			Bar->SetPercent(Max > 0 ? FMath::Clamp(static_cast<float>(Value) / Max, 0.0f, 1.0f) : 0.0f);
		}
	}
}

using namespace ValorHUDWidgetHelpers;

// === 스킬 한 칸 ===

void UValorAbilitySlotWidget::Apply(const FValorHUDAbilityView& View, const FLinearColor& AgentColor, UTexture2D* Icon)
{
	if (bApplied && Shown == View && ShownColor == AgentColor && ShownIcon == Icon)
	{
		return;
	}
	const bool bReadyChanged = !bApplied || Shown.bReady != View.bReady;
	const bool bHeldChanged = !bApplied || Shown.bHeld != View.bHeld;
	Shown = View;
	ShownColor = AgentColor;
	ShownIcon = Icon;
	bApplied = true;

	SetText(KeyText, View.Key);
	SetText(NameText, View.Name.ToString().ToUpper());
	SetText(AmountText, View.Amount);
	SetShown(IconImage, Icon != nullptr);
	if (IconImage && Icon)
	{
		IconImage->SetBrushFromTexture(Icon);
	}
	SetShown(HeldFrame, View.bHeld);
	if (HeldFrame)
	{
		HeldFrame->SetBrushColor(AgentColor);
	}
	SetShown(RechargeBar, View.Recharge > 0.0f);
	if (RechargeBar)
	{
		RechargeBar->SetPercent(View.Recharge);
	}
	SetRenderOpacity(View.bReady || View.bHeld ? 1.0f : NotReadyOpacity);

	if (bReadyChanged)
	{
		OnReadyChanged(View.bReady);
	}
	if (bHeldChanged)
	{
		OnHeldChanged(View.bHeld);
	}
}

UTexture2D* FValorAbilityIconSet::Get(EValorAbilitySlot Slot) const
{
	switch (Slot)
	{
	case EValorAbilitySlot::Ability1: return Ability1;
	case EValorAbilitySlot::Ability2: return Ability2;
	case EValorAbilitySlot::Signature: return Signature;
	case EValorAbilitySlot::Ultimate: return Ultimate;
	default: return nullptr;
	}
}

// === 무기 한 칸 ===

void UValorWeaponSlotWidget::Apply(const FValorHUDWeaponSlotView& View)
{
	if (bApplied && Shown == View)
	{
		return;
	}
	const bool bActiveChanged = !bApplied || Shown.bActive != View.bActive;
	Shown = View;
	bApplied = true;

	SetVisibility(View.Name.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	SetText(KeyText, View.Key);
	SetText(NameText, View.Name);
	// 자리를 차지한 채 숨겨서 무기를 바꿔도 글자가 좌우로 움직이지 않는다.
	if (ActiveMark)
	{
		ActiveMark->SetVisibility(View.bActive ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}
	if (EquipBar)
	{
		EquipBar->SetVisibility(View.EquipProgress < 1.0f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
		EquipBar->SetPercent(View.EquipProgress);
	}
	SetRenderOpacity(View.bActive ? 1.0f : InactiveOpacity);
	if (bActiveChanged)
	{
		OnActiveChanged(View.bActive);
	}
}

// === 킬피드 한 줄 ===

void UValorKillFeedRowWidget::Setup(const AValorGameState::FKillFeedRecord& Record, EValorTeam LocalTeam, const FString& LocalName)
{
	const FValorKillFeedEntry& Entry = Record.Entry;
	Sequence = Record.Sequence;
	LocalTime = Record.LocalTime;

	SetTextOrCollapse(KillerText, Entry.KillerName);
	SetTextOrCollapse(WeaponText, ValorHUDText::GetKillTag(Entry, Record.WeaponDisplayName));
	SetText(VictimText, Entry.VictimName);

	const bool bMyKill = !LocalName.IsEmpty() && Entry.KillerName == LocalName;
	const bool bMyDeath = !bMyKill && !LocalName.IsEmpty() && Entry.VictimName == LocalName;
	// 데스매치는 팀이 없다: 나는 아군 색, 나머지는 적 색.
	auto NameColor = [&](EValorTeam Team, const FString& Name)
	{
		const bool bAlly = Name == LocalName || (Team != EValorTeam::None && Team == LocalTeam);
		return FSlateColor(bAlly ? AllyNameColor : EnemyNameColor);
	};
	if (KillerText)
	{
		KillerText->SetColorAndOpacity(NameColor(Entry.KillerTeam, Entry.KillerName));
	}
	if (VictimText)
	{
		VictimText->SetColorAndOpacity(NameColor(Entry.VictimTeam, Entry.VictimName));
	}
	if (RowBackground && (bMyKill || bMyDeath))
	{
		RowBackground->SetBrushColor(bMyKill ? MyKillColor : MyDeathColor);
	}
	OnRowShown(Entry.bHeadshot, Entry.bWallbang, bMyKill, bMyDeath);
}

// === HUD 전체 ===

void UValorHUDWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	NormalHealthColor = HealthText ? HealthText->GetColorAndOpacity() : FSlateColor(FLinearColor::White);
	NormalMagazineColor = MagazineText ? MagazineText->GetColorAndOpacity() : FSlateColor(FLinearColor::White);
	NormalTimerColor = TimerText ? TimerText->GetColorAndOpacity() : FSlateColor(FLinearColor::White);
	if (KillFeedBox)
	{
		// 에디터에서 모양을 보려고 넣어 둔 예시 줄은 지운다.
		KillFeedBox->ClearChildren();
	}
}

void UValorHUDWidget::Apply(const FValorHUDView& View)
{
	const bool bAll = !bApplied;
	const FValorHUDView Old = Shown;
	Shown = View;
	bApplied = true;

	if (bAll || Old.bMatchVisible != View.bMatchVisible)
	{
		SetShown(MatchGroup, View.bMatchVisible);
	}
	if (bAll || Old.bCombatVisible != View.bCombatVisible)
	{
		SetShown(CombatGroup, View.bCombatVisible);
	}
	if (bAll || Old.bKillFeedVisible != View.bKillFeedVisible)
	{
		SetShown(KillFeedBox, View.bKillFeedVisible);
	}

	// 점수·시간.
	if (bAll || Old.bUsesRounds != View.bUsesRounds)
	{
		SetShown(ScoreGroup, View.bUsesRounds);
		SetShown(CreditsGroup, View.bUsesRounds);
	}
	if (bAll || Old.AllyScore != View.AllyScore || Old.EnemyScore != View.EnemyScore)
	{
		SetText(AllyScoreText, FString::FromInt(View.AllyScore));
		SetText(EnemyScoreText, FString::FromInt(View.EnemyScore));
		OnScoreChanged(View.AllyScore, View.EnemyScore);
	}
	if (bAll || Old.Timer != View.Timer)
	{
		SetText(TimerText, View.Timer);
	}
	if (TimerText && (bAll || Old.bTimeLow != View.bTimeLow))
	{
		TimerText->SetColorAndOpacity(View.bTimeLow ? FSlateColor(WarningColor) : NormalTimerColor);
	}
	if (bAll || Old.Phase != View.Phase)
	{
		SetText(PhaseText, View.Phase);
		OnPhaseChanged(View.Phase);
	}
	if (bAll || Old.Lobby != View.Lobby)
	{
		SetTextOrCollapse(LobbyText, View.Lobby);
	}
	if (bAll || Old.Record != View.Record)
	{
		SetText(RecordText, View.Record);
	}

	// 체력·실드·크레딧.
	if (bAll || Old.Health != View.Health || Old.MaxHealth != View.MaxHealth)
	{
		SetText(HealthText, FString::FromInt(View.Health));
		SetFraction(HealthBar, View.Health, View.MaxHealth);
		if (HealthText)
		{
			HealthText->SetColorAndOpacity(View.Health <= LowHealth ? FSlateColor(WarningColor) : NormalHealthColor);
		}
		OnHealthChanged(Old.Health, View.Health);
	}
	if (bAll || Old.Shield != View.Shield || Old.MaxShield != View.MaxShield)
	{
		SetShown(ShieldGroup, View.MaxShield > 0);
		SetText(ShieldText, FString::FromInt(View.Shield));
		SetFraction(ShieldBar, View.Shield, View.MaxShield);
		OnShieldChanged(Old.Shield, View.Shield);
	}
	if (bAll || Old.Credits != View.Credits)
	{
		SetText(CreditsText, FString::FromInt(View.Credits));
	}

	// 무기.
	if (bAll || Old.bHasGun != View.bHasGun)
	{
		SetShown(AmmoGroup, View.bHasGun);
	}
	if (bAll || Old.Magazine != View.Magazine || Old.MagazineSize != View.MagazineSize)
	{
		SetText(MagazineText, FString::FromInt(View.Magazine));
		SetFraction(MagazineBar, View.Magazine, View.MagazineSize);
		if (MagazineText)
		{
			MagazineText->SetColorAndOpacity(View.Magazine == 0 ? FSlateColor(WarningColor) : NormalMagazineColor);
		}
		OnMagazineChanged(Old.Magazine, View.Magazine);
	}
	if (bAll || Old.Reserve != View.Reserve)
	{
		SetText(ReserveText, FString::FromInt(View.Reserve));
	}
	if (bAll || Old.WeaponName != View.WeaponName)
	{
		SetText(WeaponNameText, View.WeaponName);
	}
	if (WeaponStatusText && (bAll || Old.WeaponStatus != View.WeaponStatus))
	{
		// 숨겨도 자리는 남긴다(재장전할 때마다 탄약 칸이 오르내리지 않게).
		SetText(WeaponStatusText, View.WeaponStatus);
		WeaponStatusText->SetVisibility(View.WeaponStatus.IsEmpty() ? ESlateVisibility::Hidden : ESlateVisibility::HitTestInvisible);
	}
	UValorWeaponSlotWidget* const WeaponSlots[] = {PrimarySlot, SecondarySlot, MeleeSlot};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(WeaponSlots); ++Index)
	{
		if (WeaponSlots[Index])
		{
			WeaponSlots[Index]->Apply(View.Weapons[Index]);
		}
	}

	// 스킬.
	if (bAll || Old.Agent != View.Agent)
	{
		SetShown(AbilityGroup, View.Agent != nullptr);
	}
	if (View.Agent)
	{
		const FValorAbilityIconSet* Icons = AbilityIcons.Find(View.Agent->GetClass());
		UValorAbilitySlotWidget* const AbilitySlots[] = {Ability1Slot, Ability2Slot, SignatureSlot, UltimateSlot};
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(AbilitySlots); ++Index)
		{
			if (AbilitySlots[Index])
			{
				AbilitySlots[Index]->Apply(View.Abilities[Index], View.Agent->Color, Icons ? Icons->Get(static_cast<EValorAbilitySlot>(Index)) : nullptr);
			}
		}
	}
}

void UValorHUDWidget::UpdateKillFeed(const AValorGameState& GameState, EValorTeam LocalTeam, const FString& LocalName)
{
	const UWorld* World = GetWorld();
	if (!KillFeedBox || !KillFeedRowClass || !World)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();

	for (const AValorGameState::FKillFeedRecord& Record : GameState.GetKillFeed())
	{
		if (Record.Sequence <= LastKillFeedSequence)
		{
			continue;
		}
		LastKillFeedSequence = Record.Sequence;
		if (Now - Record.LocalTime > KillFeedSeconds)
		{
			continue;
		}
		if (UValorKillFeedRowWidget* Row = CreateWidget<UValorKillFeedRowWidget>(this, KillFeedRowClass))
		{
			KillFeedBox->AddChild(Row);
			Row->Setup(Record, LocalTeam, LocalName);
			KillFeedRows.Add(Row);
		}
	}

	for (int32 Index = KillFeedRows.Num() - 1; Index >= 0; --Index)
	{
		UValorKillFeedRowWidget* Row = KillFeedRows[Index];
		const float Remaining = static_cast<float>(KillFeedSeconds - (Now - Row->LocalTime));
		if (Remaining <= 0.0f)
		{
			Row->RemoveFromParent();
			KillFeedRows.RemoveAt(Index);
		}
		else if (Remaining < 1.0f)
		{
			Row->SetRenderOpacity(Remaining);
		}
	}
}
