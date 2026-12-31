#include "Misc/AutomationTest.h"
#include "Settings/ValorMinimapSettings.h"
#include "UI/ValorMinimap.h"

#if WITH_DEV_AUTOMATION_TESTS

// 미니맵 계산: 헤이븐 좌표 변환(레벨의 스폰·지점이 그림의 스폰·사이트 위에 온다), ROTATE/FIXED 화면 배치, 자르기, 구역 이름, 설정 범위.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorMinimapTest, "Valor.HUD.Minimap", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorMinimapTest::RunTest(const FString& Parameters)
{
	using namespace ValorMinimap;

	const FValorMinimapMapInfo* Haven = FindMap(TEXT("Haven_Map"));
	if (!TestNotNull(TEXT("헤이븐 미니맵"), Haven))
	{
		return false;
	}
	TestTrue(TEXT("이름은 대소문자 무시, 내부 이름 Triad도"), FindMap(TEXT("haven_map")) == Haven && FindMap(TEXT("Triad")) == Haven);
	TestNull(TEXT("그림 없는 테스트 맵"), FindMap(TEXT("ThridPersonExampleMap")));

	// 그림 픽셀(1024) 안의 상자에 들어오나. 상자는 HavenMap 그림에서 잰 자리.
	auto InPixelBox = [Haven](const FVector2D& World, double MinX, double MinY, double MaxX, double MaxY)
	{
		const FVector2D Pixel = Haven->WorldToMap(World) * 1024.0;
		return Pixel.X >= MinX && Pixel.X <= MaxX && Pixel.Y >= MinY && Pixel.Y <= MaxY;
	};
	// Haven_Map 레벨의 배치(2026-12-30): PlayerStart 두 개, 지점 A·C.
	TestTrue(TEXT("공격 스폰(오른쪽 큰 방)"), InPixelBox(FVector2D(1550.0, -2140.0), 800.0, 430.0, 990.0, 650.0));
	TestTrue(TEXT("수비 스폰(왼쪽 큰 방)"), InPixelBox(FVector2D(3110.0, -13510.0), 35.0, 300.0, 270.0, 570.0));
	TestTrue(TEXT("A 지점(위 노란 칸)"), InPixelBox(FVector2D(6450.0, -9320.0), 335.0, 85.0, 440.0, 210.0));
	TestTrue(TEXT("C 지점(아래 노란 칸)"), InPixelBox(FVector2D(-2260.0, -9550.0), 315.0, 785.0, 430.0, 945.0));
	TestTrue(TEXT("B 지점(가운데 노란 칸)"), InPixelBox(FVector2D(1884.706, -9231.335), 350.0, 450.0, 455.0, 570.0));
	const FVector2D Round = Haven->MapToWorld(Haven->WorldToMap(FVector2D(1234.0, -5678.0)));
	TestTrue(TEXT("월드 → 지도 → 월드"), Round.Equals(FVector2D(1234.0, -5678.0), 0.01));

	const FVector2D ScreenMin(16.0, 16.0);
	const double Size = 320.0;
	const FVector2D Center = ScreenMin + FVector2D(Size * 0.5);
	const FVector2D Viewer(1550.0, -2140.0);

	// ROTATE: 나는 가운데, 보는 방향이 위.
	FValorMinimapSettings Settings;
	for (const double Yaw : {0.0, 90.0, -135.0, 200.0})
	{
		const FValorMinimapView View = MakeView(Settings, *Haven, Viewer, Yaw, true, ScreenMin, Size);
		TestTrue(FString::Printf(TEXT("ROTATE 요 %.0f: 나는 가운데"), Yaw), View.WorldToScreen(*Haven, Viewer).Equals(Center, 0.01));
		TestTrue(FString::Printf(TEXT("ROTATE 요 %.0f: 보는 방향 = 위"), Yaw), View.YawToScreenDirection(*Haven, Yaw).Equals(FVector2D(0.0, -1.0), 1.0e-6));
		const FVector2D Ahead = Viewer + FVector2D(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw))) * 1000.0;
		const FVector2D AheadScreen = View.WorldToScreen(*Haven, Ahead);
		TestTrue(FString::Printf(TEXT("ROTATE 요 %.0f: 10m 앞은 바로 위"), Yaw), FMath::IsNearlyEqual(AheadScreen.X, Center.X, 0.01) && AheadScreen.Y < Center.Y);
		TestTrue(TEXT("화면 → 지도 되돌리기"), View.ScreenToMap(View.MapToScreen(FVector2D(0.2, 0.7))).Equals(FVector2D(0.2, 0.7), 1.0e-9));
	}
	// 10m가 화면에서 몇 픽셀인가: 가운데 보기 지도 길이 0.5/0.9, 그림 한 변 13333cm.
	const FValorMinimapView RotateView = MakeView(Settings, *Haven, Viewer, 0.0, true, ScreenMin, Size);
	TestTrue(TEXT("10m 길이"), FMath::IsNearlyEqual(RotateView.WorldLengthToScreen(*Haven, 1000.0), 1000.0 * 7.5e-05 / (0.5 / 0.9) * Size, 1.0e-3));

	// FIXED + BASED ON SIDE: 우리 스폰이 아래.
	Settings.bRotate = false;
	for (const bool bAttacker : {true, false})
	{
		const FValorMinimapView View = MakeView(Settings, *Haven, Viewer, 37.0, bAttacker, ScreenMin, Size);
		const FVector2D Own = View.WorldToScreen(*Haven, bAttacker ? Haven->AttackerSpawn : Haven->DefenderSpawn);
		const FVector2D Enemy = View.WorldToScreen(*Haven, bAttacker ? Haven->DefenderSpawn : Haven->AttackerSpawn);
		TestEqual(FString::Printf(TEXT("FIXED 회전(%s)"), bAttacker ? TEXT("공격") : TEXT("수비")), View.RotationDegrees, bAttacker ? 90.0 : 270.0);
		TestTrue(TEXT("우리 스폰이 상대 스폰보다 아래"), Own.Y > Enemy.Y + 100.0);
		TestTrue(TEXT("가운데 두지 않으면 그림 가운데가 사각형 가운데"), View.MapToScreen(FVector2D(0.5, 0.5)).Equals(Center, 0.01));
		TestTrue(TEXT("FIXED: 보는 방향이 돈다"), !View.YawToScreenDirection(*Haven, 37.0).Equals(FVector2D(0.0, -1.0), 0.01));
	}
	Settings.bFixedBasedOnSide = false;
	TestEqual(TEXT("ALWAYS THE SAME = 그림 그대로"), MakeView(Settings, *Haven, Viewer, 0.0, true, ScreenMin, Size).RotationDegrees, 0.0);
	const FValorMinimapView FixedView = MakeView(Settings, *Haven, Viewer, 0.0, true, ScreenMin, Size);
	TestTrue(TEXT("그림 그대로: 월드 +X(요 0)는 위"), FixedView.YawToScreenDirection(*Haven, 0.0).Equals(FVector2D(0.0, -1.0), 1.0e-6));
	TestTrue(TEXT("그림 그대로: 월드 +Y(요 90)는 오른쪽"), FixedView.YawToScreenDirection(*Haven, 90.0).Equals(FVector2D(1.0, 0.0), 1.0e-6));
	Settings.bKeepPlayerCentered = true;
	TestTrue(TEXT("KEEP PLAYER CENTERED"), MakeView(Settings, *Haven, Viewer, 0.0, true, ScreenMin, Size).WorldToScreen(*Haven, Viewer).Equals(Center, 0.01));

	// 자르기: 확대해서 그림이 사각형을 덮으면 잘린 다각형은 사각형 그대로(UV는 안쪽).
	{
		FValorMinimapSettings Rotating;
		const FValorMinimapView View = MakeView(Rotating, *Haven, FVector2D(1884.706, -9231.335), 30.0, true, ScreenMin, Size);
		TArray<FVertex> Quad = MakeMapQuad(View, FLinearColor::White);
		ClipToRect(Quad, ScreenMin, ScreenMin + FVector2D(Size));
		bool bInside = Quad.Num() >= 3;
		for (const FVertex& Vertex : Quad)
		{
			bInside &= Vertex.Position.X >= ScreenMin.X - 1.0e-6 && Vertex.Position.X <= ScreenMin.X + Size + 1.0e-6 && Vertex.UV.X >= -1.0e-6 && Vertex.UV.X <= 1.0 + 1.0e-6;
			// 잘린 꼭짓점의 UV도 그 화면 자리의 지도 점이다.
			bInside &= View.ScreenToMap(Vertex.Position).Equals(Vertex.UV, 1.0e-6);
		}
		TestTrue(TEXT("자른 지도는 사각형 안, UV = 그 자리 지도 점"), bInside);

		TArray<FVertex> Outside = MakeCircle(FVector2D(-500.0, -500.0), 10.0, FLinearColor::White);
		ClipToRect(Outside, ScreenMin, ScreenMin + FVector2D(Size));
		TestEqual(TEXT("다 밖이면 비움"), Outside.Num(), 0);

		TArray<FVertex> Edge = MakeCircle(ScreenMin, 10.0, FLinearColor::White);
		ClipToRect(Edge, ScreenMin, ScreenMin + FVector2D(Size));
		bool bEdgeInside = Edge.Num() >= 3;
		for (const FVertex& Vertex : Edge)
		{
			bEdgeInside &= Vertex.Position.X >= ScreenMin.X - 1.0e-9 && Vertex.Position.Y >= ScreenMin.Y - 1.0e-9;
		}
		TestTrue(TEXT("모서리에 걸친 원은 사분원만"), bEdgeInside);
	}

	// 큰 지도: 설정과 상관없이 맵 전체·고정. BASED ON SIDE면 우리 스폰이 아래, 아니면 그림 그대로.
	{
		const FVector2D BigMin(100.0, 50.0);
		const double BigSize = 600.0;
		FValorMinimapSettings BigSettings;
		BigSettings.Zoom = ValorMinimapRules::MaxZoom;
		for (const bool bAttacker : {true, false})
		{
			const FValorMinimapView Big = MakeBigMapView(BigSettings, *Haven, bAttacker, BigMin, BigSize);
			TestTrue(TEXT("큰 지도: 그림 가운데가 화면 가운데"), Big.MapToScreen(FVector2D(0.5, 0.5)).Equals(BigMin + FVector2D(BigSize * 0.5), 0.01));
			TestTrue(TEXT("큰 지도: 확대 무시, 맵 전체"), FMath::IsNearlyEqual(Big.MapSpan, FullMapSpan));
			const FVector2D Own = Big.WorldToScreen(*Haven, bAttacker ? Haven->AttackerSpawn : Haven->DefenderSpawn);
			const FVector2D Enemy = Big.WorldToScreen(*Haven, bAttacker ? Haven->DefenderSpawn : Haven->AttackerSpawn);
			TestTrue(TEXT("큰 지도: 우리 스폰이 아래"), Own.Y > Enemy.Y && Big.Contains(Own) && Big.Contains(Enemy));
		}
		BigSettings.bFixedBasedOnSide = false;
		TestEqual(TEXT("큰 지도: 고정 방향 끄면 그림 그대로"), MakeBigMapView(BigSettings, *Haven, true, BigMin, BigSize).RotationDegrees, 0.0);
	}

	// 구역 이름.
	const FValorMinimapCallout* Region = FindRegion(*Haven, FVector2D(6400.0, -9300.0));
	TestTrue(TEXT("A 지점 근처 = A SITE"), Region && Region->GetLabel() == TEXT("A SITE"));
	Region = FindRegion(*Haven, FVector2D(1550.0, -2140.0));
	TestTrue(TEXT("공격 스폰"), Region && Region->GetLabel() == TEXT("ATTACKER SIDE SPAWN"));
	Region = FindRegion(*Haven, FVector2D(1800.0, -6700.0));
	TestTrue(TEXT("가운데 마당"), Region && Region->GetLabel() == TEXT("MID COURTYARD"));

	// 설정 범위.
	FValorMinimapSettings Bad;
	Bad.Size = 5.0f;
	Bad.Zoom = NAN;
	ValorMinimapRules::Sanitize(Bad);
	TestEqual(TEXT("크기 최대"), Bad.Size, ValorMinimapRules::MaxSize);
	TestEqual(TEXT("NaN 확대는 기본"), Bad.Zoom, FValorMinimapSettings().Zoom);
	return true;
}

#endif
