#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ValorViewEffectsComponent.generated.h"

class UStaticMeshComponent;

/**
 * 상태 이상 화면 효과(로컬 플레이어 컨트롤러 전용): 어지러움(번짐·어두운 가장자리)과 근시(가까운 곳만 보이는 어두운 구).
 * 네트워크: 서버가 시간만 보내고 화면은 로컬에서 만든다. 걸려 있는 동안만 Tick이 켜진다.
 */
UCLASS()
class VALOR_API UValorViewEffectsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UValorViewEffectsComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	void AddDaze(float Seconds);
	void AddNearsight(float Seconds);

	// 지금 세기(0~1). 끝나기 직전에 걷힌다.
	float GetDazeAlpha() const;
	float GetNearsightAlpha() const;

	// 근시일 때 보이는 거리(cm).
	UPROPERTY(EditDefaultsOnly, Category="Valor|View", meta=(ClampMin="100.0"))
	float NearsightRangeCm = 550.0f;

private:
	float GetAlpha(double EndTime, float FadeSeconds) const;
	void Apply(float Daze, float Nearsight);

	double DazeEndTime = -1.0;
	double NearsightEndTime = -1.0;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> DarkSphere;
};
