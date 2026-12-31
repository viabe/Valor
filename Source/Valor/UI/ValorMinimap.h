#pragma once

#include "CoreMinimal.h"
#include "UObject/SoftObjectPath.h"

struct FValorMinimapSettings;
class UWorld;

// 미니맵 계산(그리기 없이). HUD(ValorHUDMinimap.cpp)와 단위 테스트가 같이 쓴다. Docs/Minimap.md.
//
// 좌표 셋:
//  - 월드: 언리얼 cm. 위에서 보면 +X가 앞, +Y가 오른쪽.
//  - 지도: 미니맵 그림의 비율 좌표(0~1, 왼쪽 위가 0,0). 발로란트 API(valorant-api.com/v1/maps)의 변환과 같다:
//      지도 x = 월드 Y × xMultiplier + xScalarToAdd,  지도 y = 월드 X × yMultiplier + yScalarToAdd
//    이 프로젝트의 헤이븐 레벨은 원래 게임과 같은 좌표라(스폰·지점 위치가 API 콜아웃과 맞는다) 그 숫자를 그대로 쓴다.
//  - 화면: 캔버스 픽셀. 미니맵 사각형 안에 지도를 돌리고 확대해 놓는다.

// 구역 이름 하나(콜아웃). 위치는 월드 XY.
struct FValorMinimapCallout
{
	FString SuperRegion;
	FString Region;
	FVector2D Location = FVector2D::ZeroVector;

	// 화면에 쓰는 이름: "A LONG", "MID COURTYARD", "ATTACKER SIDE SPAWN".
	VALOR_API FString GetLabel() const;
};

// 맵 하나의 미니맵: 그림, 월드 ↔ 지도 변환, 양 팀 스폰(BASED ON SIDE 방향), 구역 이름.
struct VALOR_API FValorMinimapMapInfo
{
	// 레벨 이름들(PIE 접두사 뺀 짧은 이름). 하나라도 같으면 이 맵이다.
	TArray<FString> LevelNames;
	FSoftObjectPath Texture;

	double XMultiplier = 1.0;
	double YMultiplier = -1.0;
	double XScalarToAdd = 0.0;
	double YScalarToAdd = 0.0;

	FVector2D AttackerSpawn = FVector2D::ZeroVector;
	FVector2D DefenderSpawn = FVector2D::ZeroVector;

	TArray<FValorMinimapCallout> Callouts;

	FVector2D WorldToMap(const FVector2D& World) const;
	FVector2D MapToWorld(const FVector2D& Map) const;
	// 지도 1(그림 한 변)이 몇 cm인가.
	double GetMapUnitCentimeters() const { return 1.0 / FMath::Max(FMath::Abs(XMultiplier), UE_SMALL_NUMBER); }
};

// 화면에 놓인 미니맵 한 장(이번 프레임). 지도 점 → 화면 점.
struct VALOR_API FValorMinimapView
{
	// 미니맵 사각형(정사각형).
	FVector2D ScreenMin = FVector2D::ZeroVector;
	double ScreenSize = 1.0;

	// 사각형 가운데에 오는 지도 점, 사각형 한 변에 들어가는 지도 길이, 지도를 시계 방향으로 돌린 각도(도).
	FVector2D CenterMap = FVector2D(0.5, 0.5);
	double MapSpan = 1.0;
	double RotationDegrees = 0.0;

	FVector2D GetScreenCenter() const { return ScreenMin + FVector2D(ScreenSize * 0.5); }
	FVector2D MapToScreen(const FVector2D& Map) const;
	FVector2D ScreenToMap(const FVector2D& Screen) const;
	FVector2D WorldToScreen(const FValorMinimapMapInfo& Info, const FVector2D& World) const { return MapToScreen(Info.WorldToMap(World)); }
	// 월드 길이(cm) → 화면 픽셀.
	double WorldLengthToScreen(const FValorMinimapMapInfo& Info, double Centimeters) const;
	// 월드 방향(요, 도) → 화면 단위 벡터(아래로 +Y).
	FVector2D YawToScreenDirection(const FValorMinimapMapInfo& Info, double YawDegrees) const;
	// 사각형 안인가(Margin 픽셀만큼 안쪽까지).
	bool Contains(const FVector2D& Screen, double Margin = 0.0) const;
};

namespace ValorMinimap
{
	// 회전·확대 기준: 확대 1에서 사각형 한 변에 들어가는 지도 길이. 나를 가운데 두지 않으면 그림 전체, 가운데 두면 그 절반(추정).
	constexpr double FullMapSpan = 1.0;
	constexpr double CenteredMapSpan = 0.5;

	// 1080p에서 확대 1·크기 1인 미니맵 한 변(픽셀)과 화면 가장자리 여백.
	constexpr double BaseScreenSize = 320.0;
	constexpr double ScreenMargin = 16.0;

	// 이 레벨의 미니맵(없으면 nullptr). 지금은 헤이븐만 있다.
	VALOR_API const FValorMinimapMapInfo* FindMap(const FString& LevelName);
	// 월드의 짧은 레벨 이름(PIE 접두사 뺌).
	VALOR_API FString GetLevelName(const UWorld& World);

	// 가장 가까운 구역(콜아웃 점 기준). 없으면 nullptr.
	VALOR_API const FValorMinimapCallout* FindRegion(const FValorMinimapMapInfo& Info, const FVector2D& World);

	// BASED ON SIDE 방향: 우리 스폰 → 상대 스폰이 화면 위를 향하도록 지도를 돌리는 각도(90도 단위로 맞춘다).
	VALOR_API double GetSideRotationDegrees(const FValorMinimapMapInfo& Info, bool bAttackerSide);

	// 설정과 보는 사람으로 이번 프레임 미니맵을 정한다. bAttackerSide는 FIXED·BASED ON SIDE에서만 쓴다.
	VALOR_API FValorMinimapView MakeView(const FValorMinimapSettings& Settings, const FValorMinimapMapInfo& Info, const FVector2D& ViewerWorld, double ViewerYawDegrees,
		bool bAttackerSide, const FVector2D& ScreenMin, double ScreenSize);

	// 큰 지도: 맵 전체, 확대 없음, 내 방향과 상관없이 고정(BASED ON SIDE면 우리 스폰이 아래, 아니면 그림 그대로).
	VALOR_API FValorMinimapView MakeBigMapView(const FValorMinimapSettings& Settings, const FValorMinimapMapInfo& Info, bool bAttackerSide, const FVector2D& ScreenMin,
		double ScreenSize);

	// 그릴 다각형의 꼭짓점(화면 위치, 그림 UV, 색).
	struct FVertex
	{
		FVector2D Position = FVector2D::ZeroVector;
		FVector2D UV = FVector2D::ZeroVector;
		FLinearColor Color = FLinearColor::White;
	};

	// 볼록 다각형을 사각형으로 자른다(UV·색은 잘린 자리에서 보간). 다 밖이면 비운다.
	VALOR_API void ClipToRect(TArray<FVertex>& Polygon, const FVector2D& Min, const FVector2D& Max);

	// 그림 전체(지도 0~1)를 화면에 놓은 사각형(돌아가 있을 수 있다). 꼭짓점 UV = 그림 UV.
	VALOR_API TArray<FVertex> MakeMapQuad(const FValorMinimapView& View, const FLinearColor& Color);

	// 화면 원(채움). UV는 원에 내접한 그림(요원 얼굴 그림을 동그랗게 그릴 때).
	VALOR_API TArray<FVertex> MakeCircle(const FVector2D& Center, double Radius, const FLinearColor& Color, int32 Segments = 20);

	// 부채꼴(시야 원뿔): 가운데 색에서 가장자리 색으로 흐려진다. Direction은 화면 단위 벡터.
	VALOR_API TArray<FVertex> MakeCone(const FVector2D& Apex, const FVector2D& Direction, double Radius, double HalfAngleDegrees, const FLinearColor& ApexColor,
		const FLinearColor& EdgeColor, int32 Segments = 12);
}
