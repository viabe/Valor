#include "Components/ValorCombatComponent.h"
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
#include "ValorMatchGameMode.h"
#include "ValorMatchTypes.h"
#include "Weapons/ValorWeaponBase.h"

#if WITH_DEV_AUTOMATION_TESTS

// =====================================================================================================
// 개발 도구: 재접속 복구(7-2). 데디 서버 + 클라 A·B, 대기실, 4라운드 먼저 이기면 끝(전반 3라운드라 3라운드까지 경제 초기화 없음).
//  1) 1라운드: 서버가 구매 단계를 건너뛰고 교전 시작에 A를 죽인다(B 팀 승, A 사망 1).
//  2) 2라운드 구매 단계: 서버가 A에게 크레딧 4000, 궁극기 2를 주고 밴달을 사 준다. A가 나간다.
//     서버: A의 기록이 보관됨(크레딧, 밴달, 이번 라운드 구매 1건).
//     A가 다시 들어온다(같은 클라 프로세스 = 같은 온라인 ID): 팀·요원·사망·궁극기·크레딧·구매 기록·밴달이 그대로.
//  3) 2라운드 교전: A가 나간다(A 팀 전멸 → B 승). 나가 있는 동안 A 기록에 진 팀 보상(2연패)이 들어간다. 교전 중에 나갔으니 장비는 없음.
//  4) 3라운드 구매 단계에 A가 다시 들어온다: 크레딧 = 나갈 때 + 보상, 사망·궁극기 그대로, 밴달 없음.
// 로그는 RECON으로 시작한다.
// 실행(Docs/NetTools.md):
//   Scripts/RunDediTool.sh Reconnect "/Game/Maps/ThridPersonExampleMap?Lobby=1?MinPlayers=2?LobbyCountdown=2?SelectTime=2?BuyTime=25?RoundTime=40?RoundEndTime=2?MatchEndTime=3?WinRounds=4"
// =====================================================================================================

namespace ValorReconnectTool
{
	using namespace ValorNetTool;

	const AValorWeaponBase* GetPrimary(const AValorCharacter* Character)
	{
		const UValorCombatComponent* CombatComponent = Character ? Character->GetCombatComponent() : nullptr;
		return CombatComponent ? CombatComponent->GetWeaponInSlot(EValorWeaponSlot::Primary) : nullptr;
	}

	bool HasVandal(const AValorCharacter* Character)
	{
		const AValorWeaponBase* Primary = GetPrimary(Character);
		return Primary && Primary->GetClass()->GetName().Contains(TEXT("Vandal"));
	}

	FString PrimaryName(const AValorCharacter* Character)
	{
		const AValorWeaponBase* Primary = GetPrimary(Character);
		return Primary ? Primary->GetClass()->GetName() : FString(TEXT("none"));
	}

	class FValorReconnectCommand : public IAutomationLatentCommand
	{
	public:
		FValorReconnectCommand(FAutomationTestBase* InTest, ERole InRole)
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
			if (Now - StartTime > 240.0)
			{
				Test->AddError(FString::Printf(TEXT("RECON %s 240초 안에 끝나지 않았습니다(단계 %d)."), RoleName(Role), Step));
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
			if (Role == ERole::Server)
			{
				return UpdateServer(Now, *World);
			}
			return Role == ERole::ClientA ? UpdateClientA(Now, *World) : UpdateClientB(*World);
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
			const int32 Humans = CountHumans(World);
			AValorPlayerState* StateA = FindPlayerState<AValorPlayerState>(World, NameA());
			AValorCharacter* CharacterA = StateA ? Cast<AValorCharacter>(StateA->GetPawn()) : nullptr;
			switch (Step)
			{
			case 0:
				// 1라운드 구매 단계는 건너뛴다.
				if (Humans < 2 || Round != 1 || Phase != EValorRoundPhase::BuyPhase)
				{
					return false;
				}
				GameMode->DebugSkipPhase();
				Step = 1;
				return false;

			case 1:
				if (Phase != EValorRoundPhase::Combat || !CharacterA || !CharacterA->IsAlive())
				{
					return false;
				}
				CharacterA->KillByEnvironment(nullptr);
				Test->AddInfo(TEXT("RECON Server: round 1, killed A"));
				Step = 2;
				return false;

			case 2:
			{
				// 2라운드 구매 단계: A에게 크레딧·궁극기를 주고 밴달을 사 준다.
				if (Round != 2 || Phase != EValorRoundPhase::BuyPhase || !StateA || !CharacterA || !CharacterA->IsAlive())
				{
					return false;
				}
				AController* ControllerA = StateA->GetOwningController();
				UClass* Vandal = LoadObject<UClass>(nullptr, TEXT("/Game/Valor/Gun/BP_Vandal.BP_Vandal_C"));
				StateA->SetCredits(4000);
				GameMode->DebugSetUltimatePoints(ControllerA, 2);
				const bool bBought = Vandal && GameMode->TryBuyWeapon(ControllerA, Vandal);
				Expect(bBought, TEXT("2라운드: A에게 밴달 구매"));
				Saved1 = Snapshot(*StateA);
				Test->AddInfo(FString::Printf(TEXT("RECON Server round 2 buy: A credits=%d team=%d deaths=%d ult=%d agent=%s purchases=%d"), Saved1.Credits, static_cast<int32>(Saved1.Team),
					Saved1.Deaths, Saved1.Ult, *Saved1.Agent, StateA->GetRoundPurchases().Num()));
				Step = 3;
				return false;
			}

			case 3:
			{
				// A가 나가면 기록이 보관된다.
				if (StateA || Humans != 1)
				{
					return false;
				}
				const AValorPlayerState* Kept = GameMode->FindDisconnectedPlayer(NameA());
				Test->AddInfo(FString::Printf(TEXT("RECON Server: A left in buy phase, kept=%d credits=%d loadout=%d purchases=%d"), Kept ? 1 : 0, Kept ? Kept->GetCredits() : -1,
					Kept && Kept->CarriedLoadout.bValid ? 1 : 0, Kept ? Kept->GetRoundPurchases().Num() : -1));
				Expect(Kept != nullptr && GameMode->GetDisconnectedPlayerCount() == 1, TEXT("나간 A의 자리를 보관"));
				Expect(Kept && Kept->GetCredits() == Saved1.Credits, TEXT("보관: 크레딧"));
				Expect(Kept && Kept->CarriedLoadout.bValid && Kept->CarriedLoadout.PrimaryClass && Kept->CarriedLoadout.PrimaryClass->GetName().Contains(TEXT("Vandal")), TEXT("보관: 구매 단계에 나가면 밴달을 남김"));
				Expect(Kept && Kept->GetRoundPurchases().Num() == 1, TEXT("보관: 이번 라운드 구매(되팔기용)"));
				Expect(GameState->PlayerArray.Num() == 1, TEXT("보관 기록은 점수판 목록 밖"));
				Expect(GameMode->FindAbandonedPawn(NameA()) != nullptr, TEXT("구매 단계에 나가면 캐릭터가 그 자리에 남음(8-1)"));
				Step = 4;
				return false;
			}

			case 4:
			{
				// A가 구매 단계 안에 돌아온다.
				if (!StateA || !CharacterA || !CharacterA->IsAlive())
				{
					return false;
				}
				const FSnapshot Now1 = Snapshot(*StateA);
				Test->AddInfo(FString::Printf(TEXT("RECON Server: A back round=%d phase=%d credits=%d team=%d deaths=%d ult=%d agent=%s purchases=%d primary=%s"), Round, static_cast<int32>(Phase),
					Now1.Credits, static_cast<int32>(Now1.Team), Now1.Deaths, Now1.Ult, *Now1.Agent, StateA->GetRoundPurchases().Num(), *PrimaryName(CharacterA)));
				Expect(Round == 2 && Phase == EValorRoundPhase::BuyPhase, TEXT("A가 2라운드 구매 단계에 돌아옴"));
				ExpectSame(Saved1, Now1, true);
				Expect(StateA->GetRoundPurchases().Num() == 1, TEXT("복구: 이번 라운드 구매(되팔기 가능)"));
				Expect(HasVandal(CharacterA), TEXT("복구: 밴달을 들고 스폰"));
				Expect(GameMode->GetDisconnectedPlayerCount() == 0, TEXT("복구하면 보관 기록을 지움"));
				GameMode->DebugSkipPhase();
				Step = 5;
				return false;
			}

			case 5:
				// 2라운드 교전: 나갈 때의 값을 적어 둔다.
				if (Phase != EValorRoundPhase::Combat || !StateA)
				{
					return false;
				}
				Saved2 = Snapshot(*StateA);
				Step = 6;
				return false;

			case 6:
			{
				// A가 교전 중에 나간다 → 캐릭터가 남아(8-1) 바로 전멸은 아니다. 서버가 남은 캐릭터를 죽이면 A 팀 전멸, B 승.
				// 그 사망은 A의 보관 기록에 적히고, 진 팀 보상도 보관 기록에 들어간다.
				if (StateA)
				{
					Saved2 = Snapshot(*StateA);
					return false;
				}
				if (Phase == EValorRoundPhase::Combat)
				{
					AValorCharacter* Body = GameMode->FindAbandonedPawn(NameA());
					if (Body && Body->IsAlive() && !bKilledBody)
					{
						Expect(Body->GetAbandonedTeam() == Saved2.Team, TEXT("남은 캐릭터의 팀"));
						Body->KillByEnvironment(nullptr);
						bKilledBody = true;
						Test->AddInfo(TEXT("RECON Server: A left in combat, body stayed; killed it"));
					}
					return false;
				}
				if (Phase != EValorRoundPhase::RoundEnd)
				{
					return false;
				}
				const AValorPlayerState* Kept = GameMode->FindDisconnectedPlayer(NameA());
				Expect(bKilledBody, TEXT("교전 중에 나간 A의 캐릭터가 남아 있었음"));
				Expect(Kept && Kept->GetDeaths() == Saved2.Deaths + 1, TEXT("남은 캐릭터의 사망이 보관 기록에 적힘"));
				if (Kept)
				{
					Saved2.Deaths = Kept->GetDeaths();
					Saved2.Ult = Kept->GetUltimatePoints();
				}
				const bool bAWon = GameState->GetLastRoundWinner() == Saved2.Team;
				ExpectedCredits = ValorMatchRules::ClampCredits(Saved2.Credits + ValorMatchRules::ComputeRoundReward(bAWon, bAWon ? 0 : 2));
				Test->AddInfo(FString::Printf(TEXT("RECON Server: A left in combat, round %d winner=%d score=%d:%d kept credits=%d expected=%d loadout=%d"), Round,
					static_cast<int32>(GameState->GetLastRoundWinner()), GameState->GetTeamScore(EValorTeam::TeamA), GameState->GetTeamScore(EValorTeam::TeamB), Kept ? Kept->GetCredits() : -1,
					ExpectedCredits, Kept && Kept->CarriedLoadout.bValid ? 1 : 0));
				Expect(!bAWon, TEXT("A가 나가 A 팀 전멸 → B 승"));
				Expect(Kept && Kept->GetCredits() == ExpectedCredits, TEXT("나가 있는 동안 라운드 보상(2연패 2400)을 받음"));
				Expect(Kept && !Kept->CarriedLoadout.bValid, TEXT("교전 중에 나가면 장비 없음"));
				Step = 7;
				return false;
			}

			case 7:
			{
				// 3라운드 구매 단계에 돌아온다.
				if (!StateA || !CharacterA || !CharacterA->IsAlive())
				{
					return false;
				}
				const FSnapshot Now2 = Snapshot(*StateA);
				Test->AddInfo(FString::Printf(TEXT("RECON Server: A back round=%d phase=%d credits=%d (expected %d) team=%d deaths=%d ult=%d agent=%s primary=%s"), Round,
					static_cast<int32>(Phase), Now2.Credits, ExpectedCredits, static_cast<int32>(Now2.Team), Now2.Deaths, Now2.Ult, *Now2.Agent, *PrimaryName(CharacterA)));
				Expect(Round == 3, TEXT("A가 3라운드에 돌아옴"));
				ExpectSame(Saved2, Now2, false);
				Expect(Now2.Credits == ExpectedCredits, TEXT("복구: 크레딧 = 나갈 때 + 라운드 보상"));
				Expect(!HasVandal(CharacterA), TEXT("교전 중에 나갔으니 밴달 없음"));
				Step = 8;
				return false;
			}

			case 8:
				return Humans == 0;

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
			const AValorPlayerState* MyState = Controller->GetPlayerState<AValorPlayerState>();
			const AValorCharacter* Me = Cast<AValorCharacter>(Controller->GetPawn());
			const EValorRoundPhase Phase = GameState ? GameState->GetRoundPhase() : EValorRoundPhase::WaitingToStart;
			const int32 Round = GameState ? GameState->GetRoundNumber() : 0;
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
				// 2라운드 구매 단계, 서버가 사 준 밴달이 보이면 기록하고 나간다.
				if (Round != 2 || Phase != EValorRoundPhase::BuyPhase || !MyState || !HasVandal(Me) || MyState->GetUltimatePoints() != 2)
				{
					return false;
				}
				Saved1 = Snapshot(*MyState);
				Test->AddInfo(FString::Printf(TEXT("RECON ClientA leaving in buy phase: credits=%d deaths=%d ult=%d agent=%s"), Saved1.Credits, Saved1.Deaths, Saved1.Ult, *Saved1.Agent));
				Session->ReturnToMainMenu();
				Step = 2;
				WaitUntil = Now + 1.0;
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
			{
				// 다시 들어와 내 기록이 그대로인지 본다(복제된 값).
				if (!Join.Update(World, Role) || !MyState || !Me)
				{
					return false;
				}
				// 무기 복제는 캐릭터보다 조금 늦을 수 있어 3초까지 기다린다.
				if (BackSince <= 0.0)
				{
					BackSince = Now;
				}
				if (!HasVandal(Me) && Now - BackSince < 3.0)
				{
					return false;
				}
				const FSnapshot Now1 = Snapshot(*MyState);
				Test->AddInfo(FString::Printf(TEXT("RECON ClientA back: round=%d phase=%d credits=%d deaths=%d ult=%d agent=%s primary=%s"), Round, static_cast<int32>(Phase), Now1.Credits,
					Now1.Deaths, Now1.Ult, *Now1.Agent, *PrimaryName(Me)));
				ExpectSame(Saved1, Now1, true);
				Expect(HasVandal(Me), TEXT("내 화면: 밴달을 들고 있음"));
				RejoinTime = Now;
				Step = 4;
				return false;
			}

			case 4:
				// 2라운드 교전이 시작되면 나간다. 서버가 되돌린 이름(NetA)을 BeginPlay가 설정 이름으로 한 번 덮으므로,
				// 다시 NetA로 돌아온 뒤에 나간다(서버가 이름으로 보관 기록을 찾는다).
				if (Phase != EValorRoundPhase::Combat || Now - RejoinTime < 2.0 || !Join.Update(World, Role))
				{
					return false;
				}
				Test->AddInfo(TEXT("RECON ClientA leaving in combat"));
				Session->ReturnToMainMenu();
				Step = 5;
				WaitUntil = Now + 3.0;
				return false;

			case 5:
				if (!Controller->IsInMainMenu())
				{
					return false;
				}
				Join = FClientJoin();
				Step = 6;
				return false;

			case 6:
				if (!Join.Update(World, Role) || !MyState || !Me)
				{
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("RECON ClientA back again: round=%d phase=%d credits=%d deaths=%d ult=%d primary=%s"), Round, static_cast<int32>(Phase),
					MyState->GetCredits(), MyState->GetDeaths(), MyState->GetUltimatePoints(), *PrimaryName(Me)));
				// 교전 중에 나간 뒤 남은 캐릭터를 서버가 죽였으므로(8-1) 사망이 하나 늘었다.
				Expect(MyState->GetDeaths() == Saved1.Deaths + 1 && MyState->GetTeam() == Saved1.Team, TEXT("두 번째 복구: 팀 그대로, 남은 캐릭터의 사망 +1"));
				Session->ReturnToMainMenu();
				Step = 7;
				return false;

			case 7:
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
			{
				// A가 두 번 나갔다 돌아오는 것을 본다(내 점수판 목록). 두 번째로 돌아오면 나간다.
				// 이름이 아니라 사람 수로 센다(돌아온 A의 이름은 잠깐 설정 이름이었다가 NetA로 바뀐다).
				const AValorCharacter* A = FindCharacter(World, NameA());
				const bool bAPresent = CountHumans(World) >= 2;
				if (bWasAPresent != bAPresent)
				{
					FString Names;
					if (const AGameStateBase* BaseState = World.GetGameState())
					{
						for (const APlayerState* Other : BaseState->PlayerArray)
						{
							Names += Other ? Other->GetPlayerName() + TEXT(" ") : FString(TEXT("null "));
						}
					}
					Test->AddInfo(FString::Printf(TEXT("RECON ClientB: A %s (humans=%d, players=%s) t=%.2f"), bAPresent ? TEXT("present") : TEXT("absent"), CountHumans(World), *Names, FPlatformTime::Seconds()));
				}
				if (bWasAPresent && !bAPresent)
				{
					++AbsenceCount;
				}
				bWasAPresent = bAPresent;
				// 나가 있는 동안 점수판 복제 목록(7-7)에 A가 팀·사망 기록과 함께 보여야 한다.
				const AValorGameState* ValorState = World.GetGameState<AValorGameState>();
				if (!bAPresent && ValorState && DisconnectedRowSeen < AbsenceCount)
				{
					for (const FValorDisconnectedPlayerView& Row : ValorState->GetDisconnectedPlayers())
					{
						if (Row.PlayerName == NameA() && Row.Team != EValorTeam::None)
						{
							++DisconnectedRowSeen;
							Test->AddInfo(FString::Printf(TEXT("RECON ClientB: scoreboard DISCONNECTED row for A (team=%d deaths=%d credits=%d)"), static_cast<int32>(Row.Team), Row.Deaths, Row.Credits));
						}
					}
				}
				if (AbsenceCount < 2 || !A || !A->IsAlive())
				{
					return false;
				}
				const AValorPlayerState* StateA = FindPlayerState<AValorPlayerState>(World, NameA());
				Test->AddInfo(FString::Printf(TEXT("RECON ClientB sees A back: deaths=%d team=%d"), StateA ? StateA->GetDeaths() : -1, StateA ? static_cast<int32>(StateA->GetTeam()) : -1));
				Expect(StateA && StateA->GetDeaths() == 2, TEXT("B 화면: 돌아온 A의 사망 기록(1라운드 + 남은 캐릭터)"));
				Expect(DisconnectedRowSeen == 2, TEXT("B 점수판: A가 나갈 때마다 DISCONNECTED 줄"));
				Expect(ValorState && ValorState->GetDisconnectedPlayers().IsEmpty(), TEXT("B 점수판: 돌아온 A의 DISCONNECTED 줄이 없어짐"));
				Session->ReturnToMainMenu();
				Step = 2;
				return false;
			}

			case 2:
				return Controller->IsInMainMenu();

			default:
				return true;
			}
		}

		struct FSnapshot
		{
			int32 Credits = 0;
			int32 Kills = 0;
			int32 Deaths = 0;
			int32 Ult = 0;
			EValorTeam Team = EValorTeam::None;
			FString Agent;
			bool bAgentLocked = false;
		};

		static FSnapshot Snapshot(const AValorPlayerState& PlayerState)
		{
			FSnapshot Result;
			Result.Credits = PlayerState.GetCredits();
			Result.Kills = PlayerState.GetKills();
			Result.Deaths = PlayerState.GetDeaths();
			Result.Ult = PlayerState.GetUltimatePoints();
			Result.Team = PlayerState.GetTeam();
			Result.Agent = PlayerState.GetAgentClass() ? PlayerState.GetAgentClass()->GetName() : FString(TEXT("none"));
			Result.bAgentLocked = PlayerState.IsAgentLocked();
			return Result;
		}

		void ExpectSame(const FSnapshot& Before, const FSnapshot& After, bool bCheckCredits)
		{
			Expect(After.Team == Before.Team && After.Team != EValorTeam::None, TEXT("복구: 같은 팀"));
			Expect(After.Agent == Before.Agent && After.bAgentLocked, TEXT("복구: 같은 요원(확정)"));
			Expect(After.Kills == Before.Kills && After.Deaths == Before.Deaths && After.Deaths >= 1, TEXT("복구: 처치·사망 기록"));
			Expect(After.Ult == Before.Ult && After.Ult >= 2, TEXT("복구: 궁극기 포인트"));
			if (bCheckCredits)
			{
				Expect(After.Credits == Before.Credits, TEXT("복구: 크레딧"));
			}
		}

		void Expect(bool bCondition, const TCHAR* What)
		{
			if (!bCondition)
			{
				Test->AddError(FString::Printf(TEXT("RECON %s 실패: %s"), RoleName(Role), What));
			}
		}

		FAutomationTestBase* Test = nullptr;
		ERole Role = ERole::Server;
		FClientJoin Join;
		int32 Step = 0;
		double StartTime = -1.0;
		double WaitUntil = 0.0;
		FSnapshot Saved1;
		FSnapshot Saved2;
		int32 ExpectedCredits = 0;
		double RejoinTime = 0.0;
		double BackSince = 0.0;
		bool bKilledBody = false;
		bool bWasAPresent = false;
		int32 AbsenceCount = 0;
		// B 점수판의 DISCONNECTED 줄(7-7)에서 나가 있는 A를 본 횟수(나간 번마다 한 번).
		int32 DisconnectedRowSeen = 0;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorReconnectServerTool, "Valor.Tools.Reconnect.Server", EAutomationTestFlags::ServerContext | EAutomationTestFlags::ProductFilter)
bool FValorReconnectServerTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorReconnectTool::FValorReconnectCommand(this, ValorNetTool::ERole::Server));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorReconnectClientATool, "Valor.Tools.Reconnect.ClientA", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorReconnectClientATool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorReconnectTool::FValorReconnectCommand(this, ValorNetTool::ERole::ClientA));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorReconnectClientBTool, "Valor.Tools.Reconnect.ClientB", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorReconnectClientBTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorReconnectTool::FValorReconnectCommand(this, ValorNetTool::ERole::ClientB));
	return true;
}

#endif
