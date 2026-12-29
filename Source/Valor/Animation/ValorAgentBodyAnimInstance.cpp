#include "Animation/ValorAgentBodyAnimInstance.h"

#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "BonePose.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/ValorAbilityCastComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/PackageName.h"
#include "ValorCharacter.h"
#include "Weapons/ValorWeaponBase.h"

namespace
{
	constexpr int32 DirectionCount = 8;
	constexpr float DegreesPerDirection = 360.0f / DirectionCount;

	// 재생 배율 1일 때 디딘 발이 뒤로 가는 속도(cm/s, 2026-12-29 시퀀스에서 잰 값의 방향별 평균).
	// 실제 이동 속도를 이 값으로 나눈 배율로 재생해야 발이 바닥에서 미끄러지지 않는다.
	constexpr float RunFootSpeed = 204.0f;
	constexpr float WalkFootSpeed = 205.0f;
	constexpr float CrouchFootSpeed = 132.0f;
	constexpr float MaxGaitPlayRate = 2.8f;

	constexpr float StanceBlendSeconds = 0.15f;
	constexpr float UpperBlendSeconds = 0.15f;
	constexpr float DirectionDegreesPerSecond = 720.0f;

	// 발사 반동: 상체가 뒤로 밀렸다 돌아오는 각도(도)와 줄어드는 빠르기.
	constexpr float FireKickDegrees = 2.5f;
	constexpr float FireKickDecay = 16.0f;

	// 사망 시퀀스는 몸이 2.5m 뒤로 날아간다. 벽을 뚫고 나가 보이지 않도록 수평 이동을 이 비율로 줄인다.
	constexpr double DeathTravelScale = 0.35;

	const TCHAR* const AnimationRoot = TEXT("/Game/ValorantAsset/Characters/Brimstone/Animation/");
	const TCHAR* const CorePrefix = TEXT("Brimstone_Anim_TP_Sarge_S0_Skelmesh_TP_Core_");
	const TCHAR* const GunPrefix = TEXT("Brimstone_TP_Sarge_S0_Skelmesh_TP_Core_");

	// 파일이 없는 PC에서 로드 오류를 쌓지 않도록 있는지 먼저 본다.
	UAnimSequence* LoadBodySequence(const TCHAR* Prefix, const FString& Name)
	{
		const FString AssetName = FString(Prefix) + Name;
		const FString PackageName = FString(AnimationRoot) + AssetName;
		return FPackageName::DoesPackageExist(PackageName) ? LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("%s.%s"), *PackageName, *AssetName)) : nullptr;
	}

	void LoadDirections(const TCHAR* Gait, TArray<TObjectPtr<UAnimSequence>>& OutSequences)
	{
		static const TCHAR* const Directions[DirectionCount] = {TEXT("N"), TEXT("NE"), TEXT("E"), TEXT("SE"), TEXT("S"), TEXT("SW"), TEXT("W"), TEXT("NW")};
		OutSequences.Reset(DirectionCount);
		for (const TCHAR* Direction : Directions)
		{
			OutSequences.Add(LoadBodySequence(CorePrefix, FString::Printf(TEXT("%s%s_LB"), Gait, Direction)));
		}
	}

	void SamplePose(const UAnimSequence* Sequence, double Time, FAnimationPoseData& OutPose)
	{
		if (Sequence)
		{
			Sequence->GetAnimationPose(OutPose, FAnimExtractContext(Time, false));
		}
		else
		{
			OutPose.GetPose().ResetToRefPose();
		}
	}

	double LoopTime(const UAnimSequence* Sequence, double Time)
	{
		const double Length = Sequence ? Sequence->GetPlayLength() : 0.0;
		return Length > UE_KINDA_SMALL_NUMBER ? FMath::Fmod(Time, Length) : 0.0;
	}
}

// =====================================================================================================
// 프록시
// =====================================================================================================

FValorAgentBodyProxy::FValorAgentBodyProxy(UAnimInstance* InAnimInstance)
	: FAnimInstanceProxy(InAnimInstance)
{
}

void FValorAgentBodyProxy::Initialize(UAnimInstance* InAnimInstance)
{
	FAnimInstanceProxy::Initialize(InAnimInstance);

	Instance = Cast<UValorAgentBodyAnimInstance>(InAnimInstance);
	const USkeletalMeshComponent* MeshComponent = InAnimInstance ? InAnimInstance->GetSkelMeshComponent() : nullptr;
	const USkeletalMesh* SkeletalMesh = MeshComponent ? MeshComponent->GetSkeletalMeshAsset() : nullptr;
	if (!SkeletalMesh)
	{
		return;
	}

	// 이 리그는 Splitter 아래에서 골반(다리)과 Spine1(상체)이 갈라진다. Splitter의 회전은 모든 시퀀스에서 같으므로
	// 상체의 로컬 자세를 하체 위에 그대로 얹어도 방향이 틀어지지 않는다.
	const FReferenceSkeleton& RefSkeleton = SkeletalMesh->GetRefSkeleton();
	SplitBone = RefSkeleton.FindBoneIndex(TEXT("Splitter"));
	UpperRootBone = RefSkeleton.FindBoneIndex(TEXT("Spine1"));
	AimBones[0] = RefSkeleton.FindBoneIndex(TEXT("Spine2"));
	AimBones[1] = RefSkeleton.FindBoneIndex(TEXT("Spine3"));
	AimBones[2] = RefSkeleton.FindBoneIndex(TEXT("Spine4"));
}

void FValorAgentBodyProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);

	if (const UValorAgentBodyAnimInstance* BodyInstance = Cast<UValorAgentBodyAnimInstance>(InAnimInstance))
	{
		Instance = BodyInstance;
		Inputs = BodyInstance->PoseInputs;
	}
}

void FValorAgentBodyProxy::Update(float DeltaSeconds)
{
	PoseTime += DeltaSeconds;
	if (Inputs.bDead)
	{
		DeathTime += DeltaSeconds;
		return;
	}
	DeathTime = 0.0f;

	const float StanceStep = DeltaSeconds / StanceBlendSeconds;
	for (int32 StanceIndex = 0; StanceIndex < static_cast<int32>(EValorBodyStance::Count); ++StanceIndex)
	{
		const float Target = StanceIndex == static_cast<int32>(Inputs.Stance) ? 1.0f : 0.0f;
		StanceWeights[StanceIndex] = FMath::Clamp(Target, StanceWeights[StanceIndex] - StanceStep, StanceWeights[StanceIndex] + StanceStep);
	}

	const bool bMoving = Inputs.Stance == EValorBodyStance::Run || Inputs.Stance == EValorBodyStance::Walk || Inputs.Stance == EValorBodyStance::CrouchWalk;
	if (bMoving)
	{
		// 방향은 가까운 쪽으로 돈다(-180과 180을 넘나들 때 한 바퀴 돌지 않게).
		const float Delta = FMath::FindDeltaAngleDegrees(SmoothedDirection, Inputs.MoveDirection);
		SmoothedDirection = FRotator::NormalizeAxis(SmoothedDirection + FMath::Clamp(Delta, -DirectionDegreesPerSecond * DeltaSeconds, DirectionDegreesPerSecond * DeltaSeconds));

		const float FootSpeed = Inputs.Stance == EValorBodyStance::Run ? RunFootSpeed : (Inputs.Stance == EValorBodyStance::Walk ? WalkFootSpeed : CrouchFootSpeed);
		const UAnimSequence* Forward = Instance ? Instance->GetGaitSequence(Inputs.Stance, 0) : nullptr;
		const float Length = Forward ? Forward->GetPlayLength() : 1.0f;
		const float PlayRate = FMath::Clamp(Inputs.GroundSpeed / FootSpeed, 0.0f, MaxGaitPlayRate);
		GaitPhase = FMath::Frac(GaitPhase + ((DeltaSeconds * PlayRate) / FMath::Max(Length, 0.1f)));
	}

	UpperTime += DeltaSeconds;
	PreviousUpperTime += DeltaSeconds;
	UpperBlend = FMath::Min(1.0f, UpperBlend + (DeltaSeconds / UpperBlendSeconds));
	if (Inputs.Upper != CurrentUpper)
	{
		PreviousUpper = CurrentUpper;
		PreviousUpperTime = UpperTime;
		CurrentUpper = Inputs.Upper;
		UpperTime = 0.0f;
		UpperBlend = 0.0f;
	}
}

bool FValorAgentBodyProxy::Evaluate(FPoseContext& Output)
{
	if (!Instance || !Instance->HasAnimations())
	{
		Output.ResetToRefPose();
		return true;
	}

	if (Inputs.bDead)
	{
		EvaluateDeath(Output);
		return true;
	}

	EvaluateLowerBody(Output);
	EvaluateUpperBody(Output);
	ApplyAimPitch(Output);
	return true;
}

void FValorAgentBodyProxy::EvaluateLowerBody(FPoseContext& Output) const
{
	TArray<FCompactPose, TInlineAllocator<10>> Poses;
	TArray<FBlendedCurve, TInlineAllocator<10>> Curves;
	TArray<UE::Anim::FStackAttributeContainer, TInlineAllocator<10>> AttributeSets;
	TArray<float, TInlineAllocator<10>> Weights;
	float TotalWeight = 0.0f;

	auto AddPose = [&](const UAnimSequence* Sequence, double Time, float Weight)
	{
		if (!Sequence || Weight <= 0.001f)
		{
			return;
		}
		FCompactPose& Pose = Poses.AddDefaulted_GetRef();
		Pose.SetBoneContainer(&Output.Pose.GetBoneContainer());
		FBlendedCurve& Curve = Curves.AddDefaulted_GetRef();
		Curve.InitFrom(Output.Curve);
		FAnimationPoseData PoseData(Pose, Curve, AttributeSets.AddDefaulted_GetRef());
		SamplePose(Sequence, Time, PoseData);
		Weights.Add(Weight);
		TotalWeight += Weight;
	};

	auto Weight = [this](EValorBodyStance Stance) { return StanceWeights[static_cast<int32>(Stance)]; };
	AddPose(Instance->IdleSequence, LoopTime(Instance->IdleSequence, PoseTime), Weight(EValorBodyStance::Idle));
	AddPose(Instance->CrouchIdleSequence, LoopTime(Instance->CrouchIdleSequence, PoseTime), Weight(EValorBodyStance::CrouchIdle));
	AddPose(Instance->FallingSequence, LoopTime(Instance->FallingSequence, PoseTime), Weight(EValorBodyStance::Falling));

	// 이동: 방향이 끼인 두 시퀀스만 섞는다. 같은 위상으로 뽑아야 두 시퀀스의 디딘 발이 같다.
	const float DirectionPosition = FMath::Fmod(SmoothedDirection + 360.0f, 360.0f) / DegreesPerDirection;
	const int32 FirstDirection = FMath::FloorToInt32(DirectionPosition) % DirectionCount;
	const int32 SecondDirection = (FirstDirection + 1) % DirectionCount;
	const float SecondWeight = FMath::Frac(DirectionPosition);
	for (const EValorBodyStance Gait : {EValorBodyStance::Run, EValorBodyStance::Walk, EValorBodyStance::CrouchWalk})
	{
		const UAnimSequence* First = Instance->GetGaitSequence(Gait, FirstDirection);
		const UAnimSequence* Second = Instance->GetGaitSequence(Gait, SecondDirection);
		AddPose(First, First ? GaitPhase * First->GetPlayLength() : 0.0, Weight(Gait) * (1.0f - SecondWeight));
		AddPose(Second, Second ? GaitPhase * Second->GetPlayLength() : 0.0, Weight(Gait) * SecondWeight);
	}

	if (Poses.Num() == 0)
	{
		Output.ResetToRefPose();
		return;
	}
	if (Poses.Num() == 1)
	{
		Output.Pose = Poses[0];
		return;
	}

	for (float& PoseWeight : Weights)
	{
		PoseWeight /= TotalWeight;
	}
	FAnimationPoseData OutputData(Output);
	FAnimationRuntime::BlendPosesTogether(Poses, Curves, AttributeSets, Weights, OutputData);
}

void FValorAgentBodyProxy::EvaluateUpperBody(FPoseContext& Output) const
{
	const FBoneContainer& BoneContainer = Output.Pose.GetBoneContainer();
	const FCompactPoseBoneIndex UpperRoot = UpperRootBone == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : BoneContainer.MakeCompactPoseIndex(FMeshPoseBoneIndex(UpperRootBone));
	if (!UpperRoot.IsValid())
	{
		return;
	}

	// 재장전은 총마다 시간이 다르므로 시퀀스를 그 시간에 맞춰 늘리고, 한 번 재생하는 자세는 끝에서 멈춘다.
	auto SampleUpper = [this, &Output](EValorBodyUpper Upper, float Time, FCompactPose& OutPose)
	{
		const UAnimSequence* Sequence = Instance->GetUpperSequence(Upper);
		double SampleTime = LoopTime(Sequence, PoseTime);
		if (Sequence && (Upper == EValorBodyUpper::Reload || Upper == EValorBodyUpper::AbilityCast))
		{
			const double Length = Sequence->GetPlayLength();
			const double Rate = Upper == EValorBodyUpper::Reload && Inputs.ReloadSeconds > 0.1f ? Length / Inputs.ReloadSeconds : 1.0;
			SampleTime = FMath::Min(Time * Rate, Length - 0.001);
		}
		OutPose.SetBoneContainer(&Output.Pose.GetBoneContainer());
		FBlendedCurve Curve;
		Curve.InitFrom(Output.Curve);
		UE::Anim::FStackAttributeContainer Attributes;
		FAnimationPoseData PoseData(OutPose, Curve, Attributes);
		SamplePose(Sequence, SampleTime, PoseData);
	};

	FCompactPose UpperPose;
	SampleUpper(CurrentUpper, UpperTime, UpperPose);
	FCompactPose FadingPose;
	const bool bFading = UpperBlend < 1.0f;
	if (bFading)
	{
		SampleUpper(PreviousUpper, PreviousUpperTime, FadingPose);
	}

	// 부모가 자식보다 앞에 있으므로 한 번 훑으면 Spine1 아래 뼈를 모두 고를 수 있다.
	TArray<bool, TInlineAllocator<300>> IsUpper;
	IsUpper.SetNumZeroed(Output.Pose.GetNumBones());
	for (const FCompactPoseBoneIndex BoneIndex : Output.Pose.ForEachBoneIndex())
	{
		const FCompactPoseBoneIndex Parent = BoneContainer.GetParentBoneIndex(BoneIndex);
		IsUpper[BoneIndex.GetInt()] = BoneIndex == UpperRoot || (Parent.IsValid() && IsUpper[Parent.GetInt()]);
		if (!IsUpper[BoneIndex.GetInt()])
		{
			continue;
		}

		FTransform Local = UpperPose[BoneIndex];
		if (bFading)
		{
			Local.Blend(FadingPose[BoneIndex], UpperPose[BoneIndex], UpperBlend);
		}
		Output.Pose[BoneIndex] = Local;
	}
}

void FValorAgentBodyProxy::ApplyAimPitch(FPoseContext& Output) const
{
	const float Kick = FireKickDegrees * FMath::Exp(-Inputs.TimeSinceLastFire * FireKickDecay);
	const float Pitch = Inputs.AimPitch + Kick;
	if (FMath::IsNearlyZero(Pitch, 0.01f))
	{
		return;
	}

	// 척추 세 뼈에 똑같이 나눠 돌린다. 한 뼈에 몰면 허리가 접혀 보인다. 컴포넌트 공간에서 돌리므로 뼈 축 방향과 무관하다.
	const FQuat Step = FRotator(Pitch / UE_ARRAY_COUNT(AimBones), 0.0f, 0.0f).Quaternion();
	const FBoneContainer& BoneContainer = Output.Pose.GetBoneContainer();
	FCSPose<FCompactPose> CSPose;
	CSPose.InitPose(Output.Pose);
	for (const int32 MeshBone : AimBones)
	{
		const FCompactPoseBoneIndex Bone = MeshBone == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : BoneContainer.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshBone));
		if (!Bone.IsValid())
		{
			continue;
		}
		FTransform BoneCS = CSPose.GetComponentSpaceTransform(Bone);
		BoneCS.SetRotation(Step * BoneCS.GetRotation());
		const FBoneTransform Changed[] = {FBoneTransform(Bone, BoneCS)};
		CSPose.SafeSetCSBoneTransforms(Changed);
	}
	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPosesSafe(CSPose, Output.Pose);
}

void FValorAgentBodyProxy::EvaluateDeath(FPoseContext& Output) const
{
	const UAnimSequence* Death = Instance->DeathSequence;
	FAnimationPoseData PoseData(Output);
	SamplePose(Death, Death ? FMath::Min<double>(DeathTime, Death->GetPlayLength() - 0.001) : 0.0, PoseData);

	const FCompactPoseBoneIndex Split = SplitBone == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Output.Pose.GetBoneContainer().MakeCompactPoseIndex(FMeshPoseBoneIndex(SplitBone));
	if (!Death || !Split.IsValid())
	{
		return;
	}

	// 컴포넌트 공간에서 수평 이동만 줄인다(로컬 축은 위아래가 섞여 있어 로컬에서 줄이면 몸이 바닥에 묻히거나 뜬다).
	FCSPose<FCompactPose> CSPose;
	CSPose.InitPose(Output.Pose);
	FTransform SplitCS = CSPose.GetComponentSpaceTransform(Split);
	const FVector Location = SplitCS.GetLocation();
	SplitCS.SetLocation(FVector(Location.X * DeathTravelScale, Location.Y * DeathTravelScale, Location.Z));
	const FBoneTransform Changed[] = {FBoneTransform(Split, SplitCS)};
	CSPose.SafeSetCSBoneTransforms(Changed);
	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPosesSafe(CSPose, Output.Pose);
}

// =====================================================================================================
// 애님 인스턴스
// =====================================================================================================

FAnimInstanceProxy* UValorAgentBodyAnimInstance::CreateAnimInstanceProxy()
{
	return new FValorAgentBodyProxy(this);
}

void UValorAgentBodyAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	if (UpperSequences.Num() > 0)
	{
		return;
	}

	LoadDirections(TEXT("Run"), RunSequences);
	LoadDirections(TEXT("Walk"), WalkSequences);
	LoadDirections(TEXT("CrouchWalk"), CrouchWalkSequences);
	IdleSequence = LoadBodySequence(CorePrefix, TEXT("Idle_LB"));
	CrouchIdleSequence = LoadBodySequence(CorePrefix, TEXT("CrouchIdle_LB"));
	FallingSequence = LoadBodySequence(CorePrefix, TEXT("Falling_LB"));
	DeathSequence = LoadBodySequence(GunPrefix, TEXT("Death_Body_Front_LG"));

	UpperSequences.SetNum(static_cast<int32>(EValorBodyUpper::Count));
	auto SetUpper = [this](EValorBodyUpper Upper, UAnimSequence* Sequence) { UpperSequences[static_cast<int32>(Upper)] = Sequence; };
	SetUpper(EValorBodyUpper::Unarmed, LoadBodySequence(CorePrefix, TEXT("IdlePose_UB")));
	SetUpper(EValorBodyUpper::UnarmedCrouch, LoadBodySequence(CorePrefix, TEXT("CrouchPose_UB")));
	SetUpper(EValorBodyUpper::Gun, LoadBodySequence(GunPrefix, TEXT("AK_S0_IdlePose_UB")));
	SetUpper(EValorBodyUpper::Reload, LoadBodySequence(GunPrefix, TEXT("AK_S0_Reload_UB")));
	SetUpper(EValorBodyUpper::Ability, LoadBodySequence(CorePrefix, TEXT("Grenade_IdlePose_UB")));
	SetUpper(EValorBodyUpper::AbilityCast, LoadBodySequence(CorePrefix, TEXT("Grenade_ThrowPrimary_UB")));
}

void UValorAgentBodyAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	if (!OwnerCharacter)
	{
		return;
	}

	PoseInputs.bDead = !OwnerCharacter->IsAlive();
	PoseInputs.GroundSpeed = GroundSpeed;
	PoseInputs.MoveDirection = MoveDirection;
	PoseInputs.TimeSinceLastFire = TimeSinceLastFire;
	PoseInputs.ReloadSeconds = EquippedWeapon ? EquippedWeapon->GetReloadDuration() : 0.0f;
	// 위를 보면 양수(엔진 규칙). 부모의 AimPitch는 마네킹 에임 오프셋용으로 부호가 뒤집혀 있고 맨손이면 0이라 쓰지 않는다.
	PoseInputs.AimPitch = FRotator::NormalizeAxis(OwnerCharacter->GetBaseAimRotation().Pitch);

	if (bIsFalling)
	{
		PoseInputs.Stance = EValorBodyStance::Falling;
	}
	else if (bIsCrouched)
	{
		PoseInputs.Stance = bShouldMove ? EValorBodyStance::CrouchWalk : EValorBodyStance::CrouchIdle;
	}
	else if (bShouldMove)
	{
		PoseInputs.Stance = MovementState == EValorMovementState::Walking ? EValorBodyStance::Walk : EValorBodyStance::Run;
	}
	else
	{
		PoseInputs.Stance = EValorBodyStance::Idle;
	}

	// 스킬을 든 손이 무기보다 먼저다(든 동안 무기는 숨겨져 있다).
	const UValorAbilityCastComponent* CastComponent = OwnerCharacter->GetAbilityCastComponent();
	if (CastComponent && CastComponent->IsHandBusy())
	{
		PoseInputs.Upper = CastComponent->IsCasting() ? EValorBodyUpper::AbilityCast : EValorBodyUpper::Ability;
	}
	else if (bIsReloading)
	{
		PoseInputs.Upper = EValorBodyUpper::Reload;
	}
	else if (bHasEquippedWeapon)
	{
		PoseInputs.Upper = EValorBodyUpper::Gun;
	}
	else
	{
		PoseInputs.Upper = bIsCrouched ? EValorBodyUpper::UnarmedCrouch : EValorBodyUpper::Unarmed;
	}
}

const UAnimSequence* UValorAgentBodyAnimInstance::GetGaitSequence(EValorBodyStance Stance, int32 DirectionIndex) const
{
	const TArray<TObjectPtr<UAnimSequence>>& Sequences = Stance == EValorBodyStance::Run ? RunSequences : (Stance == EValorBodyStance::Walk ? WalkSequences : CrouchWalkSequences);
	return Sequences.IsValidIndex(DirectionIndex) ? Sequences[DirectionIndex].Get() : nullptr;
}

const UAnimSequence* UValorAgentBodyAnimInstance::GetUpperSequence(EValorBodyUpper Upper) const
{
	const int32 Index = static_cast<int32>(Upper);
	return UpperSequences.IsValidIndex(Index) ? UpperSequences[Index].Get() : nullptr;
}
