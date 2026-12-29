#include "World/ValorAbilityEffects.h"

#include "AbilitySystem/ValorAgentTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "Player/ValorBotController.h"
#include "Player/ValorPlayerController.h"
#include "Player/ValorPlayerState.h"
#include "TimerManager.h"
#include "ValorCharacter.h"
#include "World/ValorAgentEffects.h"
#include "World/ValorSmokeCloud.h"

namespace ValorAbilityEffects
{
	bool IsSightBlocked(const UWorld& World, const FVector& From, const FVector& To)
	{
		for (TActorIterator<AValorSmokeCloud> It(&World); It; ++It)
		{
			// 연막 안을 지나가는 선은 가린다(선분과 구의 최근접 거리). 한쪽 끝이 안에 있으면 가까운 것은 보인다.
			const FVector Closest = FMath::ClosestPointOnSegment(It->GetActorLocation(), From, To);
			if (It->ContainsLocation(Closest) && !It->ContainsLocation(From) && !It->ContainsLocation(To))
			{
				return true;
			}
		}
		for (TActorIterator<AValorFlameCurtain> It(&World); It; ++It)
		{
			if (It->BlocksSight(From, To))
			{
				return true;
			}
		}
		return false;
	}

	bool HasLineOfSight(const UWorld* World, const FVector& From, const AValorCharacter& Character, const AActor* IgnoreActor)
	{
		return !IsSightBlocked(*World, From, Character.GetPawnViewLocation()) && HasClearPath(World, From, Character, IgnoreActor);
	}

	bool HasClearPath(const UWorld* World, const FVector& From, const AValorCharacter& Character, const AActor* IgnoreActor)
	{
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ValorAbilityLineOfSight), false, IgnoreActor);
		for (TActorIterator<AValorCharacter> It(World); It; ++It)
		{
			QueryParams.AddIgnoredActor(*It);
		}
		FHitResult Hit;
		return !World->LineTraceSingleByChannel(Hit, From, Character.GetPawnViewLocation(), ECC_Visibility, QueryParams);
	}

	namespace
	{
		// 상태 이상을 받을 수 있나. 만든 사람은 빠지고, 적이면 어시스트 기록도 남긴다.
		bool CanAffect(AValorCharacter& Victim, APawn& Source, float Seconds)
		{
			if (!Victim.HasAuthority() || !Victim.IsAlive() || &Victim == &Source || Seconds <= 0.0f)
			{
				return false;
			}
			if (!ValorTeams::AreAllies(&Victim, &Source))
			{
				Victim.RecordUtilityContribution(Source.GetPlayerState<AValorPlayerState>(), Victim.GetWorld()->GetTimeSeconds() + Seconds);
			}
			return true;
		}
	}

	void ApplyDaze(AValorCharacter& Victim, APawn& Source, float Seconds)
	{
		if (!CanAffect(Victim, Source, Seconds))
		{
			return;
		}
		if (AValorDazeEffect* Effect = AValorAbilityActor::SpawnFor<AValorDazeEffect>(Source, AValorDazeEffect::StaticClass(), Victim.GetActorLocation()))
		{
			Effect->Begin(Victim, Seconds);
		}
		if (AValorPlayerController* Controller = Cast<AValorPlayerController>(Victim.GetController()))
		{
			Controller->ClientDazed(Seconds);
		}
		else if (AValorBotController* BotController = Cast<AValorBotController>(Victim.GetController()))
		{
			// 봇은 화면이 없으므로 "못 보는 시간"으로 받는다. 어지러우면 절반만 놓친다.
			BotController->NotifyFlashed(Seconds * 0.5f);
		}
	}

	void ApplyNearsight(AValorCharacter& Victim, APawn& Source, float Seconds)
	{
		if (!CanAffect(Victim, Source, Seconds))
		{
			return;
		}
		if (AValorPlayerController* Controller = Cast<AValorPlayerController>(Victim.GetController()))
		{
			Controller->ClientNearsighted(Seconds);
		}
		else if (AValorBotController* BotController = Cast<AValorBotController>(Victim.GetController()))
		{
			BotController->NotifyFlashed(Seconds);
		}
	}
}

// ======================================================================================
// 섬광
// ======================================================================================

AValorFlashBurst::AValorFlashBurst()
{
	LifetimeSeconds = 0.5f;
	Mesh = AddShape(TEXT("Mesh"), EValorAbilityShape::Sphere);
	Mesh->SetRelativeScale3D(FVector(1.2f));
}

void AValorFlashBurst::BeginPlay()
{
	Super::BeginPlay();

	ValorAbilityVisuals::ApplyColor(*Mesh, EValorAbilitySurface::Ghost, FLinearColor(1.0f, 1.0f, 0.9f, 0.9f));
	if (!HasAuthority())
	{
		return;
	}

	AValorPlayerState* SourceState = GetInstigator() ? GetInstigator()->GetPlayerState<AValorPlayerState>() : nullptr;
	for (TActorIterator<AValorCharacter> It(GetWorld()); It; ++It)
	{
		AValorPlayerController* ValorController = Cast<AValorPlayerController>(It->GetController());
		if (!It->IsAlive())
		{
			continue;
		}

		// 시선(서버가 아는 조준 방향)과 섬광 방향 사이 각도. 정면에 가까울수록 오래 눈부시다.
		const FVector Eye = It->GetPawnViewLocation();
		const FVector ToFlash = (GetActorLocation() - Eye).GetSafeNormal();
		const float AngleDegrees = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(It->GetBaseAimRotation().Vector() | ToFlash, -1.0f, 1.0f)));
		const bool bVisible = ValorAbilityEffects::HasLineOfSight(GetWorld(), GetActorLocation(), **It, this);
		const float Seconds = ValorAbilityRules::ComputeFlashSeconds(AngleDegrees, bVisible, FVector::Dist(Eye, GetActorLocation()), RadiusCm, FullBlindSeconds, PartialBlindSeconds);
		if (Seconds <= 0.0f)
		{
			continue;
		}
		// 화면은 사람에게만 하얗게(봇은 화면이 없다). 어시스트 기록은 눈부신 적 모두(봇 포함).
		if (ValorController)
		{
			ValorController->ClientFlashed(Seconds);
		}
		else if (AValorBotController* BotController = Cast<AValorBotController>(It->GetController()))
		{
			// 봇은 화면 대신 "못 보는 시간"으로 받는다(그동안 표적을 잃고 쏘지 않는다).
			BotController->NotifyFlashed(Seconds);
		}
		if (SourceState && OwnerTeam != EValorTeam::None && ValorTeams::GetTeamOf(*It) != OwnerTeam)
		{
			It->RecordUtilityContribution(SourceState, GetWorld()->GetTimeSeconds() + Seconds);
		}
	}
}

// ======================================================================================
// 정찰
// ======================================================================================

AValorReconPulse::AValorReconPulse()
{
	LifetimeSeconds = 0.5f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AValorReconPulse::BeginPlay()
{
	Super::BeginPlay();

	if (!HasAuthority() || OwnerTeam == EValorTeam::None)
	{
		return;
	}

	for (TActorIterator<AValorCharacter> It(GetWorld()); It; ++It)
	{
		const EValorTeam CharacterTeam = ValorTeams::GetTeamOf(*It);
		if (It->IsAlive() && CharacterTeam != EValorTeam::None && CharacterTeam != OwnerTeam
			&& FVector::Dist(It->GetActorLocation(), GetActorLocation()) <= RadiusCm
			&& ValorAbilityEffects::HasLineOfSight(GetWorld(), GetActorLocation(), **It, this))
		{
			It->RevealToTeam(OwnerTeam, RevealSeconds);
			It->RecordUtilityContribution(GetInstigator() ? GetInstigator()->GetPlayerState<AValorPlayerState>() : nullptr, GetWorld()->GetTimeSeconds() + RevealSeconds);
		}
	}
}

// ======================================================================================
// 벽
// ======================================================================================

AValorAbilityWall::AValorAbilityWall()
{
	LifetimeSeconds = 20.0f;

	// 캐릭터·탄(Visibility)·카메라를 막는다.
	Mesh = AddShape(TEXT("Mesh"), EValorAbilityShape::Cube);
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Mesh->SetCollisionObjectType(ECC_WorldDynamic);
	Mesh->SetCollisionResponseToAllChannels(ECR_Block);
	Mesh->SetCastShadow(true);
}

void AValorAbilityWall::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AValorAbilityWall, Health);
}

void AValorAbilityWall::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// 기본 정육면체는 100cm, 중심이 액터 위치다(세우는 스킬이 바닥에서 높이 절반 위에 둔다).
	Mesh->SetWorldScale3D(Size / 100.0f);
	Health = MaxHealth;
}

void AValorAbilityWall::ApplyWallDamage(float Damage)
{
	if (!HasAuthority() || Damage <= 0.0f || Health <= 0.0f)
	{
		return;
	}

	Health = FMath::Max(0.0f, Health - Damage);
	if (Health <= 0.0f)
	{
		Destroy();
	}
}

// ======================================================================================
// 바닥 지대
// ======================================================================================

AValorAreaZone::AValorAreaZone()
{
	PrimaryActorTick.bCanEverTick = true;
	LifetimeSeconds = 4.0f;
	Mesh = AddShape(TEXT("Mesh"), EValorAbilityShape::Cylinder);
}

void AValorAreaZone::BeginPlay()
{
	Super::BeginPlay();

	// 기본 원기둥은 지름 100cm·높이 100cm. 바닥에 얇게 깐 원판으로 보이게 한다.
	Mesh->SetWorldScale3D(FVector(RadiusCm / 50.0f, RadiusCm / 50.0f, 0.12f));
	ValorAbilityVisuals::ApplyColor(*Mesh, EValorAbilitySurface::Ghost, Color);
	SetActorTickEnabled(HasAuthority());
}

void AValorAreaZone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	Accumulated += DeltaSeconds;
	while (Accumulated >= TickSeconds)
	{
		Accumulated -= TickSeconds;

		// 피해로 캐릭터가 사라질 수 있어 먼저 모은다.
		TArray<AValorCharacter*> Inside;
		for (TActorIterator<AValorCharacter> It(GetWorld()); It; ++It)
		{
			const FVector Offset = It->GetActorLocation() - GetActorLocation();
			if (It->IsAlive() && Offset.Size2D() <= RadiusCm && FMath::Abs(Offset.Z) <= 200.0f)
			{
				Inside.Add(*It);
			}
		}

		for (AValorCharacter* Character : Inside)
		{
			if (Character == GetInstigator() && OwnerHealPerSecond > 0.0f)
			{
				Character->HealByAbility(OwnerHealPerSecond * TickSeconds, nullptr);
				continue;
			}
			if (TeamHealPerSecond > 0.0f && IsFriendly(*Character))
			{
				Character->HealByAbility(TeamHealPerSecond * TickSeconds, GetInstigator() ? GetInstigator()->GetPlayerState<AValorPlayerState>() : nullptr);
			}
			if (DamagePerSecond > 0.0f)
			{
				DealDamage(*Character, DamagePerSecond * TickSeconds, GetActorLocation());
			}
		}
	}
}

// ======================================================================================
// 어지러움
// ======================================================================================

AValorDazeEffect::AValorDazeEffect()
{
	bReplicates = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AValorDazeEffect::Begin(AValorCharacter& InVictim, float Seconds)
{
	Victim = &InVictim;
	EndTime = GetWorld()->GetTimeSeconds() + Seconds;
	// 감속 한 번은 0.3초 동안 최대로 유지되고 0.5초에 끝난다. 그 안에 다시 걸면 끊기지 않는다.
	GetWorldTimerManager().SetTimer(PulseTimerHandle, this, &AValorDazeEffect::Pulse, 0.25f, true, 0.0f);
	Pulse();
}

void AValorDazeEffect::Pulse()
{
	AValorCharacter* Character = Victim.Get();
	if (!Character || !Character->IsAlive() || GetWorld()->GetTimeSeconds() >= EndTime)
	{
		Destroy();
		return;
	}
	Character->ApplyBulletTag(SlowStrength);
}
