#include "ValorMatchSummary.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// 라운드 기록·MVP 규칙(8-4): MVP 고르기(점수 → 처치 → 적은 죽음 → 이름, 0점 제외, 팀 거르기), 라운드 칸 글자.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorMatchSummaryTest, "Valor.Match.Summary", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorMatchSummaryTest::RunTest(const FString& Parameters)
{
	using namespace ValorMatchSummary;

	auto Make = [](const TCHAR* Name, EValorTeam Team, int32 Score, int32 Kills, int32 Deaths)
	{
		FValorMvpCandidate Candidate;
		Candidate.Name = Name;
		Candidate.Team = Team;
		Candidate.CombatScore = Score;
		Candidate.Kills = Kills;
		Candidate.Deaths = Deaths;
		return Candidate;
	};

	TestEqual(TEXT("빈 목록 → 없음"), PickMvp({}), static_cast<int32>(INDEX_NONE));
	TestEqual(TEXT("모두 0점 → 없음"), PickMvp({ Make(TEXT("A"), EValorTeam::TeamA, 0, 0, 0), Make(TEXT("B"), EValorTeam::TeamB, 0, 0, 1) }), static_cast<int32>(INDEX_NONE));

	const TArray<FValorMvpCandidate> Players = {
		Make(TEXT("Ana"), EValorTeam::TeamA, 300, 2, 1),
		Make(TEXT("Bo"), EValorTeam::TeamB, 450, 3, 2),
		Make(TEXT("Cy"), EValorTeam::TeamA, 300, 3, 1),
		Make(TEXT("Di"), EValorTeam::TeamB, 100, 1, 0),
	};
	TestEqual(TEXT("점수 1등"), PickMvp(Players), 1);
	TestEqual(TEXT("팀 A: 같은 점수면 처치 많은 쪽"), PickMvp(Players, EValorTeam::TeamA), 2);
	TestEqual(TEXT("팀 B"), PickMvp(Players, EValorTeam::TeamB), 1);

	const TArray<FValorMvpCandidate> Tied = {
		Make(TEXT("Zed"), EValorTeam::TeamA, 200, 2, 3),
		Make(TEXT("Max"), EValorTeam::TeamA, 200, 2, 1),
		Make(TEXT("Amy"), EValorTeam::TeamA, 200, 2, 1),
	};
	TestEqual(TEXT("점수·처치 같으면 죽음 적은 쪽, 그다음 이름 순"), PickMvp(Tied), 2);
	TestEqual(TEXT("없는 팀 → 없음"), PickMvp(Tied, EValorTeam::TeamB), static_cast<int32>(INDEX_NONE));

	TestEqual(TEXT("전멸 E"), GetReasonIcon(EValorRoundEndReason::Elimination), TEXT('E'));
	TestEqual(TEXT("해체 D"), GetReasonIcon(EValorRoundEndReason::SpikeDefused), TEXT('D'));
	TestEqual(TEXT("폭발 S"), GetReasonIcon(EValorRoundEndReason::SpikeDetonated), TEXT('S'));
	TestEqual(TEXT("시간 T"), GetReasonIcon(EValorRoundEndReason::TimeExpired), TEXT('T'));
	return true;
}

#endif
