#include "AbilitySystem/ValorAgentTypes.h"
#include "Animation/ValorAgentBodyAnimInstance.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/ValorCharacterMovementComponent.h"
#include "Components/ValorCombatComponent.h"
#include "Components/ValorLagCompensationComponent.h"
#include "Components/ValorViewmodelComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "ShaderCompiler.h"
#include "UnrealClient.h"
#include "ValorCharacter.h"
#include "ValorMatchGameMode.h"
#include "Weapons/ValorWeaponBase.h"

#if WITH_DEV_AUTOMATION_TESTS

// =====================================================================================================
// 개발 도구: 요원 몸 캡처
// 내 앞에 네 요원을 나란히 세우고 자세별로 찍는다: 대기, 걸음(앞·옆·뒤), 걷기, 앉기, 위·아래 조준, 재장전, 사망.
// 저장 위치: Saved/AgentBody/<번호>_<자세>.png. 로그는 BODY로 시작한다(머리 높이, 총구 방향 오차).
// 실행:
//   UnrealEditor.exe Valor.uproject "/Game/Maps/ThridPersonExampleMap?game=DM" -game -windowed -ResX=1280 -ResY=720
//     -ExecCmds="Automation RunTests Valor.Tools.AgentBodyCapture; Quit"
// =====================================================================================================

namespace ValorAgentBodyTool
{
	struct FStep
	{
		const TCHAR* Name;
		FVector2D Move = FVector2D::ZeroVector;
		float Pitch = 0.0f;
		bool bWalk = false;
		bool bCrouch = false;
		bool bReload = false;
		bool bKill = false;
		float Seconds = 0.9f;
	};

	const FStep Steps[] =
	{
		{TEXT("Idle")},
		{TEXT("RunForward"), FVector2D(1.0, 0.0)},
		{TEXT("RunRight"), FVector2D(0.0, 1.0)},
		{TEXT("RunBack"), FVector2D(-1.0, 0.0)},
		{TEXT("Walk"), FVector2D(1.0, 0.0), 0.0f, true},
		{TEXT("Crouch"), FVector2D::ZeroVector, 0.0f, false, true},
		{TEXT("CrouchWalk"), FVector2D(1.0, 1.0), 0.0f, false, true},
		{TEXT("AimUp"), FVector2D::ZeroVector, 40.0f},
		{TEXT("AimDown"), FVector2D::ZeroVector, -40.0f},
		{TEXT("Reload"), FVector2D::ZeroVector, 0.0f, false, false, true},
		{TEXT("Death"), FVector2D::ZeroVector, 0.0f, false, false, false, true, 0.7f},
		{TEXT("DeathEnd"), FVector2D::ZeroVector, 0.0f, false, false, false, false, 1.5f},
	};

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

	class FCaptureCommand : public IAutomationLatentCommand
	{
	public:
		explicit FCaptureCommand(FAutomationTestBase* InTest)
			: Test(InTest)
		{
			OutputDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("AgentBody"));
			IFileManager::Get().DeleteDirectory(*OutputDirectory, false, true);
			IFileManager::Get().MakeDirectory(*OutputDirectory, true);
			StartTime = FPlatformTime::Seconds();
		}

		virtual bool Update() override
		{
			const double Now = FPlatformTime::Seconds();
			UWorld* World = FindGameWorld();
			APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
			AValorCharacter* Local = Controller ? Cast<AValorCharacter>(Controller->GetPawn()) : nullptr;
			if (!Local)
			{
				if (Now - StartTime > 60.0)
				{
					Test->AddError(TEXT("로컬 캐릭터를 찾지 못했습니다."));
					return true;
				}
				return false;
			}

			if (Dummies.Num() == 0)
			{
				if (!SpawnLineup(*World, *Controller, *Local))
				{
					return true;
				}
				GShaderCompilingManager->FinishAllCompilation();
				WaitUntil = Now + 3.0;
				return false;
			}

			// 움직이는 자세는 매 프레임 입력이 있어야 이어진다.
			if (StepIndex < UE_ARRAY_COUNT(Steps))
			{
				const FStep& Step = Steps[StepIndex];
				for (const TWeakObjectPtr<AValorCharacter>& Dummy : Dummies)
				{
					if (Dummy.IsValid() && Dummy->IsAlive() && !Step.Move.IsZero())
					{
						const FRotator Facing = Dummy->GetActorRotation();
						Dummy->AddMovementInput(Facing.RotateVector(FVector(Step.Move.X, Step.Move.Y, 0.0).GetSafeNormal()));
					}
				}
			}
			if (Now < WaitUntil)
			{
				return false;
			}

			if (bStepActive)
			{
				FinishStep();
				bStepActive = false;
				++StepIndex;
				WaitUntil = Now + 0.15;
				return false;
			}
			if (StepIndex >= UE_ARRAY_COUNT(Steps))
			{
				Test->AddInfo(FString::Printf(TEXT("캡처 저장 위치: %s"), *OutputDirectory));
				return true;
			}

			BeginStep(Steps[StepIndex]);
			bStepActive = true;
			WaitUntil = Now + Steps[StepIndex].Seconds;
			return false;
		}

	private:
		bool SpawnLineup(UWorld& World, APlayerController& Controller, AValorCharacter& Local)
		{
			const FRotator Flat(0.0f, Local.GetActorRotation().Yaw, 0.0f);
			const FVector Forward = Flat.Vector();
			const FVector Right = Flat.RotateVector(FVector::RightVector);
			LineupOrigin = Local.GetActorLocation() + (Forward * 420.0);
			FacingYaw = FRotator::NormalizeAxis(Flat.Yaw + 180.0f);

			UClass* WeaponClass = LoadObject<UClass>(nullptr, TEXT("/Game/Valor/Gun/BP_Vandal.BP_Vandal_C"));
			const TArray<TSubclassOf<UValorAgentDefinition>>& Agents = GetDefault<AValorMatchGameMode>()->GetAvailableAgents();
			FActorSpawnParameters SpawnParameters;
			SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
			for (int32 Index = 0; Index < Agents.Num(); ++Index)
			{
				const FVector Location = LineupOrigin + (Right * ((Index - ((Agents.Num() - 1) * 0.5)) * 130.0));
				AValorCharacter* Dummy = World.SpawnActor<AValorCharacter>(Local.GetClass(), Location, FRotator(0.0f, FacingYaw, 0.0f), SpawnParameters);
				if (!Dummy)
				{
					Test->AddError(TEXT("캐릭터를 스폰하지 못했습니다."));
					return false;
				}
				Dummy->SetAgentClass(Agents[Index]);
				Dummy->GetCharacterMovement()->bRunPhysicsWithNoController = true;
				if (WeaponClass)
				{
					Dummy->GetCombatComponent()->GiveWeapon(WeaponClass, true, true);
				}
				const UValorAgentBodyAnimInstance* Body = Cast<UValorAgentBodyAnimInstance>(Dummy->GetMesh()->GetAnimInstance());
				Test->TestTrue(*FString::Printf(TEXT("%s: 요원 몸과 애니메이션을 씀"), *Agents[Index]->GetName()), Body && Body->HasAnimations());
				Test->TestEqual(*FString::Printf(TEXT("%s: 판정 도형 수"), *Agents[Index]->GetName()), Dummy->GetLagCompensationComponent()->GetHitShapes().Num(), 18);
				Dummies.Add(Dummy);
				Origins.Add(Location);
			}

			// 정면에서 약간 비스듬히 보는 고정 카메라.
			const FVector CameraLocation = LineupOrigin - (Forward * 430.0) + (Right * 150.0) + FVector(0.0, 0.0, 40.0);
			ACameraActor* Camera = World.SpawnActor<ACameraActor>(CameraLocation, (LineupOrigin + FVector(0.0, 0.0, -5.0) - CameraLocation).Rotation());
			Camera->GetCameraComponent()->SetFieldOfView(75.0f);
			Camera->GetCameraComponent()->bConstrainAspectRatio = false;
			Controller.SetViewTarget(Camera);
			Local.SetActorHiddenInGame(true);
			Local.GetViewmodelComponent()->SetVisibility(false, true);
			return true;
		}

		void BeginStep(const FStep& Step)
		{
			for (int32 Index = 0; Index < Dummies.Num(); ++Index)
			{
				AValorCharacter* Dummy = Dummies[Index].Get();
				if (!Dummy || !Dummy->IsAlive())
				{
					continue;
				}

				// 찍는 순간 제자리를 지나도록 움직이는 방향의 반대쪽에서 출발한다.
				const FRotator Facing(0.0f, FacingYaw, 0.0f);
				const float Speed = Step.bCrouch ? 260.0f : (Step.bWalk ? 260.0f : 480.0f);
				const FVector Start = Origins[Index] - (Facing.RotateVector(FVector(Step.Move.X, Step.Move.Y, 0.0).GetSafeNormal()) * Speed * Step.Seconds);
				Dummy->TeleportTo(Start, Facing);
				Dummy->SetRemoteViewPitch(Step.Pitch);
				if (Step.bCrouch)
				{
					Dummy->Crouch();
				}
				else
				{
					Dummy->UnCrouch();
				}
				Dummy->GetValorMovement()->SetWantsToWalk(Step.bWalk);
				if (Step.bReload)
				{
					Dummy->GetCombatComponent()->GetEquippedWeapon()->ConsumeAmmoForShot(false);
					Dummy->GetCombatComponent()->ExecuteServerReloadAbility();
				}
				if (Step.bKill)
				{
					Dummy->KillByEnvironment(nullptr);
				}
			}
		}

		void FinishStep()
		{
			const FStep& Step = Steps[StepIndex];
			for (const TWeakObjectPtr<AValorCharacter>& DummyPtr : Dummies)
			{
				const AValorCharacter* Dummy = DummyPtr.Get();
				const AValorWeaponBase* Weapon = Dummy && Dummy->GetCombatComponent() ? Dummy->GetCombatComponent()->GetEquippedWeapon() : nullptr;
				if (!Dummy)
				{
					continue;
				}
				const USkeletalMeshComponent* Mesh = Dummy->GetMesh();
				const double FootZ = Mesh->GetComponentLocation().Z;
				const FVector Muzzle = Weapon ? Weapon->GetActorUpVector() : FVector::ForwardVector;
				const FVector Aim = Dummy->GetBaseAimRotation().Vector();
				Test->AddInfo(FString::Printf(TEXT("BODY %s %s 머리 %.0fcm 왼발 %.0fcm 오른발 %.0fcm 속도 %.0f 총구오차 %.0f도"), Step.Name, *GetNameSafe(Dummy->GetAgentClass()),
					Mesh->GetBoneLocation(TEXT("Head")).Z - FootZ, Mesh->GetBoneLocation(TEXT("L_Toe")).Z - FootZ, Mesh->GetBoneLocation(TEXT("R_Toe")).Z - FootZ,
					Dummy->GetVelocity().Size2D(), FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Muzzle | Aim, -1.0, 1.0)))));
			}
			FScreenshotRequest::RequestScreenshot(OutputDirectory / FString::Printf(TEXT("%02d_%s.png"), StepIndex, Step.Name), false, false);
		}

		FAutomationTestBase* Test = nullptr;
		FString OutputDirectory;
		TArray<TWeakObjectPtr<AValorCharacter>> Dummies;
		TArray<FVector> Origins;
		FVector LineupOrigin = FVector::ZeroVector;
		float FacingYaw = 0.0f;
		int32 StepIndex = 0;
		bool bStepActive = false;
		double StartTime = 0.0;
		double WaitUntil = 0.0;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorAgentBodyCaptureTool, "Valor.Tools.AgentBodyCapture", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorAgentBodyCaptureTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorAgentBodyTool::FCaptureCommand(this));
	return true;
}

#endif
