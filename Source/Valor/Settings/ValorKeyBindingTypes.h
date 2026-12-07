#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "ValorKeyBindingTypes.generated.h"

// 키를 바꿀 수 있는 동작(설정 창 KEYS 탭의 줄 순서와 같다). 키보드·마우스만 바꾼다(게임패드 매핑은 에셋 그대로).
// 설정 창 열기(Esc / F10), 콘솔(~), 채팅(Enter / Shift+Enter)은 바꾸지 않는다(잘못 묶으면 창을 닫을 수 없다).
UENUM()
enum class EValorKeyAction : uint8
{
	MoveForward,
	MoveBackward,
	MoveLeft,
	MoveRight,
	Walk,
	Crouch,
	Jump,
	Fire,
	AimDownSights,
	Reload,
	Interact,
	EquipPrimary,
	EquipSecondary,
	EquipMelee,
	UseSpike,
	DropWeapon,
	NextWeapon,
	PreviousWeapon,
	Ability1,
	Ability2,
	Signature,
	Ultimate,
	BuyMenu,
	Scoreboard,
	// 위치 핑(7-4). 화면 가운데가 닿은 곳을 팀에게 보여 준다.
	Ping,
	Count UMETA(Hidden)
};

// 저장 한 줄: 기본에서 바뀐 동작만 쓴다(기본 키를 나중에 바꾸면 손대지 않은 동작은 새 기본을 따라간다).
// 이름으로 저장해 동작 순서가 바뀌어도 파일이 깨지지 않는다. Key가 None이면 "키 없음".
USTRUCT()
struct FValorKeyBindingEntry
{
	GENERATED_BODY()

	UPROPERTY()
	FName Action;

	UPROPERTY()
	FName Key;
};

USTRUCT()
struct FValorKeyBindings
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FValorKeyBindingEntry> Overrides;
};

// 키 바꾸기 규칙(순수 함수, 단위 테스트 대상).
namespace ValorKeyBindingRules
{
	inline constexpr int32 NumActions = static_cast<int32>(EValorKeyAction::Count);

	// 저장 이름("Jump"), 화면 이름("JUMP"), 발로란트 기본 키.
	FName GetActionId(EValorKeyAction Action);
	const TCHAR* GetActionLabel(EValorKeyAction Action);
	FKey GetDefaultKey(EValorKeyAction Action);
	EValorKeyAction FindActionById(FName Id);

	// 묶을 수 있는 키: 키보드·마우스 버튼·휠. 안 되는 키: Esc·F10(설정 창), ~(콘솔), Enter(채팅), 마우스 이동·게임패드·터치 같은 축 입력.
	bool IsBindableKey(const FKey& Key);

	// 저장값 → 동작별 키 표(NumActions칸). 모르는 동작, 묶을 수 없는 키, 앞 동작과 겹치는 키는 기본으로 돌리고,
	// 기본 키도 이미 쓰이고 있으면 키 없음(EKeys::Invalid)으로 둔다. 항상 겹치는 키가 없는 표가 나온다.
	TArray<FKey> ResolveKeyTable(const FValorKeyBindings& Bindings);

	// 표 → 저장값(기본과 다른 동작만).
	FValorKeyBindings MakeBindings(const TArray<FKey>& KeyTable);

	// Action에 Key를 묶는다. 다른 동작이 그 키를 쓰고 있었으면 그 동작은 Action의 예전 키를 받는다(서로 바꿈, 키가 빠지는 동작이 없다).
	// 바뀐 상대 동작을 돌려준다(없으면 Count). 묶을 수 없는 키면 표를 그대로 두고 false.
	bool AssignKey(TArray<FKey>& KeyTable, EValorKeyAction Action, const FKey& Key, EValorKeyAction& OutSwappedAction);

	// 화면에 보일 키 이름(짧은 영문 대문자: "SPACE BAR", "LMB", "MOUSE WHEEL UP"). 키 없음은 "-".
	FString GetKeyLabel(const FKey& Key);
}
