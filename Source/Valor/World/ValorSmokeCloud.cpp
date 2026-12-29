#include "World/ValorSmokeCloud.h"

#include "Components/StaticMeshComponent.h"
#include "Net/UnrealNetwork.h"

AValorSmokeCloud::AValorSmokeCloud()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Mesh = AddShape(TEXT("Mesh"), EValorAbilityShape::Sphere);
	// 안에 들어가도 너머가 보이지 않게, 면을 안쪽으로 뒤집은 구를 하나 더 둔다.
	// (배율을 음수로 해도 엔진이 면 방향을 되돌려 놓으므로 뒤집히지 않는다.)
	InnerMesh = AddShape(TEXT("InnerMesh"), EValorAbilityShape::Sphere);
	InnerMesh->bReverseCulling = true;
}

void AValorSmokeCloud::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AValorSmokeCloud, OpenServerTime);
}

void AValorSmokeCloud::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	if (HasAuthority())
	{
		OpenServerTime = static_cast<float>(GetSyncedTime()) + OpenDelaySeconds;
	}
}

void AValorSmokeCloud::BeginPlay()
{
	Super::BeginPlay();

	ValorAbilityVisuals::ApplyColor(*Mesh, EValorAbilitySurface::Solid, Color);
	ValorAbilityVisuals::ApplyColor(*InnerMesh, EValorAbilitySurface::Solid, Color);
	ApplyRadius();
}

float AValorSmokeCloud::GetRadius() const
{
	const double Age = GetSyncedTime() - OpenServerTime;
	if (Age < 0.0)
	{
		return 0.0f;
	}
	return GrowSeconds > 0.0f ? RadiusCm * static_cast<float>(FMath::Min(1.0, Age / GrowSeconds)) : RadiusCm;
}

void AValorSmokeCloud::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ApplyRadius();
}

void AValorSmokeCloud::ApplyRadius()
{
	// 기본 구 메시는 지름 100cm.
	const float Radius = GetRadius();
	const float Scale = FMath::Max(0.01f, Radius / 50.0f);
	Mesh->SetRelativeScale3D(FVector(Scale));
	InnerMesh->SetRelativeScale3D(FVector(Scale));

	// 다 펴지면 할 일이 없다.
	SetActorTickEnabled(Radius < RadiusCm);
}
