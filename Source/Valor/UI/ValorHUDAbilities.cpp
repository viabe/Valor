// 스킬 화면: 네 칸, 들고 있는 스킬의 조작 안내·충전 막대, 지도에서 자리 고르기, 되돌아올 자리.
#include "UI/ValorHUD.h"

#include "AbilitySystem/Abilities/ValorAgentAbility.h"
#include "Components/ValorAbilityCastComponent.h"
#include "Components/ValorViewEffectsComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Player/ValorPlayerController.h"
#include "Player/ValorPlayerState.h"
#include "Settings/ValorUserSettings.h"
#include "UI/ValorAbilityMap.h"
#include "UI/ValorHUDView.h"
#include "ValorCharacter.h"
#include "ValorMatchTypes.h"
#include "World/ValorAgentEffects.h"
#include "World/ValorSpikeSite.h"

namespace
{
	const FLinearColor AbilityHintColor(0.9f, 0.9f, 0.9f, 1.0f);
	const FLinearColor AbilityAccentColor(0.95f, 0.9f, 0.6f, 1.0f);
}

void AValorHUD::DrawAbilityBar(float CenterX, float UIScale)
{
	const AValorPlayerState* ValorPlayerState = PlayerOwner ? PlayerOwner->GetPlayerState<AValorPlayerState>() : nullptr;
	const UValorAgentDefinition* Agent = ValorPlayerState ? ValorPlayerState->GetAgent() : nullptr;
	if (!Agent || !GEngine)
	{
		return;
	}

	const AValorCharacter* Character = Cast<AValorCharacter>(PlayerOwner->GetPawn());
	const UValorAbilityCastComponent* CastComponent = Character ? Character->GetAbilityCastComponent() : nullptr;

	// 네 칸을 아래 가운데에 나란히: [키] 이름 / 충전(궁극기는 포인트/필요). 들고 있는 칸은 요원 색으로 밝다.
	const float BoxWidth = 150.0f * UIScale;
	const float BoxHeight = 46.0f * UIScale;
	const float Gap = 8.0f * UIScale;
	const float TotalWidth = (BoxWidth * ValorAbilityRules::SlotCount) + (Gap * (ValorAbilityRules::SlotCount - 1));
	const float Top = Canvas->ClipY - BoxHeight - (16.0f * UIScale);
	UFont* SmallFont = GEngine->GetSmallFont();

	for (int32 SlotIndex = 0; SlotIndex < ValorAbilityRules::SlotCount; ++SlotIndex)
	{
		const EValorAbilitySlot Slot = static_cast<EValorAbilitySlot>(SlotIndex);
		const FValorAbilitySlotConfig& Config = Agent->GetSlot(Slot);
		const bool bUltimate = Config.UltimatePointsRequired > 0;
		const int32 Charges = ValorPlayerState->GetAbilityCharges(Slot);
		const bool bReady = bUltimate ? ValorPlayerState->GetUltimatePoints() >= Config.UltimatePointsRequired : Charges > 0;
		const bool bHeld = CastComponent && CastComponent->IsHandBusy() && CastComponent->GetEffectiveState().Slot == Slot;
		const FValorAbilityRecharge* Recharge = CastComponent && CastComponent->GetRecharges().IsValidIndex(SlotIndex) ? &CastComponent->GetRecharges()[SlotIndex] : nullptr;
		float RechargeProgress = 0.0f;
		const FString Amount = ValorHUDText::GetAbilityAmount(Config, Charges, ValorPlayerState->GetUltimatePoints(), Recharge, CastComponent ? CastComponent->GetTime() : 0.0, RechargeProgress);

		const float X = CenterX - (TotalWidth * 0.5f) + (SlotIndex * (BoxWidth + Gap));
		const FLinearColor Background = bHeld ? FLinearColor(Agent->Color.R * 0.6f, Agent->Color.G * 0.6f, Agent->Color.B * 0.6f) : (bReady ? FLinearColor(0.1f, 0.45f, 0.4f, 1.0f) : FLinearColor::Black);
		DrawRect2D(Background, X, Top, BoxWidth, BoxHeight, bHeld ? 0.95f : (bReady ? 0.75f : 0.45f));
		const FLinearColor TextColor = bReady ? FLinearColor::White : FLinearColor(0.6f, 0.6f, 0.6f, 1.0f);
		DrawShadowedText(FString::Printf(TEXT("%s  %s"), *ValorHUDText::GetAbilityKeyLabel(Slot), *Config.DisplayName.ToString().ToUpper()), TextColor, X + (6.0f * UIScale), Top + (4.0f * UIScale), SmallFont, UIScale, 0.0f);
		DrawShadowedText(Amount, bReady ? AbilityAccentColor : TextColor, X + BoxWidth - (6.0f * UIScale), Top + BoxHeight - (20.0f * UIScale), SmallFont, UIScale, 1.0f);
	}
}

void AValorHUD::DrawHeldAbility(float CenterX, float CenterY, float UIScale)
{
	bAbilityMapVisible = false;
	const AValorCharacter* Character = PlayerOwner ? Cast<AValorCharacter>(PlayerOwner->GetPawn()) : nullptr;
	const UValorAbilityCastComponent* CastComponent = Character && Character->IsAlive() ? Character->GetAbilityCastComponent() : nullptr;
	const AValorPlayerState* ValorPlayerState = PlayerOwner ? PlayerOwner->GetPlayerState<AValorPlayerState>() : nullptr;
	const UValorAgentDefinition* Agent = ValorPlayerState ? ValorPlayerState->GetAgent() : nullptr;
	if (!GEngine || !CastComponent)
	{
		bAbilityMapCaptured = false;
		return;
	}

	// 되돌아올 자리: 남은 시간.
	if (const AValorFlameReturn* Marker = FindOwnReturn(*Character))
	{
		DrawShadowedText(FString::Printf(TEXT("RETURN IN %.1f"), Marker->GetRemainingSeconds()), FLinearColor(1.0f, 0.65f, 0.25f, 1.0f), CenterX, CenterY - (220.0f * UIScale), GEngine->GetMediumFont(), UIScale, 0.5f);
	}

	const UValorAgentAbility* Ability = CastComponent->IsHandBusy() ? CastComponent->GetActiveAbility() : nullptr;
	if (!Ability || !Agent)
	{
		bAbilityMapCaptured = false;
		return;
	}

	const FValorAbilityCastConfig& Config = Ability->GetCastConfig();
	const FValorAbilityHandState& State = CastComponent->GetEffectiveState();
	UFont* SmallFont = GEngine->GetSmallFont();
	// 스파이크 안내·체력 글자 위에 놓는다.
	float HintY = Canvas->ClipY - (185.0f * UIScale);
	const float BarWidth = 220.0f * UIScale;
	const float BarHeight = 8.0f * UIScale;
	auto DrawBar = [&](float Ratio, const FLinearColor& Color)
	{
		const float X = CenterX - (BarWidth * 0.5f);
		DrawRect2D(FLinearColor::Black, X, HintY - (18.0f * UIScale), BarWidth, BarHeight, 0.6f);
		DrawRect2D(Color, X, HintY - (18.0f * UIScale), BarWidth * FMath::Clamp(Ratio, 0.0f, 1.0f), BarHeight, 0.95f);
	};

	if (CastComponent->IsCasting())
	{
		// 오래 걸리는 시전만 막대로 보인다.
		if (Config.CastSeconds >= 0.7f)
		{
			DrawBar(static_cast<float>((CastComponent->GetTime() - State.StartTime) / Config.CastSeconds), Agent->Color);
			if (Config.bKeyCancelsCast)
			{
				DrawShadowedText(FString::Printf(TEXT("[%s] CANCEL"), *ValorHUDText::GetAbilityKeyLabel(State.Slot)), AbilityHintColor, CenterX, HintY, SmallFont, UIScale, 0.5f);
			}
		}
		return;
	}

	if (CastComponent->IsMapOpen())
	{
		DrawAbilityMap(*Character, *CastComponent, *Ability, *Agent, CenterX, CenterY, UIScale);
		HintY = static_cast<float>(AbilityMapView.ScreenMin.Y + AbilityMapView.ScreenSize) - (24.0f * UIScale);
	}
	else
	{
		bAbilityMapCaptured = false;
	}

	if (Config.Mode == EValorAbilityCastMode::Charge || Config.Mode == EValorAbilityCastMode::Distance)
	{
		DrawBar(CastComponent->GetLocalAmount(), Agent->Color);
		DrawShadowedText(FString::Printf(TEXT("%.0fm"), Config.GetRange(CastComponent->GetLocalAmount()) / 100.0f), AbilityAccentColor, CenterX + (BarWidth * 0.5f) + (8.0f * UIScale), HintY - (24.0f * UIScale), SmallFont, UIScale, 0.0f);
	}

	// 효과가 생길 자리. 벽 너머는 미리보기 도형이 벽에 가려 보이지 않으므로 화면 위에 표시를 겹친다(못 쓰는 자리는 빨강).
	if (const FValorAbilityPreview* Preview = CastComponent->GetPreview())
	{
		const FVector Screen = Project(Preview->Location);
		if (Screen.Z > 0.0f)
		{
			const FLinearColor MarkerColor = Preview->bValid ? Agent->Color : FLinearColor(1.0f, 0.2f, 0.2f);
			const float Size = 9.0f * UIScale;
			DrawLine(Screen.X, Screen.Y - Size, Screen.X + Size, Screen.Y, MarkerColor, 2.5f * UIScale);
			DrawLine(Screen.X + Size, Screen.Y, Screen.X, Screen.Y + Size, MarkerColor, 2.5f * UIScale);
			DrawLine(Screen.X, Screen.Y + Size, Screen.X - Size, Screen.Y, MarkerColor, 2.5f * UIScale);
			DrawLine(Screen.X - Size, Screen.Y, Screen.X, Screen.Y - Size, MarkerColor, 2.5f * UIScale);
			const double Meters = FVector::Dist(Preview->Location, Character->GetPawnViewLocation()) / 100.0;
			DrawShadowedText(FString::Printf(TEXT("%.0fm"), Meters), MarkerColor, Screen.X, Screen.Y + Size + (4.0f * UIScale), SmallFont, UIScale, 0.5f);
		}
	}

	// 조작 안내 한 줄.
	FString Hints;
	auto AddHint = [&Hints](const FString& Key, const FString& Action)
	{
		if (!Action.IsEmpty())
		{
			Hints += FString::Printf(TEXT("%s[%s] %s"), Hints.IsEmpty() ? TEXT("") : TEXT("     "), *Key, *Action);
		}
	};
	AddHint(TEXT("LMB"), Config.PrimaryHint);
	AddHint(TEXT("RMB"), Config.AlternateHint);
	AddHint(ValorHUDText::GetAbilityKeyLabel(State.Slot), Config.Mode == EValorAbilityCastMode::Distance ? TEXT("CAST") : TEXT("PUT AWAY"));
	DrawShadowedText(Hints, CastComponent->IsReadyToCast() ? AbilityHintColor : FLinearColor(0.55f, 0.55f, 0.55f, 1.0f), CenterX, HintY, SmallFont, UIScale, 0.5f);
}

void AValorHUD::DrawAbilityMap(const AValorCharacter& Character, const UValorAbilityCastComponent& CastComponent, const UValorAgentAbility& Ability,
	const UValorAgentDefinition& Agent, float CenterX, float CenterY, float UIScale)
{
	const float Size = FMath::Min(Canvas->ClipY * 0.74f, Canvas->ClipX * 0.6f);
	FValorAbilityMapView& View = AbilityMapView;
	View.ScreenSize = Size;
	View.ScreenMin = FVector2D(CenterX - (Size * 0.5f), CenterY - (Size * 0.55f));

	// 맵 미니맵 그림이 있으면(발로란트처럼) 그 그림 전체를 펼친다. 그림은 위가 +X, 오른쪽이 +Y라 스킬 지도와 방향이 같다.
	// 없으면 예전처럼 위에서 한 번 찍는다.
	const FValorMinimapMapInfo* MapInfo = RefreshMinimapMap();
	const bool bUseMinimapImage = MapInfo && MinimapTexture && MapInfo->XMultiplier > 0.0 && MapInfo->YMultiplier < 0.0
		&& FMath::IsNearlyEqual(MapInfo->XMultiplier, -MapInfo->YMultiplier, MapInfo->XMultiplier * 1.0e-3);
	if (bUseMinimapImage)
	{
		View.WorldCenter = MapInfo->MapToWorld(FVector2D(0.5, 0.5));
		View.WorldHalfExtent = MapInfo->GetMapUnitCentimeters() * 0.5;
	}
	else
	{
		if (!AbilityMap)
		{
			AbilityMap = NewObject<UValorAbilityMapComponent>(this);
			AbilityMap->RegisterComponent();
		}
		if (!bAbilityMapCaptured)
		{
			bAbilityMapCaptured = true;
			AbilityMap->Refresh(Character.GetActorLocation());
		}
		View.WorldCenter = AbilityMap->GetCenter();
		View.WorldHalfExtent = AbilityMap->GetHalfExtent();
	}
	bAbilityMapVisible = true;

	const float Border = 3.0f * UIScale;
	DrawRect2D(Agent.Color, View.ScreenMin.X - Border, View.ScreenMin.Y - Border, Size + (Border * 2.0f), Size + (Border * 2.0f), 0.9f);
	DrawRect2D(FLinearColor(0.02f, 0.02f, 0.03f), View.ScreenMin.X, View.ScreenMin.Y, Size, Size, 1.0f);
	if (bUseMinimapImage)
	{
		DrawTexture(MinimapTexture, View.ScreenMin.X, View.ScreenMin.Y, Size, Size, 0.0f, 0.0f, 1.0f, 1.0f, FLinearColor(1.0f, 1.0f, 1.0f, 0.9f), BLEND_Translucent);
	}
	else if (UTextureRenderTarget2D* Texture = AbilityMap->GetTexture())
	{
		DrawTexture(Texture, View.ScreenMin.X, View.ScreenMin.Y, Size, Size, 0.0f, 0.0f, 1.0f, 1.0f, FLinearColor(0.75f, 0.75f, 0.75f), BLEND_Opaque);
	}

	auto DrawRing = [this, &View](const FVector2D& World, float RadiusCm, const FLinearColor& Color, float Thickness)
	{
		constexpr int32 Segments = 40;
		FVector2D Previous = View.WorldToScreen(World + FVector2D(RadiusCm, 0.0));
		for (int32 Index = 1; Index <= Segments; ++Index)
		{
			const double Angle = 2.0 * UE_DOUBLE_PI * Index / Segments;
			const FVector2D Next = View.WorldToScreen(World + (FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * RadiusCm));
			// 지도 밖으로 나가는 부분은 그리지 않는다.
			FVector2D Unused;
			if (View.ScreenToWorld(Previous, Unused) && View.ScreenToWorld(Next, Unused))
			{
				DrawLine(Previous.X, Previous.Y, Next.X, Next.Y, Color, Thickness);
			}
			Previous = Next;
		}
	};
	UFont* SmallFont = GEngine->GetSmallFont();
	auto DrawDot = [&](const FVector2D& World, const FLinearColor& Color, float DotSize, const FString& Label)
	{
		const FVector2D Screen = View.WorldToScreen(World);
		DrawRect2D(Color, Screen.X - (DotSize * 0.5f), Screen.Y - (DotSize * 0.5f), DotSize, DotSize, 1.0f);
		if (!Label.IsEmpty())
		{
			DrawShadowedText(Label, FLinearColor::White, Screen.X, Screen.Y + DotSize, SmallFont, UIScale, 0.5f);
		}
	};

	for (TActorIterator<AValorSpikeSite> It(GetWorld()); It; ++It)
	{
		DrawDot(FVector2D(It->GetActorLocation()), FLinearColor(0.95f, 0.8f, 0.3f), 8.0f * UIScale, It->GetSiteName().ToString());
	}
	const EValorTeam LocalTeam = ValorTeams::GetTeamOf(&Character);
	for (TActorIterator<AValorCharacter> It(GetWorld()); It; ++It)
	{
		if (*It != &Character && It->IsAlive() && LocalTeam != EValorTeam::None && ValorTeams::GetTeamOf(*It) == LocalTeam)
		{
			DrawDot(FVector2D(It->GetActorLocation()), FLinearColor(0.3f, 0.7f, 1.0f), 7.0f * UIScale, FString());
		}
	}

	// 나: 점과 바라보는 방향.
	const FVector2D Me(Character.GetActorLocation());
	const FVector2D MeScreen = View.WorldToScreen(Me);
	const FVector2D Facing(FRotator(0.0, Character.GetViewRotation().Yaw, 0.0).Vector());
	DrawLine(MeScreen.X, MeScreen.Y, MeScreen.X + (Facing.Y * 18.0 * UIScale), MeScreen.Y - (Facing.X * 18.0 * UIScale), FLinearColor::White, 2.0f * UIScale);
	DrawDot(Me, FLinearColor(0.35f, 0.95f, 0.8f), 9.0f * UIScale, FString());

	const FValorAbilityCastConfig& Config = Ability.GetCastConfig();
	if (Config.MaxRangeCm > 0.0f)
	{
		DrawRing(Me, Config.MaxRangeCm, FLinearColor(1.0f, 1.0f, 1.0f, 0.5f), 1.0f);
	}
	for (const FVector2D& Point : CastComponent.GetMapPoints())
	{
		DrawRing(Point, Config.PreviewRadiusCm, Agent.Color, 3.0f * UIScale);
	}
	FVector2D Cursor;
	const AValorPlayerController* ValorController = Cast<AValorPlayerController>(PlayerOwner);
	if (ValorController && ValorController->GetAbilityMapCursor(Cursor))
	{
		DrawRing(Cursor, Config.PreviewRadiusCm, CastComponent.CanUseMapPoint(Cursor) ? FLinearColor::White : FLinearColor(1.0f, 0.2f, 0.2f), 2.0f * UIScale);
	}

	FString Title = Agent.GetSlot(CastComponent.GetEffectiveState().Slot).DisplayName.ToString().ToUpper();
	if (Config.MaxMapPoints > 1)
	{
		Title += FString::Printf(TEXT("   %d SET"), CastComponent.GetMapPoints().Num());
	}
	DrawShadowedText(Title, AbilityAccentColor, CenterX, View.ScreenMin.Y + (8.0f * UIScale), GEngine->GetMediumFont(), UIScale, 0.5f);
}

const AValorFlameReturn* AValorHUD::FindOwnReturn(const AValorCharacter& Character) const
{
	for (TActorIterator<AValorFlameReturn> It(GetWorld()); It; ++It)
	{
		if (It->GetInstigator() == &Character)
		{
			return *It;
		}
	}
	return nullptr;
}
