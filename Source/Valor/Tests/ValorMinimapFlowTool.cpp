#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerInput.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Player/ValorPlayerController.h"
#include "Player/ValorPlayerState.h"
#include "Settings/ValorUserSettings.h"
#include "UI/ValorHUD.h"
#include "UnrealClient.h"
#include "ValorCharacter.h"
#include "ValorGameState.h"

#if WITH_DEV_AUTOMATION_TESTS

// =====================================================================================================
// 개발 도구: 미니맵 확인(헤이븐, 혼자 + 봇 둘). 공격 스폰 방에 나·아군·적을 세우고 설정마다 화면을 찍는다.
//  1) ROTATE(기본): 나는 가운데, 보는 방향이 위, 앞에 선 적이 보임. 2) FIXED·BASED ON SIDE. 3) FIXED + 가운데. 4) 크기·확대 최대, 원뿔·구역 이름 끔.
//  5) 적이 시야에서 사라지면 2초 뒤 미니맵에서 지워짐. 6) 지도 키를 누르면 큰 지도, 떼면 작은 미니맵. 7) 설정 창 MINIMAP 열. 설정은 바꾸기 전 값으로 되돌린다(저장하지 않는다).
// 저장 위치: Saved/MinimapFlow. 로그는 MMAP으로 시작한다.
// 실행:
//   UnrealEditor.exe Valor.uproject "/Game/ValorantContent/Maps/AuxiliaryZones/Haven_Map?game=Match?SelectTime=1?BuyTime=90"
//     -game -windowed -ResX=1280 -ResY=720 -dx11 -ExecCmds="Automation RunTests Valor.Tools.MinimapFlow; Quit"
// =====================================================================================================

namespace ValorMinimapTool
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

	class FValorMinimapFlowCommand : public IAutomationLatentCommand
	{
	public:
		explicit FValorMinimapFlowCommand(FAutomationTestBase* InTest)
			: Test(InTest)
		{
			OutputDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("MinimapFlow"));
			IFileManager::Get().MakeDirectory(*OutputDirectory, true);
			SavedSettings = UValorUserSettings::Get().GetMinimap();
		}

		virtual ~FValorMinimapFlowCommand() override
		{
			UValorUserSettings::Get().EditMinimap() = SavedSettings;
		}

		virtual bool Update() override
		{
			const double Now = FPlatformTime::Seconds();
			StartTime = StartTime < 0.0 ? Now : StartTime;
			if (Now - StartTime > 120.0)
			{
				Test->AddError(FString::Printf(TEXT("MMAP 120초 안에 끝나지 않았습니다(단계 %d)."), Step));
				return true;
			}
			if (Now < WaitUntil)
			{
				return false;
			}

			UWorld* World = FindGameWorld();
			const AValorGameState* GameState = World ? World->GetGameState<AValorGameState>() : nullptr;
			AValorPlayerController* Controller = World ? Cast<AValorPlayerController>(GEngine->GetFirstLocalPlayerController(World)) : nullptr;
			const AValorPlayerState* MyState = Controller ? Controller->GetPlayerState<AValorPlayerState>() : nullptr;
			AValorCharacter* Me = Controller ? Cast<AValorCharacter>(Controller->GetPawn()) : nullptr;
			const AValorHUD* HUD = Controller ? Cast<AValorHUD>(Controller->GetHUD()) : nullptr;
			if (!GameState || !MyState || !Me || !HUD)
			{
				return false;
			}
			FValorMinimapSettings& Settings = UValorUserSettings::Get().EditMinimap();

			switch (Step++)
			{
			case 0:
				if (GameState->GetRoundPhase() != EValorRoundPhase::BuyPhase)
				{
					--Step;
					return false;
				}
				Settings = FValorMinimapSettings();
				Controller->ValorAddBot(MyState->GetTeam() == EValorTeam::TeamA ? TEXT("A") : TEXT("B"));
				Controller->ValorAddBot(MyState->GetTeam() == EValorTeam::TeamA ? TEXT("B") : TEXT("A"));
				Wait(1.0);
				return false;

			case 1:
			{
				for (TActorIterator<AValorCharacter> It(World); It; ++It)
				{
					if (*It == Me)
					{
						continue;
					}
					const AValorPlayerState* State = It->GetPlayerState<AValorPlayerState>();
					(State && State->GetTeam() == MyState->GetTeam() ? Ally : Enemy) = *It;
				}
				if (!Ally.IsValid() || !Enemy.IsValid())
				{
					Test->AddError(TEXT("MMAP 실패: 아군·적 봇이 없음"));
					return true;
				}
				// 공격 스폰 방(헤이븐 오른쪽 큰 방): 나는 스폰 자리에서 방 가운데(-Y)를 본다. 적은 7m 앞, 아군은 왼쪽 뒤.
				const double Z = Me->GetActorLocation().Z;
				Me->SetActorLocation(FVector(1550.0, -2140.0, Z), false, nullptr, ETeleportType::TeleportPhysics);
				Controller->SetControlRotation(FRotator(0.0, -90.0, 0.0));
				Ally->SetActorLocation(FVector(1250.0, -2250.0, Z), false, nullptr, ETeleportType::TeleportPhysics);
				Ally->SetActorRotation(FRotator(0.0, -60.0, 0.0));
				Enemy->SetActorLocation(FVector(1550.0, -2850.0, Z), false, nullptr, ETeleportType::TeleportPhysics);
				Wait(0.8);
				return false;
			}

			case 2:
			{
				const FValorMinimapView* View = HUD->GetMinimapView();
				Expect(View != nullptr, TEXT("헤이븐에서 미니맵이 그려짐"));
				if (!View)
				{
					return true;
				}
				const FVector2D MeScreen = HUD->GetMinimapView()->GetScreenCenter();
				Test->AddInfo(FString::Printf(TEXT("MMAP rotate: rect=(%.0f,%.0f) size %.0f rot %.1f center=(%.3f,%.3f) span %.3f enemyShown=%d"), View->ScreenMin.X, View->ScreenMin.Y,
					View->ScreenSize, View->RotationDegrees, View->CenterMap.X, View->CenterMap.Y, View->MapSpan, HUD->IsEnemyOnMinimap(Enemy.Get())));
				Expect(FMath::IsNearlyEqual(View->RotationDegrees, 90.0, 1.0), TEXT("ROTATE: -Y를 보면 지도가 90도 돈다"));
				Expect(HUD->IsEnemyOnMinimap(Enemy.Get()), TEXT("앞에 보이는 적이 미니맵에 나옴"));
				Expect(MeScreen.X > 0.0 && HUD->GetMinimapBottom() > View->ScreenMin.Y, TEXT("왼쪽 패널 기준 아래 끝"));
				Shot(TEXT("1_Rotate"));
				Settings.bRotate = false;
				Wait(0.4);
				return false;
			}

			case 3:
			{
				const FValorMinimapView* View = HUD->GetMinimapView();
				Test->AddInfo(FString::Printf(TEXT("MMAP fixed: rot %.1f center=(%.3f,%.3f) span %.3f"), View ? View->RotationDegrees : -1.0, View ? View->CenterMap.X : 0.0,
					View ? View->CenterMap.Y : 0.0, View ? View->MapSpan : 0.0));
				const bool bAttacker = MyState->GetTeam() == GameState->GetAttackingTeam();
				Expect(View && FMath::IsNearlyEqual(View->RotationDegrees, bAttacker ? 90.0 : 270.0, 0.1), TEXT("FIXED·BASED ON SIDE: 우리 스폰이 아래"));
				Expect(View && View->CenterMap.Equals(FVector2D(0.5, 0.5)), TEXT("FIXED: 지도 전체"));
				Shot(TEXT("2_Fixed"));
				Settings.bKeepPlayerCentered = true;
				Wait(0.4);
				return false;
			}

			case 4:
			{
				const FValorMinimapView* View = HUD->GetMinimapView();
				Expect(View && View->WorldToScreen(*ValorMinimap::FindMap(TEXT("Haven_Map")), FVector2D(Me->GetActorLocation())).Equals(View->GetScreenCenter(), 0.5),
					TEXT("KEEP PLAYER CENTERED: 내가 가운데"));
				Shot(TEXT("3_FixedCentered"));
				Settings = FValorMinimapSettings();
				Settings.Size = ValorMinimapRules::MaxSize;
				Settings.Zoom = ValorMinimapRules::MaxZoom;
				Settings.bVisionCones = false;
				Settings.bShowRegionNames = false;
				Wait(0.4);
				return false;
			}

			case 5:
			{
				const FValorMinimapView* View = HUD->GetMinimapView();
				Expect(View && FMath::IsNearlyEqual(View->ScreenSize, ValorMinimap::BaseScreenSize * ValorMinimapRules::MaxSize * 720.0 / 1080.0, 1.0), TEXT("크기 1.2"));
				Shot(TEXT("4_BigNoCones"));
				Settings = FValorMinimapSettings();
				// 적을 뒤쪽(시야 밖)으로 옮긴다.
				Enemy->SetActorLocation(FVector(1550.0, -1600.0, Me->GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);
				Wait(0.5);
				return false;
			}

			case 6:
				Expect(HUD->IsEnemyOnMinimap(Enemy.Get()), TEXT("시야에서 사라진 적은 잠깐 마지막 자리에 남음"));
				Shot(TEXT("5_LastKnown"));
				Wait(2.2);
				return false;

			case 7:
				Expect(!HUD->IsEnemyOnMinimap(Enemy.Get()), TEXT("2초 뒤 지워짐"));
				Shot(TEXT("6_Gone"));
				// 큰 지도: 지도 키(기본 Caps Lock)를 누르고 있는 동안.
				Controller->InputKey(FInputKeyParams(UValorUserSettings::Get().GetKey(EValorKeyAction::Map), IE_Pressed, 1.0, false));
				Wait(0.4);
				return false;

			case 8:
			{
				const FValorMinimapView* View = HUD->GetMinimapView();
				Expect(HUD->IsBigMapOpen() && View, TEXT("지도 키를 누르면 큰 지도"));
				if (View)
				{
					Test->AddInfo(FString::Printf(TEXT("MMAP big: rect=(%.0f,%.0f) size %.0f rot %.1f span %.3f"), View->ScreenMin.X, View->ScreenMin.Y, View->ScreenSize,
						View->RotationDegrees, View->MapSpan));
					Expect(View->ScreenSize > 500.0 && FMath::IsNearlyEqual(View->GetScreenCenter().X, 640.0, 1.0), TEXT("큰 지도는 화면 가운데에 크게"));
					Expect(View->CenterMap.Equals(FVector2D(0.5, 0.5)) && FMath::IsNearlyEqual(View->MapSpan, ValorMinimap::FullMapSpan), TEXT("큰 지도는 맵 전체"));
				}
				Shot(TEXT("7_BigMap"));
				Controller->InputKey(FInputKeyParams(UValorUserSettings::Get().GetKey(EValorKeyAction::Map), IE_Released, 0.0, false));
				Wait(0.3);
				return false;
			}

			case 9:
				Expect(!HUD->IsBigMapOpen() && HUD->GetMinimapView() && HUD->GetMinimapView()->ScreenSize < 400.0, TEXT("키를 떼면 작은 미니맵으로"));
				// 설정 창 CONTROLS 탭의 MINIMAP 열.
				Controller->SettingsTab = 0;
				Controller->SetSettingsOpen(true);
				Wait(0.4);
				return false;

			case 10:
				Expect(Controller->IsSettingsOpen() && HUD->GetMinimapView() != nullptr, TEXT("설정 창을 열어도 미니맵이 보여 바꾼 값이 바로 보임"));
				Shot(TEXT("8_Settings"));
				Controller->SetSettingsOpen(false);
				return true;

			default:
				return true;
			}
		}

	private:
		void Expect(bool bCondition, const TCHAR* What)
		{
			if (!bCondition)
			{
				Test->AddError(FString::Printf(TEXT("MMAP 실패: %s"), What));
			}
		}

		void Wait(double Seconds)
		{
			WaitUntil = FPlatformTime::Seconds() + Seconds;
		}

		void Shot(const TCHAR* Name)
		{
			FScreenshotRequest::RequestScreenshot(OutputDirectory / (FString(Name) + TEXT(".png")), true, false);
		}

		FAutomationTestBase* Test = nullptr;
		FString OutputDirectory;
		FValorMinimapSettings SavedSettings;
		int32 Step = 0;
		double StartTime = -1.0;
		double WaitUntil = 0.0;
		TWeakObjectPtr<AValorCharacter> Ally;
		TWeakObjectPtr<AValorCharacter> Enemy;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorMinimapFlowTool, "Valor.Tools.MinimapFlow", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorMinimapFlowTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorMinimapTool::FValorMinimapFlowCommand(this));
	return true;
}

#endif
