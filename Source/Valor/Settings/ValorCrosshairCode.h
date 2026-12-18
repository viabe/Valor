#pragma once

#include "CoreMinimal.h"
#include "Settings/ValorSettingsTypes.h"

/**
 * 발로란트 조준선 코드(8-5). 예: "0;P;c;1;o;1;d;1;z;3;0b;0;1b;0" (초록, 외곽선 불투명, 가운데 점 3, 선 없음).
 *
 * 형식: ';'로 나눈 글. 첫 칸은 판(0). 그 뒤 "P"(기본)·"A"(조준)·"S"(저격) 구역 표시가 한 칸이고, 나머지는 키;값 쌍이다.
 *   기본값과 같은 값은 코드에 없다(빈 코드 "0"은 기본 조준선). 머리(구역 표시 전)의 s;1은 "조준 전용 조준선 쓰기"다(9-3).
 * A 구역(조준)은 P와 같은 키, S 구역(저격 점, 9-3): c 색 / u 사용자 색 / d 가운데 점 / s 점 두께 / o 점 투명도.
 * 키(P 구역): c 색(0~7 견본, 8 사용자 색) / u 사용자 색(RRGGBBAA) / h 외곽선 / t 외곽선 두께 / o 외곽선 투명도 /
 *   d 가운데 점 / z 점 두께 / a 점 투명도 / 0x·1x 안쪽·바깥 선: b 보이기, t 두께, l 길이, o 간격, a 투명도, m 이동 오차, f 연사 오차.
 *   모르는 키(f 연사 때 흐려짐, s 관전, 0v 세로 길이 등)는 건너뛴다.
 * 기본값은 발로란트 기본 조준선이고 FValorCrosshairSettings 기본값과 같다.
 */
// 코드 하나에 든 세 조준선(9-3).
struct FValorCrosshairCodeData
{
	FValorCrosshairSettings Primary;
	// 머리 s;1: A 구역을 조준 조준선으로 쓴다. 아니면 조준 중에도 기본 조준선(발로란트).
	bool bCustomAds = false;
	FValorCrosshairSettings Ads;
	FValorSniperCrosshairSettings Sniper;
};

namespace ValorCrosshairCode
{
	// 코드 → 세 조준선(없는 구역은 기본값).
	VALOR_API bool TryParse(const FString& Code, FValorCrosshairCodeData& OutData, FString& OutError);
	// 세 조준선 → 코드. 조준 전용이 아니면 A 구역을 쓰지 않는다. 모두 기본이면 "0".
	VALOR_API FString Make(const FValorCrosshairCodeData& Data);

	// 코드 → 조준선. 기본 조준선에서 시작해 코드의 값을 덮어쓰고 범위로 자른다. 코드가 아니면 false(OutError에 이유).
	VALOR_API bool TryParse(const FString& Code, FValorCrosshairSettings& OutSettings, FString& OutError);

	// 조준선 → 코드(기본과 다른 값만, 발로란트에 붙여 넣을 수 있다). 기본 조준선이면 "0".
	VALOR_API FString Make(const FValorCrosshairSettings& Settings);
}
