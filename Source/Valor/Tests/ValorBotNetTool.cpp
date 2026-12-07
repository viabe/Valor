#include "AbilitySystem/Attributes/ValorCombatAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Components/ValorCombatComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Player/ValorBotController.h"
#include "Player/ValorPlayerState.h"
#include "ValorCharacter.h"
#include "ValorGameState.h"
#include "ValorMatchGameMode.h"
#include "Weapons/ValorWeaponBase.h"

#if WITH_DEV_AUTOMATION_TESTS

// =====================================================================================================
// 개발 도구: 연습용 봇을 데디 서버 + 클라 1로 확인(봇은 서버에만 있고, 클라에는 보통 캐릭터처럼 복제된다).
//  서버(Server, -server): ?BotMode=Fight?BotSkill=Hard(URL 옵션 확인). 사람이 들어오면 적 봇 1을 넣고 크레딧 9000을 준다.
//    사람이 죽으면(또는 60초) 결과를 남기고 접속을 닫는다(ShutdownWorldNetDriver → 클라가 바로 안다).
//  클라(Client): 아무 입력도 하지 않고 서 있는다. 교전이 시작되면 봇이 보여야 하고(복제), 소총을 들고 있어야 하고,
//    나를 맞힐 때 클라 화면의 봇 조준(복제된 회전)이 나를 향해야 하고, 결국 나는 죽는다(봇 처치 1).
//  로그는 BOTNET으로 시작한다. 포트 7790(다른 데디 도구 7777과 겹치지 않게).
// 실행(scratchpad run_botnet.sh): 서버 → 15초 뒤 클라.
//   UnrealEditor.exe Valor.uproject "/Game/Maps/ThridPersonExampleMap?game=Match?Lobby=1?MinPlayers=1?LobbyCountdown=2?SelectTime=1?BuyTime=3?RoundTime=30?BotMode=Fight?BotSkill=Hard"
//     -server -port=7790 -ExecCmds="Automation RunTests Valor.Tools.BotNet.Server; Quit"
//   UnrealEditor.exe Valor.uproject 127.0.0.1:7790 -game -ExecCmds="Automation RunTests Valor.Tools.BotNet.Client; Quit"
// =====================================================================================================

namespace ValorBotNetTool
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

	float GetHealth(const AValorCharacter* Character)
	{
		const UAbilitySystemComponent* AbilitySystem = Character ? Character->GetAbilitySystemComponent() : nullptr;
		return AbilitySystem ? AbilitySystem->GetNumericAttribute(UValorCombatAttributeSet::GetHealthAttribute()) : -1.0f;
	}

	class FServerCommand : public IAutomationLatentCommand
	{
	public:
		explicit FServerCommand(FAutomationTestBase* InTest) : Test(InTest) {}

		virtual bool Update() override
		{
			const double Now = FPlatformTime::Seconds();
			if (StartTime < 0.0)
			{
				StartTime = Now;
			}
			UWorld* World = FindGameWorld();
			AValorMatchGameMode* GameMode = World ? World->GetAuthGameMode<AValorMatchGameMode>() : nullptr;
			AValorGameState* GameState = World ? World->GetGameState<AValorGameState>() : nullptr;
			if (!GameMode || !GameState)
			{
				return Now - StartTime > 120.0;
			}

			AValorPlayerState* Human = nullptr;
			for (APlayerState* PlayerState : GameState->PlayerArray)
			{
				if (PlayerState && !PlayerState->IsABot())
				{
					Human = Cast<AValorPlayerState>(PlayerState);
				}
			}

			if (!Bot.IsValid())
			{
				if (!Human)
				{
					if (Now - StartTime > 120.0)
					{
						Test->AddError(TEXT("BOTNET 서버: 2분 동안 아무도 들어오지 않았습니다."));
						return true;
					}
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("BOTNET server: url mode=%s skill=%s"), ValorBotRules::BehaviorName(GameMode->GetBotBehavior()), ValorBotRules::SkillName(GameMode->GetBotSkill())));
				Expect(GameMode->GetBotBehavior() == EValorBotBehavior::Fight && GameMode->GetBotSkill() == EValorBotSkill::Hard, TEXT("URL ?BotMode=Fight?BotSkill=Hard"));
				GameMode->AddBot(EValorTeam::None);
				for (TActorIterator<AValorBotController> It(World); It; ++It)
				{
					Bot = *It;
				}
				if (!Bot.IsValid())
				{
					Test->AddError(TEXT("BOTNET 서버: 봇이 추가되지 않았습니다."));
					return true;
				}
				HumanState = Human;
				JoinTime = Now;
				return false;
			}

			// 구매 단계가 오면 크레딧을 준다(경제 초기화 라운드는 시작할 때 크레딧을 덮어쓰므로 단계 안에서). 봇은 구매 단계 동안 계속 상점을 본다.
			AValorPlayerState* BotState = Bot->GetPlayerState<AValorPlayerState>();
			if (GameState->IsBuyPhase() && !bGaveCredits && BotState)
			{
				BotState->SetCredits(9000);
				bGaveCredits = true;
			}

			const bool bHumanDied = HumanState.IsValid() && HumanState->GetDeaths() > 0;
			if (CloseAt < 0.0 && !bHumanDied && Now - JoinTime < 60.0 && HumanState.IsValid())
			{
				return false;
			}

			// 결과는 한 번만 기록하고, 클라가 확인할 시간을 조금 준 뒤 닫는다.
			if (CloseAt < 0.0)
			{
				CloseAt = Now + 3.0;
				Test->AddInfo(FString::Printf(TEXT("BOTNET server: humanDeaths=%d botKills=%d presses=%d round=%d"),
					HumanState.IsValid() ? HumanState->GetDeaths() : -1, BotState ? BotState->GetKills() : -1, Bot->GetTriggerPressCount(), GameState->GetRoundNumber()));
				Expect(bHumanDied && BotState && BotState->GetKills() >= 1, TEXT("봇이 사람을 처치했다"));
			}
			if (Now < CloseAt)
			{
				return false;
			}
			GEngine->ShutdownWorldNetDriver(World);
			return true;
		}

	private:
		void Expect(bool bCondition, const TCHAR* What)
		{
			if (!bCondition)
			{
				Test->AddError(FString::Printf(TEXT("BOTNET 서버 실패: %s"), What));
			}
		}

		FAutomationTestBase* Test = nullptr;
		double StartTime = -1.0;
		double JoinTime = 0.0;
		double CloseAt = -1.0;
		bool bGaveCredits = false;
		TWeakObjectPtr<AValorBotController> Bot;
		TWeakObjectPtr<AValorPlayerState> HumanState;
	};

	class FClientCommand : public IAutomationLatentCommand
	{
	public:
		explicit FClientCommand(FAutomationTestBase* InTest) : Test(InTest) {}

		virtual bool Update() override
		{
			const double Now = FPlatformTime::Seconds();
			if (StartTime < 0.0)
			{
				StartTime = Now;
			}
			if (Now - StartTime > 120.0)
			{
				Test->AddError(FString::Printf(TEXT("BOTNET 클라: 2분 안에 끝나지 않았습니다(단계 %d)."), Step));
				return true;
			}

			UWorld* World = FindGameWorld();
			if (!World || World->GetNetMode() != NM_Client)
			{
				return false;
			}
			AValorGameState* GameState = World->GetGameState<AValorGameState>();
			APlayerController* Controller = GEngine->GetFirstLocalPlayerController(World);
			AValorPlayerState* MyState = Controller ? Controller->GetPlayerState<AValorPlayerState>() : nullptr;
			if (!GameState || !MyState)
			{
				return false;
			}
			AValorCharacter* Me = Cast<AValorCharacter>(Controller->GetPawn());
			if (Me && Me->IsAlive())
			{
				LastMe = Me;
			}

			if (Step == 0)
			{
				if (!Me || (GameState->GetRoundPhase() != EValorRoundPhase::Combat))
				{
					return false;
				}
				Step = 1;
				MyHealth = GetHealth(Me);
			}

			// 봇 찾기(나 아닌 캐릭터, PlayerState가 봇).
			AValorCharacter* BotCharacter = nullptr;
			for (TActorIterator<AValorCharacter> It(World); It; ++It)
			{
				const APlayerState* PlayerState = It->GetPlayerState();
				if (*It != LastMe.Get() && PlayerState && PlayerState->IsABot() && It->IsAlive())
				{
					BotCharacter = *It;
				}
			}
			if (BotCharacter)
			{
				bSawBot = true;
				const UValorCombatComponent* Combat = BotCharacter->GetCombatComponent();
				if (const AValorWeaponBase* Weapon = Combat ? Combat->GetEquippedWeapon() : nullptr)
				{
					BotWeaponName = Weapon->GetName();
				}
			}

			// 처음 맞은 순간 클라 화면의 봇 조준이 나를 향했나(복제된 요 + 원격 피치).
			AValorCharacter* MeForAim = LastMe.Get();
			const float Health = GetHealth(MeForAim);
			if (MeForAim && BotCharacter && HitAimErrorDegrees < 0.0f && Health >= 0.0f && Health < MyHealth - KINDA_SMALL_NUMBER)
			{
				const FVector ToMe = (MeForAim->GetActorLocation() - BotCharacter->GetPawnViewLocation()).GetSafeNormal();
				const FVector BotAim = BotCharacter->GetBaseAimRotation().Vector();
				HitAimErrorDegrees = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(ToMe | BotAim, -1.0f, 1.0f)));
				HitYawErrorDegrees = FMath::Abs(FRotator::NormalizeAxis(ToMe.Rotation().Yaw - BotCharacter->GetActorRotation().Yaw));
			}

			const bool bDead = MyState->GetDeaths() > 0;
			if (!bDead)
			{
				return false;
			}
			if (DeathSeenAt < 0.0)
			{
				DeathSeenAt = Now;
			}
			// 봇 처치 수가 복제될 시간.
			const APlayerState* BotState = nullptr;
			for (APlayerState* PlayerState : GameState->PlayerArray)
			{
				if (PlayerState && PlayerState->IsABot())
				{
					BotState = PlayerState;
				}
			}
			const AValorPlayerState* ValorBotState = Cast<AValorPlayerState>(BotState);
			if ((!ValorBotState || ValorBotState->GetKills() < 1) && Now - DeathSeenAt < 2.0)
			{
				return false;
			}

			Test->AddInfo(FString::Printf(TEXT("BOTNET client: sawBot=%d botWeapon=%s hitAimErr=%.1f° hitYawErr=%.1f° deaths=%d botKills=%d"),
				bSawBot ? 1 : 0, *BotWeaponName, HitAimErrorDegrees, HitYawErrorDegrees, MyState->GetDeaths(), ValorBotState ? ValorBotState->GetKills() : -1));
			Expect(bSawBot, TEXT("봇 캐릭터가 클라에 복제된다"));
			Expect(BotWeaponName.Contains(TEXT("Vandal")) || BotWeaponName.Contains(TEXT("Phantom")), TEXT("봇이 산 소총을 들고 있다(복제)"));
			Expect(HitAimErrorDegrees >= 0.0f && HitAimErrorDegrees < 10.0f, TEXT("맞을 때 클라에서 본 봇 조준이 나를 향한다(10° 안)"));
			Expect(ValorBotState && ValorBotState->GetKills() >= 1, TEXT("봇 처치 1이 클라에 복제된다"));
			return true;
		}

	private:
		void Expect(bool bCondition, const TCHAR* What)
		{
			if (!bCondition)
			{
				Test->AddError(FString::Printf(TEXT("BOTNET 클라 실패: %s"), What));
			}
		}

		FAutomationTestBase* Test = nullptr;
		int32 Step = 0;
		double StartTime = -1.0;
		double DeathSeenAt = -1.0;
		float MyHealth = 100.0f;
		bool bSawBot = false;
		FString BotWeaponName;
		float HitAimErrorDegrees = -1.0f;
		float HitYawErrorDegrees = -1.0f;
		TWeakObjectPtr<AValorCharacter> LastMe;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorBotNetServerTool, "Valor.Tools.BotNet.Server", EAutomationTestFlags::ServerContext | EAutomationTestFlags::ProductFilter)
bool FValorBotNetServerTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorBotNetTool::FServerCommand(this));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorBotNetClientTool, "Valor.Tools.BotNet.Client", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorBotNetClientTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorBotNetTool::FClientCommand(this));
	return true;
}

#endif
