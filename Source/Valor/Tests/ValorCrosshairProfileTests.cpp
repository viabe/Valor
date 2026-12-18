#include "Misc/AutomationTest.h"
#include "Settings/ValorCrosshairCode.h"
#include "Settings/ValorUserSettings.h"

#if WITH_DEV_AUTOMATION_TESTS

// 조준·저격 조준선(9-3): 코드의 머리 s;1, A 구역(조준 전용), S 구역(저격 점) 읽기·쓰기, 설정에 넣을 때 조준 방식.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorCrosshairProfileTest, "Valor.Settings.CrosshairProfiles", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorCrosshairProfileTest::RunTest(const FString& Parameters)
{
	const TArray<FColor>& Presets = ValorSettingsRules::GetCrosshairColorPresets();
	FValorCrosshairCodeData Data;
	FString Error;

	const TCHAR* Code = TEXT("0;s;1;P;c;1;A;c;5;0l;3;S;c;7;s;0.5;o;0.8;d;1");
	TestTrue(TEXT("세 구역 코드 읽기"), ValorCrosshairCode::TryParse(Code, Data, Error));
	TestTrue(TEXT("머리 s;1 = 조준 전용"), Data.bCustomAds);
	TestEqual(TEXT("기본 = 초록"), Data.Primary.Color, Presets[1]);
	TestEqual(TEXT("조준 = 하늘"), Data.Ads.Color, Presets[5]);
	TestEqual(TEXT("조준 안쪽 길이 3"), Data.Ads.Inner.Length, 3.0f);
	TestEqual(TEXT("A 구역은 기본 조준선을 바꾸지 않음"), Data.Primary.Inner.Length, FValorCrosshairSettings().Inner.Length);
	TestEqual(TEXT("저격 = 빨강"), Data.Sniper.Color, Presets[7]);
	TestEqual(TEXT("저격 두께 0.5"), Data.Sniper.CenterDotThickness, 0.5f);
	TestEqual(TEXT("저격 투명도 0.8"), Data.Sniper.CenterDotOpacity, 0.8f);
	TestEqual(TEXT("다시 쓰면 같은 코드(기본값 d;1은 뺌)"), ValorCrosshairCode::Make(Data), FString(TEXT("0;s;1;P;c;1;A;c;5;0l;3;S;c;7;s;0.5;o;0.8")));

	FValorCrosshairCodeData NoAds;
	TestTrue(TEXT("s 없는 코드"), ValorCrosshairCode::TryParse(TEXT("0;P;c;1;A;c;5;S;d;0"), NoAds, Error));
	TestFalse(TEXT("s 없으면 조준 전용 아님"), NoAds.bCustomAds);
	TestFalse(TEXT("저격 점 끔"), NoAds.Sniper.bCenterDot);
	TestEqual(TEXT("조준 전용이 아니면 A 구역을 쓰지 않음"), ValorCrosshairCode::Make(NoAds), FString(TEXT("0;P;c;1;S;d;0")));
	TestEqual(TEXT("모두 기본 = 0"), ValorCrosshairCode::Make(FValorCrosshairCodeData()), FString(TEXT("0")));

	FValorCrosshairCodeData Clamped;
	TestTrue(TEXT("범위 밖 저격 값"), ValorCrosshairCode::TryParse(TEXT("0;S;s;9;o;3;b;1;u;00FF00FF;c;8"), Clamped, Error));
	TestEqual(TEXT("저격 두께 최대 4"), Clamped.Sniper.CenterDotThickness, ValorSettingsRules::MaxSniperDotThickness);
	TestEqual(TEXT("저격 투명도 최대 1"), Clamped.Sniper.CenterDotOpacity, 1.0f);
	TestEqual(TEXT("저격 사용자 색"), Clamped.Sniper.Color, FColor(0, 255, 0, 255));
	TestFalse(TEXT("S 구역 숫자 아님 = 실패"), ValorCrosshairCode::TryParse(TEXT("0;S;s;big"), Clamped, Error));

	// 설정에 넣기: 조준 방식(설정 기본 객체는 건드리지 않는다).
	UValorUserSettings* Settings = NewObject<UValorUserSettings>();
	Settings->SetAdsCrosshairMode(EValorAdsCrosshairMode::Dot);
	TestNull(TEXT("SCOPE DOT = 조준선 없음(점)"), Settings->GetAdsCrosshair());
	Settings->ApplyCrosshairCode(NoAds);
	TestEqual(TEXT("s 없는 코드: DOT 그대로"), Settings->GetAdsCrosshairMode(), EValorAdsCrosshairMode::Dot);
	Settings->ApplyCrosshairCode(Data);
	TestEqual(TEXT("s;1 코드: CUSTOM"), Settings->GetAdsCrosshairMode(), EValorAdsCrosshairMode::Custom);
	TestTrue(TEXT("CUSTOM = 조준 전용 조준선"), Settings->GetAdsCrosshair() == &Settings->GetCustomAdsCrosshair() && Settings->GetCustomAdsCrosshair().Color == Presets[5]);
	TestEqual(TEXT("설정 → 코드"), ValorCrosshairCode::Make(Settings->MakeCrosshairCodeData()), FString(TEXT("0;s;1;P;c;1;A;c;5;0l;3;S;c;7;s;0.5;o;0.8")));
	Settings->ApplyCrosshairCode(NoAds);
	TestEqual(TEXT("CUSTOM에서 s 없는 코드: SAME AS PRIMARY"), Settings->GetAdsCrosshairMode(), EValorAdsCrosshairMode::Primary);
	TestTrue(TEXT("PRIMARY = 기본 조준선"), Settings->GetAdsCrosshair() == &Settings->GetCrosshair());

	// 설정 창 칸: 조준 칸이면 조준 전용을 고친다.
	Settings->SetCrosshairEditProfile(1);
	TestTrue(TEXT("조준 칸 = 조준 전용"), &Settings->EditMenuCrosshair() == &Settings->GetCustomAdsCrosshair());
	Settings->ResetCrosshair();
	TestEqual(TEXT("조준 칸 초기화 = DOT"), Settings->GetAdsCrosshairMode(), EValorAdsCrosshairMode::Dot);
	TestEqual(TEXT("조준 칸 초기화는 기본 조준선을 두고"), Settings->GetCrosshair().Color, Presets[1]);
	Settings->SetCrosshairEditProfile(0);
	TestTrue(TEXT("기본 칸 = 기본"), &Settings->EditMenuCrosshair() == &Settings->GetCrosshair());
	return true;
}

#endif
