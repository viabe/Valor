#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/ValorAbilityCastTypes.h"
#include "Components/ActorComponent.h"
#include "ValorAbilityCastComponent.generated.h"

class AValorCharacter;
class AValorPlayerState;
class UStaticMeshComponent;
class UValorAgentAbility;

// 재충전 진행(본인 HUD 표시용).
USTRUCT()
struct FValorAbilityRecharge
{
	GENERATED_BODY()

	// 다음 충전이 차는 서버 시각. 진행 중이 아니면 0.
	UPROPERTY()
	float EndServerTime = 0.0f;

	// 재충전까지 센 처치 수.
	UPROPERTY()
	uint8 Kills = 0;
};

/**
 * 스킬을 쓰는 손: 스킬 키(C/Q/E/X)를 누르면 무기를 내리고 스킬을 들고, 클릭·충전·거리 조절·지도 선택으로 쓴다.
 *
 * 흐름: 키 → 손에 듦(예측) → 조작 → ServerCast(조작 내용만) → 서버가 시각·자리·비용을 확인 → GAS 어빌리티 활성화(효과 생성)
 *   → CastSeconds 동안 손이 묶임 → 무기를 다시 꺼냄(무기 장착 시간).
 * 네트워크:
 *   - 손 상태는 모두에게 복제한다(다른 화면에서도 무기를 내리고 던지는 자세가 보인다). 소유 클라는 무기 교체와 같은 방식으로
 *     자기 사본을 먼저 바꾸고, 서버가 마지막 요청까지 처리한 상태만 받아들인다(FValorAbilityHandState).
 *   - 클라는 "어디에 생긴다"를 보내지 않는다. 버튼·정도·조준·지도 XY만 보내고 서버가 같은 규칙(ValorAbilityCastRules)으로 다시 계산한다.
 *   - 효과 자체는 예측하지 않는다(서버가 만든 액터가 복제된다). 손 동작만 바로 반응한다.
 * 트레이드오프: 효과가 왕복 시간만큼 늦게 보인다. 대신 거부된 시전의 가짜 연막·벽이 보였다 사라지는 일이 없다.
 */
UCLASS(ClassGroup=(Valor), meta=(BlueprintSpawnableComponent))
class VALOR_API UValorAbilityCastComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UValorAbilityCastComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// === 소유 클라 입력 ===
	void HandleAbilityKey(EValorAbilitySlot Slot);

	// 스킬이 버튼을 가져갔으면 true(무기로 넘기지 않는다). 뗄 때는 항상 두 쪽 모두에 알린다.
	bool HandlePrimaryInput(bool bPressed);
	bool HandleAlternateInput(bool bPressed);

	// 무기 키를 눌렀다: 들고 있던 스킬을 내린다.
	void PutAwayAbility();

	// 지도에서 자리 하나를 고른다(다시 고르면 빠진다). 한 곳만 고르는 스킬은 바로 쓴다.
	void SelectMapPoint(const FVector2D& WorldLocation);

	// 지도의 이 자리에 쓸 수 있나(사거리, 바닥, 필요하면 설 자리). 서버가 시전 때 보는 것과 같은 규칙이다.
	bool CanUseMapPoint(const FVector2D& WorldLocation) const;
	void ConfirmMapPoints();

	// === 상태 조회 ===
	bool IsHandBusy() const;

	// 손 상태의 시각과 같은 축(서버 동기화 시간).
	double GetTime() const;
	double GetHandFreeTime() const;
	bool IsCasting() const;

	// 쓰는 동안 제자리에 묶이나(이동 컴포넌트가 이동 예측에 쓴다).
	bool IsRooted() const;

	const FValorAbilityHandState& GetEffectiveState() const;

	// 지금 든(또는 쓰는 중인) 스킬의 기본값. 없으면 nullptr.
	const UValorAgentAbility* GetActiveAbility() const;
	const UValorAgentAbility* GetAbilityForSlot(EValorAbilitySlot Slot) const;

	// 충전·포인트가 있어 쓸 수 있나(화면 표시와 예측).
	bool HasCharge(EValorAbilitySlot Slot) const;

	bool IsMapOpen() const;
	const TArray<FVector2D>& GetMapPoints() const { return LocalMapPoints; }
	float GetLocalAmount() const { return LocalAmount; }
	bool IsAdjusting() const { return bPrimaryHeld || bAlternateHeld; }
	bool IsReadyToCast() const;
	const FValorAbilityPreview* GetPreview() const { return bHasPreview ? &Preview : nullptr; }
	const TArray<FValorAbilityRecharge>& GetRecharges() const { return Recharges; }

	// === 서버(어빌리티·효과·게임 모드) ===
	bool HasPendingCast(EValorAbilitySlot Slot) const { return bHasPendingCast && PendingCast.Slot == Slot; }
	const FValorAbilityCast& GetPendingCast() const { return PendingCast; }

	// 지금 시전 번호. 취소되거나 죽으면 0이 되어, 채널링하던 효과(순간이동)가 멈춘다.
	int32 GetActiveCastSerial() const { return ActiveCastSerial; }

	// 방향을 바꾸는 스킬(Steer)의 버튼을 아직 누르고 있나.
	bool IsSteering() const { return bServerSteering; }

	void NotifyEnemyKilled();

	// 모든 머신: 사망·부활 되돌리기. 들고 있던 것을 놓고 시전을 끊는다.
	void ResetHand();

protected:
	UFUNCTION(Server, Reliable)
	void ServerSetHand(bool bHoldAbility, EValorAbilitySlot Slot, float RequestTime, uint8 RequestId);

	UFUNCTION(Server, Reliable)
	void ServerCast(const FValorAbilityCastRequest& Request);

	UFUNCTION(Server, Reliable)
	void ServerReleaseSteer();

	UFUNCTION()
	void OnRep_HandState();

	UPROPERTY(ReplicatedUsing=OnRep_HandState)
	FValorAbilityHandState HandState;

	UPROPERTY(Replicated)
	TArray<FValorAbilityRecharge> Recharges;

private:
	AValorCharacter* GetValorCharacter() const;
	AValorPlayerState* GetValorPlayerState() const;
	bool IsLocal() const;
	bool IsPredictingOwner() const;

	// 지금 이 스킬을 들거나 쓸 수 있는 상황인가(생존, 충전, 경기 단계, 스파이크). 클라 예측과 서버 검증이 같이 쓴다.
	bool CanUseSlot(EValorAbilitySlot Slot) const;

	void RequestHand(bool bHoldAbility, EValorAbilitySlot Slot);
	void RequestCast(EValorAbilitySlot Slot, bool bAlternate);

	void ProcessHandRequest(bool bHoldAbility, EValorAbilitySlot Slot, float RequestTime);
	void ProcessCast(const FValorAbilityCastRequest& Request);

	FValorAbilityCast ResolveCast(const FValorAbilityCastRequest& Request, const UValorAgentAbility& Ability, const FRotator& Aim) const;

	void SetHandState(EValorAbilityHandPhase Phase, EValorAbilitySlot Slot, float StartTime, float EndTime);
	FValorAbilityHandState& GetMutableState() { return IsPredictingOwner() ? LocalState : HandState; }

	// 상태가 바뀐 뒤 이 머신에서 할 일: 무기 보임/숨김, 시전 끝 예약, 지도 커서, 미리보기.
	void ApplyState();

	void UpdateLocalAdjust(float DeltaTime);
	void UpdatePreview();
	void HidePreview();

	void StartRecharge(EValorAbilitySlot Slot);
	void HandleRechargeFinished(int32 SlotIndex);

	// 소유 클라의 예측 사본.
	FValorAbilityHandState LocalState;
	uint8 LocalRequestId = 0;

	bool bPrimaryHeld = false;
	bool bAlternateHeld = false;
	// 다 들기 전에 누른 클릭. 누르고 있으면 다 든 순간 나간다.
	bool bPrimaryQueued = false;
	bool bAlternateQueued = false;
	bool bLocalSteering = false;
	float LocalAmount = 0.0f;
	TArray<FVector2D> LocalMapPoints;

	bool bHasPreview = false;
	FValorAbilityPreview Preview;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> PreviewMesh;

	// 서버.
	FValorAbilityCast PendingCast;
	bool bHasPendingCast = false;
	bool bServerSteering = false;
	int32 CastSerial = 0;
	int32 ActiveCastSerial = 0;
	FTimerHandle RechargeTimers[ValorAbilityRules::SlotCount];

	FTimerHandle CastTimerHandle;

	// 마지막으로 적용한 상태(같은 상태가 다시 복제돼도 장전·조준을 또 끊지 않는다).
	bool bAppliedBusy = false;
	EValorAbilityHandPhase AppliedPhase = EValorAbilityHandPhase::None;
	EValorAbilitySlot AppliedSlot = EValorAbilitySlot::Ability1;
};
