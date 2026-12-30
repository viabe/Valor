#include "Components/CapsuleComponent.h"
#include "Components/ValorCharacterMovementComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Player/ValorPlayerController.h"
#include "Player/ValorPlayerState.h"
#include "UnrealClient.h"
#include "ValorCharacter.h"
#include "ValorGameState.h"
#include "World/ValorSpike.h"
#include "World/ValorSpikeSite.h"

#if WITH_DEV_AUTOMATION_TESTS

// =====================================================================================================
// 개발 도구: 스파이크 설치·폭발 확인(혼자, 단독 실행 = 서버 권한)
// 1라운드 공격(혼자 = TeamA)으로 스파이크를 받고, 지점 A로 순간이동해 실제 4 키를 누르고 있어 설치한다.
// 설치 중 이동 고정, 설치 보너스 300, 설치 단계 전환, 폭발(공격 승)과 폭발 반경 안의 사망을 확인하고 화면을 PNG로 저장한다.
// 맵에 지점이 없으면 경기 모드가 만든 임시 지점 A·B를 쓴다. 저장 위치: Saved/SpikeFlow. 로그는 SPIKE로 시작한다.
// 모델: 설치 중 발 앞에 보이고 진행만큼 펼쳐짐, 설치 뒤 다 펼침.
// Valor.Tools.SpikeDropFlow: 같은 흐름에서 설치 1.5초째에 죽어, 스파이크가 그 모양(펼침 비율)으로 멈춘 채 떨어지는지 본다(DiedMidPlant.png).
// 실행:
//   UnrealEditor.exe Valor.uproject "/Game/Maps/ThridPersonExampleMap?game=Match?PreMatchTime=15?SelectTime=1?BuyTime=3?RoundTime=60?SpikeTime=5?RoundEndTime=3"
//     -game -windowed -ResX=1280 -ResY=720 -ExecCmds="Automation RunTests Valor.Tools.SpikeFlow; Quit"
// =====================================================================================================

namespace ValorSpikeFlowTool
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

	class FValorSpikeFlowCommand : public IAutomationLatentCommand
	{
	public:
		FValorSpikeFlowCommand(FAutomationTestBase* InTest, bool bInDieMidPlant)
			: Test(InTest)
			, bDieMidPlant(bInDieMidPlant)
		{
			OutputDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("SpikeFlow"));
			IFileManager::Get().MakeDirectory(*OutputDirectory, true);
		}

		virtual bool Update() override
		{
			const double Now = FPlatformTime::Seconds();
			if (StartTime < 0.0)
			{
				StartTime = Now;
			}
			if (Now - StartTime > 90.0)
			{
				Test->AddError(FString::Printf(TEXT("SPIKE 90초 안에 끝나지 않았습니다(단계 %d)."), static_cast<int32>(Step)));
				return true;
			}
			if (Step == EStep::MidPlant)
			{
				PushAgainstPlantLock();
			}
			if (Now < WaitUntil)
			{
				return false;
			}

			UWorld* World = FindGameWorld();
			AValorGameState* GameState = World ? World->GetGameState<AValorGameState>() : nullptr;
			AValorPlayerController* Controller = World ? Cast<AValorPlayerController>(GEngine->GetFirstLocalPlayerController(World)) : nullptr;
			AValorPlayerState* PlayerState = Controller ? Controller->GetPlayerState<AValorPlayerState>() : nullptr;
			AValorCharacter* Character = Controller ? Cast<AValorCharacter>(Controller->GetPawn()) : nullptr;
			AValorSpike* Spike = AValorSpike::FindSpike(World);
			if (Step == EStep::CheckDropped || Step == EStep::CheckFrozen)
			{
				return UpdateDropped(Spike);
			}
			if (!GameState || !PlayerState || !Character)
			{
				return false;
			}

			switch (Step)
			{
			case EStep::WaitCombat:
			{
				if (GameState->GetRoundPhase() != EValorRoundPhase::Combat || GameState->GetRoundNumber() != 1 || !Spike)
				{
					return false;
				}

				TArray<AValorSpikeSite*> Sites;
				for (TActorIterator<AValorSpikeSite> It(World); It; ++It)
				{
					Sites.Add(*It);
				}
				// 맵마다 지점 배치가 다르다(맵에 없으면 임시 A·B, 맵에 있으면 그 지점들). 스폰이 지점 안이면 "밖에서 설치 불가" 확인은 건너뛴다.
				const float HalfHeight = Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
				const AValorSpikeSite* SpawnSite = AValorSpikeSite::FindSiteContaining(World, Character->GetActorLocation() - FVector(0.0f, 0.0f, HalfHeight));
				FString SiteList;
				for (const AValorSpikeSite* Site : Sites)
				{
					SiteList += FString::Printf(TEXT(" %s@%s"), *Site->GetSiteName().ToString(), *Site->GetActorLocation().ToCompactString());
				}
				Test->AddInfo(FString::Printf(TEXT("SPIKE combat: sites=%d [%s ] carrier=%s state=%d spawnInsideSite=%s"), Sites.Num(), *SiteList, *GetNameSafe(Spike->GetCarrier()),
					static_cast<int32>(Spike->GetState()), SpawnSite ? *SpawnSite->GetSiteName().ToString() : TEXT("none")));
				Expect(Sites.Num() >= 1, TEXT("지점이 하나 이상(맵 또는 임시)"));
				Expect(Spike->GetCarrier() == Character && Spike->GetState() == EValorSpikeState::Carried, TEXT("공격(혼자)이 스파이크를 들고 시작"));
				if (!SpawnSite)
				{
					Expect(!Spike->CanBeUsedBy(*Character), TEXT("지점 밖에서는 설치할 수 없음"));
				}

				AValorSpikeSite* const* FoundSiteA = Sites.FindByPredicate([](const AValorSpikeSite* Site) { return Site->GetSiteName() == TEXT("A"); });
				const AValorSpikeSite* SiteA = FoundSiteA ? *FoundSiteA : nullptr;
				if (!SiteA)
				{
					Test->AddError(TEXT("SPIKE 지점 A가 없습니다."));
					return true;
				}
				Character->TeleportTo(SiteA->GetActorLocation() + FVector(0.0f, 0.0f, 60.0f), Character->GetActorRotation());
				Step = EStep::PressPlant;
				Wait(1.0);
				return false;
			}

			case EStep::PressPlant:
				Expect(Spike && Spike->CanBeUsedBy(*Character), TEXT("지점 A 안, 땅 위에서는 설치할 수 있음"));
				CreditsBeforePlant = PlayerState->GetCredits();
				Controller->InputKey(FInputKeyParams(EKeys::Four, IE_Pressed, 1.0, false));
				LocationAtPress = Character->GetActorLocation();
				YawAtPress = Character->GetActorRotation().Yaw;
				bSpikeSpotRecorded = false;
				Step = EStep::MidPlant;
				Wait(1.5);
				return false;

			case EStep::MidPlant:
				Test->AddInfo(FString::Printf(TEXT("SPIKE planting: progress=%.2f maxSpeed=%.0f wantsUse=%d"), Spike ? Spike->GetPlantProgress() : -1.0f,
					Character->GetCharacterMovement()->GetMaxSpeed(), Cast<UValorCharacterMovementComponent>(Character->GetCharacterMovement())->WantsToUseSpike() ? 1 : 0));
				Expect(Spike && Spike->GetPlantProgress() > 0.5f, TEXT("4 키를 누르고 있으면 설치 진행"));
				Expect(Character->GetCharacterMovement()->GetMaxSpeed() == 0.0f, TEXT("설치 중 이동 고정"));
				{
					const float Moved = FVector::Dist2D(Character->GetActorLocation(), LocationAtPress);
					const float Turned = FMath::Abs(FRotator::NormalizeAxis(Character->GetActorRotation().Yaw - YawAtPress));
					const float SpikeMoved = Spike ? FVector::Dist(Spike->GetActorLocation(), SpikeSpotAtStart) : -1.0f;
					const float SpikeTurned = Spike ? FMath::Abs(FRotator::NormalizeAxis(Spike->GetActorRotation().Yaw - SpikeYawAtStart)) : -1.0f;
					Test->AddInfo(FString::Printf(TEXT("SPIKE lock: pushed=%d moved=%.1fcm turned=%.0fdeg falling=%d spikeMoved=%.1fcm spikeTurned=%.1fdeg"), PushFrames, Moved, Turned,
						Character->GetCharacterMovement()->IsFalling() ? 1 : 0, SpikeMoved, SpikeTurned));
					Expect(bSpikeSpotRecorded, TEXT("설치 시작에 스파이크 자리가 정해짐"));
					Expect(Moved < 2.0f, TEXT("설치 중 앞으로 밀어도 제자리"));
					Expect(!Character->GetCharacterMovement()->IsFalling(), TEXT("설치 중 점프 안 됨"));
					Expect(Turned > 20.0f, TEXT("설치 중 고개는 돌아감"));
					Expect(SpikeMoved >= 0.0f && SpikeMoved < 0.5f && SpikeTurned < 0.5f, TEXT("고개를 돌려도 스파이크는 그 자리"));
					// 발로란트처럼 앉아서, 몸 바로 앞(겹치지 않게)에 놓는다. 2.5배면 중심에서 약 90cm.
					const float SpikeAhead = Spike ? FVector::Dist2D(Spike->GetActorLocation(), LocationAtPress) : -1.0f;
					Test->AddInfo(FString::Printf(TEXT("SPIKE posture: crouched=%d spikeAhead=%.0fcm"), Character->bIsCrouched ? 1 : 0, SpikeAhead));
					Expect(Character->bIsCrouched, TEXT("설치 중 앉음"));
					Expect(SpikeAhead > 70.0f && SpikeAhead < 120.0f, TEXT("스파이크가 몸 바로 앞"));
				}
				Test->AddInfo(FString::Printf(TEXT("SPIKE model planting: visible=%d deploy=%.2f"), Spike && Spike->IsModelVisible() ? 1 : 0, Spike ? Spike->GetDisplayedDeployFraction() : -1.0f));
				Expect(Spike && Spike->IsModelVisible(), TEXT("설치 중 모델이 보임"));
				Expect(Spike && Spike->GetDisplayedDeployFraction() > 0.1f && Spike->GetDisplayedDeployFraction() < 0.7f, TEXT("설치 진행만큼 펼쳐짐"));
				Capture(TEXT("Planting"));
				if (bDieMidPlant)
				{
					ProgressAtDeath = Spike ? Spike->GetPlantProgress() : 0.0f;
					Controller->InputKey(FInputKeyParams(EKeys::Four, IE_Released, 0.0, false));
					Character->KillByEnvironment(nullptr);
					Step = EStep::CheckDropped;
					Wait(0.3);
					return false;
				}
				Step = EStep::WaitPlanted;
				return false;

			case EStep::WaitPlanted:
				if (!Spike || Spike->GetState() != EValorSpikeState::Planted)
				{
					return false;
				}
				Controller->InputKey(FInputKeyParams(EKeys::Four, IE_Released, 0.0, false));
				Test->AddInfo(FString::Printf(TEXT("SPIKE planted: site=%s phase=%d credits=%d (before %d) timeLeft=%.1f"), *Spike->GetPlantedSiteName().ToString(),
					static_cast<int32>(GameState->GetRoundPhase()), PlayerState->GetCredits(), CreditsBeforePlant, GameState->GetPhaseTimeRemaining()));
				Expect(GameState->GetRoundPhase() == EValorRoundPhase::SpikePlanted, TEXT("설치 단계로 전환"));
				Expect(Spike->GetPlantedSiteName() == TEXT("A"), TEXT("지점 A에 설치"));
				Expect(PlayerState->GetCredits() == CreditsBeforePlant + 300, TEXT("설치 보너스 300"));
				Step = EStep::PlantedShot;
				Wait(0.5);
				return false;

			case EStep::PlantedShot:
				Expect(Character->GetCharacterMovement()->GetMaxSpeed() > 0.0f, TEXT("설치 뒤 다시 움직임"));
				Expect(!Character->bIsCrouched, TEXT("설치 뒤 일어섬(앉기 키를 안 눌렀으면)"));
				Test->AddInfo(FString::Printf(TEXT("SPIKE model planted: state=%d visible=%d deploy=%.3f"), Spike ? static_cast<int32>(Spike->GetState()) : -1,
					Spike && Spike->IsModelVisible() ? 1 : 0, Spike ? Spike->GetDisplayedDeployFraction() : -1.0f));
				Expect(Spike && Spike->IsModelVisible() && Spike->GetDisplayedDeployFraction() == 1.0f, TEXT("설치 뒤 다 펼친 모델"));
				Capture(TEXT("Planted"));
				Step = EStep::WaitDetonation;
				return false;

			case EStep::WaitDetonation:
				if (GameState->GetRoundPhase() != EValorRoundPhase::RoundEnd)
				{
					return false;
				}
				Test->AddInfo(FString::Printf(TEXT("SPIKE round end: winner=%d reason=%d spikeState=%d alive=%d"), static_cast<int32>(GameState->GetLastRoundWinner()),
					static_cast<int32>(GameState->GetLastRoundEndReason()), Spike ? static_cast<int32>(Spike->GetState()) : -1, Character->IsAlive() ? 1 : 0));
				Expect(GameState->GetLastRoundWinner() == EValorTeam::TeamA && GameState->GetLastRoundEndReason() == EValorRoundEndReason::SpikeDetonated, TEXT("폭발 → 공격 승"));
				Expect(!Character->IsAlive(), TEXT("폭발 반경 안에 있던 사람은 죽음"));
				Step = EStep::Done;
				Wait(0.3);
				return false;

			case EStep::Done:
			default:
				Test->AddInfo(FString::Printf(TEXT("SPIKE 캡처 저장 위치: %s"), *OutputDirectory));
				return true;
			}
		}

	private:
		enum class EStep : uint8
		{
			WaitCombat,
			PressPlant,
			MidPlant,
			WaitPlanted,
			PlantedShot,
			WaitDetonation,
			CheckDropped,
			CheckFrozen,
			Done
		};

		// 설치 중에 죽은 뒤(캐릭터가 없을 수 있다): 떨어짐 + 죽을 때 진행으로 멈춘 모양.
		bool UpdateDropped(AValorSpike* Spike)
		{
			if (!Spike)
			{
				Test->AddError(TEXT("SPIKE 스파이크가 사라졌습니다."));
				return true;
			}

			const float ExpectedFraction = ProgressAtDeath / Spike->GetPlantSeconds();
			Test->AddInfo(FString::Printf(TEXT("SPIKE dropped(%s): state=%d frozen=%.2f (death %.2f) visible=%d deploy=%.2f (expected %.2f) z=%.1f"),
				Step == EStep::CheckDropped ? TEXT("now") : TEXT("1s later"), static_cast<int32>(Spike->GetState()), Spike->GetDroppedPlantProgress(), ProgressAtDeath,
				Spike->IsModelVisible() ? 1 : 0, Spike->GetDisplayedDeployFraction(), ExpectedFraction, Spike->GetActorLocation().Z));
			Expect(Spike->GetState() == EValorSpikeState::Dropped, TEXT("설치 중에 죽으면 스파이크가 떨어짐"));
			Expect(FMath::Abs(Spike->GetDroppedPlantProgress() - ProgressAtDeath) < 0.1f, TEXT("죽을 때 설치 진행을 기억"));
			Expect(Spike->IsModelVisible(), TEXT("떨어진 모델이 보임"));
			Expect(FMath::Abs(Spike->GetDisplayedDeployFraction() - ExpectedFraction) < 0.05f, TEXT("펼치다 만 모양으로 멈춤"));

			if (Step == EStep::CheckDropped)
			{
				Capture(TEXT("DiedMidPlant"));
				Step = EStep::CheckFrozen;
				Wait(1.0);
				return false;
			}
			Test->AddInfo(FString::Printf(TEXT("SPIKE 캡처 저장 위치: %s"), *OutputDirectory));
			return true;
		}

		// 설치 중 매 프레임: 앞으로 걷기 + 고개 돌리기 + 점프를 넣는다. 스파이크 자리는 설치가 시작된 첫 프레임에 기록한다.
		void PushAgainstPlantLock()
		{
			UWorld* World = FindGameWorld();
			APlayerController* Controller = World ? GEngine->GetFirstLocalPlayerController(World) : nullptr;
			AValorCharacter* Character = Controller ? Cast<AValorCharacter>(Controller->GetPawn()) : nullptr;
			const AValorSpike* Spike = AValorSpike::FindSpike(World);
			if (!Character || !Spike)
			{
				return;
			}
			if (!bSpikeSpotRecorded && Spike->GetPlantProgress() > 0.0f)
			{
				bSpikeSpotRecorded = true;
				SpikeSpotAtStart = Spike->GetActorLocation();
				SpikeYawAtStart = Spike->GetActorRotation().Yaw;
			}
			if (!bSpikeSpotRecorded)
			{
				return;
			}
			Character->AddMovementInput(Character->GetActorForwardVector(), 1.0f);
			Controller->AddYawInput(1.5f);
			Character->Jump();
			++PushFrames;
		}

		void Expect(bool bCondition, const TCHAR* What)
		{
			if (!bCondition)
			{
				Test->AddError(FString::Printf(TEXT("SPIKE 실패: %s"), What));
			}
		}

		void Wait(double Seconds)
		{
			WaitUntil = FPlatformTime::Seconds() + Seconds;
		}

		void Capture(const FString& ShotName)
		{
			FScreenshotRequest::RequestScreenshot(OutputDirectory / (ShotName + TEXT(".png")), true, false);
		}

		FAutomationTestBase* Test = nullptr;
		FString OutputDirectory;
		EStep Step = EStep::WaitCombat;
		double StartTime = -1.0;
		double WaitUntil = 0.0;
		int32 CreditsBeforePlant = 0;
		bool bDieMidPlant = false;
		float ProgressAtDeath = 0.0f;
		FVector LocationAtPress = FVector::ZeroVector;
		float YawAtPress = 0.0f;
		bool bSpikeSpotRecorded = false;
		FVector SpikeSpotAtStart = FVector::ZeroVector;
		float SpikeYawAtStart = 0.0f;
		int32 PushFrames = 0;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorSpikeFlowTool, "Valor.Tools.SpikeFlow", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorSpikeFlowTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorSpikeFlowTool::FValorSpikeFlowCommand(this, false));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorSpikeDropFlowTool, "Valor.Tools.SpikeDropFlow", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorSpikeDropFlowTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorSpikeFlowTool::FValorSpikeFlowCommand(this, true));
	return true;
}

#endif
