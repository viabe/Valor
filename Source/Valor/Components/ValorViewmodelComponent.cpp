#include "Components/ValorViewmodelComponent.h"

#include "AbilitySystem/Abilities/ValorAgentAbility.h"
#include "Animation/AnimSequence.h"
#include "Animation/ValorFirstPersonArmsAnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/ValorAbilityCastComponent.h"
#include "Components/ValorCharacterMovementComponent.h"
#include "Components/ValorCombatComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/PackageName.h"
#include "ValorCharacter.h"
#include "Weapons/ValorMeleeWeapon.h"
#include "Weapons/ValorViewmodelTypes.h"
#include "Weapons/ValorWeaponBase.h"

namespace
{
	// 총 손잡이 프레임의 왼손 목표 소켓(가져온 총 14종 모두 있음).
	const FName LeftHandTargetSocketName(TEXT("Left_Hand_Target"));

	bool DoesSoftAssetExist(const FSoftObjectPath& Path)
	{
		return !Path.IsNull() && FPackageName::DoesPackageExist(Path.GetLongPackageName());
	}

	template <typename AssetType>
	TSoftObjectPtr<AssetType> MakeSoftAsset(const TCHAR* PackagePath)
	{
		return TSoftObjectPtr<AssetType>(FSoftObjectPath(FString::Printf(TEXT("%s.%s"), PackagePath, *FPackageName::GetShortName(PackagePath))));
	}

	// 발로란트 팔(피닉스 1인칭). 소총 자세에서 잰 값(2026-12-29)이다. 뼈 좌표가 cm의 100배라 0.01배로 줄인다.
	FValorFirstPersonArmsRig MakeValorantArmsRig()
	{
		FValorFirstPersonArmsRig Rig;
		Rig.Mesh = MakeSoftAsset<USkeletalMesh>(TEXT("/Game/ValorantAsset/Characters/Phoenix/1P/FP_Phoenix_Skelmesh"));
		Rig.RiflePose = MakeSoftAsset<UAnimSequence>(TEXT("/Game/ValorantAsset/Characters/Phoenix/1P/Animation/FP_Core_AK_S0_IdlePose"));
		Rig.IdlePose = MakeSoftAsset<UAnimSequence>(TEXT("/Game/ValorantAsset/Characters/Phoenix/1P/Animation/FP_Core_Melee_Knife_IdlePose"));
		Rig.AbilityPose = MakeSoftAsset<UAnimSequence>(TEXT("/Game/ValorantAsset/Characters/Phoenix/1P/Animation/FP_Core_Ability_IdlePose"));
		Rig.Scale = 0.01f;

		// 카메라 뼈(메시 원점 위 167.38cm)를 화면 카메라에 겹친다. 칼 자세는 여기서 끝이다(더 앞으로 옮기면 소매가 잘린 면이 화면에 들어온다).
		const FVector CameraAligned(0.0f, 0.0f, -167.38f);
		Rig.KnifeOffset = CameraAligned;

		// 총: 원작 자세의 손잡이(26.9, 13.8, -19.2)와 우리 힙 위치(45, 27, -22)의 차이만큼 옮겨, 힙 자세에서 팔이 원작과 거의 같게 한다.
		// 아래로는 7cm 더 내려 왼쪽 소매 끝이 화면 밖에 있게 한다(팔 길이 안이라 왼손은 그대로 닿는다).
		Rig.RifleOffset = CameraAligned + FVector(18.0f, 13.0f, -10.0f);

		// 우리 칼 자세(칼날 축 둘레 각도)와 원작 칼 자세의 차이. 돌리지 않으면 손목이 119도 비틀린다.
		Rig.KnifeHandRollDegrees = -119.0f;

		// 원작 밴달 자세의 왼손목(3.05, -0.32, 33.83) - 밴달 Left_Hand_Target(0, -5.34, 46.61).
		Rig.LeftHandOffset = FVector(3.05f, 5.0f, -12.8f);
		return Rig;
	}

	// First Person 템플릿 팔. 총 메시가 실물의 약 1.45배라 팔도 같은 비율로 키운다(손 크기가 총에 맞고 왼손이 총열 앞까지 닿는다).
	FValorFirstPersonArmsRig MakeTemplateArmsRig()
	{
		FValorFirstPersonArmsRig Rig;
		Rig.Mesh = MakeSoftAsset<USkeletalMesh>(TEXT("/Game/FirstPersonArms/Character/Mesh/SK_Mannequin_Arms"));
		Rig.RiflePose = MakeSoftAsset<UAnimSequence>(TEXT("/Game/FirstPersonArms/Animations/FP_Rifle_Idle"));
		Rig.IdlePose = MakeSoftAsset<UAnimSequence>(TEXT("/Game/FirstPersonArms/Animations/FP_Idle"));
		Rig.Scale = 1.45f;

		// 템플릿 배치(BP_FirstPersonCharacter: 카메라 기준 -30, 0, -151.33)를 팔 크기만큼 키우고, 어깨를 화면 밖에서 앞으로 당겨 총에 닿게 한다.
		// 어깨는 카메라 가까이 화면 가장자리 밖에 있으므로 앞으로 당겨도 보이지 않는다(보이는 것은 팔뚝과 손).
		Rig.RifleOffset = (FVector(-30.0f, 0.0f, -151.33f) * Rig.Scale) + FVector(35.0f, 0.0f, -6.0f);
		Rig.KnifeOffset = Rig.RifleOffset;

		// 템플릿 소총 자세에서 왼손목은 총 중심선보다 약 6.9cm 왼쪽(1.45배 → 약 10cm)이다. Left_Hand_Target은 총열 높이에 가까워
		// 그대로면 손이 총 위를 덮어 쥐므로, 6cm 내려 총 아래를 받쳐 쥐게 한다(발로란트 자세).
		Rig.LeftHandOffset = FVector(10.0f, 6.0f, 0.0f);
		return Rig;
	}
}

UValorViewmodelComponent::UValorViewmodelComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// 원격 캐릭터·서버에서는 쓰지 않으므로 기본은 꺼 두고, 로컬 플레이어일 때만 SetFirstPersonActive로 켠다.
	PrimaryComponentTick.bStartWithTickEnabled = false;

	ArmsRigs = {MakeValorantArmsRig(), MakeTemplateArmsRig()};
}

void UValorViewmodelComponent::SetFirstPersonActive(bool bActive)
{
	bFirstPersonActive = bActive;
	SetComponentTickEnabled(bActive);
	SetRelativeScale3D(FVector(ViewmodelScale));
	ResetMotionState();

	if (!bActive)
	{
		SetRelativeLocationAndRotation(FVector::ZeroVector, FQuat::Identity);
	}
	else
	{
		EnsureArmsComponent();
	}

	UpdateArms(nullptr, nullptr);
}

void UValorViewmodelComponent::EnsureArmsComponent()
{
	if (ArmsComponent || bArmsLoadAttempted)
	{
		return;
	}

	bArmsLoadAttempted = true;
	USceneComponent* CameraComponent = GetAttachParent();
	ActiveArmsRigIndex = ArmsRigs.IndexOfByPredicate([](const FValorFirstPersonArmsRig& Candidate) { return DoesSoftAssetExist(Candidate.Mesh.ToSoftObjectPath()); });
	const FValorFirstPersonArmsRig* Rig = ArmsRigs.IsValidIndex(ActiveArmsRigIndex) ? &ArmsRigs[ActiveArmsRigIndex] : nullptr;
	if (!CameraComponent || !Rig)
	{
		return;
	}

	USkeletalMesh* LoadedArmsMesh = Rig->Mesh.LoadSynchronous();
	if (!LoadedArmsMesh)
	{
		return;
	}

	// 로컬 플레이어 머신에서만 만든다. 다른 플레이어 캐릭터에는 팔 컴포넌트 자체가 없어 비용이 없다.
	ArmsComponent = NewObject<USkeletalMeshComponent>(GetOwner(), TEXT("FirstPersonArms"));
	ArmsComponent->SetupAttachment(CameraComponent);
	ArmsComponent->SetSkeletalMesh(LoadedArmsMesh);
	ArmsComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ArmsComponent->SetCastShadow(false);
	ArmsComponent->SetAnimInstanceClass(UValorFirstPersonArmsAnimInstance::StaticClass());

	// 실제 크기로 정한 배치에 총과 같은 뷰모델 축소 배율을 적용한다(화면상 크기는 그대로).
	ArmsComponent->SetRelativeLocation(Rig->RifleOffset * ViewmodelScale);
	ArmsComponent->SetRelativeScale3D(FVector(Rig->Scale * ViewmodelScale));

	// 손 목표는 이 피벗의 이번 프레임 자세로 계산하므로, 팔 애니메이션은 피벗을 갱신한 뒤에 돈다.
	ArmsComponent->AddTickPrerequisiteComponent(this);
	ArmsComponent->RegisterComponent();

	if (UValorFirstPersonArmsAnimInstance* ArmsInstance = Cast<UValorFirstPersonArmsAnimInstance>(ArmsComponent->GetAnimInstance()))
	{
		UAnimSequence* RiflePose = DoesSoftAssetExist(Rig->RiflePose.ToSoftObjectPath()) ? Rig->RiflePose.LoadSynchronous() : nullptr;
		UAnimSequence* IdlePose = DoesSoftAssetExist(Rig->IdlePose.ToSoftObjectPath()) ? Rig->IdlePose.LoadSynchronous() : nullptr;
		UAnimSequence* AbilityPose = DoesSoftAssetExist(Rig->AbilityPose.ToSoftObjectPath()) ? Rig->AbilityPose.LoadSynchronous() : nullptr;
		ArmsInstance->SetPoses(RiflePose, IdlePose, AbilityPose);
	}
}

void UValorViewmodelComponent::UpdateArms(const FActiveViewmodelItem* ActiveItem, const UValorCombatComponent* CombatComponent)
{
	if (!ArmsComponent)
	{
		return;
	}

	// 조준경 화면(총도 숨김)이거나 든 것이 없으면 팔도 숨긴다.
	const bool bShowArms = bFirstPersonActive && ActiveItem && CombatComponent && !CombatComponent->IsScopeOverlayActive();
	if (ArmsComponent->IsVisible() != bShowArms)
	{
		ArmsComponent->SetVisibility(bShowArms);
	}

	UValorFirstPersonArmsAnimInstance* ArmsInstance = Cast<UValorFirstPersonArmsAnimInstance>(ArmsComponent->GetAnimInstance());
	if (!bShowArms || !ArmsInstance || !ArmsRigs.IsValidIndex(ActiveArmsRigIndex))
	{
		return;
	}

	// 피벗 = 총 손잡이 프레임(총 액터 루트가 피벗 원점에 그대로 붙어 있다).
	const FValorFirstPersonArmsRig& Rig = ArmsRigs[ActiveArmsRigIndex];
	const FTransform GripWorld = GetComponentTransform();
	FValorArmsHandTargets Targets;
	Targets.GripPointWorld = FTransform(ValorViewmodel::RigToArmsGripPointRotation()) * GripWorld;
	Targets.bRightHand = true;

	const AValorWeaponBase* Weapon = Cast<AValorWeaponBase>(ActiveItem->Item);
	const USkeletalMeshComponent* WeaponMesh = Weapon ? Weapon->GetWeaponMesh() : nullptr;
	if (WeaponMesh && WeaponMesh->DoesSocketExist(LeftHandTargetSocketName))
	{
		// 총열 아래 손잡이(Left_Hand_Target)를 왼손으로 잡는다. 보정은 총 리그 공간이므로 피벗 회전·배율을 그대로 받는다.
		Targets.LeftHandWorld = WeaponMesh->GetSocketLocation(LeftHandTargetSocketName) + GripWorld.TransformVector(Rig.LeftHandOffset);
		Targets.bLeftHand = true;
		Targets.bUseRiflePose = true;
	}
	else
	{
		// 칼: 오른손만 쥐고 왼팔은 맨손 대기 자세 그대로.
		Targets.bUseRiflePose = false;
		const FQuat HandRoll(FVector::UpVector, FMath::DegreesToRadians(Rig.KnifeHandRollDegrees));
		Targets.GripPointWorld = FTransform(ValorViewmodel::RigToArmsGripPointRotation()) * FTransform(HandRoll) * GripWorld;
	}

	// 팔 자세에 맞는 어깨 위치. 바뀔 때만 실제로 옮겨진다(같은 값이면 엔진이 갱신을 건너뛴다).
	ArmsComponent->SetRelativeLocation((Targets.bUseRiflePose ? Rig.RifleOffset : Rig.KnifeOffset) * ViewmodelScale);

	ArmsInstance->SetHandTargets(Targets);
}

void UValorViewmodelComponent::UpdateAbilityArms(const UValorAbilityCastComponent& CastComponent)
{
	UValorFirstPersonArmsAnimInstance* ArmsInstance = ArmsComponent ? Cast<UValorFirstPersonArmsAnimInstance>(ArmsComponent->GetAnimInstance()) : nullptr;
	const UValorAgentAbility* Ability = CastComponent.GetActiveAbility();
	if (!ArmsInstance || !Ability || !ArmsRigs.IsValidIndex(ActiveArmsRigIndex))
	{
		return;
	}
	if (!ArmsComponent->IsVisible())
	{
		ArmsComponent->SetVisibility(true);
	}

	const FValorAbilityHandState& State = CastComponent.GetEffectiveState();
	const double Elapsed = GetWorld() && GetOwner() ? CastComponent.GetTime() - State.StartTime : 0.0;
	FVector Offset = ArmsRigs[ActiveArmsRigIndex].KnifeOffset;
	if (CastComponent.IsCasting())
	{
		// 시전: 짧게 앞으로 뻗었다가(0.1초) 남은 시간 동안 내려간다.
		const double Duration = FMath::Max(0.1, static_cast<double>(State.EndTime - State.StartTime));
		const double Push = FMath::Clamp(Elapsed / 0.1, 0.0, 1.0);
		const double Lower = FMath::Clamp((Elapsed - 0.1) / Duration, 0.0, 1.0);
		Offset += FVector(AbilityCastPushCm * Push, 0.0, -EquipDropCm * Lower * Lower);
	}
	else
	{
		const double Raise = FMath::Clamp(Elapsed / FMath::Max(0.05, static_cast<double>(Ability->GetCastConfig().EquipSeconds)), 0.0, 1.0);
		Offset.Z -= EquipDropCm * (1.0 - ValorViewmodel::EquipRaiseAlpha(static_cast<float>(Raise)));
	}
	ArmsComponent->SetRelativeLocation(Offset * ViewmodelScale);

	FValorArmsHandTargets Targets;
	Targets.bUseRiflePose = false;
	Targets.bUseAbilityPose = true;
	ArmsInstance->SetHandTargets(Targets);
}

void UValorViewmodelComponent::ResetMotionState()
{
	ADSAlpha = 0.0f;
	ReloadAlpha = 0.0f;
	bHasLastControlRotation = false;
	SmoothedSway = FRotator::ZeroRotator;
	BobAmount = 0.0f;
	KickRotationSpring = FValorCameraKickSpring();
	KickTranslationSpring = FValorCameraKickSpring();
}

void UValorViewmodelComponent::AddFireKick(const FValorViewmodelConfig& Config, bool bIsADS)
{
	// 연출용 무작위라 서버/클라 결정성이 필요 없다.
	const float Scale = bIsADS ? Config.ADSKickScale : 1.0f;
	const float PitchKick = Config.KickPitchDegrees * FMath::FRandRange(0.8f, 1.0f) * Scale;
	const float YawKick = FMath::FRandRange(-Config.KickYawDegrees, Config.KickYawDegrees) * Scale;

	KickRotationSpring.AddKick(FVector(PitchKick, YawKick, 0.0f), Config.KickPeakTimeSeconds);
	KickTranslationSpring.AddKick(FVector(Config.KickBackCm * Scale, 0.0f, 0.0f), Config.KickPeakTimeSeconds);
}

bool UValorViewmodelComponent::ResolveActiveItem(const UValorCombatComponent& CombatComponent, FActiveViewmodelItem& OutItem) const
{
	if (const AValorWeaponBase* Weapon = CombatComponent.GetEquippedWeapon())
	{
		OutItem.Item = Weapon;
		OutItem.Config = &Weapon->GetViewmodelConfig();
		OutItem.SightHeightCm = Weapon->GetViewmodelSightHeightCm();
		OutItem.ADSInterpSpeed = Weapon->GetADSInterpSpeed();
		// 우클릭이 공격인 총(클래식·버키)은 조준 자세가 없다.
		OutItem.bCanADS = Weapon->GetMaxZoomLevel() > 0;
		return true;
	}

	const AValorMeleeWeapon* MeleeWeapon = CombatComponent.GetMeleeWeapon();
	if (MeleeWeapon && CombatComponent.GetActiveSlot() == EValorWeaponSlot::Melee)
	{
		OutItem.Item = MeleeWeapon;
		OutItem.Config = &MeleeWeapon->GetViewmodelConfig();
		return true;
	}

	return false;
}

void UValorViewmodelComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const AValorCharacter* Character = Cast<AValorCharacter>(GetOwner());
	const UValorCombatComponent* CombatComponent = Character ? Character->GetCombatComponent() : nullptr;
	const UValorAbilityCastComponent* CastComponent = Character ? Character->GetAbilityCastComponent() : nullptr;
	if (bFirstPersonActive && CastComponent && CastComponent->IsHandBusy())
	{
		// 무기는 전투 컴포넌트가 숨겼다. 놓으면 꺼내는 동작을 처음부터 보여 준다.
		LastActiveItem.Reset();
		UpdateAbilityArms(*CastComponent);
		return;
	}

	FActiveViewmodelItem ActiveItem;
	if (!bFirstPersonActive || !CombatComponent || !ResolveActiveItem(*CombatComponent, ActiveItem))
	{
		UpdateArms(nullptr, CombatComponent);
		return;
	}

	// 무기를 바꾸면 새 무기는 힙 자세에서 시작한다(조준·킥은 이전 무기 것이므로 버린다). 올라오는 모습은 장착 진행도가 만든다.
	if (LastActiveItem.Get() != ActiveItem.Item)
	{
		LastActiveItem = ActiveItem.Item;
		ADSAlpha = 0.0f;
		KickRotationSpring = FValorCameraKickSpring();
		KickTranslationSpring = FValorCameraKickSpring();
	}

	// 조준 보간은 카메라 FOV와 같은 무기별 속도라, 화면 확대와 총 올리기가 같이 끝난다.
	const bool bWantsADS = ActiveItem.bCanADS && CombatComponent->IsADSForGameplay();
	ADSAlpha = FMath::FInterpTo(ADSAlpha, bWantsADS ? 1.0f : 0.0f, DeltaTime, ActiveItem.ADSInterpSpeed);
	ReloadAlpha = FMath::FInterpTo(ReloadAlpha, CombatComponent->IsReloading() ? 1.0f : 0.0f, DeltaTime, ReloadBlendSpeed);

	FValorViewmodelPose Pose = ValorViewmodel::BlendHipToADS(*ActiveItem.Config, ActiveItem.SightHeightCm, ADSAlpha);

	// 장착: 진행도 0이면 화면 아래로 내려가 총구가 숙여진 상태, 끝나면 제자리.
	const float Lowered = 1.0f - ValorViewmodel::EquipRaiseAlpha(CombatComponent->GetEquipProgress());
	Pose.Location.Z -= (EquipDropCm * Lowered) + (ReloadDropCm * ReloadAlpha);
	Pose.ViewRotation.Pitch -= (EquipPitchDegrees * Lowered) + (ReloadPitchDegrees * ReloadAlpha);
	Pose.ViewRotation.Roll += ReloadRollDegrees * ReloadAlpha;

	// 시선 흔들림·걸음 흔들림(조준 중에는 줄인다).
	UpdateSway(DeltaTime, *Character);
	UpdateBob(DeltaTime, *Character);
	const float SwayScale = FMath::Lerp(1.0f, ADSSwayScale, ADSAlpha);
	Pose.ViewRotation += SmoothedSway * SwayScale;
	Pose.Location.Y += SmoothedSway.Yaw * SwayTranslationCmPerDegree * SwayScale;
	Pose.Location.Z += SmoothedSway.Pitch * SwayTranslationCmPerDegree * SwayScale;

	// 좌우 1주기에 상하 2주기(발걸음마다 한 번씩 내려앉는 8자 궤적).
	const float BobScale = BobAmount * FMath::Lerp(1.0f, ADSBobScale, ADSAlpha);
	Pose.Location.Y += FMath::Sin(BobPhase) * BobHorizontalCm * BobScale;
	Pose.Location.Z -= FMath::Abs(FMath::Sin(BobPhase)) * BobVerticalCm * BobScale;

	// 사격 킥: 총구가 들리고(손잡이 기준 회전) 총이 뒤로 밀린다.
	KickRotationSpring.Advance(DeltaTime, KickMaxDegrees);
	KickTranslationSpring.Advance(DeltaTime, KickMaxBackCm);
	Pose.ViewRotation += KickRotationSpring.ToRotator();
	Pose.Location.X -= KickTranslationSpring.Offset.X;

	// 리그 축 → 뷰 축 변환을 먼저 적용하고, 그 위에 뷰 공간 회전(힙 기울기·흔들림·킥)을 얹는다(FQuat 곱은 오른쪽부터 적용).
	const FQuat PivotRotation = FQuat(Pose.ViewRotation) * ValorViewmodel::GripToViewRotation();
	SetRelativeLocationAndRotation(Pose.Location * ViewmodelScale, PivotRotation);

	// 총이 자리를 잡은 뒤 두 손 목표를 넘긴다(팔 애니메이션은 이 컴포넌트 다음에 돈다).
	UpdateArms(&ActiveItem, CombatComponent);
}

void UValorViewmodelComponent::UpdateSway(float DeltaTime, const AValorCharacter& Character)
{
	const FRotator ControlRotation = Character.GetControlRotation();
	if (!bHasLastControlRotation || DeltaTime <= KINDA_SMALL_NUMBER)
	{
		LastControlRotation = ControlRotation;
		bHasLastControlRotation = true;
		return;
	}

	const FRotator Delta = (ControlRotation - LastControlRotation).GetNormalized();
	LastControlRotation = ControlRotation;

	// 시선을 돌리면 총이 반대쪽으로 뒤처진다: 오른쪽으로 돌리면 총은 왼쪽(Yaw -), 위로 들면 아래(Pitch -).
	// 돌리는 방향으로 살짝 기울여(Roll) 손목이 따라오는 느낌을 준다.
	const float YawRate = Delta.Yaw / DeltaTime;
	const float PitchRate = Delta.Pitch / DeltaTime;
	FRotator TargetSway(
		FMath::Clamp(-PitchRate * SwayDegreesPerDegreePerSecond, -MaxSwayDegrees, MaxSwayDegrees),
		FMath::Clamp(-YawRate * SwayDegreesPerDegreePerSecond, -MaxSwayDegrees, MaxSwayDegrees),
		0.0f);
	TargetSway.Roll = TargetSway.Yaw * 0.5f;

	SmoothedSway = FMath::RInterpTo(SmoothedSway, TargetSway, DeltaTime, SwayInterpSpeed);
}

void UValorViewmodelComponent::UpdateBob(float DeltaTime, const AValorCharacter& Character)
{
	const UValorCharacterMovementComponent* MovementComponent = Character.GetValorMovement();
	if (!MovementComponent)
	{
		return;
	}

	// 속도 비율 = 칼 달리기(6.75m/s) 대비. 공중에서는 흔들림을 빼서 점프 중에는 총이 고정된다.
	const float BaseRunSpeed = FMath::Max(MovementComponent->GetBaseRunSpeed(), 1.0f);
	const float SpeedRatio = FMath::Clamp(static_cast<float>(Character.GetVelocity().Size2D()) / BaseRunSpeed, 0.0f, 1.0f);
	const float TargetAmount = MovementComponent->IsMovingOnGround() ? SpeedRatio : 0.0f;
	BobAmount = FMath::FInterpTo(BobAmount, TargetAmount, DeltaTime, 6.0f);

	BobPhase = FMath::Fmod(BobPhase + (DeltaTime * UE_TWO_PI * BobFrequencyHz * SpeedRatio), UE_TWO_PI);
}
