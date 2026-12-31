#include "Settings/ValorKeyBindingTypes.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// 키 바꾸기 규칙(7-5): 기본 키, 묶을 수 있는 키, 서로 바꾸기, 저장값(바뀐 것만) ↔ 표, 깨진 저장값 정리.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorKeyBindingRulesTest, "Valor.Settings.KeyBindings", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorKeyBindingRulesTest::RunTest(const FString& Parameters)
{
	using namespace ValorKeyBindingRules;
	auto KeyOf = [](const TArray<FKey>& Table, EValorKeyAction Action) { return Table[static_cast<int32>(Action)]; };

	// 기본: 키 바꾸기 전에 쓰던 키와 같고, 겹치지 않고, 모두 묶을 수 있다.
	const TArray<FKey> Defaults = ResolveKeyTable(FValorKeyBindings());
	TestEqual(TEXT("표 크기 = 동작 수 × 칸 2"), Defaults.Num(), TableSize);
	TestEqual(TEXT("기본 점프 = Space"), KeyOf(Defaults, EValorKeyAction::Jump), EKeys::SpaceBar);
	TestEqual(TEXT("기본 조준 = 우클릭"), KeyOf(Defaults, EValorKeyAction::AimDownSights), EKeys::RightMouseButton);
	TestEqual(TEXT("기본 다음 무기 = 휠 아래"), KeyOf(Defaults, EValorKeyAction::NextWeapon), EKeys::MouseScrollDown);
	TestEqual(TEXT("기본 궁극기 = X"), KeyOf(Defaults, EValorKeyAction::Ultimate), EKeys::X);
	TestEqual(TEXT("기본 점수판 = Tab"), KeyOf(Defaults, EValorKeyAction::Scoreboard), EKeys::Tab);
	TestEqual(TEXT("기본 핑 = Z"), KeyOf(Defaults, EValorKeyAction::Ping), EKeys::Z);
	TestEqual(TEXT("기본 지도 = Caps Lock"), KeyOf(Defaults, EValorKeyAction::Map), EKeys::CapsLock);
	TSet<FKey> Unique;
	for (int32 Index = 0; Index < NumActions; ++Index)
	{
		const EValorKeyAction Action = static_cast<EValorKeyAction>(Index);
		TestTrue(*FString::Printf(TEXT("기본 키 묶을 수 있음: %s"), GetActionLabel(Action)), IsBindableKey(Defaults[Index]));
		TestEqual(*FString::Printf(TEXT("이름 ↔ 동작: %s"), GetActionLabel(Action)), FindActionById(GetActionId(Action)), Action);
		Unique.Add(Defaults[Index]);
	}
	TestEqual(TEXT("기본 키가 겹치지 않음"), Unique.Num(), NumActions);
	TestEqual(TEXT("기본은 저장할 것이 없음"), MakeBindings(Defaults).Overrides.Num(), 0);

	// 묶을 수 있는 키.
	TestTrue(TEXT("V 가능"), IsBindableKey(EKeys::V));
	TestTrue(TEXT("마우스 4번 버튼 가능"), IsBindableKey(EKeys::ThumbMouseButton));
	TestTrue(TEXT("휠 위 가능"), IsBindableKey(EKeys::MouseScrollUp));
	TestTrue(TEXT("Left Alt 가능"), IsBindableKey(EKeys::LeftAlt));
	TestFalse(TEXT("Esc 불가(설정 창)"), IsBindableKey(EKeys::Escape));
	TestFalse(TEXT("F10 불가(설정 창)"), IsBindableKey(EKeys::F10));
	TestFalse(TEXT("~ 불가(콘솔)"), IsBindableKey(EKeys::Tilde));
	TestFalse(TEXT("Enter 불가(채팅)"), IsBindableKey(EKeys::Enter));
	TestFalse(TEXT("마우스 이동 불가"), IsBindableKey(EKeys::MouseX));
	TestFalse(TEXT("Mouse2D 불가"), IsBindableKey(EKeys::Mouse2D));
	TestFalse(TEXT("게임패드 불가"), IsBindableKey(EKeys::Gamepad_FaceButton_Bottom));
	TestFalse(TEXT("없는 키 불가"), IsBindableKey(FKey(TEXT("NotAKey"))));
	TestFalse(TEXT("Invalid 불가"), IsBindableKey(EKeys::Invalid));

	// 빈 키에 묶기: 바뀌는 상대 없음.
	TArray<FKey> Table = Defaults;
	EValorKeyAction Swapped = EValorKeyAction::Count;
	TestTrue(TEXT("점프 → V"), AssignKey(Table, EValorKeyAction::Jump, EKeys::V, Swapped));
	TestEqual(TEXT("점프 = V"), KeyOf(Table, EValorKeyAction::Jump), EKeys::V);
	TestEqual(TEXT("상대 없음"), Swapped, EValorKeyAction::Count);

	// 쓰고 있는 키에 묶기: 서로 바꾼다(스킬 1이 점프의 예전 키 V를 받는다).
	TestTrue(TEXT("점프 → C"), AssignKey(Table, EValorKeyAction::Jump, EKeys::C, Swapped));
	TestEqual(TEXT("점프 = C"), KeyOf(Table, EValorKeyAction::Jump), EKeys::C);
	TestEqual(TEXT("상대 = 스킬 1"), Swapped, EValorKeyAction::Ability1);
	TestEqual(TEXT("스킬 1 = V"), KeyOf(Table, EValorKeyAction::Ability1), EKeys::V);

	// 같은 키 다시: 그대로.
	TestTrue(TEXT("점프 → C 다시"), AssignKey(Table, EValorKeyAction::Jump, EKeys::C, Swapped));
	TestEqual(TEXT("다시 묶어도 상대 없음"), Swapped, EValorKeyAction::Count);

	// 묶을 수 없는 키: 표 그대로.
	const TArray<FKey> Before = Table;
	TestFalse(TEXT("Esc 묶기 실패"), AssignKey(Table, EValorKeyAction::Fire, EKeys::Escape, Swapped));
	TestTrue(TEXT("실패하면 표 그대로"), Table == Before);

	// 저장값: 바뀐 동작만(점프, 스킬 1). 다시 풀면 같은 표.
	const FValorKeyBindings Saved = MakeBindings(Table);
	TestEqual(TEXT("저장 2줄"), Saved.Overrides.Num(), 2);
	TestTrue(TEXT("저장 → 표 같음"), ResolveKeyTable(Saved) == Table);

	// 깨진 저장값.
	auto Entry = [](const TCHAR* Action, const TCHAR* Key)
	{
		FValorKeyBindingEntry Result;
		Result.Action = FName(Action);
		Result.Key = Key ? FName(Key) : NAME_None;
		return Result;
	};
	{
		// 모르는 동작, 없는 키 이름, Esc → 무시하고 기본.
		FValorKeyBindings Broken;
		Broken.Overrides = {Entry(TEXT("Teleport"), TEXT("T")), Entry(TEXT("Reload"), TEXT("NotAKey")), Entry(TEXT("Fire"), TEXT("Escape"))};
		TestTrue(TEXT("잘못된 줄은 무시 → 기본"), ResolveKeyTable(Broken) == Defaults);
	}
	{
		// 두 동작이 같은 키(손으로 고친 파일): 앞의 동작이 갖고, 뒤의 동작은 기본.
		FValorKeyBindings Duplicate;
		Duplicate.Overrides = {Entry(TEXT("Jump"), TEXT("V")), Entry(TEXT("Reload"), TEXT("V"))};
		const TArray<FKey> Resolved = ResolveKeyTable(Duplicate);
		TestEqual(TEXT("겹침: 점프 = V"), KeyOf(Resolved, EValorKeyAction::Jump), EKeys::V);
		TestEqual(TEXT("겹침: 재장전 = 기본 R"), KeyOf(Resolved, EValorKeyAction::Reload), EKeys::R);
	}
	{
		// 바꾼 키가 다른 동작의 기본 키(스킬 1의 C)인데 스킬 1은 그대로: 점프가 C를 갖고 스킬 1은 키 없음.
		FValorKeyBindings TakesDefault;
		TakesDefault.Overrides = {Entry(TEXT("Jump"), TEXT("C"))};
		const TArray<FKey> Resolved = ResolveKeyTable(TakesDefault);
		TestEqual(TEXT("점프 = C"), KeyOf(Resolved, EValorKeyAction::Jump), EKeys::C);
		TestFalse(TEXT("스킬 1 = 키 없음"), KeyOf(Resolved, EValorKeyAction::Ability1).IsValid());
		TestTrue(TEXT("다시 저장해도 같은 표"), ResolveKeyTable(MakeBindings(Resolved)) == Resolved);
	}
	{
		// None = 일부러 비움.
		FValorKeyBindings Cleared;
		Cleared.Overrides = {Entry(TEXT("Scoreboard"), nullptr)};
		TestFalse(TEXT("None → 키 없음"), KeyOf(ResolveKeyTable(Cleared), EValorKeyAction::Scoreboard).IsValid());
	}

	// 보조 키(9-2).
	{
		auto Second = [](const TArray<FKey>& InTable, EValorKeyAction InAction) { return InTable[GetTableIndex(InAction, 1)]; };
		TestFalse(TEXT("기본 보조 키 없음"), Second(Defaults, EValorKeyAction::Jump).IsValid());
		TArray<FKey> SecondTable = Defaults;
		EValorKeyAction SecondSwapped = EValorKeyAction::Count;
		int32 SwappedSlot = -1;
		TestTrue(TEXT("점프 보조 = 휠 아래"), AssignKey(SecondTable, EValorKeyAction::Jump, 1, EKeys::MouseScrollDown, SecondSwapped, SwappedSlot));
		TestEqual(TEXT("점프 보조"), Second(SecondTable, EValorKeyAction::Jump), EKeys::MouseScrollDown);
		TestEqual(TEXT("점프 기본 그대로"), KeyOf(SecondTable, EValorKeyAction::Jump), EKeys::SpaceBar);
		TestTrue(TEXT("휠 아래를 쓰던 다음 무기가 바뀜"), SecondSwapped == EValorKeyAction::NextWeapon && SwappedSlot == 0);
		TestFalse(TEXT("다음 무기는 점프 보조의 예전 키(없음)"), KeyOf(SecondTable, EValorKeyAction::NextWeapon).IsValid());

		TestTrue(TEXT("앉기 보조 = C"), AssignKey(SecondTable, EValorKeyAction::Crouch, 1, EKeys::V, SecondSwapped, SwappedSlot));
		const FValorKeyBindings SecondSaved = MakeBindings(SecondTable);
		TestEqual(TEXT("보조 키 저장 2줄"), SecondSaved.Secondary.Num(), 2);
		TestTrue(TEXT("저장 → 표 같음(보조 포함)"), ResolveKeyTable(SecondSaved) == SecondTable);

		ClearKey(SecondTable, EValorKeyAction::Jump, 1);
		TestFalse(TEXT("비우기"), Second(SecondTable, EValorKeyAction::Jump).IsValid());
		TestEqual(TEXT("비우면 저장 1줄"), MakeBindings(SecondTable).Secondary.Num(), 1);

		// 깨진 보조 키: 기본 키 칸과 겹침·묶을 수 없는 키·모르는 동작은 뺀다.
		FValorKeyBindings SecondBroken;
		SecondBroken.Overrides = {Entry(TEXT("Jump"), TEXT("V"))};
		SecondBroken.Secondary = {Entry(TEXT("Crouch"), TEXT("V")), Entry(TEXT("Walk"), TEXT("Escape")), Entry(TEXT("Nope"), TEXT("K")), Entry(TEXT("Reload"), TEXT("K"))};
		const TArray<FKey> SecondResolved = ResolveKeyTable(SecondBroken);
		TestEqual(TEXT("겹치면 기본 칸 우선"), KeyOf(SecondResolved, EValorKeyAction::Jump), EKeys::V);
		TestFalse(TEXT("겹친 보조는 뺌"), Second(SecondResolved, EValorKeyAction::Crouch).IsValid());
		TestFalse(TEXT("Esc 보조는 뺌"), Second(SecondResolved, EValorKeyAction::Walk).IsValid());
		TestEqual(TEXT("맞는 보조는 씀"), Second(SecondResolved, EValorKeyAction::Reload), EKeys::K);
		TestTrue(TEXT("Backspace = 비우기 키"), IsClearKey(EKeys::BackSpace));
	}

	// 화면 이름.
	TestEqual(TEXT("LMB"), GetKeyLabel(EKeys::LeftMouseButton), FString(TEXT("LMB")));
	TestEqual(TEXT("키 없음 = -"), GetKeyLabel(EKeys::Invalid), FString(TEXT("-")));
	return true;
}

#endif
