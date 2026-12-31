#include "Settings/ValorKeyBindingTypes.h"

namespace ValorKeyBindingRules
{
	namespace
	{
		struct FActionInfo
		{
			const TCHAR* Id;
			const TCHAR* Label;
			FKey DefaultKey;
		};

		// EValorKeyAction 순서와 같다. 기본 키는 발로란트 기본과 이 프로젝트가 키 바꾸기 전에 쓰던 키(IMC_Player·무기 슬롯 매핑)다.
		const TArray<FActionInfo>& GetActionTable()
		{
			static const TArray<FActionInfo> Table = {
				{TEXT("MoveForward"), TEXT("MOVE FORWARD"), EKeys::W},
				{TEXT("MoveBackward"), TEXT("MOVE BACKWARD"), EKeys::S},
				{TEXT("MoveLeft"), TEXT("MOVE LEFT"), EKeys::A},
				{TEXT("MoveRight"), TEXT("MOVE RIGHT"), EKeys::D},
				{TEXT("Walk"), TEXT("WALK"), EKeys::LeftShift},
				{TEXT("Crouch"), TEXT("CROUCH"), EKeys::LeftControl},
				{TEXT("Jump"), TEXT("JUMP"), EKeys::SpaceBar},
				{TEXT("Fire"), TEXT("FIRE"), EKeys::LeftMouseButton},
				{TEXT("AimDownSights"), TEXT("AIM / ALT FIRE"), EKeys::RightMouseButton},
				{TEXT("Reload"), TEXT("RELOAD"), EKeys::R},
				{TEXT("Interact"), TEXT("PICK UP / USE"), EKeys::F},
				{TEXT("EquipPrimary"), TEXT("PRIMARY WEAPON"), EKeys::One},
				{TEXT("EquipSecondary"), TEXT("SECONDARY WEAPON"), EKeys::Two},
				{TEXT("EquipMelee"), TEXT("MELEE"), EKeys::Three},
				{TEXT("UseSpike"), TEXT("SPIKE (PLANT / DEFUSE)"), EKeys::Four},
				{TEXT("DropWeapon"), TEXT("DROP WEAPON"), EKeys::G},
				{TEXT("NextWeapon"), TEXT("NEXT WEAPON"), EKeys::MouseScrollDown},
				{TEXT("PreviousWeapon"), TEXT("PREVIOUS WEAPON"), EKeys::MouseScrollUp},
				{TEXT("Ability1"), TEXT("ABILITY 1"), EKeys::C},
				{TEXT("Ability2"), TEXT("ABILITY 2"), EKeys::Q},
				{TEXT("Signature"), TEXT("SIGNATURE ABILITY"), EKeys::E},
				{TEXT("Ultimate"), TEXT("ULTIMATE"), EKeys::X},
				{TEXT("BuyMenu"), TEXT("BUY MENU"), EKeys::B},
				{TEXT("Scoreboard"), TEXT("SCOREBOARD"), EKeys::Tab},
				{TEXT("Ping"), TEXT("PING"), EKeys::Z},
				{TEXT("Map"), TEXT("MAP"), EKeys::CapsLock},
			};
			check(Table.Num() == NumActions);
			return Table;
		}

		const FActionInfo* GetInfo(EValorKeyAction Action)
		{
			const int32 Index = static_cast<int32>(Action);
			const TArray<FActionInfo>& Table = GetActionTable();
			return Table.IsValidIndex(Index) ? &Table[Index] : nullptr;
		}
	}

	FName GetActionId(EValorKeyAction Action)
	{
		const FActionInfo* Info = GetInfo(Action);
		return Info ? FName(Info->Id) : NAME_None;
	}

	const TCHAR* GetActionLabel(EValorKeyAction Action)
	{
		const FActionInfo* Info = GetInfo(Action);
		return Info ? Info->Label : TEXT("");
	}

	FKey GetDefaultKey(EValorKeyAction Action)
	{
		const FActionInfo* Info = GetInfo(Action);
		return Info ? Info->DefaultKey : EKeys::Invalid;
	}

	EValorKeyAction FindActionById(FName Id)
	{
		const TArray<FActionInfo>& Table = GetActionTable();
		for (int32 Index = 0; Index < Table.Num(); ++Index)
		{
			if (Id == FName(Table[Index].Id))
			{
				return static_cast<EValorKeyAction>(Index);
			}
		}
		return EValorKeyAction::Count;
	}

	bool IsBindableKey(const FKey& Key)
	{
		if (!Key.IsValid() || Key == EKeys::AnyKey)
		{
			return false;
		}
		// Esc·F10은 설정 창 열기·닫기(여기서 키를 바꾸므로 묶어 버리면 창을 닫을 수 없다), ~는 콘솔, Enter는 채팅.
		if (Key == EKeys::Escape || Key == EKeys::F10 || Key == EKeys::Tilde || Key == EKeys::Enter)
		{
			return false;
		}
		// 버튼처럼 눌렀다 떼는 키만(마우스 휠 위·아래 포함). 마우스 이동·스틱 같은 축, 게임패드, 터치는 안 된다.
		return Key.IsDigital() && !Key.IsGamepadKey() && !Key.IsTouch();
	}

	TArray<FKey> ResolveKeyTable(const FValorKeyBindings& Bindings)
	{
		// 1) 저장값을 동작별로 모은다(같은 동작이 두 번 있으면 뒤의 것).
		TArray<FKey> Requested;
		TArray<bool> bHasOverride;
		Requested.Init(EKeys::Invalid, NumActions);
		bHasOverride.Init(false, NumActions);
		for (const FValorKeyBindingEntry& Entry : Bindings.Overrides)
		{
			const EValorKeyAction Action = FindActionById(Entry.Action);
			if (Action == EValorKeyAction::Count)
			{
				continue;
			}
			const int32 Index = static_cast<int32>(Action);
			const FKey Key(Entry.Key);
			// None = 일부러 비운 키. 그 밖의 묶을 수 없는 키(손으로 고친 값, 없는 키 이름)는 무시하고 기본으로.
			if (Entry.Key.IsNone() || IsBindableKey(Key))
			{
				Requested[Index] = Entry.Key.IsNone() ? EKeys::Invalid : Key;
				bHasOverride[Index] = true;
			}
		}

		// 2) 바꾼 동작부터 키를 잡는다(사용자가 고른 키가 기본 키보다 우선). 겹치면 뒤의 것은 기본으로 돌린다.
		TArray<FKey> Table;
		Table.Init(EKeys::Invalid, TableSize);
		TSet<FKey> Used;
		for (int32 Index = 0; Index < NumActions; ++Index)
		{
			if (bHasOverride[Index] && Requested[Index].IsValid())
			{
				if (!Used.Contains(Requested[Index]))
				{
					Table[Index] = Requested[Index];
					Used.Add(Requested[Index]);
				}
				else
				{
					bHasOverride[Index] = false;
				}
			}
		}

		// 2-1) 보조 키(9-2): 기본 키 칸에서 고른 키 다음, 기본값보다 먼저. 겹치거나 묶을 수 없으면 뺀다.
		for (const FValorKeyBindingEntry& Entry : Bindings.Secondary)
		{
			const EValorKeyAction Action = FindActionById(Entry.Action);
			const FKey Key(Entry.Key);
			if (Action == EValorKeyAction::Count || Entry.Key.IsNone() || !IsBindableKey(Key) || Used.Contains(Key))
			{
				continue;
			}
			const int32 Index = GetTableIndex(Action, 1);
			if (Table[Index].IsValid())
			{
				Used.Remove(Table[Index]);
			}
			Table[Index] = Key;
			Used.Add(Key);
		}

		// 3) 나머지는 기본 키. 기본 키를 이미 다른 동작이 가져갔으면 키 없음.
		for (int32 Index = 0; Index < NumActions; ++Index)
		{
			if (bHasOverride[Index])
			{
				continue;
			}
			const FKey Default = GetDefaultKey(static_cast<EValorKeyAction>(Index));
			if (!Used.Contains(Default))
			{
				Table[Index] = Default;
				Used.Add(Default);
			}
		}
		return Table;
	}

	FValorKeyBindings MakeBindings(const TArray<FKey>& KeyTable)
	{
		FValorKeyBindings Bindings;
		for (int32 Index = 0; Index < NumActions && Index < KeyTable.Num(); ++Index)
		{
			const EValorKeyAction Action = static_cast<EValorKeyAction>(Index);
			if (KeyTable[Index] != GetDefaultKey(Action))
			{
				FValorKeyBindingEntry& Entry = Bindings.Overrides.AddDefaulted_GetRef();
				Entry.Action = GetActionId(Action);
				Entry.Key = KeyTable[Index].IsValid() ? KeyTable[Index].GetFName() : NAME_None;
			}
		}
		for (int32 Index = 0; Index < NumActions; ++Index)
		{
			const int32 TableIndex = GetTableIndex(static_cast<EValorKeyAction>(Index), 1);
			if (KeyTable.IsValidIndex(TableIndex) && KeyTable[TableIndex].IsValid())
			{
				FValorKeyBindingEntry& Entry = Bindings.Secondary.AddDefaulted_GetRef();
				Entry.Action = GetActionId(static_cast<EValorKeyAction>(Index));
				Entry.Key = KeyTable[TableIndex].GetFName();
			}
		}
		return Bindings;
	}

	bool AssignKey(TArray<FKey>& KeyTable, EValorKeyAction Action, const FKey& Key, EValorKeyAction& OutSwappedAction)
	{
		int32 SwappedSlot = 0;
		return AssignKey(KeyTable, Action, 0, Key, OutSwappedAction, SwappedSlot);
	}

	bool AssignKey(TArray<FKey>& KeyTable, EValorKeyAction Action, int32 Slot, const FKey& Key, EValorKeyAction& OutSwappedAction, int32& OutSwappedSlot)
	{
		OutSwappedAction = EValorKeyAction::Count;
		OutSwappedSlot = 0;
		if (static_cast<int32>(Action) >= NumActions || Slot < 0 || Slot >= NumSlots || KeyTable.Num() < TableSize || !IsBindableKey(Key))
		{
			return false;
		}
		const int32 Index = GetTableIndex(Action, Slot);

		const FKey OldKey = KeyTable[Index];
		for (int32 Other = 0; Other < KeyTable.Num(); ++Other)
		{
			if (Other != Index && KeyTable[Other] == Key)
			{
				KeyTable[Other] = OldKey;
				OutSwappedAction = static_cast<EValorKeyAction>(Other % NumActions);
				OutSwappedSlot = Other / NumActions;
				break;
			}
		}
		KeyTable[Index] = Key;
		return true;
	}

	void ClearKey(TArray<FKey>& KeyTable, EValorKeyAction Action, int32 Slot)
	{
		const int32 Index = GetTableIndex(Action, Slot);
		if (static_cast<int32>(Action) < NumActions && KeyTable.IsValidIndex(Index))
		{
			KeyTable[Index] = EKeys::Invalid;
		}
	}

	FString GetKeyLabel(const FKey& Key)
	{
		if (!Key.IsValid())
		{
			return TEXT("-");
		}
		// 키 칸이 둘로 좁아져(9-2) 마우스 휠은 짧게("WHEEL UP").
		return Key.GetDisplayName(false).ToString().ToUpper().Replace(TEXT("MOUSE WHEEL"), TEXT("WHEEL"));
	}
}
