#include "Components/ValorCombatComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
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
// 개발 도구: 조준·저격 조준선(9-3). 데스매치 혼자(밴달).
//  1) 설정 창 CROSSHAIR 탭 → ADS 칸: ADS CROSSHAIR [>] 두 번(SCOPE DOT → SAME AS PRIMARY → CUSTOM), 색 하늘, 안쪽 길이 +4
//     → 조준 전용만 바뀌고 기본 조준선은 그대로. 코드에 s;1·A 구역. 캡처.
//  2) SNIPER 칸: 점 색 [>] 일곱 번(빨강), 두께 +5(1.5). 캡처.
//  3) 창을 닫고 실제 우클릭(누르기 방식)으로 조준 → 화면에 조준 전용 조준선(하늘색 선). 캡처.
//  끝나면(실패해도) 조준선·조작 설정을 처음으로 되돌린다. 로그는 XHAIR로 시작한다. 캡처: Saved/CrosshairProfileFlow.
// 실행:
//   UnrealEditor.exe Valor.uproject "/Game/Maps/ThridPersonExampleMap?game=DM" -game -windowed -ResX=1280 -ResY=720
//     -ExecCmds="Automation RunTests Valor.Tools.CrosshairProfileFlow; Quit"
// =====================================================================================================

namespace ValorCrosshairProfileFlowTool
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

	class FValorCrosshairProfileFlowCommand : public IAutomationLatentCommand
	{
	public:
		explicit FValorCrosshairProfileFlowCommand(FAutomationTestBase* InTest)
			: Test(InTest)
		{
			OutputDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("CrosshairProfileFlow"));
			IFileManager::Get().MakeDirectory(*OutputDirectory, true);
		}

		virtual bool Update() override
		{
			const double Now = FPlatformTime::Seconds();
			if (StartTime < 0.0)
			{
				StartTime = Now;
			}
			if (Now - StartTime > 60.0)
			{
				Test->AddError(FString::Printf(TEXT("XHAIR 60초 안에 끝나지 않았습니다(단계 %d)."), Step));
				Restore();
				return true;
			}
			if (Now < WaitUntil)
			{
				return false;
			}

			UWorld* World = FindGameWorld();
			AValorPlayerController* Controller = World ? Cast<AValorPlayerController>(GEngine->GetFirstLocalPlayerController(World)) : nullptr;
			AValorHUD* HUD = Controller ? Cast<AValorHUD>(Controller->GetHUD()) : nullptr;
			AValorCharacter* Character = Controller ? Cast<AValorCharacter>(Controller->GetPawn()) : nullptr;
			UValorCombatComponent* Combat = Character ? Character->GetCombatComponent() : nullptr;
			if (!Controller || !HUD || !Combat || !Combat->GetEquippedWeapon() || !Combat->IsEquipReady())
			{
				return false;
			}
			UValorUserSettings& Settings = UValorUserSettings::Get();
			const TArray<FColor>& Presets = ValorSettingsRules::GetCrosshairColorPresets();

			switch (Step)
			{
			case 0:
			{
				SavedData = Settings.MakeCrosshairCodeData();
				SavedPrimary = Settings.GetCrosshair();
				SavedMode = Settings.GetAdsCrosshairMode();
				SavedAds = Settings.GetCustomAdsCrosshair();
				SavedSniper = Settings.GetSniperCrosshair();
				SavedControls = Settings.GetControls();
				bSectionExisted = GConfig->DoesSectionExist(SettingsSection, *GGameUserSettingsIni);
				bSnapshotTaken = true;
				for (int32 Profile = 0; Profile < 3; ++Profile)
				{
					Settings.SetCrosshairEditProfile(Profile);
					Settings.ResetCrosshair();
				}
				Settings.Save();

				Controller->SetSettingsOpen(true);
				HUD->NotifyHitBoxClick(TEXT("Set_Tab_1"));
				HUD->NotifyHitBoxClick(TEXT("Set_Profile_1"));
				Expect(Settings.GetCrosshairEditProfile() == 1, TEXT("ADS 칸"));
				HUD->NotifyHitBoxClick(TEXT("Set_AdsMode_Plus"));
				HUD->NotifyHitBoxClick(TEXT("Set_AdsMode_Plus"));
				HUD->NotifyHitBoxClick(TEXT("Set_Color_5"));
				for (int32 Index = 0; Index < 4; ++Index)
				{
					HUD->NotifyHitBoxClick(TEXT("Set_InnerLength_Plus"));
				}
				const FString Code = ValorCrosshairCode::Make(Settings.MakeCrosshairCodeData());
				Test->AddInfo(FString::Printf(TEXT("XHAIR ads: mode=%d color=%s innerLen=%.0f | primary color=%s innerLen=%.0f | code=%s"),
					static_cast<int32>(Settings.GetAdsCrosshairMode()), *Settings.GetCustomAdsCrosshair().Color.ToHex(), Settings.GetCustomAdsCrosshair().Inner.Length,
					*Settings.GetCrosshair().Color.ToHex(), Settings.GetCrosshair().Inner.Length, *Code));
				Expect(Settings.GetAdsCrosshairMode() == EValorAdsCrosshairMode::Custom, TEXT("ADS CROSSHAIR = CUSTOM"));
				Expect(Settings.GetCustomAdsCrosshair().Color == Presets[5] && Settings.GetCustomAdsCrosshair().Inner.Length == 10.0f, TEXT("조준 전용: 하늘, 안쪽 길이 10"));
				Expect(Settings.GetCrosshair() .Color == FValorCrosshairSettings().Color && Settings.GetCrosshair().Inner.Length == FValorCrosshairSettings().Inner.Length, TEXT("기본 조준선 그대로"));
				Expect(Code == TEXT("0;s;1;A;c;5;0l;10"), TEXT("코드 0;s;1;A;c;5;0l;10"));
				Step = 1;
				Wait(0.4);
				return false;
			}

			case 1:
				FScreenshotRequest::RequestScreenshot(OutputDirectory / TEXT("Settings_Ads.png"), true, false);
				Step = 2;
				Wait(0.4);
				return false;

			case 2:
			{
				HUD->NotifyHitBoxClick(TEXT("Set_Profile_2"));
				for (int32 Index = 0; Index < 7; ++Index)
				{
					HUD->NotifyHitBoxClick(TEXT("Set_SniperColor_Plus"));
				}
				for (int32 Index = 0; Index < 5; ++Index)
				{
					HUD->NotifyHitBoxClick(TEXT("Set_SniperThickness_Plus"));
				}
				const FValorSniperCrosshairSettings& Sniper = Settings.GetSniperCrosshair();
				Test->AddInfo(FString::Printf(TEXT("XHAIR sniper: color=%s thickness=%.2f dot=%d code=%s"), *Sniper.Color.ToHex(), Sniper.CenterDotThickness, Sniper.bCenterDot ? 1 : 0,
					*ValorCrosshairCode::Make(Settings.MakeCrosshairCodeData())));
				Expect(Sniper.Color == Presets[7] && FMath::IsNearlyEqual(Sniper.CenterDotThickness, 1.5f, 0.001f), TEXT("저격 점: 빨강, 1.5"));
				Step = 3;
				Wait(0.4);
				return false;
			}

			case 3:
				FScreenshotRequest::RequestScreenshot(OutputDirectory / TEXT("Settings_Sniper.png"), true, false);
				Step = 4;
				Wait(0.4);
				return false;

			case 4:
				Settings.SetCrosshairEditProfile(0);
				Controller->SetSettingsOpen(false);
				Settings.EditControls().bToggleADS = false;
				PressKey(*Controller, EKeys::RightMouseButton, IE_Pressed);
				Step = 5;
				Wait(0.5);
				return false;

			case 5:
				Test->AddInfo(FString::Printf(TEXT("XHAIR aiming: zoomed=%d"), Combat->IsLocallyZoomed() ? 1 : 0));
				Expect(Combat->IsLocallyZoomed(), TEXT("우클릭으로 조준"));
				FScreenshotRequest::RequestScreenshot(OutputDirectory / TEXT("Game_Ads.png"), true, false);
				Step = 6;
				Wait(0.4);
				return false;

			case 6:
				PressKey(*Controller, EKeys::RightMouseButton, IE_Released);
				Restore();
				return true;

			default:
				return true;
			}
		}

	private:
		void Wait(double Seconds) { WaitUntil = FPlatformTime::Seconds() + Seconds; }

		void Expect(bool bCondition, const TCHAR* What)
		{
			if (!bCondition)
			{
				Test->AddError(FString::Printf(TEXT("XHAIR 실패: %s"), What));
			}
		}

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
			Settings.EditCrosshair() = SavedPrimary;
			Settings.SetAdsCrosshairMode(SavedMode);
			Settings.EditCustomAdsCrosshair() = SavedAds;
			Settings.EditSniperCrosshair() = SavedSniper;
			Settings.EditControls() = SavedControls;
			Settings.SetCrosshairEditProfile(0);
			if (bSectionExisted)
			{
				Settings.Save();
			}
			else
			{
				GConfig->EmptySection(SettingsSection, *GGameUserSettingsIni);
				GConfig->Flush(false, *GGameUserSettingsIni);
			}
			bSnapshotTaken = false;
		}

		FAutomationTestBase* Test = nullptr;
		FString OutputDirectory;
		int32 Step = 0;
		double StartTime = -1.0;
		double WaitUntil = 0.0;
		bool bSnapshotTaken = false;
		bool bSectionExisted = false;
		FValorCrosshairCodeData SavedData;
		FValorCrosshairSettings SavedPrimary;
		EValorAdsCrosshairMode SavedMode = EValorAdsCrosshairMode::Dot;
		FValorCrosshairSettings SavedAds;
		FValorSniperCrosshairSettings SavedSniper;
		FValorControlSettings SavedControls;
		static constexpr const TCHAR* SettingsSection = TEXT("/Script/Valor.ValorUserSettings");
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorCrosshairProfileFlowTool, "Valor.Tools.CrosshairProfileFlow", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorCrosshairProfileFlowTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorCrosshairProfileFlowTool::FValorCrosshairProfileFlowCommand(this));
	return true;
}

#endif
