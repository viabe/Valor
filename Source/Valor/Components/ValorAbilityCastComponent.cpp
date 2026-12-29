#include "Components/ValorAbilityCastComponent.h"

#include "AbilitySystem/Abilities/ValorAgentAbility.h"
#include "AbilitySystemComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/ValorCombatComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "Player/ValorPlayerController.h"
#include "Player/ValorPlayerState.h"
#include "TimerManager.h"
#include "ValorCharacter.h"
#include "ValorGameState.h"
#include "Weapons/ValorInventoryTypes.h"
#include "World/ValorAbilityVisuals.h"
#include "World/ValorSpike.h"

namespace
{
	// 클라가 주장하는 시각을 되돌려 받아들이는 한도(초). 발사·무기 교체와 같은 값.
	constexpr float MaxRequestRewindSeconds = 0.25f;

	// 지도에서 이 거리(cm) 안을 다시 누르면 새 자리가 아니라 고른 자리를 뺀 것으로 본다.
	constexpr double MapPointToggleRadiusCm = 250.0;
}

UValorAbilityCastComponent::UValorAbilityCastComponent()
{
	SetIsReplicatedByDefault(true);
	// 스킬을 들고 있는 소유 클라에서만 켠다(거리 조절·미리보기).
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	Recharges.SetNum(ValorAbilityRules::SlotCount);
}

void UValorAbilityCastComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UValorAbilityCastComponent, HandState);
	DOREPLIFETIME_CONDITION(UValorAbilityCastComponent, Recharges, COND_OwnerOnly);
}

void UValorAbilityCastComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	HidePreview();
	Super::EndPlay(EndPlayReason);
}

AValorCharacter* UValorAbilityCastComponent::GetValorCharacter() const
{
	return Cast<AValorCharacter>(GetOwner());
}

AValorPlayerState* UValorAbilityCastComponent::GetValorPlayerState() const
{
	const AValorCharacter* Character = GetValorCharacter();
	return Character ? Character->GetPlayerState<AValorPlayerState>() : nullptr;
}

bool UValorAbilityCastComponent::IsLocal() const
{
	const AValorCharacter* Character = GetValorCharacter();
	return Character && Character->IsLocallyControlled();
}

bool UValorAbilityCastComponent::IsPredictingOwner() const
{
	return IsLocal() && !GetOwner()->HasAuthority();
}

double UValorAbilityCastComponent::GetTime() const
{
	const AValorCharacter* Character = GetValorCharacter();
	return Character && Character->GetCombatComponent() ? Character->GetCombatComponent()->GetSynchronizedTime() : 0.0;
}

const FValorAbilityHandState& UValorAbilityCastComponent::GetEffectiveState() const
{
	return IsPredictingOwner() ? LocalState : HandState;
}

bool UValorAbilityCastComponent::IsHandBusy() const
{
	return ValorAbilityCastRules::IsHandBusy(GetEffectiveState(), GetTime());
}

double UValorAbilityCastComponent::GetHandFreeTime() const
{
	return ValorAbilityCastRules::GetHandFreeTime(GetEffectiveState(), GetTime());
}

bool UValorAbilityCastComponent::IsCasting() const
{
	return GetEffectiveState().Phase == EValorAbilityHandPhase::Casting && IsHandBusy();
}

bool UValorAbilityCastComponent::IsRooted() const
{
	const UValorAgentAbility* Ability = IsCasting() ? GetActiveAbility() : nullptr;
	return Ability && Ability->GetCastConfig().bRootWhileCasting;
}

const UValorAgentAbility* UValorAbilityCastComponent::GetAbilityForSlot(EValorAbilitySlot Slot) const
{
	// PlayerState가 아니라 캐릭터의 요원을 본다: 캐릭터와 함께 복제되어 다른 클라에서도 항상 있다.
	const AValorCharacter* Character = GetValorCharacter();
	const UValorAgentDefinition* Agent = Character && Character->GetAgentClass() ? Character->GetAgentClass()->GetDefaultObject<UValorAgentDefinition>() : nullptr;
	const TSubclassOf<UValorAgentAbility> AbilityClass = Agent ? Agent->GetSlot(Slot).AbilityClass : nullptr;
	return AbilityClass ? AbilityClass->GetDefaultObject<UValorAgentAbility>() : nullptr;
}

const UValorAgentAbility* UValorAbilityCastComponent::GetActiveAbility() const
{
	const FValorAbilityHandState& State = GetEffectiveState();
	return State.Phase == EValorAbilityHandPhase::None ? nullptr : GetAbilityForSlot(State.Slot);
}

bool UValorAbilityCastComponent::HasCharge(EValorAbilitySlot Slot) const
{
	const AValorPlayerState* PlayerState = GetValorPlayerState();
	const UValorAgentDefinition* Agent = PlayerState ? PlayerState->GetAgent() : nullptr;
	if (!Agent)
	{
		return false;
	}
	const FValorAbilitySlotConfig& Config = Agent->GetSlot(Slot);
	return Config.UltimatePointsRequired > 0 ? PlayerState->GetUltimatePoints() >= Config.UltimatePointsRequired : PlayerState->GetAbilityCharges(Slot) > 0;
}

bool UValorAbilityCastComponent::CanUseSlot(EValorAbilitySlot Slot) const
{
	const AValorCharacter* Character = GetValorCharacter();
	const UValorAgentAbility* Ability = GetAbilityForSlot(Slot);
	if (!Character || !Ability || !Character->IsAlive() || !HasCharge(Slot) || AValorSpike::IsCharacterUsingSpike(*Character))
	{
		return false;
	}
	const AValorGameState* GameState = GetWorld() ? GetWorld()->GetGameState<AValorGameState>() : nullptr;
	if (!GameState)
	{
		return true;
	}
	const EValorRoundPhase Phase = GameState->GetRoundPhase();
	return Phase != EValorRoundPhase::AgentSelect && Phase != EValorRoundPhase::MatchEnd
		&& (Phase != EValorRoundPhase::BuyPhase || !Ability->GetCastConfig().bBlockedInBuyPhase);
}

bool UValorAbilityCastComponent::IsReadyToCast() const
{
	const FValorAbilityHandState& State = GetEffectiveState();
	const UValorAgentAbility* Ability = GetActiveAbility();
	return Ability && State.Phase == EValorAbilityHandPhase::Equipped && GetTime() >= static_cast<double>(State.StartTime) + Ability->GetCastConfig().EquipSeconds;
}

bool UValorAbilityCastComponent::IsMapOpen() const
{
	const UValorAgentAbility* Ability = GetEffectiveState().Phase == EValorAbilityHandPhase::Equipped ? GetActiveAbility() : nullptr;
	return Ability && Ability->GetCastConfig().Mode == EValorAbilityCastMode::MapPoints;
}

// ======================================================================================
// 소유 클라 입력
// ======================================================================================

void UValorAbilityCastComponent::HandleAbilityKey(EValorAbilitySlot Slot)
{
	if (!IsLocal())
	{
		return;
	}

	const FValorAbilityHandState& State = GetEffectiveState();
	const UValorAgentAbility* Ability = GetAbilityForSlot(Slot);
	if (!Ability)
	{
		return;
	}

	if (IsCasting())
	{
		if (State.Slot == Slot && Ability->GetCastConfig().bKeyCancelsCast)
		{
			RequestHand(false, Slot);
		}
		return;
	}

	if (State.Phase == EValorAbilityHandPhase::Equipped && State.Slot == Slot)
	{
		// 거리를 맞추는 스킬은 같은 키가 "놓기"다. 나머지는 다시 누르면 내린다.
		if (Ability->GetCastConfig().Mode == EValorAbilityCastMode::Distance)
		{
			if (IsReadyToCast())
			{
				RequestCast(Slot, false);
			}
		}
		else
		{
			RequestHand(false, Slot);
		}
		return;
	}

	if (!CanUseSlot(Slot))
	{
		return;
	}
	if (Ability->GetCastConfig().Mode == EValorAbilityCastMode::Instant)
	{
		RequestCast(Slot, false);
		return;
	}
	RequestHand(true, Slot);
}

bool UValorAbilityCastComponent::HandlePrimaryInput(bool bPressed)
{
	if (!bPressed)
	{
		const bool bWasHeld = bPrimaryHeld;
		bPrimaryHeld = false;
		bPrimaryQueued = false;
		if (bLocalSteering)
		{
			bLocalSteering = false;
			ServerReleaseSteer();
		}
		const UValorAgentAbility* Ability = GetActiveAbility();
		if (bWasHeld && Ability && Ability->GetCastConfig().Mode == EValorAbilityCastMode::Charge && IsReadyToCast())
		{
			RequestCast(GetEffectiveState().Slot, false);
		}
		return false;
	}

	if (!IsLocal() || !IsHandBusy())
	{
		return false;
	}
	const UValorAgentAbility* Ability = GetActiveAbility();
	if (!Ability || IsCasting())
	{
		return true;
	}

	const EValorAbilityCastMode Mode = Ability->GetCastConfig().Mode;
	if (Mode == EValorAbilityCastMode::MapPoints)
	{
		FVector2D Location;
		const AValorPlayerController* Controller = Cast<AValorPlayerController>(GetValorCharacter()->GetController());
		if (Controller && Controller->GetAbilityMapCursor(Location))
		{
			SelectMapPoint(Location);
		}
		return true;
	}

	bPrimaryHeld = true;
	if (!IsReadyToCast())
	{
		bPrimaryQueued = true;
	}
	else if (Mode == EValorAbilityCastMode::Charge)
	{
		LocalAmount = 0.0f;
	}
	else if (Mode != EValorAbilityCastMode::Distance)
	{
		RequestCast(GetEffectiveState().Slot, false);
	}
	return true;
}

bool UValorAbilityCastComponent::HandleAlternateInput(bool bPressed)
{
	if (!bPressed)
	{
		bAlternateHeld = false;
		bAlternateQueued = false;
		return false;
	}

	if (!IsLocal() || !IsHandBusy())
	{
		return false;
	}
	const UValorAgentAbility* Ability = GetActiveAbility();
	if (!Ability || IsCasting())
	{
		return true;
	}

	const FValorAbilityCastConfig& Config = Ability->GetCastConfig();
	bAlternateHeld = true;
	if (Config.Mode == EValorAbilityCastMode::MapPoints)
	{
		ConfirmMapPoints();
	}
	else if (Config.Mode == EValorAbilityCastMode::Charge)
	{
		// 충전을 무르고 계속 들고 있는다.
		bPrimaryHeld = false;
		LocalAmount = 0.0f;
	}
	else if (Config.bHasAlternate && Config.Mode != EValorAbilityCastMode::Distance)
	{
		if (IsReadyToCast())
		{
			RequestCast(GetEffectiveState().Slot, true);
		}
		else
		{
			bAlternateQueued = true;
		}
	}
	return true;
}

void UValorAbilityCastComponent::PutAwayAbility()
{
	const FValorAbilityHandState& State = GetEffectiveState();
	if (IsLocal() && State.Phase == EValorAbilityHandPhase::Equipped)
	{
		RequestHand(false, State.Slot);
	}
}

void UValorAbilityCastComponent::SelectMapPoint(const FVector2D& WorldLocation)
{
	const UValorAgentAbility* Ability = IsMapOpen() ? GetActiveAbility() : nullptr;
	const AValorPlayerState* PlayerState = GetValorPlayerState();
	if (!Ability || !PlayerState)
	{
		return;
	}

	const FValorAbilityCastConfig& Config = Ability->GetCastConfig();
	const int32 Existing = LocalMapPoints.IndexOfByPredicate([&WorldLocation](const FVector2D& Point) { return FVector2D::Distance(Point, WorldLocation) <= MapPointToggleRadiusCm; });
	if (Config.MaxMapPoints > 1 && Existing != INDEX_NONE)
	{
		LocalMapPoints.RemoveAt(Existing);
		return;
	}

	// 쓸 수 없는 자리는 고를 수 없다. 고르게 두면 시전할 때 서버가 통째로 거부한다.
	if (!CanUseMapPoint(WorldLocation))
	{
		return;
	}

	if (Config.MaxMapPoints <= 1)
	{
		LocalMapPoints = {WorldLocation};
		ConfirmMapPoints();
		return;
	}
	if (LocalMapPoints.Num() < FMath::Min(Config.MaxMapPoints, PlayerState->GetAbilityCharges(GetEffectiveState().Slot)))
	{
		LocalMapPoints.Add(WorldLocation);
	}
}

bool UValorAbilityCastComponent::CanUseMapPoint(const FVector2D& WorldLocation) const
{
	const AValorCharacter* Character = GetValorCharacter();
	const UValorAgentAbility* Ability = GetActiveAbility();
	if (!Character || !Ability)
	{
		return false;
	}
	const FValorAbilityCastConfig& Config = Ability->GetCastConfig();
	const FVector Feet = Character->GetActorLocation() - FVector(0.0, 0.0, Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	FVector Ground;
	return (Config.MaxRangeCm <= 0.0f || FVector2D::Distance(WorldLocation, FVector2D(Feet)) <= Config.MaxRangeCm)
		&& ValorAbilityCastRules::ResolveMapGround(*GetWorld(), WorldLocation, Feet.Z, Config.bNeedsStandingRoom, Ground);
}

void UValorAbilityCastComponent::ConfirmMapPoints()
{
	if (IsMapOpen() && LocalMapPoints.Num() > 0 && IsReadyToCast())
	{
		RequestCast(GetEffectiveState().Slot, false);
	}
}

void UValorAbilityCastComponent::RequestHand(bool bHoldAbility, EValorAbilitySlot Slot)
{
	const float Now = static_cast<float>(GetTime());
	if (GetOwner()->HasAuthority())
	{
		ProcessHandRequest(bHoldAbility, Slot, Now);
		return;
	}

	++LocalRequestId;
	SetHandState(bHoldAbility ? EValorAbilityHandPhase::Equipped : EValorAbilityHandPhase::None, Slot, Now, Now);
	ServerSetHand(bHoldAbility, Slot, Now, LocalRequestId);
}

void UValorAbilityCastComponent::RequestCast(EValorAbilitySlot Slot, bool bAlternate)
{
	const AValorCharacter* Character = GetValorCharacter();
	const UValorAgentAbility* Ability = GetAbilityForSlot(Slot);
	const double Now = GetTime();
	if (!Character || !Ability || !CanUseSlot(Slot) || !ValorAbilityCastRules::CanCast(GetEffectiveState(), Ability->GetCastConfig(), Slot, Now))
	{
		return;
	}

	FValorAbilityCastRequest Request;
	Request.Slot = Slot;
	Request.bAlternate = bAlternate;
	Request.SetAmount(LocalAmount);
	Request.RequestTime = static_cast<float>(Now);
	Request.Aim = Character->GetViewRotation();
	for (const FVector2D& Point : LocalMapPoints)
	{
		Request.MapPoints.Add(FVector(Point, 0.0));
	}

	// 자리를 못 찾으면 보내지 않고 계속 들고 있는다(서버도 같은 이유로 거부한다).
	if (!ResolveCast(Request, *Ability, Request.Aim).bValid)
	{
		return;
	}

	bLocalSteering = Ability->GetCastConfig().Mode == EValorAbilityCastMode::Steer;
	if (GetOwner()->HasAuthority())
	{
		ProcessCast(Request);
		return;
	}

	Request.RequestId = ++LocalRequestId;
	SetHandState(EValorAbilityHandPhase::Casting, Slot, static_cast<float>(Now), static_cast<float>(Now) + Ability->GetCastConfig().CastSeconds);
	ServerCast(Request);
}

// ======================================================================================
// 서버
// ======================================================================================

void UValorAbilityCastComponent::ServerSetHand_Implementation(bool bHoldAbility, EValorAbilitySlot Slot, float RequestTime, uint8 RequestId)
{
	// 거부해도 번호는 올린다: 클라가 서버 상태로 돌아올 수 있어야 한다.
	HandState.AckedRequestId = RequestId;
	ProcessHandRequest(bHoldAbility, Slot, RequestTime);
}

void UValorAbilityCastComponent::ServerCast_Implementation(const FValorAbilityCastRequest& Request)
{
	HandState.AckedRequestId = Request.RequestId;
	ProcessCast(Request);
}

void UValorAbilityCastComponent::ServerReleaseSteer_Implementation()
{
	bServerSteering = false;
}

void UValorAbilityCastComponent::ProcessHandRequest(bool bHoldAbility, EValorAbilitySlot Slot, float RequestTime)
{
	const double Now = GetTime();
	const float Time = ValorInventory::ClampEquipRequestTime(RequestTime, Now, MaxRequestRewindSeconds);
	const UValorAgentAbility* Ability = GetAbilityForSlot(Slot);
	if (!Ability)
	{
		return;
	}

	if (bHoldAbility)
	{
		if (Ability->GetCastConfig().Mode != EValorAbilityCastMode::Instant && !IsCasting() && CanUseSlot(Slot))
		{
			SetHandState(EValorAbilityHandPhase::Equipped, Slot, Time, Time);
		}
		return;
	}

	if (HandState.Phase == EValorAbilityHandPhase::Equipped || (IsCasting() && HandState.Slot == Slot && Ability->GetCastConfig().bKeyCancelsCast))
	{
		ActiveCastSerial = 0;
		SetHandState(EValorAbilityHandPhase::None, Slot, Time, Time);
	}
}

void UValorAbilityCastComponent::ProcessCast(const FValorAbilityCastRequest& Request)
{
	AValorCharacter* Character = GetValorCharacter();
	UAbilitySystemComponent* AbilitySystem = Character ? Character->GetAbilitySystemComponent() : nullptr;
	const UValorAgentAbility* Ability = GetAbilityForSlot(Request.Slot);
	if (!AbilitySystem || !Ability || !CanUseSlot(Request.Slot))
	{
		return;
	}

	const FValorAbilityCastConfig& Config = Ability->GetCastConfig();
	const float Time = ValorInventory::ClampEquipRequestTime(Request.RequestTime, GetTime(), MaxRequestRewindSeconds);
	if (!ValorAbilityCastRules::CanCast(HandState, Config, Request.Slot, Time))
	{
		return;
	}

	const FRotator Aim = Character->GetCombatComponent() ? Character->GetCombatComponent()->SanitizeAimRotation(Request.Aim) : Character->GetViewRotation();
	PendingCast = ResolveCast(Request, *Ability, Aim);
	FGameplayAbilitySpec* Spec = PendingCast.bValid ? AbilitySystem->FindAbilitySpecFromInputID(UValorAgentAbility::InputIdBase + static_cast<int32>(Request.Slot)) : nullptr;
	if (!Spec)
	{
		return;
	}

	// 효과가 "내 시전이 아직 살아 있나"를 볼 수 있게 활성화 전에 번호와 손 상태를 정한다. 실패하면 되돌린다.
	const FValorAbilityHandState PreviousState = HandState;
	ActiveCastSerial = ++CastSerial;
	bServerSteering = Config.Mode == EValorAbilityCastMode::Steer;
	SetHandState(EValorAbilityHandPhase::Casting, Request.Slot, Time, Time + Config.CastSeconds);

	bHasPendingCast = true;
	const bool bActivated = AbilitySystem->TryActivateAbility(Spec->Handle);
	bHasPendingCast = false;
	if (!bActivated)
	{
		ActiveCastSerial = 0;
		bServerSteering = false;
		SetHandState(PreviousState.Phase, PreviousState.Slot, PreviousState.StartTime, PreviousState.EndTime);
		return;
	}
	StartRecharge(Request.Slot);
}

FValorAbilityCast UValorAbilityCastComponent::ResolveCast(const FValorAbilityCastRequest& Request, const UValorAgentAbility& Ability, const FRotator& Aim) const
{
	const AValorCharacter* Character = GetValorCharacter();
	const FValorAbilityCastConfig& Config = Ability.GetCastConfig();
	FValorAbilityCast Result;
	Result.Slot = Request.Slot;
	Result.bAlternate = Request.bAlternate && Config.bHasAlternate;
	Result.Amount = Request.GetAmount();
	Result.EyeLocation = Character->GetPawnViewLocation();
	Result.Aim = Aim;

	if (Config.Mode == EValorAbilityCastMode::AimPoint)
	{
		FVector Ground;
		Result.bValid = ValorAbilityCastRules::ResolveAimPoint(*GetWorld(), Result.EyeLocation, Aim.Vector(), Config.MaxRangeCm, Config.bNeedsStandingRoom, Ground);
		Result.Points.Add(Ground);
	}
	else if (Config.Mode == EValorAbilityCastMode::MapPoints)
	{
		const FVector Feet = Character->GetActorLocation() - FVector(0.0, 0.0, Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		Result.bValid = Request.MapPoints.Num() > 0 && Request.MapPoints.Num() <= Config.MaxMapPoints;
		for (int32 Index = 0; Result.bValid && Index < Request.MapPoints.Num(); ++Index)
		{
			const FVector2D Location(Request.MapPoints[Index]);
			FVector Ground;
			Result.bValid = (Config.MaxRangeCm <= 0.0f || FVector2D::Distance(Location, FVector2D(Feet)) <= Config.MaxRangeCm)
				&& ValorAbilityCastRules::ResolveMapGround(*GetWorld(), Location, Feet.Z, Config.bNeedsStandingRoom, Ground);
			Result.Points.Add(Ground);
		}
	}
	return Result;
}

void UValorAbilityCastComponent::StartRecharge(EValorAbilitySlot Slot)
{
	const AValorPlayerState* PlayerState = GetValorPlayerState();
	const UValorAgentDefinition* Agent = PlayerState ? PlayerState->GetAgent() : nullptr;
	const int32 Index = static_cast<int32>(Slot);
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	if (!Agent || Timers.IsTimerActive(RechargeTimers[Index]))
	{
		return;
	}

	const FValorAbilitySlotConfig& Config = Agent->GetSlot(Slot);
	const bool bNeeds = Config.RechargeSeconds > 0.0f && ValorAbilityCastRules::NeedsRecharge(Config, PlayerState->GetAbilityCharges(Slot));
	Recharges[Index].EndServerTime = bNeeds ? static_cast<float>(GetTime()) + Config.RechargeSeconds : 0.0f;
	if (bNeeds)
	{
		Timers.SetTimer(RechargeTimers[Index], FTimerDelegate::CreateUObject(this, &UValorAbilityCastComponent::HandleRechargeFinished, Index), Config.RechargeSeconds, false);
	}
}

void UValorAbilityCastComponent::HandleRechargeFinished(int32 SlotIndex)
{
	const EValorAbilitySlot Slot = static_cast<EValorAbilitySlot>(SlotIndex);
	AValorPlayerState* PlayerState = GetValorPlayerState();
	const UValorAgentDefinition* Agent = PlayerState ? PlayerState->GetAgent() : nullptr;
	const AValorCharacter* Character = GetValorCharacter();
	GetWorld()->GetTimerManager().ClearTimer(RechargeTimers[SlotIndex]);
	Recharges[SlotIndex].EndServerTime = 0.0f;
	if (!Agent || !Character || !Character->IsAlive())
	{
		return;
	}
	if (ValorAbilityCastRules::NeedsRecharge(Agent->GetSlot(Slot), PlayerState->GetAbilityCharges(Slot)))
	{
		PlayerState->SetAbilityCharges(Slot, PlayerState->GetAbilityCharges(Slot) + 1);
	}
	StartRecharge(Slot);
}

void UValorAbilityCastComponent::NotifyEnemyKilled()
{
	AValorPlayerState* PlayerState = GetValorPlayerState();
	const UValorAgentDefinition* Agent = PlayerState ? PlayerState->GetAgent() : nullptr;
	if (!GetOwner()->HasAuthority() || !Agent)
	{
		return;
	}

	for (int32 Index = 0; Index < ValorAbilityRules::SlotCount; ++Index)
	{
		const EValorAbilitySlot Slot = static_cast<EValorAbilitySlot>(Index);
		const FValorAbilitySlotConfig& Config = Agent->GetSlot(Slot);
		if (Config.RechargeKills <= 0 || !ValorAbilityCastRules::NeedsRecharge(Config, PlayerState->GetAbilityCharges(Slot)))
		{
			Recharges[Index].Kills = 0;
			continue;
		}
		if (++Recharges[Index].Kills >= Config.RechargeKills)
		{
			Recharges[Index].Kills = 0;
			PlayerState->SetAbilityCharges(Slot, PlayerState->GetAbilityCharges(Slot) + 1);
		}
	}
}

// ======================================================================================
// 상태 적용(모든 머신)
// ======================================================================================

void UValorAbilityCastComponent::SetHandState(EValorAbilityHandPhase Phase, EValorAbilitySlot Slot, float StartTime, float EndTime)
{
	FValorAbilityHandState& State = GetMutableState();
	State.Phase = Phase;
	State.Slot = Slot;
	State.StartTime = StartTime;
	State.EndTime = EndTime;
	ApplyState();
}

void UValorAbilityCastComponent::OnRep_HandState()
{
	if (IsPredictingOwner())
	{
		// 아직 서버가 처리하지 않은 요청이 있으면 예측을 유지한다. 처리가 끝난 상태가 오면 그대로 받아들인다(거부 = 되돌림).
		if (!ValorInventory::IsRequestAcknowledged(HandState.AckedRequestId, LocalRequestId))
		{
			return;
		}
		LocalState = HandState;
	}
	ApplyState();
}

void UValorAbilityCastComponent::ResetHand()
{
	ActiveCastSerial = 0;
	bServerSteering = false;
	const float Now = static_cast<float>(GetTime());
	SetHandState(EValorAbilityHandPhase::None, GetEffectiveState().Slot, Now, Now);
}

void UValorAbilityCastComponent::ApplyState()
{
	AValorCharacter* Character = GetValorCharacter();
	UWorld* World = GetWorld();
	if (!Character || !World)
	{
		return;
	}

	const FValorAbilityHandState& State = GetEffectiveState();
	const bool bBusy = IsHandBusy();
	const bool bNewHold = State.Phase != AppliedPhase || State.Slot != AppliedSlot;
	AppliedPhase = State.Phase;
	AppliedSlot = State.Slot;

	// 시전이 끝나는 순간은 메시지 없이 각 머신이 직접 안다.
	World->GetTimerManager().ClearTimer(CastTimerHandle);
	if (State.Phase == EValorAbilityHandPhase::Casting && bBusy)
	{
		World->GetTimerManager().SetTimer(CastTimerHandle, this, &UValorAbilityCastComponent::ApplyState, FMath::Max(0.01f, static_cast<float>(State.EndTime - GetTime()) + 0.01f), false);
	}

	if (bBusy != bAppliedBusy)
	{
		bAppliedBusy = bBusy;
		if (UValorCombatComponent* CombatComponent = Character->GetCombatComponent())
		{
			CombatComponent->HandleAbilityHandChanged();
		}
	}

	if (!IsLocal())
	{
		return;
	}

	const bool bEquipped = State.Phase == EValorAbilityHandPhase::Equipped;
	if (bNewHold && bEquipped)
	{
		const UValorAgentAbility* Ability = GetActiveAbility();
		LocalAmount = Ability && Ability->GetCastConfig().Mode == EValorAbilityCastMode::Distance ? 0.5f : 0.0f;
		bPrimaryHeld = bAlternateHeld = bPrimaryQueued = bAlternateQueued = false;
	}
	if (!bEquipped || bNewHold)
	{
		LocalMapPoints.Reset();
	}
	if (!bEquipped)
	{
		HidePreview();
	}
	SetComponentTickEnabled(bEquipped);

	if (AValorPlayerController* Controller = Cast<AValorPlayerController>(Character->GetController()))
	{
		Controller->RefreshCursorMode();
	}
}

// ======================================================================================
// 소유 클라: 충전·거리 조절과 미리보기
// ======================================================================================

void UValorAbilityCastComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	UpdateLocalAdjust(DeltaTime);
	UpdatePreview();
}

void UValorAbilityCastComponent::UpdateLocalAdjust(float DeltaTime)
{
	const UValorAgentAbility* Ability = GetActiveAbility();
	if (!Ability || !IsReadyToCast())
	{
		return;
	}

	const FValorAbilityCastConfig& Config = Ability->GetCastConfig();
	if (bPrimaryQueued || bAlternateQueued)
	{
		const bool bAlternate = !bPrimaryQueued;
		bPrimaryQueued = bAlternateQueued = false;
		if (Config.Mode != EValorAbilityCastMode::Charge && Config.Mode != EValorAbilityCastMode::Distance)
		{
			RequestCast(GetEffectiveState().Slot, bAlternate);
			return;
		}
	}

	const float Step = DeltaTime / FMath::Max(0.1f, Config.AdjustSeconds);
	if (Config.Mode == EValorAbilityCastMode::Charge && bPrimaryHeld)
	{
		LocalAmount = FMath::Min(1.0f, LocalAmount + Step);
	}
	else if (Config.Mode == EValorAbilityCastMode::Distance && bPrimaryHeld != bAlternateHeld)
	{
		LocalAmount = FMath::Clamp(LocalAmount + (bPrimaryHeld ? Step : -Step), 0.0f, 1.0f);
	}
}

void UValorAbilityCastComponent::UpdatePreview()
{
	const AValorCharacter* Character = GetValorCharacter();
	const UValorAgentAbility* Ability = GetEffectiveState().Phase == EValorAbilityHandPhase::Equipped ? GetActiveAbility() : nullptr;
	if (!Character || !Ability || IsMapOpen())
	{
		HidePreview();
		return;
	}

	FValorAbilityCastRequest Request;
	Request.Slot = GetEffectiveState().Slot;
	Request.SetAmount(LocalAmount);
	bHasPreview = Ability->BuildPreview(*GetWorld(), ResolveCast(Request, *Ability, Character->GetViewRotation()), Preview);
	if (!bHasPreview)
	{
		HidePreview();
		return;
	}

	if (!PreviewMesh)
	{
		PreviewMesh = NewObject<UStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient);
		PreviewMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PreviewMesh->SetCastShadow(false);
		PreviewMesh->SetUsingAbsoluteLocation(true);
		PreviewMesh->SetUsingAbsoluteRotation(true);
		PreviewMesh->SetUsingAbsoluteScale(true);
		PreviewMesh->SetupAttachment(GetOwner()->GetRootComponent());
		PreviewMesh->RegisterComponent();
	}

	const UValorAgentDefinition* Agent = Character->GetAgentClass() ? Character->GetAgentClass()->GetDefaultObject<UValorAgentDefinition>() : nullptr;
	const FLinearColor Color = Preview.bValid ? (Agent ? Agent->Color : FLinearColor::White) : FLinearColor(1.0f, 0.1f, 0.1f);
	const double Radius = FMath::Max(20.0f, Preview.RadiusCm);
	PreviewMesh->SetStaticMesh(ValorAbilityVisuals::GetShape(Preview.bSphere ? EValorAbilityShape::Sphere : EValorAbilityShape::Cylinder));
	ValorAbilityVisuals::ApplyColor(*PreviewMesh, EValorAbilitySurface::Ghost, FLinearColor(Color.R, Color.G, Color.B, 0.3f));
	PreviewMesh->SetWorldLocation(Preview.Location + FVector(0.0, 0.0, Preview.bSphere ? 0.0 : 4.0));
	PreviewMesh->SetWorldScale3D(Preview.bSphere ? FVector(Radius / 50.0) : FVector(Radius / 50.0, Radius / 50.0, 0.04));
	PreviewMesh->SetVisibility(true);
}

void UValorAbilityCastComponent::HidePreview()
{
	bHasPreview = false;
	if (PreviewMesh)
	{
		PreviewMesh->SetVisibility(false);
	}
}
