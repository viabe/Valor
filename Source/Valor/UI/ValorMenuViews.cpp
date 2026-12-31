#include "UI/ValorMenuViews.h"

#include "AbilitySystem/Attributes/ValorCombatAttributeSet.h"
#include "AbilitySystem/ValorAgentTypes.h"
#include "AbilitySystemComponent.h"
#include "Components/ValorCombatComponent.h"
#include "Engine/World.h"
#include "Player/ValorPlayerController.h"
#include "Player/ValorPlayerState.h"
#include "Settings/ValorUserSettings.h"
#include "UI/ValorHUDView.h"
#include "ValorCharacter.h"
#include "ValorGameState.h"
#include "ValorMatchSummary.h"
#include "Weapons/ValorWeaponBase.h"

bool FValorShopItemView::operator==(const FValorShopItemView& Other) const
{
	return Name == Other.Name && Cost == Other.Cost && Action == Other.Action && bOwned == Other.bOwned && bAffordable == Other.bAffordable && bSellable == Other.bSellable;
}

bool FValorScoreboardRowView::operator==(const FValorScoreboardRowView& Other) const
{
	return Name == Other.Name && Agent == Other.Agent && Tag == Other.Tag && Ultimate == Other.Ultimate && bUltimateReady == Other.bUltimateReady && Credits == Other.Credits
		&& Score == Other.Score && Kills == Other.Kills && Deaths == Other.Deaths && Assists == Other.Assists && bAlly == Other.bAlly && bLocal == Other.bLocal
		&& bDimmed == Other.bDimmed && bDisconnected == Other.bDisconnected;
}

bool FValorAgentCardView::operator==(const FValorAgentCardView& Other) const
{
	return Agent == Other.Agent && Name == Other.Name && Role == Other.Role && Color == Other.Color && Abilities == Other.Abilities && Status == Other.Status
		&& bMine == Other.bMine && bTaken == Other.bTaken && Action == Other.Action;
}

namespace ValorMenuViews
{
	const TCHAR* GetCategoryLabel(EValorWeaponCategory Category)
	{
		switch (Category)
		{
		case EValorWeaponCategory::Sidearm: return TEXT("SIDEARMS");
		case EValorWeaponCategory::SMG: return TEXT("SMGS");
		case EValorWeaponCategory::Shotgun: return TEXT("SHOTGUNS");
		case EValorWeaponCategory::Rifle: return TEXT("RIFLES");
		case EValorWeaponCategory::Sniper: return TEXT("SNIPERS");
		case EValorWeaponCategory::Heavy: return TEXT("HEAVIES");
		default: return TEXT("");
		}
	}

	bool BuildShop(const AValorPlayerController& Controller, FValorShopView& OutView)
	{
		OutView = FValorShopView();
		const UWorld* World = Controller.GetWorld();
		const AValorGameState* GameState = World ? World->GetGameState<AValorGameState>() : nullptr;
		const AValorPlayerState* PlayerState = Controller.GetPlayerState<AValorPlayerState>();
		const AValorCharacter* Character = Cast<AValorCharacter>(Controller.GetPawn());
		const UValorCombatComponent* Combat = Character ? Character->GetCombatComponent() : nullptr;
		if (!Controller.IsBuyMenuOpen() || !GameState || !PlayerState || !Combat)
		{
			return false;
		}

		const int32 Credits = PlayerState->GetCredits();
		OutView.Credits = Credits;
		OutView.Timer = ValorHUDText::FormatTime(GameState->GetPhaseTimeRemaining());
		OutView.CloseKey = ValorKeyBindingRules::GetKeyLabel(UValorUserSettings::Get().GetKey(EValorKeyAction::BuyMenu));

		auto MakeItem = [Credits](const FString& Name, int32 Cost, bool bOwned, bool bSellable, const FString& Action)
		{
			FValorShopItemView Item;
			Item.Name = Name.ToUpper();
			Item.Action = Action;
			Item.bOwned = bOwned;
			Item.bSellable = bSellable;
			Item.bAffordable = Credits >= Cost;
			Item.Cost = bSellable ? FString::Printf(TEXT("SELL  %d"), Cost) : (bOwned ? FString(TEXT("OWNED")) : FString::FromInt(Cost));
			return Item;
		};

		// 총: 상점에 있는 분류만, 발로란트 순서.
		const TArray<FValorShopWeaponEntry>& Weapons = GameState->GetShopWeapons();
		for (const EValorWeaponCategory Category : {EValorWeaponCategory::Sidearm, EValorWeaponCategory::SMG, EValorWeaponCategory::Shotgun, EValorWeaponCategory::Rifle, EValorWeaponCategory::Sniper, EValorWeaponCategory::Heavy})
		{
			FValorShopColumnView Column;
			Column.Title = GetCategoryLabel(Category);
			for (int32 Index = 0; Index < Weapons.Num(); ++Index)
			{
				const FValorShopWeaponEntry& Entry = Weapons[Index];
				if (Entry.Category != Category)
				{
					continue;
				}
				const EValorWeaponSlot Slot = Category == EValorWeaponCategory::Sidearm ? EValorWeaponSlot::Secondary : EValorWeaponSlot::Primary;
				const AValorWeaponBase* Held = Combat->GetWeaponInSlot(Slot);
				const bool bOwned = Held && Held->GetClass() == Entry.WeaponClass;
				const bool bSellable = bOwned && PlayerState->HasPurchasedWeaponThisRound(Entry.WeaponClass);
				Column.Items.Add(MakeItem(Entry.DisplayName, Entry.Cost, bOwned, bSellable, FString::Printf(TEXT("BuyWeapon_%d"), Index)));
			}
			if (Column.Items.Num() > 0)
			{
				OutView.Columns.Add(MoveTemp(Column));
			}
		}

		// 실드.
		{
			const UAbilitySystemComponent* AbilitySystem = Character->GetAbilitySystemComponent();
			const float CurrentShield = AbilitySystem ? AbilitySystem->GetNumericAttribute(UValorCombatAttributeSet::GetShieldAttribute()) : 0.0f;
			FValorShopColumnView Column;
			Column.Title = TEXT("SHIELDS");
			const TArray<FValorShieldOffer>& Shields = GameState->GetShopShields();
			for (int32 Index = 0; Index < Shields.Num(); ++Index)
			{
				const bool bSellable = PlayerState->HasPurchasedShieldThisRound(Index);
				const bool bOwned = bSellable || CurrentShield >= Shields[Index].ShieldAmount;
				Column.Items.Add(MakeItem(FString::Printf(TEXT("%s %.0f"), *Shields[Index].DisplayName, Shields[Index].ShieldAmount), Shields[Index].Cost, bOwned, bSellable,
					FString::Printf(TEXT("BuyShield_%d"), Index)));
			}
			OutView.Columns.Add(MoveTemp(Column));
		}

		// 요원 스킬(값이 있는 칸만). 가득 차면 보유, 이번 라운드에 산 충전이 있으면 되팔기.
		if (const UValorAgentDefinition* Agent = PlayerState->GetAgent())
		{
			static const EValorKeyAction SlotKeys[] = {EValorKeyAction::Ability1, EValorKeyAction::Ability2, EValorKeyAction::Signature, EValorKeyAction::Ultimate};
			FValorShopColumnView Column;
			Column.Title = TEXT("ABILITIES");
			for (int32 SlotIndex = 0; SlotIndex < ValorAbilityRules::SlotCount; ++SlotIndex)
			{
				const EValorAbilitySlot Slot = static_cast<EValorAbilitySlot>(SlotIndex);
				const FValorAbilitySlotConfig& Config = Agent->GetSlot(Slot);
				if (Config.Cost <= 0)
				{
					continue;
				}
				const int32 Charges = PlayerState->GetAbilityCharges(Slot);
				const bool bFull = Charges >= Config.MaxCharges;
				const FString Name = FString::Printf(TEXT("%s  %s  %d/%d"), *ValorKeyBindingRules::GetKeyLabel(UValorUserSettings::Get().GetKey(SlotKeys[SlotIndex])),
					*Config.DisplayName.ToString(), Charges, Config.MaxCharges);
				Column.Items.Add(MakeItem(Name, Config.Cost, bFull, PlayerState->HasPurchasedAbilityThisRound(Slot), FString::Printf(TEXT("BuyAbility_%d"), SlotIndex)));
			}
			if (Column.Items.Num() > 0)
			{
				OutView.Columns.Add(MoveTemp(Column));
			}
		}
		return true;
	}

	bool BuildScoreboard(const AValorPlayerController& Controller, FValorScoreboardView& OutView)
	{
		OutView = FValorScoreboardView();
		const UWorld* World = Controller.GetWorld();
		const AValorGameState* GameState = World ? World->GetGameState<AValorGameState>() : nullptr;
		if (!GameState)
		{
			return false;
		}

		const bool bRounds = GameState->UsesRounds();
		const bool bMatchEnd = bRounds && GameState->GetRoundPhase() == EValorRoundPhase::MatchEnd;
		const AValorPlayerState* LocalState = Controller.GetPlayerState<AValorPlayerState>();
		const EValorTeam LocalTeam = LocalState && LocalState->GetTeam() != EValorTeam::None ? LocalState->GetTeam() : EValorTeam::TeamA;
		const EValorTeam EnemyTeam = ValorTeams::GetOpposingTeam(LocalTeam);
		const int32 RoundsPlayed = FMath::Max(1, GameState->GetRoundNumber());

		OutView.bUsesRounds = bRounds;
		OutView.Round = GameState->GetRoundNumber();
		OutView.AllyScore = GameState->GetTeamScore(LocalTeam);
		OutView.EnemyScore = GameState->GetTeamScore(EnemyTeam);
		OutView.ScoreLabel = bRounds ? TEXT("ACS") : TEXT("SCORE");

		if (bRounds)
		{
			const TArray<FValorRoundRecord>& History = GameState->GetRoundHistory();
			for (int32 Index = 0; Index < History.Num(); ++Index)
			{
				FValorRoundCellView Cell;
				Cell.Reason = FString::Chr(ValorMatchSummary::GetReasonIcon(History[Index].Reason));
				Cell.bAllyWon = History[Index].Winner == LocalTeam;
				Cell.bSideSwitch = Index > 0 && History[Index].AttackingTeam != History[Index - 1].AttackingTeam;
				OutView.History.Add(Cell);
			}
		}

		auto UltimateText = [](const UValorAgentDefinition* Agent, int32 Points, bool& bOutReady)
		{
			const int32 Required = Agent ? Agent->Ultimate.UltimatePointsRequired : 0;
			bOutReady = Required > 0 && Points >= Required;
			return Required <= 0 ? FString() : (bOutReady ? FString(TEXT("READY")) : FString::Printf(TEXT("%d/%d"), Points, Required));
		};

		// 사람마다 한 줄. 전투 점수 순으로 정렬하려고 원래 점수도 같이 모은다.
		TArray<TPair<int32, FValorScoreboardRowView>> Allies;
		TArray<TPair<int32, FValorScoreboardRowView>> Enemies;
		for (const APlayerState* Base : GameState->PlayerArray)
		{
			const AValorPlayerState* Row = Cast<AValorPlayerState>(Base);
			if (!Row)
			{
				continue;
			}
			FValorScoreboardRowView View;
			View.bAlly = !bRounds || Row->GetTeam() != EnemyTeam;
			View.bLocal = Row == LocalState;
			const AValorCharacter* RowCharacter = Cast<AValorCharacter>(Row->GetPawn());
			View.bDimmed = bRounds && !(RowCharacter && RowCharacter->IsAlive());
			View.Name = Row->GetPlayerName().Left(20);
			const UValorAgentDefinition* Agent = Row->GetAgent();
			View.Agent = Agent ? Agent->DisplayName.ToString() : FString();
			if (bMatchEnd && !GameState->GetMatchMvpName().IsEmpty() && Row->GetPlayerName() == GameState->GetMatchMvpName())
			{
				View.Tag = TEXT("MATCH MVP");
			}
			else if (bMatchEnd && !GameState->GetTeamMvpName().IsEmpty() && Row->GetPlayerName() == GameState->GetTeamMvpName())
			{
				View.Tag = TEXT("TEAM MVP");
			}
			else if (Controller.IsChatMuted(Row->GetPlayerName()) || Controller.IsPingMuted(Row->GetPlayerName()))
			{
				View.Tag = TEXT("MUTED");
			}
			View.Ultimate = UltimateText(Agent, Row->GetUltimatePoints(), View.bUltimateReady);
			// 크레딧은 아군만(상대 경제는 보여 주지 않는다).
			View.Credits = View.bAlly && bRounds ? FString::FromInt(Row->GetCredits()) : FString(TEXT("-"));
			View.Score = bRounds ? ValorScoreRules::ComputeAverageCombatScore(Row->GetCombatScore(), RoundsPlayed) : Row->GetCombatScore();
			View.Kills = Row->GetKills();
			View.Deaths = Row->GetDeaths();
			View.Assists = Row->GetAssists();
			(View.bAlly ? Allies : Enemies).Emplace(Row->GetCombatScore(), MoveTemp(View));
		}
		auto ByScore = [](const TPair<int32, FValorScoreboardRowView>& A, const TPair<int32, FValorScoreboardRowView>& B) { return A.Key > B.Key; };
		Allies.StableSort(ByScore);
		Enemies.StableSort(ByScore);
		for (TPair<int32, FValorScoreboardRowView>& Pair : Allies)
		{
			OutView.Allies.Add(MoveTemp(Pair.Value));
		}
		for (TPair<int32, FValorScoreboardRowView>& Pair : Enemies)
		{
			OutView.Enemies.Add(MoveTemp(Pair.Value));
		}

		// 경기 중에 나가 자리가 남아 있는 사람(7-7): 팀 줄 아래, 흐리게.
		if (bRounds)
		{
			for (const FValorDisconnectedPlayerView& Left : GameState->GetDisconnectedPlayers())
			{
				FValorScoreboardRowView View;
				View.bAlly = Left.Team != EnemyTeam;
				View.bDimmed = true;
				View.bDisconnected = true;
				View.Name = Left.PlayerName.Left(20);
				const UValorAgentDefinition* Agent = Left.AgentClass ? Left.AgentClass->GetDefaultObject<UValorAgentDefinition>() : nullptr;
				View.Agent = Agent ? Agent->DisplayName.ToString() : FString();
				View.Tag = TEXT("DISCONNECTED");
				View.Ultimate = UltimateText(Agent, Left.UltimatePoints, View.bUltimateReady);
				View.Credits = View.bAlly ? FString::FromInt(Left.Credits) : FString(TEXT("-"));
				View.Score = ValorScoreRules::ComputeAverageCombatScore(Left.CombatScore, RoundsPlayed);
				View.Kills = Left.Kills;
				View.Deaths = Left.Deaths;
				View.Assists = Left.Assists;
				(View.bAlly ? OutView.Allies : OutView.Enemies).Add(MoveTemp(View));
			}
		}
		return true;
	}

	bool BuildAgentSelect(const AValorPlayerController& Controller, FValorAgentSelectView& OutView)
	{
		OutView = FValorAgentSelectView();
		const UWorld* World = Controller.GetWorld();
		const AValorGameState* GameState = World ? World->GetGameState<AValorGameState>() : nullptr;
		const AValorPlayerState* PlayerState = Controller.GetPlayerState<AValorPlayerState>();
		if (!Controller.IsAgentSelectOpen() || !GameState || !PlayerState)
		{
			return false;
		}

		const EValorTeam LocalTeam = PlayerState->GetTeam();
		OutView.Timer = ValorHUDText::FormatTime(GameState->GetPhaseTimeRemaining());
		OutView.bLocked = PlayerState->IsAgentLocked();

		// 같은 팀이 확정한 요원과 확정한 사람.
		TMap<const UClass*, FString> LockedByTeam;
		for (const APlayerState* Base : GameState->PlayerArray)
		{
			const AValorPlayerState* Other = Cast<AValorPlayerState>(Base);
			if (Other && Other != PlayerState && Other->GetTeam() == LocalTeam && Other->IsAgentLocked() && Other->GetAgentClass())
			{
				LockedByTeam.Add(Other->GetAgentClass(), Other->GetPlayerName());
			}
		}

		static const TCHAR* const SlotKeys[] = {TEXT("C"), TEXT("Q"), TEXT("E"), TEXT("X")};
		const TArray<TSubclassOf<UValorAgentDefinition>>& Roster = GameState->GetAgentRoster();
		for (int32 Index = 0; Index < Roster.Num(); ++Index)
		{
			const UValorAgentDefinition* Agent = Roster[Index] ? Roster[Index]->GetDefaultObject<UValorAgentDefinition>() : nullptr;
			if (!Agent)
			{
				continue;
			}
			FValorAgentCardView Card;
			Card.Agent = Agent;
			Card.Name = Agent->DisplayName.ToString().ToUpper();
			Card.Role = Agent->Role.ToString().ToUpper();
			Card.Color = Agent->Color;
			for (int32 SlotIndex = 0; SlotIndex < ValorAbilityRules::SlotCount; ++SlotIndex)
			{
				Card.Abilities.Add(FString::Printf(TEXT("%s  %s"), SlotKeys[SlotIndex], *Agent->GetSlot(static_cast<EValorAbilitySlot>(SlotIndex)).DisplayName.ToString()));
			}
			Card.bMine = PlayerState->GetAgentClass() == Roster[Index];
			const FString* TakenBy = LockedByTeam.Find(Roster[Index].Get());
			Card.bTaken = TakenBy != nullptr;
			if (TakenBy)
			{
				Card.Status = FString::Printf(TEXT("TAKEN: %s"), **TakenBy);
			}
			else if (Card.bMine)
			{
				Card.Status = OutView.bLocked ? TEXT("LOCKED") : TEXT("SELECTED");
			}
			if (!Card.bTaken && !OutView.bLocked)
			{
				Card.Action = FString::Printf(TEXT("SelectAgent_%d"), Index);
			}
			OutView.Cards.Add(MoveTemp(Card));
		}

		OutView.bCanLock = PlayerState->GetAgentClass() && !OutView.bLocked && !LockedByTeam.Contains(PlayerState->GetAgentClass().Get());

		for (const APlayerState* Base : GameState->PlayerArray)
		{
			const AValorPlayerState* Other = Cast<AValorPlayerState>(Base);
			if (!Other || Other->GetTeam() != LocalTeam)
			{
				continue;
			}
			FValorAgentTeamRowView Row;
			Row.Name = Other->GetPlayerName();
			Row.Agent = Other->GetAgent() ? Other->GetAgent()->DisplayName.ToString() : TEXT("-");
			Row.bLocked = Other->IsAgentLocked();
			Row.bLocal = Other == PlayerState;
			OutView.Team.Add(MoveTemp(Row));
		}
		return true;
	}
}
