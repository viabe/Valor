#include "Social/ValorPingSight.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Player/ValorPlayerState.h"
#include "Social/ValorChatTypes.h"
#include "ValorCharacter.h"
#include "World/ValorSmokeCloud.h"

namespace ValorPingSight
{
	bool IsPointVisible(const UWorld& World, const FVector& EyeLocation, const FVector& Point)
	{
		for (TActorIterator<AValorSmokeCloud> It(&World); It; ++It)
		{
			const FVector Closest = FMath::ClosestPointOnSegment(It->GetActorLocation(), EyeLocation, Point);
			if (It->ContainsLocation(Closest) && !It->ContainsLocation(EyeLocation) && !It->ContainsLocation(Point))
			{
				return false;
			}
		}

		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ValorPingSight), false);
		for (TActorIterator<AValorCharacter> It(&World); It; ++It)
		{
			QueryParams.AddIgnoredActor(*It);
		}
		FHitResult Hit;
		return !World.LineTraceSingleByChannel(Hit, EyeLocation, Point, ECC_Visibility, QueryParams);
	}

	bool IsCharacterVisible(const UWorld& World, const FVector& EyeLocation, const AValorCharacter& Target)
	{
		const USkeletalMeshComponent* Mesh = Target.GetMesh();
		const FVector Head = Mesh && Mesh->GetBoneIndex(TEXT("head")) != INDEX_NONE ? Mesh->GetBoneLocation(TEXT("head")) : Target.GetPawnViewLocation();
		return IsPointVisible(World, EyeLocation, Head) || IsPointVisible(World, EyeLocation, Target.GetActorLocation());
	}

	AValorCharacter* FindAimedEnemy(const UWorld& World, const FVector& EyeLocation, const FVector& ViewDirection, EValorTeam SenderTeam,
		const AActor* Sender, float ConeDegrees, float MaxDistance)
	{
		const float MinDot = FMath::Cos(FMath::DegreesToRadians(ConeDegrees));
		AValorCharacter* Best = nullptr;
		float BestDot = MinDot;
		for (TActorIterator<AValorCharacter> It(&World); It; ++It)
		{
			AValorCharacter* Candidate = *It;
			if (Candidate == Sender || !Candidate->IsAlive())
			{
				continue;
			}
			const AValorPlayerState* CandidateState = Candidate->GetPlayerState<AValorPlayerState>();
			if (!ValorChatRules::IsEnemyTeam(SenderTeam, CandidateState ? CandidateState->GetTeam() : EValorTeam::None))
			{
				continue;
			}
			const FVector ToTarget = Candidate->GetActorLocation() - EyeLocation;
			const float Distance = ToTarget.Size();
			if (Distance > MaxDistance || Distance < KINDA_SMALL_NUMBER)
			{
				continue;
			}
			const float Dot = FVector::DotProduct(ToTarget / Distance, ViewDirection.GetSafeNormal());
			if (Dot >= BestDot && IsCharacterVisible(World, EyeLocation, *Candidate))
			{
				BestDot = Dot;
				Best = Candidate;
			}
		}
		return Best;
	}
}
