#include "Misc/AutomationTest.h"
#include "Settings/ValorAudioSettings.h"

#if WITH_DEV_AUTOMATION_TESTS

// 소리 설정 규칙(9-1): 범위 자르기, 분류별 볼륨, 창이 뒤에 있을 때 곱, 퍼센트 글자.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorAudioSettingsTest, "Valor.Settings.Audio", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorAudioSettingsTest::RunTest(const FString& Parameters)
{
	FValorAudioSettings Settings;
	TestEqual(TEXT("기본 효과음 100%"), ValorAudioRules::GetCategoryVolume(Settings, EValorSoundCategory::Sfx), 1.0f);
	TestEqual(TEXT("기본은 뒤에 있어도 소리"), ValorAudioRules::GetUnfocusedMultiplier(Settings), 1.0f);

	Settings.MasterVolume = 3.0f;
	Settings.SfxVolume = -1.0f;
	Settings.VoiceVolume = NAN;
	ValorAudioRules::Sanitize(Settings);
	TestEqual(TEXT("최대 1"), Settings.MasterVolume, 1.0f);
	TestEqual(TEXT("최소 0"), Settings.SfxVolume, 0.0f);
	TestEqual(TEXT("NaN은 1"), Settings.VoiceVolume, 1.0f);

	Settings.SfxVolume = 0.25f;
	Settings.VoiceVolume = 0.5f;
	TestEqual(TEXT("효과음 분류"), ValorAudioRules::GetCategoryVolume(Settings, EValorSoundCategory::Sfx), 0.25f);
	TestEqual(TEXT("음성 분류"), ValorAudioRules::GetCategoryVolume(Settings, EValorSoundCategory::Voice), 0.5f);

	Settings.bMuteWhenUnfocused = true;
	TestEqual(TEXT("뒤에 있으면 끔"), ValorAudioRules::GetUnfocusedMultiplier(Settings), 0.0f);

	TestEqual(TEXT("퍼센트"), ValorAudioRules::FormatPercent(0.754f), FString(TEXT("75%")));
	TestEqual(TEXT("0%"), ValorAudioRules::FormatPercent(0.0f), FString(TEXT("0%")));
	TestTrue(TEXT("같은 값 비교"), FValorAudioSettings() == FValorAudioSettings());
	return true;
}

#endif
