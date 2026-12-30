#include "UI/ValorHUDView.h"

#include "AbilitySystem/Attributes/ValorCombatAttributeSet.h"
#include "Components/ValorAbilityCastComponent.h"
#include "Components/ValorCombatComponent.h"
#include "Player/ValorPlayerController.h"
#include "Player/ValorPlayerState.h"
#include "Settings/ValorUserSettings.h"
#include "ValorCharacter.h"
#include "ValorGameState.h"
#include "Weapons/ValorWeaponBase.h"
#include "World/ValorSpike.h"

bool FValorHUDAbilityView::operator==(const FValorHUDAbilityView& Other) const
{
	return bReady == Other.bReady && bHeld == Other.bHeld && Recharge == Other.Recharge && Key == Other.Key && Amount == Other.Amount && Name.EqualTo(Other.Name);
}

bool FValorHUDWeaponSlotView::operator==(const FValorHUDWeaponSlotView& Other) const
{
	return bActive == Other.bActive && EquipProgress == Other.EquipProgress && Key == Other.Key && Name == Other.Name;
}

namespace ValorHUDViews
{
	void ApplyVisibility(const FValorHUDWindowState& Windows, FValorHUDView& InOutView)
	{
		// 요원 선택과 설정 창은 화면을 다 쓴다. 스킬 지도는 위 가운데까지 올라온다.
		const bool bFullScreen = Windows.bSettings || Windows.bAgentSelect;
		InOutView.bMatchVisible = !bFullScreen && !Windows.bAbilityMap;
		InOutView.bCombatVisible = !bFullScreen && Windows.bAlive && !Windows.bBuyMenu && !Windows.bScoreboard;
		InOutView.bKillFeedVisible = !bFullScreen && !Windows.bBuyMenu && !Windows.bScoreboard;
	}

	namespace
	{
		void FillMatch(const AValorGameState& GameState, const AValorPlayerState* PlayerState, FValorHUDView& View)
		{
			View.bUsesRounds = GameState.UsesRounds();
			if (!View.bUsesRounds)
			{
				return;
			}
			// 내 팀이 왼쪽. 팀이 없으면(관전) TeamA를 왼쪽에 둔다.
			const EValorTeam LocalTeam = PlayerState && PlayerState->GetTeam() != EValorTeam::None ? PlayerState->GetTeam() : EValorTeam::TeamA;
			View.AllyScore = GameState.GetTeamScore(LocalTeam);
			View.EnemyScore = GameState.GetTeamScore(ValorTeams::GetOpposingTeam(LocalTeam));
			const float TimeRemaining = GameState.GetPhaseTimeRemaining();
			View.Timer = TimeRemaining >= 0.0f ? ValorHUDText::FormatTime(TimeRemaining) : TEXT("--:--");
			View.bTimeLow = ValorHUDText::IsTimeLow(GameState);
			View.Phase = ValorHUDText::GetPhaseText(GameState, LocalTeam);
			View.Lobby = ValorHUDText::GetLobbyText(GameState);
		}

		void FillWeapons(const UValorCombatComponent& Combat, FValorHUDView& View)
		{
			static constexpr EValorWeaponSlot Slots[] = {EValorWeaponSlot::Primary, EValorWeaponSlot::Secondary, EValorWeaponSlot::Melee};
			const bool bReady = Combat.IsEquipReady();
			for (int32 Index = 0; Index < UE_ARRAY_COUNT(Slots); ++Index)
			{
				FValorHUDWeaponSlotView& Slot = View.Weapons[Index];
				Slot.Key = FString::FromInt(Index + 1);
				Slot.Name = Combat.GetSlotDisplayName(Slots[Index]).ToString().ToUpper();
				Slot.bActive = Combat.GetActiveSlot() == Slots[Index];
				Slot.EquipProgress = Slot.bActive && !bReady ? Combat.GetEquipProgress() : 1.0f;
			}

			const AValorWeaponBase* Weapon = Combat.GetEquippedWeapon();
			View.bHasGun = Weapon != nullptr;
			if (Weapon)
			{
				View.Magazine = Combat.GetDisplayedMagazineAmmo();
				View.Reserve = Combat.GetDisplayedReserveAmmo();
				View.MagazineSize = Weapon->GetWeaponConfig().MagazineSize;
				View.WeaponName = Combat.GetEquippedWeaponDisplayName().ToString().ToUpper();
			}
			else
			{
				View.WeaponName = Combat.GetSlotDisplayName(EValorWeaponSlot::Melee).ToString().ToUpper();
			}
			View.WeaponStatus = Weapon && Combat.IsReloading() ? TEXT("RELOADING") : (bReady ? TEXT("") : TEXT("EQUIPPING"));
		}

		void FillAbilities(const AValorPlayerState& PlayerState, const UValorAbilityCastComponent* Cast, FValorHUDView& View)
		{
			View.Agent = PlayerState.GetAgent();
			for (int32 Index = 0; View.Agent && Index < ValorAbilityRules::SlotCount; ++Index)
			{
				const EValorAbilitySlot Slot = static_cast<EValorAbilitySlot>(Index);
				const FValorAbilitySlotConfig& Config = View.Agent->GetSlot(Slot);
				const int32 Charges = PlayerState.GetAbilityCharges(Slot);
				const FValorAbilityRecharge* Recharge = Cast && Cast->GetRecharges().IsValidIndex(Index) ? &Cast->GetRecharges()[Index] : nullptr;

				FValorHUDAbilityView& Ability = View.Abilities[Index];
				Ability.Key = ValorHUDText::GetAbilityKeyLabel(Slot);
				Ability.Name = Config.DisplayName;
				Ability.bReady = Config.UltimatePointsRequired > 0 ? PlayerState.GetUltimatePoints() >= Config.UltimatePointsRequired : Charges > 0;
				Ability.bHeld = Cast && Cast->IsHandBusy() && Cast->GetEffectiveState().Slot == Slot;
				Ability.Amount = ValorHUDText::GetAbilityAmount(Config, Charges, PlayerState.GetUltimatePoints(), Recharge, Cast ? Cast->GetTime() : 0.0, Ability.Recharge);
			}
		}
	}

	FValorHUDView Build(const AValorPlayerController& Controller, bool bScoreboard, bool bAbilityMap)
	{
		FValorHUDView View;
		const UWorld* World = Controller.GetWorld();
		const AValorGameState* GameState = World ? World->GetGameState<AValorGameState>() : nullptr;
		const AValorPlayerState* PlayerState = Controller.GetPlayerState<AValorPlayerState>();
		const AValorCharacter* Character = Cast<AValorCharacter>(Controller.GetPawn());

		FValorHUDWindowState Windows;
		Windows.bAlive = Character && Character->IsAlive();
		Windows.bSettings = Controller.IsSettingsOpen();
		Windows.bAgentSelect = Controller.IsAgentSelectOpen();
		Windows.bBuyMenu = Controller.IsBuyMenuOpen();
		Windows.bScoreboard = bScoreboard;
		Windows.bAbilityMap = bAbilityMap;
		ApplyVisibility(Windows, View);

		if (GameState)
		{
			FillMatch(*GameState, PlayerState, View);
		}
		if (PlayerState)
		{
			View.Record = FString::Printf(TEXT("K %d   D %d   A %d"), PlayerState->GetKills(), PlayerState->GetDeaths(), PlayerState->GetAssists());
			View.Credits = PlayerState->GetCredits();
		}
		if (Character)
		{
			if (const UValorCombatAttributeSet* Attributes = Character->GetCombatAttributeSet())
			{
				View.Health = FMath::CeilToInt(Attributes->GetHealth());
				View.MaxHealth = FMath::CeilToInt(Attributes->GetMaxHealth());
				View.Shield = FMath::CeilToInt(Attributes->GetShield());
				View.MaxShield = FMath::CeilToInt(Attributes->GetMaxShield());
			}
			if (const UValorCombatComponent* Combat = Character->GetCombatComponent())
			{
				FillWeapons(*Combat, View);
			}
			if (PlayerState && View.bUsesRounds)
			{
				FillAbilities(*PlayerState, Character->GetAbilityCastComponent(), View);
			}
		}
		return View;
	}
}

namespace ValorHUDText
{
	FString FormatTime(float Seconds)
	{
		const int32 Total = FMath::CeilToInt(FMath::Max(Seconds, 0.0f));
		return FString::Printf(TEXT("%d:%02d"), Total / 60, Total % 60);
	}

	bool IsTimeLow(const AValorGameState& GameState)
	{
		const float TimeRemaining = GameState.GetPhaseTimeRemaining();
		return GameState.GetRoundPhase() == EValorRoundPhase::SpikePlanted
			|| (GameState.GetRoundPhase() == EValorRoundPhase::Combat && TimeRemaining >= 0.0f && TimeRemaining <= 10.0f);
	}

	FString GetPhaseText(const AValorGameState& GameState, EValorTeam LocalTeam)
	{
		FString Text;
		switch (GameState.GetRoundPhase())
		{
		case EValorRoundPhase::WaitingToStart: Text = TEXT("WAITING FOR PLAYERS"); break;
		case EValorRoundPhase::AgentSelect: Text = TEXT("AGENT SELECT"); break;
		case EValorRoundPhase::BuyPhase:
		{
			// 사격장(8-6)은 끝나지 않는 구매 단계.
			const FString ShopKey = ValorKeyBindingRules::GetKeyLabel(UValorUserSettings::Get().GetKey(EValorKeyAction::BuyMenu));
			Text = GameState.IsPracticeRange()
				? FString::Printf(TEXT("PRACTICE RANGE  |  SHOP (%s)"), *ShopKey)
				: FString::Printf(TEXT("ROUND %d  |  BUY PHASE (%s)"), GameState.GetRoundNumber(), *ShopKey);
			break;
		}
		case EValorRoundPhase::Combat:
		case EValorRoundPhase::RoundEnd: Text = FString::Printf(TEXT("ROUND %d"), GameState.GetRoundNumber()); break;
		case EValorRoundPhase::SpikePlanted:
		{
			const AValorSpike* Spike = AValorSpike::FindSpike(GameState.GetWorld());
			Text = FString::Printf(TEXT("ROUND %d  |  SPIKE PLANTED %s"), GameState.GetRoundNumber(), Spike ? *Spike->GetPlantedSiteName().ToString() : TEXT(""));
			break;
		}
		case EValorRoundPhase::MatchEnd: Text = TEXT("MATCH OVER"); break;
		default: break;
		}

		const EValorTeamSide LocalSide = GameState.GetSideOfTeam(LocalTeam);
		if (GameState.GetRoundNumber() > 0 && LocalSide != EValorTeamSide::None)
		{
			Text += LocalSide == EValorTeamSide::Attack ? TEXT("  |  ATTACK") : TEXT("  |  DEFENSE");
		}
		return Text;
	}

	FString GetLobbyText(const AValorGameState& GameState)
	{
		// 대기실(데디 서버 ?Lobby=1): 사람 수 / 시작에 필요한 수. 다 모이면 위 시간이 카운트다운이 된다.
		if (GameState.GetRoundPhase() != EValorRoundPhase::WaitingToStart || GameState.GetLobbyMinPlayers() <= 0)
		{
			return FString();
		}
		int32 Humans = 0;
		for (const APlayerState* Player : GameState.PlayerArray)
		{
			Humans += Player && !Player->IsABot() ? 1 : 0;
		}
		return FString::Printf(TEXT("LOBBY  |  %d / %d PLAYERS  |  %s  |  F10: SWITCH TEAM"), Humans, GameState.GetLobbyMinPlayers(),
			GameState.GetPhaseTimeRemaining() >= 0.0f ? TEXT("MATCH STARTS SOON") : TEXT("WAITING FOR PLAYERS TO JOIN"));
	}

	FString GetAbilityKeyLabel(EValorAbilitySlot Slot)
	{
		static const EValorKeyAction Actions[] = {EValorKeyAction::Ability1, EValorKeyAction::Ability2, EValorKeyAction::Signature, EValorKeyAction::Ultimate};
		return ValorKeyBindingRules::GetKeyLabel(UValorUserSettings::Get().GetKey(Actions[static_cast<int32>(Slot)]));
	}

	FString GetAbilityAmount(const FValorAbilitySlotConfig& Config, int32 Charges, int32 UltimatePoints, const FValorAbilityRecharge* Recharge, double Now, float& OutRecharge)
	{
		OutRecharge = 0.0f;
		if (Recharge && ValorAbilityCastRules::NeedsRecharge(Config, Charges))
		{
			const double Remaining = Recharge->EndServerTime - Now;
			if (Remaining > 0.0)
			{
				OutRecharge = Config.RechargeSeconds > 0.0f ? FMath::Clamp(1.0f - static_cast<float>(Remaining / Config.RechargeSeconds), 0.0f, 1.0f) : 0.0f;
				return FString::Printf(TEXT("%ds"), FMath::CeilToInt32(Remaining));
			}
			if (Config.RechargeKills > 0)
			{
				OutRecharge = FMath::Clamp(static_cast<float>(Recharge->Kills) / Config.RechargeKills, 0.0f, 1.0f);
				return FString::Printf(TEXT("%d/%d KILLS"), Recharge->Kills, Config.RechargeKills);
			}
		}
		return Config.UltimatePointsRequired > 0
			? FString::Printf(TEXT("%d/%d"), UltimatePoints, Config.UltimatePointsRequired)
			: FString::Printf(TEXT("x%d"), Charges);
	}

	FString GetKillTag(const FValorKillFeedEntry& Entry, const FString& WeaponName)
	{
		FString Tag = WeaponName.ToUpper();
		if (Entry.bHeadshot)
		{
			Tag += Tag.IsEmpty() ? TEXT("HEADSHOT") : TEXT(" + HEADSHOT");
		}
		if (Entry.bWallbang)
		{
			Tag += Tag.IsEmpty() ? TEXT("WALLBANG") : TEXT(" + WALLBANG");
		}
		return Tag;
	}
}
