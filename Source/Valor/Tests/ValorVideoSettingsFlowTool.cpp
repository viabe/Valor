#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Player/ValorPlayerController.h"
#include "Scalability.h"
#include "Settings/ValorCrosshairCode.h"
#include "Settings/ValorUserSettings.h"
#include "UI/ValorHUD.h"
#include "UnrealClient.h"

#if WITH_DEV_AUTOMATION_TESTS

// =====================================================================================================
// 개발 도구: 화면 설정과 조준선 코드(8-5). 데스매치 혼자.
//  1) 설정 창 VIDEO 탭: 품질 [<] 두 번(EPIC → MEDIUM), 프레임 제한 [>] 세 번(→ 120), VSYNC ON, 그림자 [>](→ HIGH, 9-4), 렌더 배율 [<](→ 90%)을 클릭 영역으로 → 저장값과
//     엔진 값(확장성 단계, t.MaxFPS, r.VSync)이 바로 바뀐다. 캡처.
//  2) CROSSHAIR 탭: 클립보드에 발로란트 코드를 넣고 PASTE CODE → 조준선이 바뀐다(캡처). COPY CODE → 클립보드에 같은 코드.
//  3) 콘솔 ValorCrosshairImport(빨강) / ValorCrosshairExport.
//  4) VIDEO 탭 RESET TAB → 기본값(EPIC, 제한 없음, VSYNC OFF)이 엔진에도.
//  끝나면(실패해도) 조준선·화면 설정·클립보드를 처음으로 되돌린다. 창 모드·해상도는 도구 창이 바뀌므로 누르지 않는다(단위 테스트가 규칙을 본다).
// 로그는 VIDEO로 시작한다. 캡처: Saved/VideoSettingsFlow.
// 실행:
//   UnrealEditor.exe Valor.uproject "/Game/Maps/ThridPersonExampleMap?game=DM" -game -windowed -ResX=1280 -ResY=720
//     -ExecCmds="Automation RunTests Valor.Tools.VideoSettingsFlow; Quit"
// =====================================================================================================

namespace ValorVideoSettingsFlowTool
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

	int32 GetCVarInt(const TCHAR* Name)
	{
		const IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name);
		return Variable ? Variable->GetInt() : -1;
	}

	float GetCVarFloat(const TCHAR* Name)
	{
		const IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name);
		return Variable ? Variable->GetFloat() : -1.0f;
	}

	// 확인용 코드: 하늘색, 외곽선 끔, 가운데 점 4, 안쪽 길이 3·간격 1, 바깥 선 끔.
	const TCHAR* TestCode = TEXT("0;P;c;5;h;0;d;1;z;4;0l;3;0o;1;1b;0");

	class FValorVideoSettingsFlowCommand : public IAutomationLatentCommand
	{
	public:
		explicit FValorVideoSettingsFlowCommand(FAutomationTestBase* InTest)
			: Test(InTest)
		{
			OutputDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("VideoSettingsFlow"));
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
				Test->AddError(FString::Printf(TEXT("VIDEO 60초 안에 끝나지 않았습니다(단계 %d)."), Step));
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
				// 처음 설정을 적어 두고 기본 화면 설정에서 시작한다.
				SavedCrosshair = Settings.GetCrosshair();
				SavedGraphics = Settings.GetGraphics();
				bSectionExisted = GConfig->DoesSectionExist(SettingsSection, *GGameUserSettingsIni);
				FPlatformApplicationMisc::ClipboardPaste(SavedClipboard);
				bSnapshotTaken = true;
				Settings.ResetCrosshair();
				Settings.ResetGraphics();
				Settings.Save();
				Controller->SetSettingsOpen(true);
				HUD->NotifyHitBoxClick(TEXT("Set_Tab_4"));
				Step = 1;
				Wait(0.3);
				return false;

			case 1:
			{
				// 1) VIDEO 탭 클릭.
				Expect(Controller->SettingsTab == 4, TEXT("VIDEO 탭으로"));
				HUD->NotifyHitBoxClick(TEXT("Set_Quality_Minus"));
				HUD->NotifyHitBoxClick(TEXT("Set_Quality_Minus"));
				HUD->NotifyHitBoxClick(TEXT("Set_FpsLimit_Plus"));
				HUD->NotifyHitBoxClick(TEXT("Set_FpsLimit_Plus"));
				HUD->NotifyHitBoxClick(TEXT("Set_FpsLimit_Plus"));
				HUD->NotifyHitBoxClick(TEXT("Set_VSync_On"));
				// 9-4: 전체 MEDIUM 뒤 그림자만 HIGH, 렌더 배율 90%.
				HUD->NotifyHitBoxClick(TEXT("Set_Shadows_Plus"));
				HUD->NotifyHitBoxClick(TEXT("Set_RenderScale_Minus"));
				const FValorGraphicsSettings& Graphics = Settings.GetGraphics();
				const Scalability::FQualityLevels Levels = Scalability::GetQualityLevels();
				Test->AddInfo(FString::Printf(TEXT("VIDEO after clicks: quality=%d fps=%d vsync=%d customized=%d | engine view=%d shadow=%d maxfps=%.0f r.vsync=%d"),
					Graphics.Quality, Graphics.FrameRateLimit, Graphics.bVSync ? 1 : 0, Graphics.bCustomized ? 1 : 0, Levels.ViewDistanceQuality, Levels.ShadowQuality,
					GetCVarFloat(TEXT("t.MaxFPS")), GetCVarInt(TEXT("r.VSync"))));
				Expect(Graphics.Quality == 1 && Graphics.FrameRateLimit == 120 && Graphics.bVSync && Graphics.bCustomized, TEXT("저장값: MEDIUM, 120 FPS, VSYNC ON"));
				Expect(Graphics.ShadowQuality == 2 && Graphics.TextureQuality == 1 && Graphics.RenderScale == 90, TEXT("저장값: 그림자 HIGH, 텍스처 MEDIUM, 렌더 배율 90"));
				Expect(Levels.ViewDistanceQuality == 1 && Levels.TextureQuality == 1 && Levels.ShadowQuality == 2, TEXT("엔진 확장성 MEDIUM, 그림자만 HIGH"));
				Expect(FMath::IsNearlyEqual(Levels.ResolutionQuality, 90.0f), TEXT("엔진 렌더 배율 90"));
				Expect(FMath::IsNearlyEqual(GetCVarFloat(TEXT("t.MaxFPS")), 120.0f), TEXT("t.MaxFPS 120"));
				Expect(GetCVarInt(TEXT("r.VSync")) == 1, TEXT("r.VSync 1"));
				const FString Saved = GConfig->GetStr(SettingsSection, TEXT("Graphics"), GGameUserSettingsIni);
				Test->AddInfo(FString::Printf(TEXT("VIDEO saved: %s"), *Saved));
				Expect(Saved.Contains(TEXT("Quality=1")) && Saved.Contains(TEXT("FrameRateLimit=120")) && Saved.Contains(TEXT("ShadowQuality=2")) && Saved.Contains(TEXT("RenderScale=90")),
					TEXT("저장 파일에 쓰임"));
				Step = 2;
				Wait(0.5);
				return false;
			}

			case 2:
				FScreenshotRequest::RequestScreenshot(OutputDirectory / TEXT("Settings_Video.png"), true, false);
				Step = 3;
				Wait(0.3);
				return false;

			case 3:
			{
				// 2) CROSSHAIR 탭: 붙여넣기.
				HUD->NotifyHitBoxClick(TEXT("Set_Tab_1"));
				FPlatformApplicationMisc::ClipboardCopy(TestCode);
				HUD->NotifyHitBoxClick(TEXT("Set_CodePaste"));
				const FValorCrosshairSettings& Crosshair = Settings.GetCrosshair();
				Test->AddInfo(FString::Printf(TEXT("VIDEO pasted: color=%s outlines=%d dot=%d/%.0f inner=%.0f/%.0f outer=%d message='%s' code=%s"), *Crosshair.Color.ToHex(),
					Crosshair.bOutlines ? 1 : 0, Crosshair.bCenterDot ? 1 : 0, Crosshair.CenterDotThickness, Crosshair.Inner.Length, Crosshair.Inner.Offset, Crosshair.Outer.bShow ? 1 : 0,
					*Controller->KeyBindMessage, *ValorCrosshairCode::Make(Crosshair)));
				Expect(Crosshair.Color == FColor(0, 255, 255) && !Crosshair.bOutlines && Crosshair.bCenterDot && FMath::IsNearlyEqual(Crosshair.CenterDotThickness, 4.0f), TEXT("붙여넣기: 하늘색, 외곽선 끔, 점 4"));
				Expect(FMath::IsNearlyEqual(Crosshair.Inner.Length, 3.0f) && FMath::IsNearlyEqual(Crosshair.Inner.Offset, 1.0f) && !Crosshair.Outer.bShow, TEXT("붙여넣기: 안쪽 3/1, 바깥 끔"));
				Expect(Controller->KeyBindMessage.Contains(TEXT("IMPORTED")), TEXT("가져옴 안내"));
				Step = 4;
				Wait(0.4);
				return false;
			}

			case 4:
				FScreenshotRequest::RequestScreenshot(OutputDirectory / TEXT("Settings_CrosshairCode.png"), true, false);
				Step = 5;
				Wait(0.3);
				return false;

			case 5:
			{
				// 복사: 클립보드를 비우고 COPY CODE.
				FPlatformApplicationMisc::ClipboardCopy(TEXT(""));
				HUD->NotifyHitBoxClick(TEXT("Set_CodeCopy"));
				FString Clipboard;
				FPlatformApplicationMisc::ClipboardPaste(Clipboard);
				Test->AddInfo(FString::Printf(TEXT("VIDEO copied: %s"), *Clipboard));
				Expect(Clipboard == TestCode, TEXT("복사한 코드 = 붙여 넣은 코드"));

				// 잘못된 코드는 조준선을 바꾸지 않는다.
				FPlatformApplicationMisc::ClipboardCopy(TEXT("hello"));
				HUD->NotifyHitBoxClick(TEXT("Set_CodePaste"));
				Expect(ValorCrosshairCode::Make(Settings.GetCrosshair()) == TestCode && Controller->KeyBindMessage.Contains(TEXT("NOT A CROSSHAIR CODE")), TEXT("잘못된 코드: 그대로, 안내"));

				// 3) 콘솔.
				Controller->SetSettingsOpen(false);
				Controller->ConsoleCommand(TEXT("ValorCrosshairImport 0;P;c;7;d;1"));
				Test->AddInfo(FString::Printf(TEXT("VIDEO console import: color=%s dot=%d"), *Settings.GetCrosshair().Color.ToHex(), Settings.GetCrosshair().bCenterDot ? 1 : 0));
				Expect(Settings.GetCrosshair().Color == FColor(255, 0, 0) && Settings.GetCrosshair().bCenterDot, TEXT("콘솔 가져오기: 빨강, 점"));
				Controller->ConsoleCommand(TEXT("ValorCrosshairExport"));
				FPlatformApplicationMisc::ClipboardPaste(Clipboard);
				Expect(Clipboard == TEXT("0;P;c;7;d;1"), TEXT("콘솔 내보내기 → 클립보드"));

				// 4) VIDEO 탭 초기화.
				Controller->SetSettingsOpen(true);
				HUD->NotifyHitBoxClick(TEXT("Set_Tab_4"));
				HUD->NotifyHitBoxClick(TEXT("Set_Reset"));
				const FValorGraphicsSettings& Graphics = Settings.GetGraphics();
				Test->AddInfo(FString::Printf(TEXT("VIDEO reset: quality=%d fps=%d vsync=%d | engine view=%d maxfps=%.0f r.vsync=%d"), Graphics.Quality, Graphics.FrameRateLimit,
					Graphics.bVSync ? 1 : 0, Scalability::GetQualityLevels().ViewDistanceQuality, GetCVarFloat(TEXT("t.MaxFPS")), GetCVarInt(TEXT("r.VSync"))));
				Expect(Graphics.Quality == 3 && Graphics.FrameRateLimit == 0 && !Graphics.bVSync, TEXT("초기화: EPIC, 제한 없음, VSYNC OFF"));
				Expect(Scalability::GetQualityLevels().ViewDistanceQuality == 3 && Scalability::GetQualityLevels().ShadowQuality == 3 && GetCVarInt(TEXT("r.VSync")) == 0 && GetCVarFloat(TEXT("t.MaxFPS")) <= 0.0f, TEXT("초기화가 엔진에도"));
				Controller->SetSettingsOpen(false);
				Restore();
				return true;
			}

			default:
				return true;
			}
		}

	private:
		void Expect(bool bCondition, const TCHAR* What)
		{
			if (!bCondition)
			{
				Test->AddError(FString::Printf(TEXT("VIDEO 실패: %s"), What));
			}
		}

		void Wait(double Seconds)
		{
			WaitUntil = FPlatformTime::Seconds() + Seconds;
		}

		// 처음 설정으로(사용자 설정·클립보드를 남기지 않는다).
		void Restore()
		{
			if (!bSnapshotTaken)
			{
				return;
			}
			UValorUserSettings& Settings = UValorUserSettings::Get();
			Settings.EditCrosshair() = SavedCrosshair;
			Settings.EditGraphics() = SavedGraphics;
			Settings.Save();
			// Save는 값이 바뀌면 "바꾼 적 있음"으로 표시한다. 처음 표시로 되돌린다.
			Settings.EditGraphics().bCustomized = SavedGraphics.bCustomized;
			if (bSectionExisted)
			{
				Settings.Save();
			}
			else
			{
				GConfig->EmptySection(SettingsSection, *GGameUserSettingsIni);
				GConfig->Flush(false, *GGameUserSettingsIni);
			}
			FPlatformApplicationMisc::ClipboardCopy(*SavedClipboard);
			bSnapshotTaken = false;
		}

		FAutomationTestBase* Test = nullptr;
		FString OutputDirectory;
		int32 Step = 0;
		double StartTime = -1.0;
		double WaitUntil = 0.0;
		bool bSnapshotTaken = false;
		bool bSectionExisted = false;
		FString SavedClipboard;
		FValorCrosshairSettings SavedCrosshair;
		FValorGraphicsSettings SavedGraphics;
		static constexpr const TCHAR* SettingsSection = TEXT("/Script/Valor.ValorUserSettings");
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorVideoSettingsFlowTool, "Valor.Tools.VideoSettingsFlow", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorVideoSettingsFlowTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorVideoSettingsFlowTool::FValorVideoSettingsFlowCommand(this));
	return true;
}

#endif
