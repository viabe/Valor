#include "AbilitySystem/Abilities/ValorAgentKits.h"

#include "Components/CapsuleComponent.h"
#include "Engine/SkeletalMesh.h"
#include "ValorCharacter.h"
#include "World/ValorAgentEffects.h"

namespace
{
	FVector GetFeet(const AValorCharacter& Character)
	{
		return Character.GetActorLocation() - FVector(0.0, 0.0, Character.GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	}

	FValorAbilitySlotConfig MakeSlot(const TCHAR* Name, TSubclassOf<UValorAgentAbility> AbilityClass, int32 Cost, int32 MaxCharges)
	{
		FValorAbilitySlotConfig Slot;
		Slot.DisplayName = FText::FromString(Name);
		Slot.AbilityClass = AbilityClass;
		Slot.Cost = Cost;
		Slot.MaxCharges = MaxCharges;
		return Slot;
	}

	// 시그니처: 매 라운드 하나는 무료. 나머지는 값이 있으면 산다.
	FValorAbilitySlotConfig MakeSignature(const TCHAR* Name, TSubclassOf<UValorAgentAbility> AbilityClass, int32 Cost, int32 MaxCharges, float RechargeSeconds, int32 RechargeKills)
	{
		FValorAbilitySlotConfig Slot = MakeSlot(Name, AbilityClass, Cost, MaxCharges);
		Slot.FreeChargesPerRound = 1;
		Slot.RechargeSeconds = RechargeSeconds;
		Slot.RechargeKills = RechargeKills;
		return Slot;
	}

	FValorAbilitySlotConfig MakeUltimate(const TCHAR* Name, TSubclassOf<UValorAgentAbility> AbilityClass, int32 Points)
	{
		FValorAbilitySlotConfig Slot = MakeSlot(Name, AbilityClass, 0, 0);
		Slot.UltimatePointsRequired = Points;
		return Slot;
	}

	TSoftObjectPtr<USkeletalMesh> MakeBodyMesh(const TCHAR* ObjectPath)
	{
		return TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(ObjectPath));
	}
}

// ======================================================================================
// 공용
// ======================================================================================

void UValorAbility_Throw::ActivateAgentAbility(AValorCharacter& Caster, const FValorAbilityCast& InCast)
{
	const bool bLob = InCast.bAlternate && !bCurve;
	FRotator Aim = InCast.Aim;
	Aim.Pitch = FMath::Clamp(Aim.Pitch + (bLob ? AlternatePitchOffset : PitchOffset), -89.0, 89.0);
	const FVector Direction = Aim.Vector();

	// 눈앞에 벽이 있으면 벽 너머에서 생기지 않게 벽 앞에서 던진다.
	FVector Location = InCast.EyeLocation + (Direction * 50.0);
	FHitResult Hit;
	if (Caster.GetWorld()->SweepSingleByChannel(Hit, InCast.EyeLocation, Location, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(10.0f), ValorAbilityCastRules::MakeWorldOnlyParams(*Caster.GetWorld())))
	{
		Location = Hit.Location;
	}
	if (AValorAbilityProjectile* Projectile = AValorAbilityActor::SpawnFor<AValorAbilityProjectile>(Caster, ProjectileClass, Location, Aim))
	{
		Projectile->Launch(Direction, bLob ? AlternateSpeedScale : 1.0f, bCurve ? (InCast.bAlternate ? 1.0f : -1.0f) : 0.0f);
	}
}

bool UValorAbility_WallPass::BuildPreview(const UWorld& World, const FValorAbilityCast& InCast, FValorAbilityPreview& OutPreview) const
{
	FVector ExitDirection;
	OutPreview.bValid = ValorAbilityCastRules::FindWallPassage(World, InCast.EyeLocation, InCast.Aim.Vector(), CastConfig.MaxRangeCm, MaxThicknessCm, OutPreview.Location, ExitDirection);
	OutPreview.RadiusCm = CastConfig.PreviewRadiusCm;
	OutPreview.bSphere = true;
	return true;
}

void UValorAbility_WallPass::ActivateAgentAbility(AValorCharacter& Caster, const FValorAbilityCast& InCast)
{
	FVector Exit;
	FVector ExitDirection;
	ValorAbilityCastRules::FindWallPassage(*Caster.GetWorld(), InCast.EyeLocation, InCast.Aim.Vector(), CastConfig.MaxRangeCm, MaxThicknessCm, Exit, ExitDirection);
	AValorAbilityActor::SpawnFor<AValorWallCharge>(Caster, ChargeClass, Exit + (ExitDirection * 15.0), ExitDirection.Rotation());
}

void UValorAbility_GroundWave::ActivateAgentAbility(AValorCharacter& Caster, const FValorAbilityCast& InCast)
{
	const FVector Direction = FRotator(0.0, InCast.Aim.Yaw, 0.0).Vector();
	const float Distance = CastConfig.Mode == EValorAbilityCastMode::Charge ? CastConfig.GetRange(InCast.Amount) : CastConfig.MaxRangeCm;
	if (AValorGroundWave* Wave = AValorAbilityActor::SpawnFor<AValorGroundWave>(Caster, WaveClass, GetFeet(Caster)))
	{
		Wave->InitMove(GetFeet(Caster), Direction, Distance);
	}
}

UValorAbility_Teleport::UValorAbility_Teleport()
{
	CastConfig.bNeedsStandingRoom = true;
	CastConfig.bRootWhileCasting = true;
	CastConfig.bBlockedInBuyPhase = true;
}

void UValorAbility_Teleport::ActivateAgentAbility(AValorCharacter& Caster, const FValorAbilityCast& InCast)
{
	if (AValorTeleportMarker* Marker = AValorAbilityActor::SpawnFor<AValorTeleportMarker>(Caster, AValorTeleportMarker::StaticClass(), InCast.Points[0]))
	{
		Marker->Begin(Caster, CastConfig.CastSeconds);
	}
}

// ======================================================================================
// Brimstone
// ======================================================================================

UValorAbility_SupplyRelay::UValorAbility_SupplyRelay()
{
	ProjectileClass = AValorProjectile_SupplyRelay::StaticClass();
	CastConfig.Mode = EValorAbilityCastMode::Instant;
	CastConfig.CastSeconds = 0.45f;
}

UValorAbility_EmberCanister::UValorAbility_EmberCanister()
{
	ProjectileClass = AValorProjectile_EmberCanister::StaticClass();
	CastConfig.Mode = EValorAbilityCastMode::Equip;
	CastConfig.bHasAlternate = true;
	CastConfig.PrimaryHint = TEXT("LAUNCH");
	CastConfig.AlternateHint = TEXT("SHORT LOB");
}

UValorAbility_SmokeCall::UValorAbility_SmokeCall()
{
	CastConfig.Mode = EValorAbilityCastMode::MapPoints;
	CastConfig.MaxMapPoints = 3;
	CastConfig.MaxRangeCm = 5500.0f;
	CastConfig.CastSeconds = 0.5f;
	CastConfig.PreviewRadiusCm = 415.0f;
	CastConfig.PrimaryHint = TEXT("SET SMOKE");
	CastConfig.AlternateHint = TEXT("CONFIRM");
}

void UValorAbility_SmokeCall::ActivateAgentAbility(AValorCharacter& Caster, const FValorAbilityCast& InCast)
{
	for (const FVector& Point : InCast.Points)
	{
		AValorAbilityActor::SpawnFor<AValorSmokeCloud_Call>(Caster, AValorSmokeCloud_Call::StaticClass(), Point + FVector(0.0, 0.0, 120.0));
	}
}

UValorAbility_MortarRain::UValorAbility_MortarRain()
{
	CastConfig.Mode = EValorAbilityCastMode::MapPoints;
	CastConfig.MaxMapPoints = 1;
	CastConfig.MaxRangeCm = 0.0f;
	CastConfig.CastSeconds = 0.6f;
	CastConfig.PreviewRadiusCm = 900.0f;
	CastConfig.PrimaryHint = TEXT("STRIKE");
}

void UValorAbility_MortarRain::ActivateAgentAbility(AValorCharacter& Caster, const FValorAbilityCast& InCast)
{
	AValorAbilityActor::SpawnFor<AValorMortarStrike>(Caster, AValorMortarStrike::StaticClass(), InCast.Points[0]);
}

// ======================================================================================
// Omen
// ======================================================================================

UValorAbility_RiftStep::UValorAbility_RiftStep()
{
	CastConfig.Mode = EValorAbilityCastMode::AimPoint;
	CastConfig.EquipSeconds = 0.5f;
	CastConfig.CastSeconds = 0.8f;
	CastConfig.MaxRangeCm = 1500.0f;
	CastConfig.PreviewRadiusCm = 45.0f;
	CastConfig.PrimaryHint = TEXT("STEP");
}

UValorAbility_GloomWave::UValorAbility_GloomWave()
{
	CastConfig.Mode = EValorAbilityCastMode::Equip;
	CastConfig.EquipSeconds = 0.6f;
	CastConfig.MaxRangeCm = 2500.0f;
	CastConfig.PrimaryHint = TEXT("RELEASE");
}

void UValorAbility_GloomWave::ActivateAgentAbility(AValorCharacter& Caster, const FValorAbilityCast& InCast)
{
	if (AValorGloomWave* Wave = AValorAbilityActor::SpawnFor<AValorGloomWave>(Caster, AValorGloomWave::StaticClass(), InCast.EyeLocation))
	{
		Wave->InitMove(InCast.EyeLocation, InCast.Aim.Vector(), CastConfig.MaxRangeCm);
	}
}

UValorAbility_NightOrb::UValorAbility_NightOrb()
{
	CastConfig.Mode = EValorAbilityCastMode::Distance;
	CastConfig.EquipSeconds = 0.35f;
	CastConfig.AdjustSeconds = 1.6f;
	CastConfig.MinRangeCm = 500.0f;
	CastConfig.MaxRangeCm = 7000.0f;
	CastConfig.PreviewRadiusCm = 410.0f;
	CastConfig.PrimaryHint = TEXT("FARTHER");
	CastConfig.AlternateHint = TEXT("CLOSER");
}

void UValorAbility_NightOrb::ActivateAgentAbility(AValorCharacter& Caster, const FValorAbilityCast& InCast)
{
	if (AValorNightOrb* Orb = AValorAbilityActor::SpawnFor<AValorNightOrb>(Caster, AValorNightOrb::StaticClass(), InCast.EyeLocation))
	{
		Orb->InitMove(InCast.EyeLocation, InCast.Aim.Vector(), CastConfig.GetRange(InCast.Amount));
	}
}

UValorAbility_FarGate::UValorAbility_FarGate()
{
	CastConfig.Mode = EValorAbilityCastMode::MapPoints;
	CastConfig.MaxMapPoints = 1;
	CastConfig.MaxRangeCm = 0.0f;
	CastConfig.CastSeconds = 2.8f;
	CastConfig.bKeyCancelsCast = true;
	CastConfig.PreviewRadiusCm = 80.0f;
	CastConfig.PrimaryHint = TEXT("TRAVEL");
}

// ======================================================================================
// Breach
// ======================================================================================

UValorAbility_ThroughCharge::UValorAbility_ThroughCharge()
{
	ChargeClass = AValorWallCharge_Through::StaticClass();
	CastConfig.Mode = EValorAbilityCastMode::Equip;
	CastConfig.EquipSeconds = 0.7f;
	CastConfig.MaxRangeCm = 1000.0f;
	CastConfig.PreviewRadiusCm = 45.0f;
	CastConfig.PrimaryHint = TEXT("PLACE");
}

UValorAbility_WallFlare::UValorAbility_WallFlare()
{
	ChargeClass = AValorWallCharge_Flare::StaticClass();
	CastConfig.Mode = EValorAbilityCastMode::Equip;
	CastConfig.EquipSeconds = 0.5f;
	CastConfig.MaxRangeCm = 1000.0f;
	CastConfig.PreviewRadiusCm = 40.0f;
	CastConfig.PrimaryHint = TEXT("PLACE");
}

UValorAbility_GroundSwell::UValorAbility_GroundSwell()
{
	WaveClass = AValorGroundWave_Swell::StaticClass();
	CastConfig.Mode = EValorAbilityCastMode::Charge;
	CastConfig.EquipSeconds = 0.6f;
	CastConfig.AdjustSeconds = 1.0f;
	CastConfig.MinRangeCm = 800.0f;
	CastConfig.MaxRangeCm = 5600.0f;
	CastConfig.PrimaryHint = TEXT("HOLD TO EXTEND");
	CastConfig.AlternateHint = TEXT("RESET");
}

UValorAbility_QuakeLine::UValorAbility_QuakeLine()
{
	WaveClass = AValorGroundWave_Quake::StaticClass();
	CastConfig.Mode = EValorAbilityCastMode::Equip;
	CastConfig.EquipSeconds = 0.9f;
	CastConfig.CastSeconds = 0.6f;
	CastConfig.MaxRangeCm = 3200.0f;
	CastConfig.PrimaryHint = TEXT("RELEASE");
}

// ======================================================================================
// Phoenix
// ======================================================================================

UValorAbility_FlameCurtain::UValorAbility_FlameCurtain()
{
	CastConfig.Mode = EValorAbilityCastMode::Steer;
	CastConfig.EquipSeconds = 0.6f;
	CastConfig.CastSeconds = 0.5f;
	CastConfig.PrimaryHint = TEXT("CAST, HOLD TO BEND");
}

void UValorAbility_FlameCurtain::ActivateAgentAbility(AValorCharacter& Caster, const FValorAbilityCast& InCast)
{
	const FVector Ground = GetFeet(Caster) + (FRotator(0.0, InCast.Aim.Yaw, 0.0).Vector() * 130.0);
	if (AValorFlameCurtain* Curtain = AValorAbilityActor::SpawnFor<AValorFlameCurtain>(Caster, AValorFlameCurtain::StaticClass(), Ground))
	{
		Curtain->Begin(Caster, Ground, InCast.Aim.Yaw);
	}
}

UValorAbility_CinderToss::UValorAbility_CinderToss()
{
	ProjectileClass = AValorProjectile_CinderToss::StaticClass();
	CastConfig.Mode = EValorAbilityCastMode::Equip;
	CastConfig.EquipSeconds = 0.5f;
	CastConfig.bHasAlternate = true;
	CastConfig.PrimaryHint = TEXT("THROW");
	CastConfig.AlternateHint = TEXT("SHORT LOB");
}

UValorAbility_SunCurve::UValorAbility_SunCurve()
{
	ProjectileClass = AValorProjectile_SunCurve::StaticClass();
	bCurve = true;
	PitchOffset = 0.0f;
	CastConfig.Mode = EValorAbilityCastMode::Equip;
	CastConfig.EquipSeconds = 0.5f;
	CastConfig.CastSeconds = 0.3f;
	CastConfig.bHasAlternate = true;
	CastConfig.PrimaryHint = TEXT("CURVE LEFT");
	CastConfig.AlternateHint = TEXT("CURVE RIGHT");
}

UValorAbility_SecondFlame::UValorAbility_SecondFlame()
{
	CastConfig.Mode = EValorAbilityCastMode::Instant;
	CastConfig.CastSeconds = 0.7f;
	CastConfig.bBlockedInBuyPhase = true;
}

void UValorAbility_SecondFlame::ActivateAgentAbility(AValorCharacter& Caster, const FValorAbilityCast& InCast)
{
	if (AValorFlameReturn* Marker = AValorAbilityActor::SpawnFor<AValorFlameReturn>(Caster, AValorFlameReturn::StaticClass(), Caster.GetActorLocation()))
	{
		Marker->Begin(Caster);
	}
}

// ======================================================================================
// 요원 정의: 가격, 충전, 궁극기 포인트
// ======================================================================================

UValorAgent_Brimstone::UValorAgent_Brimstone()
{
	DisplayName = FText::FromString(TEXT("Brimstone"));
	Role = FText::FromString(TEXT("Controller"));
	Color = FLinearColor(0.95f, 0.55f, 0.2f, 1.0f);
	Body.Mesh = MakeBodyMesh(TEXT("/Game/ValorantAsset/Characters/Brimstone/Brimstone.Brimstone"));
	Ability1 = MakeSlot(TEXT("Supply Relay"), UValorAbility_SupplyRelay::StaticClass(), 200, 1);
	Ability2 = MakeSlot(TEXT("Ember Canister"), UValorAbility_EmberCanister::StaticClass(), 250, 1);
	Signature = MakeSignature(TEXT("Smoke Call"), UValorAbility_SmokeCall::StaticClass(), 100, 3, 0.0f, 0);
	Ultimate = MakeUltimate(TEXT("Mortar Rain"), UValorAbility_MortarRain::StaticClass(), 8);
}

UValorAgent_Omen::UValorAgent_Omen()
{
	DisplayName = FText::FromString(TEXT("Omen"));
	Role = FText::FromString(TEXT("Controller"));
	Color = FLinearColor(0.45f, 0.4f, 0.95f, 1.0f);
	Body.Mesh = MakeBodyMesh(TEXT("/Game/ValorantAsset/Characters/Omen/Omen.Omen"));
	Ability1 = MakeSlot(TEXT("Rift Step"), UValorAbility_RiftStep::StaticClass(), 100, 2);
	Ability2 = MakeSlot(TEXT("Gloom Wave"), UValorAbility_GloomWave::StaticClass(), 250, 1);
	Signature = MakeSignature(TEXT("Night Orb"), UValorAbility_NightOrb::StaticClass(), 150, 2, 40.0f, 0);
	Ultimate = MakeUltimate(TEXT("Far Gate"), UValorAbility_FarGate::StaticClass(), 7);
}

UValorAgent_Breach::UValorAgent_Breach()
{
	DisplayName = FText::FromString(TEXT("Breach"));
	Role = FText::FromString(TEXT("Initiator"));
	Color = FLinearColor(0.9f, 0.4f, 0.25f, 1.0f);
	Body.Mesh = MakeBodyMesh(TEXT("/Game/ValorantAsset/Characters/Breach/Breach.Breach"));
	Ability1 = MakeSlot(TEXT("Through Charge"), UValorAbility_ThroughCharge::StaticClass(), 200, 1);
	Ability2 = MakeSlot(TEXT("Wall Flare"), UValorAbility_WallFlare::StaticClass(), 250, 2);
	Signature = MakeSignature(TEXT("Ground Swell"), UValorAbility_GroundSwell::StaticClass(), 0, 1, 60.0f, 0);
	Ultimate = MakeUltimate(TEXT("Quake Line"), UValorAbility_QuakeLine::StaticClass(), 8);
}

UValorAgent_Phoenix::UValorAgent_Phoenix()
{
	DisplayName = FText::FromString(TEXT("Phoenix"));
	Role = FText::FromString(TEXT("Duelist"));
	Color = FLinearColor(1.0f, 0.75f, 0.25f, 1.0f);
	Body.Mesh = MakeBodyMesh(TEXT("/Game/ValorantAsset/Characters/Phoenix/3P/Phoenix3P.Phoenix3P"));
	Ability1 = MakeSlot(TEXT("Flame Curtain"), UValorAbility_FlameCurtain::StaticClass(), 150, 1);
	Ability2 = MakeSlot(TEXT("Cinder Toss"), UValorAbility_CinderToss::StaticClass(), 200, 1);
	Signature = MakeSignature(TEXT("Sun Curve"), UValorAbility_SunCurve::StaticClass(), 250, 2, 0.0f, 2);
	Ultimate = MakeUltimate(TEXT("Second Flame"), UValorAbility_SecondFlame::StaticClass(), 7);
}
