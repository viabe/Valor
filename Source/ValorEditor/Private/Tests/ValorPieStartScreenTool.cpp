#include "Editor.h"
#include "Editor/EditorPerformanceSettings.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "ImageUtils.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Player/ValorPlayerController.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Tests/ValorWidgetToolCommon.h"
#include "UI/ValorHUD.h"
#include "UI/ValorHUDWidget.h"
#include "UI/ValorMainMenuWidget.h"
#include "ValorCharacter.h"
#include "ValorGameState.h"
#include "ValorMatchGameMode.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"

#if WITH_DEV_AUTOMATION_TESTS

// =====================================================================================================
// 개발 도구: 진짜 에디터 PIE에서 시작 화면이 먼저 나오는지 확인한다(에디터 창이 뜬다).
//  세 번 켠다: 리슨 서버 1인, Play As Client 2인(데디 서버), Valor.PIE.StartScreen 0.
//  - 시작 화면이 보이고, 접속 대기 시간(3초)이 지나도 경기가 시작되지 않으며, 게임 입력(W)이 먹지 않는다.
//  - 플레이를 실제 마우스로 누르면 화면이 걷힌다. 2인이면 둘 다 눌러야 요원 선택으로 넘어간다.
//  - 라운드에 들어가면 커서가 꺼지고 W로 움직인다.
// 저장 위치: Saved/PieStart. 로그는 PIESTART로 시작한다.
// 실행: UnrealEditor.exe Valor.uproject "/Game/Maps/ThridPersonExampleMap" -ExecCmds="Automation RunTests Valor.Tools.PieStart; Quit"
// 화면 없이(-NullRHI, 단위 테스트를 한꺼번에 돌릴 때) 켜면 위젯 배치가 안 돼 버튼을 못 찾으므로 건너뛴다(성공 + 경고).
// =====================================================================================================

namespace ValorPieStartScreenTool
{
	struct FScenario
	{
		const TCHAR* Name;
		EPlayNetMode NetMode;
		int32 Players;
		bool bStartScreen;
	};
	const FScenario Scenarios[] = {
		{TEXT("Listen1"), EPlayNetMode::PIE_ListenServer, 1, true},
		{TEXT("Client2"), EPlayNetMode::PIE_Client, 2, true},
		{TEXT("Off"), EPlayNetMode::PIE_ListenServer, 1, false}};

	void SetStartScreenVariable(int32 Value)
	{
		if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(TEXT("Valor.PIE.StartScreen")))
		{
			Variable->Set(Value, ECVF_SetByConsole);
		}
	}

	class FCommand : public IAutomationLatentCommand
	{
	public:
		explicit FCommand(FAutomationTestBase* InTest)
			: Test(InTest)
		{
			OutputDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("PieStart"));
			IFileManager::Get().MakeDirectory(*OutputDirectory, true);
			// 다른 창을 쓰는 동안에도 제 속도로 돌게 한다(저장하지 않는다).
			UEditorPerformanceSettings* Performance = GetMutableDefault<UEditorPerformanceSettings>();
			bSavedThrottle = Performance->bThrottleCPUWhenNotForeground;
			Performance->bThrottleCPUWhenNotForeground = false;
		}

		virtual ~FCommand() override
		{
			GetMutableDefault<UEditorPerformanceSettings>()->bThrottleCPUWhenNotForeground = bSavedThrottle;
			SetStartScreenVariable(1);
		}

		virtual bool Update() override
		{
			const double Now = FPlatformTime::Seconds();
			StepStart = StepStart < 0.0 ? Now : StepStart;
			if (Now - StepStart > 40.0)
			{
				Test->AddError(FString::Printf(TEXT("PIESTART 40초 넘게 멈춤: %s 단계 %d"), Scenarios[ScenarioIndex].Name, Step));
				GEditor->RequestEndPlayMap();
				return true;
			}
			if (Now < WaitUntil)
			{
				return false;
			}
			const FScenario& Scenario = Scenarios[ScenarioIndex];
			FindPlayers();
			const EValorRoundPhase Phase = ServerMode && ServerState ? ServerState->GetRoundPhase() : EValorRoundPhase::WaitingToStart;

			switch (Step)
			{
			case 0:
			{
				SetStartScreenVariable(Scenario.bStartScreen ? 1 : 0);
				ULevelEditorPlaySettings* Settings = NewObject<ULevelEditorPlaySettings>();
				Settings->SetPlayNetMode(Scenario.NetMode);
				Settings->SetPlayNumberOfClients(Scenario.Players);
				Settings->SetRunUnderOneProcess(true);
				Settings->bLaunchSeparateServer = false;
				Settings->NewWindowWidth = 960;
				Settings->NewWindowHeight = 540;
				FRequestPlaySessionParams Params;
				Params.WorldType = EPlaySessionWorldType::PlayInEditor;
				Params.EditorPlaySettings = Settings;
				GEditor->RequestPlaySession(Params);
				Next(1.0);
				return false;
			}

			case 1:
				if (Players.Num() < Scenario.Players || !ServerMode || !ServerState)
				{
					return false;
				}
				for (const AValorPlayerController* Player : Players)
				{
					if (!Player->GetPawn() || !GetHUD(Player))
					{
						return false;
					}
				}
				// 접속 대기(3초)보다 길게 둔다: 시작 화면이 없으면 이 사이에 요원 선택으로 넘어간다.
				for (AValorPlayerController* Player : Players)
				{
					StartLocations.Add(Player->GetPawn()->GetActorLocation());
					Player->InputKey(FInputKeyParams(EKeys::W, IE_Pressed, 1.0, false));
				}
				Next(4.5);
				return false;

			case 2:
				for (int32 Index = 0; Index < Players.Num(); ++Index)
				{
					Players[Index]->InputKey(FInputKeyParams(EKeys::W, IE_Released, 0.0, false));
					const UValorMainMenuWidget* Menu = GetHUD(Players[Index])->GetMainMenuWidget();
					const bool bMenu = Players[Index]->IsInMainMenu() && Menu && Menu->IsVisible();
					const double Moved = FVector::Dist2D(StartLocations[Index], Players[Index]->GetPawn()->GetActorLocation());
					Test->AddInfo(FString::Printf(TEXT("PIESTART %s[%d] opened: menu=%d phase=%d cursor=%d moved=%.0fcm"), Scenario.Name, Index, bMenu ? 1 : 0, static_cast<int32>(Phase), Players[Index]->bShowMouseCursor ? 1 : 0, Moved));
					Expect(bMenu == Scenario.bStartScreen, TEXT("시작 화면 표시"));
					if (Scenario.bStartScreen)
					{
						Expect(Players[Index]->bShowMouseCursor, TEXT("시작 화면에서 커서가 보임"));
						Expect(Moved < 5.0, TEXT("시작 화면에서는 W로 움직이지 않음"));
					}
					Shot(Players[Index], FString::Printf(TEXT("%s_%d_Start"), Scenario.Name, Index));
				}
				Expect((Phase == EValorRoundPhase::WaitingToStart) == Scenario.bStartScreen, TEXT("시작 화면이면 경기가 기다리고, 끄면 예전처럼 시작"));
				if (!Scenario.bStartScreen)
				{
					Step = 7;
					return false;
				}
				// 설정 버튼 → 설정 창 → Esc로 돌아옴.
				ClickButton(Players[0], TEXT("SettingsButton"));
				Next(0.4);
				return false;

			case 3:
				Expect(Players[0]->IsSettingsOpen(), TEXT("시작 화면의 설정 버튼"));
				Players[0]->InputKey(FInputKeyParams(EKeys::Escape, IE_Pressed, 1.0, false));
				Players[0]->InputKey(FInputKeyParams(EKeys::Escape, IE_Released, 0.0, false));
				Expect(!Players[0]->IsSettingsOpen() && Players[0]->IsInMainMenu(), TEXT("Esc로 시작 화면으로"));
				Next(0.4);
				return false;

			case 4:
				ClickButton(Players[0], TEXT("PlayButton"));
				Next(Scenario.Players > 1 ? 2.5 : 0.3);
				return false;

			case 5:
			{
				const UValorMainMenuWidget* Menu = GetHUD(Players[0])->GetMainMenuWidget();
				Expect(!Players[0]->IsInMainMenu() && Menu && !Menu->IsVisible(), TEXT("플레이를 누르면 시작 화면이 걷힘"));
				Expect(Phase == EValorRoundPhase::WaitingToStart, TEXT("플레이 직후(또는 다른 창이 아직 안 누름)에는 대기"));
				if (Scenario.Players > 1)
				{
					Expect(Players[1]->IsInMainMenu(), TEXT("다른 창은 아직 시작 화면"));
					Shot(Players[0], FString::Printf(TEXT("%s_0_Waiting"), Scenario.Name));
					ClickButton(Players[1], TEXT("PlayButton"));
				}
				Next(1.6);
				return false;
			}

			case 6:
				Test->AddInfo(FString::Printf(TEXT("PIESTART %s after play: phase=%d"), Scenario.Name, static_cast<int32>(Phase)));
				Expect(Phase == EValorRoundPhase::AgentSelect, TEXT("모두 플레이를 누르면 요원 선택으로"));
				for (int32 Index = 0; Index < Players.Num(); ++Index)
				{
					Expect(Players[Index]->IsAgentSelectOpen() && !Players[Index]->IsInMainMenu(), TEXT("요원 선택 창"));
					Shot(Players[Index], FString::Printf(TEXT("%s_%d_Select"), Scenario.Name, Index));
				}
				Next(0.0);
				return false;

			case 7:
				if (Phase == EValorRoundPhase::AgentSelect)
				{
					ServerMode->DebugSkipPhase();
					Wait(1.5);
					return false;
				}
				if (Phase != EValorRoundPhase::BuyPhase)
				{
					return false;
				}
				StartLocations.Reset();
				for (AValorPlayerController* Player : Players)
				{
					StartLocations.Add(Player->GetPawn() ? Player->GetPawn()->GetActorLocation() : FVector::ZeroVector);
					Player->InputKey(FInputKeyParams(EKeys::W, IE_Pressed, 1.0, false));
				}
				Next(0.7);
				return false;

			case 8:
				for (int32 Index = 0; Index < Players.Num(); ++Index)
				{
					AValorPlayerController* Player = Players[Index];
					Player->InputKey(FInputKeyParams(EKeys::W, IE_Released, 0.0, false));
					const double Moved = Player->GetPawn() ? FVector::Dist2D(StartLocations[Index], Player->GetPawn()->GetActorLocation()) : 0.0;
					const UValorHUDWidget* Widget = GetHUD(Player)->GetHUDWidget();
					Test->AddInfo(FString::Printf(TEXT("PIESTART %s[%d] in round: cursor=%d moved=%.0fcm hud=%d"), Scenario.Name, Index, Player->bShowMouseCursor ? 1 : 0, Moved, Widget && Widget->IsVisible() ? 1 : 0));
					Expect(!Player->bShowMouseCursor && Moved > 50.0, TEXT("라운드에서 커서가 꺼지고 W로 움직임"));
					Expect(Widget && Widget->IsVisible(), TEXT("인게임 HUD 위젯"));
					Shot(Player, FString::Printf(TEXT("%s_%d_Round"), Scenario.Name, Index));
				}
				GEditor->RequestEndPlayMap();
				Next(1.0);
				return false;

			default:
				if (GEditor->PlayWorld || GEditor->IsPlaySessionInProgress())
				{
					return false;
				}
				StartLocations.Reset();
				Step = 0;
				StepStart = -1.0;
				Wait(0.5);
				return ++ScenarioIndex >= UE_ARRAY_COUNT(Scenarios);
			}
		}

	private:
		// 창 순서(PIE 번호)대로 내 컨트롤러를 모으고, 경기 모드가 있는 월드(서버)를 찾는다.
		void FindPlayers()
		{
			Players.Reset();
			ServerMode = nullptr;
			ServerState = nullptr;
			for (const FWorldContext& Context : GEngine->GetWorldContexts())
			{
				UWorld* World = Context.WorldType == EWorldType::PIE ? Context.World() : nullptr;
				if (!World)
				{
					continue;
				}
				if (AValorMatchGameMode* Mode = World->GetAuthGameMode<AValorMatchGameMode>())
				{
					ServerMode = Mode;
					ServerState = World->GetGameState<AValorGameState>();
				}
				if (AValorPlayerController* Player = Cast<AValorPlayerController>(GEngine->GetFirstLocalPlayerController(World)))
				{
					Players.Add(Player);
				}
			}
		}

		static const AValorHUD* GetHUD(const AValorPlayerController* Player)
		{
			return Cast<AValorHUD>(Player->GetHUD());
		}

		static TSharedPtr<SViewport> GetViewport(const AValorPlayerController* Player)
		{
			const ULocalPlayer* LocalPlayer = Player->GetLocalPlayer();
			return LocalPlayer && LocalPlayer->ViewportClient ? LocalPlayer->ViewportClient->GetGameViewportWidget() : nullptr;
		}

		void ClickButton(const AValorPlayerController* Player, const TCHAR* Name)
		{
			// 창이 겹쳐 있으면 위의 창이 클릭을 받으므로 앞으로 가져온다.
			if (const TSharedPtr<SViewport> Viewport = GetViewport(Player))
			{
				if (const TSharedPtr<SWindow> Window = FSlateApplication::Get().FindWidgetWindow(Viewport.ToSharedRef()))
				{
					Window->BringToFront(true);
				}
			}
			Expect(ValorWidgetTool::ClickWidget(GetHUD(Player)->GetMainMenuWidget(), Name), TEXT("버튼이 화면에 있음"));
		}

		void Shot(const AValorPlayerController* Player, const FString& Name)
		{
			const TSharedPtr<SViewport> Viewport = GetViewport(Player);
			TArray<FColor> Pixels;
			FIntVector Size = FIntVector::ZeroValue;
			if (Viewport && FSlateApplication::Get().TakeScreenshot(Viewport.ToSharedRef(), Pixels, Size))
			{
				for (FColor& Pixel : Pixels)
				{
					Pixel.A = 255;
				}
				FImageUtils::SaveImageByExtension(*(OutputDirectory / (Name + TEXT(".png"))), FImageView(Pixels.GetData(), Size.X, Size.Y));
			}
		}

		void Expect(bool bCondition, const TCHAR* What)
		{
			if (!bCondition)
			{
				Test->AddError(FString::Printf(TEXT("PIESTART 실패(%s): %s"), Scenarios[ScenarioIndex].Name, What));
			}
		}

		void Wait(double Seconds)
		{
			WaitUntil = FPlatformTime::Seconds() + Seconds;
		}

		void Next(double Seconds)
		{
			++Step;
			StepStart = -1.0;
			Wait(Seconds);
		}

		FAutomationTestBase* Test = nullptr;
		FString OutputDirectory;
		int32 ScenarioIndex = 0;
		int32 Step = 0;
		double StepStart = -1.0;
		double WaitUntil = 0.0;
		bool bSavedThrottle = true;
		TArray<AValorPlayerController*> Players;
		TArray<FVector> StartLocations;
		AValorMatchGameMode* ServerMode = nullptr;
		const AValorGameState* ServerState = nullptr;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorPieStartScreenTool, "Valor.Tools.PieStart", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FValorPieStartScreenTool::RunTest(const FString& Parameters)
{
	if (!FApp::CanEverRender())
	{
		AddWarning(TEXT("PIESTART 화면 없이(-NullRHI) 켜져 건너뜁니다. 창이 뜨는 에디터로 실행하세요(파일 맨 위 실행 줄)."));
		return true;
	}
	ADD_LATENT_AUTOMATION_COMMAND(ValorPieStartScreenTool::FCommand(this));
	return true;
}

#endif
