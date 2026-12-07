#include "AbilitySystem/Attributes/ValorCombatAttributeSet.h"
#include "AbilitySystem/Effects/ValorDamageGameplayEffect.h"
#include "AbilitySystem/ValorDamageTypes.h"
#include "AbilitySystem/ValorGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Components/ValorCombatComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Player/ValorBotController.h"
#include "Player/ValorPlayerController.h"
#include "Player/ValorPlayerState.h"
#include "ValorCharacter.h"
#include "ValorGameState.h"
#include "Weapons/ValorWeaponBase.h"
#include "World/ValorSmokeCloud.h"

#if WITH_DEV_AUTOMATION_TESTS

// =====================================================================================================
// 개발 도구: 연습용 봇(6-6) 확인. 혼자 + 적 봇 1(Fight, Hard), 단독 실행 = 서버 권한(봇은 원래 서버에만 있으므로 데디와 같은 경로).
//  1) 구매: 봇 크레딧 9000 → 구매 단계에 소총 + 중형 실드를 사고 총을 든다.
//  2) 교전: 봇을 내 앞 12m에 세운다. 연막을 사이에 두고 나를 보게 함 → 못 본다(표적 없음, 안 쏨). 그동안 좌우 무빙.
//  3) 연막 치우고 등을 돌림 → 시야 밖이라 못 본다. 4) 내가 봇에 피해 5 → 돌아보고 반응 시간 뒤 쏜다 → 내가 죽는다(봇 처치 1).
//  5) 다음 라운드 Hunt: 구매 단계엔 스폰에 있다가, 교전이 되면 나에게 걸어온다(거리가 줄거나 나를 표적으로 잡는다).
//  로그는 BOT으로 시작한다.
// 실행:
//   UnrealEditor.exe Valor.uproject "/Game/Maps/ThridPersonExampleMap?game=Match?PreMatchTime=2?SelectTime=1?BuyTime=3?RoundTime=40?RoundEndTime=2"
//     -game -windowed -ResX=1280 -ResY=720 -dpcvars=r.Shadow.Virtual.Enable=0,r.DynamicGlobalIlluminationMethod=0 -ExecCmds="Automation RunTests Valor.Tools.BotFlow; Quit"
// =====================================================================================================

namespace ValorBotFlowTool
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

	void ApplyTestDamage(AValorCharacter& Source, AValorCharacter& Target, float Damage)
	{
		UAbilitySystemComponent* SourceAbilitySystem = Source.GetAbilitySystemComponent();
		UAbilitySystemComponent* TargetAbilitySystem = Target.GetAbilitySystemComponent();
		if (!SourceAbilitySystem || !TargetAbilitySystem)
		{
			return;
		}
		FGameplayEffectContextHandle Context = SourceAbilitySystem->MakeEffectContext();
		Context.AddInstigator(&Source, &Source);
		Context.AddOrigin(Source.GetActorLocation());
		const FGameplayEffectSpecHandle Spec = SourceAbilitySystem->MakeOutgoingSpec(UValorDamageGameplayEffect::StaticClass(), 1.0f, Context);
		if (!Spec.IsValid())
		{
			return;
		}
		Spec.Data->SetSetByCallerMagnitude(ValorGameplayTags::SetByCaller_Damage, Damage);
		Spec.Data->AddDynamicAssetTag(ValorDamage::HitZoneToTag(EValorHitZone::Body));
		SourceAbilitySystem->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), TargetAbilitySystem);
	}

	float GetAttribute(const AValorCharacter* Character, const FGameplayAttribute& Attribute)
	{
		const UAbilitySystemComponent* AbilitySystem = Character ? Character->GetAbilitySystemComponent() : nullptr;
		return AbilitySystem ? AbilitySystem->GetNumericAttribute(Attribute) : -1.0f;
	}

	class FValorBotFlowCommand : public IAutomationLatentCommand
	{
	public:
		explicit FValorBotFlowCommand(FAutomationTestBase* InTest)
			: Test(InTest)
		{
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
				Test->AddError(FString::Printf(TEXT("BOT 120초 안에 끝나지 않았습니다(단계 %d)."), Step));
				return true;
			}
			if (Now < WaitUntil)
			{
				return false;
			}

			UWorld* World = FindGameWorld();
			AValorGameState* GameState = World ? World->GetGameState<AValorGameState>() : nullptr;
			AValorPlayerController* Controller = World ? Cast<AValorPlayerController>(GEngine->GetFirstLocalPlayerController(World)) : nullptr;
			AValorPlayerState* MyState = Controller ? Controller->GetPlayerState<AValorPlayerState>() : nullptr;
			AValorCharacter* Me = Controller ? Cast<AValorCharacter>(Controller->GetPawn()) : nullptr;
			if (!GameState || !MyState)
			{
				return false;
			}
			AValorBotController* BotController = Bot.Get();
			AValorCharacter* BotCharacter = BotController ? Cast<AValorCharacter>(BotController->GetPawn()) : nullptr;

			switch (Step)
			{
			case 0:
				if (!Me || GameState->GetRoundPhase() != EValorRoundPhase::BuyPhase || GameState->GetRoundNumber() != 1)
				{
					return false;
				}
				Controller->ValorBotMode(TEXT("Fight"));
				Controller->ValorBotSkill(TEXT("Hard"));
				Controller->ValorAddBot(TEXT("B"));
				for (TActorIterator<AValorBotController> It(World); It; ++It)
				{
					Bot = *It;
				}
				if (!Bot.IsValid() || !Bot->GetPlayerState<AValorPlayerState>())
				{
					Test->AddError(TEXT("BOT 봇이 추가되지 않았습니다."));
					return true;
				}
				// 봇의 첫 생각(0.1초 뒤) 전에 돈을 준다 → 이번 구매 단계에 산다.
				Bot->GetPlayerState<AValorPlayerState>()->SetCredits(9000);
				Step = 1;
				Wait(0.8);
				return false;

			case 1:
			{
				const UValorCombatComponent* Combat = BotCharacter ? BotCharacter->GetCombatComponent() : nullptr;
				const AValorWeaponBase* Primary = Combat ? Combat->GetWeaponInSlot(EValorWeaponSlot::Primary) : nullptr;
				const FValorShopWeaponEntry* Entry = Primary ? GameState->FindShopWeapon(Primary->GetClass()) : nullptr;
				const float Shield = GetAttribute(BotCharacter, UValorCombatAttributeSet::GetShieldAttribute());
				Test->AddInfo(FString::Printf(TEXT("BOT buy: mode=%s skill=%s primary=%s equipped=%s shield=%.0f credits=%d"),
					ValorBotRules::BehaviorName(Bot->GetBehavior()), ValorBotRules::SkillName(Bot->GetSkill()),
					*GetNameSafe(Primary), *GetNameSafe(Combat ? Combat->GetEquippedWeapon() : nullptr), Shield,
					Bot->GetPlayerState<AValorPlayerState>()->GetCredits()));
				Expect(Bot->GetBehavior() == EValorBotBehavior::Fight && Bot->GetSkill() == EValorBotSkill::Hard, TEXT("콘솔 명령으로 Fight/Hard"));
				Expect(Entry && Entry->Category == EValorWeaponCategory::Rifle, TEXT("소총을 샀다"));
				Expect(Combat && Combat->GetEquippedWeapon() == Primary, TEXT("산 총을 들었다"));
				Expect(FMath::IsNearlyEqual(Shield, 50.0f), TEXT("중형 실드를 샀다"));
				Step = 2;
				return false;
			}

			case 2:
			{
				if (!Me || !BotCharacter || GameState->GetRoundPhase() != EValorRoundPhase::Combat)
				{
					return false;
				}
				// 내 앞 12m에 세우고 나를 보게 한다. 사이(6m)에 연막(반경 4.5m라 둘 다 연막 밖).
				const FVector Forward = FRotator(0.0f, Me->GetActorRotation().Yaw, 0.0f).Vector();
				const FVector BotLocation = Me->GetActorLocation() + (Forward * 1200.0f);
				BotCharacter->TeleportTo(BotLocation, (-Forward).Rotation());
				Bot->SetControlRotation((-Forward).Rotation());
				Bot->SetAnchor(BotLocation);
				// 교전 시작 프레임에 스폰에서 이미 나를 봤을 수 있다 → 상태를 비우고(같은 설정 다시 적용) 이후 방아쇠만 센다.
				Bot->SetBotConfig(Bot->GetBehavior(), Bot->GetSkill());
				BasePresses = Bot->GetTriggerPressCount();
				FActorSpawnParameters Params;
				Smoke = World->SpawnActor<AValorSmokeCloud_Canister>(AValorSmokeCloud_Canister::StaticClass(), Me->GetActorLocation() + (Forward * 600.0f), FRotator::ZeroRotator, Params);
				SmokeStartLocation = BotLocation;
				MaxStrafeDistance = 0.0f;
				Step = 3;
				WaitUntilWorld(World, 1.5);
				return false;
			}

			case 3:
				MaxStrafeDistance = FMath::Max(MaxStrafeDistance, static_cast<float>(FVector::Dist2D(BotCharacter->GetActorLocation(), SmokeStartLocation)));
				if (!WorldTimeReached(World))
				{
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("BOT smoke: target=%s presses=%d strafe=%.0fcm smoke=%s"),
					*GetNameSafe(Bot->GetCurrentTarget()), Presses(), MaxStrafeDistance, *GetNameSafe(Smoke.Get())));
				Expect(Smoke.IsValid(), TEXT("연막이 생겼다"));
				Expect(Bot->GetCurrentTarget() == nullptr && Presses() == 0, TEXT("연막 너머는 못 본다"));
				Expect(MaxStrafeDistance >= 50.0f, TEXT("좌우 무빙을 한다(50cm 이상)"));
				Expect(MaxStrafeDistance <= 600.0f, TEXT("기준점 근처에 머문다"));
				if (Smoke.IsValid())
				{
					Smoke->Destroy();
				}
				{
					// 등을 돌린다(시야 밖).
					const FVector Away = (BotCharacter->GetActorLocation() - Me->GetActorLocation()).GetSafeNormal2D();
					Bot->SetControlRotation(Away.Rotation());
				}
				Step = 4;
				WaitUntilWorld(World, 1.2);
				return false;

			case 4:
				if (!WorldTimeReached(World))
				{
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("BOT behind: target=%s presses=%d"), *GetNameSafe(Bot->GetCurrentTarget()), Presses()));
				Expect(Bot->GetCurrentTarget() == nullptr && Presses() == 0, TEXT("등 뒤(시야 밖)는 못 본다"));
				// 뒤에서 맞으면 돌아본다.
				ApplyTestDamage(*Me, *BotCharacter, 5.0f);
				AlertWorldTime = World->GetTimeSeconds();
				MyHealthBefore = GetAttribute(Me, UValorCombatAttributeSet::GetHealthAttribute());
				Step = 5;
				return false;

			case 5:
			{
				const double Elapsed = World->GetTimeSeconds() - AlertWorldTime;
				if (AcquireDelay < 0.0 && Bot->GetCurrentTarget() == Me)
				{
					AcquireDelay = Elapsed;
				}
				if (FirstPressDelay < 0.0 && Presses() > 0)
				{
					FirstPressDelay = Elapsed;
				}
				const bool bIAmDead = !Me || !Me->IsAlive();
				if (!bIAmDead && Elapsed < 8.0)
				{
					return false;
				}
				const AValorPlayerState* BotState = Bot->GetPlayerState<AValorPlayerState>();
				Test->AddInfo(FString::Printf(TEXT("BOT fight: acquire=%.2fs firstShot=%.2fs presses=%d myHealthBefore=%.0f dead=%d deaths=%d botKills=%d"),
					AcquireDelay, FirstPressDelay, Presses(), MyHealthBefore, bIAmDead ? 1 : 0,
					MyState->GetDeaths(), BotState ? BotState->GetKills() : -1));
				Expect(AcquireDelay >= 0.0 && AcquireDelay <= 1.0, TEXT("맞고 1초 안에 돌아보고 나를 잡는다"));
				Expect(FirstPressDelay >= 0.2, TEXT("첫 발은 반응 시간(Hard 0.22초) 뒤"));
				Expect(bIAmDead && MyState->GetDeaths() == 1 && BotState && BotState->GetKills() == 1, TEXT("봇이 쏴서 나를 처치했다"));
				Step = 6;
				return false;
			}

			case 6:
				// 다음 라운드(내 팀 전멸 → 라운드 종료 → 구매). Hunt로 바꾼다.
				if (GameState->GetRoundNumber() != 2 || GameState->GetRoundPhase() != EValorRoundPhase::BuyPhase || !Me || !BotCharacter)
				{
					return false;
				}
				Controller->ValorBotMode(TEXT("Hunt"));
				Step = 7;
				return false;

			case 7:
				if (GameState->GetRoundPhase() == EValorRoundPhase::BuyPhase)
				{
					BotBuyPhaseLocation = BotCharacter->GetActorLocation();
					return false;
				}
				if (GameState->GetRoundPhase() != EValorRoundPhase::Combat)
				{
					return false;
				}
				BuyPhaseDrift = FVector::Dist2D(BotBuyPhaseLocation, BotCharacter->GetActorLocation());
				{
					// 나를 봇 반대쪽 20m 뒤로 옮기고 봇의 상태를 비운다 → 봇이 걸어와야 만난다.
					const FVector Away = (Me->GetActorLocation() - BotCharacter->GetActorLocation()).GetSafeNormal2D();
					Me->TeleportTo(Me->GetActorLocation() + (Away * 2000.0f), Me->GetActorRotation());
					Bot->SetBotConfig(Bot->GetBehavior(), Bot->GetSkill());
				}
				Step = 75;
				return false;

			case 75:
				HuntStartDistance = FVector::Dist2D(BotCharacter->GetActorLocation(), Me->GetActorLocation());
				HuntMinDistance = HuntStartDistance;
				Step = 8;
				WaitUntilWorld(World, 4.0);
				return false;

			case 8:
			{
				// 4초 동안(내가 먼저 죽으면 그때까지) 봇이 얼마나 다가왔나.
				if (Me && BotCharacter && Me->IsAlive())
				{
					HuntMinDistance = FMath::Min(HuntMinDistance, static_cast<float>(FVector::Dist2D(BotCharacter->GetActorLocation(), Me->GetActorLocation())));
					if (!WorldTimeReached(World))
					{
						return false;
					}
				}
				Test->AddInfo(FString::Printf(TEXT("BOT hunt: mode=%s buyPhaseDrift=%.0fcm start=%.0f closest=%.0f target=%s myAlive=%d"),
					ValorBotRules::BehaviorName(Bot->GetBehavior()), BuyPhaseDrift, HuntStartDistance, HuntMinDistance,
					*GetNameSafe(Bot->GetCurrentTarget()), Me && Me->IsAlive() ? 1 : 0));
				Expect(Bot->GetBehavior() == EValorBotBehavior::Hunt, TEXT("콘솔 명령으로 Hunt"));
				Expect(BuyPhaseDrift < 100.0f, TEXT("구매 단계에는 스폰에 있다"));
				Expect(HuntMinDistance < HuntStartDistance - 300.0f, TEXT("교전이 되면 나에게 걸어온다(3m 이상)"));
				return true;
			}

			default:
				return true;
			}
		}

	private:
		void Expect(bool bCondition, const TCHAR* What)
		{
			if (!bCondition)
			{
				Test->AddError(FString::Printf(TEXT("BOT 실패: %s"), What));
			}
		}

		int32 Presses() const
		{
			return Bot.IsValid() ? Bot->GetTriggerPressCount() - BasePresses : 0;
		}

		void Wait(double Seconds)
		{
			WaitUntil = FPlatformTime::Seconds() + Seconds;
		}

		// 게임 시간 기준 대기(창 프레임이 느려도 봇이 산 시간만큼 기다린다).
		void WaitUntilWorld(const UWorld* World, double Seconds)
		{
			WorldWaitUntil = World->GetTimeSeconds() + Seconds;
		}

		bool WorldTimeReached(const UWorld* World) const
		{
			return World->GetTimeSeconds() >= WorldWaitUntil;
		}

		FAutomationTestBase* Test = nullptr;
		int32 Step = 0;
		double StartTime = -1.0;
		double WaitUntil = 0.0;
		double WorldWaitUntil = 0.0;
		TWeakObjectPtr<AValorBotController> Bot;
		TWeakObjectPtr<AActor> Smoke;
		FVector SmokeStartLocation = FVector::ZeroVector;
		float MaxStrafeDistance = 0.0f;
		double AlertWorldTime = 0.0;
		double AcquireDelay = -1.0;
		double FirstPressDelay = -1.0;
		float MyHealthBefore = 0.0f;
		FVector BotBuyPhaseLocation = FVector::ZeroVector;
		float BuyPhaseDrift = 0.0f;
		float HuntStartDistance = 0.0f;
		float HuntMinDistance = 0.0f;
		int32 BasePresses = 0;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorBotFlowTool, "Valor.Tools.BotFlow", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorBotFlowTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorBotFlowTool::FValorBotFlowCommand(this));
	return true;
}

#endif
