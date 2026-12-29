#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "ValorAbilityVisuals.generated.h"

class UMaterialInterface;
class UMeshComponent;
class UStaticMesh;

enum class EValorAbilityShape : uint8
{
	Sphere,
	Cylinder,
	Cube
};

enum class EValorAbilitySurface : uint8
{
	// 불투명(연막). 조명을 받는다.
	Solid,
	// 반투명(미리보기, 지대, 표시).
	Ghost,
	// 스스로 빛나는 반투명(불, 섬광탄).
	Glow
};

/** 스킬 임시 모양에 쓰는 엔진 도형·재질. CDO가 하드 참조로 들고 있어 패키지에도 함께 담긴다. */
UCLASS()
class UValorAbilityVisualAssets : public UObject
{
	GENERATED_BODY()

public:
	UValorAbilityVisualAssets();

	UPROPERTY()
	TObjectPtr<UStaticMesh> Shapes[3];

	UPROPERTY()
	TObjectPtr<UMaterialInterface> Surfaces[3];
};

/** 색을 입힌 기본 도형. 디자인된 이펙트가 생기기 전까지 모든 스킬 물체와 미리보기가 같이 쓴다. */
namespace ValorAbilityVisuals
{
	VALOR_API UStaticMesh* GetShape(EValorAbilityShape Shape);

	// 컴포넌트의 재질을 이 색으로 바꾼다. 데디케이티드 서버에서는 아무것도 하지 않는다.
	VALOR_API void ApplyColor(UMeshComponent& Component, EValorAbilitySurface Surface, const FLinearColor& Color);
}
