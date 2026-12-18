#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "Player/ValorPlayerController.h"
#include "Player/ValorPlayerState.h"
#include "Session/ValorSessionSubsystem.h"
#include "Tests/ValorNetToolCommon.h"
#include "ValorGameState.h"
#include "ValorMatchGameMode.h"
#include "ValorMatchTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

// =====================================================================================================
// 개발 도구: 항복 투표(7-3). 데디 서버 + 클라 A·B. 만장일치를 보려면 두 사람이 같은 팀이어야 하므로
// 서버가 대기실에서 B를 A의 팀(TeamA)으로 옮긴다(TeamB는 비어 있고, 라운드는 서버가 건너뛴다).
// 짧은 경기: 3라운드 먼저 이기면 끝(전반 2라운드), 항복은 2라운드부터, 투표 6초.
//  1) 1라운드: A가 항복 → 거부("FROM ROUND 2"), 서버에 투표 없음.
//  2) 2라운드: A가 항복(찬성 1/2) → B 화면에 투표(아직 투표 안 함) → B가 F6(반대) → 실패. 둘 다 실패 결과를 봄.
//     A가 다시 항복 → 거부("ALREADY VOTED THIS HALF").
//  3) 3라운드(후반, 새 반): A가 팀 채팅 "/ff"로 항복(채팅 줄로는 안 옴) → B가 F5(찬성) → 통과. 경기 끝: 항복 팀 TeamA, 승자 TeamB, 둘 다 결과 화면.
//  4) 결과 화면 뒤 대기실: 항복 표시가 지워짐. 둘 다 나가고 끝.
// 로그는 SURR로 시작한다.
// 실행(Docs/NetTools.md):
//   Scripts/RunDediTool.sh Surrender "/Game/Maps/ThridPersonExampleMap?Lobby=1?MinPlayers=2?LobbyCountdown=5?SelectTime=2?BuyTime=20?RoundTime=60?RoundEndTime=1?MatchEndTime=3?WinRounds=3?SurrenderRound=2?SurrenderVoteTime=6"
// =====================================================================================================

namespace ValorSurrenderTool
{
	using namespace ValorNetTool;

	class FValorSurrenderCommand : public IAutomationLatentCommand
	{
	public:
		FValorSurrenderCommand(FAutomationTestBase* InTest, ERole InRole)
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
			if (Now - StartTime > 180.0)
			{
				Test->AddError(FString::Printf(TEXT("SURR %s 180초 안에 끝나지 않았습니다(단계 %d)."), RoleName(Role), Step));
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
			const int32 Round = GameState->GetRoundNumber();
			AValorPlayerState* StateA = FindPlayerState<AValorPlayerState>(World, NameA());
			AValorPlayerState* StateB = FindPlayerState<AValorPlayerState>(World, NameB());
			auto SkipRound = [GameMode, this]()
			{
				// 구매 → 교전 → 시간 끝(라운드 결과) 순서로 한 단계씩 건너뛴다.
				GameMode->DebugSkipPhase();
				bSkipCombatNext = true;
			};
			if (bSkipCombatNext)
			{
				if (Phase == EValorRoundPhase::Combat)
				{
					GameMode->DebugSkipPhase();
					bSkipCombatNext = false;
				}
				return false;
			}

			switch (Step)
			{
			case 0:
				// 대기실: 둘 다 오면 B를 A 팀으로(경기 시작 전).
				if (!StateA || !StateB || Phase != EValorRoundPhase::WaitingToStart)
				{
					return false;
				}
				StateB->SetTeam(StateA->GetTeam());
				Test->AddInfo(FString::Printf(TEXT("SURR Server: moved B to team %d"), static_cast<int32>(StateA->GetTeam())));
				Step = 1;
				return false;

			case 1:
				if (Round != 1 || Phase != EValorRoundPhase::BuyPhase)
				{
					return false;
				}
				// A가 1라운드에 시도할 시간을 준다.
				PhaseSince = Now;
				Step = 2;
				return false;

			case 2:
				Expect(!GameMode->IsSurrenderVoteActive(EValorTeam::TeamA), TEXT("1라운드: 투표가 시작되지 않음"));
				if (Now - PhaseSince < 4.0)
				{
					return false;
				}
				Expect(GameMode->GetSurrenderUsedPeriod(EValorTeam::TeamA) == -1, TEXT("1라운드: 반 사용 기록 없음"));
				SkipRound();
				Step = 3;
				return false;

			case 3:
				// 2라운드: 투표가 끝날 때까지(B 반대), 그리고 A의 두 번째 시도 시간.
				if (Round != 2 || Phase != EValorRoundPhase::BuyPhase)
				{
					return false;
				}
				if (GameMode->IsSurrenderVoteActive(EValorTeam::TeamA))
				{
					bSawVote = true;
					return false;
				}
				if (!bSawVote || GameMode->GetSurrenderUsedPeriod(EValorTeam::TeamA) != 0)
				{
					return false;
				}
				Test->AddInfo(TEXT("SURR Server: round 2 vote finished"));
				Expect(GameState->GetMatchWinner() == EValorTeam::None, TEXT("2라운드: 실패한 투표는 경기를 끝내지 않음"));
				PhaseSince = Now;
				Step = 4;
				return false;

			case 4:
				Expect(!GameMode->IsSurrenderVoteActive(EValorTeam::TeamA), TEXT("2라운드: 같은 반에 두 번째 투표 없음"));
				if (Now - PhaseSince < 4.0)
				{
					return false;
				}
				SkipRound();
				Step = 5;
				return false;

			case 5:
				// 3라운드(후반): 통과하면 경기 끝.
				if (Phase != EValorRoundPhase::MatchEnd)
				{
					Expect(Round <= 3, TEXT("3라운드에 항복으로 끝나야 함"));
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("SURR Server: match end round=%d winner=%d surrendered=%d"), Round, static_cast<int32>(GameState->GetMatchWinner()),
					static_cast<int32>(GameState->GetSurrenderedTeam())));
				Expect(Round == 3, TEXT("3라운드에 끝남"));
				Expect(GameState->GetSurrenderedTeam() == EValorTeam::TeamA && GameState->GetMatchWinner() == EValorTeam::TeamB, TEXT("TeamA 항복, TeamB 승리"));
				Expect(GameMode->GetSurrenderUsedPeriod(EValorTeam::TeamA) == 1, TEXT("후반 투표로 기록"));
				Step = 6;
				return false;

			case 6:
				// 결과 화면 뒤 대기실: 항복 표시와 반 사용 기록이 지워진다.
				if (Phase != EValorRoundPhase::WaitingToStart)
				{
					return false;
				}
				Expect(GameState->GetSurrenderedTeam() == EValorTeam::None && GameState->GetMatchWinner() == EValorTeam::None, TEXT("대기실: 항복 표시 지움"));
				Expect(GameMode->GetSurrenderUsedPeriod(EValorTeam::TeamA) == -1, TEXT("대기실: 반 사용 기록 지움"));
				Test->AddInfo(TEXT("SURR Server: back to lobby"));
				Step = 7;
				return false;

			case 7:
				return CountHumans(World) == 0;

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
			if (!GameState || !MyState)
			{
				return false;
			}
			const EValorRoundPhase Phase = GameState->GetRoundPhase();
			const int32 Round = GameState->GetRoundNumber();
			const FValorSurrenderVoteView& View = Controller->GetSurrenderVoteView();
			const FString& Notice = Controller->GetSurrenderNotice();
			auto Press = [Controller](FKey Key)
			{
				Controller->InputKey(FInputKeyParams(Key, IE_Pressed, 1.0, false));
				Controller->InputKey(FInputKeyParams(Key, IE_Released, 0.0, false));
			};

			// 끝: 결과 화면(우리 팀 항복) → 대기실 → 나감.
			if (Step == 50)
			{
				if (Phase != EValorRoundPhase::WaitingToStart)
				{
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("SURR %s: back in lobby, leaving"), RoleName(Role)));
				Session->ReturnToMainMenu();
				Step = 100;
				return false;
			}
			// 투표 결과(Client RPC)와 단계(GameState 복제)는 다른 액터라 도착 순서가 다를 수 있다. 결과까지 오면 본다.
			if (Phase == EValorRoundPhase::MatchEnd && Step >= 2 && View.Result != EValorSurrenderResult::None)
			{
				Test->AddInfo(FString::Printf(TEXT("SURR %s: match end winner=%d surrendered=%d myteam=%d vote.result=%d"), RoleName(Role), static_cast<int32>(GameState->GetMatchWinner()),
					static_cast<int32>(GameState->GetSurrenderedTeam()), static_cast<int32>(MyState->GetTeam()), static_cast<int32>(View.Result)));
				Expect(Round == 3, TEXT("3라운드에 경기 끝"));
				Expect(GameState->GetSurrenderedTeam() == MyState->GetTeam() && GameState->GetMatchWinner() == ValorTeams::GetOpposingTeam(MyState->GetTeam()), TEXT("결과 화면: 우리 팀 항복, 상대 승리"));
				Expect(!View.bActive && View.Result == EValorSurrenderResult::Passed, TEXT("투표 창: 통과"));
				// A의 "/ff"는 채팅으로 보내지 않는다.
				for (const AValorPlayerController::FChatLogEntry& Entry : Controller->GetChatLog())
				{
					Expect(!Entry.Message.Text.Contains(TEXT("/ff")), TEXT("/ff가 채팅 줄로 오면 안 됨"));
				}
				Step = 50;
				return false;
			}

			return Role == ERole::ClientA ? UpdateClientA(Now, *Controller, Phase, Round, View, Notice) : UpdateClientB(*Controller, Phase, Round, View, Press);
		}

		bool UpdateClientA(double Now, AValorPlayerController& Controller, EValorRoundPhase Phase, int32 Round, const FValorSurrenderVoteView& View, const FString& Notice)
		{
			switch (Step)
			{
			case 1:
				// 1라운드: 너무 이름.
				if (Round != 1 || Phase != EValorRoundPhase::BuyPhase)
				{
					return false;
				}
				Controller.ValorSurrender();
				Step = 2;
				return false;

			case 2:
				if (!Notice.Contains(TEXT("ROUND 2")))
				{
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("SURR ClientA round 1 notice: %s"), *Notice));
				Expect(!View.bActive, TEXT("1라운드: 투표 창 없음"));
				Step = 3;
				return false;

			case 3:
				if (Round != 2 || Phase != EValorRoundPhase::BuyPhase)
				{
					return false;
				}
				Controller.ValorSurrender();
				Step = 4;
				return false;

			case 4:
				if (!View.bActive)
				{
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("SURR ClientA vote: caller=%s yes=%d/%d my=%d"), *View.CallerName, View.YesVotes, View.RequiredVotes, View.MyVote));
				Expect(View.CallerName == NameA() && View.YesVotes == 1 && View.RequiredVotes == 2 && View.MyVote == 1, TEXT("2라운드: 시작한 사람은 찬성, 1/2"));
				Step = 5;
				return false;

			case 5:
				if (View.bActive || View.Result == EValorSurrenderResult::None)
				{
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("SURR ClientA vote result=%d"), static_cast<int32>(View.Result)));
				Expect(View.Result == EValorSurrenderResult::Failed, TEXT("2라운드: B 반대로 실패"));
				NoticeBefore = Controller.GetSurrenderNoticeTime();
				Controller.ValorSurrender();
				Step = 6;
				return false;

			case 6:
				if (Controller.GetSurrenderNoticeTime() == NoticeBefore)
				{
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("SURR ClientA round 2 retry notice: %s"), *Notice));
				Expect(Notice.Contains(TEXT("ALREADY")), TEXT("2라운드: 같은 반에 다시 시작 못 함"));
				Expect(Round == 2, TEXT("다시 시도는 2라운드 안에"));
				Step = 7;
				return false;

			case 7:
				// 3라운드(후반): 채팅 명령으로 다시 시작.
				if (Round != 3 || Phase != EValorRoundPhase::BuyPhase)
				{
					return false;
				}
				Controller.ValorTeamSay(TEXT("/ff"));
				Step = 8;
				return false;

			default:
				// 경기 끝은 위에서 처리한다.
				return false;
			}
		}

		template <typename TPress>
		bool UpdateClientB(AValorPlayerController& Controller, EValorRoundPhase Phase, int32 Round, const FValorSurrenderVoteView& View, TPress& Press)
		{
			switch (Step)
			{
			case 1:
				// 2라운드: A의 투표가 오면 반대(F6).
				if (!View.bActive)
				{
					Expect(Round <= 2, TEXT("B: 2라운드에 투표가 와야 함"));
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("SURR ClientB vote: round=%d caller=%s yes=%d/%d my=%d"), Round, *View.CallerName, View.YesVotes, View.RequiredVotes, View.MyVote));
				Expect(Round == 2 && View.CallerName == NameA() && View.YesVotes == 1 && View.RequiredVotes == 2 && View.MyVote == 0, TEXT("B: 2라운드 투표, 아직 투표 안 함"));
				Press(EKeys::F6);
				Step = 2;
				return false;

			case 2:
				if (View.bActive || View.Result == EValorSurrenderResult::None)
				{
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("SURR ClientB vote result=%d my=%d"), static_cast<int32>(View.Result), View.MyVote));
				Expect(View.Result == EValorSurrenderResult::Failed && View.MyVote == -1, TEXT("B: 내 반대로 실패"));
				Step = 3;
				return false;

			case 3:
				// 3라운드: 찬성(F5).
				if (!View.bActive || Round != 3)
				{
					return false;
				}
				Expect(View.MyVote == 0 && View.RequiredVotes == 2, TEXT("B: 3라운드 투표, 아직 투표 안 함"));
				Press(EKeys::F5);
				Step = 4;
				return false;

			default:
				return false;
			}
		}

		void Expect(bool bCondition, const TCHAR* What)
		{
			if (!bCondition)
			{
				Test->AddError(FString::Printf(TEXT("SURR %s 실패: %s"), RoleName(Role), What));
			}
		}

		FAutomationTestBase* Test = nullptr;
		ERole Role = ERole::Server;
		FClientJoin Join;
		int32 Step = 0;
		double StartTime = -1.0;
		double WaitUntil = 0.0;
		double PhaseSince = 0.0;
		double NoticeBefore = -1.0;
		bool bSawVote = false;
		bool bSkipCombatNext = false;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorSurrenderServerTool, "Valor.Tools.Surrender.Server", EAutomationTestFlags::ServerContext | EAutomationTestFlags::ProductFilter)
bool FValorSurrenderServerTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorSurrenderTool::FValorSurrenderCommand(this, ValorNetTool::ERole::Server));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorSurrenderClientATool, "Valor.Tools.Surrender.ClientA", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorSurrenderClientATool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorSurrenderTool::FValorSurrenderCommand(this, ValorNetTool::ERole::ClientA));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorSurrenderClientBTool, "Valor.Tools.Surrender.ClientB", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorSurrenderClientBTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorSurrenderTool::FValorSurrenderCommand(this, ValorNetTool::ERole::ClientB));
	return true;
}

#endif
