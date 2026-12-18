#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/PlatformTime.h"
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
// 개발 도구: 나간 사람의 캐릭터(8-1). 데디 서버 + 클라 A·B(서로 다른 팀).
//  1) 1라운드 교전 중에 A가 나간다 → A의 캐릭터가 그 자리에 남고(팀 그대로) 라운드는 계속된다(전멸 아님).
//     B 화면에도 그 캐릭터가 A 팀으로 보인다.
//  2) A가 같은 라운드에 다시 들어온다 → 같은 캐릭터(같은 자리)를 이어받는다.
//  3) A가 다시 나간다 → 서버가 남은 캐릭터를 죽인다 → A 팀 전멸, B 팀 승. 사망은 A의 보관 기록에, B의 킬피드에 NetA.
// 로그는 ABANDON으로 시작한다.
// 실행(Docs/NetTools.md):
//   Scripts/RunDediTool.sh Abandon "/Game/Maps/ThridPersonExampleMap?Lobby=1?MinPlayers=2?LobbyCountdown=2?SelectTime=2?BuyTime=1?RoundTime=90?RoundEndTime=3?MatchEndTime=3?WinRounds=4"
// =====================================================================================================
namespace ValorAbandonTool
{
	using namespace ValorNetTool;

	class FValorAbandonCommand : public IAutomationLatentCommand
	{
	public:
		FValorAbandonCommand(FAutomationTestBase* InTest, ERole InRole)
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
				Test->AddError(FString::Printf(TEXT("ABANDON %s 180초 안에 끝나지 않았습니다(단계 %d)."), RoleName(Role), Step));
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
			switch (Role)
			{
			case ERole::Server: return UpdateServer(*World);
			case ERole::ClientA: return UpdateClientA(Now, *World);
			default: return UpdateClientB(*World);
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
			const EValorRoundPhase Phase = GameState->GetRoundPhase();
			const AValorPlayerState* StateA = FindPlayerState<AValorPlayerState>(World, NameA());
			const AValorPlayerState* StateB = FindPlayerState<AValorPlayerState>(World, NameB());
			AValorCharacter* CharacterA = FindCharacter(World, NameA());

			switch (Step)
			{
			case 0:
				if (Phase != EValorRoundPhase::Combat || !StateA || !StateB || !CharacterA || !CharacterA->IsAlive())
				{
					return false;
				}
				TeamA = StateA->GetTeam();
				TeamB = StateB->GetTeam();
				Expect(TeamA != TeamB, TEXT("A와 B는 다른 팀"));
				Step = 1;
				return false;

			case 1:
			{
				// A가 나갔다: 캐릭터가 남는다.
				if (StateA)
				{
					return false;
				}
				AValorCharacter* Body = GameMode->FindAbandonedPawn(NameA());
				if (!Body)
				{
					return false;
				}
				Body1 = Body;
				BodyLocation = Body->GetActorLocation();
				Test->AddInfo(FString::Printf(TEXT("ABANDON Server: A left, body stays team=%d alive=%d phase=%d"), static_cast<int32>(Body->GetAbandonedTeam()), Body->IsAlive() ? 1 : 0,
					static_cast<int32>(Phase)));
				Expect(Body->IsAlive() && Body->GetAbandonedTeam() == TeamA && ValorTeams::GetTeamOf(Body) == TeamA, TEXT("남은 캐릭터: 살아 있고 A 팀"));
				Expect(Phase == EValorRoundPhase::Combat, TEXT("A가 나가도 전멸이 아님(교전 계속)"));
				Expect(GameState->GetDisconnectedPlayers().Num() == 1, TEXT("점수판 DISCONNECTED 줄"));
				Step = 2;
				return false;
			}

			case 2:
			{
				// 같은 라운드에 돌아와 같은 캐릭터를 이어받는다.
				if (!StateA || !CharacterA)
				{
					Expect(Phase == EValorRoundPhase::Combat, TEXT("A가 없는 동안 교전 계속"));
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("ABANDON Server: A back, same body=%d moved=%.1f"), CharacterA == Body1.Get() ? 1 : 0, FVector::Dist(CharacterA->GetActorLocation(), BodyLocation)));
				Expect(CharacterA == Body1.Get(), TEXT("돌아온 A가 남은 캐릭터를 이어받음"));
				Expect(!CharacterA->IsAbandoned() && GameMode->FindAbandonedPawn(NameA()) == nullptr, TEXT("이어받은 캐릭터는 더 이상 남은 캐릭터가 아님"));
				Expect(GameState->GetDisconnectedPlayers().IsEmpty(), TEXT("돌아오면 DISCONNECTED 줄이 없어짐"));
				Step = 3;
				return false;
			}

			case 3:
			{
				// 다시 나가면 서버가 남은 캐릭터를 죽인다.
				if (StateA)
				{
					return false;
				}
				AValorCharacter* Body = GameMode->FindAbandonedPawn(NameA());
				if (!Body)
				{
					return false;
				}
				DeathsBefore = GameMode->FindDisconnectedPlayer(NameA()) ? GameMode->FindDisconnectedPlayer(NameA())->GetDeaths() : -1;
				Body->KillByEnvironment(nullptr);
				Test->AddInfo(FString::Printf(TEXT("ABANDON Server: A left again, killed the body (deaths before %d)"), DeathsBefore));
				Step = 4;
				return false;
			}

			case 4:
			{
				if (Phase != EValorRoundPhase::RoundEnd)
				{
					return false;
				}
				const AValorPlayerState* Kept = GameMode->FindDisconnectedPlayer(NameA());
				Test->AddInfo(FString::Printf(TEXT("ABANDON Server: round end winner=%d kept deaths=%d"), static_cast<int32>(GameState->GetLastRoundWinner()), Kept ? Kept->GetDeaths() : -1));
				Expect(GameState->GetLastRoundWinner() == TeamB, TEXT("남은 캐릭터가 죽어 A 팀 전멸, B 팀 승"));
				Expect(Kept && Kept->GetDeaths() == DeathsBefore + 1, TEXT("사망은 A의 보관 기록에"));
				Step = 5;
				return false;
			}

			case 5:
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
			const AValorGameState* GameState = World.GetGameState<AValorGameState>();
			const AValorCharacter* Me = Cast<AValorCharacter>(Controller->GetPawn());
			const EValorRoundPhase Phase = GameState ? GameState->GetRoundPhase() : EValorRoundPhase::WaitingToStart;

			switch (Step)
			{
			case 0:
				if (!Join.Update(World, Role))
				{
					return false;
				}
				Step = 1;
				return false;

			case 1:
				// 교전이 시작되고 조금 뒤 나간다(이름이 NetA로 돌아온 뒤).
				if (Phase != EValorRoundPhase::Combat || !Me || !Me->IsAlive())
				{
					return false;
				}
				LeaveLocation = Me->GetActorLocation();
				Test->AddInfo(TEXT("ABANDON ClientA: leaving in combat"));
				Session->ReturnToMainMenu();
				Step = 2;
				WaitUntil = Now + 3.0;
				return false;

			case 2:
				if (!Controller->IsInMainMenu())
				{
					return false;
				}
				Join = FClientJoin();
				Step = 3;
				return false;

			case 3:
				if (!Join.Update(World, Role) || !Me)
				{
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("ABANDON ClientA: back phase=%d alive=%d moved=%.1f"), static_cast<int32>(Phase), Me->IsAlive() ? 1 : 0, FVector::Dist(Me->GetActorLocation(), LeaveLocation)));
				Expect(Phase == EValorRoundPhase::Combat && Me->IsAlive(), TEXT("교전 중에 돌아와 바로 살아 있는 캐릭터"));
				Expect(FVector::Dist2D(Me->GetActorLocation(), LeaveLocation) < 100.0, TEXT("나간 자리의 캐릭터를 이어받음"));
				RejoinTime = Now;
				Step = 4;
				return false;

			case 4:
				if (Now - RejoinTime < 2.0 || !Join.Update(World, Role))
				{
					return false;
				}
				Test->AddInfo(TEXT("ABANDON ClientA: leaving again"));
				Session->ReturnToMainMenu();
				Step = 5;
				return false;

			case 5:
				return Controller->IsInMainMenu();

			default:
				return true;
			}
		}

		bool UpdateClientB(UWorld& World)
		{
			AValorPlayerController* Controller = Cast<AValorPlayerController>(GEngine->GetFirstLocalPlayerController(&World));
			UValorSessionSubsystem* Session = UValorSessionSubsystem::Get(&World);
			if (!Controller || !Session)
			{
				return false;
			}
			const AValorGameState* GameState = World.GetGameState<AValorGameState>();
			const AValorPlayerState* MyState = Controller->GetPlayerState<AValorPlayerState>();
			switch (Step)
			{
			case 0:
				if (!Join.Update(World, Role))
				{
					return false;
				}
				Step = 1;
				return false;

			case 1:
				// A가 나가 있는 동안 남은 캐릭터가 내 화면에 A 팀(상대 팀)으로 보인다.
				if (!MyState)
				{
					return false;
				}
				for (TActorIterator<AValorCharacter> It(&World); It; ++It)
				{
					if (It->GetAbandonedName() == NameA() && It->IsAlive())
					{
						const EValorTeam BodyTeam = ValorTeams::GetTeamOf(*It);
						Test->AddInfo(FString::Printf(TEXT("ABANDON ClientB: sees A's body team=%d (mine %d)"), static_cast<int32>(BodyTeam), static_cast<int32>(MyState->GetTeam())));
						Expect(BodyTeam != EValorTeam::None && BodyTeam != MyState->GetTeam(), TEXT("B 화면: 남은 캐릭터는 상대 팀"));
						Step = 2;
						break;
					}
				}
				return false;

			case 2:
				// 라운드가 끝나고 A가 없으면 나간다.
				if (!GameState || GameState->GetRoundPhase() != EValorRoundPhase::RoundEnd || FindPlayerState<AValorPlayerState>(World, NameA()))
				{
					return false;
				}
				Expect(GameState->GetLastRoundWinner() == MyState->GetTeam(), TEXT("B 팀 승"));
				// 킬피드(데디 서버는 쌓지 않으므로 클라에서 본다): 남은 캐릭터의 죽음이 A 이름·A 팀으로.
				{
					const bool bFeedHasA = GameState->GetKillFeed().ContainsByPredicate([MyState](const AValorGameState::FKillFeedRecord& Record)
					{
						return Record.Entry.VictimName == NameA() && Record.Entry.VictimTeam != EValorTeam::None && Record.Entry.VictimTeam != MyState->GetTeam();
					});
					Test->AddInfo(FString::Printf(TEXT("ABANDON ClientB: kill feed has NetA=%d"), bFeedHasA ? 1 : 0));
					Expect(bFeedHasA, TEXT("킬피드에 NetA(A 팀)"));
				}
				Session->ReturnToMainMenu();
				Step = 3;
				return false;

			case 3:
				return Controller->IsInMainMenu();

			default:
				return true;
			}
		}

		void Expect(bool bCondition, const TCHAR* What)
		{
			if (!bCondition)
			{
				Test->AddError(FString::Printf(TEXT("ABANDON %s 실패: %s"), RoleName(Role), What));
			}
		}

		FAutomationTestBase* Test = nullptr;
		ERole Role = ERole::Server;
		FClientJoin Join;
		int32 Step = 0;
		double StartTime = -1.0;
		double WaitUntil = 0.0;
		double RejoinTime = 0.0;
		EValorTeam TeamA = EValorTeam::None;
		EValorTeam TeamB = EValorTeam::None;
		TWeakObjectPtr<AValorCharacter> Body1;
		FVector BodyLocation = FVector::ZeroVector;
		FVector LeaveLocation = FVector::ZeroVector;
		int32 DeathsBefore = -1;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorAbandonServerTool, "Valor.Tools.Abandon.Server", EAutomationTestFlags::ServerContext | EAutomationTestFlags::ProductFilter)
bool FValorAbandonServerTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorAbandonTool::FValorAbandonCommand(this, ValorNetTool::ERole::Server));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorAbandonClientATool, "Valor.Tools.Abandon.ClientA", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorAbandonClientATool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorAbandonTool::FValorAbandonCommand(this, ValorNetTool::ERole::ClientA));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorAbandonClientBTool, "Valor.Tools.Abandon.ClientB", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorAbandonClientBTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorAbandonTool::FValorAbandonCommand(this, ValorNetTool::ERole::ClientB));
	return true;
}

#endif
