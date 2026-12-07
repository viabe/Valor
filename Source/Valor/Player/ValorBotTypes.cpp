#include "Player/ValorBotTypes.h"

namespace ValorBotRules
{
	FValorBotSkillProfile GetSkillProfile(EValorBotSkill Skill)
	{
		FValorBotSkillProfile Profile;
		switch (Skill)
		{
		case EValorBotSkill::Easy:
			Profile.ReactionSeconds = 0.55f;
			Profile.InitialAimErrorDegrees = 6.0f;
			Profile.AimErrorHalfLifeSeconds = 0.35f;
			Profile.AimJitterDegrees = 1.2f;
			Profile.TurnRateDegreesPerSecond = 220.0f;
			Profile.HeadshotChance = 0.15f;
			Profile.BurstShots = 3;
			Profile.BurstPauseSeconds = 0.45f;
			break;
		case EValorBotSkill::Hard:
			Profile.ReactionSeconds = 0.22f;
			Profile.InitialAimErrorDegrees = 2.5f;
			Profile.AimErrorHalfLifeSeconds = 0.14f;
			Profile.AimJitterDegrees = 0.25f;
			Profile.TurnRateDegreesPerSecond = 720.0f;
			Profile.HeadshotChance = 0.6f;
			Profile.BurstShots = 5;
			Profile.BurstPauseSeconds = 0.25f;
			break;
		case EValorBotSkill::Normal:
		default:
			break;
		}
		return Profile;
	}

	bool ParseBehavior(const FString& Text, EValorBotBehavior& OutBehavior)
	{
		const FString Value = Text.TrimStartAndEnd();
		for (const EValorBotBehavior Candidate : {EValorBotBehavior::Idle, EValorBotBehavior::Strafe, EValorBotBehavior::Fight, EValorBotBehavior::Hunt})
		{
			if (Value.Equals(BehaviorName(Candidate), ESearchCase::IgnoreCase))
			{
				OutBehavior = Candidate;
				return true;
			}
		}
		return false;
	}

	bool ParseSkill(const FString& Text, EValorBotSkill& OutSkill)
	{
		const FString Value = Text.TrimStartAndEnd();
		for (const EValorBotSkill Candidate : {EValorBotSkill::Easy, EValorBotSkill::Normal, EValorBotSkill::Hard})
		{
			if (Value.Equals(SkillName(Candidate), ESearchCase::IgnoreCase))
			{
				OutSkill = Candidate;
				return true;
			}
		}
		return false;
	}

	const TCHAR* BehaviorName(EValorBotBehavior Behavior)
	{
		switch (Behavior)
		{
		case EValorBotBehavior::Strafe: return TEXT("Strafe");
		case EValorBotBehavior::Fight: return TEXT("Fight");
		case EValorBotBehavior::Hunt: return TEXT("Hunt");
		case EValorBotBehavior::Idle:
		default: return TEXT("Idle");
		}
	}

	const TCHAR* SkillName(EValorBotSkill Skill)
	{
		switch (Skill)
		{
		case EValorBotSkill::Easy: return TEXT("Easy");
		case EValorBotSkill::Hard: return TEXT("Hard");
		case EValorBotSkill::Normal:
		default: return TEXT("Normal");
		}
	}

	bool BehaviorFights(EValorBotBehavior Behavior)
	{
		return Behavior == EValorBotBehavior::Fight || Behavior == EValorBotBehavior::Hunt;
	}

	float AngleBetweenDegrees(const FRotator& A, const FRotator& B)
	{
		const float Dot = FMath::Clamp(A.Vector() | B.Vector(), -1.0f, 1.0f);
		return FMath::RadiansToDegrees(FMath::Acos(Dot));
	}

	FRotator StepAimToward(const FRotator& Current, const FRotator& Desired, float MaxStepDegrees)
	{
		// 요·피치 차이를 한 벡터로 보고 그 길이를 MaxStep으로 자른다 → 대각선으로 돌릴 때도 각속도가 같다(축마다 따로 자르면 대각선이 더 빠르다).
		const float DeltaYaw = FRotator::NormalizeAxis(Desired.Yaw - Current.Yaw);
		const float DeltaPitch = FRotator::NormalizeAxis(Desired.Pitch - Current.Pitch);
		const float Length = FMath::Sqrt(FMath::Square(DeltaYaw) + FMath::Square(DeltaPitch));
		if (Length <= FMath::Max(MaxStepDegrees, 0.0f) || Length <= KINDA_SMALL_NUMBER)
		{
			return FRotator(FMath::ClampAngle(Desired.Pitch, -89.0f, 89.0f), FRotator::NormalizeAxis(Desired.Yaw), 0.0f);
		}
		const float Scale = MaxStepDegrees / Length;
		return FRotator(FMath::ClampAngle(Current.Pitch + (DeltaPitch * Scale), -89.0f, 89.0f), FRotator::NormalizeAxis(Current.Yaw + (DeltaYaw * Scale)), 0.0f);
	}

	FVector2D DecayAimError(const FVector2D& Current, const FVector2D& Target, float DeltaSeconds, float HalfLifeSeconds)
	{
		if (HalfLifeSeconds <= KINDA_SMALL_NUMBER)
		{
			return Target;
		}
		const float Keep = FMath::Pow(0.5f, FMath::Max(DeltaSeconds, 0.0f) / HalfLifeSeconds);
		return Target + ((Current - Target) * Keep);
	}

	int32 PickBurstShots(float DistanceCm, const FValorBotSkillProfile& Profile)
	{
		if (DistanceCm <= 1000.0f)
		{
			return FMath::Max(Profile.BurstShots + 2, 1);
		}
		if (DistanceCm >= 2500.0f)
		{
			return FMath::Clamp(Profile.BurstShots, 1, 2);
		}
		return FMath::Max(Profile.BurstShots, 1);
	}

	int32 GetCategoryRank(EValorWeaponCategory Category)
	{
		switch (Category)
		{
		case EValorWeaponCategory::Rifle: return 5;
		case EValorWeaponCategory::SMG: return 4;
		case EValorWeaponCategory::Heavy: return 3;
		case EValorWeaponCategory::Shotgun: return 2;
		case EValorWeaponCategory::Sidearm: return 1;
		case EValorWeaponCategory::Sniper:
		default: return -1;
		}
	}

	void PickLoadout(const TArray<FValorBotShopItem>& Weapons, const TArray<FValorBotShieldItem>& Shields, int32 Credits,
		int32 CurrentWeaponRank, float CurrentShield, int32& OutWeaponIndex, int32& OutShieldIndex)
	{
		OutWeaponIndex = INDEX_NONE;
		OutShieldIndex = INDEX_NONE;

		int32 BestRank = CurrentWeaponRank;
		int32 BestCost = -1;
		for (int32 Index = 0; Index < Weapons.Num(); ++Index)
		{
			const FValorBotShopItem& Item = Weapons[Index];
			const int32 Rank = GetCategoryRank(Item.Category);
			if (Rank < 0 || Item.Cost > Credits)
			{
				continue;
			}
			// 지금 가진 총보다 좋은 등급만. 같은 등급 안에서는 비싼 것(대체로 더 센 것), 값이 같으면 앞의 것.
			if (Rank > BestRank || (Rank == BestRank && OutWeaponIndex != INDEX_NONE && Item.Cost > BestCost))
			{
				BestRank = Rank;
				BestCost = Item.Cost;
				OutWeaponIndex = Index;
			}
		}

		const int32 Remaining = Credits - (OutWeaponIndex != INDEX_NONE ? Weapons[OutWeaponIndex].Cost : 0);
		float BestShield = CurrentShield;
		for (int32 Index = 0; Index < Shields.Num(); ++Index)
		{
			if (Shields[Index].Cost <= Remaining && Shields[Index].ShieldAmount > BestShield)
			{
				BestShield = Shields[Index].ShieldAmount;
				OutShieldIndex = Index;
			}
		}
	}
}
