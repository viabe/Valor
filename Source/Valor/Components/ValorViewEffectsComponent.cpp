#include "Components/ValorViewEffectsComponent.h"

#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "ValorCharacter.h"
#include "World/ValorAbilityVisuals.h"

UValorViewEffectsComponent::UValorViewEffectsComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void UValorViewEffectsComponent::AddDaze(float Seconds)
{
	DazeEndTime = FMath::Max(DazeEndTime, GetWorld()->GetTimeSeconds() + Seconds);
	SetComponentTickEnabled(true);
}

void UValorViewEffectsComponent::AddNearsight(float Seconds)
{
	NearsightEndTime = FMath::Max(NearsightEndTime, GetWorld()->GetTimeSeconds() + Seconds);
	SetComponentTickEnabled(true);
}

float UValorViewEffectsComponent::GetAlpha(double EndTime, float FadeSeconds) const
{
	return static_cast<float>(FMath::Clamp((EndTime - GetWorld()->GetTimeSeconds()) / FadeSeconds, 0.0, 1.0));
}

float UValorViewEffectsComponent::GetDazeAlpha() const
{
	return GetAlpha(DazeEndTime, 0.6f);
}

float UValorViewEffectsComponent::GetNearsightAlpha() const
{
	return GetAlpha(NearsightEndTime, 0.3f);
}

void UValorViewEffectsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// 죽으면(새 캐릭터로 바뀌면) 바로 끝낸다.
	const APlayerController* Controller = Cast<APlayerController>(GetOwner());
	const AValorCharacter* Character = Controller ? Cast<AValorCharacter>(Controller->GetPawn()) : nullptr;
	if (!Character || !Character->IsAlive())
	{
		DazeEndTime = NearsightEndTime = -1.0;
	}

	const float Daze = GetDazeAlpha();
	const float Nearsight = GetNearsightAlpha();
	Apply(Daze, Nearsight);
	if (Daze <= 0.0f && Nearsight <= 0.0f)
	{
		SetComponentTickEnabled(false);
	}
}

void UValorViewEffectsComponent::Apply(float Daze, float Nearsight)
{
	const APlayerController* Controller = Cast<APlayerController>(GetOwner());
	AValorCharacter* Character = Controller ? Cast<AValorCharacter>(Controller->GetPawn()) : nullptr;
	UCameraComponent* Camera = Character ? Character->GetFollowCamera() : nullptr;
	if (Camera)
	{
		FPostProcessSettings& Settings = Camera->PostProcessSettings;
		Settings.bOverride_SceneFringeIntensity = Daze > 0.0f;
		Settings.SceneFringeIntensity = 5.0f * Daze;
		Settings.bOverride_VignetteIntensity = Daze > 0.0f;
		Settings.VignetteIntensity = 0.4f + (1.6f * Daze);
		Settings.bOverride_ColorSaturation = Daze > 0.0f;
		Settings.ColorSaturation = FVector4(1.0f, 1.0f, 1.0f, 1.0f - (0.6f * Daze));
	}

	// 구는 캐릭터에 붙인다(컨트롤러는 숨겨진 액터라 거기 붙은 메시는 그려지지 않는다). 새 캐릭터면 다시 만든다.
	if (Nearsight > 0.0f && Camera && (!DarkSphere || DarkSphere->GetOwner() != Character))
	{
		DarkSphere = NewObject<UStaticMeshComponent>(Character, NAME_None, RF_Transient);
		DarkSphere->SetReverseCulling(true);
		DarkSphere->SetStaticMesh(ValorAbilityVisuals::GetShape(EValorAbilityShape::Sphere));
		DarkSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		DarkSphere->SetCastShadow(false);
		DarkSphere->RegisterComponent();
		ValorAbilityVisuals::ApplyColor(*DarkSphere, EValorAbilitySurface::Solid, FLinearColor(0.0f, 0.0f, 0.0f));
	}
	if (DarkSphere)
	{
		DarkSphere->SetVisibility(Nearsight > 0.0f && Camera != nullptr);
		if (Camera)
		{
			// 뒤집은 면(SetReverseCulling)이라 안에서 보인다. 걷힐 때는 구가 멀어지며 사라진다.
			const double Scale = NearsightRangeCm / 50.0 * (1.0 + ((1.0 - Nearsight) * 6.0));
			DarkSphere->SetWorldLocation(Camera->GetComponentLocation());
			DarkSphere->SetWorldScale3D(FVector(Scale));
		}
	}
}
