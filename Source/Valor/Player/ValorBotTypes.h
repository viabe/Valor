#pragma once

#include "CoreMinimal.h"
#include "Weapons/Data/ValorWeaponDataAsset.h"
#include "ValorBotTypes.generated.h"

/**
 * 연습용 봇(6-6)의 행동 종류. 서버 GameMode가 정해 모든 봇에 같이 쓴다(콘솔 ValorBotMode, URL ?BotMode=).
 * 기본은 Idle(허수아비) — 예전 개발 봇과 같아서, 봇을 세워 두고 쓰는 자동 확인 도구들이 그대로 돈다.
 */
UENUM(BlueprintType)
enum class EValorBotBehavior : uint8
{
	// 가만히 서 있는다(쏘지 않고, 사지도 않는다). 예전 허수아비 봇.
	Idle,
	// 제자리 좌우 무빙(ADAD)만 한다. 쏘지 않는다. 움직이는 표적 조준 연습용.
	Strafe,
	// 제자리 근처에서 무빙하다가 보이는 적에게 반응해 쏜다(데스매치·사격장 봇).
	Fight,
	// 적이 있는 쪽으로 걸어가며(내비메시 없이 직선 + 장애물 피하기) 보이면 싸운다.
	Hunt,
};

// 봇 실력. 반응 시간·조준 오차·회전 속도·머리 조준 확률이 달라진다(콘솔 ValorBotSkill, URL ?BotSkill=).
UENUM(BlueprintType)
enum class EValorBotSkill : uint8
{
	Easy,
	Normal,
	Hard,
};

/**
 * 실력 한 단계의 수치. 사람의 "보고 → 반응 → 크게 돌려 맞추고 → 미세 조정 → 쏜다"를 흉내 낸다.
 * 값은 추정치다(발로란트 봇 수치는 공개되지 않음). 사람 평균 시각 반응 약 0.25초를 Normal 근처로 잡았다.
 */
struct FValorBotSkillProfile
{
	// 적을 처음 본 뒤 첫 발까지 최소 시간(초).
	float ReactionSeconds = 0.35f;
	// 적을 처음 잡았을 때의 조준 오차(도). 조준점 주위 임의 방향으로 이만큼 빗나간 곳에서 시작한다.
	float InitialAimErrorDegrees = 4.0f;
	// 오차가 절반으로 줄어드는 시간(초). 작을수록 빨리 정확해진다.
	float AimErrorHalfLifeSeconds = 0.22f;
	// 다 맞춘 뒤에도 남는 손떨림 오차(도). 0.3초마다 새 방향으로 천천히 옮겨 간다.
	float AimJitterDegrees = 0.6f;
	// 최대 회전 속도(도/초).
	float TurnRateDegreesPerSecond = 400.0f;
	// 머리를 노릴 확률(표적을 잡을 때마다 다시 정한다). 나머지는 몸통.
	float HeadshotChance = 0.35f;
	// 연사 총 한 번에 쏘는 발 수(가까우면 더 길게, 멀면 짧게 끊어 쏜다).
	int32 BurstShots = 4;
	// 점사 사이 쉬는 시간(초). 반동 회복용.
	float BurstPauseSeconds = 0.32f;
};

// 상점 고르기 입력(게임 상태의 상점 목록에서 필요한 것만).
struct FValorBotShopItem
{
	EValorWeaponCategory Category = EValorWeaponCategory::Rifle;
	int32 Cost = 0;
};

struct FValorBotShieldItem
{
	int32 Cost = 0;
	float ShieldAmount = 0.0f;
};

namespace ValorBotRules
{
	VALOR_API FValorBotSkillProfile GetSkillProfile(EValorBotSkill Skill);

	// 콘솔·URL 글자 → 값(대소문자 무시). 모르는 글자면 false.
	VALOR_API bool ParseBehavior(const FString& Text, EValorBotBehavior& OutBehavior);
	VALOR_API bool ParseSkill(const FString& Text, EValorBotSkill& OutSkill);
	VALOR_API const TCHAR* BehaviorName(EValorBotBehavior Behavior);
	VALOR_API const TCHAR* SkillName(EValorBotSkill Skill);

	// 이 행동이 적을 쏘나 / 상점에서 사나.
	VALOR_API bool BehaviorFights(EValorBotBehavior Behavior);

	// 한 프레임 조준 이동: Current에서 Desired로 최대 MaxStepDegrees만큼(요·피치 따로가 아니라 각도 합으로) 돌린다.
	VALOR_API FRotator StepAimToward(const FRotator& Current, const FRotator& Desired, float MaxStepDegrees);

	// 두 조준 방향 사이 각도(도).
	VALOR_API float AngleBetweenDegrees(const FRotator& A, const FRotator& B);

	// 오차(요·피치, 도)를 Target 쪽으로 반감기 HalfLife로 줄인다.
	VALOR_API FVector2D DecayAimError(const FVector2D& Current, const FVector2D& Target, float DeltaSeconds, float HalfLifeSeconds);

	// 연사 총 한 번에 쏠 발 수: 10m 안은 기본 +2, 25m 밖은 2발(멀면 반동 퍼짐이 커서 짧게 끊는다). 최소 1.
	VALOR_API int32 PickBurstShots(float DistanceCm, const FValorBotSkillProfile& Profile);

	// 칼만 든 봇이 찌르러 들어가는 거리(cm). 칼 판정 거리보다 조금 짧다.
	inline constexpr float MeleeEngageDistanceCm = 200.0f;

	/**
	 * 구매: 살 총(목록 번호, 없으면 INDEX_NONE)과 실드(번호, 없으면 INDEX_NONE).
	 * 총은 소총 > 기관단총 > 기관총 > 산탄총 > 권총 순으로, 살 수 있는 가장 좋은 종류 중 가장 비싼 것. 저격총은 사지 않는다(봇이 저격 조준을 하지 않음).
	 * 실드는 남은 돈으로 살 수 있는 가장 큰 것(이미 그만큼 있으면 안 산다). CurrentWeaponCategory가 이미 같은 등급 이상이면 총은 사지 않는다.
	 */
	VALOR_API void PickLoadout(const TArray<FValorBotShopItem>& Weapons, const TArray<FValorBotShieldItem>& Shields, int32 Credits,
		int32 CurrentWeaponRank, float CurrentShield, int32& OutWeaponIndex, int32& OutShieldIndex);

	// 구매 우선순위(높을수록 좋음, 저격총 = -1 = 사지 않음).
	VALOR_API int32 GetCategoryRank(EValorWeaponCategory Category);
}
