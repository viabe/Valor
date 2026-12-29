#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ValorMatchTypes.h"
#include "World/ValorAbilityVisuals.h"
#include "ValorAbilityActor.generated.h"

class AValorCharacter;

/**
 * 스킬로 생기는 모든 물체(투척물, 연막, 섬광, 정찰, 벽, 지속 회복)의 부모.
 * 누가(Instigator) 어느 팀으로 만들었는지 들고 있고, 라운드가 시작되면 경기 모드가 모두 지운다(DestroyAll).
 * 네트워크: 기본 복제(서버가 스폰). 서버 전용 물체는 하위 클래스가 bReplicates를 끈다.
 */
UCLASS(Abstract)
class VALOR_API AValorAbilityActor : public AActor
{
	GENERATED_BODY()

public:
	AValorAbilityActor();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PostInitializeComponents() override;

	// 만든 사람의 팀(스폰할 때 Instigator에서 정해진다).
	EValorTeam GetOwnerTeam() const { return OwnerTeam; }

	// 수명(초). 0이면 스스로 사라지지 않는다. 스폰할 때 기본값으로 SetLifeSpan을 건다.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Ability", meta=(ClampMin="0.0"))
	float LifetimeSeconds = 0.0f;

	// 서버: 월드의 스킬 물체를 모두 지운다(라운드 시작).
	static void DestroyAll(UWorld* World);

	// 서버: 시전자가 만든 것으로 스폰한다(팀·처치 기록이 시전자에게 간다). 초기값은 돌려받은 뒤 같은 프레임에 정하면 첫 복제에 함께 실린다.
	template <typename ActorType>
	static ActorType* SpawnFor(APawn& Caster, TSubclassOf<ActorType> ActorClass, const FVector& Location, const FRotator& Rotation = FRotator::ZeroRotator)
	{
		FActorSpawnParameters Parameters;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Parameters.Instigator = &Caster;
		return Caster.GetWorld()->SpawnActor<ActorType>(ActorClass, Location, Rotation, Parameters);
	}

	// 서버: 이 물체의 시전자가 만든 것으로 다른 효과를 스폰한다(시전자가 나갔어도 된다).
	template <typename ActorType>
	ActorType* SpawnChild(TSubclassOf<ActorType> ActorClass, const FVector& Location) const
	{
		FActorSpawnParameters Parameters;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Parameters.Instigator = GetInstigator();
		return GetWorld()->SpawnActor<ActorType>(ActorClass, Location, FRotator::ZeroRotator, Parameters);
	}

	// 아군과 자기 자신에게 주는 피해 비율(발로란트: 아군 피해는 줄어든다).
	static constexpr float FriendlyDamageScale = 0.33f;

protected:
	// 모든 머신이 같이 쓰는 시간축(서버 동기화 시간).
	double GetSyncedTime() const;

	// 서버: 이 물체의 피해를 준다. 만든 사람이 처치자가 되고 피격 방향은 Origin이다.
	void DealDamage(AValorCharacter& Victim, float Damage, const FVector& Origin);

	// 서버: 같은 팀(자신 포함)인가. 팀이 없으면(데스매치·사격장) 자기 자신만 아군이다.
	bool IsFriendly(const AValorCharacter& Character) const;

	// 충돌 없는 도형 하나를 붙인다(생성자용).
	class UStaticMeshComponent* AddShape(const TCHAR* Name, EValorAbilityShape Shape);

	UPROPERTY(Replicated)
	EValorTeam OwnerTeam = EValorTeam::None;
};
