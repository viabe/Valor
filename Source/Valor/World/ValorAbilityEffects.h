#pragma once

#include "CoreMinimal.h"
#include "World/ValorAbilityActor.h"
#include "ValorAbilityEffects.generated.h"

class AValorCharacter;
class UStaticMeshComponent;

/** 스킬 효과가 같이 쓰는 서버 규칙: 시야 가림과 상태 이상. */
namespace ValorAbilityEffects
{
	// 두 점 사이가 연막이나 불의 벽에 가렸나(벽·바닥은 보지 않는다). 섬광·정찰·봇 시야·핑이 모두 이 규칙을 쓴다.
	VALOR_API bool IsSightBlocked(const UWorld& World, const FVector& From, const FVector& To);

	// 효과 지점에서 캐릭터 눈까지 가림이 없나(벽 + 위 규칙).
	VALOR_API bool HasLineOfSight(const UWorld* World, const FVector& From, const AValorCharacter& Character, const AActor* IgnoreActor);

	// 벽·바닥만 본다(폭발은 연막이 막지 않는다).
	VALOR_API bool HasClearPath(const UWorld* World, const FVector& From, const AValorCharacter& Character, const AActor* IgnoreActor);

	// 어지러움: 느려지고 화면이 번진다. 근시: 가까운 곳만 보인다. 만든 사람에게는 걸리지 않고 아군에게는 걸린다(발로란트와 같음).
	VALOR_API void ApplyDaze(AValorCharacter& Victim, APawn& Source, float Seconds);
	VALOR_API void ApplyNearsight(AValorCharacter& Victim, APawn& Source, float Seconds);
}

/**
 * 섬광 효과(투척물이 터뜨림). 터지는 순간 서버가 반경 안의 플레이어마다 "가림 없이 보이는가 + 시선과의 각도"로 눈부심 시간을 정하고
 * 그 플레이어 컨트롤러에게만 보낸다(ClientFlashed). 아군·자기 자신도 눈이 부시다(장르 공통).
 * 눈부심은 화면 연출이다(서버 판정은 바꾸지 않는다). 규칙: ValorAbilityRules::ComputeFlashSeconds.
 */
UCLASS()
class VALOR_API AValorFlashBurst : public AValorAbilityActor
{
	GENERATED_BODY()

public:
	AValorFlashBurst();

	virtual void BeginPlay() override;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Flash", meta=(ClampMin="0.0"))
	float RadiusCm = 2500.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Flash", meta=(ClampMin="0.0"))
	float FullBlindSeconds = 1.75f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Flash", meta=(ClampMin="0.0"))
	float PartialBlindSeconds = 0.6f;

protected:
	UPROPERTY(VisibleAnywhere, Category="Valor|Flash")
	TObjectPtr<UStaticMeshComponent> Mesh;
};

/**
 * 정찰 효과: 반경 안, 가림 없이 보이는 적을 만든 사람의 팀 화면에 RevealSeconds 동안 표시한다(벽 너머로 보이는 표시).
 * 표시는 캐릭터의 복제 값(RevealedToTeam, 끝나는 서버 시각)이라 그 팀 모든 사람의 HUD가 같은 것을 본다.
 * 지금 네 요원은 쓰지 않는다. 정찰 요원을 더할 때 쓸 부품이다.
 */
UCLASS()
class VALOR_API AValorReconPulse : public AValorAbilityActor
{
	GENERATED_BODY()

public:
	AValorReconPulse();

	virtual void BeginPlay() override;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Recon", meta=(ClampMin="0.0"))
	float RadiusCm = 1500.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Recon", meta=(ClampMin="0.0"))
	float RevealSeconds = 3.0f;
};

/**
 * 벽: 캐릭터와 탄(Visibility 트레이스)을 막고, 체력이 다 깎이면 부서진다. 수명이 끝나도 사라진다.
 * 탄 피해: 서버 히트스캔이 벽에 막히면 그 무기의 몸통 피해를 벽에 준다(UValorCombatComponent).
 * 지금 네 요원은 쓰지 않는다. 벽을 세우는 요원을 더할 때 쓸 부품이다.
 */
UCLASS()
class VALOR_API AValorAbilityWall : public AValorAbilityActor
{
	GENERATED_BODY()

public:
	AValorAbilityWall();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// 서버 전용.
	void ApplyWallDamage(float Damage);
	float GetHealth() const { return Health; }

	UPROPERTY(EditDefaultsOnly, Category="Valor|Wall", meta=(ClampMin="1.0"))
	float MaxHealth = 800.0f;

	// 벽 크기(cm): 너비, 두께, 높이.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Wall")
	FVector Size = FVector(30.0f, 500.0f, 300.0f);

protected:
	virtual void PostInitializeComponents() override;

	UPROPERTY(VisibleAnywhere, Category="Valor|Wall")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(Replicated)
	float Health = 0.0f;
};

/**
 * 바닥 지대: 반경 안 살아 있는 캐릭터에게 TickSeconds마다 피해를 주거나 회복시킨다. 수명이 끝나면 사라진다.
 * 피해는 모두에게(아군·자신은 줄어든 피해), 회복은 같은 팀에게만. OwnerHealPerSecond가 있으면 만든 사람은 피해 대신 회복한다.
 */
UCLASS()
class VALOR_API AValorAreaZone : public AValorAbilityActor
{
	GENERATED_BODY()

public:
	AValorAreaZone();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Zone", meta=(ClampMin="10.0"))
	float RadiusCm = 350.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Zone", meta=(ClampMin="0.0"))
	float DamagePerSecond = 0.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Zone", meta=(ClampMin="0.0"))
	float TeamHealPerSecond = 0.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Zone", meta=(ClampMin="0.0"))
	float OwnerHealPerSecond = 0.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Zone", meta=(ClampMin="0.05"))
	float TickSeconds = 0.25f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Zone")
	FLinearColor Color = FLinearColor(1.0f, 0.35f, 0.05f, 0.55f);

protected:
	UPROPERTY(VisibleAnywhere, Category="Valor|Zone")
	TObjectPtr<UStaticMeshComponent> Mesh;

private:
	float Accumulated = 0.0f;
};

/**
 * 어지러움이 이어지는 동안 피격 감속을 계속 걸어 주는 서버 전용 물체. 감속은 이미 이동 예측에 맞춰진 길(ApplyBulletTag)을 그대로 쓴다.
 */
UCLASS()
class VALOR_API AValorDazeEffect : public AValorAbilityActor
{
	GENERATED_BODY()

public:
	AValorDazeEffect();

	void Begin(AValorCharacter& InVictim, float Seconds);

	UPROPERTY(EditDefaultsOnly, Category="Valor|Daze", meta=(ClampMin="0.0", ClampMax="1.0"))
	float SlowStrength = 0.5f;

private:
	void Pulse();

	TWeakObjectPtr<AValorCharacter> Victim;
	double EndTime = 0.0;
	FTimerHandle PulseTimerHandle;
};
