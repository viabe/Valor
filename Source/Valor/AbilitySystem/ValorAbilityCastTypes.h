#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/ValorAgentTypes.h"
#include "CollisionQueryParams.h"
#include "Engine/NetSerialization.h"
#include "ValorAbilityCastTypes.generated.h"

class UWorld;

// =====================================================================================================
// 스킬을 쓰는 방식(손에 들기 → 클릭·충전·거리 조절·지도 선택)의 공용 타입과 규칙.
// 규칙 함수는 서버 판정·소유 클라 미리보기·테스트가 같이 쓴다.
// =====================================================================================================

// 키를 누른 뒤 스킬이 나가기까지의 조작.
UENUM()
enum class EValorAbilityCastMode : uint8
{
	// 키를 누르면 바로.
	Instant,
	// 손에 들고, 왼쪽 클릭으로 쓴다(bHasAlternate면 오른쪽 클릭은 다른 방식).
	Equip,
	// 손에 들고, 왼쪽 버튼을 누르고 있으면 세지고 떼면 나간다.
	Charge,
	// 손에 들고, 왼쪽 클릭으로 시작한 뒤 누르고 있는 동안 시선으로 방향을 바꾼다.
	Steer,
	// 손에 들고, 바라보는 바닥에 표시가 뜬다. 왼쪽 클릭으로 그 자리에 쓴다.
	AimPoint,
	// 손에 들면 앞에 표시가 뜬다. 왼쪽·오른쪽 버튼으로 멀리·가까이 옮기고 같은 키를 다시 누르면 나간다.
	Distance,
	// 지도를 펴고 왼쪽 클릭으로 자리를 고른다. 한 곳이면 바로, 여러 곳이면 오른쪽 클릭으로 확정한다.
	MapPoints
};

USTRUCT()
struct FValorAbilityCastConfig
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, Category="Valor|Cast")
	EValorAbilityCastMode Mode = EValorAbilityCastMode::Instant;

	// 손에 든 뒤 쓸 수 있을 때까지(초).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Cast", meta=(ClampMin="0.0"))
	float EquipSeconds = 0.4f;

	// 쓴 뒤 손이 묶이는 시간(초). 끝나면 무기를 다시 꺼내기 시작한다(무기의 장착 시간이 이어서 걸린다).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Cast", meta=(ClampMin="0.0"))
	float CastSeconds = 0.35f;

	// 쓰는 동안(CastSeconds) 제자리에 묶인다.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Cast")
	bool bRootWhileCasting = false;

	// 쓰는 동안 같은 키를 다시 누르면 취소한다(비용은 돌아오지 않는다).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Cast")
	bool bKeyCancelsCast = false;

	// 구매 단계에는 쓸 수 없다(스폰 장벽을 넘는 이동 스킬).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Cast")
	bool bBlockedInBuyPhase = false;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Cast")
	bool bHasAlternate = false;

	// Charge: 끝까지 충전하는 시간. Distance: 끝에서 끝까지 옮기는 시간.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Cast", meta=(ClampMin="0.1"))
	float AdjustSeconds = 1.5f;

	// AimPoint·Distance·Charge의 거리 범위(cm).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Cast", meta=(ClampMin="0.0"))
	float MinRangeCm = 0.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Cast", meta=(ClampMin="0.0"))
	float MaxRangeCm = 1500.0f;

	// MapPoints: 고를 수 있는 최대 자리 수(한 자리 = 충전 1개).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Cast", meta=(ClampMin="1"))
	int32 MaxMapPoints = 1;

	// AimPoint·MapPoints: 캐릭터가 설 수 있는 자리여야 한다(순간이동).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Cast")
	bool bNeedsStandingRoom = false;

	// 미리보기 표시의 반경(cm). 0이면 작은 점.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Cast", meta=(ClampMin="0.0"))
	float PreviewRadiusCm = 0.0f;

	float GetRange(float Amount) const { return FMath::Lerp(MinRangeCm, MaxRangeCm, Amount); }

	// 화면 안내(버튼이 하는 일). 비면 표시하지 않는다.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Cast")
	FString PrimaryHint;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Cast")
	FString AlternateHint;
};

// 손 상태. None이면 무기를 든다.
UENUM()
enum class EValorAbilityHandPhase : uint8
{
	None,
	Equipped,
	Casting
};

/**
 * 스킬을 든 손의 상태(서버 권위, 모두에게 복제). 무기 교체(FValorEquipState)와 같은 방식으로 소유 클라가 예측한다:
 * 클라는 자기 사본을 바로 바꾸고 요청 번호를 보내며, 서버가 그 번호까지 처리한 상태만 받아들인다.
 */
USTRUCT()
struct FValorAbilityHandState
{
	GENERATED_BODY()

	UPROPERTY()
	EValorAbilityHandPhase Phase = EValorAbilityHandPhase::None;

	UPROPERTY()
	EValorAbilitySlot Slot = EValorAbilitySlot::Ability1;

	// 이 상태가 시작된 시각(서버 동기화 시간). None이면 손이 빈 시각이고, 무기는 이때부터 다시 꺼낸다.
	UPROPERTY()
	float StartTime = -1000.0f;

	// Casting이 끝나는 시각.
	UPROPERTY()
	float EndTime = -1000.0f;

	UPROPERTY()
	uint8 AckedRequestId = 0;
};

/** 소유 클라 → 서버: 스킬 한 번. 클라는 조작(버튼·정도·조준·지도에서 고른 자리)만 보내고 위치·효과는 서버가 다시 계산한다. */
USTRUCT()
struct FValorAbilityCastRequest
{
	GENERATED_BODY()

	UPROPERTY()
	EValorAbilitySlot Slot = EValorAbilitySlot::Ability1;

	UPROPERTY()
	bool bAlternate = false;

	// 충전·거리 정도(0~255 = 0~1).
	UPROPERTY()
	uint8 AmountQuantized = 0;

	UPROPERTY()
	uint8 RequestId = 0;

	UPROPERTY()
	float RequestTime = 0.0f;

	UPROPERTY()
	FRotator Aim = FRotator::ZeroRotator;

	// 지도에서 고른 자리(XY만 의미가 있다. 높이는 서버가 바닥에서 찾는다).
	UPROPERTY()
	TArray<FVector_NetQuantize> MapPoints;

	float GetAmount() const { return static_cast<float>(AmountQuantized) / 255.0f; }
	void SetAmount(float Amount) { AmountQuantized = static_cast<uint8>(FMath::RoundToInt(FMath::Clamp(Amount, 0.0f, 1.0f) * 255.0f)); }
};

/** 요청을 이 머신의 월드에서 풀어 낸 결과. 서버는 이것으로 효과를 만들고, 소유 클라는 미리보기를 그린다. */
struct FValorAbilityCast
{
	EValorAbilitySlot Slot = EValorAbilitySlot::Ability1;
	bool bAlternate = false;
	float Amount = 0.0f;
	FVector EyeLocation = FVector::ZeroVector;
	FRotator Aim = FRotator::ZeroRotator;
	TArray<FVector> Points;
	// 자리를 못 찾았으면 false(쓸 수 없다).
	bool bValid = true;
};

// 소유 클라 화면에만 보이는 미리보기(효과가 생길 자리).
struct FValorAbilityPreview
{
	FVector Location = FVector::ZeroVector;
	float RadiusCm = 0.0f;
	// true = 구(공중), false = 바닥에 깐 원판.
	bool bSphere = false;
	bool bValid = true;
};

namespace ValorAbilityCastRules
{
	// 서버가 클라 시각을 받아들일 때의 여유(초). 클라가 "다 들었다"고 본 순간과 서버 계산의 작은 차이.
	constexpr float ReadyToleranceSeconds = 0.05f;

	// 자리 찾기 트레이스에서 캐릭터와 스킬 물체를 뺀다.
	VALOR_API FCollisionQueryParams MakeWorldOnlyParams(const UWorld& World);

	VALOR_API bool IsHandBusy(const FValorAbilityHandState& State, double Now);

	// 손이 빈 시각. 바쁘면 아주 큰 값(무기를 꺼낼 수 없다).
	VALOR_API double GetHandFreeTime(const FValorAbilityHandState& State, double Now);

	// 이 요청을 받아들일 수 있나: 바로 쓰는 스킬은 손이 비어 있어야 하고, 나머지는 그 스킬을 다 들고 있어야 한다.
	VALOR_API bool CanCast(const FValorAbilityHandState& State, const FValorAbilityCastConfig& Config, EValorAbilitySlot Slot, double RequestTime);

	// 이번에 쓰는 충전 수: 여러 자리를 고르는 지도 스킬은 자리 수, 나머지는 1.
	VALOR_API int32 GetChargeCost(const FValorAbilityCastConfig& Config, int32 PointCount);

	// 시간 재충전을 이어가야 하나: 무료 충전 수까지만 다시 채운다(산 충전은 다시 차지 않는다).
	VALOR_API bool NeedsRecharge(const FValorAbilitySlotConfig& Config, int32 Charges);

	// 조준한 바닥. 벽에 닿으면 벽 앞, 허공이면 최대 거리에서 아래로 찾는다. 설 자리가 필요하면 캡슐이 들어가는지도 본다.
	VALOR_API bool ResolveAimPoint(const UWorld& World, const FVector& Eye, const FVector& Direction, float MaxRangeCm, bool bNeedsStandingRoom, FVector& OutGround);

	// 지도에서 고른 XY의 바닥. 층이 여럿이면 쓰는 사람의 발 높이에 가장 가까운 바닥을 고른다.
	VALOR_API bool ResolveMapGround(const UWorld& World, const FVector2D& Location, double ReferenceZ, bool bNeedsStandingRoom, FVector& OutGround);

	// 벽 너머 자리: 조준한 벽에 들어가 반대편으로 나온 곳. 벽이 없거나 너무 두꺼우면 false(OutExit은 벽 앞 또는 최대 거리).
	VALOR_API bool FindWallPassage(const UWorld& World, const FVector& Eye, const FVector& Direction, float MaxRangeCm, float MaxThicknessCm, FVector& OutExit, FVector& OutDirection);
}
