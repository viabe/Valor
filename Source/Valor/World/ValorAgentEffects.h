#pragma once

#include "CoreMinimal.h"
#include "World/ValorAbilityActor.h"
#include "World/ValorAbilityEffects.h"
#include "World/ValorAbilityProjectile.h"
#include "World/ValorSmokeCloud.h"
#include "ValorAgentEffects.generated.h"

class AValorCharacter;
class UStaticMeshComponent;

// =====================================================================================================
// 네 요원의 스킬 효과. 앞쪽은 여러 스킬이 같이 쓰는 움직임, 뒤쪽은 요원별 수치.
// =====================================================================================================

/**
 * 정해진 방향으로 곧게 가는 효과(벽을 통과). 시작점·방향·시각만 복제하고 지금 위치는 모든 머신이 시간으로 계산한다.
 * 왜: 이동 복제는 빠른 물체가 끊겨 보인다. 길이 정해져 있으니 시간만 같으면 위치도 같다.
 */
UCLASS(Abstract)
class VALOR_API AValorAbilityMover : public AValorAbilityActor
{
	GENERATED_BODY()

public:
	AValorAbilityMover();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;

	// 서버: 스폰 직후 한 번.
	void InitMove(const FVector& InStart, const FVector& InDirection, float InDistanceCm);

	UPROPERTY(EditDefaultsOnly, Category="Valor|Mover", meta=(ClampMin="1.0"))
	float SpeedCmPerSecond = 2000.0f;

	// 스폰한 뒤 움직이기 시작할 때까지(초).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Mover", meta=(ClampMin="0.0"))
	float WindupSeconds = 0.0f;

protected:
	// 모든 머신: 복제된 길을 처음 알게 된 때 한 번(모양을 맞춘다).
	virtual void HandleMoveReady() {}

	// 서버: 이번 틱에 지나간 구간(시작점에서의 거리, cm)과 도착.
	virtual void HandleAdvance(float FromCm, float ToCm) {}
	virtual void HandleArrived() {}

	FVector GetPointAt(float Centimeters) const { return FVector(Start) + (FVector(Direction) * Centimeters); }

	UPROPERTY(Replicated)
	FVector_NetQuantize Start;

	UPROPERTY(Replicated)
	FVector_NetQuantizeNormal Direction = FVector::ForwardVector;

	UPROPERTY(Replicated)
	float DistanceCm = 0.0f;

	UPROPERTY(Replicated)
	float StartServerTime = 0.0f;

	// 서버: 이미 맞은 캐릭터(한 번만 맞는다).
	TSet<TWeakObjectPtr<AValorCharacter>> AffectedCharacters;

private:
	float TraveledCm = 0.0f;
	bool bMoveReady = false;
};

/** 땅을 따라 번지는 파동: 지나간 폭 안의 캐릭터를 어지럽게 하고, 띄울 수도 있다. 벽을 통과한다. */
UCLASS()
class VALOR_API AValorGroundWave : public AValorAbilityMover
{
	GENERATED_BODY()

public:
	AValorGroundWave();

	UPROPERTY(EditDefaultsOnly, Category="Valor|Wave", meta=(ClampMin="10.0"))
	float HalfWidthCm = 375.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Wave", meta=(ClampMin="0.0"))
	float DazeSeconds = 3.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Wave", meta=(ClampMin="0.0"))
	float KnockUpSpeed = 0.0f;

protected:
	virtual void HandleMoveReady() override;
	virtual void HandleAdvance(float FromCm, float ToCm) override;

	// 지나갈 땅 전체(예고)와 파동 앞머리.
	UPROPERTY(VisibleAnywhere, Category="Valor|Wave")
	TObjectPtr<UStaticMeshComponent> StripMesh;

	UPROPERTY(VisibleAnywhere, Category="Valor|Wave")
	TObjectPtr<UStaticMeshComponent> FrontMesh;
};

/** 벽 너머에 박혀 조금 뒤 터지는 장치. 피해를 주거나(여러 번 가능), 터진 자리에 다른 효과(섬광)를 만든다. */
UCLASS()
class VALOR_API AValorWallCharge : public AValorAbilityActor
{
	GENERATED_BODY()

public:
	AValorWallCharge();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Charge", meta=(ClampMin="0.05"))
	float FuseSeconds = 1.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Charge", meta=(ClampMin="1"))
	int32 BlastCount = 1;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Charge", meta=(ClampMin="0.05"))
	float BlastIntervalSeconds = 0.5f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Charge", meta=(ClampMin="0.0"))
	float BlastDamage = 0.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Charge", meta=(ClampMin="0.0"))
	float RadiusCm = 0.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Charge")
	TSubclassOf<AValorAbilityActor> PayloadClass;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Charge")
	FLinearColor Color = FLinearColor(1.0f, 0.45f, 0.1f, 0.25f);

protected:
	UFUNCTION()
	void OnRep_BlastsDone();

	void Blast();

	UPROPERTY(ReplicatedUsing=OnRep_BlastsDone)
	uint8 BlastsDone = 0;

	UPROPERTY(VisibleAnywhere, Category="Valor|Charge")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, Category="Valor|Charge")
	TObjectPtr<UStaticMeshComponent> AreaMesh;

private:
	FTimerHandle BlastTimerHandle;
	FTimerHandle FadeTimerHandle;
};

/** 순간이동할 자리의 표시. 시간이 되면 시전자를 옮기고, 시전이 끊기면(취소·사망) 그냥 사라진다. */
UCLASS()
class VALOR_API AValorTeleportMarker : public AValorAbilityActor
{
	GENERATED_BODY()

public:
	AValorTeleportMarker();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	// 서버: 스폰 직후 한 번.
	void Begin(AValorCharacter& Caster, float DelaySeconds);

protected:
	UPROPERTY(VisibleAnywhere, Category="Valor|Teleport")
	TObjectPtr<UStaticMeshComponent> Mesh;

private:
	double ArriveTime = 0.0;
	int32 CastSerial = 0;
};

// ======================================================================================
// Brimstone
// ======================================================================================

// 보급 신호기의 회복 지대.
UCLASS()
class VALOR_API AValorZone_Supply : public AValorAreaZone
{
	GENERATED_BODY()

public:
	AValorZone_Supply();
};

UCLASS()
class VALOR_API AValorProjectile_SupplyRelay : public AValorAbilityProjectile
{
	GENERATED_BODY()

public:
	AValorProjectile_SupplyRelay();
};

UCLASS()
class VALOR_API AValorZone_Ember : public AValorAreaZone
{
	GENERATED_BODY()

public:
	AValorZone_Ember();
};

UCLASS()
class VALOR_API AValorProjectile_EmberCanister : public AValorAbilityProjectile
{
	GENERATED_BODY()

public:
	AValorProjectile_EmberCanister();
};

// 하늘에서 내려와 펴지는 연막.
UCLASS()
class VALOR_API AValorSmokeCloud_Call : public AValorSmokeCloud
{
	GENERATED_BODY()

public:
	AValorSmokeCloud_Call();
};

/**
 * 포격: 예고 뒤 원 안에 포탄이 차례로 떨어진다. 떨어질 자리는 씨앗 하나로 정해지므로 씨앗만 복제하면
 * 모든 화면에 같은 포탄이 같은 때 떨어지고 서버 피해와도 맞는다.
 */
UCLASS()
class VALOR_API AValorMortarStrike : public AValorAbilityActor
{
	GENERATED_BODY()

public:
	AValorMortarStrike();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Mortar", meta=(ClampMin="50.0"))
	float RadiusCm = 900.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Mortar", meta=(ClampMin="0.0"))
	float WarningSeconds = 1.8f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Mortar", meta=(ClampMin="1", ClampMax="64"))
	int32 ShellCount = 14;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Mortar", meta=(ClampMin="0.05"))
	float ShellIntervalSeconds = 0.25f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Mortar", meta=(ClampMin="10.0"))
	float ShellRadiusCm = 380.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Mortar", meta=(ClampMin="0.0"))
	float ShellDamage = 70.0f;

	FVector GetShellLocation(int32 Index) const;

protected:
	UPROPERTY(Replicated)
	int32 Seed = 0;

	UPROPERTY(Replicated)
	float StartServerTime = 0.0f;

	UPROPERTY(VisibleAnywhere, Category="Valor|Mortar")
	TObjectPtr<UStaticMeshComponent> AreaMesh;

	// 떨어지는 포탄과 터지는 불(동시에 보이는 수만큼 돌려 쓴다).
	UPROPERTY(VisibleAnywhere, Category="Valor|Mortar")
	TObjectPtr<UStaticMeshComponent> ShellMeshes[4];

private:
	int32 LandedShells = 0;
};

// ======================================================================================
// Omen
// ======================================================================================

// 벽을 지나가는 어둠의 파도: 닿으면 근시.
UCLASS()
class VALOR_API AValorGloomWave : public AValorAbilityMover
{
	GENERATED_BODY()

public:
	AValorGloomWave();

	UPROPERTY(EditDefaultsOnly, Category="Valor|Gloom", meta=(ClampMin="10.0"))
	float RadiusCm = 260.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Gloom", meta=(ClampMin="0.0"))
	float NearsightSeconds = 2.2f;

protected:
	virtual void HandleMoveReady() override;
	virtual void HandleAdvance(float FromCm, float ToCm) override;

	UPROPERTY(VisibleAnywhere, Category="Valor|Gloom")
	TObjectPtr<UStaticMeshComponent> Mesh;
};

UCLASS()
class VALOR_API AValorSmokeCloud_Night : public AValorSmokeCloud
{
	GENERATED_BODY()

public:
	AValorSmokeCloud_Night();
};

// 정한 거리까지 날아가 연막이 되는 구.
UCLASS()
class VALOR_API AValorNightOrb : public AValorAbilityMover
{
	GENERATED_BODY()

public:
	AValorNightOrb();

protected:
	virtual void HandleMoveReady() override;
	virtual void HandleArrived() override;

	UPROPERTY(VisibleAnywhere, Category="Valor|Orb")
	TObjectPtr<UStaticMeshComponent> Mesh;
};

// ======================================================================================
// Breach
// ======================================================================================

UCLASS()
class VALOR_API AValorWallCharge_Through : public AValorWallCharge
{
	GENERATED_BODY()

public:
	AValorWallCharge_Through();
};

UCLASS()
class VALOR_API AValorWallCharge_Flare : public AValorWallCharge
{
	GENERATED_BODY()

public:
	AValorWallCharge_Flare();
};

UCLASS()
class VALOR_API AValorGroundWave_Swell : public AValorGroundWave
{
	GENERATED_BODY()

public:
	AValorGroundWave_Swell();
};

UCLASS()
class VALOR_API AValorGroundWave_Quake : public AValorGroundWave
{
	GENERATED_BODY()

public:
	AValorGroundWave_Quake();
};

// ======================================================================================
// Phoenix
// ======================================================================================

/**
 * 불의 벽: 시전자가 버튼을 누르고 있는 동안 시선 쪽으로 휘며 자란다. 시야를 막고, 닿으면 피해, 시전자는 회복한다.
 * 서버가 마디(바닥 점)를 하나씩 더하고 마디 목록을 복제한다. 모양·시야 판정은 마디로만 계산하므로 서버와 화면이 같다.
 */
UCLASS()
class VALOR_API AValorFlameCurtain : public AValorAbilityActor
{
	GENERATED_BODY()

public:
	AValorFlameCurtain();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;

	// 서버: 스폰 직후 한 번.
	void Begin(AValorCharacter& Caster, const FVector& Ground, float Yaw);

	bool BlocksSight(const FVector& From, const FVector& To) const;
	const TArray<FVector_NetQuantize>& GetNodes() const { return Nodes; }

	UPROPERTY(EditDefaultsOnly, Category="Valor|Curtain", meta=(ClampMin="100.0"))
	float LengthCm = 2100.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Curtain", meta=(ClampMin="50.0"))
	float HeightCm = 320.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Curtain", meta=(ClampMin="20.0"))
	float NodeSpacingCm = 100.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Curtain", meta=(ClampMin="100.0"))
	float GrowSpeed = 1500.0f;

	// 시선을 따라 도는 속도 한도(도/초).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Curtain", meta=(ClampMin="0.0"))
	float TurnDegreesPerSecond = 110.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Curtain", meta=(ClampMin="0.0"))
	float DamagePerSecond = 30.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Curtain", meta=(ClampMin="0.0"))
	float OwnerHealPerSecond = 7.0f;

protected:
	UFUNCTION()
	void OnRep_Nodes();

	void AddNode(const FVector& Ground);
	void BurnTouching(float DeltaSeconds);

	UPROPERTY(ReplicatedUsing=OnRep_Nodes)
	TArray<FVector_NetQuantize> Nodes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Segments;

private:
	float HeadYaw = 0.0f;
	float GrownCm = 0.0f;
	int32 CastSerial = 0;
	float BurnAccumulated = 0.0f;
};

UCLASS()
class VALOR_API AValorZone_Cinder : public AValorAreaZone
{
	GENERATED_BODY()

public:
	AValorZone_Cinder();
};

UCLASS()
class VALOR_API AValorProjectile_CinderToss : public AValorAbilityProjectile
{
	GENERATED_BODY()

public:
	AValorProjectile_CinderToss();
};

UCLASS()
class VALOR_API AValorFlashBurst_Sun : public AValorFlashBurst
{
	GENERATED_BODY()

public:
	AValorFlashBurst_Sun();
};

// 옆으로 휘어 가다 터지는 섬광(왼쪽·오른쪽은 던질 때 정한다).
UCLASS()
class VALOR_API AValorProjectile_SunCurve : public AValorAbilityProjectile
{
	GENERATED_BODY()

public:
	AValorProjectile_SunCurve();
};

/** 되돌아올 자리: 시간이 끝나거나 그 전에 죽으면 시전자가 가득 찬 체력으로 여기로 돌아온다. */
UCLASS()
class VALOR_API AValorFlameReturn : public AValorAbilityActor
{
	GENERATED_BODY()

public:
	AValorFlameReturn();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;

	// 서버: 스폰 직후 한 번.
	void Begin(AValorCharacter& Caster);

	// 서버: 시전자를 되돌린다(사망 처리 직전 또는 시간 종료).
	void Return();

	// 이 캐릭터가 돌아갈 수 있는 자리(없으면 nullptr).
	static AValorFlameReturn* FindFor(const AValorCharacter& Character);

	UPROPERTY(EditDefaultsOnly, Category="Valor|Return", meta=(ClampMin="0.5"))
	float DurationSeconds = 10.0f;

	float GetRemainingSeconds() const;

protected:
	UPROPERTY(Replicated)
	float EndServerTime = 0.0f;

	UPROPERTY(VisibleAnywhere, Category="Valor|Return")
	TObjectPtr<UStaticMeshComponent> Mesh;

private:
	FTimerHandle ReturnTimerHandle;
	float SavedShield = 0.0f;
};
