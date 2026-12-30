#pragma once

#include "CoreMinimal.h"
#include "ValorMinimapSettings.generated.h"

// 미니맵 설정. UValorUserSettings가 저장한다. 발로란트 설정 창 GENERAL > MINIMAP의 일곱 항목과 같은 뜻이다.
// 기본값과 크기·확대 범위는 발로란트 기본을 기억으로 맞춘 추정이다(Docs/Minimap.md).
USTRUCT()
struct FValorMinimapSettings
{
	GENERATED_BODY()

	// ROTATE: 내가 보는 방향이 늘 위(지도가 돈다, 나는 가운데). FIXED: 지도가 돌지 않는다.
	UPROPERTY(config)
	bool bRotate = true;

	// FIXED일 때 방향. BASED ON SIDE: 우리 팀 스폰이 아래. ALWAYS THE SAME: 그림 그대로.
	UPROPERTY(config)
	bool bFixedBasedOnSide = true;

	// FIXED일 때 나를 가운데에 둔다(끄면 지도 전체가 보인다). ROTATE는 늘 가운데.
	UPROPERTY(config)
	bool bKeepPlayerCentered = false;

	// 미니맵 한 변 배율(1 = 1080p에서 약 320픽셀).
	UPROPERTY(config)
	float Size = 1.0f;

	// 확대. 클수록 좁은 곳을 크게 본다.
	UPROPERTY(config)
	float Zoom = 0.9f;

	// 나와 아군이 보는 방향의 시야 원뿔.
	UPROPERTY(config)
	bool bVisionCones = true;

	// 구역 이름(A LONG 같은 콜아웃)을 지도 위에 쓴다.
	UPROPERTY(config)
	bool bShowRegionNames = true;

	bool operator==(const FValorMinimapSettings& Other) const
	{
		return bRotate == Other.bRotate && bFixedBasedOnSide == Other.bFixedBasedOnSide && bKeepPlayerCentered == Other.bKeepPlayerCentered && Size == Other.Size
			&& Zoom == Other.Zoom && bVisionCones == Other.bVisionCones && bShowRegionNames == Other.bShowRegionNames;
	}
	bool operator!=(const FValorMinimapSettings& Other) const { return !(*this == Other); }
};

namespace ValorMinimapRules
{
	constexpr float MinSize = 0.8f;
	constexpr float MaxSize = 1.2f;
	constexpr float MinZoom = 0.6f;
	constexpr float MaxZoom = 1.2f;

	// 범위로 자른다(NaN은 기본값).
	VALOR_API void Sanitize(FValorMinimapSettings& Settings);
}
