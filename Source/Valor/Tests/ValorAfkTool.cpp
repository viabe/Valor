#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "GameFramework/PlayerInput.h"
#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "Player/ValorPlayerController.h"
#include "Player/ValorPlayerState.h"
#include "Session/ValorSessionSubsystem.h"
#include "Tests/ValorNetToolCommon.h"
#include "ValorCharacter.h"
#include "ValorGameState.h"
#include "ValorMatchGameMode.h"
#include "ValorMatchTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

// =====================================================================================================
// 개발 도구: 잠수 감지(8-2). 데디 서버(?AfkSeconds=20) + 클라 A·B.
//  - A는 아무것도 누르지 않는다 → 구매 단계부터 10초 뒤 경고, 20초 뒤 서버가 내보낸다. A 메뉴에 "INACTIVITY" 이유.
//    서버는 A의 자리(보관 기록)와 캐릭터(8-1)를 남긴다.
//  - B는 0.5초마다 키를 누른다(실제 입력 경로) → 경고도 내보냄도 없다.
// 로그는 AFK로 시작한다.
// 실행(Docs/NetTools.md):
//   Scripts/RunDediTool.sh Afk "/Game/Maps/ThridPersonExampleMap?Lobby=1?MinPlayers=2?LobbyCountdown=2?SelectTime=2?BuyTime=2?RoundTime=120?RoundEndTime=2?AfkSeconds=20"
// =====================================================================================================
namespace ValorAfkTool
{
	using namespace ValorNetTool;

	class FValorAfkCommand : public IAutomationLatentCommand
	{
	public:
		FValorAfkCommand(FAutomationTestBase* InTest, ERole InRole)
			: Test(InTest)
			, Role(InRole)
		{
		}

		virtual bool Update() override
		{
			const double Now = FPlatformTime::Seconds();
			if (StartTime < 0.0)
			{
				StartTime = Now;
			}
			if (Now - StartTime > 150.0)
			{
				Test->AddError(FString::Printf(TEXT("AFK %s 150초 안에 끝나지 않았습니다(단계 %d)."), RoleName(Role), Step));
				return true;
			}
			UWorld* World = FindGameWorld();
			if (!World)
			{
				return false;
			}
			switch (Role)
			{
			case ERole::Server: return UpdateServer(*World);
			case ERole::ClientA: return UpdateClientA(Now, *World);
			default: return UpdateClientB(Now, *World);
			}
		}

	private:
		bool UpdateServer(UWorld& World)
		{
			AValorMatchGameMode* GameMode = World.GetAuthGameMode<AValorMatchGameMode>();
			const AValorGameState* GameState = World.GetGameState<AValorGameState>();
			if (!GameMode || !GameState)
			{
				return false;
			}
			const AValorPlayerState* StateA = FindPlayerState<AValorPlayerState>(World, NameA());
			const AValorPlayerState* StateB = FindPlayerState<AValorPlayerState>(World, NameB());
			switch (Step)
			{
			case 0:
				if (StateA && StateB && GameState->GetRoundPhase() == EValorRoundPhase::Combat)
				{
					Step = 1;
				}
				return false;

			case 1:
				// A가 내보내졌다.
				if (StateA)
				{
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("AFK Server: A kicked, kept=%d body=%d B present=%d phase=%d"), GameMode->FindDisconnectedPlayer(NameA()) ? 1 : 0,
					GameMode->FindAbandonedPawn(NameA()) ? 1 : 0, StateB ? 1 : 0, static_cast<int32>(GameState->GetRoundPhase())));
				Expect(GameMode->FindDisconnectedPlayer(NameA()) != nullptr, TEXT("내보낸 A의 자리를 남김(다시 들어올 수 있음)"));
				Expect(GameMode->FindAbandonedPawn(NameA()) != nullptr, TEXT("내보낸 A의 캐릭터가 남음"));
				Expect(StateB != nullptr, TEXT("입력이 있는 B는 남아 있음"));
				Step = 2;
				return false;

			case 2:
				return CountHumans(World) == 0;

			default:
				return true;
			}
		}

		bool UpdateClientA(double Now, UWorld& World)
		{
			AValorPlayerController* Controller = Cast<AValorPlayerController>(GEngine->GetFirstLocalPlayerController(&World));
			UValorSessionSubsystem* Session = UValorSessionSubsystem::Get(&World);
			if (!Controller || !Session)
			{
				return false;
			}
			switch (Step)
			{
			case 0:
				if (Join.Update(World, Role))
				{
					Step = 1;
				}
				return false;

			case 1:
				// 경고가 온다(남은 초가 보인다).
				if (Controller->IsInMainMenu())
				{
					Expect(false, TEXT("경고 없이 메뉴로 나감"));
					return true;
				}
				if (Controller->GetAfkKickServerTime() < 0.0f)
				{
					return false;
				}
				if (const AGameStateBase* BaseState = World.GetGameState())
				{
					Test->AddInfo(FString::Printf(TEXT("AFK ClientA: warning, kicked in %.1f s"), Controller->GetAfkKickServerTime() - BaseState->GetServerWorldTimeSeconds()));
				}
				Step = 2;
				return false;

			case 2:
				// 내보내져 메뉴로, 이유는 잠수.
				if (!Controller->IsInMainMenu())
				{
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("AFK ClientA: back in menu, reason=%s"), *Session->GetLastError()));
				Expect(Session->GetLastError().Contains(TEXT("INACTIVITY")), TEXT("메뉴에 잠수 이유"));
				return true;

			default:
				return true;
			}
		}

		bool UpdateClientB(double Now, UWorld& World)
		{
			AValorPlayerController* Controller = Cast<AValorPlayerController>(GEngine->GetFirstLocalPlayerController(&World));
			UValorSessionSubsystem* Session = UValorSessionSubsystem::Get(&World);
			if (!Controller || !Session)
			{
				return false;
			}
			if (Step == 0)
			{
				if (Join.Update(World, Role))
				{
					Step = 1;
				}
				return false;
			}
			if (Step == 2)
			{
				return Controller->IsInMainMenu();
			}

			// 0.5초마다 키를 누른다(묶이지 않은 F7, 실제 InputKey 경로).
			if (Now - LastPressTime >= 0.5)
			{
				LastPressTime = Now;
				Controller->InputKey(FInputKeyParams(EKeys::F7, IE_Pressed, 1.0, false));
				Controller->InputKey(FInputKeyParams(EKeys::F7, IE_Released, 0.0, false));
			}
			if (Controller->GetAfkKickServerTime() >= 0.0f)
			{
				bWarned = true;
			}
			const AValorGameState* GameState = World.GetGameState<AValorGameState>();
			const bool bAPresent = FindPlayerState<AValorPlayerState>(World, NameA()) != nullptr;
			if (bAPresent && GameState && GameState->GetRoundPhase() == EValorRoundPhase::Combat)
			{
				bSawACombat = true;
			}
			if (bSawACombat && !bAPresent)
			{
				Test->AddInfo(FString::Printf(TEXT("AFK ClientB: A gone, I was warned=%d"), bWarned ? 1 : 0));
				Expect(!bWarned, TEXT("입력이 있는 B는 경고를 받지 않음"));
				Session->ReturnToMainMenu();
				Step = 2;
			}
			return false;
		}

		void Expect(bool bCondition, const TCHAR* What)
		{
			if (!bCondition)
			{
				Test->AddError(FString::Printf(TEXT("AFK %s 실패: %s"), RoleName(Role), What));
			}
		}

		FAutomationTestBase* Test = nullptr;
		ERole Role = ERole::Server;
		FClientJoin Join;
		int32 Step = 0;
		double StartTime = -1.0;
		double LastPressTime = 0.0;
		bool bWarned = false;
		bool bSawACombat = false;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorAfkServerTool, "Valor.Tools.Afk.Server", EAutomationTestFlags::ServerContext | EAutomationTestFlags::ProductFilter)
bool FValorAfkServerTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorAfkTool::FValorAfkCommand(this, ValorNetTool::ERole::Server));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorAfkClientATool, "Valor.Tools.Afk.ClientA", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorAfkClientATool::RunTest(const FString& Parameters)
{
	// 내보내지면 엔진이 끊김을 오류로 남긴다(예상한 것).
	AddExpectedError(TEXT("BroadcastNetworkFailure"), EAutomationExpectedErrorFlags::Contains, 0);
	ADD_LATENT_AUTOMATION_COMMAND(ValorAfkTool::FValorAfkCommand(this, ValorNetTool::ERole::ClientA));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorAfkClientBTool, "Valor.Tools.Afk.ClientB", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorAfkClientBTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorAfkTool::FValorAfkCommand(this, ValorNetTool::ERole::ClientB));
	return true;
}

#endif
