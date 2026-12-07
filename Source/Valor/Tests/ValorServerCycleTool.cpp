#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Player/ValorPlayerController.h"
#include "Player/ValorPlayerState.h"
#include "Session/ValorSessionSubsystem.h"
#include "Tests/ValorNetToolCommon.h"
#include "UnrealClient.h"
#include "ValorCharacter.h"
#include "ValorGameState.h"
#include "ValorMatchGameMode.h"
#include "World/ValorSpike.h"

#if WITH_DEV_AUTOMATION_TESTS

// =====================================================================================================
// 개발 도구: 데디 서버의 경기 한 바퀴(데디 서버 + 클라 A·B, 대기실, 2라운드 먼저 이기면 끝)
//  1) 둘이 모이면 시작. 서버가 라운드마다 교전 시작에 A를 죽여 B 팀이 2:0으로 이긴다.
//  2) 결과 화면(MATCH OVER, B는 VICTORY) 뒤 대기실로 돌아온다: 0라운드, 점수 0:0, 둘 다 살아서 스폰에, 처치 기록 0,
//     스파이크 없음. 둘이 그대로 있으니 카운트다운 뒤 새 경기(요원 선택)가 저절로 시작된다.
//  3) 둘 다 나가면 서버는 경기를 접고 처음으로(캐릭터 없음, 0라운드, 대기).
//  4) A가 다시 들어오면 새 대기실(1/2, 0라운드)에서 기다린다(예전에는 빈 서버가 돌리던 경기 중간에 떨어졌다).
// 로그는 CYCLE로 시작한다. 캡처: Saved/ServerCycle.
// 실행(Docs/NetTools.md):
//   Scripts/RunDediTool.sh ServerCycle "/Game/Maps/ThridPersonExampleMap?Lobby=1?MinPlayers=2?LobbyCountdown=2?SelectTime=2?BuyTime=1?RoundTime=30?RoundEndTime=1?MatchEndTime=3?WinRounds=2"
// =====================================================================================================

namespace ValorServerCycleTool
{
	using namespace ValorNetTool;

	class FValorServerCycleCommand : public IAutomationLatentCommand
	{
	public:
		FValorServerCycleCommand(FAutomationTestBase* InTest, ERole InRole)
			: Test(InTest)
			, Role(InRole)
		{
			OutputDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("ServerCycle"));
			IFileManager::Get().MakeDirectory(*OutputDirectory, true);
		}

		virtual bool Update() override
		{
			const double Now = FPlatformTime::Seconds();
			if (StartTime < 0.0)
			{
				StartTime = Now;
			}
			if (Now - StartTime > 200.0)
			{
				Test->AddError(FString::Printf(TEXT("CYCLE %s 200초 안에 끝나지 않았습니다(단계 %d)."), RoleName(Role), Step));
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
			return Role == ERole::Server ? UpdateServer(Now, *World) : UpdateClient(Now, *World);
		}

	private:
		bool UpdateServer(double Now, UWorld& World)
		{
			AValorMatchGameMode* GameMode = World.GetAuthGameMode<AValorMatchGameMode>();
			const AValorGameState* GameState = World.GetGameState<AValorGameState>();
			if (!GameMode || !GameState)
			{
				return false;
			}
			const EValorRoundPhase Phase = GameState->GetRoundPhase();
			const int32 Humans = CountHumans(World);
			switch (Step)
			{
			case 0:
			{
				// 1) 라운드마다 교전 시작에 A를 죽인다(B 팀 승). 경기 끝을 볼 때까지.
				AValorCharacter* A = FindCharacter(World, NameA());
				if (Phase == EValorRoundPhase::Combat && A && A->IsAlive() && KilledInRound != GameState->GetRoundNumber())
				{
					KilledInRound = GameState->GetRoundNumber();
					A->KillByEnvironment(nullptr);
					Test->AddInfo(FString::Printf(TEXT("CYCLE Server: round %d, killed A"), KilledInRound));
				}
				if (Phase != EValorRoundPhase::MatchEnd)
				{
					return false;
				}
				const AValorPlayerState* StateB = FindPlayerState<AValorPlayerState>(World, NameB());
				Test->AddInfo(FString::Printf(TEXT("CYCLE Server match end: score %d:%d winner=%d"), GameState->GetTeamScore(EValorTeam::TeamA), GameState->GetTeamScore(EValorTeam::TeamB),
					static_cast<int32>(GameState->GetMatchWinner())));
				Expect(StateB && GameState->GetMatchWinner() == StateB->GetTeam(), TEXT("B 팀이 경기 승리"));
				Step = 1;
				return false;
			}

			case 1:
			{
				// 2) 결과 화면 뒤 대기실.
				if (Phase != EValorRoundPhase::WaitingToStart)
				{
					return false;
				}
				int32 AliveCharacters = 0;
				int32 Spikes = 0;
				for (TActorIterator<AValorCharacter> It(&World); It; ++It)
				{
					AliveCharacters += It->IsAlive() ? 1 : 0;
				}
				for (TActorIterator<AValorSpike> It(&World); It; ++It)
				{
					++Spikes;
				}
				const AValorPlayerState* StateA = FindPlayerState<AValorPlayerState>(World, NameA());
				const AValorPlayerState* StateB = FindPlayerState<AValorPlayerState>(World, NameB());
				Test->AddInfo(FString::Printf(TEXT("CYCLE Server back in lobby: round=%d score=%d:%d winner=%d alive=%d spikes=%d deathsA=%d killsB=%d creditsA=%d timeLeft=%.1f"),
					GameState->GetRoundNumber(), GameState->GetTeamScore(EValorTeam::TeamA), GameState->GetTeamScore(EValorTeam::TeamB), static_cast<int32>(GameState->GetMatchWinner()),
					AliveCharacters, Spikes, StateA ? StateA->GetDeaths() : -1, StateB ? StateB->GetKills() : -1, StateA ? StateA->GetCredits() : -1, GameState->GetPhaseTimeRemaining()));
				Expect(GameState->GetRoundNumber() == 0 && GameState->GetTeamScore(EValorTeam::TeamA) == 0 && GameState->GetTeamScore(EValorTeam::TeamB) == 0, TEXT("대기실: 0라운드, 0:0"));
				Expect(GameState->GetMatchWinner() == EValorTeam::None, TEXT("대기실: 승자 지움"));
				Expect(AliveCharacters == 2 && Spikes == 0, TEXT("대기실: 둘 다 살아서 스폰에, 스파이크 없음"));
				Expect(StateA && StateA->GetDeaths() == 0, TEXT("대기실: 지난 경기 기록 지움"));
				Expect(GameMode->IsWaitingInLobby() && GameState->GetPhaseTimeRemaining() >= 0.0f, TEXT("대기실: 둘이 있으니 바로 카운트다운"));
				Step = 2;
				return false;
			}

			case 2:
				// 새 경기가 저절로 시작된다.
				if (Phase != EValorRoundPhase::AgentSelect)
				{
					return false;
				}
				Test->AddInfo(TEXT("CYCLE Server: new match started (agent select)"));
				Step = 3;
				return false;

			case 3:
			{
				// 3) 둘 다 나가면 처음으로.
				if (Humans > 0)
				{
					return false;
				}
				// 나간 다음 프레임에 접으므로 한 번 쉬고 본다.
				Step = 4;
				WaitUntil = Now + 0.5;
				return false;
			}

			case 4:
			{
				int32 Characters = 0;
				for (TActorIterator<AValorCharacter> It(&World); It; ++It)
				{
					++Characters;
				}
				Test->AddInfo(FString::Printf(TEXT("CYCLE Server empty: phase=%d round=%d characters=%d timeLeft=%.1f"), static_cast<int32>(Phase), GameState->GetRoundNumber(), Characters,
					GameState->GetPhaseTimeRemaining()));
				Expect(Phase == EValorRoundPhase::WaitingToStart && GameState->GetRoundNumber() == 0, TEXT("빈 서버: 경기를 접고 대기"));
				Expect(Characters == 0, TEXT("빈 서버: 캐릭터 없음"));
				Step = 5;
				return false;
			}

			case 5:
				// 4) A가 다시 들어오면 새 대기실(1/2)에서 기다린다. A가 다시 나가면 끝.
				if (Humans == 1 && !bSawRejoin)
				{
					bSawRejoin = true;
					Test->AddInfo(FString::Printf(TEXT("CYCLE Server: A rejoined, phase=%d round=%d timeLeft=%.1f"), static_cast<int32>(Phase), GameState->GetRoundNumber(),
						GameState->GetPhaseTimeRemaining()));
					Expect(GameMode->IsWaitingInLobby() && GameState->GetRoundNumber() == 0 && GameState->GetPhaseTimeRemaining() < 0.0f, TEXT("다시 들어온 사람은 새 대기실(시간 없이 대기)"));
				}
				return bSawRejoin && Humans == 0;

			default:
				return true;
			}
		}

		bool UpdateClient(double Now, UWorld& World)
		{
			AValorPlayerController* Controller = Cast<AValorPlayerController>(GEngine->GetFirstLocalPlayerController(&World));
			UValorSessionSubsystem* Session = UValorSessionSubsystem::Get(&World);
			if (!Controller || !Session)
			{
				return false;
			}
			if (Step < 10 && !Join.Update(World, Role))
			{
				return false;
			}
			const AValorGameState* GameState = World.GetGameState<AValorGameState>();
			const AValorPlayerState* MyState = Controller->GetPlayerState<AValorPlayerState>();
			const EValorRoundPhase Phase = GameState ? GameState->GetRoundPhase() : EValorRoundPhase::WaitingToStart;
			switch (Step)
			{
			case 0:
				// 경기 끝(결과 화면).
				if (!GameState || !MyState || Phase != EValorRoundPhase::MatchEnd)
				{
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("CYCLE %s match end: iWon=%d"), RoleName(Role), GameState->GetMatchWinner() == MyState->GetTeam() ? 1 : 0));
				Expect((GameState->GetMatchWinner() == MyState->GetTeam()) == (Role == ERole::ClientB), TEXT("B 팀 승리가 보임"));
				Step = 1;
				WaitUntil = Now + 0.5;
				return false;

			case 1:
				FScreenshotRequest::RequestScreenshot(OutputDirectory / FString::Printf(TEXT("%s_MatchEnd.png"), RoleName(Role)), true, false);
				Step = 2;
				return false;

			case 2:
			{
				// 대기실로 돌아옴: 0라운드, 내 캐릭터가 살아 있음.
				if (Phase != EValorRoundPhase::WaitingToStart)
				{
					return false;
				}
				const AValorCharacter* Me = Cast<AValorCharacter>(Controller->GetPawn());
				if (!Me || !Me->IsAlive() || GameState->GetRoundNumber() != 0)
				{
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("CYCLE %s back in lobby: lobbyMin=%d score=%d:%d"), RoleName(Role), GameState->GetLobbyMinPlayers(),
					GameState->GetTeamScore(EValorTeam::TeamA), GameState->GetTeamScore(EValorTeam::TeamB)));
				Step = 3;
				WaitUntil = Now + 0.3;
				return false;
			}

			case 3:
				FScreenshotRequest::RequestScreenshot(OutputDirectory / FString::Printf(TEXT("%s_Lobby.png"), RoleName(Role)), true, false);
				Step = 4;
				return false;

			case 4:
				// 새 경기가 시작되면 나간다.
				if (Phase != EValorRoundPhase::AgentSelect)
				{
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("CYCLE %s: new match started, leaving"), RoleName(Role)));
				Session->ReturnToMainMenu();
				Step = 10;
				// A는 B도 나가고 서버가 접은 뒤 다시 들어온다.
				WaitUntil = Now + 6.0;
				return false;

			case 10:
				if (!Controller->IsInMainMenu())
				{
					return false;
				}
				if (Role == ERole::ClientB)
				{
					return true;
				}
				Join = FClientJoin();
				Step = 11;
				return false;

			case 11:
			{
				// A: 다시 들어가 새 대기실을 본다.
				if (!Join.Update(World, Role) || !GameState)
				{
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("CYCLE ClientA rejoined: phase=%d round=%d timeLeft=%.1f score=%d:%d"), static_cast<int32>(Phase), GameState->GetRoundNumber(),
					GameState->GetPhaseTimeRemaining(), GameState->GetTeamScore(EValorTeam::TeamA), GameState->GetTeamScore(EValorTeam::TeamB)));
				Expect(Phase == EValorRoundPhase::WaitingToStart && GameState->GetRoundNumber() == 0 && GameState->GetPhaseTimeRemaining() < 0.0f, TEXT("다시 들어오면 새 대기실(1/2, 시간 없이 대기)"));
				Session->ReturnToMainMenu();
				Step = 12;
				return false;
			}

			case 12:
				return Controller->IsInMainMenu();

			default:
				return true;
			}
		}

		void Expect(bool bCondition, const TCHAR* What)
		{
			if (!bCondition)
			{
				Test->AddError(FString::Printf(TEXT("CYCLE %s 실패: %s"), RoleName(Role), What));
			}
		}

		FAutomationTestBase* Test = nullptr;
		ERole Role = ERole::Server;
		FClientJoin Join;
		FString OutputDirectory;
		int32 Step = 0;
		double StartTime = -1.0;
		double WaitUntil = 0.0;
		int32 KilledInRound = 0;
		bool bSawRejoin = false;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorServerCycleServerTool, "Valor.Tools.ServerCycle.Server", EAutomationTestFlags::ServerContext | EAutomationTestFlags::ProductFilter)
bool FValorServerCycleServerTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorServerCycleTool::FValorServerCycleCommand(this, ValorNetTool::ERole::Server));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorServerCycleClientATool, "Valor.Tools.ServerCycle.ClientA", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorServerCycleClientATool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorServerCycleTool::FValorServerCycleCommand(this, ValorNetTool::ERole::ClientA));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorServerCycleClientBTool, "Valor.Tools.ServerCycle.ClientB", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorServerCycleClientBTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorServerCycleTool::FValorServerCycleCommand(this, ValorNetTool::ERole::ClientB));
	return true;
}

#endif
