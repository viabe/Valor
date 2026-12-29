#include "AbilitySystem/Abilities/ValorAgentKits.h"
#include "AbilitySystem/ValorAbilityCastTypes.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Misc/AutomationTest.h"
#include "Tests/ValorTestWorld.h"
#include "UI/ValorAbilityMap.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace ValorAbilityCastTests
{
	void AddBox(UWorld& World, const FVector& Center, const FVector& SizeCm)
	{
		const FTransform Transform(FRotator::ZeroRotator, Center, SizeCm / 100.0);
		AStaticMeshActor* Box = World.SpawnActorDeferred<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Transform);
		Box->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		Box->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Box->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
		Box->FinishSpawning(Transform);
	}
}

// 손 상태·비용·재충전 규칙.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorAbilityCastRulesTest, "Valor.Abilities.CastRules", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorAbilityCastRulesTest::RunTest(const FString& Parameters)
{
	using namespace ValorAbilityCastRules;

	FValorAbilityCastConfig Equip;
	Equip.Mode = EValorAbilityCastMode::Equip;
	Equip.EquipSeconds = 0.5f;
	FValorAbilityCastConfig Instant;
	Instant.Mode = EValorAbilityCastMode::Instant;

	FValorAbilityHandState Hand;
	TestTrue(TEXT("바로 쓰는 스킬은 빈손에서 나간다"), CanCast(Hand, Instant, EValorAbilitySlot::Ability1, 10.0));
	TestFalse(TEXT("드는 스킬은 빈손에서 나가지 않는다"), CanCast(Hand, Equip, EValorAbilitySlot::Ability1, 10.0));

	Hand.Phase = EValorAbilityHandPhase::Equipped;
	Hand.Slot = EValorAbilitySlot::Ability1;
	Hand.StartTime = 10.0f;
	TestFalse(TEXT("다 들기 전에는 나가지 않는다"), CanCast(Hand, Equip, EValorAbilitySlot::Ability1, 10.2));
	TestTrue(TEXT("다 들면 나간다"), CanCast(Hand, Equip, EValorAbilitySlot::Ability1, 10.6));
	TestFalse(TEXT("다른 칸은 나가지 않는다"), CanCast(Hand, Equip, EValorAbilitySlot::Ability2, 10.6));

	Hand.Phase = EValorAbilityHandPhase::Casting;
	Hand.StartTime = 10.6f;
	Hand.EndTime = 11.0f;
	TestFalse(TEXT("쓰는 중에는 또 나가지 않는다"), CanCast(Hand, Equip, EValorAbilitySlot::Ability1, 10.8));
	TestTrue(TEXT("쓰는 중에는 손이 묶인다"), IsHandBusy(Hand, 10.8));
	TestFalse(TEXT("끝나면 손이 풀린다"), IsHandBusy(Hand, 11.05));

	FValorAbilityCastConfig Map;
	Map.Mode = EValorAbilityCastMode::MapPoints;
	Map.MaxMapPoints = 3;
	TestEqual(TEXT("지도 스킬은 자리마다 충전 하나"), GetChargeCost(Map, 2), 2);
	TestEqual(TEXT("나머지는 충전 하나"), GetChargeCost(Equip, 0), 1);

	FValorAbilitySlotConfig Signature;
	Signature.FreeChargesPerRound = 1;
	Signature.MaxCharges = 2;
	Signature.RechargeSeconds = 40.0f;
	TestTrue(TEXT("다 쓰면 재충전"), NeedsRecharge(Signature, 0));
	TestFalse(TEXT("무료 수까지만 채운다"), NeedsRecharge(Signature, 1));
	Signature.RechargeSeconds = 0.0f;
	TestFalse(TEXT("재충전이 없는 스킬"), NeedsRecharge(Signature, 0));

	FValorAbilityCastRequest Request;
	Request.SetAmount(0.5f);
	TestEqual(TEXT("충전 정도 1바이트 왕복"), Request.GetAmount(), 0.5f, 0.005f);
	return true;
}

// 자리 찾기: 조준한 바닥, 지도의 바닥, 벽 너머.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorAbilityPlacementTest, "Valor.Abilities.Placement", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorAbilityPlacementTest::RunTest(const FString& Parameters)
{
	using namespace ValorAbilityCastRules;
	FValorScopedTestWorld TestWorld(TEXT("ValorAbilityPlacement"));
	if (!TestNotNull(TEXT("월드"), TestWorld.World))
	{
		return false;
	}
	UWorld& World = *TestWorld.World;
	// 바닥(윗면 Z=0), 두께 100cm 벽(X 500~600), 위층(윗면 Z=400, Y 1500~2500), 천장이 낮은 곳(Y -1500 부근, 바닥에서 100cm).
	ValorAbilityCastTests::AddBox(World, FVector(0.0, 0.0, -50.0), FVector(8000.0, 8000.0, 100.0));
	ValorAbilityCastTests::AddBox(World, FVector(550.0, 0.0, 200.0), FVector(100.0, 800.0, 400.0));
	ValorAbilityCastTests::AddBox(World, FVector(0.0, 2000.0, 390.0), FVector(1000.0, 1000.0, 20.0));
	ValorAbilityCastTests::AddBox(World, FVector(0.0, -1500.0, 150.0), FVector(600.0, 600.0, 100.0));

	const FVector Eye(0.0, 0.0, 160.0);
	FVector Exit;
	FVector Direction;
	TestTrue(TEXT("벽 너머를 찾음"), FindWallPassage(World, Eye, FVector::ForwardVector, 1000.0f, 800.0f, Exit, Direction));
	TestEqual(TEXT("벽 뒷면"), Exit.X, 600.0, 5.0);
	TestFalse(TEXT("벽이 없으면 실패"), FindWallPassage(World, Eye, -FVector::ForwardVector, 1000.0f, 800.0f, Exit, Direction));
	TestFalse(TEXT("벽이 너무 두꺼우면 실패"), FindWallPassage(World, Eye, FVector::ForwardVector, 1000.0f, 60.0f, Exit, Direction));

	FVector Ground;
	TestTrue(TEXT("바닥 조준"), ResolveAimPoint(World, Eye, FRotator(-30.0, 90.0, 0.0).Vector(), 1500.0f, true, Ground));
	TestEqual(TEXT("바닥 높이"), Ground.Z, 0.0, 3.0);

	TestTrue(TEXT("아래층에 있으면 아래층"), ResolveMapGround(World, FVector2D(0.0, 2000.0), 0.0, true, Ground));
	TestEqual(TEXT("아래층 높이"), Ground.Z, 0.0, 3.0);
	TestTrue(TEXT("위층에 있으면 위층"), ResolveMapGround(World, FVector2D(0.0, 2000.0), 400.0, true, Ground));
	TestEqual(TEXT("위층 높이"), Ground.Z, 400.0, 3.0);
	TestFalse(TEXT("맵 밖"), ResolveMapGround(World, FVector2D(9000.0, 0.0), 0.0, false, Ground));
	if (ResolveMapGround(World, FVector2D(0.0, -1500.0), 0.0, true, Ground))
	{
		TestTrue(TEXT("천장이 낮은 바닥에는 서지 않는다"), Ground.Z > 100.0);
	}
	return true;
}

// 지도 화면 ↔ 월드.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorAbilityMapViewTest, "Valor.Abilities.MapView", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorAbilityMapViewTest::RunTest(const FString& Parameters)
{
	FValorAbilityMapView View;
	View.WorldCenter = FVector2D(1000.0, -500.0);
	View.WorldHalfExtent = 4000.0;
	View.ScreenMin = FVector2D(200.0, 100.0);
	View.ScreenSize = 800.0;

	TestTrue(TEXT("가운데"), View.WorldToScreen(View.WorldCenter).Equals(FVector2D(600.0, 500.0), 0.01));
	TestTrue(TEXT("+X는 위"), View.WorldToScreen(View.WorldCenter + FVector2D(1000.0, 0.0)).Y < 500.0);
	TestTrue(TEXT("+Y는 오른쪽"), View.WorldToScreen(View.WorldCenter + FVector2D(0.0, 1000.0)).X > 600.0);
	const FVector2D Wanted(2300.0, 700.0);
	FVector2D Back;
	TestTrue(TEXT("지도 안"), View.ScreenToWorld(View.WorldToScreen(Wanted), Back));
	TestTrue(TEXT("왕복"), Back.Equals(Wanted, 0.01));
	TestFalse(TEXT("지도 밖"), View.ScreenToWorld(FVector2D(150.0, 500.0), Back));
	return true;
}

// 요원 정의: 네 요원의 칸이 모두 채워져 있고 서로 겹치지 않는다.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorAgentDefinitionsTest, "Valor.Abilities.AgentDefinitions", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorAgentDefinitionsTest::RunTest(const FString& Parameters)
{
	const UValorAgentDefinition* Agents[] = {GetDefault<UValorAgent_Brimstone>(), GetDefault<UValorAgent_Omen>(), GetDefault<UValorAgent_Breach>(), GetDefault<UValorAgent_Phoenix>()};
	const TCHAR* const Names[] = {TEXT("Brimstone"), TEXT("Omen"), TEXT("Breach"), TEXT("Phoenix")};
	TSet<const UClass*> AbilityClasses;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Agents); ++Index)
	{
		const UValorAgentDefinition& Agent = *Agents[Index];
		TestEqual(TEXT("이름"), Agent.DisplayName.ToString(), FString(Names[Index]));
		TestFalse(FString::Printf(TEXT("%s: 역할"), Names[Index]), Agent.Role.IsEmpty());
		TestFalse(FString::Printf(TEXT("%s: 몸 메시 경로"), Names[Index]), Agent.Body.Mesh.IsNull());
		for (int32 SlotIndex = 0; SlotIndex < ValorAbilityRules::SlotCount; ++SlotIndex)
		{
			const EValorAbilitySlot Slot = static_cast<EValorAbilitySlot>(SlotIndex);
			const FValorAbilitySlotConfig& Config = Agent.GetSlot(Slot);
			const FString Label = FString::Printf(TEXT("%s 칸 %d"), Names[Index], SlotIndex);
			TestTrue(Label + TEXT(": 스킬"), Config.AbilityClass != nullptr && !Config.DisplayName.IsEmpty());
			TestFalse(Label + TEXT(": 다른 칸과 같은 스킬"), AbilityClasses.Contains(Config.AbilityClass.Get()));
			AbilityClasses.Add(Config.AbilityClass.Get());
			TestEqual(Label + TEXT(": 무료 충전은 시그니처만"), Config.FreeChargesPerRound, Slot == EValorAbilitySlot::Signature ? 1 : 0);
			TestEqual(Label + TEXT(": 포인트는 궁극기만"), Config.UltimatePointsRequired > 0, Slot == EValorAbilitySlot::Ultimate);

			const FValorAbilityCastConfig& Cast = Config.AbilityClass ? Config.AbilityClass->GetDefaultObject<UValorAgentAbility>()->GetCastConfig() : FValorAbilityCastConfig();
			TestTrue(Label + TEXT(": 한 번에 고르는 자리는 최대 충전 이하"), Slot == EValorAbilitySlot::Ultimate || Cast.Mode != EValorAbilityCastMode::MapPoints || Cast.MaxMapPoints <= Config.MaxCharges);
			TestTrue(Label + TEXT(": 순간이동은 구매 단계에 막힘"), !Cast.bNeedsStandingRoom || Cast.bBlockedInBuyPhase);
		}
	}
	return true;
}

#endif
