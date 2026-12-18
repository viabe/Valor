#include "Misc/AutomationTest.h"
#include "Settings/ValorCrosshairCode.h"
#include "Settings/ValorGraphicsSettings.h"

#if WITH_DEV_AUTOMATION_TESTS

// 발로란트 조준선 코드(8-5): 가져오기(기본값에서 덮어쓰기, 색 견본·사용자 색, 안쪽·바깥 선, 다른 구역 무시, 범위 자르기, 잘못된 코드) ↔ 내보내기(기본과 다른 값만).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorCrosshairCodeTest, "Valor.Settings.CrosshairCode", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorCrosshairCodeTest::RunTest(const FString& Parameters)
{
	using namespace ValorCrosshairCode;
	const FValorCrosshairSettings Defaults;
	FValorCrosshairSettings Settings;
	FString Error;

	TestEqual(TEXT("기본 조준선 → 0"), Make(Defaults), FString(TEXT("0")));
	TestTrue(TEXT("0 → 기본 조준선"), TryParse(TEXT("0"), Settings, Error));
	TestEqual(TEXT("0 → 기본 조준선(코드가 같다)"), Make(Settings), FString(TEXT("0")));

	// 흔한 점 조준선: 초록, 외곽선 불투명, 가운데 점 3, 선 없음.
	TestTrue(TEXT("점 조준선 읽기"), TryParse(TEXT("0;P;c;1;o;1;d;1;z;3;0b;0;1b;0"), Settings, Error));
	TestEqual(TEXT("색 견본 1 = 초록"), Settings.Color, FColor(0, 255, 0));
	TestEqual(TEXT("외곽선 투명도"), Settings.OutlineOpacity, 1.0f);
	TestTrue(TEXT("가운데 점"), Settings.bCenterDot);
	TestEqual(TEXT("점 두께"), Settings.CenterDotThickness, 3.0f);
	TestFalse(TEXT("안쪽 선 끔"), Settings.Inner.bShow);
	TestFalse(TEXT("바깥 선 끔"), Settings.Outer.bShow);
	TestEqual(TEXT("코드에 없는 값은 기본(안쪽 길이)"), Settings.Inner.Length, Defaults.Inner.Length);
	TestEqual(TEXT("다시 내보내면 같은 코드"), Make(Settings), FString(TEXT("0;P;c;1;o;1;d;1;z;3;0b;0;1b;0")));

	// 사용자 색, 안쪽 선 값, 다른 구역(A 조준)은 무시, 머리 구역 값(s;1)도 무시.
	TestTrue(TEXT("사용자 색 읽기"), TryParse(TEXT("0;s;1;P;c;8;u;FF8000FF;h;0;0t;1;0l;4;0o;2;0a;0.5;0f;0;A;c;5;0l;10"), Settings, Error));
	TestEqual(TEXT("사용자 색"), Settings.Color, FColor(255, 128, 0));
	TestFalse(TEXT("외곽선 끔"), Settings.bOutlines);
	TestEqual(TEXT("안쪽 두께"), Settings.Inner.Thickness, 1.0f);
	TestEqual(TEXT("안쪽 길이(A 구역 10은 무시)"), Settings.Inner.Length, 4.0f);
	TestEqual(TEXT("안쪽 간격"), Settings.Inner.Offset, 2.0f);
	TestEqual(TEXT("안쪽 투명도"), Settings.Inner.Opacity, 0.5f);
	TestFalse(TEXT("안쪽 연사 오차 끔"), Settings.Inner.bFiringError);
	TestEqual(TEXT("사용자 색 내보내기"), Make(Settings), FString(TEXT("0;P;c;8;u;FF8000FF;h;0;0t;1;0l;4;0o;2;0a;0.5;0f;0")));

	// 범위 밖은 자른다, 모르는 키는 건너뛴다.
	TestTrue(TEXT("범위 밖·모르는 키"), TryParse(TEXT("0;P;0l;99;a;5;f;1;0v;3"), Settings, Error));
	TestEqual(TEXT("길이 20까지"), Settings.Inner.Length, 20.0f);
	TestEqual(TEXT("점 투명도 1까지"), Settings.CenterDotOpacity, 1.0f);

	// 잘못된 코드는 바꾸지 않는다.
	const FValorCrosshairSettings Before = Settings;
	TestFalse(TEXT("빈 글"), TryParse(TEXT(""), Settings, Error));
	TestFalse(TEXT("0으로 시작하지 않음"), TryParse(TEXT("hello"), Settings, Error));
	TestFalse(TEXT("값이 없는 키"), TryParse(TEXT("0;P;c"), Settings, Error));
	TestFalse(TEXT("숫자가 아닌 값"), TryParse(TEXT("0;P;c;x"), Settings, Error));
	TestFalse(TEXT("잘못된 사용자 색"), TryParse(TEXT("0;P;c;8;u;ZZZZZZ"), Settings, Error));
	TestEqual(TEXT("실패하면 그대로"), Make(Settings), Make(Before));
	return true;
}

// 화면 설정 규칙(8-5): 선택지 넘기기, 범위, 명령줄 창 크기 우선, 표시 글.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorGraphicsRulesTest, "Valor.Settings.Graphics", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorGraphicsRulesTest::RunTest(const FString& Parameters)
{
	using namespace ValorGraphicsRules;
	const TArray<int32>& Fps = GetFrameRateOptions();
	TestEqual(TEXT("제한 없음 다음 30"), StepOption(Fps, 0, 1), 30);
	TestEqual(TEXT("144 다음 165"), StepOption(Fps, 144, 1), 165);
	TestEqual(TEXT("끝에서 멈춤"), StepOption(Fps, 360, 1), 360);
	TestEqual(TEXT("처음에서 멈춤"), StepOption(Fps, 0, -1), 0);
	TestEqual(TEXT("목록에 없는 100 → 위 120"), StepOption(Fps, 100, 1), 120);
	TestEqual(TEXT("목록에 없는 100 → 아래 60"), StepOption(Fps, 100, -1), 60);

	FValorGraphicsSettings Settings;
	Settings.Quality = 9;
	Settings.FrameRateLimit = 5;
	Settings.WindowMode = -1;
	Settings.ResolutionX = 100;
	Settings.ResolutionY = 100;
	Sanitize(Settings);
	TestEqual(TEXT("품질 0~3"), Settings.Quality, 3);
	TestEqual(TEXT("프레임 제한 30 이상"), Settings.FrameRateLimit, 30);
	TestEqual(TEXT("창 모드 0~2"), Settings.WindowMode, 0);
	TestEqual(TEXT("너무 작은 해상도 → 바탕 화면"), Settings.ResolutionX, 0);
	Settings.FrameRateLimit = -3;
	Sanitize(Settings);
	TestEqual(TEXT("음수 제한 → 제한 없음"), Settings.FrameRateLimit, 0);

	TestTrue(TEXT("명령줄에 창 크기 없음 → 저장값 적용"), ShouldApplySavedWindow(TEXT("Valor.uproject -game -log")));
	TestFalse(TEXT("-ResX → 명령줄 우선"), ShouldApplySavedWindow(TEXT("Valor.uproject -game -ResX=1280 -ResY=720")));
	TestFalse(TEXT("-windowed → 명령줄 우선"), ShouldApplySavedWindow(TEXT("Valor.uproject -game -windowed")));

	TestEqual(TEXT("해상도 묶기"), PackResolution(1920, 1080), 19201080);
	TestEqual(TEXT("해상도 글"), GetResolutionLabel(1920, 1080), FString(TEXT("1920 x 1080")));
	TestEqual(TEXT("0은 바탕 화면"), GetResolutionLabel(0, 0), FString(TEXT("DESKTOP")));
	TestEqual(TEXT("제한 없음 글"), GetFrameRateLabel(0), FString(TEXT("UNLIMITED")));
	TestEqual(TEXT("품질 글"), FString(GetQualityLabel(1)), FString(TEXT("MEDIUM")));

	// 항목별 품질(9-4).
	FValorGraphicsSettings Old;
	Old.Quality = 1;
	Sanitize(Old);
	TestEqual(TEXT("이전 저장 파일(-1) → 전체 품질을 따름"), Old.ShadowQuality, 1);
	TestEqual(TEXT("렌더 배율 기본 100"), Old.RenderScale, 100);
	FValorGraphicsSettings Details = Old;
	Details.TextureQuality = 7;
	Details.RenderScale = 10;
	Sanitize(Details);
	TestEqual(TEXT("항목 품질 3까지"), Details.TextureQuality, 3);
	TestEqual(TEXT("렌더 배율 50 이상"), Details.RenderScale, MinRenderScale);
	SetOverallQuality(Details, 2);
	TestTrue(TEXT("전체 품질 → 모든 항목"), Details.ShadowQuality == 2 && Details.TextureQuality == 2 && Details.ViewDistanceQuality == 2 && Details.AntiAliasingQuality == 2);
	Details.ShadowQuality = 0;
	int32 View = 0, AntiAliasing = 0, Shadow = 0, PostProcess = 0, Texture = 0, Effects = 0;
	float Resolution = 0.0f;
	BuildQualityLevels(Details, View, AntiAliasing, Shadow, PostProcess, Texture, Effects, Resolution);
	TestTrue(TEXT("엔진 값: 그림자만 낮음"), Shadow == 0 && View == 2 && Texture == 2 && Effects == 2);
	TestEqual(TEXT("엔진 값: 렌더 배율"), Resolution, 50.0f);
	FValorGraphicsSettings Same = Details;
	TestFalse(TEXT("같으면 다시 적용 안 함"), QualityDiffers(Details, Same));
	Same.EffectsQuality = 1;
	TestTrue(TEXT("항목 하나만 달라도 적용"), QualityDiffers(Details, Same));
	return true;
}

#endif
