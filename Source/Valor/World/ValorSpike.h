#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ValorSpike.generated.h"

class AValorCharacter;
class UAnimSequence;
class USkeletalMeshComponent;

UENUM(BlueprintType)
enum class EValorSpikeState : uint8
{
	Carried,
	Dropped,
	Planted,
	Defused,
	Detonated
};

/**
 * 스파이크(라운드마다 하나, 서버가 스폰). 공격 팀 한 명이 들고 시작한다.
 *
 * 상태: 소지 → (소지자 사망) 떨어짐 → (공격 팀이 밟으면) 소지 → (지점 안에서 4 키 4초) 설치 → (수비가 4 키 7초) 해체 / (45초) 폭발.
 * 입력: 4 키를 누르고 있는 동안 이동 예측 플래그(UValorCharacterMovementComponent::WantsToUseSpike)가 켜진다.
 *   서버와 소유 클라가 같은 플래그 + 같은 복제 상태(스파이크 상태·위치·소지자, 지점 상자)로 "지금 쓸 수 있나"(CanBeUsedBy)를 계산해
 *   설치·해체 중에는 둘 다 이동을 0으로 묶는다(예측과 서버 결과가 같다). 진행은 서버 틱이 쌓고 복제한다(HUD 진행 막대).
 * 규칙 결과(설치 보너스, 라운드 종료)는 경기 게임 모드가 정한다. 이 액터는 상태와 진행만 관리한다.
 * 모델: SK_ValorBeacon(Content/Asset/ValorSpike)과 펼침 애니메이션(4초 = 설치 시간). 설치를 시작한 순간의 소지자 앞 땅에 고정돼 나타나
 *   설치 진행에 맞춰 펼쳐지고, 설치되면 다 펼친 모양으로 남는다. 설치 중에 소지자가 죽으면 그 순간의 모양으로 멈춘 채 떨어진다
 *   (DroppedPlantProgress로 복제, 다시 주워 설치하면 처음부터). 그냥 들고 있다 죽으면 허리 높이에서 땅으로 떨어진다.
 *   애니메이션 위치는 클라가 매 틱 직접 정한다(재생하지 않음). 데디 서버는 모양을 계산하지 않는다.
 * 트레이드오프: 이펙트·소리가 없다. 소지 중(설치 안 할 때)에는 숨긴다(발로란트는 등에 멘다).
 */
UCLASS()
class VALOR_API AValorSpike : public AActor
{
	GENERATED_BODY()

public:
	AValorSpike();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// === 서버 ===
	void GiveTo(AValorCharacter* NewCarrier);
	void DropAt(const FVector& Location);
	// 폭발: 반경 안의 살아 있는 캐릭터를 모두 죽인다.
	void Detonate(float RadiusCm);

	// === 모든 머신 ===
	EValorSpikeState GetState() const { return State; }
	AValorCharacter* GetCarrier() const { return Carrier; }
	AValorCharacter* GetDefuser() const { return Defuser; }
	float GetPlantProgress() const { return PlantProgress; }
	float GetDefuseProgress() const { return DefuseProgress; }
	float GetDefuseCheckpoint() const { return DefuseCheckpoint; }
	float GetPlantSeconds() const { return PlantSeconds; }
	float GetDefuseSeconds() const { return DefuseSeconds; }
	// 떨어진 스파이크의 멈춘 설치 진행(설치 중에 죽었으면 그때 진행, 아니면 0).
	float GetDroppedPlantProgress() const { return DroppedPlantProgress; }
	// 지금 화면의 모델 펼침 비율(0~1)과 보이는지. 데디 서버에서는 항상 0·숨김.
	float GetDisplayedDeployFraction() const { return DisplayedDeployFraction; }
	bool IsModelVisible() const;
	FName GetPlantedSiteName() const { return PlantedSiteName; }

	// 이 캐릭터가 지금 4 키로 스파이크를 쓸 수 있나(설치: 소지자 + 지점 안 + 땅 위, 해체: 설치됨 + 수비 + 가까움). 이동 고정 예측에 쓴다.
	bool CanBeUsedBy(const AValorCharacter& Character) const;

	// 이 캐릭터가 지금 스파이크를 쓰는 중인가(4 키를 누르고 있고 쓸 수 있다).
	static bool IsCharacterUsingSpike(const AValorCharacter& Character);

	static AValorSpike* FindSpike(const UWorld* World);

protected:
	UPROPERTY(EditDefaultsOnly, Category="Valor|Spike", meta=(ClampMin="0.1"))
	float PlantSeconds = 4.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Spike", meta=(ClampMin="0.1"))
	float DefuseSeconds = 7.0f;

	// 해체할 수 있는 거리(스파이크 중심에서 캐릭터 중심까지 수평).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Spike", meta=(ClampMin="10.0"))
	float DefuseRadiusCm = 150.0f;

	// 떨어진 스파이크를 공격 팀이 주울 거리.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Spike", meta=(ClampMin="10.0"))
	float PickupRadiusCm = 100.0f;

	// 설치할 때 캐릭터 몸(캡슐) 앞면과 모델 가장자리 사이 틈. 놓는 거리 = 캡슐 반지름 + 모델 반지름 × 크기 + 이 틈.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Spike", meta=(ClampMin="0.0"))
	float PlantGapCm = 5.0f;

	// 모델 반지름(크기 1일 때, 접힌 모양 기준 약 17cm). 놓는 거리와 벽 앞 여유에 쓴다.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Spike", meta=(ClampMin="1.0"))
	float ModelRadiusCm = 17.0f;

	// 모델 크기 배율(1 = FBX 그대로, 접힌 지름 약 34cm·높이 26cm). 게임 안에서 맞춰 보려면 콘솔 valor.SpikeModelScale.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Spike", meta=(ClampMin="0.1"))
	float ModelScale = 2.5f;

	// 들고 있다 죽었을 때 모델이 떨어지기 시작하는 높이(땅에서).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Spike", meta=(ClampMin="0.0"))
	float DropFallHeightCm = 70.0f;

	UPROPERTY(VisibleAnywhere, Category="Valor|Spike")
	TObjectPtr<USkeletalMeshComponent> Mesh;

	// 펼침 애니메이션(설치 진행에 맞춰 위치를 정한다).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Spike")
	TObjectPtr<UAnimSequence> DeployAnimation;

private:
	void TickServer(float DeltaSeconds);
	void TickVisual(float DeltaSeconds);
	void PlantAt(AValorCharacter& Planter);
	void RefreshVisibility();
	FVector FindGroundBelow(const FVector& Location) const;
	// 설치 자리: 소지자 바로 앞(몸과 겹치지 않게, 벽이면 벽 앞)의 땅, 소지자가 보는 방향. 설치를 시작할 때 한 번 정해 고정한다.
	// 크기는 콘솔 덮어쓰기가 아니라 ModelScale로 계산한다(서버와 클라가 같은 자리).
	FTransform ComputePlantTransform(const AValorCharacter& Planter) const;
	void SetDeployFraction(float Fraction);

	UFUNCTION()
	void OnRep_State();

	UPROPERTY(ReplicatedUsing=OnRep_State)
	EValorSpikeState State = EValorSpikeState::Carried;

	UPROPERTY(ReplicatedUsing=OnRep_State)
	TObjectPtr<AValorCharacter> Carrier;

	UPROPERTY(Replicated)
	TObjectPtr<AValorCharacter> Defuser;

	UPROPERTY(Replicated)
	float PlantProgress = 0.0f;

	UPROPERTY(Replicated)
	float DefuseProgress = 0.0f;

	UPROPERTY(Replicated)
	float DefuseCheckpoint = 0.0f;

	UPROPERTY(Replicated)
	FName PlantedSiteName;

	UPROPERTY(Replicated)
	float DroppedPlantProgress = 0.0f;

	// === 화면(클라·단독) ===
	float DisplayPlantProgress = 0.0f;
	float DisplayedDeployFraction = -1.0f;
	float DropFallHeight = 0.0f;
	float DropFallVelocity = 0.0f;
	EValorSpikeState VisualState = EValorSpikeState::Carried;
};
