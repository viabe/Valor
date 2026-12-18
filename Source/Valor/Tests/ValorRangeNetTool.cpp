#include "Components/ValorCombatComponent.h"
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
#include "ValorRangeTypes.h"
#include "Weapons/ValorWeaponBase.h"
#include "World/ValorSpike.h"

#if WITH_DEV_AUTOMATION_TESTS

// =====================================================================================================
// 개발 도구: 사격장(8-6). 데디 서버 + 클라 A·B, URL ?Range=1?Bots=2.
//  1) 서버: 끝나지 않는 구매 단계(시간 없음), 사격장 표시, 스파이크 없음, 사람 둘은 A 팀, 봇 둘은 B 팀에 살아 있음.
//  2) A: 밴달을 산다 → 서버에서 크레딧이 다시 9000. 가장 가까운 봇 몸을 겨눠 쏜다(서버 판정, 실제 사격 경로) → 내 명중 기록이 는다(캡처).
//  3) 서버: 봇 하나를 죽이면 2초 뒤 다시 살아 있다. A를 죽이면 2초 뒤 A도 다시(밴달 없이 새로 시작).
//  4) A가 나가면 B도 나가고, 서버는 사람이 0명이 되면 끝.
// 로그는 RANGE로 시작한다. 캡처: Saved/RangeNet.
// 실행(Docs/NetTools.md):
//   Scripts/RunDediTool.sh RangeNet "/Game/Maps/ThridPersonExampleMap?Range=1?Bots=2"
// =====================================================================================================

namespace ValorRangeNetTool
{
	using namespace ValorNetTool;

	AValorCharacter* FindAliveBot(UWorld& World, const AActor* Near)
	{
		AValorCharacter* Best = nullptr;
		double BestDistSq = TNumericLimits<double>::Max();
		for (TActorIterator<AValorCharacter> It(&World); It; ++It)
		{
			const APlayerState* PlayerState = It->GetPlayerState();
			if (It->IsAlive() && PlayerState && PlayerState->IsABot())
			{
				const double DistSq = Near ? FVector::DistSquared(Near->GetActorLocation(), It->GetActorLocation()) : 0.0;
				if (DistSq < BestDistSq)
				{
					BestDistSq = DistSq;
					Best = *It;
				}
			}
		}
		return Best;
	}

	class FValorRangeNetCommand : public IAutomationLatentCommand
	{
	public:
		FValorRangeNetCommand(FAutomationTestBase* InTest, ERole InRole)
			: Test(InTest)
			, Role(InRole)
		{
			OutputDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RangeNet"));
			IFileManager::Get().MakeDirectory(*OutputDirectory, true);
		}

		virtual bool Update() override
		{
			const double Now = FPlatformTime::Seconds();
			if (StartTime < 0.0)
			{
				StartTime = Now;
			}
			if (Now - StartTime > 120.0)
			{
				Test->AddError(FString::Printf(TEXT("RANGE %s 120초 안에 끝나지 않았습니다(단계 %d)."), RoleName(Role), Step));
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
			const int32 Humans = CountHumans(World);
			AValorPlayerState* StateA = FindPlayerState<AValorPlayerState>(World, NameA());
			AValorPlayerState* StateB = FindPlayerState<AValorPlayerState>(World, NameB());
			switch (Step)
			{
			case 0:
			{
				// 1) 둘이 들어오고 사격장이 시작됨.
				if (GameState->GetRoundPhase() != EValorRoundPhase::BuyPhase || !StateA || !StateB || !FindCharacter(World, NameB()))
				{
					return false;
				}
				int32 AliveBotsOnB = 0;
				int32 Spikes = 0;
				for (TActorIterator<AValorCharacter> It(&World); It; ++It)
				{
					const AValorPlayerState* PlayerState = It->GetPlayerState<AValorPlayerState>();
					AliveBotsOnB += It->IsAlive() && PlayerState && PlayerState->IsABot() && PlayerState->GetTeam() == EValorTeam::TeamB ? 1 : 0;
				}
				for (TActorIterator<AValorSpike> It(&World); It; ++It)
				{
					++Spikes;
				}
				Test->AddInfo(FString::Printf(TEXT("RANGE Server start: range=%d timeLeft=%.1f round=%d teamA=%d/%d botsOnB=%d spikes=%d credits=%d"), GameState->IsPracticeRange() ? 1 : 0,
					GameState->GetPhaseTimeRemaining(), GameState->GetRoundNumber(), static_cast<int32>(StateA->GetTeam()), static_cast<int32>(StateB->GetTeam()), AliveBotsOnB, Spikes, StateA->GetCredits()));
				Expect(GameState->IsPracticeRange() && GameState->GetPhaseTimeRemaining() < 0.0f, TEXT("끝나지 않는 구매 단계(시간 없음)"));
				Expect(StateA->GetTeam() == EValorTeam::TeamA && StateB->GetTeam() == EValorTeam::TeamA, TEXT("사람은 모두 A 팀"));
				Expect(AliveBotsOnB == 2, TEXT("B 팀 봇 둘이 살아 있음"));
				Expect(Spikes == 0, TEXT("스파이크 없음"));
				Expect(StateA->GetCredits() == ValorRangeRules::Credits, TEXT("크레딧 9000"));
				Step = 1;
				return false;
			}

			case 1:
			{
				// 2) A가 밴달을 사면 크레딧이 다시 9000.
				const AValorCharacter* A = FindCharacter(World, NameA());
				const AValorWeaponBase* Primary = A && A->GetCombatComponent() ? A->GetCombatComponent()->GetWeaponInSlot(EValorWeaponSlot::Primary) : nullptr;
				if (!Primary)
				{
					return false;
				}
				if (BoughtAt < 0.0)
				{
					BoughtAt = Now;
					Test->AddInfo(FString::Printf(TEXT("RANGE Server: A bought %s, credits now %d"), *Primary->GetClass()->GetName(), StateA->GetCredits()));
					WaitUntil = Now + 1.0;
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("RANGE Server: credits after refill %d"), StateA->GetCredits()));
				Expect(StateA->GetCredits() == ValorRangeRules::Credits, TEXT("산 뒤 크레딧이 다시 9000"));
				Step = 2;
				return false;
			}

			case 2:
			{
				// A가 쏜 것이 끝나면(A 화면에 기록이 생긴 뒤 A가 표시) 봇을 죽인다. A의 첫 명중을 서버 로그로 기다리지 않고 4초 뒤에.
				if (Now - BoughtAt < 6.0)
				{
					return false;
				}
				AValorCharacter* Bot = FindAliveBot(World, nullptr);
				if (!Bot)
				{
					return false;
				}
				KilledBotName = Bot->GetPlayerState()->GetPlayerName();
				Bot->KillByEnvironment(nullptr);
				Test->AddInfo(FString::Printf(TEXT("RANGE Server: killed %s"), *KilledBotName));
				Step = 3;
				WaitUntil = Now + ValorRangeRules::RespawnSeconds + 0.6;
				return false;
			}

			case 3:
			{
				// 3) 봇이 다시 살아 있다. 이어서 A를 죽인다.
				const AValorCharacter* Bot = FindCharacter(World, *KilledBotName);
				Test->AddInfo(FString::Printf(TEXT("RANGE Server: %s alive again=%d"), *KilledBotName, Bot && Bot->IsAlive() ? 1 : 0));
				Expect(Bot && Bot->IsAlive(), TEXT("죽은 봇이 2초 뒤 다시"));
				if (AValorCharacter* A = FindCharacter(World, NameA()))
				{
					A->KillByEnvironment(nullptr);
				}
				Step = 4;
				WaitUntil = Now + ValorRangeRules::RespawnSeconds + 0.6;
				return false;
			}

			case 4:
			{
				const AValorCharacter* A = FindCharacter(World, NameA());
				const bool bHasPrimary = A && A->GetCombatComponent() && A->GetCombatComponent()->GetWeaponInSlot(EValorWeaponSlot::Primary);
				Test->AddInfo(FString::Printf(TEXT("RANGE Server: A alive again=%d primary=%d phase=%d"), A && A->IsAlive() ? 1 : 0, bHasPrimary ? 1 : 0, static_cast<int32>(GameState->GetRoundPhase())));
				Expect(A && A->IsAlive(), TEXT("죽은 A가 2초 뒤 다시"));
				Expect(GameState->GetRoundPhase() == EValorRoundPhase::BuyPhase, TEXT("죽어도 사격장은 그대로(라운드 끝 없음)"));
				Step = 5;
				return false;
			}

			case 5:
				// 4) 둘 다 나가면 끝.
				return Humans == 0;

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
			AValorCharacter* Me = Cast<AValorCharacter>(Controller->GetPawn());
			if (Role == ERole::ClientB)
			{
				// B: 사격장이 보이면 A가 나갈 때까지 함께 있다가 나간다.
				if (Step == 0)
				{
					if (!GameState || !GameState->IsPracticeRange() || GameState->GetRoundPhase() != EValorRoundPhase::BuyPhase)
					{
						return false;
					}
					Test->AddInfo(TEXT("RANGE ClientB: sees practice range"));
					Step = 1;
					return false;
				}
				if (Step == 1)
				{
					if (FindPlayerState(World, NameA()) || Now - StartTime < 15.0)
					{
						return false;
					}
					Session->ReturnToMainMenu();
					Step = 10;
					return false;
				}
				return Controller->IsInMainMenu();
			}

			switch (Step)
			{
			case 0:
			{
				// A: 사격장이 보이면 밴달을 산다.
				if (!GameState || !GameState->IsPracticeRange() || GameState->GetRoundPhase() != EValorRoundPhase::BuyPhase || !Me || !Me->IsAlive())
				{
					return false;
				}
				const FValorShopWeaponEntry* Entry = GameState->GetShopWeapons().FindByPredicate([](const FValorShopWeaponEntry& Candidate) { return Candidate.WeaponClass->GetName().StartsWith(TEXT("BP_Vandal")); });
				Expect(Entry != nullptr, TEXT("상점에 밴달"));
				if (!Entry)
				{
					return true;
				}
				Controller->ServerBuyWeapon(Entry->WeaponClass);
				Step = 1;
				return false;
			}

			case 1:
			{
				// 밴달을 들면 가장 가까운 봇의 몸을 겨눠 한 발씩 쏜다(맞을 때까지, 최대 8발).
				UValorCombatComponent* Combat = Me ? Me->GetCombatComponent() : nullptr;
				const AValorWeaponBase* Weapon = Combat ? Combat->GetEquippedWeapon() : nullptr;
				if (!Weapon || !Weapon->GetClass()->GetName().StartsWith(TEXT("BP_Vandal")) || !Combat->IsEquipReady())
				{
					return false;
				}
				if (Controller->GetRangeStats().Hits > 0)
				{
					Test->AddInfo(FString::Printf(TEXT("RANGE ClientA: after %d shots: %s | %s"), Shots, *Controller->GetRangeStats().FormatSummary(), *Controller->GetRangeStats().FormatLast()));
					Step = 2;
					WaitUntil = Now + 0.4;
					return false;
				}
				if (Shots >= 8)
				{
					Expect(false, TEXT("8발 안에 봇을 맞힘"));
					Step = 2;
					return false;
				}
				AValorCharacter* Bot = FindAliveBot(World, Me);
				if (!Bot)
				{
					return false;
				}
				FVector Eye;
				FRotator Unused;
				Me->GetActorEyesViewPoint(Eye, Unused);
				Controller->SetControlRotation(((Bot->GetActorLocation() + FVector(0.0f, 0.0f, 20.0f)) - Eye).Rotation());
				if (Now - LastShotTime < 0.6)
				{
					return false;
				}
				Me->HandleFireInputPressed();
				Me->HandleFireInputReleased();
				LastShotTime = Now;
				++Shots;
				return false;
			}

			case 2:
				FScreenshotRequest::RequestScreenshot(OutputDirectory / TEXT("ClientA_Range.png"), true, false);
				Step = 3;
				return false;

			case 3:
				// 서버가 나를 죽였다가 다시 세우면(죽은 걸 본 뒤 살아 있는 새 캐릭터) 나간다.
				if (Me && !Me->IsAlive())
				{
					if (!bSawDeath)
					{
						bSawDeath = true;
						DeathTime = Now;
					}
					return false;
				}
				if (!bSawDeath || !Me || !Me->IsAlive())
				{
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("RANGE ClientA: respawned %.1f s after death seen"), Now - DeathTime));
				Expect(Now - DeathTime > ValorRangeRules::RespawnSeconds - 0.5 && Now - DeathTime < ValorRangeRules::RespawnSeconds + 1.5, TEXT("2초쯤 뒤 다시 시작"));
				// 서버가 다시 선 나를 확인할 시간을 준 뒤 나간다.
				Step = 4;
				WaitUntil = Now + 2.0;
				return false;

			case 4:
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
				Test->AddError(FString::Printf(TEXT("RANGE %s 실패: %s"), RoleName(Role), What));
			}
		}

		FAutomationTestBase* Test = nullptr;
		ERole Role = ERole::Server;
		FClientJoin Join;
		FString OutputDirectory;
		FString KilledBotName;
		int32 Step = 0;
		int32 Shots = 0;
		double StartTime = -1.0;
		double WaitUntil = 0.0;
		double BoughtAt = -1.0;
		double LastShotTime = -10.0;
		double DeathTime = 0.0;
		bool bSawDeath = false;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorRangeNetServerTool, "Valor.Tools.RangeNet.Server", EAutomationTestFlags::ServerContext | EAutomationTestFlags::ProductFilter)
bool FValorRangeNetServerTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorRangeNetTool::FValorRangeNetCommand(this, ValorNetTool::ERole::Server));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorRangeNetClientATool, "Valor.Tools.RangeNet.ClientA", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorRangeNetClientATool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorRangeNetTool::FValorRangeNetCommand(this, ValorNetTool::ERole::ClientA));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorRangeNetClientBTool, "Valor.Tools.RangeNet.ClientB", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorRangeNetClientBTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorRangeNetTool::FValorRangeNetCommand(this, ValorNetTool::ERole::ClientB));
	return true;
}

#endif
