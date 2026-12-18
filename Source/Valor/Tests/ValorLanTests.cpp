#include "Misc/AutomationTest.h"
#include "Session/ValorLanTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

// 같은 망 서버 목록(8-3)의 이름·상태 문구. 실제 알림·찾기는 Valor.Tools.Lan.*(데디 서버 + 클라 둘)로 확인한다.

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorLanRulesTest, "Valor.Session.Lan", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorLanRulesTest::RunTest(const FString& Parameters)
{
	using namespace ValorLanRules;

	TestEqual(TEXT("대문자로"), SanitizeServerName(TEXT("my server")), FString(TEXT("MY SERVER")));
	TestEqual(TEXT("허용하지 않는 글자 뺌"), SanitizeServerName(TEXT("a<b>!c_d-e")), FString(TEXT("ABC_D-E")));
	TestEqual(TEXT("비면 기본 이름"), SanitizeServerName(TEXT("  !!  ")), FString(TEXT("VALOR SERVER")));
	TestEqual(TEXT("24자까지"), SanitizeServerName(TEXT("ABCDEFGHIJKLMNOPQRSTUVWXYZ")).Len(), MaxNameLength);

	TestEqual(TEXT("데스매치"), BuildStatus(false, EValorRoundPhase::Combat, 0, 0, 0), FString(TEXT("DEATHMATCH")));
	TestEqual(TEXT("대기실"), BuildStatus(true, EValorRoundPhase::WaitingToStart, 0, 0, 0), FString(TEXT("LOBBY")));
	TestEqual(TEXT("요원 선택"), BuildStatus(true, EValorRoundPhase::AgentSelect, 0, 0, 0), FString(TEXT("AGENT SELECT")));
	TestEqual(TEXT("라운드"), BuildStatus(true, EValorRoundPhase::Combat, 3, 2, 1), FString(TEXT("ROUND 3  2:1")));
	TestEqual(TEXT("경기 끝"), BuildStatus(true, EValorRoundPhase::MatchEnd, 24, 13, 11), FString(TEXT("MATCH END  13:11")));

	FValorLanServer Server;
	Server.Name = TEXT("HOME");
	Server.Players = 2;
	Server.MaxPlayers = 10;
	Server.Status = TEXT("LOBBY");
	Server.PingMs = 12;
	TestEqual(TEXT("메뉴 한 줄"), FormatRow(Server), FString(TEXT("HOME   2/10   LOBBY   12 MS")));
	return true;
}

#endif
