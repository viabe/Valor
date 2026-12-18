#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Player/ValorPlayerController.h"
#include "Settings/ValorUserSettings.h"
#include "UI/ValorHUD.h"
#include "UnrealClient.h"

#if WITH_DEV_AUTOMATION_TESTS

// =====================================================================================================
// 개발 도구: 소리 설정(9-1). 데스매치 혼자.
//  1) 설정 창 AUDIO 탭: MASTER [-] 다섯 번(→ 95%), SOUND EFFECTS [-] 열 번(→ 90%), MUTE WHEN UNFOCUSED ON을 클릭 영역으로
//     → 저장값·저장 파일, 창이 뒤에 있을 때 곱(FApp)이 0. 캡처.
//  2) RESET TAB → 기본값(100%, 끔), 곱 1.
//  끝나면(실패해도) 소리 설정을 처음으로 되돌린다.
// 로그는 AUDIO로 시작한다. 캡처: Saved/AudioSettingsFlow.
// 실행:
//   UnrealEditor.exe Valor.uproject "/Game/Maps/ThridPersonExampleMap?game=DM" -game -windowed -ResX=1280 -ResY=720
//     -ExecCmds="Automation RunTests Valor.Tools.AudioSettingsFlow; Quit"
// =====================================================================================================

namespace ValorAudioSettingsFlowTool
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

	class FValorAudioSettingsFlowCommand : public IAutomationLatentCommand
	{
	public:
		explicit FValorAudioSettingsFlowCommand(FAutomationTestBase* InTest)
			: Test(InTest)
		{
			OutputDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("AudioSettingsFlow"));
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
				Test->AddError(FString::Printf(TEXT("AUDIO 60초 안에 끝나지 않았습니다(단계 %d)."), Step));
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
			if (!Controller || !HUD || !Controller->GetPawn())
			{
				return false;
			}
			UValorUserSettings& Settings = UValorUserSettings::Get();

			switch (Step)
			{
			case 0:
				SavedAudio = Settings.GetAudio();
				bSectionExisted = GConfig->DoesSectionExist(SettingsSection, *GGameUserSettingsIni);
				bSnapshotTaken = true;
				Settings.ResetAudio();
				Settings.Save();
				Controller->SetSettingsOpen(true);
				HUD->NotifyHitBoxClick(TEXT("Set_Tab_5"));
				Step = 1;
				Wait(0.3);
				return false;

			case 1:
			{
				Expect(Controller->SettingsTab == 5, TEXT("AUDIO 탭으로"));
				for (int32 Index = 0; Index < 5; ++Index)
				{
					HUD->NotifyHitBoxClick(TEXT("Set_MasterVolume_Minus"));
				}
				for (int32 Index = 0; Index < 10; ++Index)
				{
					HUD->NotifyHitBoxClick(TEXT("Set_SfxVolume_Minus"));
				}
				HUD->NotifyHitBoxClick(TEXT("Set_MuteUnfocused_On"));
				const FValorAudioSettings& Audio = Settings.GetAudio();
				const FString Saved = GConfig->GetStr(SettingsSection, TEXT("Audio"), GGameUserSettingsIni);
				Test->AddInfo(FString::Printf(TEXT("AUDIO after clicks: master=%.2f sfx=%.2f voice=%.2f mute=%d | unfocused mult=%.1f | saved: %s"),
					Audio.MasterVolume, Audio.SfxVolume, Audio.VoiceVolume, Audio.bMuteWhenUnfocused ? 1 : 0, FApp::GetUnfocusedVolumeMultiplier(), *Saved));
				Expect(FMath::IsNearlyEqual(Audio.MasterVolume, 0.95f, 0.001f) && FMath::IsNearlyEqual(Audio.SfxVolume, 0.9f, 0.001f), TEXT("저장값: 95% / 90%"));
				Expect(Audio.bMuteWhenUnfocused && FApp::GetUnfocusedVolumeMultiplier() == 0.0f, TEXT("뒤에 있으면 끔 → 곱 0"));
				Expect(Saved.Contains(TEXT("bMuteWhenUnfocused=True")), TEXT("저장 파일에 쓰임"));
				Step = 2;
				Wait(0.5);
				return false;
			}

			case 2:
				FScreenshotRequest::RequestScreenshot(OutputDirectory / TEXT("Settings_Audio.png"), true, false);
				Step = 3;
				Wait(0.4);
				return false;

			case 3:
			{
				HUD->NotifyHitBoxClick(TEXT("Set_Reset"));
				const FValorAudioSettings& Audio = Settings.GetAudio();
				Test->AddInfo(FString::Printf(TEXT("AUDIO after reset: master=%.2f sfx=%.2f mute=%d mult=%.1f"), Audio.MasterVolume, Audio.SfxVolume,
					Audio.bMuteWhenUnfocused ? 1 : 0, FApp::GetUnfocusedVolumeMultiplier()));
				Expect(Audio == FValorAudioSettings() && FApp::GetUnfocusedVolumeMultiplier() == 1.0f, TEXT("RESET TAB → 기본값"));
				Controller->SetSettingsOpen(false);
				Restore();
				return true;
			}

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
				Test->AddError(FString::Printf(TEXT("AUDIO 실패: %s"), What));
			}
		}

		void Restore()
		{
			if (!bSnapshotTaken)
			{
				return;
			}
			UValorUserSettings& Settings = UValorUserSettings::Get();
			Settings.EditAudio() = SavedAudio;
			if (bSectionExisted)
			{
				Settings.Save();
			}
			else
			{
				ValorAudioRules::Apply(SavedAudio);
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
		FValorAudioSettings SavedAudio;
		static constexpr const TCHAR* SettingsSection = TEXT("/Script/Valor.ValorUserSettings");
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorAudioSettingsFlowTool, "Valor.Tools.AudioSettingsFlow", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorAudioSettingsFlowTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorAudioSettingsFlowTool::FValorAudioSettingsFlowCommand(this));
	return true;
}

#endif
