#include "Animation/AnimSequence.h"
#include "Animation/ValorFirstPersonArmsAnimInstance.h"
#include "Animation/ValorSkeletonBones.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/ValorLagCompensationComponent.h"
#include "Components/ValorViewmodelComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Tests/ValorTestWorld.h"
#include "ValorCharacter.h"
#include "Weapons/ValorViewmodelTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

// 가져온 발로란트 스켈레톤에서도 뼈 이름으로 찾는 기능(부위 판정, 봇 조준점, 3인칭 총 부착, 1인칭 팔)이 동작하는지 검증한다.
// 발로란트 에셋은 git에 없으므로 파일이 없는 PC에서는 그 항목을 건너뛴다.
// 실행: 콘솔 "Automation RunTests Valor.Skeleton".

namespace
{
	const TCHAR* const ValorantCharacterRoot = TEXT("/Game/ValorantAsset/Characters/");

	// 가져온 몸 메시는 뼈 좌표가 cm의 100배라 컴포넌트를 0.01배로 쓴다(원본 프로젝트의 캐릭터 BP와 같은 값).
	constexpr float ValorantBodyScale = 0.01f;

	struct FValorantBody
	{
		const TCHAR* MeshPath;
		// 소총 대기 자세. 없으면(피닉스) nullptr.
		const TCHAR* RiflePosePath;
	};

	const FValorantBody ValorantBodies[] =
	{
		{TEXT("Breach/Breach"), TEXT("Breach/Animation/Breach_TP_Breach_S0_Skelmesh_TP_Core_AK_S0_IdlePose")},
		{TEXT("Brimstone/Brimstone"), TEXT("Brimstone/Animation/Brimstone_TP_Sarge_S0_Skelmesh_TP_Core_AK_S0_IdlePose")},
		{TEXT("Chamber/Chamber"), TEXT("Chamber/Animation/Chamber_Anim_TP_Deadeye_S0_Skelmesh_TP_Core_AK_S0_IdlePose")},
		{TEXT("Harber/Harber"), TEXT("Harber/Animation/Harber_TP_Mage_S0_Skelmesh_TP_Core_AK_S0_IdlePose")},
		{TEXT("Omen/Omen"), TEXT("Omen/Animation/Omen_Anim_TP_Wraith_S0_Skelmesh_TP_Core_AK_S0_IdlePose")},
		{TEXT("Phoenix/3P/Phoenix3P"), nullptr},
	};

	// 파일이 없으면 로드 오류 로그(테스트 실패로 집계된다)를 내지 않고 nullptr.
	template <typename AssetType>
	AssetType* LoadIfExists(const FString& PackagePath)
	{
		return FPackageName::DoesPackageExist(PackagePath)
			? LoadObject<AssetType>(nullptr, *FString::Printf(TEXT("%s.%s"), *PackagePath, *FPackageName::GetShortName(PackagePath)))
			: nullptr;
	}

	double AngleBetweenDegrees(const FQuat& A, const FQuat& B)
	{
		return FMath::RadiansToDegrees(A.AngularDistance(B));
	}

	const TCHAR* ZoneName(EValorHitZone Zone)
	{
		return Zone == EValorHitZone::Head ? TEXT("머리") : (Zone == EValorHitZone::Leg ? TEXT("다리") : TEXT("몸"));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorSkeletonValorantBodyTest, "Valor.Skeleton.ValorantBodies", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorSkeletonValorantBodyTest::RunTest(const FString& Parameters)
{
	UClass* CharacterClass = LoadObject<UClass>(nullptr, TEXT("/Game/Valor/Character/BP_ValorCharacterBase.BP_ValorCharacterBase_C"));
	if (!TestNotNull(TEXT("BP_ValorCharacterBase 클래스"), CharacterClass))
	{
		return false;
	}

	int32 CheckedBodyCount = 0;
	for (const FValorantBody& Body : ValorantBodies)
	{
		const FString Name = FPackageName::GetShortName(Body.MeshPath);
		USkeletalMesh* BodyMesh = LoadIfExists<USkeletalMesh>(FString(ValorantCharacterRoot) + Body.MeshPath);
		if (!BodyMesh)
		{
			AddInfo(FString::Printf(TEXT("%s: 메시 파일이 없어 건너뜀"), *Name));
			continue;
		}
		++CheckedBodyCount;

		FValorScopedTestWorld TestWorld(TEXT("ValorSkeletonTestWorld"));
		AValorCharacter* Character = TestWorld.World ? TestWorld.World->SpawnActor<AValorCharacter>(CharacterClass, FVector(0.0f, 0.0f, 200.0f), FRotator::ZeroRotator) : nullptr;
		if (!TestNotNull(*FString::Printf(TEXT("%s: 캐릭터 스폰"), *Name), Character))
		{
			return false;
		}
		TestEqual(*FString::Printf(TEXT("%s: 바꾸기 전(마네킹)에는 손바닥 소켓을 쓴다"), *Name), Character->GetWeaponAttachSocketName(), FName(TEXT("hand_r_socket")));
		TestTrue(*FString::Printf(TEXT("%s: 마네킹은 위치 보정 없음"), *Name), Character->GetThirdPersonWeaponOffset().IsZero());

		// 몸을 발로란트 메시로 바꾼다. 마네킹용 애님 BP는 스켈레톤이 달라 뗀다.
		USkeletalMeshComponent* Mesh = Character->GetMesh();
		Mesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		Mesh->SetSkeletalMesh(BodyMesh);
		Mesh->SetRelativeRotation(FRotator::ZeroRotator);
		Mesh->SetRelativeScale3D(FVector(ValorantBodyScale));
		Mesh->RefreshBoneTransforms();

		// 1) 부위 판정: 물리 에셋 바디마다 어느 부위인지. 골반은 몸, L_Hip(넓적다리)부터 아래는 다리.
		UValorLagCompensationComponent* LagComp = Character->GetLagCompensationComponent();
		LagComp->RebuildHitShapes();
		int32 HeadCount = 0;
		int32 LegCount = 0;
		FString Zones;
		for (const FValorLagCompHitShape& Shape : LagComp->GetHitShapes())
		{
			const FString BoneName = Shape.BoneName.ToString();
			const bool bLegBone = BoneName.Contains(TEXT("_Hip")) || BoneName.Contains(TEXT("_Knee")) || BoneName.Contains(TEXT("_Foot")) || BoneName.Contains(TEXT("_Toe"));
			const EValorHitZone Expected = Shape.BoneName == FName(TEXT("Head")) ? EValorHitZone::Head : (bLegBone ? EValorHitZone::Leg : EValorHitZone::Body);
			TestEqual(*FString::Printf(TEXT("%s: %s 부위"), *Name, *BoneName), Shape.HitZone, Expected);
			HeadCount += Shape.HitZone == EValorHitZone::Head ? 1 : 0;
			LegCount += Shape.HitZone == EValorHitZone::Leg ? 1 : 0;
			Zones += FString::Printf(TEXT("%s=%s(r%.1f h%.1f) "), *BoneName, ZoneName(Shape.HitZone), Shape.Radius, Shape.HalfLength);
		}
		AddInfo(FString::Printf(TEXT("%s: %s"), *Name, *Zones));
		TestTrue(*FString::Printf(TEXT("%s: 머리 판정 있음"), *Name), HeadCount > 0);
		TestTrue(*FString::Printf(TEXT("%s: 양다리 판정 있음(4개 이상)"), *Name), LegCount >= 4);

		// 뼈 위치를 정면에서 수평으로 쏘면 그 부위가 나와야 한다. 뼈 스케일(100)과 컴포넌트 스케일(0.01)이 상쇄돼야 통과한다.
		auto ShootAt = [LagComp](const FVector& Target)
		{
			FValorLagCompHitResult HitResult;
			return LagComp->ConfirmHitAtCurrentPose(Target + FVector(300.0f, 0.0f, 0.0f), -FVector::ForwardVector, 1000.0f, HitResult) ? HitResult.HitZone : EValorHitZone::None;
		};
		const FVector Hip = Mesh->GetBoneLocation(TEXT("L_Hip"));
		const FVector Knee = Mesh->GetBoneLocation(TEXT("L_Knee"));
		const FVector Foot = Mesh->GetBoneLocation(TEXT("L_Foot"));
		TestEqual(*FString::Printf(TEXT("%s: 머리를 쏘면 머리"), *Name), ShootAt(Mesh->GetBoneLocation(TEXT("Head"))), EValorHitZone::Head);
		TestEqual(*FString::Printf(TEXT("%s: 가슴을 쏘면 몸"), *Name), ShootAt(Mesh->GetBoneLocation(TEXT("Spine3"))), EValorHitZone::Body);
		TestEqual(*FString::Printf(TEXT("%s: 정강이를 쏘면 다리"), *Name), ShootAt((Knee + Foot) * 0.5), EValorHitZone::Leg);

		// 넓적다리: 가져온 물리 에셋은 골반 도형이 넓적다리를 덮어 몸 피해가 들어갔다. 공용 캡슐 표로 바꾼 뒤에는 대부분 다리여야 한다.
		constexpr int32 ThighSampleCount = 20;
		int32 ThighLegHits = 0;
		for (int32 Sample = 0; Sample < ThighSampleCount; ++Sample)
		{
			ThighLegHits += ShootAt(FMath::Lerp(Hip, Knee, (Sample + 0.5) / ThighSampleCount)) == EValorHitZone::Leg ? 1 : 0;
		}
		TestTrue(*FString::Printf(TEXT("%s: 넓적다리 앞을 쏘면 %d%%가 다리"), *Name, ThighLegHits * 100 / ThighSampleCount), ThighLegHits * 10 >= ThighSampleCount * 7);
		TestEqual(*FString::Printf(TEXT("%s: 판정 도형은 공용 캡슐 표"), *Name), LagComp->GetHitShapes().Num(), ValorSkeleton::GetAgentHitCapsules().Num());

		// 2) 봇·핑이 쓰는 머리·가슴 위치.
		FVector Head = FVector::ZeroVector;
		FVector Chest = FVector::ZeroVector;
		TestTrue(*FString::Printf(TEXT("%s: 머리 뼈 찾음"), *Name), ValorSkeleton::GetHeadLocation(Mesh, Head));
		TestTrue(*FString::Printf(TEXT("%s: 가슴 뼈 찾음"), *Name), ValorSkeleton::GetChestLocation(Mesh, Chest));
		const float FootZ = Mesh->GetComponentLocation().Z;
		TestTrue(*FString::Printf(TEXT("%s: 머리 높이 %.1fcm, 가슴 높이 %.1fcm가 사람 크기"), *Name, Head.Z - FootZ, Chest.Z - FootZ),
			Head.Z - FootZ > 150.0f && Head.Z - FootZ < 210.0f && Chest.Z > FootZ + 100.0f && Chest.Z < Head.Z - 20.0f);

		// 3) 3인칭 총: 소총 대기 자세에서 총 손잡이가 원작 무기 뼈(R_WeaponPoint)와 겹쳐야 한다.
		TestEqual(*FString::Printf(TEXT("%s: 손목 뼈에 붙인다"), *Name), Character->GetWeaponAttachSocketName(), ValorSkeleton::ValorantRightHandBone);
		UAnimSequence* RiflePose = Body.RiflePosePath ? LoadIfExists<UAnimSequence>(FString(ValorantCharacterRoot) + Body.RiflePosePath) : nullptr;
		if (!RiflePose)
		{
			AddInfo(FString::Printf(TEXT("%s: 소총 대기 자세가 없어 총 위치는 건너뜀"), *Name));
			continue;
		}
		Mesh->SetAnimation(RiflePose);
		Mesh->SetPosition(0.0f, false);
		Mesh->TickAnimation(0.0f, false);
		Mesh->RefreshBoneTransforms();

		AActor* HeldItem = TestWorld.World->SpawnActor<AActor>();
		USceneComponent* ItemRoot = NewObject<USceneComponent>(HeldItem);
		HeldItem->SetRootComponent(ItemRoot);
		ItemRoot->RegisterComponent();
		TestFalse(*FString::Printf(TEXT("%s: 3인칭으로 붙음"), *Name), ValorViewmodel::AttachHeldItemToOwnerView(*HeldItem, Character));

		const FTransform WeaponBone = Mesh->GetSocketTransform(ValorSkeleton::ValorantRightWeaponBone);
		const double GripErrorCm = FVector::Dist(ItemRoot->GetComponentLocation(), WeaponBone.GetLocation());
		const double GripErrorDegrees = AngleBetweenDegrees(ItemRoot->GetComponentQuat(), WeaponBone.GetRotation());
		TestTrue(*FString::Printf(TEXT("%s: 총 손잡이 위치 오차 %.2fcm"), *Name, GripErrorCm), GripErrorCm < 0.5);
		TestTrue(*FString::Printf(TEXT("%s: 총 회전 오차 %.2f도"), *Name, GripErrorDegrees), GripErrorDegrees < 1.0);
		TestTrue(*FString::Printf(TEXT("%s: 총 크기 1배"), *Name), ItemRoot->GetComponentScale().Equals(FVector::OneVector, 0.01));
		TestTrue(*FString::Printf(TEXT("%s: 총구가 캐릭터 정면"), *Name), ItemRoot->GetUpVector().Equals(FVector::ForwardVector, 0.1));
	}

	if (CheckedBodyCount == 0)
	{
		AddWarning(TEXT("발로란트 몸 메시가 없어 검사하지 않았습니다."));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorSkeletonFirstPersonArmsTest, "Valor.Skeleton.FirstPersonArms", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorSkeletonFirstPersonArmsTest::RunTest(const FString& Parameters)
{
	const FValorViewmodelConfig Config;
	int32 CheckedRigCount = 0;
	for (const FValorFirstPersonArmsRig& Rig : GetDefault<UValorViewmodelComponent>()->GetArmsRigs())
	{
		const FString Name = Rig.Mesh.GetAssetName();
		USkeletalMesh* ArmsMesh = LoadIfExists<USkeletalMesh>(Rig.Mesh.GetLongPackageName());
		if (!ArmsMesh)
		{
			AddInfo(FString::Printf(TEXT("%s: 메시 파일이 없어 건너뜀"), *Name));
			continue;
		}
		++CheckedRigCount;

		const FReferenceSkeleton& RefSkeleton = ArmsMesh->GetRefSkeleton();
		const ValorSkeleton::FArmBoneIndices RightArm = ValorSkeleton::FindArmBones(RefSkeleton, true);
		const ValorSkeleton::FArmBoneIndices LeftArm = ValorSkeleton::FindArmBones(RefSkeleton, false);
		TestTrue(*FString::Printf(TEXT("%s: 오른팔 뼈 셋"), *Name), RightArm.IsValid());
		TestTrue(*FString::Printf(TEXT("%s: 왼팔 뼈 셋"), *Name), LeftArm.IsValid());

		UAnimSequence* RiflePose = LoadIfExists<UAnimSequence>(Rig.RiflePose.GetLongPackageName());
		UAnimSequence* IdlePose = LoadIfExists<UAnimSequence>(Rig.IdlePose.GetLongPackageName());
		TestNotNull(*FString::Printf(TEXT("%s: 소총 자세"), *Name), RiflePose);
		TestNotNull(*FString::Printf(TEXT("%s: 칼 자세"), *Name), IdlePose);
		if (!RightArm.IsValid() || !LeftArm.IsValid() || !RiflePose || !IdlePose)
		{
			continue;
		}

		// 카메라를 월드 원점(정면 +X)에 두고 힙 자세의 밴달을 쥐게 한다. 뷰모델 축소 배율은 빼고 실제 크기로 잰다.
		FValorScopedTestWorld TestWorld(TEXT("ValorArmsTestWorld"));
		AActor* Holder = TestWorld.World ? TestWorld.World->SpawnActor<AActor>() : nullptr;
		if (!TestNotNull(TEXT("테스트 액터"), Holder))
		{
			return false;
		}
		USkeletalMeshComponent* Arms = NewObject<USkeletalMeshComponent>(Holder);
		Holder->SetRootComponent(Arms);
		Arms->SetSkeletalMesh(ArmsMesh);
		Arms->SetAnimInstanceClass(UValorFirstPersonArmsAnimInstance::StaticClass());
		Arms->RegisterComponent();
		Arms->SetWorldLocation(Rig.RifleOffset);
		Arms->SetWorldScale3D(FVector(Rig.Scale));

		UValorFirstPersonArmsAnimInstance* ArmsInstance = Cast<UValorFirstPersonArmsAnimInstance>(Arms->GetAnimInstance());
		if (!TestNotNull(*FString::Printf(TEXT("%s: 애님 인스턴스"), *Name), ArmsInstance))
		{
			continue;
		}
		ArmsInstance->SetPoses(RiflePose, IdlePose, nullptr);

		const FTransform Grip(FQuat(Config.HipRotation) * ValorViewmodel::GripToViewRotation(), Config.HipLocation);
		const FVector VandalLeftHandTarget(0.0f, -5.34f, 46.61f);
		FValorArmsHandTargets Targets;
		Targets.GripPointWorld = FTransform(ValorViewmodel::RigToArmsGripPointRotation()) * Grip;
		Targets.LeftHandWorld = Grip.TransformPosition(VandalLeftHandTarget + Rig.LeftHandOffset);
		Targets.bRightHand = true;
		Targets.bLeftHand = true;
		ArmsInstance->SetHandTargets(Targets);
		Arms->TickAnimation(0.0f, false);
		Arms->RefreshBoneTransforms();

		// 오른손: 손에 든 무기 기준점(발로란트는 R_WeaponPoint, 템플릿은 GripPoint)이 총 손잡이와 겹친다. 왼손목은 목표에 온다.
		const bool bValorantRig = RefSkeleton.FindBoneIndex(ValorSkeleton::ValorantRightWeaponBone) != INDEX_NONE;
		const FTransform HeldPoint = Arms->GetSocketTransform(bValorantRig ? ValorSkeleton::ValorantRightWeaponBone : FName(TEXT("GripPoint")));
		const FQuat ExpectedRotation = bValorantRig ? Grip.GetRotation() : Targets.GripPointWorld.GetRotation();
		const double GripErrorCm = FVector::Dist(HeldPoint.GetLocation(), Grip.GetLocation());
		const double GripErrorDegrees = AngleBetweenDegrees(HeldPoint.GetRotation(), ExpectedRotation);
		const double LeftErrorCm = FVector::Dist(Arms->GetBoneLocation(RefSkeleton.GetBoneName(LeftArm.Hand)), Targets.LeftHandWorld);
		TestTrue(*FString::Printf(TEXT("%s: 오른손-손잡이 거리 %.2fcm"), *Name, GripErrorCm), GripErrorCm < 0.5);
		TestTrue(*FString::Printf(TEXT("%s: 오른손-손잡이 각도 %.2f도"), *Name, GripErrorDegrees), GripErrorDegrees < 1.0);
		TestTrue(*FString::Printf(TEXT("%s: 왼손목-목표 거리 %.2fcm"), *Name, LeftErrorCm), LeftErrorCm < 0.5);

		auto DescribeArm = [Arms, &RefSkeleton](const ValorSkeleton::FArmBoneIndices& Arm)
		{
			return FString::Printf(TEXT("어깨 %s 팔꿈치 %s 손 %s"), *Arms->GetBoneLocation(RefSkeleton.GetBoneName(Arm.Upper)).ToCompactString(),
				*Arms->GetBoneLocation(RefSkeleton.GetBoneName(Arm.Lower)).ToCompactString(), *Arms->GetBoneLocation(RefSkeleton.GetBoneName(Arm.Hand)).ToCompactString());
		};
		AddInfo(FString::Printf(TEXT("%s 오른팔(카메라 기준 cm): %s"), *Name, *DescribeArm(RightArm)));
		AddInfo(FString::Printf(TEXT("%s 왼팔(카메라 기준 cm): %s"), *Name, *DescribeArm(LeftArm)));

		// 카메라 뼈가 있는 리그는 자세마다 카메라 높이가 달라도 같은 자리에 온다(소총·칼 두 자세 모두).
		if (RefSkeleton.FindBoneIndex(ValorSkeleton::ValorantCameraBone) != INDEX_NONE)
		{
			const FVector RifleCamera = Arms->GetSocketLocation(ValorSkeleton::ValorantCameraBone);
			Targets.bUseRiflePose = false;
			Targets.bLeftHand = false;
			ArmsInstance->SetHandTargets(Targets);
			Arms->TickAnimation(0.0f, false);
			Arms->RefreshBoneTransforms();
			const FVector KnifeCamera = Arms->GetSocketLocation(ValorSkeleton::ValorantCameraBone);
			TestTrue(*FString::Printf(TEXT("%s: 소총 자세와 칼 자세의 카메라 위치가 같다(%s / %s)"), *Name, *RifleCamera.ToCompactString(), *KnifeCamera.ToCompactString()),
				RifleCamera.Equals(KnifeCamera, 0.1));
		}
	}

	if (CheckedRigCount == 0)
	{
		AddWarning(TEXT("1인칭 팔 메시가 하나도 없어 검사하지 않았습니다."));
	}
	return true;
}

#endif
