#include "Components/SkeletalMeshComponent.h"
#include "Components/ValorAbilityCastComponent.h"
#include "Components/ValorViewEffectsComponent.h"
#include "Engine/SkeletalMesh.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Player/ValorPlayerState.h"
#include "Tests/ValorNetToolCommon.h"
#include "UnrealClient.h"
#include "ValorGameState.h"
#include "World/ValorAgentEffects.h"

#if WITH_DEV_AUTOMATION_TESTS

// =====================================================================================================
// 개발 도구: 요원 외형·스킬의 네트워크 확인(데디 서버 + 클라 A·B)
//   요원 선택에서 A는 Omen, B는 Breach를 고른다. 세 프로세스 모두에서 두 사람의 몸이 고른 요원인지 본다.
//   교전에서 A가 실제 키로 연막·근시 파동·순간이동을, B가 어지러움 파동을 쓴다. 손 상태와 효과가 상대 화면에 보이고,
//   상태 이상은 맞은 사람에게만 가는지 본다. 그다음 A가 교전 중에 Phoenix·Brimstone으로 바뀌어도 외형이 양쪽에서 바뀌고,
//   Phoenix 궁극기로 죽음에서 돌아오고, Brimstone 지도 연막이 고른 자리에 생기는지 본다.
// 로그는 AGENTNET으로 시작한다. 실행:
//   Scripts/RunDediTool.sh AgentNet "/Game/Maps/ThridPersonExampleMap?Lobby=1?MinPlayers=2?LobbyCountdown=2?SelectTime=12?BuyTime=5?RoundTime=60?RoundEndTime=4"
// =====================================================================================================

namespace ValorAgentNetTool
{
	using namespace ValorNetTool;

	class FValorAgentNetCommand : public IAutomationLatentCommand
	{
	public:
		FValorAgentNetCommand(FAutomationTestBase* InTest, ERole InRole)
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
				Test->AddError(FString::Printf(TEXT("AGENTNET %s 150초 안에 끝나지 않았습니다."), RoleName(Role)));
				return true;
			}

			World = FindGameWorld();
			if (!World || (Role != ERole::Server && !Join.Update(*World, Role)))
			{
				return false;
			}
			if (bReported)
			{
				return Role != ERole::Server || CountHumans(*World) == 0 || Now - ReportTime > 15.0;
			}

			const AValorGameState* GameState = World->GetGameState<AValorGameState>();
			StateA = FindPlayerState<AValorPlayerState>(*World, NameA());
			StateB = FindPlayerState<AValorPlayerState>(*World, NameB());
			Controller = Role == ERole::Server ? nullptr : Cast<AValorPlayerController>(GEngine->GetFirstLocalPlayerController(World));
			if (!GameState || !StateA || !StateB)
			{
				return false;
			}

			if (GameState->GetRoundPhase() == EValorRoundPhase::AgentSelect)
			{
				PickAgent(Now, *GameState);
				return false;
			}
			A = Cast<AValorCharacter>(StateA->GetPawn());
			B = Cast<AValorCharacter>(StateB->GetPawn());
			if (GameState->GetRoundNumber() != 1 || !A || !B)
			{
				return false;
			}
			if (GameState->GetRoundPhase() == EValorRoundPhase::BuyPhase && Role == ERole::Server && !bPrepared)
			{
				bPrepared = true;
				StateA->SetCredits(9000);
				StateB->SetCredits(9000);
			}
			if (GameState->GetRoundPhase() != EValorRoundPhase::Combat)
			{
				return false;
			}
			if (CombatStartTime < 0.0)
			{
				CombatStartTime = Now;
				BuildSchedule();
			}

			if (PendingRelease.IsValid())
			{
				Release(PendingRelease);
				PendingRelease = FKey();
			}
			Observe();
			while (Schedule.IsValidIndex(NextEvent) && Now - CombatStartTime >= Schedule[NextEvent].Time)
			{
				Schedule[NextEvent].Run();
				++NextEvent;
			}
			if (!Schedule.IsValidIndex(NextEvent))
			{
				bReported = true;
				ReportTime = Now;
			}
			return false;
		}

	private:
		struct FEvent
		{
			double Time = 0.0;
			TFunction<void()> Run;
		};

		void At(double Time, TFunction<void()> Run) { Schedule.Add({Time, Run}); }

		void Expect(bool bCondition, const TCHAR* What)
		{
			if (bCondition)
			{
				Test->AddInfo(FString::Printf(TEXT("AGENTNET %s 통과: %s"), RoleName(Role), What));
			}
			else
			{
				Test->AddError(FString::Printf(TEXT("AGENTNET %s 실패: %s"), RoleName(Role), What));
			}
		}

		void Press(FKey Key) const { Controller->InputKey(FInputKeyParams(Key, IE_Pressed, 1.0, false)); }
		void Release(FKey Key) const { Controller->InputKey(FInputKeyParams(Key, IE_Released, 0.0, false)); }
		void Tap(FKey Key)
		{
			Press(Key);
			PendingRelease = Key;
		}

		void Shot(const TCHAR* Name) const
		{
			FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("AgentNet") / (FString(RoleName(Role)) + TEXT("_") + Name + TEXT(".png"))), true, false);
		}

		// 1초마다 다시 보낸다(이름을 막 바꾼 직후에는 서버의 선택 단계가 아직일 수 있다).
		void PickAgent(double Now, const AValorGameState& GameState)
		{
			if (!Controller || Now - LastPickTime < 1.0)
			{
				return;
			}
			LastPickTime = Now;
			const FString Wanted = Role == ERole::ClientA ? TEXT("Omen") : TEXT("Breach");
			for (const TSubclassOf<UValorAgentDefinition>& Agent : GameState.GetAgentRoster())
			{
				if (Agent && Agent->GetDefaultObject<UValorAgentDefinition>()->DisplayName.ToString() == Wanted)
				{
					Controller->ServerSelectAgent(Agent);
					Controller->ServerLockAgent();
				}
			}
		}

		static FString BodyName(const AValorCharacter* Character)
		{
			return Character ? GetNameSafe(Character->GetMesh()->GetSkeletalMeshAsset()) : FString(TEXT("none"));
		}

		static bool IsUsingBodyAnimation(const AValorCharacter* Character)
		{
			const UAnimInstance* Instance = Character ? Character->GetMesh()->GetAnimInstance() : nullptr;
			return Instance && Instance->GetClass()->GetName().Contains(TEXT("ValorAgentBody"));
		}

		void ExpectBodies(const TCHAR* When, const TCHAR* WantedA, const TCHAR* WantedB)
		{
			Test->AddInfo(FString::Printf(TEXT("AGENTNET %s bodies %s: A=%s B=%s"), RoleName(Role), When, *BodyName(A), *BodyName(B)));
			Expect(BodyName(A) == WantedA && BodyName(B) == WantedB, *FString::Printf(TEXT("%s: 두 사람의 외형"), When));
			if (Role != ERole::Server)
			{
				Expect(IsUsingBodyAnimation(A) && IsUsingBodyAnimation(B), *FString::Printf(TEXT("%s: 요원 몸 애니메이션"), When));
			}
		}

		template <typename T>
		int32 Count() const
		{
			int32 Number = 0;
			for (TActorIterator<T> It(World); It; ++It)
			{
				++Number;
			}
			return Number;
		}

		// 잠깐 보였다 사라지는 것은 매 프레임 지켜본다.
		void Observe()
		{
			bSawHandA |= A->GetAbilityCastComponent()->IsHandBusy();
			bSawHandB |= B->GetAbilityCastComponent()->IsHandBusy();
			bSawNight |= Count<AValorSmokeCloud_Night>() > 0;
			bSawGloom |= Count<AValorGloomWave>() > 0;
			bSawSwell |= Count<AValorGroundWave_Swell>() > 0;
			bSawReturn |= Count<AValorFlameReturn>() > 0;
			MaxSmokeCalls = FMath::Max(MaxSmokeCalls, Count<AValorSmokeCloud_Call>());
			if (Controller)
			{
				MaxNearsight = FMath::Max(MaxNearsight, Controller->GetViewEffects()->GetNearsightAlpha());
				MaxDaze = FMath::Max(MaxDaze, Controller->GetViewEffects()->GetDazeAlpha());
			}
		}

		void BuildSchedule()
		{
			const bool bIsServer = Role == ERole::Server;
			const bool bIsA = Role == ERole::ClientA;
			const bool bIsB = Role == ERole::ClientB;

			At(0.2, [this, bIsServer]()
			{
				if (bIsServer)
				{
					Home = FVector(StateA->GetPawn()->GetActorLocation());
					// 두 사람을 마주 세운다. 사이에는 아무것도 없다.
					B->TeleportTo(A->GetActorLocation() + FVector(900.0, 0.0, 0.0), FRotator(0.0, 180.0, 0.0));
					StateA->SetAbilityCharges(EValorAbilitySlot::Ability1, 2);
					StateA->SetAbilityCharges(EValorAbilitySlot::Ability2, 1);
				}
			});
			At(1.0, [this, bIsA, bIsB]()
			{
				Home = A->GetActorLocation();
				if (bIsA)
				{
					Controller->SetControlRotation(FRotator(0.0, 0.0, 0.0));
				}
				if (bIsB)
				{
					Controller->SetControlRotation(FRotator(0.0, 180.0, 0.0));
				}
				ExpectBodies(TEXT("교전 시작"), TEXT("Omen"), TEXT("Breach"));
			});
			At(1.2, [this, bIsServer]() { if (!bIsServer) { Shot(TEXT("Bodies")); } });

			// A(Omen): E로 연막 구체. 앞으로 조금 늘려 던진다.
			At(1.5, [this, bIsA]() { if (bIsA) { Tap(EKeys::E); } });
			At(2.1, [this, bIsA]() { if (bIsA) { Controller->SetControlRotation(FRotator(20.0, -40.0, 0.0)); } });
			At(2.3, [this, bIsA, bIsB]()
			{
				if (bIsA)
				{
					const FValorAbilityPreview* Preview = A->GetAbilityCastComponent()->GetPreview();
					PreviewLocation = Preview ? Preview->Location : FVector::ZeroVector;
					Tap(EKeys::E);
				}
				if (bIsB)
				{
					Expect(bSawHandA, TEXT("상대가 스킬을 든 것이 보임"));
				}
			});
			At(4.8, [this, bIsA]()
			{
				Expect(bSawNight, TEXT("Omen E: 연막이 보임"));
				if (bIsA)
				{
					double Offset = 1.0e9;
					for (TActorIterator<AValorSmokeCloud_Night> It(World); It; ++It)
					{
						Offset = FVector::Dist(It->GetActorLocation(), PreviewLocation);
					}
					Test->AddInfo(FString::Printf(TEXT("AGENTNET ClientA orb offset from preview %.0fcm, charges=%d"), Offset, StateA->GetAbilityCharges(EValorAbilitySlot::Signature)));
					Expect(Offset < 60.0, TEXT("Omen E: 미리 본 자리에 생김"));
					Controller->SetControlRotation(FRotator::ZeroRotator);
				}
			});

			// A: Q로 근시 파동을 B에게.
			At(5.0, [this, bIsA]() { if (bIsA) { Tap(EKeys::Q); } });
			At(5.8, [this, bIsA]() { if (bIsA) { Tap(EKeys::LeftMouseButton); } });
			At(7.45, [this, bIsB]() { if (bIsB) { Shot(TEXT("Nearsight")); } });
			At(7.5, [this, bIsA, bIsB]()
			{
				Expect(bSawGloom, TEXT("Omen Q: 파동이 보임"));
				if (bIsA || bIsB)
				{
					Test->AddInfo(FString::Printf(TEXT("AGENTNET %s nearsight=%.2f"), RoleName(Role), MaxNearsight));
					Expect(bIsB ? MaxNearsight > 0.9f : MaxNearsight == 0.0f, TEXT("Omen Q: 맞은 사람만 시야가 막힘"));
				}
			});

			// B(Breach): E를 충전해 A에게.
			At(8.0, [this, bIsB]() { if (bIsB) { Tap(EKeys::E); } });
			At(8.9, [this, bIsB]() { if (bIsB) { Press(EKeys::LeftMouseButton); } });
			At(9.3, [this, bIsB]() { if (bIsB) { Release(EKeys::LeftMouseButton); } });
			At(11.0, [this, bIsA]() { if (bIsA) { Shot(TEXT("Daze")); } });
			At(11.4, [this, bIsA, bIsB]()
			{
				Expect(bSawHandB && bSawSwell, TEXT("Breach E: 손과 파동이 보임"));
				if (bIsA || bIsB)
				{
					Test->AddInfo(FString::Printf(TEXT("AGENTNET %s daze=%.2f"), RoleName(Role), MaxDaze));
					Expect(bIsA ? MaxDaze > 0.9f : MaxDaze == 0.0f, TEXT("Breach E: 맞은 사람만 어지러움"));
				}
			});

			// A: C로 옆(+X 반대)으로 순간이동.
			At(13.5, [this, bIsA]()
			{
				BeforeStep = A->GetActorLocation();
				if (bIsA)
				{
					Controller->SetControlRotation(FRotator(-12.0, 60.0, 0.0));
					Tap(EKeys::C);
				}
			});
			At(14.4, [this, bIsA]() { if (bIsA) { Tap(EKeys::LeftMouseButton); } });
			At(16.2, [this]()
			{
				Test->AddInfo(FString::Printf(TEXT("AGENTNET %s A moved %.0fcm"), RoleName(Role), FVector::Dist2D(BeforeStep, A->GetActorLocation())));
				Expect(FVector::Dist2D(BeforeStep, A->GetActorLocation()) > 400.0, TEXT("Omen C: 이동한 자리가 보임"));
			});

			// 교전 중 요원 변경: 외형이 양쪽에서 바뀐다.
			At(16.5, [this, bIsA]() { if (bIsA) { Controller->ValorAgent(TEXT("Phoenix")); Controller->ValorUltPoints(7); } });
			At(17.5, [this]() { ExpectBodies(TEXT("Phoenix로 바꾼 뒤"), TEXT("Phoenix3P"), TEXT("Breach")); });
			At(17.6, [this, bIsA]() { BeforeStep = A->GetActorLocation(); if (bIsA) { Tap(EKeys::X); } });
			At(18.8, [this, bIsServer]() { if (bIsServer) { A->TeleportTo(A->GetActorLocation() + FVector(-400.0, 0.0, 0.0), A->GetActorRotation()); } });
			At(19.4, [this, bIsServer]() { if (bIsServer) { A->KillByEnvironment(nullptr); } });
			At(20.4, [this]()
			{
				const double Offset = FVector::Dist2D(BeforeStep, A->GetActorLocation());
				Test->AddInfo(FString::Printf(TEXT("AGENTNET %s return: marker=%d alive=%d offset=%.0fcm"), RoleName(Role), bSawReturn ? 1 : 0, A->IsAlive() ? 1 : 0, Offset));
				Expect(bSawReturn && A->IsAlive() && Offset < 80.0, TEXT("Phoenix X: 죽지 않고 표시한 자리로 돌아옴"));
			});

			// 지도 스킬: 고른 자리에 연막 둘.
			At(20.6, [this, bIsA]() { if (bIsA) { Controller->ValorAgent(TEXT("Brimstone")); } });
			At(21.4, [this, bIsServer]()
			{
				ExpectBodies(TEXT("Brimstone으로 바꾼 뒤"), TEXT("Brimstone"), TEXT("Breach"));
				if (bIsServer)
				{
					StateA->SetAbilityCharges(EValorAbilitySlot::Signature, 3);
				}
			});
			At(22.0, [this, bIsA]() { if (bIsA) { Tap(EKeys::E); } });
			At(22.8, [this, bIsA]()
			{
				if (bIsA)
				{
					UValorAbilityCastComponent* Cast = A->GetAbilityCastComponent();
					Expect(Cast->IsMapOpen() && Controller->bShowMouseCursor, TEXT("Brimstone E: 지도와 커서"));
					Cast->SelectMapPoint(FVector2D(Home) + FVector2D(600.0, 0.0));
					Cast->SelectMapPoint(FVector2D(Home) + FVector2D(600.0, 700.0));
					Shot(TEXT("Map"));
				}
			});
			At(23.2, [this, bIsA]() { if (bIsA) { Tap(EKeys::RightMouseButton); } });
			At(25.5, [this]()
			{
				double Offset = 1.0e9;
				for (TActorIterator<AValorSmokeCloud_Call> It(World); It; ++It)
				{
					Offset = FMath::Min(Offset, FVector::Dist2D(It->GetActorLocation(), Home + FVector(600.0, 0.0, 0.0)));
				}
				Test->AddInfo(FString::Printf(TEXT("AGENTNET %s smokes=%d offset=%.0fcm"), RoleName(Role), MaxSmokeCalls, Offset));
				Expect(MaxSmokeCalls == 2 && Offset < 30.0, TEXT("Brimstone E: 고른 두 곳에 연막"));
			});
			At(26.0, []() {});
		}

		FAutomationTestBase* Test = nullptr;
		ERole Role;
		FClientJoin Join;
		double StartTime = -1.0;
		double CombatStartTime = -1.0;
		double LastPickTime = -10.0;
		double ReportTime = 0.0;
		bool bPrepared = false;
		bool bReported = false;
		TArray<FEvent> Schedule;
		int32 NextEvent = 0;
		FKey PendingRelease;

		UWorld* World = nullptr;
		AValorPlayerController* Controller = nullptr;
		AValorPlayerState* StateA = nullptr;
		AValorPlayerState* StateB = nullptr;
		AValorCharacter* A = nullptr;
		AValorCharacter* B = nullptr;

		FVector Home = FVector::ZeroVector;
		FVector PreviewLocation = FVector::ZeroVector;
		FVector BeforeStep = FVector::ZeroVector;
		bool bSawHandA = false;
		bool bSawHandB = false;
		bool bSawNight = false;
		bool bSawGloom = false;
		bool bSawSwell = false;
		bool bSawReturn = false;
		int32 MaxSmokeCalls = 0;
		float MaxNearsight = 0.0f;
		float MaxDaze = 0.0f;
	};
}

#define VALOR_AGENT_NET_TOOL(RoleValue, Context) \
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorAgentNet##RoleValue##Tool, "Valor.Tools.AgentNet." #RoleValue, EAutomationTestFlags::Context | EAutomationTestFlags::ProductFilter) \
bool FValorAgentNet##RoleValue##Tool::RunTest(const FString& Parameters) \
{ \
	ADD_LATENT_AUTOMATION_COMMAND(ValorAgentNetTool::FValorAgentNetCommand(this, ValorNetTool::ERole::RoleValue)); \
	return true; \
}

VALOR_AGENT_NET_TOOL(Server, ServerContext)
VALOR_AGENT_NET_TOOL(ClientA, ClientContext)
VALOR_AGENT_NET_TOOL(ClientB, ClientContext)

#undef VALOR_AGENT_NET_TOOL

#endif
