#include "Misc/AutomationTest.h"
#include "ValorMatchTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

// 잠수 감지(8-2) 규칙의 순수 계산. 실제 흐름은 Valor.Tools.Afk.Server/ClientA/ClientB(데디 서버 + 클라 둘)로 확인한다.

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorAfkRulesTest, "Valor.Match.Rules.Afk", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorAfkRulesTest::RunTest(const FString& Parameters)
{
	using namespace ValorAfkRules;

	TestTrue(TEXT("교전 중 살아 있음"), ShouldCountIdle(EValorRoundPhase::Combat, true));
	TestTrue(TEXT("구매 단계"), ShouldCountIdle(EValorRoundPhase::BuyPhase, true));
	TestTrue(TEXT("설치 뒤"), ShouldCountIdle(EValorRoundPhase::SpikePlanted, true));
	TestFalse(TEXT("죽어서 관전"), ShouldCountIdle(EValorRoundPhase::Combat, false));
	TestFalse(TEXT("라운드 결과"), ShouldCountIdle(EValorRoundPhase::RoundEnd, true));
	TestFalse(TEXT("요원 선택"), ShouldCountIdle(EValorRoundPhase::AgentSelect, true));
	TestFalse(TEXT("대기실"), ShouldCountIdle(EValorRoundPhase::WaitingToStart, true));
	TestFalse(TEXT("경기 끝"), ShouldCountIdle(EValorRoundPhase::MatchEnd, true));

	TestEqual(TEXT("90초: 경고는 75초부터"), GetWarningStart(90.0f), 75.0f);
	TestEqual(TEXT("20초: 경고는 절반(10초)부터"), GetWarningStart(20.0f), 10.0f);
	TestEqual(TEXT("74초 입력 없음"), Evaluate(74.0f, 90.0f), EValorAfkState::Active);
	TestEqual(TEXT("75초 경고"), Evaluate(75.0f, 90.0f), EValorAfkState::Warning);
	TestEqual(TEXT("89초 경고"), Evaluate(89.9f, 90.0f), EValorAfkState::Warning);
	TestEqual(TEXT("90초 내보냄"), Evaluate(90.0f, 90.0f), EValorAfkState::Kick);
	TestEqual(TEXT("끔(0)이면 언제나 활동"), Evaluate(1000.0f, 0.0f), EValorAfkState::Active);
	TestTrue(TEXT("이유 문구"), GetKickReason().Contains(TEXT("INACTIVITY")));
	return true;
}

#endif
