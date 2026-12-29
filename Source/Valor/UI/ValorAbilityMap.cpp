#include "UI/ValorAbilityMap.h"

#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "ValorCharacter.h"
#include "World/ValorAbilityActor.h"
#include "World/ValorSpikeSite.h"

FVector2D FValorAbilityMapView::WorldToScreen(const FVector2D& World) const
{
	const FVector2D Relative = (World - WorldCenter) / (WorldHalfExtent * 2.0);
	return ScreenMin + (FVector2D(0.5 + Relative.Y, 0.5 - Relative.X) * ScreenSize);
}

bool FValorAbilityMapView::ScreenToWorld(const FVector2D& Screen, FVector2D& OutWorld) const
{
	const FVector2D Ratio = (Screen - ScreenMin) / ScreenSize;
	OutWorld = WorldCenter + (FVector2D(0.5 - Ratio.Y, Ratio.X - 0.5) * WorldHalfExtent * 2.0);
	return Ratio.X >= 0.0 && Ratio.X <= 1.0 && Ratio.Y >= 0.0 && Ratio.Y <= 1.0;
}

void UValorAbilityMapComponent::Refresh(const FVector& ViewerLocation)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	FBox Bounds(ForceInit);
	Bounds += ViewerLocation;
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		Bounds += It->GetActorLocation();
	}
	for (TActorIterator<AValorSpikeSite> It(World); It; ++It)
	{
		Bounds += It->GetActorLocation();
	}
	constexpr double MarginCm = 1800.0;
	constexpr double MinHalfExtentCm = 3500.0;
	Center = FVector2D(Bounds.GetCenter());
	HalfExtent = FMath::Max(MinHalfExtentCm, FMath::Max(Bounds.GetExtent().X, Bounds.GetExtent().Y) + MarginCm);

	if (!Texture)
	{
		Texture = NewObject<UTextureRenderTarget2D>(this);
		Texture->ClearColor = FLinearColor(0.02f, 0.02f, 0.03f);
		Texture->InitCustomFormat(1024, 1024, PF_B8G8R8A8, false);
		Texture->UpdateResourceImmediate(true);

		Capture = NewObject<USceneCaptureComponent2D>(GetOwner());
		Capture->bCaptureEveryFrame = false;
		Capture->bCaptureOnMovement = false;
		Capture->bAlwaysPersistRenderingState = false;
		Capture->ProjectionType = ECameraProjectionMode::Orthographic;
		// 조명과 상관없이 보이게 재질 색만 찍는다.
		Capture->CaptureSource = SCS_BaseColor;
		Capture->TextureTarget = Texture;
		Capture->ShowFlags.SetFog(false);
		Capture->ShowFlags.SetAtmosphere(false);
		Capture->RegisterComponent();
	}

	Capture->HiddenActors.Reset();
	for (TActorIterator<AValorCharacter> It(World); It; ++It)
	{
		Capture->HiddenActors.Add(*It);
	}
	for (TActorIterator<AValorAbilityActor> It(World); It; ++It)
	{
		Capture->HiddenActors.Add(*It);
	}
	Capture->OrthoWidth = static_cast<float>(HalfExtent * 2.0);
	Capture->SetWorldLocationAndRotation(FVector(Center, Bounds.Max.Z + 400.0), FRotator(-90.0, 0.0, 0.0));
	Capture->CaptureScene();
}
