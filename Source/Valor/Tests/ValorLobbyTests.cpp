#include "Misc/AutomationTest.h"
#include "ValorMatchTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

// 대기실 팀 바꾸기(7-7) 규칙의 순수 계산. 실제 흐름은 Valor.Tools.LobbyTeam.Server/ClientA/ClientB(데디 서버 + 클라 둘)로 확인한다.

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorLobbyRulesTest, "Valor.Match.Rules.LobbyTeam", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorLobbyRulesTest::RunTest(const FString& Parameters)
{
	using namespace ValorLobbyRules;
	const EValorRoundPhase Waiting = EValorRoundPhase::WaitingToStart;

	TestEqual(TEXT("대기실, 빈 팀으로"), CanSwitchTeam(Waiting, 0, EValorTeam::TeamA, 0), EValorTeamSwitchBlock::None);
	TestEqual(TEXT("대기실, 4명인 팀으로"), CanSwitchTeam(Waiting, 0, EValorTeam::TeamB, 4), EValorTeamSwitchBlock::None);
	TestEqual(TEXT("5명이면 꽉 참"), CanSwitchTeam(Waiting, 0, EValorTeam::TeamA, 5), EValorTeamSwitchBlock::TeamFull);
	TestEqual(TEXT("팀 크기를 줄이면 그만큼"), CanSwitchTeam(Waiting, 0, EValorTeam::TeamA, 1, 1), EValorTeamSwitchBlock::TeamFull);
	TestEqual(TEXT("팀 없음"), CanSwitchTeam(Waiting, 0, EValorTeam::None, 0), EValorTeamSwitchBlock::NoTeam);
	TestEqual(TEXT("요원 선택 중"), CanSwitchTeam(EValorRoundPhase::AgentSelect, 0, EValorTeam::TeamA, 0), EValorTeamSwitchBlock::NotInLobby);
	TestEqual(TEXT("구매 단계"), CanSwitchTeam(EValorRoundPhase::BuyPhase, 1, EValorTeam::TeamA, 0), EValorTeamSwitchBlock::NotInLobby);
	TestEqual(TEXT("교전"), CanSwitchTeam(EValorRoundPhase::Combat, 3, EValorTeam::TeamA, 0), EValorTeamSwitchBlock::NotInLobby);
	TestEqual(TEXT("경기 끝"), CanSwitchTeam(EValorRoundPhase::MatchEnd, 13, EValorTeam::TeamA, 0), EValorTeamSwitchBlock::NotInLobby);
	// 대기 단계라도 라운드가 있으면(데스매치는 라운드가 없어 여기 오지 않는다) 경기 중으로 본다.
	TestEqual(TEXT("대기 단계지만 라운드 진행 중"), CanSwitchTeam(Waiting, 2, EValorTeam::TeamA, 0), EValorTeamSwitchBlock::NotInLobby);

	TestEqual(TEXT("바꿈 문구"), GetSwitchMessage(EValorTeamSwitchBlock::None, EValorTeam::TeamB), FString(TEXT("YOU JOINED TEAM B")));
	TestTrue(TEXT("꽉 참 문구에 팀"), GetSwitchMessage(EValorTeamSwitchBlock::TeamFull, EValorTeam::TeamA).Contains(TEXT("TEAM A")));
	TestTrue(TEXT("대기실 아님 문구"), GetSwitchMessage(EValorTeamSwitchBlock::NotInLobby, EValorTeam::TeamA).Contains(TEXT("LOBBY")));
	return true;
}

#endif
