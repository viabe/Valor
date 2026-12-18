#include "Misc/AutomationTest.h"
#include "ValorMatchTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

// 항복 투표(7-3) 규칙의 순수 계산. 실제 투표 흐름은 Valor.Tools.Surrender.Server/ClientA/ClientB(데디 서버 + 클라 둘)로 확인한다.

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorSurrenderRulesTest, "Valor.Match.Rules.Surrender", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorSurrenderRulesTest::RunTest(const FString& Parameters)
{
	using namespace ValorSurrenderRules;

	// 반: 전반 1~12, 후반 13~24, 연장 25~.
	TestEqual(TEXT("1라운드 전반"), GetVotePeriod(1), 0);
	TestEqual(TEXT("12라운드 전반"), GetVotePeriod(12), 0);
	TestEqual(TEXT("13라운드 후반"), GetVotePeriod(13), 1);
	TestEqual(TEXT("24라운드 후반"), GetVotePeriod(24), 1);
	TestEqual(TEXT("25라운드 연장"), GetVotePeriod(25), 2);
	TestEqual(TEXT("30라운드 연장(연장은 한 번)"), GetVotePeriod(30), 2);
	TestEqual(TEXT("짧은 경기(반 2라운드) 3라운드 후반"), GetVotePeriod(3, 2), 1);

	// 단계.
	TestFalse(TEXT("대기실 불가"), IsVotePhase(EValorRoundPhase::WaitingToStart));
	TestFalse(TEXT("요원 선택 불가"), IsVotePhase(EValorRoundPhase::AgentSelect));
	TestFalse(TEXT("경기 끝 불가"), IsVotePhase(EValorRoundPhase::MatchEnd));
	TestTrue(TEXT("구매 가능"), IsVotePhase(EValorRoundPhase::BuyPhase));
	TestTrue(TEXT("교전 가능"), IsVotePhase(EValorRoundPhase::Combat));
	TestTrue(TEXT("설치 뒤 가능"), IsVotePhase(EValorRoundPhase::SpikePlanted));
	TestTrue(TEXT("라운드 결과 가능"), IsVotePhase(EValorRoundPhase::RoundEnd));

	// 시작 조건(5라운드부터, 반에 한 번).
	const EValorRoundPhase Combat = EValorRoundPhase::Combat;
	TestEqual(TEXT("대기실"), CanStartVote(EValorRoundPhase::WaitingToStart, 0, 5, -1, false), EValorSurrenderBlock::NotInMatch);
	TestEqual(TEXT("4라운드 이름"), CanStartVote(Combat, 4, 5, -1, false), EValorSurrenderBlock::TooEarly);
	TestEqual(TEXT("5라운드 가능"), CanStartVote(Combat, 5, 5, -1, false), EValorSurrenderBlock::None);
	TestEqual(TEXT("진행 중"), CanStartVote(Combat, 5, 5, -1, true), EValorSurrenderBlock::InProgress);
	TestEqual(TEXT("전반에 이미 함"), CanStartVote(Combat, 9, 5, 0, false), EValorSurrenderBlock::AlreadyUsed);
	TestEqual(TEXT("후반은 새로"), CanStartVote(Combat, 13, 5, 0, false), EValorSurrenderBlock::None);
	TestEqual(TEXT("후반에 이미 함"), CanStartVote(Combat, 20, 5, 1, false), EValorSurrenderBlock::AlreadyUsed);
	TestEqual(TEXT("연장은 새로"), CanStartVote(Combat, 25, 5, 1, false), EValorSurrenderBlock::None);
	TestEqual(TEXT("짧은 경기: 2라운드부터, 반 2라운드"), CanStartVote(Combat, 3, 2, 0, false, 2), EValorSurrenderBlock::None);

	// 결과: 만장일치.
	TestEqual(TEXT("1/1 통과(혼자 남은 팀)"), EvaluateVote(1, 0, 1, false), EValorSurrenderResult::Passed);
	TestEqual(TEXT("4/5 계속"), EvaluateVote(4, 0, 5, false), EValorSurrenderResult::None);
	TestEqual(TEXT("5/5 통과"), EvaluateVote(5, 0, 5, false), EValorSurrenderResult::Passed);
	TestEqual(TEXT("반대 하나면 실패"), EvaluateVote(4, 1, 5, false), EValorSurrenderResult::Failed);
	TestEqual(TEXT("시간 끝, 안 한 사람은 반대"), EvaluateVote(4, 0, 5, true), EValorSurrenderResult::Failed);
	TestEqual(TEXT("시간 끝 직전에 다 찬성이면 통과"), EvaluateVote(5, 0, 5, true), EValorSurrenderResult::Passed);
	TestEqual(TEXT("반대한 사람이 나가 4/4: 반대는 남는다(실패)"), EvaluateVote(4, 1, 4, false), EValorSurrenderResult::Failed);
	TestEqual(TEXT("투표할 사람이 없으면 실패"), EvaluateVote(0, 0, 0, false), EValorSurrenderResult::Failed);

	TestTrue(TEXT("이른 라운드 문구에 라운드"), GetBlockMessage(EValorSurrenderBlock::TooEarly, 5).Contains(TEXT("ROUND 5")));
	TestTrue(TEXT("가능하면 문구 없음"), GetBlockMessage(EValorSurrenderBlock::None, 5).IsEmpty());

	// 채팅 명령.
	TestTrue(TEXT("/ff"), IsChatCommand(TEXT("/ff")));
	TestTrue(TEXT("대문자·공백"), IsChatCommand(TEXT("  /FF ")));
	TestTrue(TEXT("/surrender"), IsChatCommand(TEXT("/Surrender")));
	TestTrue(TEXT("/concede"), IsChatCommand(TEXT("/concede")));
	TestFalse(TEXT("ff는 그냥 채팅"), IsChatCommand(TEXT("ff")));
	TestFalse(TEXT("뒤에 글이 붙으면 채팅"), IsChatCommand(TEXT("/ff now")));
	return true;
}

#endif
