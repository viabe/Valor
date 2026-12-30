#include "World/ValorSpike.h"

#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/ValorCharacterMovementComponent.h"
#include "Engine/SkeletalMesh.h"
#include "HAL/IConsoleManager.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"
#include "ValorCharacter.h"
#include "ValorGameState.h"
#include "ValorMatchGameMode.h"
#include "ValorMatchTypes.h"
#include "World/ValorSpikeSite.h"

namespace
{
	// 크기를 게임 안에서 맞춰 보는 용도(0 = ModelScale 그대로). 예: valor.SpikeModelScale 2
	TAutoConsoleVariable<float> CVarSpikeModelScale(
		TEXT("valor.SpikeModelScale"),
		0.0f,
		TEXT("Spike model scale override for this machine (0 = use AValorSpike::ModelScale)."),
		ECVF_Default);
}

AValorSpike::AValorSpike()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(true);
	PrimaryActorTick.bCanEverTick = true;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	// 모델(지름 약 34cm, 높이 26cm, 바닥이 원점). 펼침 애니메이션 위치는 TickVisual이 정한다.
	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(RootComponent);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetVisibility(false);
	Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> BeaconMesh(TEXT("/Game/Asset/ValorSpike/SK_ValorBeacon.SK_ValorBeacon"));
	if (BeaconMesh.Succeeded())
	{
		Mesh->SetSkeletalMesh(BeaconMesh.Object);
	}
	static ConstructorHelpers::FObjectFinder<UAnimSequence> BeaconDeploy(TEXT("/Game/Asset/ValorSpike/SK_ValorBeacon_Anim.SK_ValorBeacon_Anim"));
	if (BeaconDeploy.Succeeded())
	{
		DeployAnimation = BeaconDeploy.Object;
	}
}

void AValorSpike::BeginPlay()
{
	Super::BeginPlay();

	if (!IsNetMode(NM_DedicatedServer) && DeployAnimation)
	{
		// 재생하지 않고 설치 진행에 맞춰 위치만 정한다(SetDeployFraction).
		Mesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		Mesh->SetAnimation(DeployAnimation);
		Mesh->SetPlayRate(0.0f);
		Mesh->Stop();
	}
	VisualState = State;
	RefreshVisibility();
}

void AValorSpike::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AValorSpike, State);
	DOREPLIFETIME(AValorSpike, Carrier);
	DOREPLIFETIME(AValorSpike, Defuser);
	DOREPLIFETIME(AValorSpike, PlantProgress);
	DOREPLIFETIME(AValorSpike, DefuseProgress);
	DOREPLIFETIME(AValorSpike, DefuseCheckpoint);
	DOREPLIFETIME(AValorSpike, PlantedSiteName);
	DOREPLIFETIME(AValorSpike, DroppedPlantProgress);
}

AValorSpike* AValorSpike::FindSpike(const UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}

	for (TActorIterator<AValorSpike> It(World); It; ++It)
	{
		return *It;
	}
	return nullptr;
}

bool AValorSpike::IsCharacterUsingSpike(const AValorCharacter& Character)
{
	const UValorCharacterMovementComponent* Movement = Cast<UValorCharacterMovementComponent>(Character.GetCharacterMovement());
	if (!Movement || !Movement->WantsToUseSpike())
	{
		return false;
	}

	const AValorSpike* Spike = FindSpike(Character.GetWorld());
	return Spike && Spike->CanBeUsedBy(Character);
}

bool AValorSpike::CanBeUsedBy(const AValorCharacter& Character) const
{
	const UWorld* World = GetWorld();
	const AValorGameState* ValorGameState = World ? World->GetGameState<AValorGameState>() : nullptr;
	if (!ValorGameState || !Character.IsAlive())
	{
		return false;
	}

	if (State == EValorSpikeState::Carried)
	{
		// 설치: 소지자가 교전 중에, 땅 위에서, 발이 지점 상자 안에 있을 때.
		const UCharacterMovementComponent* Movement = Character.GetCharacterMovement();
		const float HalfHeight = Character.GetCapsuleComponent() ? Character.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.0f;
		return Carrier == &Character
			&& ValorGameState->GetRoundPhase() == EValorRoundPhase::Combat
			&& Movement && Movement->IsMovingOnGround()
			&& AValorSpikeSite::FindSiteContaining(World, Character.GetActorLocation() - FVector(0.0f, 0.0f, HalfHeight)) != nullptr;
	}

	if (State == EValorSpikeState::Planted)
	{
		// 해체: 설치 뒤, 수비 팀이, 가까이에서. 이미 다른 사람이 해체 중이면 안 된다(한 명씩).
		const FVector Offset = Character.GetActorLocation() - GetActorLocation();
		return ValorGameState->GetRoundPhase() == EValorRoundPhase::SpikePlanted
			&& ValorTeams::GetTeamOf(&Character) != ValorGameState->GetAttackingTeam()
			&& ValorTeams::GetTeamOf(&Character) != EValorTeam::None
			&& Offset.Size2D() <= DefuseRadiusCm && FMath::Abs(Offset.Z) <= 200.0f
			&& (!Defuser || Defuser == &Character);
	}

	return false;
}

void AValorSpike::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (HasAuthority())
	{
		TickServer(DeltaSeconds);
	}
	if (!IsNetMode(NM_DedicatedServer))
	{
		TickVisual(DeltaSeconds);
	}
}

void AValorSpike::TickServer(float DeltaSeconds)
{
	const UWorld* World = GetWorld();
	const AValorGameState* ValorGameState = World ? World->GetGameState<AValorGameState>() : nullptr;
	if (!ValorGameState)
	{
		return;
	}

	switch (State)
	{
	case EValorSpikeState::Carried:
	{
		if (!Carrier || !Carrier->IsAlive())
		{
			DropAt(Carrier ? Carrier->GetActorLocation() : GetActorLocation());
			return;
		}

		// 소지 중에는 소지자를 따라간다(떨어뜨릴 때 위치, HUD 표시용). 설치를 시작하면 그 순간 발 앞 자리에 고정한다
		// (설치 중 고개를 돌려도 모델이 따라 돌지 않고, 설치·설치 중 사망도 그 자리 그대로). 복제 이동으로 클라도 같은 자리를 본다.
		const bool bWasPlanting = PlantProgress > 0.0f;
		if (!bWasPlanting)
		{
			SetActorLocation(Carrier->GetActorLocation());
		}
		PlantProgress = ValorSpikeRules::AdvancePlant(PlantProgress, DeltaSeconds, IsCharacterUsingSpike(*Carrier));
		if (!bWasPlanting && PlantProgress > 0.0f)
		{
			const FTransform Spot = ComputePlantTransform(*Carrier);
			SetActorLocationAndRotation(Spot.GetLocation(), Spot.GetRotation());
		}
		if (PlantProgress >= PlantSeconds)
		{
			PlantAt(*Carrier);
		}
		break;
	}

	case EValorSpikeState::Dropped:
		// 공격 팀 누구든 밟으면 줍는다.
		for (TActorIterator<AValorCharacter> It(World); It; ++It)
		{
			if (It->IsAlive() && ValorTeams::GetTeamOf(*It) == ValorGameState->GetAttackingTeam()
				&& FVector::Dist2D(It->GetActorLocation(), GetActorLocation()) <= PickupRadiusCm)
			{
				GiveTo(*It);
				break;
			}
		}
		break;

	case EValorSpikeState::Planted:
	{
		// 해체하는 사람: 지금 해체 중인 사람이 계속하면 그대로, 아니면 4 키를 누른 수비 중 첫 사람.
		if (Defuser && !IsCharacterUsingSpike(*Defuser))
		{
			Defuser = nullptr;
		}
		if (!Defuser)
		{
			for (TActorIterator<AValorCharacter> It(World); It; ++It)
			{
				if (IsCharacterUsingSpike(**It))
				{
					Defuser = *It;
					break;
				}
			}
		}

		DefuseProgress = ValorSpikeRules::AdvanceDefuse(DefuseProgress, DefuseCheckpoint, DeltaSeconds, Defuser != nullptr, DefuseSeconds);
		if (Defuser && DefuseProgress >= DefuseSeconds)
		{
			AValorCharacter* SuccessfulDefuser = Defuser;
			State = EValorSpikeState::Defused;
			Defuser = nullptr;
			RefreshVisibility();
			if (AValorMatchGameMode* MatchGameMode = GetWorld()->GetAuthGameMode<AValorMatchGameMode>())
			{
				MatchGameMode->HandleSpikeDefused(SuccessfulDefuser);
			}
		}
		break;
	}

	default:
		break;
	}
}

FTransform AValorSpike::ComputePlantTransform(const AValorCharacter& Planter) const
{
	const float HalfHeight = Planter.GetCapsuleComponent() ? Planter.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.0f;
	const FRotator Facing(0.0f, Planter.GetActorRotation().Yaw, 0.0f);
	const FVector Forward = Facing.Vector();
	const FVector Start = Planter.GetActorLocation() - FVector(0.0f, 0.0f, HalfHeight - 25.0f);

	// 발로란트처럼 바로 앞: 몸(캡슐) 앞면에서 PlantGapCm 띄운 곳에 모델 가장자리가 오게 한다.
	// 앞이 벽이면 모델이 벽에 묻히지 않게 벽 앞으로 당긴다(그래도 모자라면 몸 쪽으로 겹친다).
	const float CapsuleRadius = Planter.GetCapsuleComponent() ? Planter.GetCapsuleComponent()->GetScaledCapsuleRadius() : 42.0f;
	const float ModelRadius = ModelRadiusCm * ModelScale;
	float Distance = CapsuleRadius + ModelRadius + PlantGapCm;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ValorSpikePlantSpot), false, this);
	for (TActorIterator<AValorCharacter> It(GetWorld()); It; ++It)
	{
		Params.AddIgnoredActor(*It);
	}
	if (Distance > 0.0f && GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + Forward * Distance, ECC_WorldStatic, Params))
	{
		Distance = FMath::Max(0.0f, Hit.Distance - ModelRadius - 5.0f);
	}
	return FTransform(Facing, FindGroundBelow(Start + Forward * Distance));
}

FVector AValorSpike::FindGroundBelow(const FVector& Location) const
{
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ValorSpikeGround), false, this);
	for (TActorIterator<AValorCharacter> It(GetWorld()); It; ++It)
	{
		Params.AddIgnoredActor(*It);
	}

	if (GetWorld()->LineTraceSingleByChannel(Hit, Location + FVector(0.0f, 0.0f, 50.0f), Location - FVector(0.0f, 0.0f, 500.0f), ECC_WorldStatic, Params))
	{
		return Hit.ImpactPoint;
	}
	return Location;
}

void AValorSpike::PlantAt(AValorCharacter& Planter)
{
	const float HalfHeight = Planter.GetCapsuleComponent() ? Planter.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.0f;
	const FVector Feet = Planter.GetActorLocation() - FVector(0.0f, 0.0f, HalfHeight);
	const AValorSpikeSite* Site = AValorSpikeSite::FindSiteContaining(GetWorld(), Feet);

	State = EValorSpikeState::Planted;
	Carrier = nullptr;
	PlantProgress = 0.0f;
	DefuseProgress = 0.0f;
	DefuseCheckpoint = 0.0f;
	PlantedSiteName = Site ? Site->GetSiteName() : NAME_None;
	// 자리는 설치를 시작할 때 이미 발 앞에 고정했다(TickServer).
	RefreshVisibility();

	if (AValorMatchGameMode* MatchGameMode = GetWorld()->GetAuthGameMode<AValorMatchGameMode>())
	{
		MatchGameMode->HandleSpikePlanted(&Planter);
	}
}

void AValorSpike::GiveTo(AValorCharacter* NewCarrier)
{
	if (!HasAuthority() || !NewCarrier)
	{
		return;
	}

	State = EValorSpikeState::Carried;
	Carrier = NewCarrier;
	PlantProgress = 0.0f;
	DroppedPlantProgress = 0.0f;
	SetActorLocation(NewCarrier->GetActorLocation());
	RefreshVisibility();
}

void AValorSpike::DropAt(const FVector& Location)
{
	if (!HasAuthority())
	{
		return;
	}

	// 설치 중이었으면(발로란트처럼) 펼치던 모양 그대로 그 자리(설치 시작 때 고정한 발 앞)에 멈춘다. 아니면 쓰러진 자리 땅.
	if (Carrier && PlantProgress > 0.0f)
	{
		DroppedPlantProgress = FMath::Min(PlantProgress, PlantSeconds);
	}
	else
	{
		DroppedPlantProgress = 0.0f;
		SetActorLocation(FindGroundBelow(Location));
	}

	State = EValorSpikeState::Dropped;
	Carrier = nullptr;
	PlantProgress = 0.0f;
	RefreshVisibility();
}

void AValorSpike::Detonate(float RadiusCm)
{
	if (!HasAuthority() || State != EValorSpikeState::Planted)
	{
		return;
	}

	State = EValorSpikeState::Detonated;
	Defuser = nullptr;
	RefreshVisibility();

	TArray<AValorCharacter*> Victims;
	for (TActorIterator<AValorCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsAlive() && FVector::Dist(It->GetActorLocation(), GetActorLocation()) <= RadiusCm)
		{
			Victims.Add(*It);
		}
	}
	for (AValorCharacter* Victim : Victims)
	{
		Victim->KillByEnvironment(this);
	}
}

void AValorSpike::OnRep_State()
{
	RefreshVisibility();
}

bool AValorSpike::IsModelVisible() const
{
	return Mesh && Mesh->IsVisible();
}

void AValorSpike::RefreshVisibility()
{
	if (IsNetMode(NM_DedicatedServer))
	{
		Mesh->SetVisibility(false);
		return;
	}

	// 막 떨어졌으면: 설치 중에 멈춘 모양은 그 자리에 그대로, 들고 있던 것은 허리 높이에서 땅으로 떨어진다.
	if (State == EValorSpikeState::Dropped && VisualState != EValorSpikeState::Dropped)
	{
		DropFallHeight = DroppedPlantProgress > 0.0f ? 0.0f : DropFallHeightCm;
		DropFallVelocity = 0.0f;
	}
	VisualState = State;
	TickVisual(0.0f);
}

void AValorSpike::TickVisual(float DeltaSeconds)
{
	// 소지 중(설치 안 함)·폭발 뒤에는 숨긴다.
	bool bVisible = false;
	float Fraction = 0.0f;
	FTransform MeshTransform = GetActorTransform();

	switch (State)
	{
	case EValorSpikeState::Carried:
		DisplayPlantProgress = ValorSpikeRules::SmoothPlantDisplay(DisplayPlantProgress, PlantProgress, DeltaSeconds);
		// 자리는 서버가 설치 시작 때 고정한 액터 위치(복제 이동).
		bVisible = Carrier && DisplayPlantProgress > 0.0f;
		if (bVisible)
		{
			Fraction = ValorSpikeRules::GetDeployFraction(DisplayPlantProgress, PlantSeconds);
		}
		break;

	case EValorSpikeState::Dropped:
		DisplayPlantProgress = 0.0f;
		DropFallHeight = ValorSpikeRules::AdvanceDropFall(DropFallHeight, DropFallVelocity, DeltaSeconds);
		MeshTransform.AddToTranslation(FVector(0.0f, 0.0f, DropFallHeight));
		Fraction = ValorSpikeRules::GetDeployFraction(DroppedPlantProgress, PlantSeconds);
		bVisible = true;
		break;

	case EValorSpikeState::Planted:
	case EValorSpikeState::Defused:
		DisplayPlantProgress = 0.0f;
		Fraction = 1.0f;
		bVisible = true;
		break;

	default:
		DisplayPlantProgress = 0.0f;
		break;
	}

	if (Mesh->IsVisible() != bVisible)
	{
		Mesh->SetVisibility(bVisible);
	}
	if (bVisible)
	{
		const float ScaleOverride = CVarSpikeModelScale.GetValueOnGameThread();
		MeshTransform.SetScale3D(FVector(ScaleOverride > 0.0f ? ScaleOverride : ModelScale));
		Mesh->SetWorldTransform(MeshTransform);
		SetDeployFraction(Fraction);
	}
}

void AValorSpike::SetDeployFraction(float Fraction)
{
	// 같은 값이면 건너뛴다(허용 오차를 두면 0.9996 → 1처럼 끝 값으로 못 가 덜 펼친 채 남는다).
	if (!DeployAnimation || Fraction == DisplayedDeployFraction)
	{
		return;
	}

	DisplayedDeployFraction = Fraction;
	Mesh->SetPosition(Fraction * DeployAnimation->GetPlayLength(), false);
}
