#pragma once

#include "CoreMinimal.h"

struct FValorCrosshairSettings;
struct FValorCrosshairLineSettings;
struct FValorSniperCrosshairSettings;

/**
 * 조준선을 사각형 목록으로 만든다. 게임 화면(캔버스 AValorHUD)과 설정 창 미리보기(위젯)가 같은 목록을 그려 모양이 같다.
 * 좌표는 화면 픽셀, Scale은 1080p 대비 배율. 목록 순서대로 그리면 외곽선이 아래, 선이 위에 놓인다.
 */
struct VALOR_API FValorCrosshairRect
{
	float X = 0.0f;
	float Y = 0.0f;
	float Width = 0.0f;
	float Height = 0.0f;
	// 알파에 투명도가 곱해져 있다.
	FLinearColor Color = FLinearColor::White;
};

namespace ValorCrosshairShapes
{
	// 안쪽·바깥 선과 가운데 점. 오차(픽셀)만큼 선이 벌어진다(Firing / Movement Error를 켠 선만).
	VALOR_API void AddCrosshair(const FValorCrosshairSettings& Crosshair, float CenterX, float CenterY, float Scale, float FiringErrorPixels, float MovementErrorPixels,
		TArray<FValorCrosshairRect>& Out);

	// 조준 중 조준경 점(조준 방식 SCOPE DOT). DotSize는 1080p 기준 픽셀.
	VALOR_API void AddAdsDot(const FValorCrosshairSettings& Crosshair, float CenterX, float CenterY, float Scale, float DotSize, TArray<FValorCrosshairRect>& Out);

	// 저격 조준경 가운데 점. 두께 1 = BaseDotSize 픽셀. 끄거나 두께 0이면 아무것도 넣지 않는다.
	VALOR_API void AddSniperDot(const FValorSniperCrosshairSettings& Sniper, float CenterX, float CenterY, float Scale, float BaseDotSize, TArray<FValorCrosshairRect>& Out);
}
