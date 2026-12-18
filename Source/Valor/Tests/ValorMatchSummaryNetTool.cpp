#include "Engine/Engine.h"
#include "Engine/World.h"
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

#if WITH_DEV_AUTOMATION_TESTS

// =====================================================================================================
// 개발 도구: 라운드 기록·MVP(8-4). 데디 서버 + 클라 A·B, 대기실, 2라운드 먼저 이기면 끝.
//  1) 서버가 라운드마다 교전 시작에 전투 점수를 주고(1라운드 A 50·B 300, 2라운드 A 250·B 200) A를 죽인다 → B 팀 2:0.
//  2) 라운드 기록 2칸(둘 다 B 팀 승, 전멸), 라운드 MVP 1라운드 NetB, 2라운드 NetA(진 팀이어도 그 라운드 1등).
//  3) 경기 MVP NetB(이긴 팀 1등, 500), 팀 MVP NetA(진 팀 1등, 300). 클라에도 같은 값이 보인다(결과 화면 캡처).
//  4) 대기실로 돌아오면 기록과 MVP가 지워진다. 새 경기가 시작되면 클라는 나가고, 둘 다 나가면 서버도 끝.
// 로그는 SUMMARY로 시작한다. 캡처: Saved/MatchSummary.
// 실행(Docs/NetTools.md):
//   Scripts/RunDediTool.sh MatchSummary "/Game/Maps/ThridPersonExampleMap?Lobby=1?MinPlayers=2?LobbyCountdown=2?SelectTime=2?BuyTime=1?RoundTime=30?RoundEndTime=2?MatchEndTime=4?WinRounds=2"
// =====================================================================================================

namespace ValorMatchSummaryTool
{
	using namespace ValorNetTool;

	class FValorMatchSummaryCommand : public IAutomationLatentCommand
	{
	public:
		FValorMatchSummaryCommand(FAutomationTestBase* InTest, ERole InRole)
			: Test(InTest)
			, Role(InRole)
		{
			OutputDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("MatchSummary"));
			IFileManager::Get().MakeDirectory(*OutputDirectory, true);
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
				Test->AddError(FString::Printf(TEXT("SUMMARY %s 150초 안에 끝나지 않았습니다(단계 %d)."), RoleName(Role), Step));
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
			const AValorGameState* GameState = World.GetGameState<AValorGameState>();
			if (!World.GetAuthGameMode<AValorMatchGameMode>() || !GameState)
			{
				return false;
			}
			const EValorRoundPhase Phase = GameState->GetRoundPhase();
			switch (Step)
			{
			case 0:
			{
				// 1) 라운드마다 점수를 주고 A를 죽인다.
				AValorCharacter* A = FindCharacter(World, NameA());
				AValorPlayerState* StateA = FindPlayerState<AValorPlayerState>(World, NameA());
				AValorPlayerState* StateB = FindPlayerState<AValorPlayerState>(World, NameB());
				const int32 Round = GameState->GetRoundNumber();
				if (Phase == EValorRoundPhase::Combat && A && A->IsAlive() && StateA && StateB && HandledRound != Round)
				{
					HandledRound = Round;
					StateA->AddCombatScore(Round == 1 ? 50 : 250);
					StateB->AddCombatScore(Round == 1 ? 300 : 200);
					A->KillByEnvironment(nullptr);
					Test->AddInfo(FString::Printf(TEXT("SUMMARY Server: round %d, scored and killed A"), Round));
				}
				if (Phase != EValorRoundPhase::MatchEnd)
				{
					return false;
				}
				const TArray<FValorRoundRecord>& History = GameState->GetRoundHistory();
				const EValorTeam TeamB = StateB ? StateB->GetTeam() : EValorTeam::None;
				Test->AddInfo(FString::Printf(TEXT("SUMMARY Server match end: rounds=%d mvp1=%s mvp2=%s matchMvp=%s teamMvp=%s"), History.Num(),
					History.Num() > 0 ? *History[0].MvpName : TEXT("-"), History.Num() > 1 ? *History[1].MvpName : TEXT("-"), *GameState->GetMatchMvpName(), *GameState->GetTeamMvpName()));
				Expect(History.Num() == 2, TEXT("라운드 기록 2칸"));
				if (History.Num() == 2)
				{
					Expect(History[0].Winner == TeamB && History[1].Winner == TeamB, TEXT("두 라운드 모두 B 팀 승"));
					Expect(History[0].Reason == EValorRoundEndReason::Elimination && History[1].Reason == EValorRoundEndReason::Elimination, TEXT("끝난 이유: 전멸"));
					Expect(History[0].MvpName == NameB() && History[1].MvpName == NameA(), TEXT("라운드 MVP: 1라운드 NetB, 2라운드 NetA"));
					Expect(History[1].MvpTeam != TeamB, TEXT("2라운드 MVP는 진 팀"));
				}
				Expect(GameState->GetMatchMvpName() == NameB(), TEXT("경기 MVP NetB"));
				Expect(GameState->GetTeamMvpName() == NameA(), TEXT("팀 MVP NetA"));
				Step = 1;
				return false;
			}

			case 1:
				// 4) 대기실: 기록·MVP 지움.
				if (Phase != EValorRoundPhase::WaitingToStart)
				{
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("SUMMARY Server back in lobby: rounds=%d matchMvp='%s'"), GameState->GetRoundHistory().Num(), *GameState->GetMatchMvpName()));
				Expect(GameState->GetRoundHistory().Num() == 0 && GameState->GetMatchMvpName().IsEmpty() && GameState->GetTeamMvpName().IsEmpty(), TEXT("대기실: 기록·MVP 지움"));
				Step = 2;
				return false;

			case 2:
				// 클라가 다 나가면 끝.
				if (CountHumans(World) > 0)
				{
					return false;
				}
				return true;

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
			const EValorRoundPhase Phase = GameState ? GameState->GetRoundPhase() : EValorRoundPhase::WaitingToStart;
			switch (Step)
			{
			case 0:
			{
				// 1라운드 끝: 라운드 MVP 줄.
				if (!GameState || Phase != EValorRoundPhase::RoundEnd || GameState->GetRoundHistory().Num() != 1)
				{
					return false;
				}
				const FValorRoundRecord& Record = GameState->GetRoundHistory()[0];
				Test->AddInfo(FString::Printf(TEXT("SUMMARY %s round 1 end: mvp=%s reason=%d"), RoleName(Role), *Record.MvpName, static_cast<int32>(Record.Reason)));
				Expect(Record.MvpName == NameB(), TEXT("1라운드 MVP NetB가 보임"));
				Step = 1;
				WaitUntil = Now + 0.3;
				return false;
			}

			case 1:
				FScreenshotRequest::RequestScreenshot(OutputDirectory / FString::Printf(TEXT("%s_RoundMvp.png"), RoleName(Role)), true, false);
				Step = 2;
				return false;

			case 2:
			{
				// 경기 끝: 결과 화면(점수판이 저절로 뜬다)에 라운드 줄과 MVP.
				if (!GameState || Phase != EValorRoundPhase::MatchEnd || GameState->GetMatchMvpName().IsEmpty())
				{
					return false;
				}
				const TArray<FValorRoundRecord>& History = GameState->GetRoundHistory();
				Test->AddInfo(FString::Printf(TEXT("SUMMARY %s match end: rounds=%d matchMvp=%s teamMvp=%s"), RoleName(Role), History.Num(), *GameState->GetMatchMvpName(),
					*GameState->GetTeamMvpName()));
				Expect(History.Num() == 2 && History.Last().MvpName == NameA(), TEXT("라운드 기록 2칸, 2라운드 MVP NetA가 보임"));
				Expect(GameState->GetMatchMvpName() == NameB() && GameState->GetTeamMvpName() == NameA(), TEXT("경기 MVP NetB, 팀 MVP NetA가 보임"));
				Step = 3;
				WaitUntil = Now + 0.5;
				return false;
			}

			case 3:
				FScreenshotRequest::RequestScreenshot(OutputDirectory / FString::Printf(TEXT("%s_MatchEnd.png"), RoleName(Role)), true, false);
				Step = 4;
				return false;

			case 4:
				// 대기실로 돌아오면 기록이 지워진다. 그 뒤 나간다.
				if (!GameState || Phase != EValorRoundPhase::WaitingToStart || GameState->GetRoundNumber() != 0)
				{
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("SUMMARY %s back in lobby: rounds=%d"), RoleName(Role), GameState->GetRoundHistory().Num()));
				Expect(GameState->GetRoundHistory().Num() == 0 && GameState->GetMatchMvpName().IsEmpty(), TEXT("대기실: 기록·MVP 지움이 보임"));
				Session->ReturnToMainMenu();
				Step = 10;
				return false;

			case 10:
				return Controller->IsInMainMenu();

			default:
				return true;
			}
		}

		void Expect(bool bCondition, const TCHAR* What)
		{
			if (!bCondition)
			{
				Test->AddError(FString::Printf(TEXT("SUMMARY %s 실패: %s"), RoleName(Role), What));
			}
		}

		FAutomationTestBase* Test = nullptr;
		ERole Role = ERole::Server;
		FClientJoin Join;
		FString OutputDirectory;
		int32 Step = 0;
		double StartTime = -1.0;
		double WaitUntil = 0.0;
		int32 HandledRound = 0;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorMatchSummaryServerTool, "Valor.Tools.MatchSummary.Server", EAutomationTestFlags::ServerContext | EAutomationTestFlags::ProductFilter)
bool FValorMatchSummaryServerTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorMatchSummaryTool::FValorMatchSummaryCommand(this, ValorNetTool::ERole::Server));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorMatchSummaryClientATool, "Valor.Tools.MatchSummary.ClientA", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorMatchSummaryClientATool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorMatchSummaryTool::FValorMatchSummaryCommand(this, ValorNetTool::ERole::ClientA));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorMatchSummaryClientBTool, "Valor.Tools.MatchSummary.ClientB", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorMatchSummaryClientBTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorMatchSummaryTool::FValorMatchSummaryCommand(this, ValorNetTool::ERole::ClientB));
	return true;
}

#endif
