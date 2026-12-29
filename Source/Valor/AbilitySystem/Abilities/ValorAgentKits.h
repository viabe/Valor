#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/ValorAgentAbility.h"
#include "ValorAgentKits.generated.h"

class AValorAbilityProjectile;
class AValorGroundWave;
class AValorWallCharge;

// =====================================================================================================
// 네 요원의 스킬과 요원 정의. 역할과 조작 구조는 발로란트의 같은 요원을 참고하고, 이름·모양·세부 수치는 이 프로젝트에서 정했다.
// 가격·충전·궁극기 포인트는 요원 정의(파일 끝)에, 조작·거리는 스킬 생성자에, 효과 수치는 World/ValorAgentEffects에 있다.
// =====================================================================================================

/** 던지는 스킬. 다른 방식(오른쪽 클릭)은 느리고 높게 던진다. */
UCLASS(Abstract)
class VALOR_API UValorAbility_Throw : public UValorAgentAbility
{
	GENERATED_BODY()

protected:
	virtual void ActivateAgentAbility(AValorCharacter& Caster, const FValorAbilityCast& InCast) override;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Throw")
	TSubclassOf<AValorAbilityProjectile> ProjectileClass;

	// 던지는 각도를 시선보다 이만큼 위로(도).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Throw")
	float PitchOffset = 4.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Throw")
	float AlternatePitchOffset = 14.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Throw", meta=(ClampMin="0.1"))
	float AlternateSpeedScale = 0.5f;

	// true면 두 방식은 세기가 아니라 휘는 방향이다(왼쪽 클릭 = 왼쪽, 오른쪽 클릭 = 오른쪽).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Throw")
	bool bCurve = false;
};

/** 조준한 벽 너머에 장치를 박는다. 뚫을 벽이 없으면 쓸 수 없는 자리로 보이고, 그래도 쓰면 앞쪽 면에 박힌다. */
UCLASS(Abstract)
class VALOR_API UValorAbility_WallPass : public UValorAgentAbility
{
	GENERATED_BODY()

public:
	virtual bool BuildPreview(const UWorld& World, const FValorAbilityCast& InCast, FValorAbilityPreview& OutPreview) const override;

protected:
	virtual void ActivateAgentAbility(AValorCharacter& Caster, const FValorAbilityCast& InCast) override;

	UPROPERTY(EditDefaultsOnly, Category="Valor|WallPass")
	TSubclassOf<AValorWallCharge> ChargeClass;

	UPROPERTY(EditDefaultsOnly, Category="Valor|WallPass", meta=(ClampMin="10.0"))
	float MaxThicknessCm = 800.0f;
};

/** 시선 방향 땅으로 파동을 보낸다. 거리는 충전 정도로 정해진다. */
UCLASS(Abstract)
class VALOR_API UValorAbility_GroundWave : public UValorAgentAbility
{
	GENERATED_BODY()

protected:
	virtual void ActivateAgentAbility(AValorCharacter& Caster, const FValorAbilityCast& InCast) override;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Wave")
	TSubclassOf<AValorGroundWave> WaveClass;
};

/** 고른 자리로 순간이동한다. 걸리는 시간은 CastSeconds다. */
UCLASS(Abstract)
class VALOR_API UValorAbility_Teleport : public UValorAgentAbility
{
	GENERATED_BODY()

public:
	UValorAbility_Teleport();

protected:
	virtual void ActivateAgentAbility(AValorCharacter& Caster, const FValorAbilityCast& InCast) override;
};

// === Brimstone ===

UCLASS()
class VALOR_API UValorAbility_SupplyRelay : public UValorAbility_Throw
{
	GENERATED_BODY()

public:
	UValorAbility_SupplyRelay();
};

UCLASS()
class VALOR_API UValorAbility_EmberCanister : public UValorAbility_Throw
{
	GENERATED_BODY()

public:
	UValorAbility_EmberCanister();
};

UCLASS()
class VALOR_API UValorAbility_SmokeCall : public UValorAgentAbility
{
	GENERATED_BODY()

public:
	UValorAbility_SmokeCall();

protected:
	virtual void ActivateAgentAbility(AValorCharacter& Caster, const FValorAbilityCast& InCast) override;
};

UCLASS()
class VALOR_API UValorAbility_MortarRain : public UValorAgentAbility
{
	GENERATED_BODY()

public:
	UValorAbility_MortarRain();

protected:
	virtual void ActivateAgentAbility(AValorCharacter& Caster, const FValorAbilityCast& InCast) override;
};

// === Omen ===

UCLASS()
class VALOR_API UValorAbility_RiftStep : public UValorAbility_Teleport
{
	GENERATED_BODY()

public:
	UValorAbility_RiftStep();
};

UCLASS()
class VALOR_API UValorAbility_GloomWave : public UValorAgentAbility
{
	GENERATED_BODY()

public:
	UValorAbility_GloomWave();

protected:
	virtual void ActivateAgentAbility(AValorCharacter& Caster, const FValorAbilityCast& InCast) override;
};

UCLASS()
class VALOR_API UValorAbility_NightOrb : public UValorAgentAbility
{
	GENERATED_BODY()

public:
	UValorAbility_NightOrb();

protected:
	virtual void ActivateAgentAbility(AValorCharacter& Caster, const FValorAbilityCast& InCast) override;
};

UCLASS()
class VALOR_API UValorAbility_FarGate : public UValorAbility_Teleport
{
	GENERATED_BODY()

public:
	UValorAbility_FarGate();
};

// === Breach ===

UCLASS()
class VALOR_API UValorAbility_ThroughCharge : public UValorAbility_WallPass
{
	GENERATED_BODY()

public:
	UValorAbility_ThroughCharge();
};

UCLASS()
class VALOR_API UValorAbility_WallFlare : public UValorAbility_WallPass
{
	GENERATED_BODY()

public:
	UValorAbility_WallFlare();
};

UCLASS()
class VALOR_API UValorAbility_GroundSwell : public UValorAbility_GroundWave
{
	GENERATED_BODY()

public:
	UValorAbility_GroundSwell();
};

UCLASS()
class VALOR_API UValorAbility_QuakeLine : public UValorAbility_GroundWave
{
	GENERATED_BODY()

public:
	UValorAbility_QuakeLine();
};

// === Phoenix ===

UCLASS()
class VALOR_API UValorAbility_FlameCurtain : public UValorAgentAbility
{
	GENERATED_BODY()

public:
	UValorAbility_FlameCurtain();

protected:
	virtual void ActivateAgentAbility(AValorCharacter& Caster, const FValorAbilityCast& InCast) override;
};

UCLASS()
class VALOR_API UValorAbility_CinderToss : public UValorAbility_Throw
{
	GENERATED_BODY()

public:
	UValorAbility_CinderToss();
};

UCLASS()
class VALOR_API UValorAbility_SunCurve : public UValorAbility_Throw
{
	GENERATED_BODY()

public:
	UValorAbility_SunCurve();
};

UCLASS()
class VALOR_API UValorAbility_SecondFlame : public UValorAgentAbility
{
	GENERATED_BODY()

public:
	UValorAbility_SecondFlame();

protected:
	virtual void ActivateAgentAbility(AValorCharacter& Caster, const FValorAbilityCast& InCast) override;
};

// === 요원 정의 ===

UCLASS()
class VALOR_API UValorAgent_Brimstone : public UValorAgentDefinition
{
	GENERATED_BODY()

public:
	UValorAgent_Brimstone();
};

UCLASS()
class VALOR_API UValorAgent_Omen : public UValorAgentDefinition
{
	GENERATED_BODY()

public:
	UValorAgent_Omen();
};

UCLASS()
class VALOR_API UValorAgent_Breach : public UValorAgentDefinition
{
	GENERATED_BODY()

public:
	UValorAgent_Breach();
};

UCLASS()
class VALOR_API UValorAgent_Phoenix : public UValorAgentDefinition
{
	GENERATED_BODY()

public:
	UValorAgent_Phoenix();
};
