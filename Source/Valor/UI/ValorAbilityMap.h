#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ValorAbilityMap.generated.h"

class USceneCaptureComponent2D;
class UTextureRenderTarget2D;

/** 화면에 그린 지도와 월드 XY 사이의 변환. 지도는 정사각형이고 위쪽이 +X, 오른쪽이 +Y다. */
struct VALOR_API FValorAbilityMapView
{
	FVector2D WorldCenter = FVector2D::ZeroVector;
	double WorldHalfExtent = 1.0;
	FVector2D ScreenMin = FVector2D::ZeroVector;
	double ScreenSize = 1.0;

	FVector2D WorldToScreen(const FVector2D& World) const;
	double LengthToScreen(double Centimeters) const { return Centimeters / (WorldHalfExtent * 2.0) * ScreenSize; }

	// 지도 밖이면 false.
	bool ScreenToWorld(const FVector2D& Screen, FVector2D& OutWorld) const;
};

/**
 * 스킬 지도의 배경 그림. 맵마다 미니맵 그림을 따로 만들지 않아도 되도록, 지도를 펼 때 위에서 내려다본 장면을 한 번 찍는다.
 * 범위는 스폰·스파이크 지점·보는 사람을 모두 담는 정사각형이다. 찍는 높이는 그중 가장 높은 곳 바로 위라 그보다 높은 지붕은 담기지 않는다.
 * 트레이드오프: 방 안쪽이 지붕에 가릴 수 있다. 맵별 미니맵 그림이 생기면 그것을 쓰면 된다.
 */
UCLASS()
class VALOR_API UValorAbilityMapComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	// 범위를 정하고 한 번 찍는다.
	void Refresh(const FVector& ViewerLocation);

	UTextureRenderTarget2D* GetTexture() const { return Texture; }
	FVector2D GetCenter() const { return Center; }
	double GetHalfExtent() const { return HalfExtent; }

private:
	UPROPERTY(Transient)
	TObjectPtr<USceneCaptureComponent2D> Capture;

	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> Texture;

	FVector2D Center = FVector2D::ZeroVector;
	double HalfExtent = 5000.0;
};
