#include "Animation/ValorFirstPersonArmsAnimInstance.h"

#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "BonePose.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "TwoBoneIK.h"
#include "Weapons/ValorViewmodelTypes.h"

namespace
{
	// First Person 템플릿 팔(SK_Mannequin_Arms)의 총 손잡이 소켓.
	const FName GripPointSocketName(TEXT("GripPoint"));

	// 손이 목표에 조금 못 미치면 팔을 이 비율까지 늘려 붙인다(총에서 손이 떨어져 보이는 것보다 덜 눈에 띈다).
	constexpr double MaxArmStretch = 1.15;

	// 팔꿈치 방향 힌트를 기본 자세의 팔꿈치에서 굽은 쪽으로 위팔 길이의 이 배수만큼 더 밀어, 손이 크게 움직여도 팔꿈치가 뒤집히지 않게 한다.
	// 왜 cm가 아니라 비율인가: 발로란트 리그는 뼈 좌표가 cm의 100배라(컴포넌트를 0.01배로 줄여 쓴다) cm로 적으면 힌트가 거의 움직이지 않는다.
	constexpr double ElbowHintPushRatio = 1.0;
}

FValorFirstPersonArmsProxy::FValorFirstPersonArmsProxy(UAnimInstance* InAnimInstance)
	: FAnimInstanceProxy(InAnimInstance)
{
}

void FValorFirstPersonArmsProxy::Initialize(UAnimInstance* InAnimInstance)
{
	FAnimInstanceProxy::Initialize(InAnimInstance);

	const USkeletalMeshComponent* MeshComponent = InAnimInstance ? InAnimInstance->GetSkelMeshComponent() : nullptr;
	CacheBoneIndices(MeshComponent ? MeshComponent->GetSkeletalMeshAsset() : nullptr);
}

void FValorFirstPersonArmsProxy::CacheBoneIndices(const USkeletalMesh* SkeletalMesh)
{
	RightArm = ValorSkeleton::FArmBoneIndices();
	LeftArm = ValorSkeleton::FArmBoneIndices();
	GripSocketBone = INDEX_NONE;
	CameraBone = INDEX_NONE;
	if (!SkeletalMesh)
	{
		return;
	}

	const FReferenceSkeleton& RefSkeleton = SkeletalMesh->GetRefSkeleton();
	RightArm = ValorSkeleton::FindArmBones(RefSkeleton, true);
	LeftArm = ValorSkeleton::FindArmBones(RefSkeleton, false);

	if (const USkeletalMeshSocket* GripSocket = SkeletalMesh->FindSocket(GripPointSocketName))
	{
		GripSocketBone = RefSkeleton.FindBoneIndex(GripSocket->BoneName);
		GripSocketLocal = FTransform(GripSocket->RelativeRotation, GripSocket->RelativeLocation, GripSocket->RelativeScale);
	}
	else
	{
		// 발로란트 팔: 무기 뼈가 곧 총 손잡이이고 축도 총 리그와 같다. 손 목표가 GripPoint 축 규칙으로 들어오므로 같은 회전만 얹어 맞춘다.
		GripSocketBone = RefSkeleton.FindBoneIndex(ValorSkeleton::ValorantRightWeaponBone);
		GripSocketLocal = FTransform(ValorViewmodel::RigToArmsGripPointRotation());
	}

	CameraBone = RefSkeleton.FindBoneIndex(ValorSkeleton::ValorantCameraBone);
	if (CameraBone != INDEX_NONE)
	{
		ReferenceCameraCS = FAnimationRuntime::GetComponentSpaceTransformRefPose(RefSkeleton, CameraBone).GetLocation();
	}
}

void FValorFirstPersonArmsProxy::PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);

	// 게임 스레드: 목표를 복사하고 팔 컴포넌트 공간으로 바꿔 둔다(워커 스레드의 Evaluate는 게임 오브젝트를 읽지 않는다).
	if (const UValorFirstPersonArmsAnimInstance* ArmsInstance = Cast<UValorFirstPersonArmsAnimInstance>(InAnimInstance))
	{
		RiflePose = ArmsInstance->RiflePose;
		IdlePose = ArmsInstance->IdlePose;
		AbilityPose = ArmsInstance->AbilityPose;
		Targets = ArmsInstance->HandTargets;
	}

	const FTransform& ArmsComponentTransform = GetComponentTransform();
	GripPointCS = Targets.GripPointWorld.GetRelativeTransform(ArmsComponentTransform);
	GripPointCS.SetScale3D(FVector::OneVector);
	LeftHandCS = ArmsComponentTransform.InverseTransformPosition(Targets.LeftHandWorld);
}

void FValorFirstPersonArmsProxy::Update(float DeltaSeconds)
{
	PoseTime += DeltaSeconds;
}

bool FValorFirstPersonArmsProxy::Evaluate(FPoseContext& Output)
{
	// 1) 기본 자세: 대기 시퀀스를 반복 재생한다(숨쉬기 흔들림은 IK로 손이 총에 고정되므로 어깨·팔꿈치에만 남는다).
	const UAnimSequence* BasePose = Targets.bUseAbilityPose && AbilityPose ? AbilityPose : (Targets.bUseRiflePose ? RiflePose : IdlePose);
	if (BasePose && BasePose->GetPlayLength() > UE_KINDA_SMALL_NUMBER)
	{
		FAnimationPoseData PoseData(Output);
		const double SampleTime = FMath::Fmod(static_cast<double>(PoseTime), static_cast<double>(BasePose->GetPlayLength()));
		BasePose->GetAnimationPose(PoseData, FAnimExtractContext(SampleTime, false));
	}
	else
	{
		Output.ResetToRefPose();
	}

	const FBoneContainer& BoneContainer = Output.Pose.GetBoneContainer();
	auto ToCompact = [&BoneContainer](int32 MeshIndex)
	{
		return MeshIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : BoneContainer.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
	};

	FCSPose<FCompactPose> CSPose;
	CSPose.InitPose(Output.Pose);

	// 발로란트 시퀀스는 자세마다 카메라 높이가 다르다(소총 167cm, 칼 149cm). 카메라 뼈가 늘 참조 자세의 자리에 오도록 자세 전체를 옮긴다.
	// 그래야 컴포넌트를 한 번만 배치해도 어느 자세든 팔이 화면의 같은 곳에 온다. 최상위 뼈의 부모는 컴포넌트라 이동량을 그대로 더하면 된다.
	const FCompactPoseBoneIndex Camera = ToCompact(CameraBone);
	if (Camera.IsValid())
	{
		Output.Pose[FCompactPoseBoneIndex(0)].AddToTranslation(ReferenceCameraCS - CSPose.GetComponentSpaceTransform(Camera).GetLocation());
		CSPose.InitPose(Output.Pose);
	}

	const FCompactPoseBoneIndex GripBone = ToCompact(GripSocketBone);
	const FCompactPoseBoneIndex RightHand = ToCompact(RightArm.Hand);
	const FCompactPoseBoneIndex LeftHand = ToCompact(LeftArm.Hand);
	if ((!Targets.bRightHand && !Targets.bLeftHand) || !GripBone.IsValid() || !RightHand.IsValid() || !LeftHand.IsValid())
	{
		return true;
	}

	// 2) 기본 자세에서 두 손이 GripPoint(템플릿 총 손잡이)에 대해 어디 있는지 먼저 잰다(팔을 고치기 전 값이어야 한다).
	const FTransform BaseGripCS = GripSocketLocal * CSPose.GetComponentSpaceTransform(GripBone);
	const FTransform RightHandInGrip = CSPose.GetComponentSpaceTransform(RightHand).GetRelativeTransform(BaseGripCS);
	const FTransform LeftHandInGrip = CSPose.GetComponentSpaceTransform(LeftHand).GetRelativeTransform(BaseGripCS);

	// 3) 같은 관계를 지금 총의 손잡이에 적용해 손 목표를 만들고, 투본 IK로 팔을 맞춘다.
	if (Targets.bRightHand)
	{
		SolveArm(CSPose, RightArm, RightHandInGrip * GripPointCS);
	}

	if (Targets.bLeftHand)
	{
		FTransform LeftTarget = LeftHandInGrip * GripPointCS;
		LeftTarget.SetLocation(LeftHandCS);
		SolveArm(CSPose, LeftArm, LeftTarget);
	}

	// 팔 일부만 컴포넌트 공간으로 바꿨으므로 안전 변환(부모가 로컬 공간이어도 올바르게 계산)을 쓴다.
	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPosesSafe(CSPose, Output.Pose);
	return true;
}

void FValorFirstPersonArmsProxy::SolveArm(FCSPose<FCompactPose>& CSPose, const ValorSkeleton::FArmBoneIndices& Arm, const FTransform& HandTargetCS)
{
	const FBoneContainer& BoneContainer = CSPose.GetPose().GetBoneContainer();
	const FCompactPoseBoneIndex Upper = Arm.Upper == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : BoneContainer.MakeCompactPoseIndex(FMeshPoseBoneIndex(Arm.Upper));
	const FCompactPoseBoneIndex Lower = Arm.Lower == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : BoneContainer.MakeCompactPoseIndex(FMeshPoseBoneIndex(Arm.Lower));
	const FCompactPoseBoneIndex Hand = Arm.Hand == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : BoneContainer.MakeCompactPoseIndex(FMeshPoseBoneIndex(Arm.Hand));
	if (!Upper.IsValid() || !Lower.IsValid() || !Hand.IsValid())
	{
		return;
	}

	FTransform UpperCS = CSPose.GetComponentSpaceTransform(Upper);
	FTransform LowerCS = CSPose.GetComponentSpaceTransform(Lower);
	FTransform HandCS = CSPose.GetComponentSpaceTransform(Hand);

	// 팔꿈치 힌트: 기본 자세의 팔꿈치를 어깨-손 중간점에서 멀어지는 쪽으로 더 민다(굽는 방향 유지).
	const FVector Elbow = LowerCS.GetLocation();
	const FVector BendDirection = (Elbow - ((UpperCS.GetLocation() + HandCS.GetLocation()) * 0.5)).GetSafeNormal();
	const FVector ElbowHint = Elbow + (BendDirection * (FVector::Dist(UpperCS.GetLocation(), Elbow) * ElbowHintPushRatio));

	AnimationCore::SolveTwoBoneIK(UpperCS, LowerCS, HandCS, ElbowHint, HandTargetCS.GetLocation(), true, 1.0, MaxArmStretch);
	HandCS.SetRotation(HandTargetCS.GetRotation());

	// 부모 → 자식 순서(뼈 번호 오름차순)여야 한다. 자식(손가락, 비틀림 뼈)은 새 손·팔을 따라간다.
	const FBoneTransform ArmTransforms[] = {FBoneTransform(Upper, UpperCS), FBoneTransform(Lower, LowerCS), FBoneTransform(Hand, HandCS)};
	CSPose.SafeSetCSBoneTransforms(ArmTransforms);
}

void UValorFirstPersonArmsAnimInstance::SetPoses(UAnimSequence* InRiflePose, UAnimSequence* InIdlePose, UAnimSequence* InAbilityPose)
{
	RiflePose = InRiflePose;
	IdlePose = InIdlePose;
	AbilityPose = InAbilityPose;
}

FAnimInstanceProxy* UValorFirstPersonArmsAnimInstance::CreateAnimInstanceProxy()
{
	return new FValorFirstPersonArmsProxy(this);
}
