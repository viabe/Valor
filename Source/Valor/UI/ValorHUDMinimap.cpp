// 미니맵(AValorHUD의 일부). 화면 왼쪽 위에 맵 그림을 놓고 나·아군·보이는 적·스파이크·연막·핑을 그린다. Docs/Minimap.md.
//
// 모양은 발로란트 미니맵을 따른다: 왼쪽 위 정사각형, 돌아가는 지도(ROTATE) 또는 고정(FIXED), 얼굴 아이콘 + 테두리 색(나 노랑, 아군 청록, 적 빨강),
//   보는 방향 화살표와 시야 원뿔, 사이트 글자와 구역 이름, 지금 있는 구역 이름.
// 적 표시: 나나 산 아군의 시야(앞 60도 안, 벽·연막에 안 가림)에 있거나 정찰에 드러난 적. 시야에서 사라지면 마지막 자리에 잠깐 흐리게 남는다.
//   모든 클라가 적 캐릭터를 이미 받고 있으므로 각 클라가 직접 계산한다(서버 비용 없음). 트레이드오프: 화면 표시일 뿐 정보가 서버에서 막히지는 않는다.
// 그림이 없는 맵(테스트 맵 등)에서는 그리지 않는다.

#include "UI/ValorHUD.h"

#include "AbilitySystem/ValorAgentTypes.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Player/ValorPlayerController.h"
#include "Player/ValorPlayerState.h"
#include "Settings/ValorUserSettings.h"
#include "Social/ValorChatTypes.h"
#include "Social/ValorPingSight.h"
#include "UI/ValorMinimap.h"
#include "ValorCharacter.h"
#include "ValorGameState.h"
#include "World/ValorSmokeCloud.h"
#include "World/ValorSpike.h"
#include "World/ValorSpikeSite.h"

static TAutoConsoleVariable<int32> CVarValorMinimap(TEXT("Valor.HUD.Minimap"), 1, TEXT("미니맵을 그린다(0 끔)."), ECVF_Default);

namespace ValorMinimapDraw
{
	// 색(sRGB). 발로란트 미니맵의 나·아군·적 테두리 색에 맞춘 값.
	const FLinearColor SelfColor = FLinearColor(FColor(240, 232, 110));
	const FLinearColor AllyColor = FLinearColor(FColor(79, 215, 182));
	const FLinearColor EnemyColor = FLinearColor(FColor(240, 70, 85));
	const FLinearColor DeadColor = FLinearColor(FColor(150, 150, 150));
	const FLinearColor IconFill = FLinearColor(FColor(22, 26, 30));
	const FLinearColor SpikeColor = FLinearColor(FColor(255, 90, 60));
	const FLinearColor DangerColor = FLinearColor(FColor(255, 160, 40));

	// 지도 그림 투명도, 뒤판 투명도.
	constexpr float MapOpacity = 0.85f;
	constexpr float BackgroundOpacity = 0.55f;

	// 1080p 기준 픽셀.
	constexpr double IconRadius = 12.0;
	constexpr double ConeRadius = 52.0;
	// 발로란트 시야 103도(수평)의 절반.
	constexpr double ConeHalfAngle = 51.5;

	// 적이 보이는지 다시 보는 간격(초), 시야에서 사라진 적이 흐리게 남는 시간(초, 추정).
	constexpr double VisionInterval = 0.1;
	constexpr double LastKnownSeconds = 2.0;
	// 아군 시야로 적을 보는 각도(앞 ± 도).
	constexpr double TeamVisionHalfAngle = 60.0;

	// 큰 지도: 화면 짧은 변에서 차지하는 비율(위 점수·아래 스킬 칸과 겹치지 않게), 뒤 화면 어둡게, 글자 배율(추정).
	constexpr double BigMapScreenFraction = 0.76;
	constexpr float BigMapDimOpacity = 0.45f;
	constexpr float BigMapLabelScale = 1.3f;
}

void AValorHUD::DrawMinimapPolygon(TArray<ValorMinimap::FVertex> Polygon, UTexture* Texture, bool bClip)
{
	if (bClip)
	{
		ValorMinimap::ClipToRect(Polygon, MinimapView.ScreenMin, MinimapView.ScreenMin + FVector2D(MinimapView.ScreenSize));
	}
	if (Polygon.Num() < 3 || !Canvas)
	{
		return;
	}
	TArray<FCanvasUVTri> Triangles;
	Triangles.Reserve(Polygon.Num() - 2);
	for (int32 Index = 1; Index + 1 < Polygon.Num(); ++Index)
	{
		FCanvasUVTri Triangle;
		Triangle.V0_Pos = Polygon[0].Position;
		Triangle.V0_UV = Polygon[0].UV;
		Triangle.V0_Color = Polygon[0].Color;
		Triangle.V1_Pos = Polygon[Index].Position;
		Triangle.V1_UV = Polygon[Index].UV;
		Triangle.V1_Color = Polygon[Index].Color;
		Triangle.V2_Pos = Polygon[Index + 1].Position;
		Triangle.V2_UV = Polygon[Index + 1].UV;
		Triangle.V2_Color = Polygon[Index + 1].Color;
		Triangles.Add(Triangle);
	}
	const FTexture* Resource = Texture && Texture->GetResource() ? Texture->GetResource() : GWhiteTexture;
	FCanvasTriangleItem Item(Triangles, Resource);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void AValorHUD::DrawMinimapIcon(const FVector2D& Center, double Radius, const FLinearColor& RingColor, const UValorAgentDefinition* Agent, const FVector2D* Facing,
	float Alpha, const TCHAR* OverrideLetter)
{
	using namespace ValorMinimap;
	const double Scale = Radius / ValorMinimapDraw::IconRadius;
	FLinearColor Ring = RingColor;
	Ring.A *= Alpha;

	// 보는 방향 화살표(테두리 밖 작은 삼각형).
	if (Facing)
	{
		const FVector2D Side(-Facing->Y, Facing->X);
		DrawMinimapPolygon({{Center + *Facing * (Radius + 6.0 * Scale), FVector2D::ZeroVector, Ring},
			{Center + *Facing * (Radius - 1.0 * Scale) + Side * (5.0 * Scale), FVector2D::ZeroVector, Ring},
			{Center + *Facing * (Radius - 1.0 * Scale) - Side * (5.0 * Scale), FVector2D::ZeroVector, Ring}}, nullptr, true);
	}

	DrawMinimapPolygon(MakeCircle(Center, Radius, Ring), nullptr, true);
	FLinearColor Fill = ValorMinimapDraw::IconFill;
	Fill.A = 0.95f * Alpha;
	const double InnerRadius = Radius - FMath::Max(2.0, 2.0 * Scale);
	DrawMinimapPolygon(MakeCircle(Center, InnerRadius, Fill), nullptr, true);

	// 얼굴 그림이 있으면 동그랗게, 없으면 이름 첫 글자.
	UTexture2D* Icon = nullptr;
	if (Agent && !Agent->MinimapIcon.IsNull())
	{
		Icon = Agent->MinimapIcon.LoadSynchronous();
		if (Icon)
		{
			MinimapIconCache.AddUnique(Icon);
		}
	}
	if (Icon && !OverrideLetter)
	{
		DrawMinimapPolygon(MakeCircle(Center, InnerRadius, FLinearColor(1.0f, 1.0f, 1.0f, Alpha)), Icon, true);
	}
	else if (GEngine && MinimapView.Contains(Center, Radius * 0.5))
	{
		FString Letter = OverrideLetter ? FString(OverrideLetter) : (Agent ? Agent->DisplayName.ToString().Left(1).ToUpper() : FString());
		if (!Letter.IsEmpty())
		{
			FLinearColor TextColor = Agent && !OverrideLetter ? Agent->Color : Ring;
			TextColor.A = Alpha;
			UFont* Font = GEngine->GetSmallFont();
			const float LabelScale = static_cast<float>(Scale) * 1.05f;
			float Width = 0.0f;
			float Height = 0.0f;
			Canvas->StrLen(Font, Letter, Width, Height);
			FCanvasTextItem Text(FVector2D(Center.X - Width * LabelScale * 0.5f, Center.Y - Height * LabelScale * 0.5f), FText::FromString(Letter), Font, TextColor);
			Text.Scale = FVector2D(LabelScale, LabelScale);
			Canvas->DrawItem(Text);
		}
	}
}

void AValorHUD::DrawMinimapText(const FString& Text, const FVector2D& Center, const FLinearColor& Color, float Scale, bool bClipToMap)
{
	if (!GEngine || !Canvas || Text.IsEmpty())
	{
		return;
	}
	UFont* Font = GEngine->GetSmallFont();
	float Width = 0.0f;
	float Height = 0.0f;
	Canvas->StrLen(Font, Text, Width, Height);
	Width *= Scale;
	Height *= Scale;
	const FVector2D TopLeft(Center.X - Width * 0.5, Center.Y - Height * 0.5);
	// 글자는 자를 수 없으니 사각형을 넘으면 그리지 않는다.
	if (bClipToMap && (!MinimapView.Contains(TopLeft) || !MinimapView.Contains(TopLeft + FVector2D(Width, Height))))
	{
		return;
	}
	FCanvasTextItem Item(TopLeft, FText::FromString(Text), Font, Color);
	Item.Scale = FVector2D(Scale, Scale);
	Item.bOutlined = true;
	Item.OutlineColor = FLinearColor(0.0f, 0.0f, 0.0f, Color.A * 0.8f);
	Canvas->DrawItem(Item);
}

void AValorHUD::UpdateMinimapVision(const UWorld& World, EValorTeam LocalTeam, const AValorCharacter* LocalCharacter)
{
	const double Now = World.GetTimeSeconds();
	if (Now < NextMinimapVisionTime)
	{
		return;
	}
	NextMinimapVisionTime = Now + ValorMinimapDraw::VisionInterval;

	// 보는 사람: 나와 산 아군(팀이 없으면 나만).
	TArray<const AValorCharacter*> Viewers;
	TArray<const AValorCharacter*> Enemies;
	for (TActorIterator<AValorCharacter> It(&World); It; ++It)
	{
		const AValorCharacter* Character = *It;
		const AValorPlayerState* State = Character->GetPlayerState<AValorPlayerState>();
		const EValorTeam Team = State ? State->GetTeam() : EValorTeam::None;
		const bool bSelf = Character == LocalCharacter;
		const bool bAlly = bSelf || (LocalTeam != EValorTeam::None && Team == LocalTeam);
		if (bAlly)
		{
			if (Character->IsAlive())
			{
				Viewers.Add(Character);
			}
		}
		else if (Character->IsAlive())
		{
			Enemies.Add(Character);
		}
	}

	for (const AValorCharacter* Enemy : Enemies)
	{
		bool bSeen = LocalTeam != EValorTeam::None && Enemy->IsRevealedTo(LocalTeam);
		for (int32 Index = 0; !bSeen && Index < Viewers.Num(); ++Index)
		{
			const AValorCharacter* Viewer = Viewers[Index];
			const FVector Eye = Viewer->GetPawnViewLocation();
			const FVector ToEnemy = (Enemy->GetActorLocation() - Eye).GetSafeNormal2D();
			const FVector Forward = FRotator(0.0, Viewer->GetBaseAimRotation().Yaw, 0.0).Vector();
			if (FVector::DotProduct(Forward, ToEnemy) < FMath::Cos(FMath::DegreesToRadians(ValorMinimapDraw::TeamVisionHalfAngle)))
			{
				continue;
			}
			bSeen = ValorPingSight::IsCharacterVisible(World, Eye, *Enemy);
		}
		if (bSeen)
		{
			FMinimapEnemyMark& Mark = MinimapEnemyMarks.FindOrAdd(Enemy);
			Mark.Location = FVector2D(Enemy->GetActorLocation());
			Mark.Yaw = Enemy->GetBaseAimRotation().Yaw;
			Mark.LastSeenTime = Now;
		}
	}

	// 오래됐거나 사라진 표시는 지운다.
	for (auto It = MinimapEnemyMarks.CreateIterator(); It; ++It)
	{
		const AValorCharacter* Enemy = Cast<AValorCharacter>(It.Key().Get());
		if (!Enemy || !Enemy->IsAlive() || Now - It.Value().LastSeenTime > ValorMinimapDraw::LastKnownSeconds)
		{
			It.RemoveCurrent();
		}
	}
}

const FValorMinimapMapInfo* AValorHUD::RefreshMinimapMap()
{
	// 맵이 바뀌면 다시 찾는다.
	const UWorld* World = GetWorld();
	const FString LevelName = World ? ValorMinimap::GetLevelName(*World) : FString();
	if (LevelName != MinimapLevelName)
	{
		MinimapLevelName = LevelName;
		MinimapInfo = ValorMinimap::FindMap(LevelName);
		MinimapTexture = MinimapInfo ? Cast<UTexture2D>(MinimapInfo->Texture.TryLoad()) : nullptr;
		MinimapEnemyMarks.Reset();
	}
	return MinimapInfo;
}

void AValorHUD::DrawMinimap(float UIScale)
{
	using namespace ValorMinimap;
	using namespace ValorMinimapDraw;

	bMinimapVisible = false;
	bBigMapOpen = false;
	MinimapBottom = 0.0f;
	UWorld* World = GetWorld();
	const AValorPlayerController* ValorController = Cast<AValorPlayerController>(PlayerOwner);
	if (!World || !Canvas || !ValorController || !PlayerOwner->PlayerCameraManager || CVarValorMinimap.GetValueOnGameThread() == 0)
	{
		return;
	}
	// 요원 선택 창·스킬 지도가 열려 있으면 숨긴다.
	if (ValorController->IsAgentSelectOpen() || bAbilityMapVisible)
	{
		return;
	}

	if (!RefreshMinimapMap() || !MinimapTexture)
	{
		return;
	}
	const FValorMinimapMapInfo& Info = *MinimapInfo;

	const FValorMinimapSettings& Settings = UValorUserSettings::Get().GetMinimap();
	const AValorGameState* ValorGameState = World->GetGameState<AValorGameState>();
	const AValorPlayerState* LocalState = PlayerOwner->GetPlayerState<AValorPlayerState>();
	const EValorTeam LocalTeam = LocalState ? LocalState->GetTeam() : EValorTeam::None;
	const bool bLocalAttacker = ValorGameState && LocalTeam != EValorTeam::None && LocalTeam == ValorGameState->GetAttackingTeam();
	const AValorCharacter* LocalCharacter = Cast<AValorCharacter>(PlayerOwner->GetPawn());

	// 보는 자리(죽어서 관전 중이면 보고 있는 사람)와 방향.
	const FVector CameraLocation = PlayerOwner->PlayerCameraManager->GetCameraLocation();
	const double CameraYaw = PlayerOwner->PlayerCameraManager->GetCameraRotation().Yaw;
	const AActor* ViewTarget = PlayerOwner->PlayerCameraManager->GetViewTarget();
	const FVector2D ViewerWorld = ViewTarget ? FVector2D(ViewTarget->GetActorLocation()) : FVector2D(CameraLocation);

	const double S = UIScale;
	double Size = BaseScreenSize * Settings.Size * S;
	FVector2D ScreenMin(ScreenMargin * S, ScreenMargin * S);
	MinimapView = MakeView(Settings, Info, ViewerWorld, CameraYaw, bLocalAttacker, ScreenMin, Size);
	bMinimapVisible = true;
	// 왼쪽 패널 자리는 큰 지도를 열어도 작은 미니맵 기준으로 둔다(키를 누를 때마다 패널이 움직이지 않게).
	MinimapBottom = static_cast<float>(ScreenMin.Y + Size);

	// 큰 지도: 지도 키를 누르고 있는 동안 화면 가운데에 맵 전체(작은 미니맵 대신). 방향은 고정(BASED ON SIDE면 우리 스폰이 아래).
	bBigMapOpen = ShouldShowBigMap();
	if (bBigMapOpen)
	{
		Size = FMath::Min(Canvas->ClipX, Canvas->ClipY) * BigMapScreenFraction;
		ScreenMin = FVector2D((Canvas->ClipX - Size) * 0.5, (Canvas->ClipY - Size) * 0.5);
		MinimapView = MakeBigMapView(Settings, Info, bLocalAttacker, ScreenMin, Size);
		DrawRect2D(FLinearColor::Black, 0.0f, 0.0f, Canvas->ClipX, Canvas->ClipY, BigMapDimOpacity);
	}

	// 뒤판과 지도 그림.
	DrawRect2D(FLinearColor::Black, ScreenMin.X, ScreenMin.Y, Size, Size, BackgroundOpacity);
	DrawMinimapPolygon(MakeMapQuad(MinimapView, FLinearColor(1.0f, 1.0f, 1.0f, MapOpacity)), MinimapTexture, true);

	const float LabelScale = static_cast<float>(FMath::Max(S, 0.75)) * 0.85f * (bBigMapOpen ? BigMapLabelScale : 1.0f);

	// 구역 이름(사이트는 아래 글자로).
	if (Settings.bShowRegionNames)
	{
		for (const FValorMinimapCallout& Callout : Info.Callouts)
		{
			if (Callout.Region != TEXT("Site"))
			{
				DrawMinimapText(Callout.GetLabel(), MinimapView.WorldToScreen(Info, Callout.Location), FLinearColor(0.85f, 0.88f, 0.9f, 0.65f), LabelScale * 0.75f, true);
			}
		}
	}

	// 사이트 글자.
	for (TActorIterator<AValorSpikeSite> It(World); It; ++It)
	{
		DrawMinimapText(It->GetSiteName().ToString(), MinimapView.WorldToScreen(Info, FVector2D(It->GetActorLocation())), FLinearColor(1.0f, 1.0f, 1.0f, 0.9f), LabelScale * 2.0f, true);
	}

	// 연막: 반경 그대로의 원(쓴 팀 색 테두리).
	for (TActorIterator<AValorSmokeCloud> It(World); It; ++It)
	{
		const double Radius = MinimapView.WorldLengthToScreen(Info, It->GetRadius());
		if (Radius < 1.0)
		{
			continue;
		}
		const FVector2D Center = MinimapView.WorldToScreen(Info, FVector2D(It->GetActorLocation()));
		const bool bAllySmoke = LocalTeam != EValorTeam::None && It->GetOwnerTeam() == LocalTeam;
		FLinearColor Edge = bAllySmoke ? AllyColor : EnemyColor;
		Edge.A = 0.8f;
		DrawMinimapPolygon(MakeCircle(Center, Radius, Edge, 28), nullptr, true);
		DrawMinimapPolygon(MakeCircle(Center, FMath::Max(Radius - 1.5 * S, 0.5), FLinearColor(0.55f, 0.57f, 0.6f, 0.85f), 28), nullptr, true);
	}

	// 스파이크: 설치되면 모두에게, 떨어지면 공격 팀에게. 아군이 들고 있으면 그 아이콘 옆에 작게.
	const AValorSpike* Spike = AValorSpike::FindSpike(World);
	const AValorCharacter* SpikeCarrier = nullptr;
	if (Spike)
	{
		const EValorSpikeState SpikeState = Spike->GetState();
		if (SpikeState == EValorSpikeState::Planted || (SpikeState == EValorSpikeState::Dropped && bLocalAttacker))
		{
			const FVector2D Center = MinimapView.WorldToScreen(Info, FVector2D(Spike->GetActorLocation()));
			const double Pulse = SpikeState == EValorSpikeState::Planted ? 1.0 + 0.15 * FMath::Sin(World->GetTimeSeconds() * 6.0) : 1.0;
			DrawMinimapPolygon(MakeCircle(Center, 9.0 * S * Pulse, FLinearColor::White, 4), nullptr, true);
			DrawMinimapPolygon(MakeCircle(Center, 7.0 * S * Pulse, SpikeColor, 4), nullptr, true);
		}
		else if (SpikeState == EValorSpikeState::Carried && bLocalAttacker)
		{
			SpikeCarrier = Spike->GetCarrier();
		}
	}

	// 사람: 시야 원뿔을 먼저(아이콘이 위에 오게), 그다음 아이콘.
	UpdateMinimapVision(*World, LocalTeam, LocalCharacter);
	struct FIconDraw
	{
		FVector2D Center;
		FVector2D Facing;
		FLinearColor Color;
		const UValorAgentDefinition* Agent = nullptr;
		bool bDead = false;
		bool bSelf = false;
		bool bSpike = false;
		float Alpha = 1.0f;
		bool bLastKnown = false;
		bool bEnemy = false;
	};
	TArray<FIconDraw> Icons;
	const double Now = World->GetTimeSeconds();
	for (TActorIterator<AValorCharacter> It(World); It; ++It)
	{
		const AValorCharacter* Character = *It;
		const AValorPlayerState* State = Character->GetPlayerState<AValorPlayerState>();
		const bool bSelf = Character == LocalCharacter;
		const bool bAlly = !bSelf && LocalTeam != EValorTeam::None && State && State->GetTeam() == LocalTeam;
		FIconDraw Icon;
		Icon.Agent = State ? State->GetAgent() : nullptr;
		Icon.bSelf = bSelf;
		Icon.bDead = !Character->IsAlive();
		if (bSelf || bAlly)
		{
			// 내가 살아서 직접 보고 있으면 카메라 방향(가장 최신), 아니면 캐릭터의 조준 방향.
			const double Yaw = bSelf && !Icon.bDead && ViewTarget == Character ? CameraYaw : Character->GetBaseAimRotation().Yaw;
			Icon.Center = MinimapView.WorldToScreen(Info, FVector2D(Character->GetActorLocation()));
			Icon.Facing = MinimapView.YawToScreenDirection(Info, Yaw);
			Icon.Color = Icon.bDead ? DeadColor : (bSelf ? SelfColor : AllyColor);
			Icon.bSpike = Character == SpikeCarrier;
		}
		else
		{
			const FMinimapEnemyMark* Mark = MinimapEnemyMarks.Find(Character);
			if (!Mark || Icon.bDead)
			{
				continue;
			}
			const double Age = Now - Mark->LastSeenTime;
			Icon.bLastKnown = Age > ValorMinimapDraw::VisionInterval * 2.0;
			Icon.Center = MinimapView.WorldToScreen(Info, Icon.bLastKnown ? Mark->Location : FVector2D(Character->GetActorLocation()));
			Icon.Facing = MinimapView.YawToScreenDirection(Info, Icon.bLastKnown ? Mark->Yaw : Character->GetBaseAimRotation().Yaw);
			Icon.Color = EnemyColor;
			Icon.bEnemy = true;
			Icon.Alpha = Icon.bLastKnown ? static_cast<float>(FMath::Clamp(1.0 - Age / ValorMinimapDraw::LastKnownSeconds, 0.0, 1.0)) * 0.7f : 1.0f;
		}
		Icons.Add(Icon);
	}

	if (Settings.bVisionCones)
	{
		for (const FIconDraw& Icon : Icons)
		{
			if (Icon.bDead || Icon.bEnemy)
			{
				continue;
			}
			const FLinearColor Apex(1.0f, 1.0f, 1.0f, Icon.bSelf ? 0.5f : 0.35f);
			const FLinearColor Edge(1.0f, 1.0f, 1.0f, 0.0f);
			DrawMinimapPolygon(MakeCone(Icon.Center, Icon.Facing, ConeRadius * S, ConeHalfAngle, Apex, Edge), nullptr, true);
		}
	}

	// 아군·적을 먼저, 나를 맨 위에.
	Icons.StableSort([](const FIconDraw& A, const FIconDraw& B) { return !A.bSelf && B.bSelf; });
	for (const FIconDraw& Icon : Icons)
	{
		if (Icon.bDead)
		{
			// 죽은 아군(과 나): 회색 X.
			const double Arm = 6.0 * S;
			const double Half = 1.4 * S;
			for (const FVector2D& Axis : {FVector2D(1.0, 1.0), FVector2D(1.0, -1.0)})
			{
				const FVector2D Dir = Axis.GetSafeNormal();
				const FVector2D Side(-Dir.Y, Dir.X);
				DrawMinimapPolygon({{Icon.Center - Dir * Arm - Side * Half, FVector2D::ZeroVector, Icon.Color}, {Icon.Center + Dir * Arm - Side * Half, FVector2D::ZeroVector, Icon.Color},
					{Icon.Center + Dir * Arm + Side * Half, FVector2D::ZeroVector, Icon.Color}, {Icon.Center - Dir * Arm + Side * Half, FVector2D::ZeroVector, Icon.Color}}, nullptr, true);
			}
			continue;
		}
		DrawMinimapIcon(Icon.Center, IconRadius * S * (Icon.bSelf ? 1.1 : 1.0), Icon.Color, Icon.Agent, Icon.bLastKnown ? nullptr : &Icon.Facing, Icon.Alpha,
			Icon.bLastKnown ? TEXT("?") : nullptr);
		if (Icon.bSpike)
		{
			const FVector2D Badge = Icon.Center + FVector2D(IconRadius * 0.8, IconRadius * 0.8) * S;
			DrawMinimapPolygon(MakeCircle(Badge, 5.5 * S, FLinearColor::White, 4), nullptr, true);
			DrawMinimapPolygon(MakeCircle(Badge, 4.0 * S, SpikeColor, 4), nullptr, true);
		}
	}

	// 핑: 마름모 + 퍼지는 고리. 위치 핑 = 우리 팀 색, 적 발견 = 빨강, 위험 = 주황.
	const double ChatNow = ValorController->GetChatTime();
	for (const AValorPlayerController::FPingMarker& Ping : ValorController->GetPings())
	{
		const double Age = ChatNow - Ping.LocalTime;
		if (Age < 0.0 || Age > ValorChatRules::PingLifetimeSeconds || ValorController->IsPingMuted(Ping.SenderName))
		{
			continue;
		}
		FLinearColor Color = Ping.Type == EValorPingType::Enemy ? EnemyColor : (Ping.Type == EValorPingType::Danger ? DangerColor : SelfColor);
		Color.A = static_cast<float>(FMath::Clamp(ValorChatRules::PingLifetimeSeconds - Age, 0.0, 1.0));
		const FVector2D Center = MinimapView.WorldToScreen(Info, FVector2D(Ping.Location));
		const double Ring = FMath::Fmod(Age, 1.0);
		FLinearColor RingColor = Color;
		RingColor.A *= static_cast<float>(1.0 - Ring) * 0.6f;
		TArray<FVertex> Outer = MakeCircle(Center, (8.0 + 14.0 * Ring) * S, RingColor, 24);
		DrawMinimapPolygon(Outer, nullptr, true);
		DrawMinimapPolygon(MakeCircle(Center, 7.0 * S, Color, 4), nullptr, true);
	}

	// 지금 있는 구역 이름(미니맵 바로 아래, 왼쪽 정렬). 왼쪽 패널은 그 아래부터 놓인다. 큰 지도에서는 아래 스킬 칸과 겹쳐 그리지 않는다.
	const FValorMinimapCallout* Region = bBigMapOpen ? nullptr : FindRegion(Info, ViewerWorld);
	if (Region)
	{
		const FString Label = Region->GetLabel();
		float Width = 0.0f;
		float Height = 0.0f;
		Canvas->StrLen(GEngine->GetSmallFont(), Label, Width, Height);
		const float RegionScale = LabelScale * 1.1f;
		DrawMinimapText(Label, FVector2D(ScreenMin.X + Width * RegionScale * 0.5, ScreenMin.Y + Size + 4.0 * S + Height * RegionScale * 0.5), FLinearColor(1.0f, 1.0f, 1.0f, 0.95f),
			RegionScale, false);
		MinimapBottom += static_cast<float>(4.0 * S + Height * RegionScale);
	}
}

bool AValorHUD::ShouldShowBigMap() const
{
	const AValorPlayerController* ValorController = Cast<AValorPlayerController>(PlayerOwner);
	if (!ValorController || ValorController->IsInMainMenu() || ValorController->IsGameplayMenuOpen() || ValorController->IsAgentSelectOpen() || ValorController->IsChatOpen())
	{
		return false;
	}
	// 누르고 있는 동안만 보이는 표시라 입력 매핑 없이 키 상태로 본다(점수판과 같다).
	const UValorUserSettings& Settings = UValorUserSettings::Get();
	for (int32 Slot = 0; Slot < ValorKeyBindingRules::NumSlots; ++Slot)
	{
		const FKey Key = Settings.GetKey(EValorKeyAction::Map, Slot);
		if (Key.IsValid() && ValorController->IsInputKeyDown(Key))
		{
			return true;
		}
	}
	return false;
}
