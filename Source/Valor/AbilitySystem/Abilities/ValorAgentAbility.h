#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "AbilitySystem/ValorAbilityCastTypes.h"
#include "AbilitySystem/ValorAgentTypes.h"
#include "ValorAgentAbility.generated.h"

class AValorCharacter;
class AValorPlayerState;

/**
 * 요원 스킬의 공통 부모. 스킬 칸(C/Q/E/X)은 부여할 때 스펙의 InputID로 정한다(같은 스킬 클래스를 다른 칸에 쓸 수 있다).
 *
 * 비용: 일반 칸은 PlayerState 충전 1개, 궁극기 칸은 궁극기 포인트 전부(필요 포인트가 모여야 쓴다).
 *   충전·포인트는 PlayerState에 있어 죽고 다시 스폰돼도 남는다. 서버만 줄이고 복제로 클라에 보인다.
 * 네트워크: 서버에서만 실행한다. 클라 입력은 UValorAbilityCastComponent가 시전 요청으로 보내고, 서버가 요청을 확인한 뒤 활성화한다.
 *   클라가 GAS RPC로 직접 활성화하면 손에 드는 시간·자리 확인을 건너뛰게 되므로 막는다(NetSecurityPolicy + 대기 중인 시전 확인).
 * 하위 클래스는 생성자에서 CastConfig(쓰는 방식)를 정하고 ActivateAgentAbility만 구현한다(비용 확인·차감은 여기서 끝난다).
 */
UCLASS(Abstract)
class VALOR_API UValorAgentAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UValorAgentAbility();

	// 부여할 때 스펙 InputID = 이 값 + 칸 번호. 무기 어빌리티(입력 없음)와 겹치지 않게 띄운다.
	static constexpr int32 InputIdBase = 10;
	static int32 InputIdForSlot(EValorAbilitySlot Slot) { return InputIdBase + static_cast<int32>(Slot); }

	const FValorAbilityCastConfig& GetCastConfig() const { return CastConfig; }

	// 소유 클라 화면의 미리보기. 표시할 것이 없으면 false. 기본: 조준한 바닥(AimPoint)과 거리(Distance)의 자리.
	virtual bool BuildPreview(const UWorld& World, const FValorAbilityCast& InCast, FValorAbilityPreview& OutPreview) const;

	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags = nullptr,
		const FGameplayTagContainer* TargetTags = nullptr, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	virtual bool CheckCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	virtual void ApplyCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) const override;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	// 비용을 낸 뒤 실제 효과(서버). Caster는 살아 있는 시전자, InCast는 서버가 다시 계산한 시전 내용.
	virtual void ActivateAgentAbility(AValorCharacter& Caster, const FValorAbilityCast& InCast) {}

	// 이 스킬을 쓰는 방식.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Cast")
	FValorAbilityCastConfig CastConfig;

	EValorAbilitySlot GetSlotFromSpec(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo) const;
	AValorCharacter* GetValorCharacter() const;
	int32 GetChargeCost(const FGameplayAbilityActorInfo* ActorInfo) const;
	AValorPlayerState* GetValorPlayerState(const FGameplayAbilityActorInfo* ActorInfo) const;
};
