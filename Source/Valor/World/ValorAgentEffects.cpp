#include "World/ValorAgentEffects.h"

#include "AbilitySystem/ValorAbilityCastTypes.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/ValorAbilityCastComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ValorCharacter.h"

namespace
{
	const AValorCharacter* GetCaster(const AActor& Effect)
	{
		return Cast<AValorCharacter>(Effect.GetInstigator());
	}

	// 피해·상태 이상으로 캐릭터가 사라질 수 있어 대상을 먼저 모은다.
	template <typename PredicateType>
	TArray<AValorCharacter*> CollectAlive(const UWorld& World, PredicateType Predicate)
	{
		TArray<AValorCharacter*> Result;
		for (TActorIterator<AValorCharacter> It(&World); It; ++It)
		{
			if (It->IsAlive() && Predicate(**It))
			{
				Result.Add(*It);
			}
		}
		return Result;
	}

	double DistanceToSegment2D(const FVector& Point, const FVector& A, const FVector& B)
	{
		return FVector::Dist2D(Point, FMath::ClosestPointOnSegment(FVector(Point.X, Point.Y, 0.0), FVector(A.X, A.Y, 0.0), FVector(B.X, B.Y, 0.0)));
	}
}

// ======================================================================================
// 곧게 가는 효과
// ======================================================================================

AValorAbilityMover::AValorAbilityMover()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AValorAbilityMover::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(AValorAbilityMover, Start, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(AValorAbilityMover, Direction, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(AValorAbilityMover, DistanceCm, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(AValorAbilityMover, StartServerTime, COND_InitialOnly);
}

void AValorAbilityMover::InitMove(const FVector& InStart, const FVector& InDirection, float InDistanceCm)
{
	Start = InStart;
	Direction = InDirection.GetSafeNormal();
	DistanceCm = InDistanceCm;
	StartServerTime = static_cast<float>(GetSyncedTime()) + WindupSeconds;
	SetActorLocationAndRotation(InStart, FVector(Direction).Rotation());
}

void AValorAbilityMover::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (DistanceCm <= 0.0f)
	{
		return;
	}
	if (!bMoveReady)
	{
		bMoveReady = true;
		HandleMoveReady();
	}

	const float NewTraveled = static_cast<float>(FMath::Clamp((GetSyncedTime() - StartServerTime) * SpeedCmPerSecond, 0.0, static_cast<double>(DistanceCm)));
	SetActorLocationAndRotation(GetPointAt(NewTraveled), FVector(Direction).Rotation());
	if (!HasAuthority())
	{
		// 도착한 뒤 서버의 제거 소식이 오기 전까지 끝에 멈춰 보이지 않게 한다.
		SetActorHiddenInGame(NewTraveled >= DistanceCm);
		return;
	}

	if (NewTraveled > TraveledCm)
	{
		HandleAdvance(TraveledCm, NewTraveled);
		TraveledCm = NewTraveled;
	}
	if (TraveledCm >= DistanceCm)
	{
		HandleArrived();
		Destroy();
	}
}

// ======================================================================================
// 땅의 파동
// ======================================================================================

AValorGroundWave::AValorGroundWave()
{
	StripMesh = AddShape(TEXT("Strip"), EValorAbilityShape::Cube);
	StripMesh->SetUsingAbsoluteLocation(true);
	StripMesh->SetUsingAbsoluteRotation(true);
	FrontMesh = AddShape(TEXT("Front"), EValorAbilityShape::Cube);
}

void AValorGroundWave::HandleMoveReady()
{
	const FRotator Facing = FVector(Direction).Rotation();
	StripMesh->SetWorldLocationAndRotation(GetPointAt(DistanceCm * 0.5f) + FVector(0.0, 0.0, 6.0), Facing);
	StripMesh->SetWorldScale3D(FVector(DistanceCm / 100.0, HalfWidthCm / 50.0, 0.08));
	FrontMesh->SetRelativeLocation(FVector(0.0, 0.0, 70.0));
	FrontMesh->SetWorldScale3D(FVector(0.6, HalfWidthCm / 50.0, 1.4));
	ValorAbilityVisuals::ApplyColor(*StripMesh, EValorAbilitySurface::Ghost, FLinearColor(1.0f, 0.5f, 0.15f, 0.25f));
	ValorAbilityVisuals::ApplyColor(*FrontMesh, EValorAbilitySurface::Ghost, FLinearColor(1.0f, 0.6f, 0.2f, 0.5f));
}

void AValorGroundWave::HandleAdvance(float FromCm, float ToCm)
{
	APawn* Source = GetInstigator();
	if (!Source)
	{
		return;
	}

	const FVector Forward(Direction);
	const FVector Right(-Forward.Y, Forward.X, 0.0);
	for (AValorCharacter* Character : CollectAlive(*GetWorld(), [&](const AValorCharacter& Candidate)
	{
		const FVector Offset = Candidate.GetActorLocation() - FVector(Start);
		const double Along = Offset | Forward;
		return Along >= FromCm - 40.0 && Along <= ToCm + 40.0 && FMath::Abs(Offset | Right) <= HalfWidthCm && FMath::Abs(Offset.Z) <= 350.0;
	}))
	{
		if (Character == Source || AffectedCharacters.Contains(Character))
		{
			continue;
		}
		AffectedCharacters.Add(Character);
		ValorAbilityEffects::ApplyDaze(*Character, *Source, DazeSeconds);
		if (KnockUpSpeed > 0.0f)
		{
			Character->LaunchCharacter((Forward * KnockUpSpeed * 0.35) + FVector(0.0, 0.0, KnockUpSpeed), true, true);
		}
	}
}

// ======================================================================================
// 벽 너머 장치
// ======================================================================================

AValorWallCharge::AValorWallCharge()
{
	LifetimeSeconds = 8.0f;
	Mesh = AddShape(TEXT("Mesh"), EValorAbilityShape::Cube);
	Mesh->SetRelativeScale3D(FVector(0.18f));
	AreaMesh = AddShape(TEXT("Area"), EValorAbilityShape::Sphere);
	AreaMesh->SetUsingAbsoluteScale(true);
}

void AValorWallCharge::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AValorWallCharge, BlastsDone);
}

void AValorWallCharge::BeginPlay()
{
	Super::BeginPlay();

	ValorAbilityVisuals::ApplyColor(*Mesh, EValorAbilitySurface::Solid, FLinearColor(Color.R, Color.G, Color.B, 1.0f));
	ValorAbilityVisuals::ApplyColor(*AreaMesh, EValorAbilitySurface::Ghost, Color);
	AreaMesh->SetWorldScale3D(FVector(FMath::Max(1.0f, RadiusCm) / 50.0f));
	AreaMesh->SetVisibility(RadiusCm > 0.0f);
	if (HasAuthority())
	{
		GetWorldTimerManager().SetTimer(BlastTimerHandle, this, &AValorWallCharge::Blast, BlastIntervalSeconds, true, FuseSeconds);
	}
}

void AValorWallCharge::Blast()
{
	++BlastsDone;
	OnRep_BlastsDone();

	if (BlastDamage > 0.0f)
	{
		for (AValorCharacter* Character : CollectAlive(*GetWorld(), [this](const AValorCharacter& Candidate)
		{
			return FVector::Dist(Candidate.GetActorLocation(), GetActorLocation()) <= RadiusCm && ValorAbilityEffects::HasClearPath(GetWorld(), GetActorLocation(), Candidate, this);
		}))
		{
			DealDamage(*Character, BlastDamage, GetActorLocation());
		}
	}
	if (PayloadClass)
	{
		SpawnChild<AValorAbilityActor>(PayloadClass, GetActorLocation());
	}

	if (BlastsDone >= BlastCount)
	{
		GetWorldTimerManager().ClearTimer(BlastTimerHandle);
		SetLifeSpan(0.4f);
	}
}

void AValorWallCharge::OnRep_BlastsDone()
{
	if (GetNetMode() == NM_DedicatedServer || BlastsDone == 0)
	{
		return;
	}

	// 터질 때마다 범위가 잠깐 밝아진다.
	ValorAbilityVisuals::ApplyColor(*AreaMesh, EValorAbilitySurface::Ghost, FLinearColor(1.0f, 0.8f, 0.4f, 0.75f));
	GetWorldTimerManager().SetTimer(FadeTimerHandle, FTimerDelegate::CreateWeakLambda(this, [this]
	{
		ValorAbilityVisuals::ApplyColor(*AreaMesh, EValorAbilitySurface::Ghost, Color);
	}), 0.15f, false);
}

// ======================================================================================
// 순간이동 자리
// ======================================================================================

AValorTeleportMarker::AValorTeleportMarker()
{
	PrimaryActorTick.bCanEverTick = true;
	LifetimeSeconds = 10.0f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Mesh = AddShape(TEXT("Mesh"), EValorAbilityShape::Cylinder);
	Mesh->SetRelativeLocation(FVector(0.0f, 0.0f, 95.0f));
	Mesh->SetRelativeScale3D(FVector(0.7f, 0.7f, 1.9f));
}

void AValorTeleportMarker::BeginPlay()
{
	Super::BeginPlay();

	ValorAbilityVisuals::ApplyColor(*Mesh, EValorAbilitySurface::Ghost, FLinearColor(0.25f, 0.15f, 0.7f, 0.6f));
	SetActorTickEnabled(HasAuthority());
}

void AValorTeleportMarker::Begin(AValorCharacter& Caster, float DelaySeconds)
{
	ArriveTime = GetWorld()->GetTimeSeconds() + DelaySeconds;
	CastSerial = Caster.GetAbilityCastComponent()->GetActiveCastSerial();
}

void AValorTeleportMarker::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	AValorCharacter* Caster = Cast<AValorCharacter>(GetInstigator());
	if (!Caster || !Caster->IsAlive() || Caster->GetAbilityCastComponent()->GetActiveCastSerial() != CastSerial)
	{
		Destroy();
		return;
	}
	if (GetWorld()->GetTimeSeconds() < ArriveTime)
	{
		return;
	}

	// 소유 클라는 서버 위치 보정으로 따라온다(순간이동은 예측하지 않는다).
	Caster->GetCharacterMovement()->StopMovementImmediately();
	Caster->TeleportTo(GetActorLocation() + FVector(0.0, 0.0, Caster->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 3.0), Caster->GetActorRotation());
	Destroy();
}

// ======================================================================================
// Brimstone
// ======================================================================================

AValorZone_Supply::AValorZone_Supply()
{
	RadiusCm = 500.0f;
	TeamHealPerSecond = 8.0f;
	LifetimeSeconds = 10.0f;
	Color = FLinearColor(0.2f, 0.9f, 0.5f, 0.35f);
}

AValorProjectile_SupplyRelay::AValorProjectile_SupplyRelay()
{
	PayloadClass = AValorZone_Supply::StaticClass();
	InitialSpeed = 900.0f;
	Bounciness = 0.15f;
	FuseSeconds = 1.5f;
	bPayloadOnGround = true;
	PayloadHeightOffset = 6.0f;
	Color = FLinearColor(0.2f, 0.9f, 0.5f);
}

AValorZone_Ember::AValorZone_Ember()
{
	RadiusCm = 450.0f;
	DamagePerSecond = 55.0f;
	LifetimeSeconds = 7.0f;
}

AValorProjectile_EmberCanister::AValorProjectile_EmberCanister()
{
	PayloadClass = AValorZone_Ember::StaticClass();
	InitialSpeed = 2200.0f;
	Bounciness = 0.3f;
	FuseSeconds = 2.0f;
	bPayloadOnGround = true;
	PayloadHeightOffset = 6.0f;
	Color = FLinearColor(1.0f, 0.35f, 0.05f);
}

AValorSmokeCloud_Call::AValorSmokeCloud_Call()
{
	RadiusCm = 415.0f;
	OpenDelaySeconds = 1.0f;
	GrowSeconds = 0.6f;
	LifetimeSeconds = 20.0f;
	Color = FLinearColor(0.42f, 0.36f, 0.32f);
}

AValorMortarStrike::AValorMortarStrike()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	AreaMesh = AddShape(TEXT("Area"), EValorAbilityShape::Cylinder);
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(ShellMeshes); ++Index)
	{
		ShellMeshes[Index] = AddShape(*FString::Printf(TEXT("Shell%d"), Index), EValorAbilityShape::Sphere);
		ShellMeshes[Index]->SetVisibility(false);
	}
}

void AValorMortarStrike::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(AValorMortarStrike, Seed, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(AValorMortarStrike, StartServerTime, COND_InitialOnly);
}

void AValorMortarStrike::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())
	{
		Seed = FMath::Rand();
		StartServerTime = static_cast<float>(GetSyncedTime()) + WarningSeconds;
		SetLifeSpan(WarningSeconds + (ShellCount * ShellIntervalSeconds) + 0.6f);
	}
	AreaMesh->SetRelativeLocation(FVector(0.0, 0.0, 6.0));
	AreaMesh->SetRelativeScale3D(FVector(RadiusCm / 50.0, RadiusCm / 50.0, 0.08));
	ValorAbilityVisuals::ApplyColor(*AreaMesh, EValorAbilitySurface::Ghost, FLinearColor(1.0f, 0.2f, 0.05f, 0.3f));
	for (UStaticMeshComponent* Shell : ShellMeshes)
	{
		ValorAbilityVisuals::ApplyColor(*Shell, EValorAbilitySurface::Ghost, FLinearColor(1.0f, 0.55f, 0.15f, 0.7f));
	}
}

FVector AValorMortarStrike::GetShellLocation(int32 Index) const
{
	FRandomStream Stream(Seed + (Index * 7919));
	const double Angle = Stream.FRandRange(0.0f, 2.0f * UE_PI);
	// 제곱근: 원 안에 고르게 퍼지게.
	const double Distance = FMath::Sqrt(Stream.FRand()) * FMath::Max(0.0f, RadiusCm - (ShellRadiusCm * 0.5f));
	return GetActorLocation() + FVector(FMath::Cos(Angle) * Distance, FMath::Sin(Angle) * Distance, 0.0);
}

void AValorMortarStrike::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const double Now = GetSyncedTime();
	auto ImpactTime = [this](int32 Index) { return static_cast<double>(StartServerTime) + (Index * ShellIntervalSeconds); };

	while (HasAuthority() && LandedShells < ShellCount && Now >= ImpactTime(LandedShells))
	{
		const FVector Impact = GetShellLocation(LandedShells++);
		for (AValorCharacter* Character : CollectAlive(*GetWorld(), [&](const AValorCharacter& Candidate)
		{
			const FVector Offset = Candidate.GetActorLocation() - Impact;
			return Offset.Size2D() <= ShellRadiusCm && FMath::Abs(Offset.Z) <= 350.0;
		}))
		{
			DealDamage(*Character, ShellDamage, Impact);
		}
	}

	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	constexpr double FallSeconds = 0.5;
	constexpr double BlastSeconds = 0.3;
	constexpr int32 SlotCount = UE_ARRAY_COUNT(ShellMeshes);
	for (int32 Slot = 0; Slot < SlotCount; ++Slot)
	{
		int32 Index = Slot;
		while (Index + SlotCount < ShellCount && Now > ImpactTime(Index) + BlastSeconds)
		{
			Index += SlotCount;
		}
		const double Time = Now - ImpactTime(Index);
		const bool bVisible = Index < ShellCount && Time >= -FallSeconds && Time <= BlastSeconds;
		ShellMeshes[Slot]->SetVisibility(bVisible);
		if (bVisible)
		{
			const bool bFalling = Time < 0.0;
			ShellMeshes[Slot]->SetWorldLocation(GetShellLocation(Index) + FVector(0.0, 0.0, bFalling ? -Time / FallSeconds * 2500.0 : 0.0));
			ShellMeshes[Slot]->SetWorldScale3D(bFalling ? FVector(0.6, 0.6, 2.0) : FVector(ShellRadiusCm / 50.0 * (0.4 + (0.6 * Time / BlastSeconds))));
		}
	}
}

// ======================================================================================
// Omen
// ======================================================================================

AValorGloomWave::AValorGloomWave()
{
	SpeedCmPerSecond = 2000.0f;
	Mesh = AddShape(TEXT("Mesh"), EValorAbilityShape::Sphere);
}

void AValorGloomWave::HandleMoveReady()
{
	Mesh->SetRelativeScale3D(FVector(RadiusCm / 90.0, RadiusCm / 50.0, RadiusCm / 50.0));
	ValorAbilityVisuals::ApplyColor(*Mesh, EValorAbilitySurface::Ghost, FLinearColor(0.08f, 0.03f, 0.25f, 0.8f));
}

void AValorGloomWave::HandleAdvance(float FromCm, float ToCm)
{
	APawn* Source = GetInstigator();
	if (!Source)
	{
		return;
	}

	const FVector From = GetPointAt(FromCm);
	const FVector To = GetPointAt(ToCm);
	for (AValorCharacter* Character : CollectAlive(*GetWorld(), [&](const AValorCharacter& Candidate) { return FMath::PointDistToSegment(Candidate.GetActorLocation(), From, To) <= RadiusCm; }))
	{
		if (Character != Source && !AffectedCharacters.Contains(Character))
		{
			AffectedCharacters.Add(Character);
			ValorAbilityEffects::ApplyNearsight(*Character, *Source, NearsightSeconds);
		}
	}
}

AValorSmokeCloud_Night::AValorSmokeCloud_Night()
{
	RadiusCm = 410.0f;
	GrowSeconds = 0.5f;
	LifetimeSeconds = 15.0f;
	Color = FLinearColor(0.1f, 0.07f, 0.24f);
}

AValorNightOrb::AValorNightOrb()
{
	SpeedCmPerSecond = 2800.0f;
	Mesh = AddShape(TEXT("Mesh"), EValorAbilityShape::Sphere);
	Mesh->SetRelativeScale3D(FVector(0.6f));
}

void AValorNightOrb::HandleMoveReady()
{
	ValorAbilityVisuals::ApplyColor(*Mesh, EValorAbilitySurface::Solid, FLinearColor(0.1f, 0.07f, 0.24f));
}

void AValorNightOrb::HandleArrived()
{
	SpawnChild<AValorSmokeCloud_Night>(AValorSmokeCloud_Night::StaticClass(), GetPointAt(DistanceCm));
}

// ======================================================================================
// Breach
// ======================================================================================

AValorWallCharge_Through::AValorWallCharge_Through()
{
	FuseSeconds = 1.1f;
	BlastCount = 3;
	BlastIntervalSeconds = 0.6f;
	BlastDamage = 60.0f;
	RadiusCm = 300.0f;
}

AValorWallCharge_Flare::AValorWallCharge_Flare()
{
	FuseSeconds = 0.55f;
	PayloadClass = AValorFlashBurst::StaticClass();
	Color = FLinearColor(1.0f, 0.95f, 0.7f, 0.3f);
}

AValorGroundWave_Swell::AValorGroundWave_Swell()
{
	HalfWidthCm = 375.0f;
	WindupSeconds = 0.6f;
	SpeedCmPerSecond = 6000.0f;
	DazeSeconds = 3.0f;
}

AValorGroundWave_Quake::AValorGroundWave_Quake()
{
	HalfWidthCm = 1150.0f;
	WindupSeconds = 0.6f;
	SpeedCmPerSecond = 2400.0f;
	DazeSeconds = 4.5f;
	KnockUpSpeed = 650.0f;
}

// ======================================================================================
// Phoenix
// ======================================================================================

AValorFlameCurtain::AValorFlameCurtain()
{
	PrimaryActorTick.bCanEverTick = true;
	LifetimeSeconds = 9.5f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AValorFlameCurtain::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AValorFlameCurtain, Nodes);
}

void AValorFlameCurtain::Begin(AValorCharacter& Caster, const FVector& Ground, float Yaw)
{
	HeadYaw = Yaw;
	CastSerial = Caster.GetAbilityCastComponent()->GetActiveCastSerial();
	AddNode(Ground);
}

void AValorFlameCurtain::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!HasAuthority() || Nodes.Num() == 0)
	{
		return;
	}

	if (GrownCm < LengthCm)
	{
		// 버튼을 누르고 있는 동안만 시선을 따라 돈다. 떼면 마지막 방향으로 곧게 간다.
		const AValorCharacter* Caster = GetCaster(*this);
		const UValorAbilityCastComponent* CastComponent = Caster ? Caster->GetAbilityCastComponent() : nullptr;
		if (CastComponent && Caster->IsAlive() && CastComponent->IsSteering() && CastComponent->GetActiveCastSerial() == CastSerial)
		{
			HeadYaw = FMath::FixedTurn(HeadYaw, static_cast<float>(Caster->GetBaseAimRotation().Yaw), TurnDegreesPerSecond * DeltaSeconds);
		}

		GrownCm = FMath::Min(LengthCm, GrownCm + (GrowSpeed * DeltaSeconds));
		const FCollisionQueryParams Params = ValorAbilityCastRules::MakeWorldOnlyParams(*GetWorld());
		while (Nodes.Num() * NodeSpacingCm <= GrownCm)
		{
			// 벽은 통과하고 바닥 높이만 따라간다. 바닥이 없으면 앞 마디 높이를 잇는다.
			const FVector Previous(Nodes.Last());
			FVector Next = Previous + (FRotator(0.0f, HeadYaw, 0.0f).Vector() * NodeSpacingCm);
			FHitResult Hit;
			if (GetWorld()->LineTraceSingleByChannel(Hit, Next + FVector(0.0, 0.0, 120.0), Next - FVector(0.0, 0.0, 400.0), ECC_Visibility, Params) && !Hit.bStartPenetrating)
			{
				Next = Hit.ImpactPoint;
			}
			AddNode(Next);
		}
	}
	BurnTouching(DeltaSeconds);
}

void AValorFlameCurtain::AddNode(const FVector& Ground)
{
	Nodes.Add(Ground);
	OnRep_Nodes();
}

void AValorFlameCurtain::OnRep_Nodes()
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	for (int32 Index = Segments.Num(); Index + 1 < Nodes.Num(); ++Index)
	{
		const FVector A(Nodes[Index]);
		const FVector B(Nodes[Index + 1]);
		UStaticMeshComponent* Segment = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		Segment->SetStaticMesh(ValorAbilityVisuals::GetShape(EValorAbilityShape::Cube));
		Segment->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Segment->SetCastShadow(false);
		Segment->SetupAttachment(RootComponent);
		Segment->RegisterComponent();
		Segment->SetWorldLocationAndRotation(((A + B) * 0.5) + FVector(0.0, 0.0, HeightCm * 0.5), FRotator(0.0, (B - A).Rotation().Yaw, 0.0));
		// 마디 사이가 벌어지지 않게 조금 겹친다.
		Segment->SetWorldScale3D(FVector((FVector::Dist2D(A, B) + 12.0) / 100.0, 0.2, HeightCm / 100.0));
		ValorAbilityVisuals::ApplyColor(*Segment, EValorAbilitySurface::Solid, Index % 2 == 0 ? FLinearColor(1.0f, 0.32f, 0.04f) : FLinearColor(1.0f, 0.42f, 0.06f));
		Segments.Add(Segment);
	}
}

bool AValorFlameCurtain::BlocksSight(const FVector& From, const FVector& To) const
{
	const double SightLength = FVector::Dist2D(From, To);
	for (int32 Index = 0; SightLength > UE_KINDA_SMALL_NUMBER && Index + 1 < Nodes.Num(); ++Index)
	{
		const FVector A(Nodes[Index]);
		const FVector B(Nodes[Index + 1]);
		FVector Crossing;
		if (!FMath::SegmentIntersection2D(A, B, From, To, Crossing))
		{
			continue;
		}
		const double Height = FMath::Lerp(From.Z, To.Z, FVector::Dist2D(From, Crossing) / SightLength);
		if (Height >= FMath::Min(A.Z, B.Z) - 50.0 && Height <= FMath::Max(A.Z, B.Z) + HeightCm)
		{
			return true;
		}
	}
	return false;
}

void AValorFlameCurtain::BurnTouching(float DeltaSeconds)
{
	constexpr float BurnInterval = 0.25f;
	constexpr double TouchDistanceCm = 75.0;
	BurnAccumulated += DeltaSeconds;
	if (BurnAccumulated < BurnInterval)
	{
		return;
	}
	BurnAccumulated -= BurnInterval;

	for (AValorCharacter* Character : CollectAlive(*GetWorld(), [this](const AValorCharacter& Candidate)
	{
		const FVector Location = Candidate.GetActorLocation();
		for (int32 Index = 0; Index + 1 < Nodes.Num(); ++Index)
		{
			const FVector A(Nodes[Index]);
			const FVector B(Nodes[Index + 1]);
			if (Location.Z >= FMath::Min(A.Z, B.Z) - 50.0 && Location.Z <= FMath::Max(A.Z, B.Z) + HeightCm && DistanceToSegment2D(Location, A, B) <= TouchDistanceCm)
			{
				return true;
			}
		}
		return false;
	}))
	{
		if (Character == GetInstigator())
		{
			Character->HealByAbility(OwnerHealPerSecond * BurnInterval, nullptr);
		}
		else
		{
			DealDamage(*Character, DamagePerSecond * BurnInterval, Character->GetActorLocation());
		}
	}
}

AValorZone_Cinder::AValorZone_Cinder()
{
	RadiusCm = 350.0f;
	DamagePerSecond = 55.0f;
	OwnerHealPerSecond = 12.5f;
	LifetimeSeconds = 4.0f;
	Color = FLinearColor(1.0f, 0.5f, 0.05f, 0.55f);
}

AValorProjectile_CinderToss::AValorProjectile_CinderToss()
{
	PayloadClass = AValorZone_Cinder::StaticClass();
	InitialSpeed = 1900.0f;
	Bounciness = 0.25f;
	FuseSeconds = 1.6f;
	bDetonateOnFloor = true;
	bPayloadOnGround = true;
	PayloadHeightOffset = 6.0f;
	Color = FLinearColor(1.0f, 0.5f, 0.05f);
}

AValorFlashBurst_Sun::AValorFlashBurst_Sun()
{
	FullBlindSeconds = 1.3f;
	PartialBlindSeconds = 0.5f;
}

AValorProjectile_SunCurve::AValorProjectile_SunCurve()
{
	PayloadClass = AValorFlashBurst_Sun::StaticClass();
	InitialSpeed = 1500.0f;
	GravityScale = 0.0f;
	FuseSeconds = 0.75f;
	bDetonateOnStop = false;
	TurnDegreesPerSecond = 130.0f;
	Color = FLinearColor(1.0f, 0.9f, 0.4f);
}

AValorFlameReturn::AValorFlameReturn()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Mesh = AddShape(TEXT("Mesh"), EValorAbilityShape::Cylinder);
	Mesh->SetRelativeScale3D(FVector(0.6f, 0.6f, 1.7f));
}

void AValorFlameReturn::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AValorFlameReturn, EndServerTime);
}

void AValorFlameReturn::BeginPlay()
{
	Super::BeginPlay();

	ValorAbilityVisuals::ApplyColor(*Mesh, EValorAbilitySurface::Ghost, FLinearColor(1.0f, 0.5f, 0.1f, 0.55f));
}

void AValorFlameReturn::Begin(AValorCharacter& Caster)
{
	SavedShield = Caster.GetShield();
	EndServerTime = static_cast<float>(GetSyncedTime()) + DurationSeconds;
	GetWorldTimerManager().SetTimer(ReturnTimerHandle, this, &AValorFlameReturn::Return, DurationSeconds, false);
}

void AValorFlameReturn::Return()
{
	GetWorldTimerManager().ClearTimer(ReturnTimerHandle);
	if (AValorCharacter* Caster = Cast<AValorCharacter>(GetInstigator()); Caster && !Caster->IsDead())
	{
		Caster->ReturnToLife(GetActorLocation(), SavedShield);
	}
	Destroy();
}

float AValorFlameReturn::GetRemainingSeconds() const
{
	return FMath::Max(0.0f, EndServerTime - static_cast<float>(GetSyncedTime()));
}

AValorFlameReturn* AValorFlameReturn::FindFor(const AValorCharacter& Character)
{
	for (TActorIterator<AValorFlameReturn> It(Character.GetWorld()); It; ++It)
	{
		if (It->GetInstigator() == &Character && It->GetWorldTimerManager().IsTimerActive(It->ReturnTimerHandle))
		{
			return *It;
		}
	}
	return nullptr;
}
