#include "AbilitySystem/Abilities/ValorAgentAbility.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystem/ValorGameplayTags.h"
#include "Components/ValorAbilityCastComponent.h"
#include "Player/ValorPlayerState.h"
#include "ValorCharacter.h"

UValorAgentAbility::UValorAgentAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	NetSecurityPolicy = EGameplayAbilityNetSecurityPolicy::ServerOnly;
	ActivationBlockedTags.AddTag(ValorGameplayTags::State_Dead);
}

EValorAbilitySlot UValorAgentAbility::GetSlotFromSpec(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo) const
{
	const UAbilitySystemComponent* AbilitySystem = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	const FGameplayAbilitySpec* Spec = AbilitySystem ? AbilitySystem->FindAbilitySpecFromHandle(Handle) : nullptr;
	const int32 SlotIndex = Spec ? Spec->InputID - InputIdBase : 0;
	return static_cast<EValorAbilitySlot>(FMath::Clamp(SlotIndex, 0, ValorAbilityRules::SlotCount - 1));
}

AValorCharacter* UValorAgentAbility::GetValorCharacter() const
{
	return Cast<AValorCharacter>(GetAvatarActorFromActorInfo());
}

AValorPlayerState* UValorAgentAbility::GetValorPlayerState(const FGameplayAbilityActorInfo* ActorInfo) const
{
	const APawn* Pawn = ActorInfo ? Cast<APawn>(ActorInfo->AvatarActor.Get()) : nullptr;
	return Pawn ? Pawn->GetPlayerState<AValorPlayerState>() : nullptr;
}

bool UValorAgentAbility::BuildPreview(const UWorld& World, const FValorAbilityCast& InCast, FValorAbilityPreview& OutPreview) const
{
	OutPreview.RadiusCm = CastConfig.PreviewRadiusCm;
	OutPreview.bValid = InCast.bValid;
	if (CastConfig.Mode == EValorAbilityCastMode::AimPoint && InCast.Points.Num() > 0)
	{
		OutPreview.Location = InCast.Points[0];
		return true;
	}
	if (CastConfig.Mode == EValorAbilityCastMode::Distance)
	{
		OutPreview.Location = InCast.EyeLocation + (InCast.Aim.Vector() * CastConfig.GetRange(InCast.Amount));
		OutPreview.bSphere = true;
		return true;
	}
	return false;
}

bool UValorAgentAbility::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	const AValorCharacter* Character = ActorInfo ? Cast<AValorCharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	const UValorAbilityCastComponent* CastComponent = Character ? Character->GetAbilityCastComponent() : nullptr;
	return CastComponent && CastComponent->HasPendingCast(GetSlotFromSpec(Handle, ActorInfo))
		&& Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags);
}

bool UValorAgentAbility::CheckCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags) const
{
	const AValorPlayerState* PlayerState = GetValorPlayerState(ActorInfo);
	const UValorAgentDefinition* Agent = PlayerState ? PlayerState->GetAgent() : nullptr;
	if (!Agent)
	{
		return false;
	}

	const EValorAbilitySlot Slot = GetSlotFromSpec(Handle, ActorInfo);
	const FValorAbilitySlotConfig& Config = Agent->GetSlot(Slot);
	if (Config.UltimatePointsRequired > 0)
	{
		return PlayerState->GetUltimatePoints() >= Config.UltimatePointsRequired;
	}
	return PlayerState->GetAbilityCharges(Slot) >= GetChargeCost(ActorInfo);
}

int32 UValorAgentAbility::GetChargeCost(const FGameplayAbilityActorInfo* ActorInfo) const
{
	const AValorCharacter* Character = ActorInfo ? Cast<AValorCharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	const UValorAbilityCastComponent* CastComponent = Character ? Character->GetAbilityCastComponent() : nullptr;
	return ValorAbilityCastRules::GetChargeCost(CastConfig, CastComponent ? CastComponent->GetPendingCast().Points.Num() : 1);
}

void UValorAgentAbility::ApplyCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) const
{
	// 충전·포인트는 서버만 바꾼다(클라에는 복제로 따라온다).
	AValorPlayerState* PlayerState = GetValorPlayerState(ActorInfo);
	const UValorAgentDefinition* Agent = PlayerState ? PlayerState->GetAgent() : nullptr;
	if (!Agent || !PlayerState->HasAuthority())
	{
		return;
	}

	const EValorAbilitySlot Slot = GetSlotFromSpec(Handle, ActorInfo);
	if (Agent->GetSlot(Slot).UltimatePointsRequired > 0)
	{
		PlayerState->SetUltimatePoints(0);
	}
	else
	{
		PlayerState->SetAbilityCharges(Slot, PlayerState->GetAbilityCharges(Slot) - GetChargeCost(ActorInfo));
	}
}

void UValorAgentAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	AValorCharacter* Character = GetValorCharacter();
	const UValorAbilityCastComponent* CastComponent = Character ? Character->GetAbilityCastComponent() : nullptr;
	if (CastComponent && Character->HasAuthority())
	{
		ActivateAgentAbility(*Character, CastComponent->GetPendingCast());
	}
	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}
