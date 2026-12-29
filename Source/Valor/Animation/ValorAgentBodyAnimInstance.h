#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/ValorAnimInstance.h"
#include "ValorAgentBodyAnimInstance.generated.h"

class UAnimSequence;

// 하체 상태. 순서가 프록시 가중치 배열의 번호다.
enum class EValorBodyStance : uint8
{
	Idle,
	Run,
	Walk,
	CrouchIdle,
	CrouchWalk,
	Falling,
	Count
};

// 상체 자세.
enum class EValorBodyUpper : uint8
{
	Unarmed,
	UnarmedCrouch,
	Gun,
	Reload,
	Ability,
	AbilityCast,
	Count
};

/** 게임 스레드가 매 프레임 넘기는 값. 워커 스레드는 게임 오브젝트를 읽지 않는다. */
struct FValorBodyPoseInputs
{
	EValorBodyStance Stance = EValorBodyStance::Idle;
	EValorBodyUpper Upper = EValorBodyUpper::Unarmed;
	float GroundSpeed = 0.0f;
	float MoveDirection = 0.0f;
	float AimPitch = 0.0f;
	float TimeSinceLastFire = 999.0f;
	float ReloadSeconds = 0.0f;
	bool bDead = false;
};

/**
 * 요원 몸의 3인칭 자세 계산(워커 스레드).
 *
 * 자세 = 하체(8방향 이동 블렌드) + 상체(든 것에 맞는 자세) + 조준 피치(척추에 나눠 회전) + 발사 반동.
 * 왜 애님 블루프린트가 아니라 C++인가: 애니메이션 에셋이 git에 없어서, 에셋을 참조하는 애님 BP를 만들면 다른 PC에서 깨진다.
 *   여기서는 경로로 찾아 있는 것만 쓰고, 없으면 참조 자세로 남는다.
 * 네트워크: 없음. 이미 복제된 이동·조준·장비 상태로 각 머신이 계산한다. 서버도 같은 계산을 해서 판정 도형이 자세를 따라간다.
 * 트레이드오프: 네 요원이 한 벌의 애니메이션을 같이 쓴다(뼈 이름과 길이가 같다). 요원 고유의 걸음새는 없다.
 */
struct FValorAgentBodyProxy : public FAnimInstanceProxy
{
	FValorAgentBodyProxy() = default;
	explicit FValorAgentBodyProxy(UAnimInstance* InAnimInstance);

	virtual void Initialize(UAnimInstance* InAnimInstance) override;
	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual void Update(float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	const class UValorAgentBodyAnimInstance* Instance = nullptr;

	void EvaluateLowerBody(FPoseContext& Output) const;
	void EvaluateUpperBody(FPoseContext& Output) const;
	void ApplyAimPitch(FPoseContext& Output) const;
	void EvaluateDeath(FPoseContext& Output) const;

	FValorBodyPoseInputs Inputs;

	float StanceWeights[static_cast<int32>(EValorBodyStance::Count)] = {1.0f};
	float SmoothedDirection = 0.0f;
	// 걸음 위상(0~1). 달리기·걷기·앉아 걷기가 같이 써서 상태가 바뀌어도 발 순서가 이어진다.
	float GaitPhase = 0.0f;
	float PoseTime = 0.0f;
	float DeathTime = 0.0f;

	EValorBodyUpper CurrentUpper = EValorBodyUpper::Unarmed;
	EValorBodyUpper PreviousUpper = EValorBodyUpper::Unarmed;
	float UpperTime = 0.0f;
	float PreviousUpperTime = 0.0f;
	float UpperBlend = 1.0f;

	// 참조 스켈레톤 뼈 번호.
	int32 UpperRootBone = INDEX_NONE;
	int32 SplitBone = INDEX_NONE;
	int32 AimBones[3] = {INDEX_NONE, INDEX_NONE, INDEX_NONE};
};

/** 요원 몸 애님 인스턴스. 공통 이동·전투 값은 부모가 모으고, 여기서 자세 입력으로 바꾼다. */
UCLASS(Transient, NotBlueprintable)
class VALOR_API UValorAgentBodyAnimInstance : public UValorAnimInstance
{
	GENERATED_BODY()

public:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	// 애니메이션 에셋을 찾았는가(에셋이 없는 PC에서는 false, 몸은 참조 자세로 선다).
	bool HasAnimations() const { return IdleSequence != nullptr; }

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;

	// 발사 몽타주는 마네킹 스켈레톤용이라 이 몸에서 재생할 수 없다. 반동은 프록시가 척추를 밀어 표현한다.
	virtual void PlayFireAnimation() override {}

private:
	friend struct FValorAgentBodyProxy;

	const UAnimSequence* GetGaitSequence(EValorBodyStance Stance, int32 DirectionIndex) const;
	const UAnimSequence* GetUpperSequence(EValorBodyUpper Upper) const;

	FValorBodyPoseInputs PoseInputs;

	// 방향 순서: 앞, 앞오른쪽, 오른쪽, 뒤오른쪽, 뒤, 뒤왼쪽, 왼쪽, 앞왼쪽(45도 간격, MoveDirection과 같은 부호).
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequence>> RunSequences;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequence>> WalkSequences;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequence>> CrouchWalkSequences;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> IdleSequence;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> CrouchIdleSequence;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> FallingSequence;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> DeathSequence;

	// EValorBodyUpper 순서.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAnimSequence>> UpperSequences;
};
