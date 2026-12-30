#include "AbilitySystem/Attributes/ValorCombatAttributeSet.h"
#include "AbilitySystem/ValorAgentTypes.h"
#include "Components/ValorCombatComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Player/ValorPlayerController.h"
#include "Player/ValorPlayerState.h"
#include "Tests/ValorNetToolCommon.h"
#include "ValorCharacter.h"
#include "ValorGameState.h"
#include "Weapons/ValorMeleeWeapon.h"
#include "Weapons/ValorWeaponBase.h"
#include "World/ValorSpike.h"
#include "World/ValorSpikeSite.h"

#if WITH_DEV_AUTOMATION_TESTS

// =====================================================================================================
// 개발 도구: 경기 모드 네트워크 확인(데디 서버 + 클라 A·B)
// 서버는 대기실(?Lobby=1?MinPlayers=2)로 띄워 두 클라가 모두 들어온 뒤 시작한다.
// 1라운드: 두 사람이 서로 다른 팀·서로 다른 스폰에 서는지, 교전 중 한 팀이 전멸하면 라운드가 끝나는지(전멸 승), 처치 200 + 승리 3000 /
//   패배 1900 보상이 맞는지 본다. 교전이 시작되면 서버가 B를 A 정면 1.3m에 세운다.
//   B는 실제 3 키로 칼을 꺼내 앞 베기(50)를 하고, 맞은 A가 등을 돌리면 등 뒤 찌르기(150)로 처치한다(칼 예측·서버 검증·되감기·뒤치기).
//   A는 클라라서 등을 돌린 방향이 이동 패킷으로 서버에 가고, 다시 B에게 복제된 뒤에야 B가 등 뒤로 판단한다.
// 2라운드: 스파이크를 가진 공격자를 서버가 지점 A로 옮기고, 공격자 클라가 실제 4 키로 설치한다(설치 보너스 300은 서버가 확인).
//   서버가 수비자를 스파이크 옆에 세우고, 수비자 클라가 4 키를 누르고 있어 해체한다. 해체 승(수비)을 확인한다.
// 반응 시간(B): 요원 선택 단계에 요원을 고르고 확정하며, 구매 단계에 실드를 사고 되판다. 서버 RPC를 보낸 뒤 결과(PlayerState 복제)가
//   클라에 보이기까지의 시간을 잰다(같은 PC라 네트워크 틱 몇 번이어야 한다).
// 로그는 MATCHNET으로 시작한다. 실행:
//   Scripts/RunDediTool.sh MatchNet "/Game/Maps/ThridPersonExampleMap?Lobby=1?MinPlayers=2?LobbyCountdown=3?SelectTime=8?BuyTime=6?RoundTime=40?RoundEndTime=4"
// =====================================================================================================

namespace ValorMatchNetTool
{
	using namespace ValorNetTool;

	class FValorMatchNetCommand : public IAutomationLatentCommand
	{
	public:
		FValorMatchNetCommand(FAutomationTestBase* InTest, ERole InRole)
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
			if (Now - StartTime > 200.0)
			{
				Test->AddError(FString::Printf(TEXT("MATCHNET %s 200초 안에 끝나지 않았습니다."), RoleName(Role)));
				return true;
			}

			UWorld* World = FindGameWorld();
			if (!World)
			{
				return false;
			}
			if (Role != ERole::Server && !Join.Update(*World, Role))
			{
				return false;
			}

			AValorGameState* GameState = World->GetGameState<AValorGameState>();
			AValorPlayerState* StateA = FindPlayerState<AValorPlayerState>(*World, NameA());
			AValorPlayerState* StateB = FindPlayerState<AValorPlayerState>(*World, NameB());
			if (bReported)
			{
				// 서버는 클라가 둘 다 결과를 보고 나갈 때까지 기다린다.
				return Role != ERole::Server || CountHumans(*World) == 0 || Now - ReportTime > 25.0;
			}
			if (!GameState || !StateA || !StateB)
			{
				return false;
			}

			if (Role == ERole::Server)
			{
				return UpdateServer(Now, *World, *GameState, *StateA, *StateB);
			}

			APlayerController* Controller = GEngine->GetFirstLocalPlayerController(World);
			AValorPlayerState* MyState = Role == ERole::ClientA ? StateA : StateB;
			AValorPlayerState* OtherState = Role == ERole::ClientA ? StateB : StateA;
			if (!Controller || Controller->PlayerState != MyState)
			{
				return false;
			}
			if (Role == ERole::ClientB)
			{
				MeasureAgentSelect(Now, *GameState, *MyState, Controller);
			}
			return UpdateClient(Now, *World, *GameState, *Controller, *MyState, *OtherState);
		}

	private:
		// ===== 서버: 무기 주기, 자리 옮기기, 설치 보너스 =====
		bool UpdateServer(double Now, UWorld& World, AValorGameState& GameState, AValorPlayerState& StateA, AValorPlayerState& StateB)
		{
			AValorCharacter* A = Cast<AValorCharacter>(StateA.GetPawn());
			AValorCharacter* B = Cast<AValorCharacter>(StateB.GetPawn());
			const EValorRoundPhase Phase = GameState.GetRoundPhase();
			const int32 Round = GameState.GetRoundNumber();
			if (!A || !B || Round < 1)
			{
				return false;
			}

			if (Round == 1 && Phase == EValorRoundPhase::BuyPhase && !bGaveWeapons)
			{
				bGaveWeapons = true;
				if (UClass* Vandal = LoadObject<UClass>(nullptr, TEXT("/Game/Valor/Gun/BP_Vandal.BP_Vandal_C")))
				{
					A->GetCombatComponent()->GiveWeapon(Vandal, true, true);
					B->GetCombatComponent()->GiveWeapon(Vandal, true, true);
				}
			}

			if (Round == 1 && Phase == EValorRoundPhase::Combat && !bPlacedForKnife)
			{
				bPlacedForKnife = true;
				const FVector Forward = FRotator(0.0f, A->GetActorRotation().Yaw, 0.0f).Vector();
				B->TeleportTo(A->GetActorLocation() + (Forward * 130.0f), (-Forward).Rotation());
				Test->AddInfo(TEXT("MATCHNET Server: placed B in front of A"));
			}

			AValorSpike* Spike = AValorSpike::FindSpike(&World);
			if (Round == 2 && Spike)
			{
				AValorCharacter* Carrier = Spike->GetCarrier();
				if (Phase == EValorRoundPhase::Combat && !bMovedPlanter && Carrier)
				{
					for (TActorIterator<AValorSpikeSite> It(&World); It; ++It)
					{
						if (It->GetSiteName() == TEXT("A"))
						{
							Carrier->TeleportTo(It->GetActorLocation() + FVector(0.0f, 0.0f, 60.0f), Carrier->GetActorRotation());
						}
					}
					bMovedPlanter = true;
					Planter = Carrier;
					AValorPlayerState* PlanterState = Planter->GetPlayerState<AValorPlayerState>();
					CreditsBeforePlant = PlanterState ? PlanterState->GetCredits() : 0;
					Test->AddInfo(FString::Printf(TEXT("MATCHNET Server: moved planter %s to site A"), PlanterState ? *PlanterState->GetPlayerName() : TEXT("?")));
				}
				if (Phase == EValorRoundPhase::SpikePlanted && !bPlacedDefuser && Planter)
				{
					bPlacedDefuser = true;
					const AValorPlayerState* PlanterState = Planter->GetPlayerState<AValorPlayerState>();
					Test->AddInfo(FString::Printf(TEXT("MATCHNET Server planted: site=%s planterCredits=%d (before %d)"), *Spike->GetPlantedSiteName().ToString(),
						PlanterState ? PlanterState->GetCredits() : -1, CreditsBeforePlant));
					Expect(PlanterState && PlanterState->GetCredits() == CreditsBeforePlant + 300, TEXT("설치 보너스 300"));
					// 스파이크는 설치자 바로 앞에 놓이므로, 설치자와 겹치지 않게 스파이크 건너편(설치자 반대쪽)에 둔다.
					AValorCharacter* Defender = Planter == A ? B : A;
					FVector AwayFromPlanter = (Spike->GetActorLocation() - Planter->GetActorLocation()).GetSafeNormal2D();
					AwayFromPlanter = AwayFromPlanter.IsNearlyZero() ? FVector::ForwardVector : AwayFromPlanter;
					const bool bTeleported = Defender->TeleportTo(Spike->GetActorLocation() + AwayFromPlanter * 80.0f + FVector(0.0f, 0.0f, 100.0f), (-AwayFromPlanter).Rotation());
					Test->AddInfo(FString::Printf(TEXT("MATCHNET Server defender placed: teleported=%d dist=%.0fcm planterToSpike=%.0fcm"), bTeleported ? 1 : 0,
						FVector::Dist2D(Defender->GetActorLocation(), Spike->GetActorLocation()), FVector::Dist2D(Planter->GetActorLocation(), Spike->GetActorLocation())));
				}
			}

			if (Round == 2 && (Phase == EValorRoundPhase::RoundEnd || Phase == EValorRoundPhase::MatchEnd))
			{
				Test->AddInfo(FString::Printf(TEXT("MATCHNET Server round2 end: reason=%d"), static_cast<int32>(GameState.GetLastRoundEndReason())));
				Expect(GameState.GetLastRoundEndReason() == EValorRoundEndReason::SpikeDefused, TEXT("2라운드: 해체로 종료"));
				bReported = true;
				ReportTime = Now;
			}
			return false;
		}

		// ===== 클라 =====
		bool UpdateClient(double Now, UWorld& World, AValorGameState& GameState, APlayerController& Controller, AValorPlayerState& MyState, AValorPlayerState& OtherState)
		{
			AValorCharacter* Me = Cast<AValorCharacter>(Controller.GetPawn());
			AValorCharacter* Other = Cast<AValorCharacter>(OtherState.GetPawn());
			const bool bB = Role == ERole::ClientB;
			if (!Me || GameState.GetRoundNumber() < 1)
			{
				return false;
			}

			const EValorRoundPhase Phase = GameState.GetRoundPhase();
			if (Phase == EValorRoundPhase::BuyPhase && !bLoggedBuy && Other)
			{
				bLoggedBuy = true;
				Test->AddInfo(FString::Printf(TEXT("MATCHNET %s buy: myTeam=%d mySide=%d otherTeam=%d spawnDistance=%.0fcm credits=%d"),
					RoleName(Role), static_cast<int32>(MyState.GetTeam()), static_cast<int32>(GameState.GetSideOfTeam(MyState.GetTeam())),
					static_cast<int32>(OtherState.GetTeam()), FVector::Dist(Me->GetActorLocation(), Other->GetActorLocation()), MyState.GetCredits()));
				Expect(MyState.GetTeam() != EValorTeam::None && MyState.GetTeam() != OtherState.GetTeam(), TEXT("두 사람은 서로 다른 팀"));
				Expect(FVector::Dist(Me->GetActorLocation(), Other->GetActorLocation()) > 500.0f, TEXT("두 팀 스폰이 5m 이상 떨어짐"));
				BuyMeasureStartTime = Now + 1.0;
			}

			if (bB && Phase == EValorRoundPhase::BuyPhase && GameState.GetRoundNumber() == 1)
			{
				MeasureShopLatency(Now, GameState, MyState, &Controller);
			}
			if (bB && Phase == EValorRoundPhase::Combat && GameState.GetRoundNumber() == 1 && !bReportedLatency)
			{
				ReportLatency();
			}

			if (Phase == EValorRoundPhase::Combat && Other && GameState.GetRoundNumber() == 1)
			{
				UpdateKnifeDuel(Now, Controller, *Me, *Other);
			}

			// 라운드 결과(단계)와 보상(PlayerState 크레딧·처치)은 따로 복제되므로, 결과를 본 뒤 1초 기다렸다가 확인한다.
			const bool bRoundOver = Phase == EValorRoundPhase::RoundEnd || Phase == EValorRoundPhase::MatchEnd;
			if (bRoundOver && GameState.GetRoundNumber() == 1 && RoundEndSeenTime < 0.0)
			{
				RoundEndSeenTime = Now;
			}
			if (bRoundOver && GameState.GetRoundNumber() == 1 && !bReportedRound1 && Now - RoundEndSeenTime >= 1.0)
			{
				ReportRound1(GameState, MyState, OtherState);
			}

			if (GameState.GetRoundNumber() == 2)
			{
				return UpdateSpikeRound(Now, World, GameState, Controller, MyState, *Me);
			}
			return false;
		}

		// 1라운드: B가 칼로 A를 앞 베기 → (A가 돌아섬) → 등 뒤 찌르기.
		void UpdateKnifeDuel(double Now, APlayerController& Controller, AValorCharacter& Me, AValorCharacter& Other)
		{
			// A: 앞 베기를 맞으면(체력 50 이하) B 반대쪽으로 돌아선다.
			if (Role == ERole::ClientA)
			{
				if (!bTurnedAway && Me.IsAlive() && Me.GetCombatAttributeSet() && Me.GetCombatAttributeSet()->GetHealth() <= 50.0f)
				{
					bTurnedAway = true;
					HealthAfterFirstHit = Me.GetCombatAttributeSet()->GetHealth();
					Controller.SetControlRotation((Me.GetActorLocation() - Other.GetActorLocation()).GetSafeNormal2D().Rotation());
				}
				return;
			}

			// B: 실제 3 키로 칼을 꺼내고, A 가슴을 겨눠 앞이면 베기, 등 뒤면 찌르기.
			if (bKnifeKeyDown)
			{
				Controller.InputKey(FInputKeyParams(EKeys::Three, IE_Released, 0.0, false));
				bKnifeKeyDown = false;
			}
			UValorCombatComponent* MyCombat = Me.GetCombatComponent();
			if (!Other.IsAlive() || !MyCombat || FVector::Dist(Me.GetActorLocation(), Other.GetActorLocation()) >= 250.0f)
			{
				return;
			}
			if (!MyCombat->IsMeleeActive() && !bKnifeRequested)
			{
				bKnifeRequested = true;
				Controller.InputKey(FInputKeyParams(EKeys::Three, IE_Pressed, 1.0, false));
				bKnifeKeyDown = true;
			}

			FVector ViewLocation;
			FRotator ViewRotation;
			Me.GetActorEyesViewPoint(ViewLocation, ViewRotation);
			Controller.SetControlRotation(((Other.GetActorLocation() + FVector(0.0f, 0.0f, 30.0f)) - ViewLocation).Rotation());

			if (MyCombat->IsMeleeActive() && MyCombat->IsEquipReady() && Now >= NextSwingTime)
			{
				// 내 화면에 복제된 A의 방향으로 판단한다(서버도 같은 규칙으로 되감아 본다).
				const bool bBehind = ValorMelee::IsBackstab(Me.GetActorLocation(), Other.GetActorLocation(), Other.GetActorForwardVector(), 60.0f);
				if (bBehind)
				{
					MyCombat->HandleADSInputPressed();
					MyCombat->HandleADSInputReleased();
					bUsedBackstab = true;
					NextSwingTime = Now + 1.1;
				}
				else
				{
					Me.HandleFireInputPressed();
					Me.HandleFireInputReleased();
					NextSwingTime = Now + 0.6;
				}
				++Swings;
			}
		}

		void ReportRound1(const AValorGameState& GameState, const AValorPlayerState& MyState, const AValorPlayerState& OtherState)
		{
			const bool bIWon = GameState.GetLastRoundWinner() == MyState.GetTeam();
			Test->AddInfo(FString::Printf(TEXT("MATCHNET %s round end: winner=%d reason=%d iWon=%d score me%d:other%d credits=%d otherCredits=%d kills=%d swings=%d"),
				RoleName(Role), static_cast<int32>(GameState.GetLastRoundWinner()), static_cast<int32>(GameState.GetLastRoundEndReason()), bIWon ? 1 : 0,
				GameState.GetTeamScore(MyState.GetTeam()), GameState.GetTeamScore(OtherState.GetTeam()), MyState.GetCredits(), OtherState.GetCredits(), MyState.GetKills(), Swings));
			Expect(GameState.GetLastRoundEndReason() == EValorRoundEndReason::Elimination, TEXT("전멸로 라운드 종료"));
			Expect(bIWon == (Role == ERole::ClientB), TEXT("B 팀 승리(A 전멸)"));
			const TArray<AValorGameState::FKillFeedRecord>& KillFeed = GameState.GetKillFeed();
			const FString KillWeapon = KillFeed.Num() > 0 ? KillFeed.Last().WeaponDisplayName : FString();
			Test->AddInfo(FString::Printf(TEXT("MATCHNET %s knife: killWeapon=%s swings=%d backstab=%d healthAfterFirstHit=%.0f"),
				RoleName(Role), *KillWeapon, Swings, bUsedBackstab ? 1 : 0, HealthAfterFirstHit));
			Expect(KillWeapon == TEXT("Knife"), TEXT("칼로 처치(킬피드 Knife)"));
			if (Role == ERole::ClientA)
			{
				Expect(HealthAfterFirstHit == 50.0f, TEXT("앞 베기 50(서버 판정이 복제됨)"));
			}
			else
			{
				Expect(bUsedBackstab && Swings == 2, TEXT("앞 베기 한 번 + 등 뒤 찌르기 한 번으로 처치"));
			}
			// 승자: 시작 + 처치 200 + 승리 3000. 패자: 시작 + 1900. 시작은 권총이 없으면 가장 싼 총 값(지금 850).
			bool bHasSidearms = false;
			int32 Cheapest = 0;
			for (const FValorShopWeaponEntry& Entry : GameState.GetShopWeapons())
			{
				bHasSidearms |= Entry.Category == EValorWeaponCategory::Sidearm;
				Cheapest = Cheapest > 0 ? FMath::Min(Cheapest, Entry.Cost) : Entry.Cost;
			}
			const int32 StartCredits = ValorMatchRules::ComputeEconomyResetCredits(800, bHasSidearms, Cheapest);
			Expect(MyState.GetCredits() == StartCredits + (Role == ERole::ClientB ? 3200 : 1900), TEXT("라운드 보상(승 3000 + 처치 200 / 패 1900)"));
			bReportedRound1 = true;
		}

		// 2라운드: 공격자는 서버가 옮겨 준 지점 A에서 실제 4 키로 설치, 수비자는 스파이크 옆에서 4 키를 누르고 있어 해체.
		bool UpdateSpikeRound(double Now, UWorld& World, const AValorGameState& GameState, APlayerController& Controller, const AValorPlayerState& MyState, AValorCharacter& Me)
		{
			const EValorRoundPhase Phase = GameState.GetRoundPhase();
			const bool bAttacker = GameState.GetSideOfTeam(MyState.GetTeam()) == EValorTeamSide::Attack;
			AValorSpike* Spike = AValorSpike::FindSpike(&World);

			if (bAttacker && Phase == EValorRoundPhase::Combat && !bSpikeKeyDown)
			{
				bool bAtSite = false;
				for (TActorIterator<AValorSpikeSite> It(&World); It; ++It)
				{
					bAtSite |= It->GetSiteName() == TEXT("A") && FVector::Dist2D(It->GetActorLocation(), Me.GetActorLocation()) < 150.0f;
				}
				AtSiteSince = bAtSite ? (AtSiteSince < 0.0 ? Now : AtSiteSince) : -1.0;
				if (AtSiteSince >= 0.0 && Now - AtSiteSince >= 1.0)
				{
					Controller.InputKey(FInputKeyParams(EKeys::Four, IE_Pressed, 1.0, false));
					bSpikeKeyDown = true;
					Test->AddInfo(TEXT("MATCHNET attacker: at site A, holding 4 to plant"));
				}
			}
			if (bAttacker && Phase == EValorRoundPhase::SpikePlanted && bSpikeKeyDown)
			{
				Controller.InputKey(FInputKeyParams(EKeys::Four, IE_Released, 0.0, false));
				bSpikeKeyDown = false;
				Test->AddInfo(FString::Printf(TEXT("MATCHNET %s planted (attacker)"), RoleName(Role)));
			}

			if (!bAttacker && Spike && Phase == EValorRoundPhase::SpikePlanted && !bSpikeKeyDown && DefuseCheckTime == 0.0
				&& FVector::Dist2D(Me.GetActorLocation(), Spike->GetActorLocation()) < 140.0f)
			{
				Controller.InputKey(FInputKeyParams(EKeys::Four, IE_Pressed, 1.0, false));
				bSpikeKeyDown = true;
				DefuseCheckTime = Now + 2.0;
			}
			if (!bAttacker && Spike && bSpikeKeyDown && DefuseCheckTime > 0.0 && Now >= DefuseCheckTime)
			{
				DefuseCheckTime = -1.0;
				Test->AddInfo(FString::Printf(TEXT("MATCHNET %s defusing: progress=%.2f defuserIsMe=%d maxSpeed=%.0f"), RoleName(Role), Spike->GetDefuseProgress(),
					Spike->GetDefuser() == &Me ? 1 : 0, Me.GetCharacterMovement()->GetMaxSpeed()));
				Expect(Spike->GetDefuser() == &Me && Spike->GetDefuseProgress() > 1.0f, TEXT("4 키를 누르고 있으면 해체 진행(서버 진행이 복제됨)"));
				Expect(Me.GetCharacterMovement()->GetMaxSpeed() == 0.0f, TEXT("해체 중 이동 고정(클라 예측)"));
			}

			if (Phase == EValorRoundPhase::RoundEnd || Phase == EValorRoundPhase::MatchEnd)
			{
				if (bSpikeKeyDown)
				{
					Controller.InputKey(FInputKeyParams(EKeys::Four, IE_Released, 0.0, false));
					bSpikeKeyDown = false;
				}
				const bool bIWon = GameState.GetLastRoundWinner() == MyState.GetTeam();
				Test->AddInfo(FString::Printf(TEXT("MATCHNET %s round2 end: attacker=%d winner=%d reason=%d iWon=%d"), RoleName(Role), bAttacker ? 1 : 0,
					static_cast<int32>(GameState.GetLastRoundWinner()), static_cast<int32>(GameState.GetLastRoundEndReason()), bIWon ? 1 : 0));
				Expect(GameState.GetLastRoundEndReason() == EValorRoundEndReason::SpikeDefused, TEXT("2라운드: 해체로 종료"));
				Expect(bIWon == !bAttacker, TEXT("2라운드: 수비 승리"));
				if (!bAttacker)
				{
					Expect(DefuseCheckTime < 0.0, TEXT("2라운드: 해체 진행을 확인함"));
				}
				bReported = true;
				ReportTime = Now;
			}
			return false;
		}

		// B: 요원 선택 단계에 남은 요원 하나를 고르고(ServerSelectAgent) 확정한다(ServerLockAgent). 각각 결과가 복제돼 보이기까지 잰다.
		void MeasureAgentSelect(double Now, const AValorGameState& GameState, const AValorPlayerState& MyState, APlayerController* Controller)
		{
			AValorPlayerController* ValorController = Cast<AValorPlayerController>(Controller);
			if (!ValorController || GameState.GetRoundPhase() != EValorRoundPhase::AgentSelect || GameState.GetAgentRoster().Num() < 2)
			{
				return;
			}
			if (AgentSelectSeenTime < 0.0)
			{
				AgentSelectSeenTime = Now;
			}
			if (SelectSentTime < 0.0 && Now - AgentSelectSeenTime >= 0.5)
			{
				TargetAgent = GameState.GetAgentRoster()[1];
				SelectSentTime = Now;
				ValorController->ServerSelectAgent(TargetAgent);
			}
			if (SelectSentTime >= 0.0 && SelectLatency < 0.0 && MyState.GetAgentClass() == TargetAgent)
			{
				SelectLatency = Now - SelectSentTime;
				LockSentTime = Now;
				ValorController->ServerLockAgent();
			}
			if (LockSentTime >= 0.0 && LockLatency < 0.0 && MyState.IsAgentLocked())
			{
				LockLatency = Now - LockSentTime;
			}
		}

		// B: 구매 단계에 경량 실드를 사고 되팔기를 번갈아 한다(마지막은 되팔기라 크레딧은 처음과 같다). 크레딧이 바뀌어 보이기까지 잰다.
		void MeasureShopLatency(double Now, const AValorGameState& GameState, const AValorPlayerState& MyState, APlayerController* Controller)
		{
			AValorPlayerController* ValorController = Cast<AValorPlayerController>(Controller);
			if (!ValorController || BuyMeasureStartTime < 0.0 || Now < BuyMeasureStartTime)
			{
				return;
			}
			if (ShopSentTime >= 0.0)
			{
				if (MyState.GetCredits() != CreditsBeforeShop)
				{
					ShopLatencies.Add(Now - ShopSentTime);
					bShieldBought = !bShieldBought;
					ShopSentTime = -1.0;
					NextShopTime = Now + 0.15;
				}
				return;
			}
			// 6번(산 뒤 되팔기 세 번). 되팔기는 구매 단계에만 되므로, 실드를 산 상태가 아니면 남은 시간이 넉넉할 때만 새로 산다.
			const bool bCanStartCycle = bShieldBought || GameState.GetPhaseTimeRemaining() > 2.0f;
			if (ShopLatencies.Num() < 6 && Now >= NextShopTime && bCanStartCycle)
			{
				CreditsBeforeShop = MyState.GetCredits();
				ShopSentTime = Now;
				if (bShieldBought)
				{
					ValorController->ServerSellShield(0);
				}
				else
				{
					ValorController->ServerBuyShield(0);
				}
			}
		}

		void ReportLatency()
		{
			bReportedLatency = true;
			double Sum = 0.0;
			double Max = 0.0;
			for (const double Latency : ShopLatencies)
			{
				Sum += Latency;
				Max = FMath::Max(Max, Latency);
			}
			const double Average = ShopLatencies.Num() > 0 ? Sum / ShopLatencies.Num() : -1.0;
			Test->AddInfo(FString::Printf(TEXT("MATCHNET ClientB latency: select=%.3fs lock=%.3fs shop n=%d avg=%.3fs max=%.3fs shieldBought=%d"),
				SelectLatency, LockLatency, ShopLatencies.Num(), Average, Max, bShieldBought ? 1 : 0));
			// 같은 PC의 데디 서버라 왕복 + 네트워크 틱 몇 번이면 된다. 0.25초를 넘으면 사람이 "한 박자 늦다"고 느낀다.
			Expect(SelectLatency >= 0.0 && SelectLatency < 0.25, TEXT("요원 선택이 0.25초 안에 보임"));
			Expect(LockLatency >= 0.0 && LockLatency < 0.25, TEXT("요원 확정이 0.25초 안에 보임"));
			Expect(ShopLatencies.Num() >= 2 && Max < 0.25, TEXT("구매·되팔기 크레딧이 0.25초 안에 보임"));
			Expect(!bShieldBought, TEXT("측정 뒤 실드를 되팔아 크레딧이 처음과 같음"));
		}

		void Expect(bool bCondition, const TCHAR* What)
		{
			if (!bCondition)
			{
				Test->AddError(FString::Printf(TEXT("MATCHNET %s 실패: %s"), RoleName(Role), What));
			}
		}

		FAutomationTestBase* Test = nullptr;
		ERole Role = ERole::Server;
		FClientJoin Join;
		double StartTime = -1.0;
		double ReportTime = 0.0;
		bool bReported = false;

		// 서버.
		bool bGaveWeapons = false;
		bool bPlacedForKnife = false;
		bool bMovedPlanter = false;
		bool bPlacedDefuser = false;
		AValorCharacter* Planter = nullptr;
		int32 CreditsBeforePlant = 0;

		// 클라.
		bool bLoggedBuy = false;
		bool bReportedRound1 = false;
		double RoundEndSeenTime = -1.0;
		bool bSpikeKeyDown = false;
		double AtSiteSince = -1.0;
		double DefuseCheckTime = 0.0;

		// 칼(1라운드).
		double NextSwingTime = 0.0;
		int32 Swings = 0;
		bool bKnifeRequested = false;
		bool bKnifeKeyDown = false;
		bool bUsedBackstab = false;
		bool bTurnedAway = false;
		float HealthAfterFirstHit = -1.0f;

		// 반응 시간 측정(B).
		double AgentSelectSeenTime = -1.0;
		double SelectSentTime = -1.0;
		double LockSentTime = -1.0;
		double SelectLatency = -1.0;
		double LockLatency = -1.0;
		TSubclassOf<UValorAgentDefinition> TargetAgent;
		double BuyMeasureStartTime = -1.0;
		double ShopSentTime = -1.0;
		double NextShopTime = 0.0;
		int32 CreditsBeforeShop = 0;
		bool bShieldBought = false;
		bool bReportedLatency = false;
		TArray<double> ShopLatencies;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorMatchNetServerTool, "Valor.Tools.MatchNet.Server", EAutomationTestFlags::ServerContext | EAutomationTestFlags::ProductFilter)
bool FValorMatchNetServerTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorMatchNetTool::FValorMatchNetCommand(this, ValorNetTool::ERole::Server));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorMatchNetClientATool, "Valor.Tools.MatchNet.ClientA", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorMatchNetClientATool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorMatchNetTool::FValorMatchNetCommand(this, ValorNetTool::ERole::ClientA));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorMatchNetClientBTool, "Valor.Tools.MatchNet.ClientB", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorMatchNetClientBTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorMatchNetTool::FValorMatchNetCommand(this, ValorNetTool::ERole::ClientB));
	return true;
}

#endif
