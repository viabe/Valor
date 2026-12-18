#include "Components/ValorCombatComponent.h"
#include "Components/ValorInputRouterComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EnhancedActionKeyMapping.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "InputMappingContext.h"
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Player/ValorPlayerController.h"
#include "Settings/ValorUserSettings.h"
#include "UI/ValorHUD.h"
#include "UnrealClient.h"
#include "ValorCharacter.h"

#if WITH_DEV_AUTOMATION_TESTS

// =====================================================================================================
// 개발 도구: 키 바꾸기(7-5) 확인. 데스매치 혼자.
//  1) 기본 키: 런타임 기본 매핑 사본이 원본(IMC_Player)과 줄 수가 같고 Space 점프 줄이 있다. 실제 Space로 점프.
//  2) ValorBindKey Jump V: 사본에서 Space가 빠지고 V가 들어간다. 실제 Space는 점프하지 않고 V는 점프한다.
//  3) 무기 슬롯 컨텍스트: 근접 → N. 실제 N으로 칼을 든다, 3은 아무것도 안 한다.
//  4) 설정 창(F10) KEYS 탭: 재장전 칸 클릭 → K 누름 → 재장전 = K. 다시 클릭 → Esc는 취소(창은 열린 채).
//     사격 칸 → 휠 위: 이전 무기와 서로 바뀐다(이전 무기 = LMB). 탭 캡처(Saved/KeyBindingFlow/Settings_Keys.png).
//     보조 칸(9-2): 콘솔 ValorBindKey2 Jump J → 실제 J로 점프. 재장전 보조 칸 클릭 → L, 다시 → Backspace로 비움(캡처에는 L이 보인다).
//     RESET TAB → 모두 기본(보조 키 없음). Esc로 창 닫기.
//  끝나면(실패해도) 처음 키 설정으로 되돌려 저장한다. 로그는 KEYS로 시작한다.
// 실행:
//   UnrealEditor.exe Valor.uproject "/Game/Maps/ThridPersonExampleMap?game=DM" -game -windowed -ResX=1280 -ResY=720
//     -ExecCmds="Automation RunTests Valor.Tools.KeyBindingFlow; Quit"
// =====================================================================================================

namespace ValorKeyBindingFlowTool
{
	UWorld* FindGameWorld()
	{
		for (const FWorldContext& WorldContext : GEngine->GetWorldContexts())
		{
			if (WorldContext.WorldType == EWorldType::Game && WorldContext.World())
			{
				return WorldContext.World();
			}
		}
		return nullptr;
	}

	// 컨텍스트에 그 액션 + 키 줄이 몇 개 있나.
	int32 CountMappings(const UInputMappingContext* Context, const UInputAction* Action, const FKey& Key)
	{
		int32 Count = 0;
		if (Context)
		{
			for (const FEnhancedActionKeyMapping& Mapping : Context->GetMappings())
			{
				if ((!Action || Mapping.Action == Action) && Mapping.Key == Key)
				{
					++Count;
				}
			}
		}
		return Count;
	}

	class FValorKeyBindingFlowCommand : public IAutomationLatentCommand
	{
	public:
		explicit FValorKeyBindingFlowCommand(FAutomationTestBase* InTest)
			: Test(InTest)
		{
			OutputDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("KeyBindingFlow"));
			IFileManager::Get().MakeDirectory(*OutputDirectory, true);
		}

		virtual bool Update() override
		{
			const double Now = FPlatformTime::Seconds();
			if (StartTime < 0.0)
			{
				StartTime = Now;
			}
			if (Now - StartTime > 90.0)
			{
				Test->AddError(FString::Printf(TEXT("KEYS 90초 안에 끝나지 않았습니다(단계 %d)."), Step));
				Restore();
				return true;
			}
			if (Now < WaitUntil)
			{
				return false;
			}

			UWorld* World = FindGameWorld();
			AValorPlayerController* Controller = World ? Cast<AValorPlayerController>(GEngine->GetFirstLocalPlayerController(World)) : nullptr;
			AValorCharacter* Me = Controller ? Cast<AValorCharacter>(Controller->GetPawn()) : nullptr;
			UValorCombatComponent* Combat = Me ? Me->GetCombatComponent() : nullptr;
			UValorInputRouterComponent* Router = Me ? Me->FindComponentByClass<UValorInputRouterComponent>() : nullptr;
			AValorHUD* HUD = Controller ? Cast<AValorHUD>(Controller->GetHUD()) : nullptr;
			if (!Controller || !Me || !Combat || !Router || !HUD || !Me->IsAlive())
			{
				return false;
			}
			UValorUserSettings& Settings = UValorUserSettings::Get();
			UCharacterMovementComponent* Movement = Me->GetCharacterMovement();

			// 누른 키는 다음 프레임 이후에 뗀다(같은 프레임에 누르고 떼면 Enhanced Input은 누름을 보지 못한다).
			if (PendingRelease.IsValid())
			{
				PressKey(*Controller, PendingRelease, IE_Released);
				PendingRelease = EKeys::Invalid;
				Wait(0.3);
				return false;
			}

			switch (Step)
			{
			case 0:
			{
				if (!Combat->GetEquippedWeapon() || !Combat->IsEquipReady() || Movement->IsFalling())
				{
					return false;
				}
				SavedBindings = Settings.GetKeyBindings();
				bSnapshotTaken = true;
				Settings.ResetKeyBindings();
				Settings.Save();

				// 1) 기본 키 사본.
				const UInputMappingContext* PlayerContext = Router->GetPlayerMappingContext();
				const UInputMappingContext* Source = Router->GetSourcePlayerMappingContext();
				Test->AddInfo(FString::Printf(TEXT("KEYS source=%s rows=%d copy rows=%d weapon rows=%d"), *GetNameSafe(Source),
					Source ? Source->GetMappings().Num() : -1, PlayerContext ? PlayerContext->GetMappings().Num() : -1,
					Router->GetWeaponSlotMappingContext() ? Router->GetWeaponSlotMappingContext()->GetMappings().Num() : -1));
				Test->TestTrue(TEXT("KEYS 사본이 원본과 줄 수가 같다"), PlayerContext && Source && PlayerContext->GetMappings().Num() == Source->GetMappings().Num());
				Test->TestEqual(TEXT("KEYS 사본에 Space 점프 줄"), CountMappings(PlayerContext, nullptr, EKeys::SpaceBar), 1);
				Test->TestEqual(TEXT("KEYS 사본에 W 줄(이동)"), CountMappings(PlayerContext, nullptr, EKeys::W), 1);
				Test->TestTrue(TEXT("KEYS 사본에 게임패드 줄이 남아 있다"), CountMappings(PlayerContext, nullptr, EKeys::Gamepad_Left2D) > 0);

				PressKey(*Controller, EKeys::SpaceBar, IE_Pressed);
				Step = 1;
				Wait(0.15);
				return false;
			}

			case 1:
				Test->TestTrue(TEXT("KEYS 기본 Space로 점프"), Movement->IsFalling());
				PressKey(*Controller, EKeys::SpaceBar, IE_Released);
				Step = 2;
				Wait(1.2);
				return false;

			case 2:
			{
				if (Movement->IsFalling())
				{
					return false;
				}
				// 2) 콘솔 명령으로 점프 → V.
				Controller->ValorBindKey(TEXT("Jump"), TEXT("V"));
				Test->TestEqual(TEXT("KEYS 점프 = V"), Settings.GetKey(EValorKeyAction::Jump), EKeys::V);
				const UInputMappingContext* PlayerContext = Router->GetPlayerMappingContext();
				Test->TestEqual(TEXT("KEYS 사본에서 Space 빠짐"), CountMappings(PlayerContext, nullptr, EKeys::SpaceBar), 0);
				Test->TestEqual(TEXT("KEYS 사본에 V 들어감"), CountMappings(PlayerContext, nullptr, EKeys::V), 1);
				// 매핑 다시 계산은 다음 입력 처리 때 일어난다.
				Step = 20;
				Wait(0.1);
				return false;
			}

			case 20:
				PressKey(*Controller, EKeys::SpaceBar, IE_Pressed);
				Step = 3;
				Wait(0.15);
				return false;

			case 3:
				Test->TestFalse(TEXT("KEYS 바꾼 뒤 Space는 점프하지 않는다"), Movement->IsFalling());
				PressKey(*Controller, EKeys::SpaceBar, IE_Released);
				PressKey(*Controller, EKeys::V, IE_Pressed);
				Step = 4;
				Wait(0.15);
				return false;

			case 4:
				Test->TestTrue(TEXT("KEYS V로 점프"), Movement->IsFalling());
				PressKey(*Controller, EKeys::V, IE_Released);
				Step = 30;
				Wait(1.2);
				return false;

			case 30:
				if (Movement->IsFalling())
				{
					return false;
				}
				// 2-1) 보조 키(9-2): 점프 보조 = J. 사본에 V 줄과 J 줄(같은 점프 줄을 베낌).
				Controller->ValorBindKey2(TEXT("Jump"), TEXT("J"));
				Test->TestEqual(TEXT("KEYS 점프 보조 = J"), Settings.GetKey(EValorKeyAction::Jump, 1), EKeys::J);
				Test->TestEqual(TEXT("KEYS 사본에 V 줄 그대로"), CountMappings(Router->GetPlayerMappingContext(), nullptr, EKeys::V), 1);
				Test->TestEqual(TEXT("KEYS 사본에 J 줄"), CountMappings(Router->GetPlayerMappingContext(), nullptr, EKeys::J), 1);
				Step = 31;
				Wait(0.1);
				return false;

			case 31:
				PressKey(*Controller, EKeys::J, IE_Pressed);
				Step = 32;
				Wait(0.15);
				return false;

			case 32:
				Test->TestTrue(TEXT("KEYS 보조 키 J로 점프"), Movement->IsFalling());
				PressKey(*Controller, EKeys::J, IE_Released);
				Step = 5;
				Wait(1.2);
				return false;

			case 5:
			{
				if (Movement->IsFalling() || !Combat->IsEquipReady())
				{
					return false;
				}
				// 3) 무기 슬롯: 근접 → N. 3은 이제 아무 동작도 없다.
				EValorKeyAction Swapped = EValorKeyAction::Count;
				Test->TestTrue(TEXT("KEYS 근접 → N"), Settings.SetKey(EValorKeyAction::EquipMelee, EKeys::N, Swapped));
				Test->TestEqual(TEXT("KEYS 무기 컨텍스트에 3 없음"), CountMappings(Router->GetWeaponSlotMappingContext(), nullptr, EKeys::Three), 0);
				Test->TestEqual(TEXT("KEYS 무기 컨텍스트에 Esc 그대로"), CountMappings(Router->GetWeaponSlotMappingContext(), nullptr, EKeys::Escape), 1);
				SlotBefore = Combat->GetActiveSlot();
				Test->TestTrue(TEXT("KEYS 시작 무기는 칼이 아니다"), SlotBefore != EValorWeaponSlot::Melee);
				Step = 21;
				Wait(0.1);
				return false;
			}

			case 21:
				Tap(*Controller, EKeys::Three);
				Step = 6;
				return false;

			case 6:
				Test->TestEqual(TEXT("KEYS 3은 무기를 바꾸지 않는다"), Combat->GetActiveSlot(), SlotBefore);
				Tap(*Controller, EKeys::N);
				Step = 7;
				return false;

			case 7:
				Test->TestEqual(TEXT("KEYS Z로 칼"), Combat->GetActiveSlot(), EValorWeaponSlot::Melee);

				// 4) 설정 창 KEYS 탭.
				Tap(*Controller, EKeys::F10);
				Step = 8;
				return false;

			case 8:
				Test->TestTrue(TEXT("KEYS F10으로 설정 창"), Controller->IsSettingsOpen());
				HUD->NotifyHitBoxClick(TEXT("Set_Tab_2"));
				Test->TestEqual(TEXT("KEYS 키 탭"), Controller->SettingsTab, 2);
				HUD->NotifyHitBoxClick(TEXT("Set_Key_Reload"));
				Test->TestEqual(TEXT("KEYS 재장전 칸이 키를 기다린다"), Controller->KeyCaptureAction, EValorKeyAction::Reload);
				PressKey(*Controller, EKeys::K, IE_Pressed);
				PressKey(*Controller, EKeys::K, IE_Released);
				Test->TestEqual(TEXT("KEYS 재장전 = K"), Settings.GetKey(EValorKeyAction::Reload), EKeys::K);
				Test->TestEqual(TEXT("KEYS 기다림 끝"), Controller->KeyCaptureAction, EValorKeyAction::Count);

				// Esc는 취소만(창은 열린 채, 키는 그대로).
				HUD->NotifyHitBoxClick(TEXT("Set_Key_Reload"));
				PressKey(*Controller, EKeys::Escape, IE_Pressed);
				PressKey(*Controller, EKeys::Escape, IE_Released);
				Test->TestEqual(TEXT("KEYS Esc = 취소"), Controller->KeyCaptureAction, EValorKeyAction::Count);
				Test->TestTrue(TEXT("KEYS Esc로 취소해도 창은 열려 있다"), Controller->IsSettingsOpen());
				Test->TestEqual(TEXT("KEYS 취소하면 재장전 그대로 K"), Settings.GetKey(EValorKeyAction::Reload), EKeys::K);

				// 보조 칸(9-2): 재장전 보조 = L, 다시 눌러 Backspace = 비움.
				HUD->NotifyHitBoxClick(TEXT("Set_Key2_Reload"));
				Test->TestTrue(TEXT("KEYS 재장전 보조 칸이 키를 기다린다"), Controller->KeyCaptureAction == EValorKeyAction::Reload && Controller->KeyCaptureSlot == 1);
				PressKey(*Controller, EKeys::L, IE_Pressed);
				PressKey(*Controller, EKeys::L, IE_Released);
				Test->TestEqual(TEXT("KEYS 재장전 보조 = L"), Settings.GetKey(EValorKeyAction::Reload, 1), EKeys::L);
				Test->TestEqual(TEXT("KEYS 재장전 기본은 그대로 K"), Settings.GetKey(EValorKeyAction::Reload), EKeys::K);
				HUD->NotifyHitBoxClick(TEXT("Set_Key2_Reload"));
				PressKey(*Controller, EKeys::BackSpace, IE_Pressed);
				PressKey(*Controller, EKeys::BackSpace, IE_Released);
				Test->TestFalse(TEXT("KEYS Backspace로 보조 비움"), Settings.GetKey(EValorKeyAction::Reload, 1).IsValid());
				Test->AddInfo(FString::Printf(TEXT("KEYS clear message=\"%s\""), *Controller->KeyBindMessage));
				HUD->NotifyHitBoxClick(TEXT("Set_Key2_Reload"));
				PressKey(*Controller, EKeys::L, IE_Pressed);
				PressKey(*Controller, EKeys::L, IE_Released);

				// 쓰고 있는 키 → 서로 바꿈.
				HUD->NotifyHitBoxClick(TEXT("Set_Key_Fire"));
				PressKey(*Controller, EKeys::MouseScrollUp, IE_Pressed);
				PressKey(*Controller, EKeys::MouseScrollUp, IE_Released);
				Test->TestEqual(TEXT("KEYS 사격 = 휠 위"), Settings.GetKey(EValorKeyAction::Fire), EKeys::MouseScrollUp);
				Test->TestEqual(TEXT("KEYS 이전 무기 = LMB(서로 바꿈)"), Settings.GetKey(EValorKeyAction::PreviousWeapon), EKeys::LeftMouseButton);
				Test->AddInfo(FString::Printf(TEXT("KEYS message=\"%s\""), *Controller->KeyBindMessage));

				// 기다리는 칸이 보이게 하나 더 누른 상태로 캡처(한 프레임 이상 그린 뒤).
				HUD->NotifyHitBoxClick(TEXT("Set_Key_Signature"));
				Step = 23;
				Wait(0.3);
				return false;

			case 23:
				Test->AddInfo(FString::Printf(TEXT("KEYS capture tab=%d open=%d waiting=%d"), Controller->SettingsTab, Controller->IsSettingsOpen() ? 1 : 0,
					static_cast<int32>(Controller->KeyCaptureAction)));
				FScreenshotRequest::RequestScreenshot(OutputDirectory / TEXT("Settings_Keys.png"), true, false);
				Step = 9;
				Wait(0.5);
				return false;

			case 9:
			{
				Controller->CancelKeyCapture();
				HUD->NotifyHitBoxClick(TEXT("Set_Reset"));
				bool bAllDefault = true;
				for (int32 Index = 0; Index < ValorKeyBindingRules::NumActions; ++Index)
				{
					const EValorKeyAction Action = static_cast<EValorKeyAction>(Index);
					bAllDefault &= Settings.GetKey(Action) == ValorKeyBindingRules::GetDefaultKey(Action) && !Settings.GetKey(Action, 1).IsValid();
				}
				Test->TestTrue(TEXT("KEYS RESET TAB → 모두 기본"), bAllDefault);
				Test->TestEqual(TEXT("KEYS 초기화 후 사본에 Space 다시"), CountMappings(Router->GetPlayerMappingContext(), nullptr, EKeys::SpaceBar), 1);
				Step = 22;
				Wait(0.1);
				return false;
			}

			case 22:
			{
				Tap(*Controller, EKeys::Escape);
				Step = 10;
				return false;
			}

			case 10:
				Test->TestFalse(TEXT("KEYS Esc로 창 닫힘"), Controller->IsSettingsOpen());
				Test->AddInfo(FString::Printf(TEXT("KEYS done, capture=%s"), *OutputDirectory));
				Restore();
				return true;

			default:
				Restore();
				return true;
			}
		}

	private:
		void Wait(double Seconds)
		{
			WaitUntil = FPlatformTime::Seconds() + Seconds;
		}

		// 누르고 다음 Update에서 뗀다.
		void Tap(AValorPlayerController& Controller, const FKey& Key)
		{
			PressKey(Controller, Key, IE_Pressed);
			PendingRelease = Key;
			Wait(0.1);
		}

		// 실제 키보드와 같은 경로(뷰포트 → 컨트롤러 InputKey).
		static void PressKey(AValorPlayerController& Controller, const FKey& Key, EInputEvent Event)
		{
			Controller.InputKey(FInputKeyParams(Key, Event, Event == IE_Pressed ? 1.0 : 0.0, false));
		}

		void Restore()
		{
			if (!bSnapshotTaken)
			{
				return;
			}
			UValorUserSettings& Settings = UValorUserSettings::Get();
			Settings.SetKeyBindings(SavedBindings);
			Settings.Save();
			bSnapshotTaken = false;
		}

		FAutomationTestBase* Test = nullptr;
		FString OutputDirectory;
		int32 Step = 0;
		double StartTime = -1.0;
		double WaitUntil = 0.0;
		EValorWeaponSlot SlotBefore = EValorWeaponSlot::Primary;
		bool bSnapshotTaken = false;
		FValorKeyBindings SavedBindings;
		FKey PendingRelease;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorKeyBindingFlowTool, "Valor.Tools.KeyBindingFlow", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorKeyBindingFlowTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorKeyBindingFlowTool::FValorKeyBindingFlowCommand(this));
	return true;
}

#endif
