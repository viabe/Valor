#include "AbilitySystem/ValorAgentTypes.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ValorAbilityCastComponent.h"
#include "Misc/AutomationTest.h"
#include "UI/ValorHUDView.h"
#include "UI/ValorHUDWidget.h"
#include "UI/ValorMainMenuWidget.h"
#include "UI/ValorMenuWidgets.h"
#include "UI/ValorSettingsWidgets.h"
#include "ValorGameState.h"

#if WITH_DEV_AUTOMATION_TESTS

// 화면 값 규칙: 시간·스킬 수량·처치 표시 글자, 창이 열렸을 때 숨길 묶음.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorHUDViewRulesTest, "Valor.HUD.ViewRules", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorHUDViewRulesTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("시간은 올림"), ValorHUDText::FormatTime(64.2f), FString(TEXT("1:05")));
	TestEqual(TEXT("음수는 0"), ValorHUDText::FormatTime(-3.0f), FString(TEXT("0:00")));

	float Recharge = -1.0f;
	FValorAbilitySlotConfig Charged;
	Charged.MaxCharges = 2;
	TestEqual(TEXT("충전 수"), ValorHUDText::GetAbilityAmount(Charged, 2, 0, nullptr, 0.0, Recharge), FString(TEXT("x2")));
	TestEqual(TEXT("재충전이 없으면 진행도 0"), Recharge, 0.0f);

	FValorAbilitySlotConfig Ultimate;
	Ultimate.UltimatePointsRequired = 7;
	TestEqual(TEXT("궁극기 포인트"), ValorHUDText::GetAbilityAmount(Ultimate, 0, 3, nullptr, 0.0, Recharge), FString(TEXT("3/7")));

	FValorAbilitySlotConfig Timed;
	Timed.FreeChargesPerRound = 1;
	Timed.RechargeSeconds = 40.0f;
	FValorAbilityRecharge State;
	State.EndServerTime = 110.0f;
	TestEqual(TEXT("남은 초"), ValorHUDText::GetAbilityAmount(Timed, 0, 0, &State, 100.0, Recharge), FString(TEXT("10s")));
	TestEqual(TEXT("40초 중 30초 지남"), Recharge, 0.75f, 0.001f);
	TestEqual(TEXT("충전이 있으면 재충전을 보이지 않음"), ValorHUDText::GetAbilityAmount(Timed, 1, 0, &State, 100.0, Recharge), FString(TEXT("x1")));

	FValorAbilitySlotConfig ByKills;
	ByKills.FreeChargesPerRound = 1;
	ByKills.RechargeKills = 2;
	FValorAbilityRecharge Kills;
	Kills.Kills = 1;
	TestEqual(TEXT("처치 재충전"), ValorHUDText::GetAbilityAmount(ByKills, 0, 0, &Kills, 100.0, Recharge), FString(TEXT("1/2 KILLS")));
	TestEqual(TEXT("처치 진행도"), Recharge, 0.5f, 0.001f);

	FValorKillFeedEntry Entry;
	TestEqual(TEXT("무기만"), ValorHUDText::GetKillTag(Entry, TEXT("Vandal")), FString(TEXT("VANDAL")));
	Entry.bHeadshot = true;
	Entry.bWallbang = true;
	TestEqual(TEXT("헤드샷·월뱅"), ValorHUDText::GetKillTag(Entry, TEXT("Vandal")), FString(TEXT("VANDAL + HEADSHOT + WALLBANG")));
	TestEqual(TEXT("무기 이름 없음"), ValorHUDText::GetKillTag(Entry, FString()), FString(TEXT("HEADSHOT + WALLBANG")));

	// 보이는 묶음: 위젯은 캔버스 창보다 위에 그려지므로 겹치면 숨겨야 한다.
	auto Check = [this](const TCHAR* What, const FValorHUDWindowState& Windows, bool bMatch, bool bCombat, bool bKillFeed)
	{
		FValorHUDView View;
		ValorHUDViews::ApplyVisibility(Windows, View);
		TestTrue(What, View.bMatchVisible == bMatch && View.bCombatVisible == bCombat && View.bKillFeedVisible == bKillFeed);
	};
	FValorHUDWindowState Playing;
	Check(TEXT("플레이 중: 모두"), Playing, true, true, true);
	FValorHUDWindowState Dead;
	Dead.bAlive = false;
	Check(TEXT("사망: 체력·탄약·스킬만 숨김"), Dead, true, false, true);
	FValorHUDWindowState Shop;
	Shop.bBuyMenu = true;
	Check(TEXT("상점: 점수·시간만"), Shop, true, false, false);
	FValorHUDWindowState Board;
	Board.bScoreboard = true;
	Check(TEXT("점수판: 점수·시간만"), Board, true, false, false);
	FValorHUDWindowState Map;
	Map.bAbilityMap = true;
	Check(TEXT("스킬 지도: 위 가운데만 숨김"), Map, false, true, true);
	FValorHUDWindowState Settings;
	Settings.bSettings = true;
	Check(TEXT("설정 창: 모두 숨김"), Settings, false, false, false);
	FValorHUDWindowState Select;
	Select.bAgentSelect = true;
	Check(TEXT("요원 선택: 모두 숨김"), Select, false, false, false);
	return true;
}

// 위젯 블루프린트: 파일이 있고 부모가 맞으며, C++이 찾는 이름의 위젯이 들어 있다.
// 이름을 바꾸거나 지우면 그 값이 화면에 안 나오므로 경고로 알린다(일부러 뺄 수도 있어 실패로 하지 않는다).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorHUDWidgetNamesTest, "Valor.HUD.WidgetNames", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorHUDWidgetNamesTest::RunTest(const FString& Parameters)
{
#if WITH_EDITOR
	const TPair<const TCHAR*, UClass*> Expected[] = {
		{TEXT("WBP_ValorHUD"), UValorHUDWidget::StaticClass()},
		{TEXT("WBP_ValorAbilitySlot"), UValorAbilitySlotWidget::StaticClass()},
		{TEXT("WBP_ValorWeaponSlot"), UValorWeaponSlotWidget::StaticClass()},
		{TEXT("WBP_ValorKillFeedRow"), UValorKillFeedRowWidget::StaticClass()},
		{TEXT("WBP_ValorMainMenu"), UValorMainMenuWidget::StaticClass()},
		{TEXT("WBP_ValorMenuButton"), UValorMenuButtonWidget::StaticClass()},
		{TEXT("WBP_ValorShop"), UValorShopWidget::StaticClass()},
		{TEXT("WBP_ValorShopColumn"), UValorShopColumnWidget::StaticClass()},
		{TEXT("WBP_ValorShopItem"), UValorShopItemWidget::StaticClass()},
		{TEXT("WBP_ValorScoreboard"), UValorScoreboardWidget::StaticClass()},
		{TEXT("WBP_ValorScoreboardRow"), UValorScoreboardRowWidget::StaticClass()},
		{TEXT("WBP_ValorRoundCell"), UValorRoundCellWidget::StaticClass()},
		{TEXT("WBP_ValorAgentSelect"), UValorAgentSelectWidget::StaticClass()},
		{TEXT("WBP_ValorAgentCard"), UValorAgentCardWidget::StaticClass()},
		{TEXT("WBP_ValorAgentTeamRow"), UValorAgentTeamRowWidget::StaticClass()},
		{TEXT("WBP_ValorSettings"), UValorSettingsWidget::StaticClass()},
		{TEXT("WBP_ValorSettingsColumn"), UValorSettingsColumnWidget::StaticClass()},
		{TEXT("WBP_ValorSettingsRow"), UValorSettingsRowWidget::StaticClass()},
		{TEXT("WBP_ValorSettingsPlayerRow"), UValorSettingsPlayerRowWidget::StaticClass()}};
	for (const TPair<const TCHAR*, UClass*>& Item : Expected)
	{
		const FString Path = FString::Printf(TEXT("/Game/Valor/UI/%s.%s_C"), Item.Key, Item.Key);
		const UWidgetBlueprintGeneratedClass* Class = LoadObject<UWidgetBlueprintGeneratedClass>(nullptr, *Path);
		if (!TestNotNull(*FString::Printf(TEXT("%s 있음"), Item.Key), Class) || !TestTrue(*FString::Printf(TEXT("%s 부모 = %s"), Item.Key, *Item.Value->GetName()), Class->IsChildOf(Item.Value)))
		{
			continue;
		}
		const UWidgetTree* Tree = Class->GetWidgetTreeArchetype();
		int32 Found = 0;
		for (TFieldIterator<FObjectProperty> It(Item.Value, EFieldIterationFlags::None); It; ++It)
		{
			if (!It->HasMetaData(TEXT("BindWidgetOptional")))
			{
				continue;
			}
			const UWidget* Widget = Tree ? Tree->FindWidget(It->GetFName()) : nullptr;
			if (!Widget)
			{
				AddWarning(FString::Printf(TEXT("%s에 %s 위젯이 없습니다. 이름을 바꿨다면 되돌리세요."), Item.Key, *It->GetName()));
				continue;
			}
			++Found;
			TestTrue(*FString::Printf(TEXT("%s.%s 종류"), Item.Key, *It->GetName()), Widget->IsA(It->PropertyClass));
		}
		TestTrue(*FString::Printf(TEXT("%s: 연결된 위젯이 하나 이상"), Item.Key), Found > 0);
	}
#endif
	return true;
}

#endif
