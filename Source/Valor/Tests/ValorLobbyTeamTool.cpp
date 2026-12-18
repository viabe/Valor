#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Player/ValorPlayerController.h"
#include "Player/ValorPlayerState.h"
#include "Session/ValorSessionSubsystem.h"
#include "Tests/ValorNetToolCommon.h"
#include "ValorCharacter.h"
#include "ValorGameState.h"
#include "ValorMatchTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

// =====================================================================================================
// 개발 도구: 대기실 팀 바꾸기(7-7). 데디 서버 + 클라 A·B.
//  1) 대기실(둘이 모이면 12초 카운트다운): A가 팀 바꾸기 → B와 같은 팀, 새 팀 스폰에 다시 섬. 채팅 창 안내 "YOU JOINED".
//  2) A가 다시 바꿔 원래 팀으로.
//  3) 요원 선택이 시작되면 A가 바꾸기 → 거부("ONLY ... IN THE LOBBY"), 팀 그대로. A가 나가고 B도 나간다.
// 서버와 B는 A가 B 팀으로 왔다가 돌아가는 것을 각자 화면(복제)에서 본다.
// 로그는 LOBBYTEAM으로 시작한다.
// 실행(Docs/NetTools.md):
//   Scripts/RunDediTool.sh LobbyTeam "/Game/Maps/ThridPersonExampleMap?Lobby=1?MinPlayers=2?LobbyCountdown=12?SelectTime=30"
// =====================================================================================================
namespace ValorLobbyTeamTool
{
	using namespace ValorNetTool;

	class FValorLobbyTeamCommand : public IAutomationLatentCommand
	{
	public:
		FValorLobbyTeamCommand(FAutomationTestBase* InTest, ERole InRole)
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
				Test->AddError(FString::Printf(TEXT("LOBBYTEAM %s 150초 안에 끝나지 않았습니다(단계 %d)."), RoleName(Role), Step));
				return true;
			}
			if (Now < WaitUntil)
			{
				return false;
			}
			UWorld* World = FindGameWorld();
			if (!World)
			{
				return false;
			}
			return Role == ERole::ClientA ? UpdateClientA(Now, *World) : UpdateObserver(*World);
		}

	private:
		// 서버·B: A가 B 팀으로 왔다가(그때 A 캐릭터가 살아 있음) 다시 돌아가는 것을 본다. 끝나면 서버는 빈 서버, B는 A가 나간 뒤 나간다.
		bool UpdateObserver(UWorld& World)
		{
			if (Role == ERole::ClientB && Step == 0)
			{
				if (Join.Update(World, Role))
				{
					Step = 1;
				}
				return false;
			}
			if (Step == 100)
			{
				if (Role == ERole::Server)
				{
					return CountHumans(World) == 0;
				}
				const AValorPlayerController* Controller = Cast<AValorPlayerController>(GEngine->GetFirstLocalPlayerController(&World));
				return Controller && Controller->IsInMainMenu();
			}

			const AValorPlayerState* StateA = FindPlayerState<AValorPlayerState>(World, NameA());
			const AValorPlayerState* StateB = FindPlayerState<AValorPlayerState>(World, NameB());
			if (Role == ERole::Server && Step == 0)
			{
				if (StateA && StateB)
				{
					bSawBoth = true;
					Step = 1;
				}
				return false;
			}
			if (!bSawBoth && StateA && StateB)
			{
				bSawBoth = true;
			}

			const bool bSameTeam = StateA && StateB && StateA->GetTeam() != EValorTeam::None && StateA->GetTeam() == StateB->GetTeam();
			const AValorCharacter* CharacterA = FindCharacter(World, NameA());
			if (bSameTeam && !bSawSameTeam && CharacterA && CharacterA->IsAlive())
			{
				bSawSameTeam = true;
				Test->AddInfo(FString::Printf(TEXT("LOBBYTEAM %s: A joined B's team %d (A alive)"), RoleName(Role), static_cast<int32>(StateA->GetTeam())));
			}
			if (bSawSameTeam && !bSawBack && StateA && StateB && StateA->GetTeam() != EValorTeam::None && StateA->GetTeam() != StateB->GetTeam())
			{
				bSawBack = true;
				Test->AddInfo(FString::Printf(TEXT("LOBBYTEAM %s: A back on team %d"), RoleName(Role), static_cast<int32>(StateA->GetTeam())));
			}

			// A가 나가면(요원 선택에서 거부를 확인한 뒤) 끝.
			if (bSawBoth && !StateA)
			{
				Expect(bSawSameTeam, TEXT("A가 B 팀으로 옮겨 다시 섬"));
				Expect(bSawBack, TEXT("A가 원래 팀으로 돌아감"));
				if (Role == ERole::ClientB)
				{
					if (UValorSessionSubsystem* Session = UValorSessionSubsystem::Get(&World))
					{
						Session->ReturnToMainMenu();
					}
				}
				Step = 100;
			}
			return false;
		}

		bool UpdateClientA(double Now, UWorld& World)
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
			if (Step == 100)
			{
				return Controller->IsInMainMenu();
			}

			const AValorGameState* GameState = World.GetGameState<AValorGameState>();
			const AValorPlayerState* MyState = Controller->GetPlayerState<AValorPlayerState>();
			const AValorPlayerState* StateB = FindPlayerState<AValorPlayerState>(World, NameB());
			if (!GameState || !MyState)
			{
				return false;
			}
			const EValorRoundPhase Phase = GameState->GetRoundPhase();
			const AValorCharacter* MyCharacter = Cast<AValorCharacter>(Controller->GetPawn());

			switch (Step)
			{
			case 1:
				// B가 오면(카운트다운 시작) 바꾼다.
				if (!StateB || StateB->GetTeam() == EValorTeam::None || Phase != EValorRoundPhase::WaitingToStart)
				{
					return false;
				}
				OriginalTeam = MyState->GetTeam();
				Expect(OriginalTeam != StateB->GetTeam(), TEXT("처음에는 B와 다른 팀"));
				Test->AddInfo(FString::Printf(TEXT("LOBBYTEAM ClientA: switching from team %d"), static_cast<int32>(OriginalTeam)));
				OldPawn = Controller->GetPawn();
				Controller->SwitchTeam();
				Step = 2;
				return false;

			case 2:
				// 새 팀, 새 캐릭터(다시 스폰), 안내.
				if (MyState->GetTeam() == OriginalTeam || !MyCharacter || MyCharacter == OldPawn || CountNotices(*Controller, TEXT("YOU JOINED")) < 1)
				{
					return false;
				}
				Expect(MyState->GetTeam() == StateB->GetTeam(), TEXT("B와 같은 팀"));
				Test->AddInfo(FString::Printf(TEXT("LOBBYTEAM ClientA: now team %d, respawned"), static_cast<int32>(MyState->GetTeam())));
				OldPawn = MyCharacter;
				WaitUntil = Now + 1.0;
				Controller->SwitchTeam();
				Step = 3;
				return false;

			case 3:
				if (MyState->GetTeam() != OriginalTeam || !MyCharacter || MyCharacter == OldPawn || CountNotices(*Controller, TEXT("YOU JOINED")) < 2)
				{
					return false;
				}
				Test->AddInfo(TEXT("LOBBYTEAM ClientA: back on original team"));
				Step = 4;
				return false;

			case 4:
				// 경기가 시작되면(요원 선택) 바꿀 수 없다.
				if (Phase != EValorRoundPhase::AgentSelect)
				{
					return false;
				}
				Controller->SwitchTeam();
				Step = 5;
				return false;

			case 5:
				if (CountNotices(*Controller, TEXT("IN THE LOBBY")) < 1)
				{
					return false;
				}
				Expect(MyState->GetTeam() == OriginalTeam, TEXT("요원 선택 중에는 팀 그대로"));
				Test->AddInfo(TEXT("LOBBYTEAM ClientA: switch refused during agent select, leaving"));
				Session->ReturnToMainMenu();
				Step = 100;
				return false;

			default:
				return false;
			}
		}

		static int32 CountNotices(const AValorPlayerController& Controller, const TCHAR* Text)
		{
			int32 Count = 0;
			for (const AValorPlayerController::FChatLogEntry& Entry : Controller.GetChatLog())
			{
				Count += Entry.bNotice && Entry.Message.Text.Contains(Text) ? 1 : 0;
			}
			return Count;
		}

		void Expect(bool bCondition, const TCHAR* What)
		{
			if (!bCondition)
			{
				Test->AddError(FString::Printf(TEXT("LOBBYTEAM %s 실패: %s"), RoleName(Role), What));
			}
		}

		FAutomationTestBase* Test = nullptr;
		ERole Role = ERole::Server;
		FClientJoin Join;
		int32 Step = 0;
		double StartTime = -1.0;
		double WaitUntil = 0.0;
		EValorTeam OriginalTeam = EValorTeam::None;
		const APawn* OldPawn = nullptr;
		bool bSawBoth = false;
		bool bSawSameTeam = false;
		bool bSawBack = false;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorLobbyTeamServerTool, "Valor.Tools.LobbyTeam.Server", EAutomationTestFlags::ServerContext | EAutomationTestFlags::ProductFilter)
bool FValorLobbyTeamServerTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorLobbyTeamTool::FValorLobbyTeamCommand(this, ValorNetTool::ERole::Server));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorLobbyTeamClientATool, "Valor.Tools.LobbyTeam.ClientA", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorLobbyTeamClientATool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorLobbyTeamTool::FValorLobbyTeamCommand(this, ValorNetTool::ERole::ClientA));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorLobbyTeamClientBTool, "Valor.Tools.LobbyTeam.ClientB", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorLobbyTeamClientBTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorLobbyTeamTool::FValorLobbyTeamCommand(this, ValorNetTool::ERole::ClientB));
	return true;
}

#endif
