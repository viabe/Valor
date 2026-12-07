#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ValorInputRouterComponent.generated.h"

class APlayerController;
class UEnhancedInputComponent;
class UEnhancedInputLocalPlayerSubsystem;
class UInputAction;
class UInputComponent;
class UInputMappingContext;
struct FInputActionValue;

/**
 * 입력 라우터: Enhanced Input 바인딩을 캐릭터 밖으로 분리한다(입력 → 캐릭터 핸들러 연결만 담당).
 *
 * 무기 슬롯 입력(1/2/3, 휠, G)은 별도 매핑 컨텍스트를 런타임에 C++로 만들어 추가한다.
 *   왜: 기본 입력은 BP_ValorCharacterBase가 IMC_Player 에셋으로 덮어쓴다. 새 키를 그 에셋에 넣으려면 에디터 작업이 필요하고,
 *   캐릭터의 기본 서브오브젝트로 만들면 BP가 같은 방식으로 덮어쓸 수 있다. 로컬 플레이어에서만 만드는 런타임 컨텍스트는
 *   에셋과 독립적이고, 다른 컨텍스트와 키가 겹치지 않으므로 우선순위 충돌도 없다.
 * 네트워크: 입력은 로컬 전용이다. 결과(교체 요청)는 전투 컴포넌트가 서버로 보낸다.
 *
 * 키 바꾸기(7-5, Settings.md): 두 컨텍스트 모두 플레이어 설정(UValorUserSettings 키 표)으로 만든다.
 *   기본 매핑(IMC_Player 에셋)은 직접 올리지 않고, 컨트롤러 밑에 런타임 사본을 만들어 키보드·마우스 키만 설정 키로 바꿔 올린다
 *   (같은 동작 + 기본 키인 줄만 바꾸므로 이동 W/S/A/D의 축 바꾸기·부호 같은 모디파이어와 게임패드 줄은 그대로 남는다).
 *   설정에서 키가 바뀌면(OnKeyBindingsChanged) 두 컨텍스트를 다시 만들고 매핑을 다시 계산하게 한다. 에셋은 건드리지 않는다.
 */
UCLASS(ClassGroup=(Valor), meta=(BlueprintSpawnableComponent))
class VALOR_API UValorInputRouterComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UValorInputRouterComponent();

	// Character가 소유한 입력 자산을 받아 바인딩을 구성한다.
	void SetupInput(UInputComponent* PlayerInputComponent, APlayerController* PlayerController, UInputMappingContext* MappingContext, UInputAction* MoveAction, UInputAction* LookAction, UInputAction* JumpAction, UInputAction* WalkAction, UInputAction* CrouchAction, UInputAction* FireAction, UInputAction* ReloadAction, UInputAction* ADSAction, UInputAction* InteractAction);

	// 지금 키 설정으로 두 컨텍스트를 다시 만든다(설정이 바뀌었을 때, 캐릭터가 새로 입력을 잡을 때).
	void RefreshKeyBindings();

	// 확인 도구용: 지금 쓰는 런타임 컨텍스트.
	const UInputMappingContext* GetPlayerMappingContext() const { return PlayerMappingContext; }
	const UInputMappingContext* GetSourcePlayerMappingContext() const { return SourcePlayerMappingContext; }
	const UInputMappingContext* GetWeaponSlotMappingContext() const { return WeaponSlotMappingContext; }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void RebuildPlayerMappingContext();
	void RebuildWeaponSlotMappingContext();
	void SetupWeaponSlotInput(UEnhancedInputComponent* EnhancedInputComponent, UEnhancedInputLocalPlayerSubsystem* Subsystem, APlayerController* PlayerController);
	static UInputAction* FindOrCreateBooleanAction(UObject* Outer, const TCHAR* ActionName);

	void HandleMove(const FInputActionValue& Value);
	void HandleLook(const FInputActionValue& Value);
	void HandleJumpStarted(const FInputActionValue& Value);
	void HandleJumpCompleted(const FInputActionValue& Value);
	void HandleWalkStarted(const FInputActionValue& Value);
	void HandleWalkCompleted(const FInputActionValue& Value);
	void HandleCrouchStarted(const FInputActionValue& Value);
	void HandleCrouchCompleted(const FInputActionValue& Value);
	void HandleFireStarted(const FInputActionValue& Value);
	void HandleFireCompleted(const FInputActionValue& Value);
	void HandleReloadStarted(const FInputActionValue& Value);
	void HandleADSStarted(const FInputActionValue& Value);
	void HandleADSCompleted(const FInputActionValue& Value);
	void HandleInteractStarted(const FInputActionValue& Value);
	void HandleEquipPrimaryStarted(const FInputActionValue& Value);
	void HandleEquipSecondaryStarted(const FInputActionValue& Value);
	void HandleEquipMeleeStarted(const FInputActionValue& Value);
	void HandleNextWeaponStarted(const FInputActionValue& Value);
	void HandlePreviousWeaponStarted(const FInputActionValue& Value);
	void HandleDropWeaponStarted(const FInputActionValue& Value);
	void HandleBuyMenuStarted(const FInputActionValue& Value);
	void HandleMenuStarted(const FInputActionValue& Value);
	void HandleUseSpikeStarted(const FInputActionValue& Value);
	void HandleAbility1Started(const FInputActionValue& Value) { HandleAbility(0, true); }
	void HandleAbility1Completed(const FInputActionValue& Value) { HandleAbility(0, false); }
	void HandleAbility2Started(const FInputActionValue& Value) { HandleAbility(1, true); }
	void HandleAbility2Completed(const FInputActionValue& Value) { HandleAbility(1, false); }
	void HandleSignatureStarted(const FInputActionValue& Value) { HandleAbility(2, true); }
	void HandleSignatureCompleted(const FInputActionValue& Value) { HandleAbility(2, false); }
	void HandleUltimateStarted(const FInputActionValue& Value) { HandleAbility(3, true); }
	void HandleUltimateCompleted(const FInputActionValue& Value) { HandleAbility(3, false); }
	void HandleAbility(uint8 Slot, bool bPressed);
	void HandleUseSpikeCompleted(const FInputActionValue& Value);

	// 기본 매핑 원본(캐릭터의 DefaultMappingContext = BP의 IMC_Player)과, 키를 설정대로 바꾼 런타임 사본(컨트롤러 밑에 한 벌).
	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> SourcePlayerMappingContext;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> PlayerMappingContext;

	// 키를 바꿀 수 있는 동작(EValorKeyAction 순서) → 입력 액션. 기본 매핑 줄과 무기 슬롯 줄을 이 표로 찾는다.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInputAction>> KeyActionTable;

	UPROPERTY(Transient)
	TObjectPtr<APlayerController> OwningPlayerController;

	FDelegateHandle KeyBindingsChangedHandle;

	// 무기 슬롯 입력 컨텍스트와 액션(로컬 플레이어에서만 런타임 생성). UPROPERTY로 GC에서 보호한다.
	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> WeaponSlotMappingContext;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> EquipPrimaryAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> EquipSecondaryAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> EquipMeleeAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> NextWeaponAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> PreviousWeaponAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> DropWeaponAction;

	// 구매 메뉴 열기/닫기(B). 무기 슬롯 키와 같은 런타임 입력 컨텍스트에 둔다.
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> BuyMenuAction;

	// 설정 창 열기/닫기(Esc, 에디터 PIE에서는 Esc가 플레이를 끝내므로 F10도).
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> MenuAction;

	// 스파이크 사용(4 키 홀드: 설치·해체).
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> UseSpikeAction;

	// 요원 스킬 C / Q / E / X.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInputAction>> AbilityActions;
};
