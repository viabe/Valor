#include "Misc/AutomationTest.h"
#include "ValorMatchGameMode.h"
#include "ValorMatchTypes.h"
#include "AbilitySystem/ValorAgentTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

// 경기 규칙의 순수 계산(경제·승리 조건·공수·팀 배정·스폰 나누기)을 검증한다.
// 실제 라운드 진행·상점은 개발 도구 Valor.Tools.MatchFlow(-game, ?game=Match)로 확인한다.
// 실행: 콘솔 "Automation RunTests Valor.Match".

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorMatchEconomyTest, "Valor.Match.Rules.Economy", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorMatchEconomyTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("승리 3000"), ValorMatchRules::ComputeRoundReward(true, 0), 3000);
	TestEqual(TEXT("1연패 1900"), ValorMatchRules::ComputeRoundReward(false, 1), 1900);
	TestEqual(TEXT("2연패 2400"), ValorMatchRules::ComputeRoundReward(false, 2), 2400);
	TestEqual(TEXT("3연패 2900"), ValorMatchRules::ComputeRoundReward(false, 3), 2900);
	TestEqual(TEXT("5연패도 2900"), ValorMatchRules::ComputeRoundReward(false, 5), 2900);
	TestEqual(TEXT("상한 9000"), ValorMatchRules::ClampCredits(9500), 9000);
	TestEqual(TEXT("음수 없음"), ValorMatchRules::ClampCredits(-100), 0);

	// 권총이 상점에 없으면 시작 크레딧을 가장 싼 총 값까지 올린다(800 → 버키 850). 권총이 있으면 800 그대로.
	TestEqual(TEXT("권총 없음: 가장 싼 총 850"), ValorMatchRules::ComputeEconomyResetCredits(800, false, 850), 850);
	TestEqual(TEXT("권총 있음: 800"), ValorMatchRules::ComputeEconomyResetCredits(800, true, 850), 800);
	TestEqual(TEXT("가장 싼 총이 800보다 싸면 800"), ValorMatchRules::ComputeEconomyResetCredits(800, false, 500), 800);
	TestEqual(TEXT("상점이 비면 800"), ValorMatchRules::ComputeEconomyResetCredits(800, false, 0), 800);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorMatchWinnerTest, "Valor.Match.Rules.MatchWinner", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorMatchWinnerTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("12:5 진행 중"), ValorMatchRules::GetMatchWinner(12, 5), EValorTeam::None);
	TestEqual(TEXT("13:5 A 승"), ValorMatchRules::GetMatchWinner(13, 5), EValorTeam::TeamA);
	TestEqual(TEXT("11:13 B 승"), ValorMatchRules::GetMatchWinner(11, 13), EValorTeam::TeamB);
	TestEqual(TEXT("13:12 연장 진행 중(2점 차 필요)"), ValorMatchRules::GetMatchWinner(13, 12), EValorTeam::None);
	TestEqual(TEXT("14:12 A 승"), ValorMatchRules::GetMatchWinner(14, 12), EValorTeam::TeamA);
	TestEqual(TEXT("15:15 진행 중"), ValorMatchRules::GetMatchWinner(15, 15), EValorTeam::None);
	TestEqual(TEXT("15:17 B 승"), ValorMatchRules::GetMatchWinner(15, 17), EValorTeam::TeamB);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorMatchSidesTest, "Valor.Match.Rules.Sides", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorMatchSidesTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("1라운드 A 공격"), ValorMatchRules::GetAttackingTeam(1), EValorTeam::TeamA);
	TestEqual(TEXT("12라운드 A 공격"), ValorMatchRules::GetAttackingTeam(12), EValorTeam::TeamA);
	TestEqual(TEXT("13라운드(후반) B 공격"), ValorMatchRules::GetAttackingTeam(13), EValorTeam::TeamB);
	TestEqual(TEXT("24라운드 B 공격"), ValorMatchRules::GetAttackingTeam(24), EValorTeam::TeamB);
	TestEqual(TEXT("25라운드(연장 1) A 공격"), ValorMatchRules::GetAttackingTeam(25), EValorTeam::TeamA);
	TestEqual(TEXT("26라운드(연장 2) B 공격"), ValorMatchRules::GetAttackingTeam(26), EValorTeam::TeamB);
	TestFalse(TEXT("24라운드는 연장 아님"), ValorMatchRules::IsOvertimeRound(24));
	TestTrue(TEXT("25라운드는 연장"), ValorMatchRules::IsOvertimeRound(25));
	TestTrue(TEXT("1라운드 경제 초기화"), ValorMatchRules::IsEconomyResetRound(1));
	TestTrue(TEXT("13라운드 경제 초기화"), ValorMatchRules::IsEconomyResetRound(13));
	TestFalse(TEXT("2라운드는 초기화 아님"), ValorMatchRules::IsEconomyResetRound(2));
	TestFalse(TEXT("25라운드는 초기화 아님(연장은 크레딧만 5000)"), ValorMatchRules::IsEconomyResetRound(25));

	// 재접속: 경기 중에만 자리를 남기고, 장비는 구매 단계에 나갔을 때만 남긴다.
	TestFalse(TEXT("경기 전 대기실은 자리를 남기지 않음"), ValorMatchRules::ShouldKeepDisconnectedPlayer(0, EValorRoundPhase::WaitingToStart));
	TestTrue(TEXT("요원 선택(0라운드)은 남김"), ValorMatchRules::ShouldKeepDisconnectedPlayer(0, EValorRoundPhase::AgentSelect));
	TestTrue(TEXT("구매 단계는 남김"), ValorMatchRules::ShouldKeepDisconnectedPlayer(3, EValorRoundPhase::BuyPhase));
	TestTrue(TEXT("교전은 남김"), ValorMatchRules::ShouldKeepDisconnectedPlayer(3, EValorRoundPhase::Combat));
	TestTrue(TEXT("라운드 끝은 남김"), ValorMatchRules::ShouldKeepDisconnectedPlayer(3, EValorRoundPhase::RoundEnd));
	TestFalse(TEXT("경기 끝은 남기지 않음"), ValorMatchRules::ShouldKeepDisconnectedPlayer(13, EValorRoundPhase::MatchEnd));
	TestTrue(TEXT("구매 단계에 나가면 장비를 남김"), ValorMatchRules::ShouldKeepLoadoutOnLeave(EValorRoundPhase::BuyPhase));
	TestFalse(TEXT("교전 중에 나가면 장비 없음"), ValorMatchRules::ShouldKeepLoadoutOnLeave(EValorRoundPhase::Combat));
	TestFalse(TEXT("설치 뒤에 나가면 장비 없음"), ValorMatchRules::ShouldKeepLoadoutOnLeave(EValorRoundPhase::SpikePlanted));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorMatchTeamsAndSpawnsTest, "Valor.Match.Rules.TeamsAndSpawns", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorMatchTeamsAndSpawnsTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("0:0 → A"), AValorMatchGameMode::PickTeamForNewPlayer(0, 0), EValorTeam::TeamA);
	TestEqual(TEXT("1:0 → B"), AValorMatchGameMode::PickTeamForNewPlayer(1, 0), EValorTeam::TeamB);
	TestEqual(TEXT("1:1 → A"), AValorMatchGameMode::PickTeamForNewPlayer(1, 1), EValorTeam::TeamA);
	TestEqual(TEXT("3:4 → A"), AValorMatchGameMode::PickTeamForNewPlayer(3, 4), EValorTeam::TeamA);
	TestEqual(TEXT("상대 팀"), ValorTeams::GetOpposingTeam(EValorTeam::TeamA), EValorTeam::TeamB);
	TestEqual(TEXT("팀 없음의 상대는 없음"), ValorTeams::GetOpposingTeam(EValorTeam::None), EValorTeam::None);

	// 시작점 6개: 왼쪽 무리 3개(x ≈ 0), 오른쪽 무리 3개(x ≈ 3000). 서로 먼 두 점 기준으로 나뉘어야 한다.
	const TArray<FVector> Locations = {
		FVector(0, 0, 0), FVector(100, 200, 0), FVector(-50, -150, 0),
		FVector(3000, 0, 0), FVector(3100, 150, 0), FVector(2950, -200, 0)};
	TArray<int32> Groups;
	AValorMatchGameMode::SplitSpawnGroups(Locations, Groups);
	TestEqual(TEXT("무리 수만큼 결과"), Groups.Num(), Locations.Num());
	TestTrue(TEXT("왼쪽 셋은 같은 무리"), Groups[0] == Groups[1] && Groups[1] == Groups[2]);
	TestTrue(TEXT("오른쪽 셋은 같은 무리"), Groups[3] == Groups[4] && Groups[4] == Groups[5]);
	TestTrue(TEXT("두 무리는 다르다"), Groups[0] != Groups[3]);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorSpikeRulesTest, "Valor.Match.Rules.Spike", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorSpikeRulesTest::RunTest(const FString& Parameters)
{
	// 전멸 판정(공격 = TeamA).
	TestEqual(TEXT("설치 전 공격 전멸 → 수비 승"), ValorMatchRules::GetEliminationWinner(true, false, false, EValorTeam::TeamA), EValorTeam::TeamB);
	TestEqual(TEXT("설치 전 수비 전멸 → 공격 승"), ValorMatchRules::GetEliminationWinner(false, true, false, EValorTeam::TeamA), EValorTeam::TeamA);
	TestEqual(TEXT("설치 뒤 공격 전멸 → 계속(해체해야 함)"), ValorMatchRules::GetEliminationWinner(true, false, true, EValorTeam::TeamA), EValorTeam::None);
	TestEqual(TEXT("설치 뒤 수비 전멸 → 공격 승"), ValorMatchRules::GetEliminationWinner(false, true, true, EValorTeam::TeamA), EValorTeam::TeamA);
	TestEqual(TEXT("아무도 전멸 안 함"), ValorMatchRules::GetEliminationWinner(false, false, false, EValorTeam::TeamB), EValorTeam::None);

	// 설치: 누르는 동안 쌓이고 끊기면 0.
	TestEqual(TEXT("설치 진행"), ValorSpikeRules::AdvancePlant(1.0f, 0.5f, true), 1.5f);
	TestEqual(TEXT("설치 끊김"), ValorSpikeRules::AdvancePlant(3.9f, 0.1f, false), 0.0f);

	// 모델 펼침: 설치 진행 비율 그대로(0~1로 자름).
	TestEqual(TEXT("펼침 시작"), ValorSpikeRules::GetDeployFraction(0.0f, 4.0f), 0.0f);
	TestEqual(TEXT("펼침 절반"), ValorSpikeRules::GetDeployFraction(2.0f, 4.0f), 0.5f);
	TestEqual(TEXT("펼침 끝(넘어도 1)"), ValorSpikeRules::GetDeployFraction(4.3f, 4.0f), 1.0f);

	// 클라 화면 진행: 로컬 시간으로 앞서되 복제 값 + 0.25초까지, 뒤처지면 따라잡고, 복제 값 0이면 0.
	TestEqual(TEXT("화면 진행: 로컬로 앞섬"), ValorSpikeRules::SmoothPlantDisplay(1.0f, 1.0f, 0.1f), 1.1f);
	TestEqual(TEXT("화면 진행: 앞서는 한도"), ValorSpikeRules::SmoothPlantDisplay(1.2f, 1.0f, 0.1f), 1.25f);
	TestEqual(TEXT("화면 진행: 뒤처지면 따라잡음"), ValorSpikeRules::SmoothPlantDisplay(0.5f, 2.0f, 0.01f), 2.0f);
	TestEqual(TEXT("화면 진행: 끊기면 0"), ValorSpikeRules::SmoothPlantDisplay(3.0f, 0.0f, 0.1f), 0.0f);

	// 떨어질 때: 중력으로 내려와 땅(0)에서 멈춘다.
	float FallVelocity = 0.0f;
	float Height = ValorSpikeRules::AdvanceDropFall(70.0f, FallVelocity, 0.1f);
	TestTrue(TEXT("떨어지는 중"), Height < 70.0f && Height > 0.0f && FallVelocity > 0.0f);
	for (int32 Step = 0; Step < 20; ++Step)
	{
		Height = ValorSpikeRules::AdvanceDropFall(Height, FallVelocity, 0.05f);
	}
	TestEqual(TEXT("땅에서 멈춤"), Height, 0.0f);
	TestEqual(TEXT("멈추면 속도 0"), FallVelocity, 0.0f);

	// 해체(7초): 절반(3.5초)을 넘기면 저장되고, 끊기면 저장 지점으로 돌아간다.
	float Checkpoint = 0.0f;
	float Progress = ValorSpikeRules::AdvanceDefuse(0.0f, Checkpoint, 3.0f, true, 7.0f);
	TestEqual(TEXT("해체 3초"), Progress, 3.0f);
	TestEqual(TEXT("절반 전에는 저장 없음"), Checkpoint, 0.0f);
	Progress = ValorSpikeRules::AdvanceDefuse(Progress, Checkpoint, 0.1f, false, 7.0f);
	TestEqual(TEXT("절반 전에 끊기면 0"), Progress, 0.0f);
	Progress = ValorSpikeRules::AdvanceDefuse(0.0f, Checkpoint, 4.0f, true, 7.0f);
	TestEqual(TEXT("절반 넘김 → 저장 3.5"), Checkpoint, 3.5f);
	Progress = ValorSpikeRules::AdvanceDefuse(Progress, Checkpoint, 0.1f, false, 7.0f);
	TestEqual(TEXT("끊기면 3.5부터"), Progress, 3.5f);
	Progress = ValorSpikeRules::AdvanceDefuse(Progress, Checkpoint, 3.5f, true, 7.0f);
	TestEqual(TEXT("이어서 7초 완료"), Progress, 7.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorAbilityRulesTest, "Valor.Match.Rules.Abilities", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorAbilityRulesTest::RunTest(const FString& Parameters)
{
	// 라운드 시작 충전: 경제 초기화면 무료 충전만, 아니면 남은 것 유지 + 무료 충전만큼은 채움.
	TestEqual(TEXT("1라운드 시그니처: 무료 1"), ValorAbilityRules::ChargesAtRoundStart(0, 1, 1, true), 1);
	TestEqual(TEXT("1라운드 일반 스킬: 0"), ValorAbilityRules::ChargesAtRoundStart(2, 0, 2, true), 0);
	TestEqual(TEXT("다음 라운드: 남은 2 유지"), ValorAbilityRules::ChargesAtRoundStart(2, 0, 2, false), 2);
	TestEqual(TEXT("다음 라운드 시그니처: 썼으면 다시 1"), ValorAbilityRules::ChargesAtRoundStart(0, 1, 1, false), 1);
	TestEqual(TEXT("최대를 넘지 않음"), ValorAbilityRules::ChargesAtRoundStart(5, 0, 2, false), 2);

	// 구매: 판매 칸, 최대 미만, 크레딧 충분.
	TestTrue(TEXT("살 수 있음"), ValorAbilityRules::CanBuyCharge(0, 2, 100, 100));
	TestFalse(TEXT("최대면 못 삼"), ValorAbilityRules::CanBuyCharge(2, 2, 100, 9000));
	TestFalse(TEXT("돈 부족"), ValorAbilityRules::CanBuyCharge(0, 2, 200, 199));
	TestFalse(TEXT("판매하지 않는 칸(가격 0)"), ValorAbilityRules::CanBuyCharge(0, 1, 0, 9000));

	// 궁극기 포인트는 필요 포인트에서 멈춘다.
	TestEqual(TEXT("포인트 +1"), ValorAbilityRules::AddUltimatePoints(3, 1, 6), 4);
	TestEqual(TEXT("필요 포인트에서 멈춤"), ValorAbilityRules::AddUltimatePoints(6, 1, 6), 6);

	// 요원 자동 배정: 같은 팀이 확정하지 않은 첫 요원, 다 쓰였으면 첫 요원.
	const UClass* AgentA = UValorAgentDefinition::StaticClass();
	const UClass* AgentB = UObject::StaticClass();
	TestEqual(TEXT("아무도 안 씀 → 첫 요원"), ValorAbilityRules::PickFallbackAgent({AgentA, AgentB}, {}), AgentA);
	TestEqual(TEXT("첫 요원이 쓰임 → 다음"), ValorAbilityRules::PickFallbackAgent({AgentA, AgentB}, {AgentA}), AgentB);
	TestEqual(TEXT("다 쓰임 → 첫 요원(중복 허용)"), ValorAbilityRules::PickFallbackAgent({AgentA, AgentB}, {AgentA, AgentB}), AgentA);
	TestNull(TEXT("목록이 비면 없음"), ValorAbilityRules::PickFallbackAgent({}, {}));

	// 섬광: 정면(60도 안) 전부, 옆(110도 안) 일부, 뒤 없음, 가려지거나 반경 밖이면 없음.
	TestEqual(TEXT("섬광 정면"), ValorAbilityRules::ComputeFlashSeconds(20.0f, true, 500.0f, 2500.0f, 1.75f, 0.6f), 1.75f);
	TestEqual(TEXT("섬광 옆"), ValorAbilityRules::ComputeFlashSeconds(90.0f, true, 500.0f, 2500.0f, 1.75f, 0.6f), 0.6f);
	TestEqual(TEXT("섬광 뒤"), ValorAbilityRules::ComputeFlashSeconds(150.0f, true, 500.0f, 2500.0f, 1.75f, 0.6f), 0.0f);
	TestEqual(TEXT("섬광 가려짐"), ValorAbilityRules::ComputeFlashSeconds(10.0f, false, 500.0f, 2500.0f, 1.75f, 0.6f), 0.0f);
	TestEqual(TEXT("섬광 반경 밖"), ValorAbilityRules::ComputeFlashSeconds(10.0f, true, 3000.0f, 2500.0f, 1.75f, 0.6f), 0.0f);
	return true;
}

// 점수판·어시스트 규칙: 13.10 어시스트 조건, 섬광·정찰·회복 어시스트 시간, 전투 점수(처치·연속 처치·ACS).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorScoreRulesTest, "Valor.Match.Rules.Score", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorScoreRulesTest::RunTest(const FString& Parameters)
{
	// 최근 3초 피해: 1초에 20, 5초에 15 → 6초 처치 기준 15.
	const TArray<ValorScoreRules::FDamageHit> Hits = { { 1.0, 20.0f }, { 5.0, 15.0f } };
	TestEqual(TEXT("최근 3초 피해"), ValorScoreRules::SumRecentDamage(Hits, 6.0), 15.0f);

	TestTrue(TEXT("언제든 50 이상 = 어시스트"), ValorScoreRules::QualifiesForDamageAssist(50.0f, 0.0f));
	TestFalse(TEXT("49는 최근 피해 없으면 아님"), ValorScoreRules::QualifiesForDamageAssist(49.0f, 0.0f));
	TestTrue(TEXT("3초 안에 10 넘게 = 어시스트"), ValorScoreRules::QualifiesForDamageAssist(20.0f, 11.0f));
	TestFalse(TEXT("3초 안에 정확히 10은 아님(10 넘게)"), ValorScoreRules::QualifiesForDamageAssist(20.0f, 10.0f));

	TestTrue(TEXT("섬광 중 처치"), ValorScoreRules::QualifiesForUtilityAssist(10.0, 9.5));
	TestTrue(TEXT("섬광 끝나고 1초 안"), ValorScoreRules::QualifiesForUtilityAssist(10.0, 11.0));
	TestFalse(TEXT("섬광 끝나고 1초 지남"), ValorScoreRules::QualifiesForUtilityAssist(10.0, 11.2));
	TestFalse(TEXT("기록 없음"), ValorScoreRules::QualifiesForUtilityAssist(-1000.0, 5.0));
	TestTrue(TEXT("회복 끝나고 10초 안"), ValorScoreRules::QualifiesForHealAssist(10.0, 19.9));
	TestFalse(TEXT("회복 끝나고 10초 지남"), ValorScoreRules::QualifiesForHealAssist(10.0, 20.5));

	// 처치 점수: 남은 적 5/4/3/2/1명 → 150/130/110/90/70.
	TestEqual(TEXT("5명 중 첫 처치"), ValorScoreRules::ComputeKillScore(5), 150);
	TestEqual(TEXT("4명"), ValorScoreRules::ComputeKillScore(4), 130);
	TestEqual(TEXT("3명"), ValorScoreRules::ComputeKillScore(3), 110);
	TestEqual(TEXT("2명"), ValorScoreRules::ComputeKillScore(2), 90);
	TestEqual(TEXT("마지막 1명"), ValorScoreRules::ComputeKillScore(1), 70);
	TestEqual(TEXT("5명보다 많아도 150"), ValorScoreRules::ComputeKillScore(7), 150);
	TestEqual(TEXT("첫 처치는 추가 점수 없음"), ValorScoreRules::ComputeMultiKillBonus(1), 0);
	TestEqual(TEXT("두 번째 처치 +50"), ValorScoreRules::ComputeMultiKillBonus(2), 50);
	TestEqual(TEXT("세 번째 처치 +50"), ValorScoreRules::ComputeMultiKillBonus(3), 50);
	TestEqual(TEXT("ACS = 합 / 라운드"), ValorScoreRules::ComputeAverageCombatScore(450, 3), 150);
	TestEqual(TEXT("라운드 0이면 합"), ValorScoreRules::ComputeAverageCombatScore(90, 0), 90);
	return true;
}

#endif
