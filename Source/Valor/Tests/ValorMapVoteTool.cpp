#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "Player/ValorPlayerController.h"
#include "Session/ValorSessionSubsystem.h"
#include "Tests/ValorNetToolCommon.h"
#include "ValorGameState.h"
#include "ValorMatchTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

// =====================================================================================================
// 개발 도구: 맵 고르기(9-5). 데디 서버(?MapPool=ValorEntry,ThridPersonExampleMap?SurrenderRound=1) + 클라 A·B.
//  - 1라운드 교전에 A(혼자인 팀)가 /ff → 항복으로 경기 끝 → 투표 칸 VALORENTRY / THRIDPERSONEXAMPLEMAP.
//  - A는 실제 키 1을 눌렀다가 2로 바꾼다. B는 콘솔 ValorVoteMap 2. 서버 표 수 0:2.
//  - 결과 화면이 끝나면 서버가 THRIDPERSONEXAMPLEMAP으로 옮기고(새 월드), 두 클라가 따라와 다시 대기실.
//    (ValorEntry는 레벨 블루프린트가 다른 서버로 붙는 옛 입구라 이기지 않게 한다.)
// 로그는 MAPVOTE로 시작한다.
// 실행(Docs/NetTools.md):
//   Scripts/RunDediTool.sh MapVote "/Game/Maps/ThridPersonExampleMap?Lobby=1?MinPlayers=2?LobbyCountdown=2?SelectTime=2?BuyTime=2?RoundTime=60?MatchEndTime=8?SurrenderRound=1?MapPool=ValorEntry,ThridPersonExampleMap"
// =====================================================================================================
namespace ValorMapVoteTool
{
	using namespace ValorNetTool;

	class FValorMapVoteCommand : public IAutomationLatentCommand
	{
	public:
		FValorMapVoteCommand(FAutomationTestBase* InTest, ERole InRole)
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
				Test->AddError(FString::Printf(TEXT("MAPVOTE %s 150초 안에 끝나지 않았습니다(단계 %d)."), RoleName(Role), Step));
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
			return Role == ERole::Server ? UpdateServer(*World) : UpdateClient(Now, *World);
		}

	private:
		bool UpdateServer(UWorld& World)
		{
			const AValorGameState* GameState = World.GetGameState<AValorGameState>();
			if (!GameState)
			{
				return false;
			}
			switch (Step)
			{
			case 0:
				if (CountHumans(World) >= 2 && GameState->GetRoundPhase() == EValorRoundPhase::MatchEnd)
				{
					FirstWorld = &World;
					const TArray<FString>& Options = GameState->GetMapVoteOptions();
					Test->AddInfo(FString::Printf(TEXT("MAPVOTE Server: options %s"), *FString::Join(Options, TEXT(" / "))));
					Expect(Options == TArray<FString>({ TEXT("VALORENTRY"), TEXT("THRIDPERSONEXAMPLEMAP") }), TEXT("투표 칸 둘(풀 순서)"));
					Step = 1;
				}
				return false;

			case 1:
				// 두 사람 모두 2번(A는 1에서 바꿈).
				if (GameState->GetMapVoteCounts() == TArray<int32>({ 0, 2 }))
				{
					Test->AddInfo(TEXT("MAPVOTE Server: counts 0:2"));
					Step = 2;
				}
				else if (&World != FirstWorld.Get())
				{
					Expect(false, TEXT("표가 0:2가 되기 전에 맵을 옮김"));
					Step = 2;
				}
				return false;

			case 2:
				// 새 월드(옮긴 맵)에서 둘이 다시 대기실.
				if (&World == FirstWorld.Get() || CountHumans(World) < 2)
				{
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("MAPVOTE Server: travelled to %s, phase=%d round=%d"), *World.GetMapName(), static_cast<int32>(GameState->GetRoundPhase()), GameState->GetRoundNumber()));
				Expect(World.GetMapName().Contains(TEXT("ThridPersonExampleMap")), TEXT("이긴 맵으로"));
				Expect(GameState->GetRoundNumber() == 0, TEXT("새 경기 대기실"));
				Expect(GameState->GetMapVoteOptions().IsEmpty(), TEXT("새 맵에는 투표 없음"));
				Step = 3;
				return false;

			default:
				return CountHumans(World) == 0;
			}
		}

		bool UpdateClient(double Now, UWorld& World)
		{
			AValorPlayerController* Controller = Cast<AValorPlayerController>(GEngine->GetFirstLocalPlayerController(&World));
			UValorSessionSubsystem* Session = UValorSessionSubsystem::Get(&World);
			const AValorGameState* GameState = World.GetGameState<AValorGameState>();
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
				// A가 1라운드 교전에 항복해 경기를 빨리 끝낸다(혼자인 팀이라 바로 통과).
				if (Role == ERole::ClientA && !bSurrendered && GameState && GameState->GetRoundPhase() == EValorRoundPhase::Combat)
				{
					Controller->ValorTeamSay(TEXT("/ff"));
					bSurrendered = true;
				}
				if (!GameState || GameState->GetRoundPhase() != EValorRoundPhase::MatchEnd || GameState->GetMapVoteOptions().Num() != 2)
				{
					return false;
				}
				FirstWorld = &World;
				if (Role == ERole::ClientA)
				{
					Controller->InputKey(FInputKeyParams(EKeys::One, IE_Pressed, 1.0, false));
					Controller->InputKey(FInputKeyParams(EKeys::One, IE_Released, 0.0, false));
					Expect(Controller->GetMyMapVote() == 0, TEXT("키 1 → 첫 칸"));
					Step = 2;
					WaitUntil = Now + 1.0;
				}
				else
				{
					Controller->ValorVoteMap(2);
					Expect(Controller->GetMyMapVote() == 1, TEXT("ValorVoteMap 2 → 둘째 칸"));
					Step = 3;
				}
				return false;

			case 2:
				Controller->InputKey(FInputKeyParams(EKeys::Two, IE_Pressed, 1.0, false));
				Controller->InputKey(FInputKeyParams(EKeys::Two, IE_Released, 0.0, false));
				Expect(Controller->GetMyMapVote() == 1, TEXT("키 2로 바꿈"));
				Step = 3;
				return false;

			case 3:
				// 서버가 옮기면 새 월드로 다시 붙는다.
				if (&World == FirstWorld.Get() || World.GetNetMode() != NM_Client || !Controller->PlayerState || !GameState)
				{
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("MAPVOTE %s: followed to %s, my vote=%d"), RoleName(Role), *World.GetMapName(), Controller->GetMyMapVote()));
				Expect(Controller->GetMyMapVote() == INDEX_NONE, TEXT("새 맵에서 내 표는 풀림"));
				Step = 4;
				WaitUntil = Now + 2.0;
				return false;

			case 4:
				Session->ReturnToMainMenu();
				Step = 5;
				return false;

			default:
				return Controller->IsInMainMenu();
			}
		}

		void Expect(bool bCondition, const TCHAR* What)
		{
			if (!bCondition)
			{
				Test->AddError(FString::Printf(TEXT("MAPVOTE %s 실패: %s"), RoleName(Role), What));
			}
		}

		FAutomationTestBase* Test = nullptr;
		ERole Role = ERole::Server;
		FClientJoin Join;
		TWeakObjectPtr<UWorld> FirstWorld;
		int32 Step = 0;
		double StartTime = -1.0;
		double WaitUntil = 0.0;
		bool bSurrendered = false;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorMapVoteServerTool, "Valor.Tools.MapVote.Server", EAutomationTestFlags::ServerContext | EAutomationTestFlags::ProductFilter)
bool FValorMapVoteServerTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorMapVoteTool::FValorMapVoteCommand(this, ValorNetTool::ERole::Server));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorMapVoteClientATool, "Valor.Tools.MapVote.ClientA", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorMapVoteClientATool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorMapVoteTool::FValorMapVoteCommand(this, ValorNetTool::ERole::ClientA));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorMapVoteClientBTool, "Valor.Tools.MapVote.ClientB", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorMapVoteClientBTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorMapVoteTool::FValorMapVoteCommand(this, ValorNetTool::ERole::ClientB));
	return true;
}

#endif
