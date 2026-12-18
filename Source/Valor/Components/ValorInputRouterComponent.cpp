#include "ValorInputRouterComponent.h"

#include "Player/ValorPlayerController.h"
#include "Settings/ValorUserSettings.h"

#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "../ValorCharacter.h"

DEFINE_LOG_CATEGORY_STATIC(LogValorInputRouter, Log, All);

UValorInputRouterComponent::UValorInputRouterComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UValorInputRouterComponent::SetupInput(UInputComponent* PlayerInputComponent, APlayerController* PlayerController, UInputMappingContext* MappingContext, UInputAction* MoveAction, UInputAction* LookAction, UInputAction* JumpAction, UInputAction* WalkAction, UInputAction* CrouchAction, UInputAction* FireAction, UInputAction* ReloadAction, UInputAction* ADSAction, UInputAction* InteractAction)
{
	AValorCharacter* OwnerCharacter = Cast<AValorCharacter>(GetOwner());
	if (!OwnerCharacter || !PlayerInputComponent || !PlayerController || !PlayerController->IsLocalController())
	{
		return;
	}

	UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerController->GetLocalPlayer());

	// 기본 매핑은 원본 에셋 대신 키를 설정대로 바꾼 런타임 사본을 올린다(헤더 주석). 사본은 컨트롤러 밑에 한 벌만 만든다
	// (무기 슬롯 컨텍스트와 같은 이유: 캐릭터마다 만들면 지워진 캐릭터의 컨텍스트가 서브시스템에 남는다).
	OwningPlayerController = PlayerController;
	SourcePlayerMappingContext = MappingContext;
	PlayerMappingContext = FindObject<UInputMappingContext>(PlayerController, TEXT("ValorPlayerMappingContext"));
	if (!PlayerMappingContext)
	{
		PlayerMappingContext = NewObject<UInputMappingContext>(PlayerController, TEXT("ValorPlayerMappingContext"), RF_Transient);
	}
	if (Subsystem)
	{
		// 원본이 올라가 있으면 내린다(원본 키가 살아 있으면 바꾸기 전 키로도 동작한다). 재시작 시 중복되지 않도록 사본도 한 번 내렸다 올린다.
		if (MappingContext)
		{
			Subsystem->RemoveMappingContext(MappingContext);
		}
		Subsystem->RemoveMappingContext(PlayerMappingContext);
		Subsystem->AddMappingContext(PlayerMappingContext, 0);
	}

	UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!EnhancedInputComponent)
	{
		UE_LOG(LogValorInputRouter, Error, TEXT("Enhanced Input Component를 찾지 못했습니다: %s"), *GetNameSafe(OwnerCharacter));
		return;
	}

	SetupWeaponSlotInput(EnhancedInputComponent, Subsystem, PlayerController);

	// 키 바꾸기 표(EValorKeyAction 순서). 점수판(Tab)은 입력 액션 없이 HUD가 키 상태로 본다.
	KeyActionTable.Reset();
	KeyActionTable.SetNum(ValorKeyBindingRules::NumActions);
	auto SetKeyAction = [this](EValorKeyAction Action, UInputAction* InputAction) { KeyActionTable[static_cast<int32>(Action)] = InputAction; };
	SetKeyAction(EValorKeyAction::MoveForward, MoveAction);
	SetKeyAction(EValorKeyAction::MoveBackward, MoveAction);
	SetKeyAction(EValorKeyAction::MoveLeft, MoveAction);
	SetKeyAction(EValorKeyAction::MoveRight, MoveAction);
	SetKeyAction(EValorKeyAction::Walk, WalkAction);
	SetKeyAction(EValorKeyAction::Crouch, CrouchAction);
	SetKeyAction(EValorKeyAction::Jump, JumpAction);
	SetKeyAction(EValorKeyAction::Fire, FireAction);
	SetKeyAction(EValorKeyAction::AimDownSights, ADSAction);
	SetKeyAction(EValorKeyAction::Reload, ReloadAction);
	SetKeyAction(EValorKeyAction::Interact, InteractAction);
	SetKeyAction(EValorKeyAction::EquipPrimary, EquipPrimaryAction);
	SetKeyAction(EValorKeyAction::EquipSecondary, EquipSecondaryAction);
	SetKeyAction(EValorKeyAction::EquipMelee, EquipMeleeAction);
	SetKeyAction(EValorKeyAction::UseSpike, UseSpikeAction);
	SetKeyAction(EValorKeyAction::DropWeapon, DropWeaponAction);
	SetKeyAction(EValorKeyAction::NextWeapon, NextWeaponAction);
	SetKeyAction(EValorKeyAction::PreviousWeapon, PreviousWeaponAction);
	SetKeyAction(EValorKeyAction::Ability1, AbilityActions[0]);
	SetKeyAction(EValorKeyAction::Ability2, AbilityActions[1]);
	SetKeyAction(EValorKeyAction::Signature, AbilityActions[2]);
	SetKeyAction(EValorKeyAction::Ultimate, AbilityActions[3]);
	SetKeyAction(EValorKeyAction::BuyMenu, BuyMenuAction);

	UValorUserSettings& Settings = UValorUserSettings::Get();
	Settings.OnKeyBindingsChanged.Remove(KeyBindingsChangedHandle);
	KeyBindingsChangedHandle = Settings.OnKeyBindingsChanged.AddUObject(this, &UValorInputRouterComponent::RefreshKeyBindings);
	RefreshKeyBindings();

	if (JumpAction)
	{
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Started, this, &UValorInputRouterComponent::HandleJumpStarted);
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Completed, this, &UValorInputRouterComponent::HandleJumpCompleted);
	}

	if (WalkAction)
	{
		// 걷기는 홀드형 입력이므로 누를 때 활성화하고 떼면 즉시 해제한다.
		EnhancedInputComponent->BindAction(WalkAction, ETriggerEvent::Started, this, &UValorInputRouterComponent::HandleWalkStarted);
		EnhancedInputComponent->BindAction(WalkAction, ETriggerEvent::Completed, this, &UValorInputRouterComponent::HandleWalkCompleted);
		EnhancedInputComponent->BindAction(WalkAction, ETriggerEvent::Canceled, this, &UValorInputRouterComponent::HandleWalkCompleted);
	}

	if (CrouchAction)
	{
		// 앉기도 홀드형 입력이므로 누르는 동안만 유지한다.
		EnhancedInputComponent->BindAction(CrouchAction, ETriggerEvent::Started, this, &UValorInputRouterComponent::HandleCrouchStarted);
		EnhancedInputComponent->BindAction(CrouchAction, ETriggerEvent::Completed, this, &UValorInputRouterComponent::HandleCrouchCompleted);
		EnhancedInputComponent->BindAction(CrouchAction, ETriggerEvent::Canceled, this, &UValorInputRouterComponent::HandleCrouchCompleted);
	}

	if (FireAction)
	{
		EnhancedInputComponent->BindAction(FireAction, ETriggerEvent::Started, this, &UValorInputRouterComponent::HandleFireStarted);
		EnhancedInputComponent->BindAction(FireAction, ETriggerEvent::Completed, this, &UValorInputRouterComponent::HandleFireCompleted);
		EnhancedInputComponent->BindAction(FireAction, ETriggerEvent::Canceled, this, &UValorInputRouterComponent::HandleFireCompleted);
	}

	if (ReloadAction)
	{
		EnhancedInputComponent->BindAction(ReloadAction, ETriggerEvent::Started, this, &UValorInputRouterComponent::HandleReloadStarted);
	}

	if (ADSAction)
	{
		EnhancedInputComponent->BindAction(ADSAction, ETriggerEvent::Started, this, &UValorInputRouterComponent::HandleADSStarted);
		EnhancedInputComponent->BindAction(ADSAction, ETriggerEvent::Completed, this, &UValorInputRouterComponent::HandleADSCompleted);
		EnhancedInputComponent->BindAction(ADSAction, ETriggerEvent::Canceled, this, &UValorInputRouterComponent::HandleADSCompleted);
	}

	if (InteractAction)
	{
		EnhancedInputComponent->BindAction(InteractAction, ETriggerEvent::Started, this, &UValorInputRouterComponent::HandleInteractStarted);
	}

	if (MoveAction)
	{
		EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Triggered, this, &UValorInputRouterComponent::HandleMove);
		EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Completed, this, &UValorInputRouterComponent::HandleMove);
		EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Canceled, this, &UValorInputRouterComponent::HandleMove);
	}

	if (LookAction)
	{
		EnhancedInputComponent->BindAction(LookAction, ETriggerEvent::Triggered, this, &UValorInputRouterComponent::HandleLook);
	}
}

UInputAction* UValorInputRouterComponent::FindOrCreateBooleanAction(UObject* Outer, const TCHAR* ActionName)
{
	if (UInputAction* Existing = FindObject<UInputAction>(Outer, ActionName))
	{
		return Existing;
	}

	UInputAction* Action = NewObject<UInputAction>(Outer, FName(ActionName), RF_Transient);
	Action->ValueType = EInputActionValueType::Boolean;
	return Action;
}

void UValorInputRouterComponent::SetupWeaponSlotInput(UEnhancedInputComponent* EnhancedInputComponent, UEnhancedInputLocalPlayerSubsystem* Subsystem, APlayerController* PlayerController)
{
	// 컨텍스트·액션은 컨트롤러 밑에 한 벌만 만들고, 캐릭터가 새로 스폰될 때마다 같은 것을 다시 바인딩한다.
	// 캐릭터(이 컴포넌트)마다 새로 만들면 죽거나 라운드 시작에 지워진 캐릭터의 컨텍스트가 입력 서브시스템에 그대로 남아
	// 같은 키(1/2/3/G/B/휠)를 먼저 가져간다(같은 우선순위, 액션 기본값이 입력 소비). 그러면 새 캐릭터의 바인딩이 불리지 않는다.
	UObject* Outer = PlayerController;
	WeaponSlotMappingContext = FindObject<UInputMappingContext>(Outer, TEXT("ValorWeaponSlotMappingContext"));
	EquipPrimaryAction = FindOrCreateBooleanAction(Outer, TEXT("IA_EquipPrimary"));
	EquipSecondaryAction = FindOrCreateBooleanAction(Outer, TEXT("IA_EquipSecondary"));
	EquipMeleeAction = FindOrCreateBooleanAction(Outer, TEXT("IA_EquipMelee"));
	NextWeaponAction = FindOrCreateBooleanAction(Outer, TEXT("IA_NextWeapon"));
	PreviousWeaponAction = FindOrCreateBooleanAction(Outer, TEXT("IA_PreviousWeapon"));
	DropWeaponAction = FindOrCreateBooleanAction(Outer, TEXT("IA_DropWeapon"));
	BuyMenuAction = FindOrCreateBooleanAction(Outer, TEXT("IA_BuyMenu"));
	MenuAction = FindOrCreateBooleanAction(Outer, TEXT("IA_Menu"));
	UseSpikeAction = FindOrCreateBooleanAction(Outer, TEXT("IA_UseSpike"));
	AbilityActions = {
		FindOrCreateBooleanAction(Outer, TEXT("IA_Ability1")),
		FindOrCreateBooleanAction(Outer, TEXT("IA_Ability2")),
		FindOrCreateBooleanAction(Outer, TEXT("IA_Signature")),
		FindOrCreateBooleanAction(Outer, TEXT("IA_Ultimate"))};

	if (!WeaponSlotMappingContext)
	{
		// 키는 RefreshKeyBindings가 설정 키 표로 채운다(기본: 1 주무기 / 2 보조무기 / 3 근접 / 4 스파이크 / G 버리기 / B 상점 /
		// 휠 아래·위 다음·이전 무기 / C Q E X 스킬, 설정 창 Esc·F10은 고정).
		WeaponSlotMappingContext = NewObject<UInputMappingContext>(Outer, TEXT("ValorWeaponSlotMappingContext"), RF_Transient);
	}

	if (Subsystem)
	{
		Subsystem->RemoveMappingContext(WeaponSlotMappingContext);
		Subsystem->AddMappingContext(WeaponSlotMappingContext, 1);
	}

	EnhancedInputComponent->BindAction(EquipPrimaryAction, ETriggerEvent::Started, this, &UValorInputRouterComponent::HandleEquipPrimaryStarted);
	EnhancedInputComponent->BindAction(EquipSecondaryAction, ETriggerEvent::Started, this, &UValorInputRouterComponent::HandleEquipSecondaryStarted);
	EnhancedInputComponent->BindAction(EquipMeleeAction, ETriggerEvent::Started, this, &UValorInputRouterComponent::HandleEquipMeleeStarted);
	EnhancedInputComponent->BindAction(NextWeaponAction, ETriggerEvent::Started, this, &UValorInputRouterComponent::HandleNextWeaponStarted);
	EnhancedInputComponent->BindAction(PreviousWeaponAction, ETriggerEvent::Started, this, &UValorInputRouterComponent::HandlePreviousWeaponStarted);
	EnhancedInputComponent->BindAction(DropWeaponAction, ETriggerEvent::Started, this, &UValorInputRouterComponent::HandleDropWeaponStarted);
	EnhancedInputComponent->BindAction(BuyMenuAction, ETriggerEvent::Started, this, &UValorInputRouterComponent::HandleBuyMenuStarted);
	EnhancedInputComponent->BindAction(MenuAction, ETriggerEvent::Started, this, &UValorInputRouterComponent::HandleMenuStarted);
	EnhancedInputComponent->BindAction(UseSpikeAction, ETriggerEvent::Started, this, &UValorInputRouterComponent::HandleUseSpikeStarted);
	EnhancedInputComponent->BindAction(UseSpikeAction, ETriggerEvent::Completed, this, &UValorInputRouterComponent::HandleUseSpikeCompleted);
	EnhancedInputComponent->BindAction(UseSpikeAction, ETriggerEvent::Canceled, this, &UValorInputRouterComponent::HandleUseSpikeCompleted);
	EnhancedInputComponent->BindAction(AbilityActions[0], ETriggerEvent::Started, this, &UValorInputRouterComponent::HandleAbility1Started);
	EnhancedInputComponent->BindAction(AbilityActions[0], ETriggerEvent::Completed, this, &UValorInputRouterComponent::HandleAbility1Completed);
	EnhancedInputComponent->BindAction(AbilityActions[1], ETriggerEvent::Started, this, &UValorInputRouterComponent::HandleAbility2Started);
	EnhancedInputComponent->BindAction(AbilityActions[1], ETriggerEvent::Completed, this, &UValorInputRouterComponent::HandleAbility2Completed);
	EnhancedInputComponent->BindAction(AbilityActions[2], ETriggerEvent::Started, this, &UValorInputRouterComponent::HandleSignatureStarted);
	EnhancedInputComponent->BindAction(AbilityActions[2], ETriggerEvent::Completed, this, &UValorInputRouterComponent::HandleSignatureCompleted);
	EnhancedInputComponent->BindAction(AbilityActions[3], ETriggerEvent::Started, this, &UValorInputRouterComponent::HandleUltimateStarted);
	EnhancedInputComponent->BindAction(AbilityActions[3], ETriggerEvent::Completed, this, &UValorInputRouterComponent::HandleUltimateCompleted);
}

void UValorInputRouterComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UValorUserSettings::Get().OnKeyBindingsChanged.Remove(KeyBindingsChangedHandle);
	KeyBindingsChangedHandle.Reset();
	Super::EndPlay(EndPlayReason);
}

void UValorInputRouterComponent::RefreshKeyBindings()
{
	// 컨텍스트는 컨트롤러 것이라, 지금 그 컨트롤러가 조종하는 캐릭터의 라우터만 다시 만든다
	// (죽어서 아직 남아 있는 예전 캐릭터가 예전 액션으로 덮어쓰지 않게).
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (!OwningPlayerController || !OwnerPawn || OwnerPawn->GetController() != OwningPlayerController || !OwningPlayerController->IsLocalController())
	{
		return;
	}

	RebuildPlayerMappingContext();
	RebuildWeaponSlotMappingContext();

	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(OwningPlayerController->GetLocalPlayer()))
	{
		Subsystem->RequestRebuildControlMappings();
	}
}

void UValorInputRouterComponent::RebuildPlayerMappingContext()
{
	if (!PlayerMappingContext)
	{
		return;
	}
	PlayerMappingContext->UnmapAll();
	if (!SourcePlayerMappingContext)
	{
		return;
	}

	// 원본 줄을 그대로 옮기되, "바꿀 수 있는 동작 + 그 동작의 기본 키"인 줄만 설정 키로 바꾼다.
	// 키 없음이면 그 줄은 뺀다. 게임패드·마우스 시점(Mouse2D) 줄은 어느 동작의 기본 키도 아니므로 그대로 남는다.
	const UValorUserSettings& Settings = UValorUserSettings::Get();
	TArray<bool> bFound;
	bFound.Init(false, ValorKeyBindingRules::NumActions);
	for (const FEnhancedActionKeyMapping& Source : SourcePlayerMappingContext->GetMappings())
	{
		FKey Key = Source.Key;
		FKey SecondaryKey;
		for (int32 Index = 0; Index < ValorKeyBindingRules::NumActions; ++Index)
		{
			const EValorKeyAction Action = static_cast<EValorKeyAction>(Index);
			if (KeyActionTable.IsValidIndex(Index) && KeyActionTable[Index] && KeyActionTable[Index].Get() == Source.Action.Get()
				&& Source.Key == ValorKeyBindingRules::GetDefaultKey(Action))
			{
				Key = Settings.GetKey(Action);
				SecondaryKey = Settings.GetKey(Action, 1);
				bFound[Index] = true;
				break;
			}
		}
		// 기본 키 줄과 보조 키 줄(9-2). 보조 키 줄은 원본 줄을 그대로 베낀다(이동 줄의 방향 바꾸기 등이 같이 간다).
		for (const FKey& MappedKey : {Key, SecondaryKey})
		{
			if (!MappedKey.IsValid())
			{
				continue;
			}
			FEnhancedActionKeyMapping& Copy = PlayerMappingContext->MapKey(Source.Action, MappedKey);
			Copy = Source;
			Copy.Key = MappedKey;
		}
	}

	// 원본 에셋에 기본 키 줄이 없으면(에셋을 고쳤으면) 그 동작은 키를 바꿀 수 없다. 로그로 알린다.
	for (int32 Index = static_cast<int32>(EValorKeyAction::MoveForward); Index <= static_cast<int32>(EValorKeyAction::Interact); ++Index)
	{
		if (!bFound[Index])
		{
			const EValorKeyAction Action = static_cast<EValorKeyAction>(Index);
			UE_LOG(LogValorInputRouter, Warning, TEXT("기본 매핑 %s에 %s(%s) 줄이 없어 키를 바꿀 수 없습니다."),
				*GetNameSafe(SourcePlayerMappingContext), *ValorKeyBindingRules::GetActionId(Action).ToString(), *ValorKeyBindingRules::GetDefaultKey(Action).ToString());
		}
	}
}

void UValorInputRouterComponent::RebuildWeaponSlotMappingContext()
{
	if (!WeaponSlotMappingContext)
	{
		return;
	}
	WeaponSlotMappingContext->UnmapAll();

	const UValorUserSettings& Settings = UValorUserSettings::Get();
	for (int32 Index = static_cast<int32>(EValorKeyAction::EquipPrimary); Index <= static_cast<int32>(EValorKeyAction::BuyMenu); ++Index)
	{
		for (int32 Slot = 0; Slot < ValorKeyBindingRules::NumSlots; ++Slot)
		{
			const FKey Key = Settings.GetKey(static_cast<EValorKeyAction>(Index), Slot);
			if (KeyActionTable.IsValidIndex(Index) && KeyActionTable[Index] && Key.IsValid())
			{
				WeaponSlotMappingContext->MapKey(KeyActionTable[Index], Key);
			}
		}
	}

	// 설정 창은 고정 키(여기서 키를 바꾸므로 잘못 묶어도 창을 닫을 수 있게).
	if (MenuAction)
	{
		WeaponSlotMappingContext->MapKey(MenuAction, EKeys::Escape);
		WeaponSlotMappingContext->MapKey(MenuAction, EKeys::F10);
	}
}

void UValorInputRouterComponent::HandleMove(const FInputActionValue& Value)
{
	if (AValorCharacter* OwnerCharacter = Cast<AValorCharacter>(GetOwner()))
	{
		OwnerCharacter->HandleMoveInput(Value.Get<FVector2D>());
	}
}

void UValorInputRouterComponent::HandleLook(const FInputActionValue& Value)
{
	if (AValorCharacter* OwnerCharacter = Cast<AValorCharacter>(GetOwner()))
	{
		OwnerCharacter->HandleLookInput(Value.Get<FVector2D>());
	}
}

void UValorInputRouterComponent::HandleJumpStarted(const FInputActionValue& Value)
{
	if (AValorCharacter* OwnerCharacter = Cast<AValorCharacter>(GetOwner()))
	{
		OwnerCharacter->HandleJumpInputPressed();
	}
}

void UValorInputRouterComponent::HandleJumpCompleted(const FInputActionValue& Value)
{
	if (AValorCharacter* OwnerCharacter = Cast<AValorCharacter>(GetOwner()))
	{
		OwnerCharacter->HandleJumpInputReleased();
	}
}

void UValorInputRouterComponent::HandleWalkStarted(const FInputActionValue& Value)
{
	if (AValorCharacter* OwnerCharacter = Cast<AValorCharacter>(GetOwner()))
	{
		OwnerCharacter->HandleWalkInputPressed();
	}
}

void UValorInputRouterComponent::HandleWalkCompleted(const FInputActionValue& Value)
{
	if (AValorCharacter* OwnerCharacter = Cast<AValorCharacter>(GetOwner()))
	{
		OwnerCharacter->HandleWalkInputReleased();
	}
}

void UValorInputRouterComponent::HandleCrouchStarted(const FInputActionValue& Value)
{
	if (AValorCharacter* OwnerCharacter = Cast<AValorCharacter>(GetOwner()))
	{
		OwnerCharacter->HandleCrouchInputPressed();
	}
}

void UValorInputRouterComponent::HandleCrouchCompleted(const FInputActionValue& Value)
{
	if (AValorCharacter* OwnerCharacter = Cast<AValorCharacter>(GetOwner()))
	{
		OwnerCharacter->HandleCrouchInputReleased();
	}
}

void UValorInputRouterComponent::HandleFireStarted(const FInputActionValue& Value)
{
	if (AValorCharacter* OwnerCharacter = Cast<AValorCharacter>(GetOwner()))
	{
		OwnerCharacter->HandleFireInputPressed();
	}
}

void UValorInputRouterComponent::HandleFireCompleted(const FInputActionValue& Value)
{
	if (AValorCharacter* OwnerCharacter = Cast<AValorCharacter>(GetOwner()))
	{
		OwnerCharacter->HandleFireInputReleased();
	}
}

void UValorInputRouterComponent::HandleReloadStarted(const FInputActionValue& Value)
{
	if (AValorCharacter* OwnerCharacter = Cast<AValorCharacter>(GetOwner()))
	{
		OwnerCharacter->HandleReloadInputPressed();
	}
}

void UValorInputRouterComponent::HandleADSStarted(const FInputActionValue& Value)
{
	if (AValorCharacter* OwnerCharacter = Cast<AValorCharacter>(GetOwner()))
	{
		OwnerCharacter->HandleADSInputPressed();
	}
}

void UValorInputRouterComponent::HandleADSCompleted(const FInputActionValue& Value)
{
	if (AValorCharacter* OwnerCharacter = Cast<AValorCharacter>(GetOwner()))
	{
		OwnerCharacter->HandleADSInputReleased();
	}
}

void UValorInputRouterComponent::HandleInteractStarted(const FInputActionValue& Value)
{
	if (AValorCharacter* OwnerCharacter = Cast<AValorCharacter>(GetOwner()))
	{
		OwnerCharacter->HandleInteractInputPressed();
	}
}

void UValorInputRouterComponent::HandleEquipPrimaryStarted(const FInputActionValue& Value)
{
	if (AValorCharacter* OwnerCharacter = Cast<AValorCharacter>(GetOwner()))
	{
		OwnerCharacter->HandleEquipSlotInput(EValorWeaponSlot::Primary);
	}
}

void UValorInputRouterComponent::HandleEquipSecondaryStarted(const FInputActionValue& Value)
{
	if (AValorCharacter* OwnerCharacter = Cast<AValorCharacter>(GetOwner()))
	{
		OwnerCharacter->HandleEquipSlotInput(EValorWeaponSlot::Secondary);
	}
}

void UValorInputRouterComponent::HandleEquipMeleeStarted(const FInputActionValue& Value)
{
	if (AValorCharacter* OwnerCharacter = Cast<AValorCharacter>(GetOwner()))
	{
		OwnerCharacter->HandleEquipSlotInput(EValorWeaponSlot::Melee);
	}
}

void UValorInputRouterComponent::HandleNextWeaponStarted(const FInputActionValue& Value)
{
	if (AValorCharacter* OwnerCharacter = Cast<AValorCharacter>(GetOwner()))
	{
		OwnerCharacter->HandleCycleWeaponInput(1);
	}
}

void UValorInputRouterComponent::HandlePreviousWeaponStarted(const FInputActionValue& Value)
{
	if (AValorCharacter* OwnerCharacter = Cast<AValorCharacter>(GetOwner()))
	{
		OwnerCharacter->HandleCycleWeaponInput(-1);
	}
}

void UValorInputRouterComponent::HandleDropWeaponStarted(const FInputActionValue& Value)
{
	if (AValorCharacter* OwnerCharacter = Cast<AValorCharacter>(GetOwner()))
	{
		OwnerCharacter->HandleDropWeaponInput();
	}
}

void UValorInputRouterComponent::HandleBuyMenuStarted(const FInputActionValue& Value)
{
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (AValorPlayerController* PlayerController = OwnerPawn ? Cast<AValorPlayerController>(OwnerPawn->GetController()) : nullptr)
	{
		PlayerController->ToggleBuyMenu();
	}
}

void UValorInputRouterComponent::HandleMenuStarted(const FInputActionValue& Value)
{
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (AValorPlayerController* PlayerController = OwnerPawn ? Cast<AValorPlayerController>(OwnerPawn->GetController()) : nullptr)
	{
		PlayerController->HandleMenuKey();
	}
}

void UValorInputRouterComponent::HandleUseSpikeStarted(const FInputActionValue& Value)
{
	if (AValorCharacter* OwnerCharacter = Cast<AValorCharacter>(GetOwner()))
	{
		OwnerCharacter->HandleSpikeInputPressed();
	}
}

void UValorInputRouterComponent::HandleUseSpikeCompleted(const FInputActionValue& Value)
{
	if (AValorCharacter* OwnerCharacter = Cast<AValorCharacter>(GetOwner()))
	{
		OwnerCharacter->HandleSpikeInputReleased();
	}
}

void UValorInputRouterComponent::HandleAbility(uint8 Slot, bool bPressed)
{
	if (AValorCharacter* OwnerCharacter = Cast<AValorCharacter>(GetOwner()))
	{
		OwnerCharacter->HandleAbilityInput(Slot, bPressed);
	}
}
