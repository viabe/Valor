#pragma once

#include "CoreMinimal.h"

class USkinnedMeshComponent;
struct FReferenceSkeleton;

// =====================================================================================================
// 뼈 이름표: 마네킹(UE5)과 발로란트 스켈레톤을 같은 코드로 다루기 위한 한 곳
//
// 왜: 두 스켈레톤은 같은 부위의 이름이 다르다(spine_03 / Spine3, thigh / Hip, lowerarm / Elbow, hand_r / R_Hand).
//   이름을 코드 곳곳에 적어 두면 메시를 바꿨을 때 판정·봇·총 부착이 조용히 어긋난다(뼈를 못 찾으면 대체 동작으로 빠져 오류가 없다).
// 왜 에셋을 고치지 않는가: 가져온 에셋은 git에서 제외돼 있어 소켓·뼈를 에셋에 추가하면 다른 PC에서 사라진다.
//   코드가 두 이름을 다 알면 에셋이 있든 없든 같은 코드로 동작한다.
// FName 비교는 대소문자를 무시하므로 head와 Head, pelvis와 Pelvis는 한 번만 적는다.
// =====================================================================================================
namespace ValorSkeleton
{
	/** 한쪽 팔의 뼈 번호(참조 스켈레톤 기준). */
	struct FArmBoneIndices
	{
		int32 Upper = INDEX_NONE;
		int32 Lower = INDEX_NONE;
		int32 Hand = INDEX_NONE;

		bool IsValid() const { return Upper != INDEX_NONE && Lower != INDEX_NONE && Hand != INDEX_NONE; }
	};

	/** 판정 캡슐 하나: 참조 자세의 Bone에서 EndBone까지 잇고 Bone을 따라 움직인다. 오프셋은 참조 자세의 캐릭터 기준(앞 X, 위 Z) cm. */
	struct FHitCapsule
	{
		FName Bone;
		FName EndBone;
		FVector StartOffsetCm = FVector::ZeroVector;
		FVector EndOffsetCm = FVector::ZeroVector;
		float RadiusCm = 0.0f;
	};

	// 가져온 캐릭터 리그의 판정 캡슐. 요원 모두가 같은 표를 쓴다: 체형이 달라도 맞는 크기가 같아야 공정하고,
	// 자동 생성된 물리 에셋은 요원마다 도형이 다르고 골반이 넓적다리까지 덮어 다리에 맞아도 몸 피해가 들어갔다.
	VALOR_API TConstArrayView<FHitCapsule> GetAgentHitCapsules();

	// 이 스켈레톤이 위 표의 뼈를 모두 갖고 있는가.
	VALOR_API bool HasAgentHitBones(const FReferenceSkeleton& RefSkeleton);

	// 발로란트 리그의 오른손(손목) 뼈와, 그 손에 든 무기의 기준 뼈. 무기 뼈의 축은 총 리그 규칙(X 왼쪽, Y 아래, Z 총구)과 같다.
	VALOR_API extern const FName ValorantRightHandBone;
	VALOR_API extern const FName ValorantRightWeaponBone;

	// 발로란트 1인칭 팔 리그의 카메라 뼈(X = 앞, Z = 위).
	VALOR_API extern const FName ValorantCameraBone;

	// 머리 판정 뼈 이름. 목은 넣지 않는다(발로란트처럼 몸으로 친다).
	VALOR_API TConstArrayView<FName> GetHeadBoneNames();

	// 이 단어가 뼈 이름에 들어가면 다리다(대소문자 무시, 트위스트 뼈 포함).
	VALOR_API TConstArrayView<const TCHAR*> GetLegBoneKeywords();

	// 메시에 있는 머리·가슴 뼈의 월드 위치. 메시가 없거나 어느 이름도 없으면 false(부르는 쪽이 눈 높이 등으로 대신한다).
	VALOR_API bool GetHeadLocation(const USkinnedMeshComponent* Mesh, FVector& OutLocation);
	VALOR_API bool GetChestLocation(const USkinnedMeshComponent* Mesh, FVector& OutLocation);

	// 위팔-아래팔-손 뼈. 세 뼈가 모두 있는 이름 규칙을 고른다(규칙을 섞지 않는다). 없으면 IsValid()가 false.
	VALOR_API FArmBoneIndices FindArmBones(const FReferenceSkeleton& RefSkeleton, bool bRightArm);
}
