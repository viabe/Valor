#include "Animation/ValorSkeletonBones.h"

#include "Components/SkinnedMeshComponent.h"
#include "ReferenceSkeleton.h"

namespace ValorSkeleton
{
	const FName ValorantRightHandBone(TEXT("R_Hand"));
	const FName ValorantRightWeaponBone(TEXT("R_WeaponPoint"));
	const FName ValorantCameraBone(TEXT("CameraSocket"));

	namespace
	{
		struct FArmBoneNames
		{
			FName Upper;
			FName Lower;
			FName Hand;
		};

		bool GetFirstBoneLocation(const USkinnedMeshComponent* Mesh, TConstArrayView<FName> Candidates, FVector& OutLocation)
		{
			if (!Mesh)
			{
				return false;
			}

			for (const FName& BoneName : Candidates)
			{
				if (Mesh->GetBoneIndex(BoneName) != INDEX_NONE)
				{
					OutLocation = Mesh->GetBoneLocation(BoneName);
					return true;
				}
			}
			return false;
		}
	}

	TConstArrayView<FName> GetHeadBoneNames()
	{
		static const FName Names[] = {FName(TEXT("head"))};
		return Names;
	}

	TConstArrayView<const TCHAR*> GetLegBoneKeywords()
	{
		// 앞 넷은 마네킹(thigh, calf, foot, ball), 뒤 셋은 발로란트(Hip = 넓적다리, Knee = 종아리, Toe). Foot은 두 리그가 같다.
		// 발로란트의 L_Hip은 골반이 아니라 넓적다리 뼈다. 골반은 Pelvis라 몸으로 남는다.
		static const TCHAR* const Keywords[] = {TEXT("thigh"), TEXT("calf"), TEXT("foot"), TEXT("ball"), TEXT("hip"), TEXT("knee"), TEXT("toe")};
		return Keywords;
	}

	TConstArrayView<FHitCapsule> GetAgentHitCapsules()
	{
		static const FVector Zero = FVector::ZeroVector;
		static const FHitCapsule Capsules[] =
		{
			{FName(TEXT("Head")), FName(TEXT("Head")), FVector(1.5f, 0.0f, 4.0f), FVector(1.5f, 0.0f, 10.0f), 10.0f},
			{FName(TEXT("Neck")), FName(TEXT("Head")), Zero, FVector(0.0f, 0.0f, -5.0f), 6.0f},
			{FName(TEXT("Spine4")), FName(TEXT("Neck")), Zero, FVector(0.0f, 0.0f, -7.0f), 15.0f},
			{FName(TEXT("Spine3")), FName(TEXT("Spine4")), Zero, Zero, 16.0f},
			{FName(TEXT("Spine2")), FName(TEXT("Spine3")), Zero, Zero, 14.5f},
			{FName(TEXT("Pelvis")), FName(TEXT("Spine2")), FVector(0.0f, 0.0f, 3.0f), Zero, 14.0f},
			{FName(TEXT("L_Shoulder")), FName(TEXT("L_Elbow")), Zero, Zero, 6.0f},
			{FName(TEXT("L_Elbow")), FName(TEXT("L_Hand")), Zero, Zero, 5.0f},
			{FName(TEXT("L_Hand")), FName(TEXT("L_Hand")), Zero, Zero, 5.5f},
			{FName(TEXT("R_Shoulder")), FName(TEXT("R_Elbow")), Zero, Zero, 6.0f},
			{FName(TEXT("R_Elbow")), FName(TEXT("R_Hand")), Zero, Zero, 5.0f},
			{FName(TEXT("R_Hand")), FName(TEXT("R_Hand")), Zero, Zero, 5.5f},
			{FName(TEXT("L_Hip")), FName(TEXT("L_Knee")), Zero, Zero, 9.0f},
			{FName(TEXT("L_Knee")), FName(TEXT("L_Foot")), Zero, Zero, 6.5f},
			{FName(TEXT("L_Foot")), FName(TEXT("L_Toe")), Zero, Zero, 5.0f},
			{FName(TEXT("R_Hip")), FName(TEXT("R_Knee")), Zero, Zero, 9.0f},
			{FName(TEXT("R_Knee")), FName(TEXT("R_Foot")), Zero, Zero, 6.5f},
			{FName(TEXT("R_Foot")), FName(TEXT("R_Toe")), Zero, Zero, 5.0f},
		};
		return Capsules;
	}

	bool HasAgentHitBones(const FReferenceSkeleton& RefSkeleton)
	{
		for (const FHitCapsule& Capsule : GetAgentHitCapsules())
		{
			if (RefSkeleton.FindBoneIndex(Capsule.Bone) == INDEX_NONE || RefSkeleton.FindBoneIndex(Capsule.EndBone) == INDEX_NONE)
			{
				return false;
			}
		}
		return true;
	}

	bool GetHeadLocation(const USkinnedMeshComponent* Mesh, FVector& OutLocation)
	{
		return GetFirstBoneLocation(Mesh, GetHeadBoneNames(), OutLocation);
	}

	bool GetChestLocation(const USkinnedMeshComponent* Mesh, FVector& OutLocation)
	{
		static const FName Names[] = {FName(TEXT("spine_03")), FName(TEXT("Spine3"))};
		return GetFirstBoneLocation(Mesh, Names, OutLocation);
	}

	FArmBoneIndices FindArmBones(const FReferenceSkeleton& RefSkeleton, bool bRightArm)
	{
		static const FArmBoneNames RightArms[] =
		{
			{FName(TEXT("upperarm_r")), FName(TEXT("lowerarm_r")), FName(TEXT("hand_r"))},
			{FName(TEXT("R_Shoulder")), FName(TEXT("R_Elbow")), ValorantRightHandBone},
		};
		static const FArmBoneNames LeftArms[] =
		{
			{FName(TEXT("upperarm_l")), FName(TEXT("lowerarm_l")), FName(TEXT("hand_l"))},
			{FName(TEXT("L_Shoulder")), FName(TEXT("L_Elbow")), FName(TEXT("L_Hand"))},
		};

		for (const FArmBoneNames& Names : bRightArm ? MakeArrayView(RightArms) : MakeArrayView(LeftArms))
		{
			const FArmBoneIndices Indices{RefSkeleton.FindBoneIndex(Names.Upper), RefSkeleton.FindBoneIndex(Names.Lower), RefSkeleton.FindBoneIndex(Names.Hand)};
			if (Indices.IsValid())
			{
				return Indices;
			}
		}
		return FArmBoneIndices();
	}
}
