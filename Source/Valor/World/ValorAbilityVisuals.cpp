#include "World/ValorAbilityVisuals.h"

#include "Components/MeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

UValorAbilityVisualAssets::UValorAbilityVisualAssets()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	Shapes[0] = Sphere.Object;
	Shapes[1] = Cylinder.Object;
	Shapes[2] = Cube.Object;

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Solid(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Ghost(TEXT("/Engine/EngineDebugMaterials/M_SimpleUnlitTranslucent.M_SimpleUnlitTranslucent"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Glow(TEXT("/Engine/EngineMaterials/EmissiveMeshMaterial.EmissiveMeshMaterial"));
	Surfaces[0] = Solid.Object;
	Surfaces[1] = Ghost.Object;
	Surfaces[2] = Glow.Object;
}

namespace ValorAbilityVisuals
{
	UStaticMesh* GetShape(EValorAbilityShape Shape)
	{
		return GetDefault<UValorAbilityVisualAssets>()->Shapes[static_cast<int32>(Shape)];
	}

	void ApplyColor(UMeshComponent& Component, EValorAbilitySurface Surface, const FLinearColor& Color)
	{
		if (IsRunningDedicatedServer() || Component.GetNetMode() == NM_DedicatedServer)
		{
			return;
		}

		UMaterialInterface* Base = GetDefault<UValorAbilityVisualAssets>()->Surfaces[static_cast<int32>(Surface)];
		UMaterialInstanceDynamic* Instance = Cast<UMaterialInstanceDynamic>(Component.GetMaterial(0));
		if (!Instance || Instance->Parent != Base)
		{
			Instance = UMaterialInstanceDynamic::Create(Base, &Component);
			Component.SetMaterial(0, Instance);
		}
		if (Instance)
		{
			Instance->SetVectorParameterValue(TEXT("Color"), Color);
			Instance->SetScalarParameterValue(TEXT("Roughness"), 1.0f);
		}
	}
}
