#include "Player/ValorBotTypes.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// 연습용 봇 규칙: 글자 → 행동·실력, 실력 단계 차이, 조준 회전(각속도 제한), 오차 줄이기, 점사 길이, 구매 고르기.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorBotRulesTest, "Valor.Bots.Rules", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorBotRulesTest::RunTest(const FString& Parameters)
{
	// 글자(대소문자 무시).
	EValorBotBehavior Behavior = EValorBotBehavior::Idle;
	TestTrue(TEXT("fight 읽기"), ValorBotRules::ParseBehavior(TEXT(" fight "), Behavior) && Behavior == EValorBotBehavior::Fight);
	TestTrue(TEXT("HUNT 읽기"), ValorBotRules::ParseBehavior(TEXT("HUNT"), Behavior) && Behavior == EValorBotBehavior::Hunt);
	TestFalse(TEXT("모르는 글자는 거부, 값 유지"), ValorBotRules::ParseBehavior(TEXT("dance"), Behavior));
	TestEqual(TEXT("거부 뒤 값 유지"), Behavior, EValorBotBehavior::Hunt);
	EValorBotSkill Skill = EValorBotSkill::Normal;
	TestTrue(TEXT("hard 읽기"), ValorBotRules::ParseSkill(TEXT("hard"), Skill) && Skill == EValorBotSkill::Hard);
	TestFalse(TEXT("빈 글자 거부"), ValorBotRules::ParseSkill(TEXT(""), Skill));
	TestFalse(TEXT("Idle·Strafe는 쏘지 않는다"), ValorBotRules::BehaviorFights(EValorBotBehavior::Idle) || ValorBotRules::BehaviorFights(EValorBotBehavior::Strafe));
	TestTrue(TEXT("Fight·Hunt는 쏜다"), ValorBotRules::BehaviorFights(EValorBotBehavior::Fight) && ValorBotRules::BehaviorFights(EValorBotBehavior::Hunt));

	// 실력: 어려울수록 빨리 반응하고, 덜 빗나가고, 빨리 돌리고, 머리를 더 노린다.
	const FValorBotSkillProfile Easy = ValorBotRules::GetSkillProfile(EValorBotSkill::Easy);
	const FValorBotSkillProfile Normal = ValorBotRules::GetSkillProfile(EValorBotSkill::Normal);
	const FValorBotSkillProfile Hard = ValorBotRules::GetSkillProfile(EValorBotSkill::Hard);
	TestTrue(TEXT("반응 Easy > Normal > Hard"), Easy.ReactionSeconds > Normal.ReactionSeconds && Normal.ReactionSeconds > Hard.ReactionSeconds);
	TestTrue(TEXT("오차 Easy > Normal > Hard"), Easy.InitialAimErrorDegrees > Normal.InitialAimErrorDegrees && Normal.InitialAimErrorDegrees > Hard.InitialAimErrorDegrees);
	TestTrue(TEXT("회전 Easy < Normal < Hard"), Easy.TurnRateDegreesPerSecond < Normal.TurnRateDegreesPerSecond && Normal.TurnRateDegreesPerSecond < Hard.TurnRateDegreesPerSecond);
	TestTrue(TEXT("머리 Easy < Normal < Hard"), Easy.HeadshotChance < Normal.HeadshotChance && Normal.HeadshotChance < Hard.HeadshotChance);

	// 조준 회전: 한 번에 최대 각도만큼만, 대각선도 같은 각속도. 가까우면 바로 도착. 경계(-180/180)를 짧은 쪽으로.
	const FRotator Step = ValorBotRules::StepAimToward(FRotator(0.0f, 0.0f, 0.0f), FRotator(0.0f, 90.0f, 0.0f), 10.0f);
	TestTrue(TEXT("90도 중 10도만"), FMath::IsNearlyEqual(Step.Yaw, 10.0f, 0.01f) && FMath::IsNearlyZero(Step.Pitch, 0.01f));
	const FRotator Diagonal = ValorBotRules::StepAimToward(FRotator::ZeroRotator, FRotator(30.0f, 40.0f, 0.0f), 10.0f);
	TestTrue(TEXT("대각선 3:4 → (6, 8)"), FMath::IsNearlyEqual(Diagonal.Pitch, 6.0f, 0.01f) && FMath::IsNearlyEqual(Diagonal.Yaw, 8.0f, 0.01f));
	const FRotator Arrive = ValorBotRules::StepAimToward(FRotator(0.0f, 10.0f, 0.0f), FRotator(1.0f, 12.0f, 0.0f), 10.0f);
	TestTrue(TEXT("가까우면 도착"), FMath::IsNearlyEqual(Arrive.Yaw, 12.0f, 0.01f) && FMath::IsNearlyEqual(Arrive.Pitch, 1.0f, 0.01f));
	const FRotator Wrap = ValorBotRules::StepAimToward(FRotator(0.0f, 175.0f, 0.0f), FRotator(0.0f, -175.0f, 0.0f), 4.0f);
	TestTrue(TEXT("175 → -175는 +쪽으로 돈다"), FMath::IsNearlyEqual(Wrap.Yaw, 179.0f, 0.01f));
	TestTrue(TEXT("두 방향 사이 각도"), FMath::IsNearlyEqual(ValorBotRules::AngleBetweenDegrees(FRotator(0, 0, 0), FRotator(0, 30, 0)), 30.0f, 0.01f));

	// 오차: 반감기만큼 지나면 목표와의 차이가 절반.
	const FVector2D Half = ValorBotRules::DecayAimError(FVector2D(4.0, 0.0), FVector2D::ZeroVector, 0.2f, 0.2f);
	TestTrue(TEXT("반감기 = 절반"), Half.Equals(FVector2D(2.0, 0.0), 0.001));
	const FVector2D Toward = ValorBotRules::DecayAimError(FVector2D(4.0, 0.0), FVector2D(0.0, 2.0), 0.4f, 0.2f);
	TestTrue(TEXT("두 반감기 = 1/4 남음"), Toward.Equals(FVector2D(1.0, 1.5), 0.001));

	// 점사: 가까우면 길게, 멀면 짧게.
	TestEqual(TEXT("5m = 기본 + 2"), ValorBotRules::PickBurstShots(500.0f, Normal), Normal.BurstShots + 2);
	TestEqual(TEXT("15m = 기본"), ValorBotRules::PickBurstShots(1500.0f, Normal), Normal.BurstShots);
	TestEqual(TEXT("30m = 2발"), ValorBotRules::PickBurstShots(3000.0f, Normal), 2);

	// 구매: 0 스펙터 1600, 1 밴달 2900, 2 오퍼레이터 4700, 3 쇼티 300, 4 팬텀 2900. 실드 0 경량 400/25, 1 중형 1000/50.
	const TArray<FValorBotShopItem> Weapons = {
		{EValorWeaponCategory::SMG, 1600}, {EValorWeaponCategory::Rifle, 2900}, {EValorWeaponCategory::Sniper, 4700},
		{EValorWeaponCategory::Shotgun, 300}, {EValorWeaponCategory::Rifle, 2900}};
	const TArray<FValorBotShieldItem> Shields = {{400, 25.0f}, {1000, 50.0f}};
	int32 WeaponIndex = INDEX_NONE;
	int32 ShieldIndex = INDEX_NONE;

	ValorBotRules::PickLoadout(Weapons, Shields, 9000, INDEX_NONE, 0.0f, WeaponIndex, ShieldIndex);
	TestEqual(TEXT("9000: 소총(앞의 밴달), 저격총은 안 삼"), WeaponIndex, 1);
	TestEqual(TEXT("9000: 중형 실드"), ShieldIndex, 1);

	ValorBotRules::PickLoadout(Weapons, Shields, 3300, INDEX_NONE, 0.0f, WeaponIndex, ShieldIndex);
	TestTrue(TEXT("3300: 밴달 + 경량"), WeaponIndex == 1 && ShieldIndex == 0);

	ValorBotRules::PickLoadout(Weapons, Shields, 2000, INDEX_NONE, 0.0f, WeaponIndex, ShieldIndex);
	TestTrue(TEXT("2000: 스펙터 + 경량"), WeaponIndex == 0 && ShieldIndex == 0);

	ValorBotRules::PickLoadout(Weapons, Shields, 800, INDEX_NONE, 0.0f, WeaponIndex, ShieldIndex);
	TestTrue(TEXT("800: 쇼티 + 경량"), WeaponIndex == 3 && ShieldIndex == 0);

	ValorBotRules::PickLoadout(Weapons, Shields, 5000, ValorBotRules::GetCategoryRank(EValorWeaponCategory::Rifle), 50.0f, WeaponIndex, ShieldIndex);
	TestTrue(TEXT("소총·중형 실드를 이미 가짐: 아무것도 안 삼"), WeaponIndex == INDEX_NONE && ShieldIndex == INDEX_NONE);

	ValorBotRules::PickLoadout(Weapons, Shields, 200, INDEX_NONE, 0.0f, WeaponIndex, ShieldIndex);
	TestTrue(TEXT("200: 아무것도 못 삼"), WeaponIndex == INDEX_NONE && ShieldIndex == INDEX_NONE);
	return true;
}

#endif
