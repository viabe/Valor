#include "Player/ValorBotController.h"

#include "AbilitySystem/Attributes/ValorCombatAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/ValorCombatComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Player/ValorPlayerState.h"
#include "ValorCharacter.h"
#include "ValorGameState.h"
#include "ValorMatchGameMode.h"
#include "ValorMatchTypes.h"
#include "Weapons/ValorWeaponBase.h"
#include "World/ValorSmokeCloud.h"

namespace ValorBotTuning
{
	// 생각(시야·구매·무빙 결정) 주기.
	constexpr double ThinkIntervalSeconds = 0.1;
	// 시야: 최대 거리, 정면 시야 반각(사람 화면 103° 수평 FOV ≈ 반각 52°에 주변 시야 조금).
	constexpr float SightRangeCm = 6000.0f;
	constexpr float SightHalfAngleDegrees = 60.0f;
	// 맞으면 이 시간 동안 시야각 없이 주변을 다 본다(맞은 쪽으로 돌아본다).
	constexpr double AlertSeconds = 2.0;
	// 표적이 가려진 뒤 이 시간까지는 잡고 있다(잠깐 가려져도 조준을 풀지 않음, 쏘지는 않는다).
	constexpr double TargetMemorySeconds = 0.6;
	// 조준이 의도한 곳에 이만큼 가까워져야 쏜다(도).
	constexpr float FireSettleDegrees = 1.5f;
	// 손떨림 방향 바꾸는 주기.
	constexpr double JitterIntervalSeconds = 0.3;
	// 무빙: 기준점(스폰 자리)에서 이만큼 넘게 벗어나면 돌아오는 쪽으로 움직인다.
	constexpr float StrafeLeashCm = 350.0f;
	// Hunt: 보이는 적이 이 거리 안이면 다가가지 않고 그 자리에서 싸운다.
	constexpr float HuntEngageDistanceCm = 1500.0f;
	// 막힘 감지: 이 시간 동안 이만큼도 못 움직였으면 옆으로 비켜 간다.
	constexpr double ProgressIntervalSeconds = 1.0;
	constexpr float MinProgressCm = 40.0f;
	constexpr double UnstuckSeconds = 0.8;
}

AValorBotController::AValorBotController()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	Random.Initialize(FMath::Rand());
}

void AValorBotController::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// PlayerState가 있어야 팀·크레딧·전적을 갖고 경기 규칙에 사람처럼 들어간다(AIController의 bWantsPlayerState와 같은 일).
	if (IsValid(this) && GetNetMode() != NM_Client)
	{
		InitPlayerState();
	}
}

AValorCharacter* AValorBotController::GetValorCharacter() const
{
	return Cast<AValorCharacter>(GetPawn());
}

void AValorBotController::SetBotConfig(EValorBotBehavior NewBehavior, EValorBotSkill NewSkill)
{
	Behavior = NewBehavior;
	Skill = NewSkill;
	Profile = ValorBotRules::GetSkillProfile(NewSkill);
	ResetCombatState();
	SetActorTickEnabled(Behavior != EValorBotBehavior::Idle);
}

void AValorBotController::NotifyFlashed(float Seconds)
{
	if (const UWorld* World = GetWorld())
	{
		FlashedUntil = FMath::Max(FlashedUntil, World->GetTimeSeconds() + Seconds);
	}
}

bool AValorBotController::IsFlashed() const
{
	const UWorld* World = GetWorld();
	return World && World->GetTimeSeconds() < FlashedUntil;
}

void AValorBotController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	ResetCombatState();
	if (InPawn)
	{
		Anchor = InPawn->GetActorLocation();
		ProgressCheckLocation = Anchor;
	}
}

void AValorBotController::OnUnPossess()
{
	ReleaseTrigger();
	Super::OnUnPossess();
}

void AValorBotController::ResetCombatState()
{
	ReleaseTrigger();
	Target.Reset();
	LastVitality = -1.0f;
	AlertUntil = -1000.0;
	FlashedUntil = -1000.0;
	MoveDirection = FVector::ZeroVector;
	UnstuckUntil = -1000.0;
	NextStrafeDecisionTime = 0.0;
	NextTriggerTime = 0.0;
	DesiredAim = GetControlRotation();
}

void AValorBotController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	AValorCharacter* BotCharacter = GetValorCharacter();
	UWorld* World = GetWorld();
	if (Behavior == EValorBotBehavior::Idle || !World || !BotCharacter || GetNetMode() == NM_Client)
	{
		return;
	}
	if (!BotCharacter->IsAlive())
	{
		ReleaseTrigger();
		Target.Reset();
		return;
	}

	const double Now = World->GetTimeSeconds();
	if (Now >= NextThinkTime)
	{
		NextThinkTime = Now + ValorBotTuning::ThinkIntervalSeconds;
		Think(Now);
	}

	UpdateAim(DeltaSeconds, Now);
	if (ValorBotRules::BehaviorFights(Behavior))
	{
		UpdateTrigger(Now);
	}
	UpdateMovement(Now);
}

// ======================================================================================
// 생각(0.1초마다)
// ======================================================================================

void AValorBotController::Think(double Now)
{
	if (!ValorBotRules::BehaviorFights(Behavior))
	{
		return;
	}

	UpdateShopping();

	// 피격 감지: 체력+실드가 줄었으면 잠깐 주변을 다 본다(뒤에서 맞으면 돌아본다).
	AValorCharacter* BotCharacter = GetValorCharacter();
	if (const UAbilitySystemComponent* AbilitySystem = BotCharacter ? BotCharacter->GetAbilitySystemComponent() : nullptr)
	{
		const float Vitality = AbilitySystem->GetNumericAttribute(UValorCombatAttributeSet::GetHealthAttribute())
			+ AbilitySystem->GetNumericAttribute(UValorCombatAttributeSet::GetShieldAttribute());
		if (LastVitality >= 0.0f && Vitality < LastVitality - KINDA_SMALL_NUMBER)
		{
			AlertUntil = Now + ValorBotTuning::AlertSeconds;
		}
		LastVitality = Vitality;
	}

	UpdatePerception(Now);
}

void AValorBotController::UpdateShopping()
{
	UWorld* World = GetWorld();
	const AValorGameState* GameState = World ? World->GetGameState<AValorGameState>() : nullptr;
	AValorMatchGameMode* MatchGameMode = World ? World->GetAuthGameMode<AValorMatchGameMode>() : nullptr;
	AValorCharacter* BotCharacter = GetValorCharacter();
	UValorCombatComponent* Combat = BotCharacter ? BotCharacter->GetCombatComponent() : nullptr;
	AValorPlayerState* ValorPlayerState = GetPlayerState<AValorPlayerState>();
	if (!GameState || !Combat || !ValorPlayerState)
	{
		return;
	}

	// 구매 단계 동안: 살 수 있는 가장 좋은 총 + 남은 돈으로 실드. 이미 가진 것보다 나은 게 없으면 아무것도 안 한다
	// (그래서 생각할 때마다 다시 봐도 된다 — 단계 중에 돈이 생기면 그때 산다).
	if (MatchGameMode && GameState->IsBuyPhase())
	{

		TArray<FValorBotShopItem> Weapons;
		for (const FValorShopWeaponEntry& Entry : GameState->GetShopWeapons())
		{
			Weapons.Add({Entry.Category, Entry.Cost});
		}
		TArray<FValorBotShieldItem> Shields;
		for (const FValorShieldOffer& Offer : GameState->GetShopShields())
		{
			Shields.Add({Offer.Cost, Offer.ShieldAmount});
		}

		int32 CurrentRank = INDEX_NONE;
		for (const EValorWeaponSlot Slot : {EValorWeaponSlot::Primary, EValorWeaponSlot::Secondary})
		{
			const AValorWeaponBase* Owned = Combat->GetWeaponInSlot(Slot);
			const FValorShopWeaponEntry* OwnedEntry = Owned ? GameState->FindShopWeapon(Owned->GetClass()) : nullptr;
			// 상점에 없는 총(주운 것 등)도 갖고 있으면 그대로 쓴다.
			const int32 Rank = Owned ? (OwnedEntry ? ValorBotRules::GetCategoryRank(OwnedEntry->Category) : ValorBotRules::GetCategoryRank(EValorWeaponCategory::Rifle)) : INDEX_NONE;
			CurrentRank = FMath::Max(CurrentRank, Rank);
		}

		const UAbilitySystemComponent* AbilitySystem = BotCharacter->GetAbilitySystemComponent();
		const float CurrentShield = AbilitySystem ? AbilitySystem->GetNumericAttribute(UValorCombatAttributeSet::GetShieldAttribute()) : 0.0f;

		int32 WeaponIndex = INDEX_NONE;
		int32 ShieldIndex = INDEX_NONE;
		ValorBotRules::PickLoadout(Weapons, Shields, ValorPlayerState->GetCredits(), CurrentRank, CurrentShield, WeaponIndex, ShieldIndex);
		if (WeaponIndex != INDEX_NONE)
		{
			MatchGameMode->TryBuyWeapon(this, GameState->GetShopWeapons()[WeaponIndex].WeaponClass);
		}
		if (ShieldIndex != INDEX_NONE)
		{
			MatchGameMode->TryBuyShield(this, ShieldIndex);
		}
	}

	// 총이 있는데 칼을 들고 있으면 총으로 바꾼다(주무기 우선).
	if (!Combat->GetEquippedWeapon())
	{
		if (Combat->GetWeaponInSlot(EValorWeaponSlot::Primary))
		{
			Combat->HandleEquipSlotInput(EValorWeaponSlot::Primary);
		}
		else if (Combat->GetWeaponInSlot(EValorWeaponSlot::Secondary))
		{
			Combat->HandleEquipSlotInput(EValorWeaponSlot::Secondary);
		}
	}
}

FVector AValorBotController::GetAimPoint(const AValorCharacter& Other) const
{
	// 판정 도형은 메시 물리 에셋을 따른다 → 같은 뼈를 노린다. 뼈가 없으면(메시 없음) 눈 높이 / 캡슐 가운데.
	static const FName HeadBone(TEXT("head"));
	static const FName ChestBone(TEXT("spine_03"));
	const USkeletalMeshComponent* Mesh = Other.GetMesh();
	const FName Bone = bAimAtHead ? HeadBone : ChestBone;
	if (Mesh && Mesh->GetBoneIndex(Bone) != INDEX_NONE)
	{
		return Mesh->GetBoneLocation(Bone);
	}
	return bAimAtHead ? Other.GetPawnViewLocation() : Other.GetActorLocation() + FVector(0.0f, 0.0f, 20.0f);
}

bool AValorBotController::CanSee(const AValorCharacter& Other, const FVector& EyeLocation) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	// 머리와 몸통 중 하나라도 보이면 보인다(엄폐 뒤 머리만 나온 적도 본다).
	const USkeletalMeshComponent* Mesh = Other.GetMesh();
	TArray<FVector, TInlineAllocator<2>> Points;
	Points.Add(Mesh && Mesh->GetBoneIndex(TEXT("head")) != INDEX_NONE ? Mesh->GetBoneLocation(TEXT("head")) : Other.GetPawnViewLocation());
	Points.Add(Other.GetActorLocation());

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ValorBotSight), false, GetPawn());
	for (TActorIterator<AValorCharacter> It(World); It; ++It)
	{
		QueryParams.AddIgnoredActor(*It);
	}

	for (const FVector& Point : Points)
	{
		// 연막: 선이 연막 구 안을 지나가면 가린다(두 끝이 다 밖일 때. 안에 있으면 가까운 것은 보인다 — 섬광·정찰과 같은 규칙).
		bool bSmoked = false;
		for (TActorIterator<AValorSmokeCloud> It(World); It; ++It)
		{
			const FVector Closest = FMath::ClosestPointOnSegment(It->GetActorLocation(), EyeLocation, Point);
			if (It->ContainsLocation(Closest) && !It->ContainsLocation(EyeLocation) && !It->ContainsLocation(Point))
			{
				bSmoked = true;
				break;
			}
		}
		FHitResult Hit;
		if (!bSmoked && !World->LineTraceSingleByChannel(Hit, EyeLocation, Point, ECC_Visibility, QueryParams))
		{
			return true;
		}
	}
	return false;
}

void AValorBotController::UpdatePerception(double Now)
{
	AValorCharacter* BotCharacter = GetValorCharacter();
	UWorld* World = GetWorld();
	if (!BotCharacter || !World)
	{
		return;
	}

	// 섬광: 아무것도 보지 못한다(조준도 잃는다). 구매·요원 선택 단계에도 싸우지 않는다
	// (이 맵처럼 두 스폰이 서로 보이면 장벽 너머로 쏘게 된다. 발로란트도 구매 단계엔 서로 만나지 않는다).
	if (Now < FlashedUntil || !IsEngagementAllowedByMatch())
	{
		if (Target.IsValid())
		{
			LastHadTargetTime = Now;
		}
		Target.Reset();
		ReleaseTrigger();
		return;
	}

	const FVector Eye = BotCharacter->GetPawnViewLocation();
	const FVector Facing = GetControlRotation().Vector();
	const float CosHalfAngle = FMath::Cos(FMath::DegreesToRadians(ValorBotTuning::SightHalfAngleDegrees));
	const bool bAlert = Now < AlertUntil;

	// 지금 표적이 아직 보이면 계속 잡는다(시야각 무시 — 이미 보고 있는 적).
	AValorCharacter* Current = Target.Get();
	if (Current && Current->IsAlive() && CanSee(*Current, Eye))
	{
		TargetLastSeenTime = Now;
		return;
	}

	AValorCharacter* Best = nullptr;
	float BestDistanceSquared = FMath::Square(ValorBotTuning::SightRangeCm);
	for (TActorIterator<AValorCharacter> It(World); It; ++It)
	{
		AValorCharacter* Other = *It;
		if (Other == BotCharacter || !Other->IsAlive() || ValorTeams::AreAllies(BotCharacter, Other))
		{
			continue;
		}
		const FVector ToOther = Other->GetActorLocation() - Eye;
		const float DistanceSquared = ToOther.SizeSquared();
		if (DistanceSquared >= BestDistanceSquared)
		{
			continue;
		}
		if (!bAlert && (ToOther.GetSafeNormal() | Facing) < CosHalfAngle)
		{
			continue;
		}
		if (CanSee(*Other, Eye))
		{
			Best = Other;
			BestDistanceSquared = DistanceSquared;
		}
	}

	if (Best)
	{
		if (Best != Current)
		{
			AcquireTarget(Best, Now);
		}
		TargetLastSeenTime = Now;
		return;
	}

	// 아무도 안 보인다: 잠깐은 기억하고(조준 유지, 사격 중지), 지나면 놓는다.
	if (Current && (!Current->IsAlive() || Now - TargetLastSeenTime > ValorBotTuning::TargetMemorySeconds))
	{
		Target.Reset();
		LastHadTargetTime = Now;
	}
}

void AValorBotController::AcquireTarget(AValorCharacter* NewTarget, double Now)
{
	Target = NewTarget;
	TargetAcquiredTime = Now;
	TargetLastSeenTime = Now;
	bAimAtHead = Random.FRand() < Profile.HeadshotChance;

	// 처음 잡을 때 크게 빗나간 곳에서 시작해 점점 맞춘다(플릭 → 미세 조정).
	const float Angle = Random.FRandRange(0.0f, 2.0f * PI);
	AimError = FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Profile.InitialAimErrorDegrees;
	AimErrorGoal = FVector2D::ZeroVector;
	NextJitterTime = Now;
}

// ======================================================================================
// 조준·사격(매 프레임)
// ======================================================================================

void AValorBotController::UpdateAim(float DeltaSeconds, double Now)
{
	AValorCharacter* BotCharacter = GetValorCharacter();
	const FRotator Current = GetControlRotation();
	float TurnRate = Profile.TurnRateDegreesPerSecond;

	const AValorCharacter* CurrentTarget = Target.Get();
	if (CurrentTarget)
	{
		if (Now >= NextJitterTime)
		{
			NextJitterTime = Now + ValorBotTuning::JitterIntervalSeconds;
			const float Angle = Random.FRandRange(0.0f, 2.0f * PI);
			AimErrorGoal = FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Random.FRandRange(0.0f, Profile.AimJitterDegrees);
		}
		AimError = ValorBotRules::DecayAimError(AimError, AimErrorGoal, DeltaSeconds, Profile.AimErrorHalfLifeSeconds);

		const FRotator TrueAim = (GetAimPoint(*CurrentTarget) - BotCharacter->GetPawnViewLocation()).Rotation();
		DesiredAim = FRotator(TrueAim.Pitch + AimError.Y, TrueAim.Yaw + AimError.X, 0.0f);
	}
	else if (Behavior == EValorBotBehavior::Hunt && !MoveDirection.IsNearlyZero())
	{
		// 걸어가는 쪽을 본다(천천히).
		DesiredAim = FRotator(0.0f, MoveDirection.Rotation().Yaw, 0.0f);
		TurnRate *= 0.5f;
	}
	else
	{
		DesiredAim = Current;
	}

	const FRotator NewRotation = ValorBotRules::StepAimToward(Current, DesiredAim, TurnRate * DeltaSeconds);
	SetControlRotation(NewRotation);
	// 일반 컨트롤러는 AIController처럼 폰 회전을 맞춰 주지 않는다 → 직접 (캐릭터는 컨트롤러 요만 따른다).
	BotCharacter->FaceRotation(NewRotation, DeltaSeconds);
}

void AValorBotController::PressTrigger(double HoldUntil)
{
	AValorCharacter* BotCharacter = GetValorCharacter();
	UValorCombatComponent* Combat = BotCharacter ? BotCharacter->GetCombatComponent() : nullptr;
	if (!Combat)
	{
		return;
	}
	bTriggerHeld = true;
	TriggerReleaseTime = HoldUntil;
	++TriggerPressCount;
	Combat->HandleFireInputPressed();
}

void AValorBotController::ReleaseTrigger()
{
	if (!bTriggerHeld)
	{
		return;
	}
	bTriggerHeld = false;
	AValorCharacter* BotCharacter = GetValorCharacter();
	if (UValorCombatComponent* Combat = BotCharacter ? BotCharacter->GetCombatComponent() : nullptr)
	{
		Combat->HandleFireInputReleased();
	}
}

void AValorBotController::UpdateTrigger(double Now)
{
	AValorCharacter* BotCharacter = GetValorCharacter();
	UValorCombatComponent* Combat = BotCharacter ? BotCharacter->GetCombatComponent() : nullptr;
	if (!Combat)
	{
		return;
	}

	AValorWeaponBase* Weapon = Combat->GetEquippedWeapon();
	const bool bAuto = Weapon && Weapon->IsAutomatic();
	const float FireInterval = Weapon ? FMath::Max(Weapon->GetFireInterval(false), 0.01f) : 0.5f;

	// 쥐고 있는 중: 정한 시간이 됐거나 표적이 안 보이면 놓는다.
	if (bTriggerHeld)
	{
		const bool bTargetVisible = Target.IsValid() && Now - TargetLastSeenTime <= ValorBotTuning::ThinkIntervalSeconds * 1.5;
		if (Now >= TriggerReleaseTime || !bTargetVisible)
		{
			ReleaseTrigger();
			NextTriggerTime = Now + (bAuto ? Profile.BurstPauseSeconds * Random.FRandRange(0.8f, 1.25f) : FMath::Max(FireInterval, Profile.BurstPauseSeconds * 0.6f));
		}
		return;
	}

	// 탄창: 비면 바로, 싸울 상대가 없으면 반 넘게 쓴 탄창을 미리 갈아 둔다.
	if (Weapon)
	{
		if (PeakMagazineWeapon.Get() != Weapon)
		{
			PeakMagazineWeapon = Weapon;
			PeakMagazineAmmo = 0;
		}
		PeakMagazineAmmo = FMath::Max(PeakMagazineAmmo, Weapon->GetCurrentMagazineAmmo());
		const bool bIdleLongEnough = !Target.IsValid() && Now - LastHadTargetTime > 2.0;
		if (!Combat->IsReloading() && (Weapon->GetCurrentMagazineAmmo() <= 0 || (bIdleLongEnough && Weapon->GetCurrentMagazineAmmo() * 2 < PeakMagazineAmmo)))
		{
			Combat->HandleReloadInputPressed();
			return;
		}
	}

	// 지금 보이는 표적만 쏜다(잠깐 가려져 기억만 하는 표적은 조준만 유지하고 쏘지 않는다 — 연막·벽 너머 사격 금지).
	const AValorCharacter* CurrentTarget = Target.Get();
	const bool bTargetVisible = CurrentTarget && Now - TargetLastSeenTime <= ValorBotTuning::ThinkIntervalSeconds * 1.5;
	if (!bTargetVisible || Now < NextTriggerTime || Now < FlashedUntil || Combat->IsReloading())
	{
		return;
	}
	// 보고 반응할 시간이 지났고, 조준이 "맞췄다고 생각한 곳"에 도착했으면 쏜다(오차는 그대로 빗나감이 된다).
	if (Now - TargetAcquiredTime < Profile.ReactionSeconds || ValorBotRules::AngleBetweenDegrees(GetControlRotation(), DesiredAim) > ValorBotTuning::FireSettleDegrees)
	{
		return;
	}

	const float Distance = FVector::Dist(BotCharacter->GetActorLocation(), CurrentTarget->GetActorLocation());
	if (Weapon)
	{
		// 연사: 정한 발 수만큼 쥐었다 놓는다(마지막 발 직후에 놓도록 반 간격 빼기). 단발: 한 번 누르고 바로 놓는다.
		const int32 Shots = bAuto ? ValorBotRules::PickBurstShots(Distance, Profile) : 1;
		PressTrigger(Now + (bAuto ? (Shots - 0.5) * FireInterval : 0.03));
	}
	else if (Combat->IsMeleeActive() && Distance <= ValorBotRules::MeleeEngageDistanceCm)
	{
		PressTrigger(Now + 0.03);
	}
}

// ======================================================================================
// 이동(매 프레임 입력, 방향은 가끔 바꾼다)
// ======================================================================================

bool AValorBotController::IsPathBlocked(const FVector& Direction, float DistanceCm) const
{
	const AValorCharacter* BotCharacter = GetValorCharacter();
	const UWorld* World = GetWorld();
	if (!BotCharacter || !World || Direction.IsNearlyZero())
	{
		return false;
	}
	// 무릎 위 높이에서 캡슐보다 조금 가는 구로 쓸어 본다(작은 턱은 이동 컴포넌트가 올라간다).
	const float Radius = BotCharacter->GetCapsuleComponent() ? BotCharacter->GetCapsuleComponent()->GetScaledCapsuleRadius() * 0.8f : 30.0f;
	const FVector Start = BotCharacter->GetActorLocation() + FVector(0.0f, 0.0f, 20.0f);
	const FVector End = Start + (Direction.GetSafeNormal2D() * DistanceCm);
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ValorBotMove), false, BotCharacter);
	FHitResult Hit;
	return World->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(Radius), QueryParams)
		&& !Cast<APawn>(Hit.GetActor());
}

void AValorBotController::UpdateStrafeDirection(double Now)
{
	const AValorCharacter* BotCharacter = GetValorCharacter();
	const FVector Right = FRotationMatrix(FRotator(0.0f, GetControlRotation().Yaw, 0.0f)).GetUnitAxis(EAxis::Y);
	if (Now >= NextStrafeDecisionTime)
	{
		// ADAD: 0.25~0.8초마다 방향을 바꾸고, 가끔 멈춘다. 기준점에서 멀어지면 돌아오는 쪽으로.
		const FVector FromAnchor = BotCharacter->GetActorLocation() - Anchor;
		if (FromAnchor.Size2D() > ValorBotTuning::StrafeLeashCm)
		{
			StrafeSign = (FromAnchor | Right) > 0.0f ? -1 : 1;
		}
		else if (Random.FRand() < 0.2f)
		{
			StrafeSign = 0;
		}
		else
		{
			StrafeSign = StrafeSign == 0 ? (Random.FRand() < 0.5f ? -1 : 1) : -StrafeSign;
		}
		NextStrafeDecisionTime = Now + (StrafeSign == 0 ? Random.FRandRange(0.2f, 0.4f) : Random.FRandRange(0.25f, 0.8f));
	}

	MoveDirection = Right * static_cast<float>(StrafeSign);
	if (StrafeSign != 0 && IsPathBlocked(MoveDirection, 80.0f))
	{
		StrafeSign = -StrafeSign;
		MoveDirection = -MoveDirection;
	}
}

FVector AValorBotController::PickHuntDirection(const FVector& Goal) const
{
	const AValorCharacter* BotCharacter = GetValorCharacter();
	const FVector ToGoal = (Goal - BotCharacter->GetActorLocation()).GetSafeNormal2D();
	if (ToGoal.IsNearlyZero())
	{
		return FVector::ZeroVector;
	}
	// 곧장 → 막히면 좌우로 점점 크게 돌려 본다(내비메시 없이 쓰는 단순한 장애물 피하기).
	for (const float Offset : {0.0f, 35.0f, -35.0f, 70.0f, -70.0f, 105.0f, -105.0f})
	{
		const FVector Candidate = ToGoal.RotateAngleAxis(Offset, FVector::UpVector);
		if (!IsPathBlocked(Candidate, 150.0f))
		{
			return Candidate;
		}
	}
	return ToGoal.RotateAngleAxis(150.0f, FVector::UpVector);
}

bool AValorBotController::IsEngagementAllowedByMatch() const
{
	// 구매·요원 선택 단계에는 스폰에 있고(장벽에 몸을 비비지 않게) 쏘지 않는다.
	const UWorld* World = GetWorld();
	const AValorGameState* GameState = World ? World->GetGameState<AValorGameState>() : nullptr;
	// 사격장(8-6)은 늘 구매 단계지만 싸워도 된다(Fight·Hunt 봇 연습).
	if (!GameState || !GameState->UsesRounds() || GameState->IsPracticeRange())
	{
		return true;
	}
	const EValorRoundPhase Phase = GameState->GetRoundPhase();
	return Phase != EValorRoundPhase::BuyPhase && Phase != EValorRoundPhase::AgentSelect;
}

AValorCharacter* AValorBotController::FindNearestEnemy() const
{
	AValorCharacter* BotCharacter = GetValorCharacter();
	AValorCharacter* Best = nullptr;
	float BestDistanceSquared = TNumericLimits<float>::Max();
	for (TActorIterator<AValorCharacter> It(GetWorld()); It; ++It)
	{
		if (*It == BotCharacter || !It->IsAlive() || ValorTeams::AreAllies(BotCharacter, *It))
		{
			continue;
		}
		const float DistanceSquared = FVector::DistSquared(It->GetActorLocation(), BotCharacter->GetActorLocation());
		if (DistanceSquared < BestDistanceSquared)
		{
			Best = *It;
			BestDistanceSquared = DistanceSquared;
		}
	}
	return Best;
}

void AValorBotController::UpdateMovement(double Now)
{
	AValorCharacter* BotCharacter = GetValorCharacter();
	if (!BotCharacter)
	{
		return;
	}

	// 쏘는 동안은 멈춘다(움직이며 쏘면 이동 부정확도로 빗나간다 — 사람의 카운터 스트레이프와 같은 이유).
	if (bTriggerHeld)
	{
		return;
	}

	if (Behavior == EValorBotBehavior::Hunt)
	{
		AValorCharacter* CurrentTarget = Target.Get();
		const bool bKnifeOnly = !BotCharacter->GetCombatComponent() || !BotCharacter->GetCombatComponent()->GetEquippedWeapon();
		const bool bEngaged = CurrentTarget && !bKnifeOnly
			&& FVector::Dist(CurrentTarget->GetActorLocation(), BotCharacter->GetActorLocation()) <= ValorBotTuning::HuntEngageDistanceCm;
		if (bEngaged)
		{
			// 가까이 보이는 적: 그 자리를 기준점으로 무빙하며 싸운다.
			Anchor = BotCharacter->GetActorLocation();
			UpdateStrafeDirection(Now);
		}
		else if (!IsEngagementAllowedByMatch())
		{
			MoveDirection = FVector::ZeroVector;
		}
		else if (Now >= NextHuntDecisionTime)
		{
			NextHuntDecisionTime = Now + ValorBotTuning::ThinkIntervalSeconds;
			const AValorCharacter* Goal = CurrentTarget ? CurrentTarget : FindNearestEnemy();
			MoveDirection = Goal ? PickHuntDirection(Goal->GetActorLocation()) : FVector::ZeroVector;
			// 칼만 들었으면 바로 앞까지, 아니면 너무 붙지 않는다.
			if (Goal && FVector::Dist2D(Goal->GetActorLocation(), BotCharacter->GetActorLocation()) < (bKnifeOnly ? 100.0f : 300.0f))
			{
				MoveDirection = FVector::ZeroVector;
			}
		}

		// 막힘: 1초 동안 거의 못 움직였으면 옆으로 비켜 간다.
		if (Now >= NextProgressCheckTime)
		{
			const bool bTryingToMove = !MoveDirection.IsNearlyZero();
			if (bTryingToMove && FVector::Dist2D(ProgressCheckLocation, BotCharacter->GetActorLocation()) < ValorBotTuning::MinProgressCm && Now >= UnstuckUntil)
			{
				UnstuckDirection = MoveDirection.RotateAngleAxis(Random.FRand() < 0.5f ? 90.0f : -90.0f, FVector::UpVector);
				UnstuckUntil = Now + ValorBotTuning::UnstuckSeconds;
			}
			ProgressCheckLocation = BotCharacter->GetActorLocation();
			NextProgressCheckTime = Now + ValorBotTuning::ProgressIntervalSeconds;
		}
		if (Now < UnstuckUntil)
		{
			MoveDirection = UnstuckDirection;
		}
	}
	else
	{
		// Strafe·Fight: 스폰 자리 근처 ADAD.
		UpdateStrafeDirection(Now);
	}

	if (!MoveDirection.IsNearlyZero())
	{
		BotCharacter->AddMovementInput(MoveDirection, 1.0f);
	}
}
