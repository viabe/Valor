#pragma once

#include "CoreMinimal.h"
#include "World/ValorAbilityActor.h"
#include "ValorSmokeCloud.generated.h"

class UStaticMeshComponent;

/**
 * 연막(시야 차단 구). 탄은 막지 않는다(장르 공통: 연막은 시야만 가린다). 수명이 끝나면 사라진다.
 * 바깥 면 + 안쪽을 향한 면(음수 스케일로 뒤집은 구) 두 겹이라 연막 밖에서도 안에서도 너머가 보이지 않는다.
 * 펴지는 시각은 복제하고 지금 반경은 각 머신이 시간으로 계산한다: 화면에 보이는 크기와 서버의 시야 판정이 같다.
 */
UCLASS()
class VALOR_API AValorSmokeCloud : public AValorAbilityActor
{
	GENERATED_BODY()

public:
	AValorSmokeCloud();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;

	// 지금 반경(펴지는 중이면 작다, 펴지기 전이면 0).
	float GetRadius() const;
	float GetFullRadius() const { return RadiusCm; }

	// 이 위치가 연막 안인가(시야 판정·테스트용).
	bool ContainsLocation(const FVector& Location) const { return FVector::DistSquared(Location, GetActorLocation()) < FMath::Square(GetRadius()); }

protected:
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Smoke", meta=(ClampMin="50.0"))
	float RadiusCm = 450.0f;

	// 스폰한 뒤 펴지기 시작할 때까지와, 다 펴지는 데 걸리는 시간(초).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Smoke", meta=(ClampMin="0.0"))
	float OpenDelaySeconds = 0.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Smoke", meta=(ClampMin="0.0"))
	float GrowSeconds = 0.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Smoke")
	FLinearColor Color = FLinearColor(0.35f, 0.35f, 0.37f);

	UPROPERTY(VisibleAnywhere, Category="Valor|Smoke")
	TObjectPtr<UStaticMeshComponent> Mesh;

	// 안쪽 면(안에서 볼 때 보이는 겹).
	UPROPERTY(VisibleAnywhere, Category="Valor|Smoke")
	TObjectPtr<UStaticMeshComponent> InnerMesh;

	UPROPERTY(Replicated)
	float OpenServerTime = 0.0f;

private:
	void ApplyRadius();
};
