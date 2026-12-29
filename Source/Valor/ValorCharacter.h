#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "Components/ValorCharacterStateComponent.h"
#include "Components/ValorTaggingTypes.h"
#include "GameFramework/Character.h"
#include "GameFramework/OnlineReplStructs.h"
#include "Interfaces/ValorWeaponOwnerInterface.h"
#include "Weapons/ValorInventoryTypes.h"
#include "ValorMatchTypes.h"
#include "ValorCharacter.generated.h"

class UAbilitySystemComponent;
class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class USpringArmComponent;
class UValorAbilitySystemComponent;
class UValorCombatAttributeSet;
class UValorCameraComponent;
class UValorCharacterMovementComponent;
class UValorCharacterStateComponent;
class UValorCombatComponent;
class UValorAbilityCastComponent;
class UValorInputRouterComponent;
class UValorLagCompensationComponent;
class UValorViewmodelComponent;
struct FValorDamageEvent;

// 어시스트 판정용 기록(서버 전용): 이 캐릭터에게 피해·섬광·정찰을 준 상대 한 명.
struct FValorAssistContribution
{
	TWeakObjectPtr<class AValorPlayerState> Player;
	float TotalDamage = 0.0f;
	// 최근 3초 피해(오래된 것은 지운다).
	TArray<ValorScoreRules::FDamageHit> RecentHits;
	// 섬광·정찰 효과가 끝나는 서버 시각.
	double UtilityEndTime = -1000.0;
};

UCLASS(config=Game)
class VALOR_API AValorCharacter : public ACharacter, public IValorWeaponOwnerInterface, public IAbilitySystemInterface
{
	GENERATED_BODY()

private:
	// 카메라 붐은 길이를 0으로 유지해 FPS 시점 기준점과 향후 카메라 흔들림 확장 지점으로 사용한다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Camera, meta = (AllowPrivateAccess = "true"))
	USpringArmComponent* CameraBoom;

	// 실제 플레이어 시점을 제공하는 1인칭 카메라다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Camera, meta = (AllowPrivateAccess = "true"))
	UCameraComponent* FollowCamera;

	// 1인칭 뷰모델 피벗(카메라 자식). 로컬 플레이어 화면에서만 총·칼이 여기에 붙고, 다른 머신에서는 3인칭 손에 붙는다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Camera, meta = (AllowPrivateAccess = "true"))
	UValorViewmodelComponent* ViewmodelComponent;

	// 기존 블루프린트 자산과 호환되도록 Character가 입력 자산을 직접 소유한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputMappingContext* DefaultMappingContext;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* JumpAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* MoveAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* LookAction;

	// 기본은 뛰기이고, 홀드 입력으로 걷기 전환을 받는다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* WalkAction;

	// 홀드 입력으로 앉기 상태를 제어한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* CrouchAction;

	// 무기 입력은 Character가 소유하되, 실제 로직은 CombatComponent에 위임한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* FireAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* ReloadAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* ADSAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* InteractAction;

	// 상태 복제와 상태 전이를 담당하는 전용 컴포넌트다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Valor|Components", meta = (AllowPrivateAccess = "true"))
	UValorCharacterStateComponent* CharacterStateComponent;

	// 카메라 설정과 로컬 1인칭 프레젠테이션을 담당하는 전용 컴포넌트다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Valor|Components", meta = (AllowPrivateAccess = "true"))
	UValorCameraComponent* CameraLogicComponent;

	// 전투 상태와 무기 상호작용은 Character에서 분리해 멀티플레이 복제 비용을 제어한다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Valor|Components", meta = (AllowPrivateAccess = "true"))
	UValorCombatComponent* CombatComponent;

	// 스킬을 드는 손과 시전 요청(무기 교체와 같은 예측 방식).
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Valor|Components", meta = (AllowPrivateAccess = "true"))
	UValorAbilityCastComponent* AbilityCastComponent;

	// 사격 Ability와 체력/실드 Attribute는 GAS 표준 경로를 사용한다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Valor|Components", meta = (AllowPrivateAccess = "true"))
	UValorAbilitySystemComponent* AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Valor|Components", meta = (AllowPrivateAccess = "true"))
	UValorCombatAttributeSet* CombatAttributeSet;

	// 랙 보상은 서버가 저장한 과거 프레임으로 히트 판정을 되돌리는 전용 컴포넌트가 맡는다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Valor|Components", meta = (AllowPrivateAccess = "true"))
	UValorLagCompensationComponent* LagCompensationComponent;

	// 입력 바인딩을 Character 외부로 분리해 이후 액션 확장을 쉽게 만든다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Valor|Components", meta = (AllowPrivateAccess = "true"))
	UValorInputRouterComponent* InputRouterComponent;

	// 사망 후 시점: 카메라 붐을 이만큼(cm) 뒤로 빼서 자기 시체(래그돌)를 내려다본다. 마우스로 둘러볼 수 있다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Valor|Death", meta = (AllowPrivateAccess = "true", ClampMin = "0.0"))
	float DeathCameraArmLength = 300.0f;

	// 무기 시스템이 사용할 기본 부착 소켓 이름이다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Valor|Weapon", meta = (AllowPrivateAccess = "true"))
	FName WeaponAttachSocketName = TEXT("hand_r_socket");

	// 3인칭 손 소켓 공간에서 총의 회전(총 리그 축 → 손 소켓 축). 기본값은 마네킹 소총 자세에서 잰 값이다(생성자 설명 참고).
	// 다른 스켈레톤이나 자세로 바꿔 총 방향이 틀어지면 이 값만 고치면 된다(총마다 고칠 필요 없음).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Valor|Weapon", meta = (AllowPrivateAccess = "true"))
	FRotator ThirdPersonWeaponRotation = FRotator::ZeroRotator;

	// 발로란트 몸(R_Hand 뼈가 있고 위 소켓은 없는 메시)일 때 손목 뼈 공간에서 총의 위치(cm)와 회전. 생성자에서 정한다.
	// 왜 무기 뼈(R_WeaponPoint)에 바로 붙이지 않는가: 그 뼈는 무기를 든 애니메이션만 움직인다. 기본 자세나 하체 전용 애니메이션에서는
	//   발밑에 있어 총이 바닥에 떨어져 보인다. 손목 뼈는 어떤 자세에서도 손에 있다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Valor|Weapon", meta = (AllowPrivateAccess = "true"))
	FVector ValorantHandWeaponOffset = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Valor|Weapon", meta = (AllowPrivateAccess = "true"))
	FRotator ValorantHandWeaponRotation = FRotator::ZeroRotator;

	// 지금 메시가 발로란트 손 뼈를 쓰는가. 메시는 요원마다 바뀔 수 있으므로 저장하지 않고 물을 때마다 확인한다.
	bool UsesValorantHand() const;

	// 이동 속도(달리기·걷기·앉기 비율, 무기·조준 배율)는 UValorCharacterMovementComponent가 이동 예측과 함께 계산한다.

	// 캐릭터별 애니메이션 오버라이드 계층이 공통 AnimInstance 위에서 분기할 수 있도록 남겨둔 프로필 이름이다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Valor|Animation", meta = (AllowPrivateAccess = "true"))
	FName AnimationProfileName = TEXT("Default");

public:
	// 이동 컴포넌트를 발로란트 속도 규칙·예측 데이터를 가진 UValorCharacterMovementComponent로 바꿔 끼운다.
	explicit AValorCharacter(const FObjectInitializer& ObjectInitializer);

	virtual void BeginPlay() override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void OnRep_Controller() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;

	// 입력 라우터가 전달한 이동 입력을 처리한다.
	void HandleMoveInput(const FVector2D& RawMoveInput);

	// 입력 라우터가 전달한 시점 입력을 처리한다.
	void HandleLookInput(const FVector2D& RawLookInput);

	// 입력 라우터가 전달한 점프 시작 입력을 처리한다.
	void HandleJumpInputPressed();

	// 입력 라우터가 전달한 점프 해제 입력을 처리한다.
	void HandleJumpInputReleased();

	// 입력 라우터가 전달한 걷기 시작 입력을 처리한다.
	void HandleWalkInputPressed();

	// 입력 라우터가 전달한 걷기 해제 입력을 처리한다.
	void HandleWalkInputReleased();

	// 입력 라우터가 전달한 앉기 시작 입력을 처리한다.
	void HandleCrouchInputPressed();

	// 입력 라우터가 전달한 앉기 해제 입력을 처리한다.
	void HandleCrouchInputReleased();

	void HandleFireInputPressed();

	// 로컬 컨트롤러의 구매 메뉴나 설정 창이 열려 있나(열려 있으면 사격·조준·스킬·관전 클릭을 무시한다).
	bool IsMenuOpen() const;

	// 요원 스킬 입력(C/Q/E/X). ASC에 스킬 칸 InputID로 넘긴다(부여할 때 같은 번호를 단다).
	void HandleAbilityInput(uint8 Slot, bool bPressed);

	// 스파이크 사용(4 키 홀드): 이동 예측 플래그를 켜고 끈다. 설치·해체 판정은 서버 스파이크가 한다.
	void HandleSpikeInputPressed();
	void HandleSpikeInputReleased();

	// 서버 전용: 환경 원인(스파이크 폭발 등)으로 즉사시킨다. 킬피드에는 처치자 없이 나온다.
	void KillByEnvironment(AActor* Causer);

	// 서버: 스킬 회복(최대 체력까지). Healer가 있으면 회복 어시스트로 기록한다.
	void HealByAbility(float Amount, class AValorPlayerState* Healer);
	float GetShield() const;

	// 서버: 죽는 대신 이 자리로 돌아온다(가득 찬 체력, 저장해 둔 실드). 사망 처리는 일어나지 않는다.
	void ReturnToLife(const FVector& Location, float Shield);

	// 나간 사람이 남긴 캐릭터(8-1). 컨트롤러가 없으므로 팀·이름을 캐릭터에 적어 둔다(모두에게 복제, 팀 판정·이름 표시).
	// 주인의 온라인 ID는 서버만 안다(돌아오면 이 캐릭터를 이어받고, 죽으면 보관 기록에 사망을 적는다).
	void SetAbandoned(EValorTeam Team, const FString& OwnerName, const FUniqueNetIdRepl& OwnerId);
	void ClearAbandoned();
	bool IsAbandoned() const { return AbandonedTeam != EValorTeam::None; }
	EValorTeam GetAbandonedTeam() const { return AbandonedTeam; }
	const FString& GetAbandonedName() const { return AbandonedName; }
	const FUniqueNetIdRepl& GetAbandonedOwnerId() const { return AbandonedOwnerId; }

	// 서버 전용: 이 캐릭터의 요원을 정한다(외형). 모두에게 복제되고 각 머신이 몸을 바꾼다.
	void SetAgentClass(TSubclassOf<class UValorAgentDefinition> NewAgentClass);
	TSubclassOf<class UValorAgentDefinition> GetAgentClass() const { return AgentClass; }

	// 정찰 표시: 이 캐릭터의 위치를 그 팀 화면에 Seconds 동안 보여 준다(서버 전용). 가장 최근 표시 하나만 기억한다.
	void RevealToTeam(EValorTeam Team, float Seconds);
	bool IsRevealedTo(EValorTeam Team) const;
	void HandleFireInputReleased();
	void HandleReloadInputPressed();
	void HandleADSInputPressed();
	void HandleADSInputReleased();
	void HandleInteractInputPressed();

	// 무기 슬롯 입력(1/2/3, 휠, G). 실제 처리는 전투 컴포넌트가 한다.
	void HandleEquipSlotInput(EValorWeaponSlot Slot);
	void HandleCycleWeaponInput(int32 Direction);
	void HandleDropWeaponInput();

	// 서버가 마지막으로 승인한 이동 입력값을 조회한다.
	FVector2D GetLastValidatedMoveInput() const { return LastValidatedMoveInput; }
	// 걷기 의도. 서버에서는 마지막으로 처리한 이동의 압축 플래그 값이다(이동 예측과 같은 경로).
	bool IsWalkInputActive() const;
	FName GetAnimationProfileName() const { return AnimationProfileName; }

	UValorCharacterMovementComponent* GetValorMovement() const;

	// 피격 감속(서버 전용): 총에 맞은 직후 부른다. 감속 상태를 정해 본인에게 복제한다(이동 컴포넌트가 이동 예측에 쓴다).
	void ApplyBulletTag(float Strength);
	const FValorTagState& GetTagState() const { return TagState; }

	// === 어시스트 기록(서버 전용, 이 목숨 동안) ===
	// 피해는 HandleDamageApplied가, 섬광·정찰·회복은 스킬 효과가 기록한다. 처치 처리(게임 모드)가 읽어 어시스트를 준다.
	void RecordUtilityContribution(class AValorPlayerState* Source, double EffectEndServerTime);
	void RecordHealFrom(class AValorPlayerState* Healer, double HealEndServerTime);
	const TArray<FValorAssistContribution>& GetAssistContributions() const { return AssistContributions; }
	class AValorPlayerState* GetLastHealer() const { return LastHealer.Get(); }
	double GetLastHealEndTime() const { return LastHealEndTime; }

	// 마지막 착지 시각(로컬 월드 시간). 착지 직후 탄퍼짐 페널티(발로란트 Jump land inaccuracy)에 쓴다.
	double GetLastLandedWorldTime() const { return LastLandedWorldTime; }

	// 착지 시각 기록. CharacterMovementComponent가 서버와 소유 클라 양쪽에서 각자 호출하므로 복제가 필요 없다.
	virtual void Landed(const FHitResult& Hit) override;

	// IValorWeaponOwnerInterface
	virtual USceneComponent* GetWeaponAttachComponent() const override;
	virtual FName GetWeaponAttachSocketName() const override;
	virtual USceneComponent* GetFirstPersonWeaponAttachComponent() const override;
	virtual FQuat GetThirdPersonWeaponRotation() const override;
	virtual FVector GetThirdPersonWeaponOffset() const override;
	virtual void GetWeaponViewPoint(FVector& OutLocation, FRotator& OutRotation) const override;

	// 조준 방향(3인칭 상체 조준·총 정렬이 쓴다). 컨트롤러가 있으면 컨트롤 회전, 없으면(다른 플레이어 화면) 액터 요 + 복제 피치.
	virtual FRotator GetBaseAimRotation() const override;

	// IAbilitySystemInterface
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	FORCEINLINE USpringArmComponent* GetCameraBoom() const { return CameraBoom; }
	FORCEINLINE UCameraComponent* GetFollowCamera() const { return FollowCamera; }
	FORCEINLINE UValorViewmodelComponent* GetViewmodelComponent() const { return ViewmodelComponent; }

	// 이 머신의 로컬 플레이어가 보는 살아 있는 캐릭터인가(1인칭 뷰모델을 쓸지). AI 컨트롤러는 로컬이어도 화면이 없으므로 제외한다.
	bool IsLocalPlayerView() const;
	FORCEINLINE UValorCharacterStateComponent* GetCharacterStateComponent() const { return CharacterStateComponent; }
	FORCEINLINE UValorCameraComponent* GetCameraLogicComponent() const { return CameraLogicComponent; }
	FORCEINLINE UValorCombatComponent* GetCombatComponent() const { return CombatComponent; }
	FORCEINLINE UValorAbilityCastComponent* GetAbilityCastComponent() const { return AbilityCastComponent; }
	FORCEINLINE UValorLagCompensationComponent* GetLagCompensationComponent() const { return LagCompensationComponent; }
	FORCEINLINE const UValorCombatAttributeSet* GetCombatAttributeSet() const { return CombatAttributeSet; }

	// 살아 있는가: 서버가 사망을 확정하지 않았고 체력이 남아 있음. 서버 판정(히트스캔 대상, 어빌리티)과 로컬 입력 차단이 모두 이 값을 본다.
	bool IsAlive() const;
	bool IsDead() const { return bIsDead; }

protected:
	// 이동 입력은 클라이언트 예측을 유지하되, 서버에도 검증용으로 전달한다.
	UFUNCTION(Server, Unreliable)
	void ServerSetMoveInput(FVector2D MoveInput);

	// 점프 입력은 서버가 유효성을 판단하고 상태 전이/후속 이펙트를 확정한다.
	UFUNCTION(Server, Reliable)
	void ServerSetJumpPressed(bool bPressed);

	// 앉기 의도는 서버가 최종 자세와 속도를 확정할 수 있도록 별도 RPC로 전달한다.
	UFUNCTION(Server, Reliable)
	void ServerSetCrouchPressed(bool bPressed);

	// 서버가 비정상 입력을 정규화했을 때 소유 클라이언트에 보정값을 전달한다.
	UFUNCTION(Client, Unreliable)
	void ClientReceiveMoveInputCorrection(FVector2D CorrectedMoveInput);

	// 서버가 점프를 거부했을 때 소유 클라이언트의 로컬 예측 상태를 빠르게 정리한다.
	UFUNCTION(Client, Reliable)
	void ClientHandleJumpDenied();

	// 서버가 앉기를 거부했을 때 소유 클라이언트의 로컬 예측 상태를 원복한다.
	UFUNCTION(Client, Reliable)
	void ClientHandleCrouchDenied();

	// 점프 승인 같은 일회성 이벤트는 Multicast로 열어두고, 지속 상태는 복제로 유지한다.
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPlayJumpCue();

	// 지속 상태와 별개로 원격 캐릭터의 짧은 상태 이펙트를 붙일 확장 지점이다.
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastHandleMovementStateChanged(EValorMovementState NewMovementState);

	// 사망 상태. 서버만 true로 바꾸고 모두에게 복제한다(시체 래그돌·입력 차단·HUD 사망 화면이 이 값으로 갈린다).
	// 체력 0 복제만으로도 알 수 있지만, "사망 처리 완료"라는 별도 사건이 있어야 래그돌/드롭이 정확히 한 번 일어난다.
	// 정찰 표시(모두에게 복제): 어느 팀에, 언제까지(서버 월드 시간).
	UPROPERTY(Replicated)
	EValorTeam RevealedToTeam = EValorTeam::None;

	UPROPERTY(Replicated)
	float RevealEndServerTime = 0.0f;

	// 나간 사람이 남긴 캐릭터(8-1).
	UPROPERTY(Replicated)
	EValorTeam AbandonedTeam = EValorTeam::None;

	UPROPERTY(Replicated)
	FString AbandonedName;

	FUniqueNetIdRepl AbandonedOwnerId;

	UPROPERTY(ReplicatedUsing=OnRep_IsDead, VisibleInstanceOnly, BlueprintReadOnly, Category = "Valor|Death")
	bool bIsDead = false;

	// 피격 감속 상태. 이동 예측은 소유 클라만 하므로 본인에게만 보낸다(다른 클라는 복제된 위치·속도를 그대로 보여 준다).
	UPROPERTY(Replicated)
	FValorTagState TagState;

	UFUNCTION()
	void OnRep_IsDead();

	// 이 몸의 요원. PlayerState에도 있지만 캐릭터에 따로 복제한다: 시체와 나간 사람이 남긴 캐릭터는 PlayerState가 끊기고,
	// 다른 클라에서는 캐릭터와 PlayerState의 도착 순서가 정해져 있지 않아 외형이 잠깐 틀리거나 끝까지 안 바뀔 수 있다.
	UPROPERTY(ReplicatedUsing=OnRep_AgentClass, VisibleInstanceOnly, BlueprintReadOnly, Category = "Valor|Agent")
	TSubclassOf<class UValorAgentDefinition> AgentClass;

	UFUNCTION()
	void OnRep_AgentClass();

private:
	// 서버 전용: AttributeSet이 피해를 적용한 직후 호출된다. 피격/명중 알림을 보내고, 체력이 0이 됐으면 사망 처리한다.
	void HandleDamageApplied(const FValorDamageEvent& DamageEvent);

	// 서버 전용: 사망 확정 → State.Dead 태그, 어빌리티 취소, 총 드롭, 이동/충돌 끄기, GameMode에 킬 보고.
	void Die(const FValorDamageEvent& KillingEvent);

	// 모든 머신: 사망 연출(이동 정지, 캡슐 충돌 끄기, 래그돌, 로컬 사망 시점). 서버는 Die에서, 클라는 OnRep_IsDead에서 호출한다.
	void ApplyDeathPresentation();

	// 모든 머신: 요원 몸으로 메시·애니메이션·판정 도형을 바꾼다. 에셋이 없거나 요원이 없으면 BP의 기본 몸이다.
	void ApplyAgentBody();

	void BuildDefaultInputMapping();
	void InitializeAbilityActorInfo();
	void RefreshFirstPersonPresentation();
	void ApplyMoveInput(const FVector2D& SanitizedMoveInput);
	FVector2D SanitizeMoveInput(const FVector2D& RawMoveInput) const;
	void HandleMovementStateChanged(EValorMovementState PreviousMovementState, EValorMovementState NewMovementState);
	void SetWalkIntent(bool bNewWantsToWalk);
	void SetCrouchIntent(bool bNewWantsToCrouch);

	// 서버가 마지막으로 승인한 입력값이다. 상태 계산과 이후 무기/능력 판정의 기준 입력으로 사용한다.
	FVector2D LastValidatedMoveInput = FVector2D::ZeroVector;

	// 앉기 홀드 입력의 현재 의도값이다.
	bool bWantsToCrouch = false;

	// 마지막 착지 시각. 시작 시에는 "오래전에 착지함"으로 두어 착지 페널티가 걸리지 않게 한다.
	double LastLandedWorldTime = -1000.0;

	// 어시스트 기록(서버 전용).
	FValorAssistContribution& FindOrAddContribution(class AValorPlayerState* Player);
	void RecordDamageContribution(class AValorPlayerState* Attacker, float Damage);
	TArray<FValorAssistContribution> AssistContributions;
	TWeakObjectPtr<class AValorPlayerState> LastHealer;
	double LastHealEndTime = -1000.0;
};
