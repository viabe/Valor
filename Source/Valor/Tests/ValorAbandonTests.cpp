#include "Misc/AutomationTest.h"
#include "ValorMatchTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

// 나간 사람의 캐릭터를 남기는 단계(8-1). 실제 흐름은 Valor.Tools.Abandon.Server/ClientA/ClientB(데디 서버 + 클라 둘)로 확인한다.

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorAbandonRulesTest, "Valor.Match.Rules.AbandonedPawn", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorAbandonRulesTest::RunTest(const FString& Parameters)
{
	using namespace ValorMatchRules;
	TestTrue(TEXT("구매 단계"), ShouldKeepAbandonedPawn(EValorRoundPhase::BuyPhase));
	TestTrue(TEXT("교전"), ShouldKeepAbandonedPawn(EValorRoundPhase::Combat));
	TestTrue(TEXT("설치 뒤"), ShouldKeepAbandonedPawn(EValorRoundPhase::SpikePlanted));
	TestTrue(TEXT("라운드 결과"), ShouldKeepAbandonedPawn(EValorRoundPhase::RoundEnd));
	TestFalse(TEXT("대기실"), ShouldKeepAbandonedPawn(EValorRoundPhase::WaitingToStart));
	TestFalse(TEXT("요원 선택(캐릭터가 서 있지만 라운드 전)"), ShouldKeepAbandonedPawn(EValorRoundPhase::AgentSelect));
	TestFalse(TEXT("경기 끝"), ShouldKeepAbandonedPawn(EValorRoundPhase::MatchEnd));
	return true;
}

#endif
