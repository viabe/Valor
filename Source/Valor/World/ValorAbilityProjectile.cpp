#include "World/ValorAbilityProjectile.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "AbilitySystem/ValorAbilityCastTypes.h"
#include "TimerManager.h"

AValorAbilityProjectile::AValorAbilityProjectile()
{
	SetReplicatingMovement(true);
	// 휘는 투척물만 켠다.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	LifetimeSeconds = 10.0f;

	// 벽·바닥에만 부딪히고 캐릭터·카메라·탄 판정은 통과한다.
	Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
	Collision->InitSphereRadius(8.0f);
	Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Collision->SetCollisionObjectType(ECC_WorldDynamic);
	Collision->SetCollisionResponseToAllChannels(ECR_Ignore);
	Collision->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Collision->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	RootComponent = Collision;

	Mesh = AddShape(TEXT("Mesh"), EValorAbilityShape::Sphere);
	Mesh->SetRelativeScale3D(FVector(0.16f));

	Movement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Movement"));
	Movement->UpdatedComponent = Collision;
	Movement->bAutoActivate = false;
	Movement->bRotationFollowsVelocity = true;
}

void AValorAbilityProjectile::BeginPlay()
{
	Super::BeginPlay();

	ValorAbilityVisuals::ApplyColor(*Mesh, EValorAbilitySurface::Solid, Color);
	Movement->ProjectileGravityScale = GravityScale;
	Movement->bShouldBounce = bBounce && !bStickOnHit;
	Movement->Bounciness = Bounciness;
	Movement->Friction = 0.4f;
	Movement->BounceVelocityStopSimulatingThreshold = 60.0f;

	if (HasAuthority())
	{
		Movement->OnProjectileStop.AddDynamic(this, &AValorAbilityProjectile::HandleStop);
		Movement->OnProjectileBounce.AddDynamic(this, &AValorAbilityProjectile::HandleBounce);
	}
}

void AValorAbilityProjectile::Launch(const FVector& Direction, float SpeedScale, float InTurnSign)
{
	if (!HasAuthority())
	{
		return;
	}

	TurnSign = InTurnSign;
	SetActorTickEnabled(TurnSign != 0.0f && TurnDegreesPerSecond > 0.0f);
	Movement->Velocity = Direction.GetSafeNormal() * InitialSpeed * SpeedScale;
	Movement->Activate(true);
	if (FuseSeconds > 0.0f)
	{
		GetWorldTimerManager().SetTimer(FuseTimerHandle, this, &AValorAbilityProjectile::Detonate, FuseSeconds, false);
	}
}

void AValorAbilityProjectile::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (HasAuthority())
	{
		Movement->Velocity = Movement->Velocity.RotateAngleAxis(TurnSign * TurnDegreesPerSecond * DeltaSeconds, FVector::UpVector);
	}
}

void AValorAbilityProjectile::HandleBounce(const FHitResult& ImpactResult, const FVector& ImpactVelocity)
{
	// 붙는 투척물은 튕기지 않고 처음 면에서 멈춘다(HandleStop이 처리).
	if (bDetonateOnFloor && ImpactResult.ImpactNormal.Z > 0.7f)
	{
		Detonate();
	}
}

void AValorAbilityProjectile::HandleStop(const FHitResult& ImpactResult)
{
	if (bStickOnHit || bDetonateOnStop)
	{
		Detonate();
	}
}

void AValorAbilityProjectile::Detonate()
{
	if (!HasAuthority() || bDetonated)
	{
		return;
	}

	bDetonated = true;
	GetWorldTimerManager().ClearTimer(FuseTimerHandle);
	if (PayloadClass)
	{
		FVector Location = GetActorLocation();
		FHitResult Hit;
		if (bPayloadOnGround && GetWorld()->LineTraceSingleByChannel(Hit, Location + FVector(0.0f, 0.0f, 10.0f), Location - FVector(0.0f, 0.0f, 2000.0f), ECC_Visibility, ValorAbilityCastRules::MakeWorldOnlyParams(*GetWorld())))
		{
			Location = Hit.ImpactPoint;
		}
		SpawnChild<AValorAbilityActor>(PayloadClass, Location + FVector(0.0f, 0.0f, PayloadHeightOffset));
	}
	Destroy();
}
