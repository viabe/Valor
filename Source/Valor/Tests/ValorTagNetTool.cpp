#include "Components/ValorCharacterMovementComponent.h"
#include "Components/ValorCombatComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Player/ValorPlayerController.h"
#include "Tests/ValorNetToolCommon.h"
#include "ValorCharacter.h"

#if WITH_DEV_AUTOMATION_TESTS

// =====================================================================================================
// 개발 도구: 피격 감속(태깅) 네트워크 확인(데디 서버 + 클라 A·B, 데스매치)
// 감속은 서버가 정하고 소유 클라가 이동 예측에 넣는다. 둘이 어긋나면 클라가 뒤로 끌려간다(위치 보정). 이 도구는 그것을 직접 센다.
//  서버: A 자리에서 8방향 중 가장 긴 빈 길(가슴 높이)을 골라 B를 그 방향 4m에 세운다. B가 맞을 때마다 서버 쪽 B 속도를 잰다.
//  1회차(정상): B는 A 반대쪽으로 달린다. B가 다 달리는 속도가 되면 A가 몸을 한 발 쏜다.
//     B: 감속 상태가 복제된 뒤 속도가 27.5% 근처까지 떨어졌다가 회복하는지, 그동안 위치 보정이 0번인지.
//  2회차(조작 흉내): B가 Valor.Debug.IgnoreTagPrediction 1로 감속을 무시하고 A 쪽으로 달린다. A가 다시 쏜다.
//     서버: B 주장을 잘라 서버 쪽 속도가 느려지는지. B: 보정을 받는지.
//  3회차(개발 명령): B가 ValorTagMe 0.8(0.8초마다 서버가 나에게 감속)을 켜고 2초 달린다. 감속이 여러 번 걸리고 보정이 0번인지.
// A는 클라라서 쏠 때 자기 화면의 B(보간된 위치)를 겨누고, 서버가 되감아 판정한다(리슨 호스트는 서버 위치를 그대로 썼다).
// 로그는 TAGNET으로 시작한다. 실행: Scripts/RunDediTool.sh TagNet "/Game/Maps/ThridPersonExampleMap?game=DM"
// =====================================================================================================

namespace ValorTagNetTool
{
	using namespace ValorNetTool;

	float GetFullRunSpeed(const AValorCharacter& Character)
	{
		const UValorCharacterMovementComponent* Movement = Character.GetValorMovement();
		const UValorCombatComponent* Combat = Character.GetCombatComponent();
		return Movement && Combat ? Movement->GetBaseRunSpeed() * Combat->GetEquipMoveSpeedMultiplier() : 0.0f;
	}

	class FValorTagNetCommand : public IAutomationLatentCommand
	{
	public:
		FValorTagNetCommand(FAutomationTestBase* InTest, ERole InRole)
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
				Test->AddError(FString::Printf(TEXT("TAGNET %s 180초 안에 끝나지 않았습니다(단계 %d)."), RoleName(Role), Step));
				SetIgnorePrediction(false);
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
			if (Role != ERole::Server && !Join.Update(*World, Role))
			{
				return false;
			}

			AValorCharacter* A = FindCharacter(*World, NameA());
			AValorCharacter* B = FindCharacter(*World, NameB());

			// 서버·A는 측정이 끝나면 B가 3회차까지 마치고 나갈 때까지 기다린다(B가 나가면 끝).
			if (Role != ERole::ClientB && bDone)
			{
				return !FindPlayerState(*World, NameB()) || Now - DoneTime > 30.0;
			}
			if (!A || !B || !A->IsAlive() || !B->IsAlive())
			{
				return false;
			}

			switch (Role)
			{
			case ERole::Server:
				return UpdateServer(Now, *World, *A, *B);
			case ERole::ClientA:
				return UpdateShooter(Now, *World, *A, *B);
			default:
				return UpdateRunner(Now, *World, *B, *A);
			}
		}

	private:
		// ===== 서버: 길 고르기, 서버 쪽 속도 측정 =====
		bool UpdateServer(double Now, UWorld& World, AValorCharacter& A, AValorCharacter& B)
		{
			const float Speed = B.GetVelocity().Size2D();
			const float FullSpeed = GetFullRunSpeed(B);
			switch (Step)
			{
			case 0:
			{
				// 가장 긴 빈 길을 골라 B를 그 방향 4m에 세운다.
				FVector Eye;
				FRotator Unused;
				A.GetActorEyesViewPoint(Eye, Unused);
				FCollisionQueryParams Params(SCENE_QUERY_STAT(ValorTagNetLane), false, &A);
				Params.AddIgnoredActor(&B);
				float BestLength = -1.0f;
				FVector LaneDirection = FVector::ForwardVector;
				for (int32 Index = 0; Index < 8; ++Index)
				{
					const FVector Direction = FRotator(0.0f, Index * 45.0f, 0.0f).Vector();
					FHitResult Hit;
					const float Length = World.LineTraceSingleByChannel(Hit, Eye, Eye + (Direction * 3000.0f), ECC_Visibility, Params) ? Hit.Distance : 3000.0f;
					if (Length > BestLength)
					{
						BestLength = Length;
						LaneDirection = Direction;
					}
				}
				B.TeleportTo(A.GetActorLocation() + (LaneDirection * 400.0f), LaneDirection.Rotation());
				Test->AddInfo(FString::Printf(TEXT("TAGNET Server lane: length=%.0fcm"), BestLength));
				TagStartSeen = B.GetTagState().StartServerTime;
				Step = 1;
				return false;
			}

			case 1:
			case 3:
				// 서버에서 감속이 새로 걸리면(A의 탄이 서버 판정으로 맞음) 0.8초 동안 서버 쪽 B 속도를 본다.
				if (B.GetTagState().StartServerTime == TagStartSeen)
				{
					return false;
				}
				TagStartSeen = B.GetTagState().StartServerTime;
				TagTime = Now;
				SpeedBeforeTag = Speed;
				MinSpeedAfterTag = Speed;
				Step += 1;
				return false;

			case 2:
			case 4:
			{
				MinSpeedAfterTag = FMath::Min(MinSpeedAfterTag, Speed);
				if (Now - TagTime < 0.8)
				{
					return false;
				}
				const bool bCheatRun = Step == 4;
				Test->AddInfo(FString::Printf(TEXT("TAGNET Server run%d (server view): speedBefore=%.0f minAfterTag=%.0f (%.0f%% of full %.0f) speedNow=%.0f"),
					bCheatRun ? 2 : 1, SpeedBeforeTag, MinSpeedAfterTag, FullSpeed > 0.0f ? 100.0f * MinSpeedAfterTag / FullSpeed : -1.0f, FullSpeed, Speed));
				Expect(MinSpeedAfterTag < FullSpeed * 0.5f, bCheatRun ? TEXT("감속을 무시한 클라도 서버에서는 느려짐(검증)") : TEXT("맞은 클라가 서버에서 느려짐"));
				if (bCheatRun)
				{
					bDone = true;
					DoneTime = Now;
				}
				Step = bCheatRun ? 5 : 3;
				return false;
			}

			default:
				return false;
			}
		}

		// ===== A: B가 다 달리는 속도가 되면 몸을 한 발 쏜다(두 번) =====
		bool UpdateShooter(double Now, UWorld& World, AValorCharacter& Me, AValorCharacter& Target)
		{
			APlayerController* Controller = GEngine->GetFirstLocalPlayerController(&World);
			const float TargetSpeed = Target.GetVelocity().Size2D();
			const float TargetFullSpeed = GetFullRunSpeed(Target);
			switch (Step)
			{
			case 0:
				// 서버가 B를 내 앞 4m 길 위로 옮길 때까지.
				if (FVector::Dist2D(Me.GetActorLocation(), Target.GetActorLocation()) > 450.0f)
				{
					return false;
				}
				Step = 1;
				return false;

			case 1:
			{
				// 내 화면에서 B가 다 달리는 속도로 0.25초 달리면 쏜다(1회차: 멀어짐, 2회차: 다가옴).
				FastSince = (TargetFullSpeed > 0.0f && TargetSpeed > TargetFullSpeed * 0.85f) ? (FastSince < 0.0 ? Now : FastSince) : -1.0;
				FVector Eye;
				FRotator Unused;
				Me.GetActorEyesViewPoint(Eye, Unused);
				Controller->SetControlRotation(((Target.GetActorLocation() + FVector(0.0f, 0.0f, 25.0f)) - Eye).Rotation());
				if (FastSince < 0.0 || Now - FastSince < 0.25)
				{
					return false;
				}
				Me.HandleFireInputPressed();
				Me.HandleFireInputReleased();
				++ShotsFired;
				Test->AddInfo(FString::Printf(TEXT("TAGNET ClientA shot %d: targetSpeed=%.0f (my view)"), ShotsFired, TargetSpeed));
				FastSince = -1.0;
				if (ShotsFired >= 2)
				{
					bDone = true;
					DoneTime = Now;
					Step = 2;
				}
				else
				{
					// B가 감속을 다 재고 멈췄다가 다시 달리기 시작할 때까지 쉰다(빠른 속도 조건이 1회차 끝과 섞이지 않게).
					WaitUntil = Now + 1.8;
				}
				return false;
			}

			default:
				return false;
			}
		}

		// ===== B: 달리고 감속·보정을 잰다 =====
		bool UpdateRunner(double Now, UWorld& World, AValorCharacter& Me, AValorCharacter& Other)
		{
			APlayerController* Controller = GEngine->GetFirstLocalPlayerController(&World);
			const UValorCharacterMovementComponent* Movement = Me.GetValorMovement();
			if (!Controller || !Movement)
			{
				return false;
			}
			const float Speed = Me.GetVelocity().Size2D();
			const float FullSpeed = GetFullRunSpeed(Me);

			switch (Step)
			{
			case 0:
				// 서버가 나를 길 위(A 앞 4m)로 옮길 때까지 기다린다.
				if (FVector::Dist2D(Me.GetActorLocation(), Other.GetActorLocation()) > 450.0f)
				{
					return false;
				}
				Step = 1;
				WaitUntil = Now + 1.0;
				return false;

			case 1:
			case 4:
			{
				// 달리기 시작: 1회차는 A 반대쪽, 2회차는 A 쪽.
				const bool bCheatRun = Step == 4;
				RunDirection = (Me.GetActorLocation() - Other.GetActorLocation()).GetSafeNormal2D() * (bCheatRun ? -1.0f : 1.0f);
				Controller->SetControlRotation(RunDirection.Rotation());
				SetIgnorePrediction(bCheatRun);
				CorrectionsAtStart = Movement->GetClientCorrectionCount();
				TagStartAtRun = Me.GetTagState().StartServerTime;
				RunStartTime = Now;
				TagSeenTime = -1.0;
				MinSpeedAfterTag = TNumericLimits<float>::Max();
				SpeedBeforeTag = 0.0f;
				Step += 1;
				return false;
			}

			case 2:
			case 5:
			{
				const bool bCheatRun = Step == 5;
				Me.AddMovementInput(RunDirection, 1.0f);
				if (TagSeenTime < 0.0 && Me.GetTagState().StartServerTime != TagStartAtRun)
				{
					TagSeenTime = Now;
					SpeedBeforeTag = Speed;
				}
				if (TagSeenTime >= 0.0)
				{
					MinSpeedAfterTag = FMath::Min(MinSpeedAfterTag, Speed);
				}

				const bool bRunDone = (TagSeenTime >= 0.0 && Now - TagSeenTime >= 0.75) || Now - RunStartTime > 4.0;
				if (!bRunDone)
				{
					return false;
				}

				const int32 Corrections = Movement->GetClientCorrectionCount() - CorrectionsAtStart;
				Test->AddInfo(FString::Printf(TEXT("TAGNET ClientB run%d%s: tagSeen=%d speedBefore=%.0f minAfterTag=%.0f (%.0f%% of full %.0f) speedNow=%.0f corrections=%d"),
					bCheatRun ? 2 : 1, bCheatRun ? TEXT("(ignore tag)") : TEXT(""), TagSeenTime >= 0.0 ? 1 : 0, SpeedBeforeTag,
					TagSeenTime >= 0.0 ? MinSpeedAfterTag : -1.0f, FullSpeed > 0.0f && TagSeenTime >= 0.0 ? 100.0f * MinSpeedAfterTag / FullSpeed : -1.0f, FullSpeed, Speed, Corrections));
				Expect(TagSeenTime >= 0.0, TEXT("감속 상태가 클라에 복제됨"));
				if (!bCheatRun)
				{
					Expect(MinSpeedAfterTag <= FullSpeed * 0.35f, TEXT("맞은 뒤 27.5% 근처까지 느려짐(예측)"));
					Expect(Speed >= FullSpeed * 0.9f, TEXT("0.75초 뒤 다시 다 달림"));
					Expect(Corrections == 0, TEXT("감속 동안 위치 보정 0번(서버와 예측이 같음)"));
					Step = 3;
					WaitUntil = Now + 1.5;
				}
				else
				{
					Expect(Corrections > 0, TEXT("감속을 무시하면 서버가 보정함"));
					SetIgnorePrediction(false);
					Step = 6;
					WaitUntil = Now + 1.5;
				}
				return false;
			}

			case 3:
				Step = 4;
				return false;

			case 6:
			{
				// 3회차: 개발 명령으로 서버가 반복해서 감속을 건다. A 반대쪽으로 2초 달린다.
				AValorPlayerController* ValorController = Cast<AValorPlayerController>(Controller);
				Expect(ValorController != nullptr, TEXT("Valor 플레이어 컨트롤러"));
				if (!ValorController)
				{
					return true;
				}
				ValorController->ValorTagMe(TEXT("0.8"), FString());
				RunDirection = (Me.GetActorLocation() - Other.GetActorLocation()).GetSafeNormal2D();
				Controller->SetControlRotation(RunDirection.Rotation());
				CorrectionsAtStart = Movement->GetClientCorrectionCount();
				LoopSequenceSeen = Me.GetTagState().Sequence;
				LoopTagsSeen = 0;
				MinSpeedAfterTag = TNumericLimits<float>::Max();
				RunStartTime = Now;
				Step = 7;
				return false;
			}

			case 7:
			{
				Me.AddMovementInput(RunDirection, 1.0f);
				if (Me.GetTagState().Sequence != LoopSequenceSeen)
				{
					LoopSequenceSeen = Me.GetTagState().Sequence;
					++LoopTagsSeen;
				}
				if (Now - RunStartTime > 0.3)
				{
					MinSpeedAfterTag = FMath::Min(MinSpeedAfterTag, Speed);
				}
				if (Now - RunStartTime < 2.0)
				{
					return false;
				}
				if (AValorPlayerController* ValorController = Cast<AValorPlayerController>(Controller))
				{
					ValorController->ValorTagMe(TEXT("off"), FString());
				}
				const int32 Corrections = Movement->GetClientCorrectionCount() - CorrectionsAtStart;
				Test->AddInfo(FString::Printf(TEXT("TAGNET ClientB run3(ValorTagMe 0.8): tags=%d minSpeed=%.0f (%.0f%% of full %.0f) corrections=%d"),
					LoopTagsSeen, MinSpeedAfterTag, FullSpeed > 0.0f ? 100.0f * MinSpeedAfterTag / FullSpeed : -1.0f, FullSpeed, Corrections));
				Expect(LoopTagsSeen >= 2, TEXT("ValorTagMe: 2초 동안 감속이 여러 번 걸림"));
				Expect(MinSpeedAfterTag <= FullSpeed * 0.35f, TEXT("ValorTagMe: 27.5% 근처까지 느려짐"));
				Expect(Corrections == 0, TEXT("ValorTagMe: 위치 보정 0번"));
				return true;
			}

			default:
				return true;
			}
		}

		void SetIgnorePrediction(bool bIgnore)
		{
			if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(TEXT("Valor.Debug.IgnoreTagPrediction")))
			{
				Variable->Set(bIgnore ? 1 : 0, ECVF_SetByCode);
			}
		}

		void Expect(bool bCondition, const TCHAR* What)
		{
			if (!bCondition)
			{
				Test->AddError(FString::Printf(TEXT("TAGNET %s 실패: %s"), RoleName(Role), What));
			}
		}

		FAutomationTestBase* Test = nullptr;
		ERole Role = ERole::Server;
		FClientJoin Join;
		int32 Step = 0;
		double StartTime = -1.0;
		double WaitUntil = 0.0;
		bool bDone = false;
		double DoneTime = 0.0;

		// 서버.
		float TagStartSeen = 0.0f;
		double TagTime = 0.0;

		// A.
		double FastSince = -1.0;
		int32 ShotsFired = 0;

		// B(서버도 속도 기록에 같이 쓴다).
		FVector RunDirection = FVector::ForwardVector;
		int32 CorrectionsAtStart = 0;
		float TagStartAtRun = 0.0f;
		double RunStartTime = 0.0;
		double TagSeenTime = -1.0;
		float SpeedBeforeTag = 0.0f;
		float MinSpeedAfterTag = 0.0f;
		uint8 LoopSequenceSeen = 0;
		int32 LoopTagsSeen = 0;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorTagNetServerTool, "Valor.Tools.TagNet.Server", EAutomationTestFlags::ServerContext | EAutomationTestFlags::ProductFilter)
bool FValorTagNetServerTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorTagNetTool::FValorTagNetCommand(this, ValorNetTool::ERole::Server));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorTagNetClientATool, "Valor.Tools.TagNet.ClientA", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorTagNetClientATool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorTagNetTool::FValorTagNetCommand(this, ValorNetTool::ERole::ClientA));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorTagNetClientBTool, "Valor.Tools.TagNet.ClientB", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorTagNetClientBTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorTagNetTool::FValorTagNetCommand(this, ValorNetTool::ERole::ClientB));
	return true;
}

#endif
