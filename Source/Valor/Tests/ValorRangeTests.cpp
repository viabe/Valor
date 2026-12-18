#include "Misc/AutomationTest.h"
#include "Session/ValorSessionTypes.h"
#include "ValorRangeTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

// 사격장 규칙(8-6): ?Bots= 읽기, 명중 기록(부위·머리 비율·마지막 피해·처치), 메뉴가 띄우는 서버 주소.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorRangeRulesTest, "Valor.Match.Range", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorRangeRulesTest::RunTest(const FString& Parameters)
{
	using namespace ValorRangeRules;
	TestEqual(TEXT("없으면 기본"), ParseBotCount(TEXT("")), DefaultBots);
	TestEqual(TEXT("숫자 아니면 기본"), ParseBotCount(TEXT("many")), DefaultBots);
	TestEqual(TEXT("5"), ParseBotCount(TEXT("5")), 5);
	TestEqual(TEXT("0 = 봇 없음"), ParseBotCount(TEXT("0")), 0);
	TestEqual(TEXT("최대로 자름"), ParseBotCount(TEXT("99")), MaxBots);

	FValorRangeStats Stats;
	TestEqual(TEXT("처음 머리 비율 0"), Stats.GetHeadshotPercent(), 0);
	TestEqual(TEXT("처음 안내"), Stats.FormatLast(), FString(TEXT("SHOOT A BOT TO SEE DAMAGE")));
	Stats.AddHit(160.0f, EValorHitZone::Head, false);
	Stats.AddHit(40.0f, EValorHitZone::Body, true);
	Stats.AddHit(34.0f, EValorHitZone::Leg, false);
	TestEqual(TEXT("맞힌 수"), Stats.Hits, 3);
	TestEqual(TEXT("머리 비율 33%"), Stats.GetHeadshotPercent(), 33);
	TestEqual(TEXT("처치"), Stats.Kills, 1);
	TestEqual(TEXT("요약 줄"), Stats.FormatSummary(), FString(TEXT("HITS 3   HEAD 33%   BODY 1   LEGS 1")));
	TestEqual(TEXT("마지막 줄"), Stats.FormatLast(), FString(TEXT("LAST 34 (LEGS)   TOTAL 234   KILLS 1")));
	Stats.Reset();
	TestEqual(TEXT("지우기"), Stats.Hits, 0);

	TestEqual(TEXT("메뉴 사격장 서버"), ValorSession::BuildServerURL(EValorHostMode::Range, 2), FString(TEXT("/Game/Maps/ThridPersonExampleMap?Range=1?Bots=3")));
	return true;
}

#endif
