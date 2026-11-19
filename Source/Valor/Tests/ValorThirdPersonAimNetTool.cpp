#include "Components/SkeletalMeshComponent.h"
#include "Components/ValorCombatComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Player/ValorPlayerController.h"
#include "ShaderCompiler.h"
#include "Tests/ValorNetToolCommon.h"
#include "UnrealClient.h"
#include "ValorCharacter.h"
#include "Weapons/ValorWeaponBase.h"

#if WITH_DEV_AUTOMATION_TESTS

// =====================================================================================================
// 개발 도구: 3인칭 조준 정렬 네트워크 확인(데디 서버 + 클라 A·B, 데스매치)
// PIE와 같은 상황(데디 서버 + 클라 둘, 서로 머리를 겨눔)을 프로세스 셋으로 재현해 "상대 화면에서 내 총구가 상대 눈을 향하나"를 잰다.
// 단독 실행(ViewmodelCapture)의 더미는 복제를 거치지 않으므로, 복제된 피치·시뮬레이티드 프록시 경로는 이 도구로만 확인된다.
// 서버가 두 캐릭터에게 밴달을 주고 B를 A 앞 DistanceCm 거리로 옮긴다. A·B는 매 프레임 상대의 보이는 머리를 겨눈다(플레이 테스트와 같게).
// A·B는 각자 "상대 총"을 잰다(둘 다 상대가 시뮬레이티드 프록시): 총구와 내 카메라 사이 각도, 총구 선이 내 카메라를 비켜 가는 거리(위/오른쪽), 총의 기울기(cant).
// 그다음 B가 A에게 두 발을 쏜다(몸통, 머리 윗부분): 예측 탄착, 서버 명중 확인, 서버가 정한 부위.
// 저장 위치: Saved/ThirdPersonAimNet/ClientA.png, ClientB.png. 수치는 각 프로세스 로그의 "TPNET" 줄.
// 실행: Scripts/RunDediTool.sh ThirdPersonAimNet "/Game/Maps/ThridPersonExampleMap?game=DM"
// =====================================================================================================

// 유니티 빌드에서 다른 파일의 이름(DistanceCm 등)과 겹치지 않도록 이름 있는 네임스페이스에 둔다.
namespace ValorAimNetTool
{
	constexpr float DistanceCm = 300.0f;
	// 짝(두 캐릭터)을 찾은 뒤 재기 시작하는 시각. B는 A보다 늦게 들어와 늦게 짝을 찾는다.
	// A는 B가 들어오자마자 짝을 찾지만 B의 겨누기는 B가 이름을 받은 뒤 시작하므로 넉넉히 기다린다.
	constexpr double ClientBMeasureStartSeconds = 4.0;
	constexpr double ClientAMeasureStartSeconds = 10.0;
	constexpr double MeasureDurationSeconds = 3.0;
	// B가 몸통을 겨누기 시작하는 시각(B 기준). A 측정이 끝난 뒤여야 한다(A 기준 13초, B는 A보다 늦게 짝을 찾는다).
	constexpr double FireAimSeconds = ClientAMeasureStartSeconds + MeasureDurationSeconds + 1.0;

	using namespace ValorNetTool;

	FVector GetViewLocation(const AValorCharacter& Character)
	{
		FVector Location;
		FRotator Rotation;
		Character.GetWeaponViewPoint(Location, Rotation);
		return Location;
	}

	// 사람이 겨누는 곳 = 3인칭 메시의 보이는 머리 중심(head 뼈는 목·두개골 경계라 조금 위). 그 머신의 메시 자세 기준.
	FVector GetVisibleHeadLocation(const AValorCharacter& Character)
	{
		const USkeletalMeshComponent* Mesh = Character.GetMesh();
		return (Mesh && Mesh->DoesSocketExist(TEXT("head")))
			? Mesh->GetSocketLocation(TEXT("head")) + FVector(0.0f, 0.0f, 9.0f)
			: GetViewLocation(Character);
	}

	struct FAimNetStats
	{
		int32 Count = 0;
		float AngleSum = 0.0f;
		float AngleMax = 0.0f;
		float BaseAngleSum = 0.0f;
		FVector2D MissSum = FVector2D::ZeroVector;
		float CantSum = 0.0f;
		float AimErrorSum = 0.0f;
		float EyeHeightDiffSum = 0.0f;
		float HeadToEyeSum = 0.0f;
		int32 TickEnabledCount = 0;
	};

	class FValorThirdPersonAimNetCommand : public IAutomationLatentCommand
	{
	public:
		FValorThirdPersonAimNetCommand(FAutomationTestBase* InTest, ERole InRole)
			: Test(InTest)
			, Role(InRole)
		{
			OutputDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("ThirdPersonAimNet"));
			IFileManager::Get().MakeDirectory(*OutputDirectory, true);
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
				Test->AddError(FString::Printf(TEXT("TPNET %s 180초 안에 끝나지 않았습니다."), RoleName(Role)));
				return true;
			}

			UWorld* World = FindGameWorld();
			if (!World)
			{
				return false;
			}
			if (Role == ERole::Server)
			{
				return UpdateServer(*World);
			}
			if (!Join.Update(*World, Role))
			{
				return false;
			}

			APlayerController* PlayerController = GEngine->GetFirstLocalPlayerController(World);
			AValorCharacter* Local = PlayerController ? Cast<AValorCharacter>(PlayerController->GetPawn()) : nullptr;
			AValorCharacter* Other = FindCharacter(*World, OtherClientName(Role));
			if (Other && !Other->IsAlive())
			{
				Other = nullptr;
			}

			// 마지막 탄(머리)은 A를 처치하므로, A가 쓰러진 뒤에도 그 탄의 명중 확인 결과는 끝까지 본다.
			if (Local && !Other && Role == ERole::ClientB && FireWorldTime >= 0.0)
			{
				return UpdateFireCheck(*Local, Now - PairFoundTime);
			}

			if (!Local || !Other)
			{
				// 다 잰 뒤 상대가 쓰러지거나 나가면 그대로 끝낸다.
				return bReported;
			}

			if (PairFoundTime < 0.0)
			{
				PairFoundTime = Now;
				if (GShaderCompilingManager)
				{
					GShaderCompilingManager->FinishAllCompilation();
				}
			}

			const double Elapsed = Now - PairFoundTime;

			// 상대의 보이는 머리를 겨눈다. 컨트롤 회전은 이동 패킷으로 서버에 가고, 서버가 다시 복제 피치로 다른 머신에 보낸다.
			// B는 A가 다 잰 뒤 두 발을 쏜다(예측 탄착·서버 명중 확인·부위 확인): 몸통 중심, 그다음 보이는 머리 윗부분.
			const bool bFirePhase = Role == ERole::ClientB && Elapsed >= FireAimSeconds;
			const FVector MyView = GetViewLocation(*Local);
			const FVector AimTarget = bFirePhase ? GetFireTarget(*Other) : GetVisibleHeadLocation(*Other);
			PlayerController->SetControlRotation((AimTarget - MyView).Rotation());

			if (bFirePhase)
			{
				return UpdateFireCheck(*Local, Elapsed);
			}

			const double MeasureStart = Role == ERole::ClientA ? ClientAMeasureStartSeconds : ClientBMeasureStartSeconds;
			const double MeasureEnd = MeasureStart + MeasureDurationSeconds;
			if (Elapsed >= MeasureStart && Elapsed < MeasureEnd && Now >= NextSampleTime)
			{
				Sample(*Local, *Other, MyView);
				NextSampleTime = Now + 0.2;
			}

			if (Elapsed >= MeasureEnd && !bReported)
			{
				bReported = true;
				FScreenshotRequest::RequestScreenshot(OutputDirectory / FString::Printf(TEXT("%s.png"), RoleName(Role)), true, false);
				Report(*Local, *Other);
			}

			// A는 B가 사격 확인까지 마칠 때까지 기다린다(B의 머리 탄에 쓰러지면 위에서 끝난다).
			return Role == ERole::ClientA && Elapsed >= 90.0;
		}

	private:
		// 서버: 두 캐릭터가 모이면 같은 총을 주고 B를 A 정면 DistanceCm에 세운다. 클라가 둘 다 나가면 끝.
		bool UpdateServer(UWorld& World)
		{
			if (bPlaced)
			{
				return CountHumans(World) == 0;
			}
			AValorCharacter* A = FindCharacter(World, NameA());
			AValorCharacter* B = FindCharacter(World, NameB());
			if (!A || !B)
			{
				return false;
			}
			if (UClass* WeaponClass = LoadObject<UClass>(nullptr, TEXT("/Game/Valor/Gun/BP_Vandal.BP_Vandal_C")))
			{
				A->GetCombatComponent()->GiveWeapon(WeaponClass, true, true);
				B->GetCombatComponent()->GiveWeapon(WeaponClass, true, true);
			}
			const FVector Forward = FRotator(0.0f, A->GetActorRotation().Yaw, 0.0f).Vector();
			B->TeleportTo(A->GetActorLocation() + (Forward * DistanceCm), (-Forward).Rotation());
			Test->AddInfo(TEXT("TPNET Server: gave vandals, placed B in front of A"));
			bPlaced = true;
			return false;
		}

		// 사격 확인 순서. 몸통(40 피해) 뒤 머리(160 피해, 실드 포함 150을 넘어 처치)라 머리는 마지막이어야 한다.
		// 머리 윗부분(보이는 머리 중심 + 6cm)은 뼈 판정 전 고정 상자에서 빗나가던 곳이다.
		struct FFireShot
		{
			const TCHAR* Label;
			EValorHitZone ExpectedZone;
		};
		static constexpr int32 NumFireShots = 2;
		static const FFireShot& GetFireShot(int32 Index)
		{
			static const FFireShot Shots[NumFireShots] = {{TEXT("body"), EValorHitZone::Body}, {TEXT("head-top"), EValorHitZone::Head}};
			return Shots[Index];
		}

		FVector GetFireTarget(const AValorCharacter& Other) const
		{
			return FireShotIndex == 0 ? Other.GetActorLocation() + FVector(0.0f, 0.0f, 20.0f) : GetVisibleHeadLocation(Other) + FVector(0.0f, 0.0f, 6.0f);
		}

		// 클라: 겨눈 뒤 0.5초 기다려(반동 회복·조준 복제) 한 발 쏘고, 예측 탄착이 캐릭터에 맞았는지, 서버 명중 확인(히트마커)이 왔는지,
		// 서버가 정한 부위가 기대와 같은지 본다.
		bool UpdateFireCheck(AValorCharacter& Local, double Elapsed)
		{
			UWorld* World = Local.GetWorld();
			const AValorPlayerController* ValorController = Cast<AValorPlayerController>(Local.GetController());
			if (FireWorldTime < 0.0)
			{
				if (Elapsed < FireAimSeconds + 0.5 + (FireShotIndex * 1.5))
				{
					return false;
				}

				FireWorldTime = World->GetTimeSeconds();
				Local.HandleFireInputPressed();
				Local.HandleFireInputReleased();
				return false;
			}

			const bool bConfirmed = ValorController && ValorController->GetLastHitConfirmTime() >= FireWorldTime;
			if (!bConfirmed && World->GetTimeSeconds() - FireWorldTime < 1.0)
			{
				return false;
			}

			const FFireShot& Shot = GetFireShot(FireShotIndex);
			const FValorShotEffects& Predicted = Local.GetCombatComponent()->GetLastLocalShotEffects();
			const bool bPredictedHit = Predicted.Impacts.Num() > 0 && Predicted.Impacts[0].bHitCharacter;
			const EValorHitZone Zone = bConfirmed ? ValorController->GetLastHitConfirm().HitZone : EValorHitZone::None;
			Test->AddInfo(FString::Printf(TEXT("TPNET ClientB fire %s: predictedHitCharacter=%d serverConfirm=%d zone=%d(expected %d) damage=%.0f"),
				Shot.Label, bPredictedHit ? 1 : 0, bConfirmed ? 1 : 0, static_cast<int32>(Zone), static_cast<int32>(Shot.ExpectedZone),
				bConfirmed ? ValorController->GetLastHitConfirm().Damage : 0.0f));
			if (!bPredictedHit || !bConfirmed || Zone != Shot.ExpectedZone)
			{
				Test->AddError(FString::Printf(TEXT("TPNET ClientB fire %s: 예측 탄착, 서버 명중 확인, 부위 중 하나가 기대와 다릅니다."), Shot.Label));
			}

			FireWorldTime = -1.0;
			return ++FireShotIndex >= NumFireShots;
		}

		void Sample(const AValorCharacter& Local, const AValorCharacter& Other, const FVector& MyView)
		{
			const AValorWeaponBase* OtherWeapon = Other.GetCombatComponent() ? Other.GetCombatComponent()->GetEquippedWeapon() : nullptr;
			const USceneComponent* ItemRoot = OtherWeapon ? OtherWeapon->GetRootComponent() : nullptr;
			const USceneComponent* Hand = ItemRoot ? ItemRoot->GetAttachParent() : nullptr;
			if (!ItemRoot || !Hand)
			{
				return;
			}

			const FVector Grip = ItemRoot->GetComponentLocation();
			const FQuat WeaponRotation = ItemRoot->GetComponentQuat();
			const FVector Muzzle = WeaponRotation.RotateVector(FVector::UpVector);
			const FVector ToView = MyView - Grip;
			const float Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Muzzle | ToView.GetSafeNormal(), -1.0f, 1.0f)));

			// 총구 선이 내 카메라를 비켜 가는 거리(내 화면 기준 위/오른쪽, cm).
			const FVector Closest = Grip + (Muzzle * (ToView | Muzzle));
			FVector MyLocation;
			FRotator MyRotation;
			Local.GetWeaponViewPoint(MyLocation, MyRotation);
			const FRotationMatrix MyFrame(MyRotation);
			const FVector Miss = Closest - MyView;

			// 손 자세만의 총구(보정 전).
			const FQuat HandRotation = Hand->GetSocketQuaternion(ItemRoot->GetAttachSocketName());
			const FVector BaseMuzzle = (HandRotation * Other.GetThirdPersonWeaponRotation()).RotateVector(FVector::UpVector);
			const float BaseAngle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(BaseMuzzle | ToView.GetSafeNormal(), -1.0f, 1.0f)));

			// 기울기: 총의 위(리그 -Y)가 "총구 기준 수직면"에서 얼마나 돌아가 있나. 양수 = 총구 방향으로 볼 때 시계 방향.
			const FVector GunUp = WeaponRotation.RotateVector(-FVector::RightVector);
			const FVector LevelUp = (FVector::UpVector - (Muzzle * (FVector::UpVector | Muzzle))).GetSafeNormal();
			const float Cant = FMath::RadiansToDegrees(FMath::Atan2((LevelUp ^ GunUp) | Muzzle, LevelUp | GunUp));

			// 상대의 (이 머신에 복제된) 조준 방향과 내 눈 사이 각도. 머리를 겨누므로 머리-눈 거리만큼은 원래 벌어진다.
			const FVector OtherEye = Other.GetPawnViewLocation();
			const float AimError = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Other.GetBaseAimRotation().Vector() | (MyView - OtherEye).GetSafeNormal(), -1.0f, 1.0f)));

			++Stats.Count;
			Stats.AngleSum += Angle;
			Stats.AngleMax = FMath::Max(Stats.AngleMax, Angle);
			Stats.BaseAngleSum += BaseAngle;
			Stats.MissSum += FVector2D(Miss | MyFrame.GetUnitAxis(EAxis::Z), Miss | MyFrame.GetUnitAxis(EAxis::Y));
			Stats.CantSum += Cant;
			Stats.AimErrorSum += AimError;
			Stats.EyeHeightDiffSum += GetViewLocation(Other).Z - OtherEye.Z;
			Stats.HeadToEyeSum += FVector::Dist(GetVisibleHeadLocation(Other), GetViewLocation(Other));
			Stats.TickEnabledCount += OtherWeapon->IsActorTickEnabled() ? 1 : 0;
		}

		void Report(const AValorCharacter& Local, const AValorCharacter& Other)
		{
			if (Stats.Count == 0)
			{
				Test->AddError(FString::Printf(TEXT("TPNET %s: 상대 총을 재지 못했습니다(상대가 총을 들고 있지 않음)."), RoleName(Role)));
				return;
			}

			const float N = static_cast<float>(Stats.Count);
			Test->AddInfo(FString::Printf(
				TEXT("TPNET %s samples=%d dist=%.0fcm angle=%.2fdeg(max %.2f) base=%.2fdeg miss(up=%.1fcm right=%.1fcm) cant=%.1fdeg aimVsMyEye=%.2fdeg otherHeadToEye=%.1fcm cameraMinusPawnEyeZ=%.1fcm tick=%d/%d otherRole=%d"),
				RoleName(Role), Stats.Count, FVector::Dist(GetViewLocation(Local), GetViewLocation(Other)),
				Stats.AngleSum / N, Stats.AngleMax, Stats.BaseAngleSum / N,
				Stats.MissSum.X / N, Stats.MissSum.Y / N, Stats.CantSum / N, Stats.AimErrorSum / N, Stats.HeadToEyeSum / N, Stats.EyeHeightDiffSum / N,
				Stats.TickEnabledCount, Stats.Count, static_cast<int32>(Other.GetLocalRole())));
		}

		FAutomationTestBase* Test = nullptr;
		ERole Role = ERole::Server;
		FClientJoin Join;
		bool bPlaced = false;
		FString OutputDirectory;
		FAimNetStats Stats;
		double StartTime = -1.0;
		double PairFoundTime = -1.0;
		double NextSampleTime = 0.0;
		bool bReported = false;
		double FireWorldTime = -1.0;
		int32 FireShotIndex = 0;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorThirdPersonAimNetServerTool, "Valor.Tools.ThirdPersonAimNet.Server", EAutomationTestFlags::ServerContext | EAutomationTestFlags::ProductFilter)
bool FValorThirdPersonAimNetServerTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorAimNetTool::FValorThirdPersonAimNetCommand(this, ValorNetTool::ERole::Server));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorThirdPersonAimNetClientATool, "Valor.Tools.ThirdPersonAimNet.ClientA", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorThirdPersonAimNetClientATool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorAimNetTool::FValorThirdPersonAimNetCommand(this, ValorNetTool::ERole::ClientA));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorThirdPersonAimNetClientBTool, "Valor.Tools.ThirdPersonAimNet.ClientB", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorThirdPersonAimNetClientBTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorAimNetTool::FValorThirdPersonAimNetCommand(this, ValorNetTool::ERole::ClientB));
	return true;
}

#endif
