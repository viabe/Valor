#include "AbilitySystem/Attributes/ValorCombatAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Player/ValorPlayerController.h"
#include "Player/ValorPlayerState.h"
#include "UI/ValorHUD.h"
#include "Tests/ValorWidgetToolCommon.h"
#include "UnrealClient.h"
#include "ValorCharacter.h"
#include "ValorGameState.h"
#include "AbilitySystem/Abilities/ValorAgentKits.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/ValorAbilityCastComponent.h"
#include "Engine/SkeletalMesh.h"

#if WITH_DEV_AUTOMATION_TESTS

// =====================================================================================================
// 개발 도구: 요원 선택 확인(혼자 + 봇, 단독 실행 = 서버 권한)
// 접속 대기 중 봇 둘(아군 A, 적 B)을 넣고, 요원 선택 단계에서 실제 마우스로 카드를 골라 LOCK IN 한다.
//   아군 봇이 먼저 확정한 요원은 고를 수 없음, 모두 확정하면 바로 1라운드, 고른 요원의 외형과 스킬이 생김.
//   스킬 하나하나는 Valor.Tools.AgentKits가 확인한다.
// 저장 위치: Saved/AgentSelect. 로그는 SELECT로 시작한다.
// 실행:
//   UnrealEditor.exe Valor.uproject "/Game/Maps/ThridPersonExampleMap?game=Match?PreMatchTime=12?SelectTime=30?BuyTime=40?RoundTime=3?RoundEndTime=2"
//     -game -windowed -ResX=1280 -ResY=720 -ExecCmds="Automation RunTests Valor.Tools.AgentSelect; Quit"
// =====================================================================================================

namespace ValorAgentSelectTool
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

	// 이 클릭 이름(카드·LOCK IN)을 누를 수 있는 자리 위로 마우스를 옮긴다. 위젯 창이면 그 버튼, 캔버스 창이면 클릭 영역. 찾지 못하면 false.
	// 위젯 버튼이면 OutAbsolute에 Slate 좌표를 준다(그때는 Slate로 눌러야 한다. ClickAt 참고).
	bool MoveMouseToHitBox(APlayerController* Controller, const TCHAR* BoxName, TOptional<FVector2D>& OutAbsolute)
	{
		OutAbsolute.Reset();
		const AValorHUD* HUD = Cast<AValorHUD>(Controller->GetHUD());
		FViewport* Viewport = Controller->GetLocalPlayer() && Controller->GetLocalPlayer()->ViewportClient ? Controller->GetLocalPlayer()->ViewportClient->Viewport : nullptr;
		FVector2D Pixel;
		FVector2D Absolute(-1.0, -1.0);
		if (!HUD || !Viewport || !HUD->FindClickableAction(BoxName, Pixel, &Absolute))
		{
			return false;
		}
		Viewport->SetMouse(FMath::RoundToInt(Pixel.X), FMath::RoundToInt(Pixel.Y));
		if (Absolute.X >= 0.0)
		{
			OutAbsolute = Absolute;
		}
		return true;
	}

	int32 RosterIndexOf(const AValorGameState& GameState, const TCHAR* AgentName)
	{
		const TArray<TSubclassOf<UValorAgentDefinition>>& Roster = GameState.GetAgentRoster();
		for (int32 Index = 0; Index < Roster.Num(); ++Index)
		{
			if (Roster[Index] && Roster[Index]->GetDefaultObject<UValorAgentDefinition>()->DisplayName.ToString() == AgentName)
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}

	class FValorAgentSelectCommand : public IAutomationLatentCommand
	{
	public:
		explicit FValorAgentSelectCommand(FAutomationTestBase* InTest)
			: Test(InTest)
		{
			OutputDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("AgentSelect"));
			IFileManager::Get().MakeDirectory(*OutputDirectory, true);
		}

		virtual bool Update() override
		{
			const double Now = FPlatformTime::Seconds();
			if (StartTime < 0.0)
			{
				StartTime = Now;
			}
			if (Now - StartTime > 110.0)
			{
				Test->AddError(FString::Printf(TEXT("SELECT 110초 안에 끝나지 않았습니다(단계 %d)."), Step));
				return true;
			}
			if (Now < WaitUntil)
			{
				return false;
			}

			UWorld* World = FindGameWorld();
			AValorGameState* GameState = World ? World->GetGameState<AValorGameState>() : nullptr;
			AValorPlayerController* Controller = World ? Cast<AValorPlayerController>(GEngine->GetFirstLocalPlayerController(World)) : nullptr;
			AValorPlayerState* PlayerState = Controller ? Controller->GetPlayerState<AValorPlayerState>() : nullptr;
			AValorCharacter* Character = Controller ? Cast<AValorCharacter>(Controller->GetPawn()) : nullptr;
			if (!GameState || !PlayerState || !Character)
			{
				return false;
			}

			// 누른 키는 다음 업데이트에 뗀다.
			if (PendingRelease.IsValid())
			{
				Controller->InputKey(FInputKeyParams(PendingRelease, IE_Released, 0.0, false));
				PendingRelease = FKey();
			}
			auto Tap = [this, Controller](FKey Key) { Controller->InputKey(FInputKeyParams(Key, IE_Pressed, 1.0, false)); PendingRelease = Key; };

			AValorCharacter* Enemy = nullptr;
			const AValorPlayerState* TeammateBot = nullptr;
			for (TActorIterator<AValorCharacter> It(World); It; ++It)
			{
				if (*It != Character && It->IsAlive() && ValorTeams::GetTeamOf(*It) == EValorTeam::TeamB)
				{
					Enemy = *It;
				}
			}
			for (const APlayerState* Other : GameState->PlayerArray)
			{
				const AValorPlayerState* OtherState = Cast<AValorPlayerState>(Other);
				if (OtherState && OtherState != PlayerState && OtherState->GetTeam() == PlayerState->GetTeam())
				{
					TeammateBot = OtherState;
				}
			}

			switch (Step)
			{
			case 0:
				if (GameState->GetRoundPhase() != EValorRoundPhase::WaitingToStart)
				{
					return false;
				}
				Controller->ValorAddBot(TEXT("A"));
				Controller->ValorAddBot(TEXT("B"));
				Step = 1;
				return false;

			case 1:
				if (GameState->GetRoundPhase() != EValorRoundPhase::AgentSelect)
				{
					return false;
				}
				// 선택 창은 컨트롤러 틱에서 열리므로 한 프레임 뒤에 본다.
				Step = 100;
				Wait(0.3);
				return false;

			case 100:
			{
				const FString BotAgent = TeammateBot && TeammateBot->GetAgent() ? TeammateBot->GetAgent()->DisplayName.ToString() : TEXT("none");
				Test->AddInfo(FString::Printf(TEXT("SELECT phase: open=%d cursor=%d roster=%d teammateBot=%s locked=%d moveLocked=%d fire=%d"), Controller->IsAgentSelectOpen() ? 1 : 0,
					Controller->bShowMouseCursor ? 1 : 0, GameState->GetAgentRoster().Num(), *BotAgent, TeammateBot && TeammateBot->IsAgentLocked() ? 1 : 0,
					GameState->IsMovementLocked() ? 1 : 0, GameState->IsWeaponFireAllowed() ? 1 : 0));
				Expect(Controller->IsAgentSelectOpen() && Controller->bShowMouseCursor, TEXT("요원 선택 창이 열리고 커서가 보임"));
				Expect(GameState->GetAgentRoster().Num() == 4, TEXT("요원 4명"));
				Expect(TeammateBot && TeammateBot->IsAgentLocked(), TEXT("아군 봇은 바로 확정"));
				Expect(GameState->IsMovementLocked() && !GameState->IsWeaponFireAllowed(), TEXT("선택 중에는 이동·사격 불가"));
				TeammateAgentIndex = TeammateBot && TeammateBot->GetAgentClass() ? GameState->GetAgentRoster().IndexOfByKey(TeammateBot->GetAgentClass()) : INDEX_NONE;
				Step = 2;
				Wait(0.5);
				return false;
			}

			case 2:
			{
				Capture(TEXT("AgentSelect"));
				// 아군이 확정한 요원 카드는 클릭 영역이 없다(고를 수 없음).
				const FString TakenBox = FString::Printf(TEXT("SelectAgent_%d"), TeammateAgentIndex);
				FVector2D UnusedPixel;
				Expect(TeammateAgentIndex != INDEX_NONE && !Cast<AValorHUD>(Controller->GetHUD())->FindClickableAction(TakenBox, UnusedPixel), TEXT("아군이 확정한 요원은 고를 수 없음"));
				const int32 PhoenixIndex = RosterIndexOf(*GameState, TEXT("Phoenix"));
				const FString PhoenixBox = FString::Printf(TEXT("SelectAgent_%d"), PhoenixIndex);
				Expect(MoveMouseToHitBox(Controller, *PhoenixBox, PendingClick), TEXT("Phoenix 카드 클릭 영역"));
				Step = 3;
				Wait(0.3);
				return false;
			}

			case 3:
				ClickPending(Controller);
				Step = 4;
				Wait(0.4);
				return false;

			case 4:
				Test->AddInfo(FString::Printf(TEXT("SELECT picked: %s locked=%d"), PlayerState->GetAgent() ? *PlayerState->GetAgent()->DisplayName.ToString() : TEXT("none"), PlayerState->IsAgentLocked() ? 1 : 0));
				Expect(PlayerState->GetAgent() && PlayerState->GetAgent()->DisplayName.ToString() == TEXT("Phoenix") && !PlayerState->IsAgentLocked(), TEXT("클릭으로 Phoenix 선택(아직 확정 전)"));
				Expect(MoveMouseToHitBox(Controller, TEXT("LockIn"), PendingClick), TEXT("LOCK IN 버튼"));
				Step = 5;
				Wait(0.3);
				return false;

			case 5:
				ClickPending(Controller);
				Step = 6;
				Wait(0.4);
				return false;

			case 6:
				// 마우스 위치가 HUD 클릭 판정에 반영되기 전에 눌렸을 수 있으니 확정될 때까지 세 번까지 다시 누른다.
				if (!PlayerState->IsAgentLocked() && LockAttempts < 3)
				{
					++LockAttempts;
					MoveMouseToHitBox(Controller, TEXT("LockIn"), PendingClick);
					Step = 5;
					Wait(0.5);
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("SELECT lock: locked=%d retries=%d"), PlayerState->IsAgentLocked() ? 1 : 0, LockAttempts));
				Expect(PlayerState->IsAgentLocked(), TEXT("LOCK IN으로 확정"));
				Step = 7;
				return false;

			case 7:
				if (GameState->GetRoundPhase() != EValorRoundPhase::BuyPhase || GameState->GetRoundNumber() != 1)
				{
					return false;
				}
				Step = 101;
				Wait(0.3);
				return false;

			case 101:
			{
				Test->AddInfo(FString::Printf(TEXT("SELECT round1: agent=%s selectOpen=%d cursor=%d"), PlayerState->GetAgent() ? *PlayerState->GetAgent()->DisplayName.ToString() : TEXT("none"),
					Controller->IsAgentSelectOpen() ? 1 : 0, Controller->bShowMouseCursor ? 1 : 0));
				Expect(PlayerState->GetAgent() && PlayerState->GetAgent()->DisplayName.ToString() == TEXT("Phoenix"), TEXT("1라운드: 확정한 요원"));
				Expect(!Controller->IsAgentSelectOpen() && !Controller->bShowMouseCursor, TEXT("선택 창이 닫힘"));

				const USkeletalMesh* Body = Character->GetMesh()->GetSkeletalMeshAsset();
				const UValorAgentAbility* Curve = Character->GetAbilityCastComponent()->GetAbilityForSlot(EValorAbilitySlot::Signature);
				Test->AddInfo(FString::Printf(TEXT("SELECT body=%s signature=%s E=%d"), *GetNameSafe(Body), *GetNameSafe(Curve), PlayerState->GetAbilityCharges(EValorAbilitySlot::Signature)));
				Expect(Body && Body->GetName() == TEXT("Phoenix3P"), TEXT("고른 요원의 외형"));
				Expect(Curve && Curve->IsA<UValorAbility_SunCurve>() && PlayerState->GetAbilityCharges(EValorAbilitySlot::Signature) == 1, TEXT("고른 요원의 스킬, 시그니처 무료 1"));
				Expect(!Enemy || (Enemy->GetMesh()->GetSkeletalMeshAsset() && Enemy->GetAgentClass()), TEXT("적 봇도 자기 요원의 외형"));
				Capture(TEXT("RoundStart"));
				Step = 8;
				Wait(0.5);
				return false;
			}

			default:
				Test->AddInfo(FString::Printf(TEXT("SELECT 캡처 저장 위치: %s"), *OutputDirectory));
				return true;
			}
		}

	private:
		void Expect(bool bCondition, const TCHAR* What)
		{
			if (!bCondition)
			{
				Test->AddError(FString::Printf(TEXT("SELECT 실패: %s"), What));
			}
		}

		void Wait(double Seconds)
		{
			WaitUntil = FPlatformTime::Seconds() + Seconds;
		}

		void Capture(const FString& ShotName)
		{
			FScreenshotRequest::RequestScreenshot(OutputDirectory / (ShotName + TEXT(".png")), true, false);
		}

		FAutomationTestBase* Test = nullptr;
		FString OutputDirectory;
		int32 Step = 0;
		double StartTime = -1.0;
		double WaitUntil = 0.0;
		int32 TeammateAgentIndex = INDEX_NONE;
		int32 LockAttempts = 0;
		// 위젯 버튼 자리(Slate 좌표). 없으면 캔버스 창이라 마우스 키를 컨트롤러에 보낸다.
		TOptional<FVector2D> PendingClick;

		void ClickPending(APlayerController* Controller)
		{
			if (PendingClick.IsSet())
			{
				ValorWidgetTool::ClickAbsolute(PendingClick.GetValue());
			}
			else
			{
				// 캔버스 창: Tap과 같다(다음 Update가 뗀다).
				Controller->InputKey(FInputKeyParams(EKeys::LeftMouseButton, IE_Pressed, 1.0, false));
				PendingRelease = EKeys::LeftMouseButton;
			}
		}
		FKey PendingRelease;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorAgentSelectTool, "Valor.Tools.AgentSelect", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorAgentSelectTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorAgentSelectTool::FValorAgentSelectCommand(this));
	return true;
}

#endif
