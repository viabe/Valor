#include "AbilitySystem/ValorAbilityCastTypes.h"

#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ValorCharacter.h"
#include "World/ValorAbilityActor.h"

namespace
{
	// 걸을 수 있는 바닥 기울기(캐릭터 이동 기본값 약 45도).
	constexpr double WalkableNormalZ = 0.7;
	constexpr float StandingRadiusCm = 42.0f;
	constexpr float StandingHalfHeightCm = 96.0f;

	bool HasStandingRoom(const UWorld& World, const FVector& Ground, const FCollisionQueryParams& Params)
	{
		const FVector Center = Ground + FVector(0.0, 0.0, StandingHalfHeightCm + 6.0f);
		return !World.OverlapBlockingTestByChannel(Center, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(StandingRadiusCm, StandingHalfHeightCm), Params);
	}
}

namespace ValorAbilityCastRules
{
	// 캐릭터와 스킬 물체는 자리 찾기를 막지 않는다(적이 서 있는 곳을 조준해도 그 뒤 바닥을 찾는다).
	FCollisionQueryParams MakeWorldOnlyParams(const UWorld& World)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(ValorAbilityCast), false);
		for (TActorIterator<AValorCharacter> It(&World); It; ++It)
		{
			Params.AddIgnoredActor(*It);
		}
		for (TActorIterator<AValorAbilityActor> It(&World); It; ++It)
		{
			Params.AddIgnoredActor(*It);
		}
		return Params;
	}

	bool IsHandBusy(const FValorAbilityHandState& State, double Now)
	{
		return State.Phase == EValorAbilityHandPhase::Equipped || (State.Phase == EValorAbilityHandPhase::Casting && Now < State.EndTime);
	}

	double GetHandFreeTime(const FValorAbilityHandState& State, double Now)
	{
		if (IsHandBusy(State, Now))
		{
			return TNumericLimits<double>::Max();
		}
		return State.Phase == EValorAbilityHandPhase::Casting ? State.EndTime : State.StartTime;
	}

	bool CanCast(const FValorAbilityHandState& State, const FValorAbilityCastConfig& Config, EValorAbilitySlot Slot, double RequestTime)
	{
		const double Time = RequestTime + ReadyToleranceSeconds;
		if (Config.Mode == EValorAbilityCastMode::Instant)
		{
			// 다른 스킬을 들고 있어도 바로 쓰는 스킬은 나간다. 앞선 스킬을 쓰는 중이면 안 된다.
			return State.Phase != EValorAbilityHandPhase::Casting || Time >= State.EndTime;
		}
		return State.Phase == EValorAbilityHandPhase::Equipped && State.Slot == Slot && Time >= static_cast<double>(State.StartTime) + Config.EquipSeconds;
	}

	int32 GetChargeCost(const FValorAbilityCastConfig& Config, int32 PointCount)
	{
		return Config.Mode == EValorAbilityCastMode::MapPoints && Config.MaxMapPoints > 1 ? FMath::Max(1, PointCount) : 1;
	}

	bool NeedsRecharge(const FValorAbilitySlotConfig& Config, int32 Charges)
	{
		return Config.UltimatePointsRequired <= 0 && (Config.RechargeSeconds > 0.0f || Config.RechargeKills > 0) && Charges < Config.FreeChargesPerRound;
	}

	bool ResolveAimPoint(const UWorld& World, const FVector& Eye, const FVector& Direction, float MaxRangeCm, bool bNeedsStandingRoom, FVector& OutGround)
	{
		const FCollisionQueryParams Params = MakeWorldOnlyParams(World);
		const FVector End = Eye + (Direction * MaxRangeCm);
		FHitResult Hit;
		FVector Probe = End;
		if (World.LineTraceSingleByChannel(Hit, Eye, End, ECC_Visibility, Params))
		{
			if (Hit.ImpactNormal.Z >= WalkableNormalZ)
			{
				OutGround = Hit.ImpactPoint;
				return !bNeedsStandingRoom || HasStandingRoom(World, OutGround, Params);
			}
			// 벽: 캡슐이 들어갈 만큼 벽에서 떨어진 곳의 바닥.
			Probe = Hit.ImpactPoint + (Hit.ImpactNormal * (StandingRadiusCm + 10.0f));
		}

		if (!World.LineTraceSingleByChannel(Hit, Probe, Probe - FVector(0.0, 0.0, 2000.0), ECC_Visibility, Params) || Hit.bStartPenetrating || Hit.ImpactNormal.Z < WalkableNormalZ)
		{
			OutGround = Probe;
			return false;
		}
		OutGround = Hit.ImpactPoint;
		return !bNeedsStandingRoom || HasStandingRoom(World, OutGround, Params);
	}

	bool ResolveMapGround(const UWorld& World, const FVector2D& Location, double ReferenceZ, bool bNeedsStandingRoom, FVector& OutGround)
	{
		const FCollisionQueryParams Params = MakeWorldOnlyParams(World);
		const double BottomZ = ReferenceZ - 3000.0;
		double StartZ = ReferenceZ + 3000.0;
		double BestDistance = TNumericLimits<double>::Max();
		bool bFound = false;
		OutGround = FVector(Location, ReferenceZ);

		// 위에서 아래로 층마다 한 번씩. 층 수가 많아도 끝나도록 횟수를 제한한다.
		for (int32 Floor = 0; Floor < 12 && StartZ > BottomZ; ++Floor)
		{
			FHitResult Hit;
			if (!World.LineTraceSingleByChannel(Hit, FVector(Location, StartZ), FVector(Location, BottomZ), ECC_Visibility, Params))
			{
				break;
			}
			if (Hit.bStartPenetrating)
			{
				StartZ -= 50.0;
				continue;
			}
			const double Distance = FMath::Abs(Hit.ImpactPoint.Z - ReferenceZ);
			if (Hit.ImpactNormal.Z >= WalkableNormalZ && Distance < BestDistance && (!bNeedsStandingRoom || HasStandingRoom(World, Hit.ImpactPoint, Params)))
			{
				BestDistance = Distance;
				OutGround = Hit.ImpactPoint;
				bFound = true;
			}
			StartZ = Hit.ImpactPoint.Z - 20.0;
		}
		return bFound;
	}

	bool FindWallPassage(const UWorld& World, const FVector& Eye, const FVector& Direction, float MaxRangeCm, float MaxThicknessCm, FVector& OutExit, FVector& OutDirection)
	{
		const FCollisionQueryParams Params = MakeWorldOnlyParams(World);
		OutDirection = Direction;
		FHitResult Entry;
		if (!World.LineTraceSingleByChannel(Entry, Eye, Eye + (Direction * MaxRangeCm), ECC_Visibility, Params))
		{
			OutExit = Eye + (Direction * MaxRangeCm);
			return false;
		}

		// 벽면에 수직으로 뚫는다. 비스듬히 조준해도 벽 두께만큼만 지나간다.
		const FVector Through = -Entry.ImpactNormal;
		constexpr float Step = 25.0f;
		const FCollisionShape Probe = FCollisionShape::MakeSphere(12.0f);
		for (float Depth = Step; Depth <= MaxThicknessCm; Depth += Step)
		{
			const FVector Point = Entry.ImpactPoint + (Through * Depth);
			if (World.OverlapBlockingTestByChannel(Point, FQuat::Identity, ECC_Visibility, Probe, Params))
			{
				continue;
			}
			FHitResult Exit;
			OutExit = World.LineTraceSingleByChannel(Exit, Point, Entry.ImpactPoint, ECC_Visibility, Params) && !Exit.bStartPenetrating ? Exit.ImpactPoint : Point;
			OutDirection = Through;
			return true;
		}
		OutExit = Entry.ImpactPoint + (Entry.ImpactNormal * 20.0f);
		OutDirection = Entry.ImpactNormal;
		return false;
	}
}
