#include "AbilitySystem/Attributes/ValorCombatAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/ValorAbilityCastComponent.h"
#include "Components/ValorCombatComponent.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Player/ValorBotController.h"
#include "Player/ValorPlayerController.h"
#include "Player/ValorPlayerState.h"
#include "UI/ValorHUD.h"
#include "UnrealClient.h"
#include "ValorCharacter.h"
#include "ValorGameState.h"
#include "World/ValorAgentEffects.h"

#if WITH_DEV_AUTOMATION_TESTS

// =====================================================================================================
// 개발 도구: 요원 하나의 스킬 넷을 실제 키·마우스로 하나씩 써 본다(혼자 + 허수아비 적 봇, 단독 실행 = 서버 권한).
//   요원마다 도구가 따로 있다: AgentKitsBrimstone, AgentKitsOmen, AgentKitsBreach, AgentKitsPhoenix. 서로 상관없어 동시에 돌려도 된다.
//   효과(회복·피해·연막·섬광·어지러움·순간이동·되돌아오기), 충전 소모, 재충전, 구매 단계 제한, 다음 라운드 정리를 확인하고
//   스킬마다 화면을 저장한다. 저장 위치: Saved/AgentKits. 로그는 KIT로 시작한다.
// 실행:
//   UnrealEditor.exe Valor.uproject "/Game/Maps/ThridPersonExampleMap?game=Match?PreMatchTime=12?SelectTime=1?BuyTime=100?RoundTime=60?RoundEndTime=2"
//     -game -windowed -ResX=1280 -ResY=720 -ExecCmds="Automation RunTests Valor.Tools.AgentKitsOmen; Quit"
// =====================================================================================================

namespace ValorAgentKitsTool
{
	class FValorAgentKitsCommand : public IAutomationLatentCommand
	{
	public:
		FValorAgentKitsCommand(FAutomationTestBase* InTest, const FString& InAgent)
			: Test(InTest)
			, AgentName(InAgent)
		{
			OutputDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("AgentKits"));
			IFileManager::Get().MakeDirectory(*OutputDirectory, true);
			BuildSteps();
		}

		virtual bool Update() override
		{
			const double Now = FPlatformTime::Seconds();
			if (StartTime < 0.0)
			{
				StartTime = Now;
				StepStartTime = Now;
			}

			World = nullptr;
			for (const FWorldContext& WorldContext : GEngine->GetWorldContexts())
			{
				if (WorldContext.WorldType == EWorldType::Game && WorldContext.World())
				{
					World = WorldContext.World();
				}
			}
			GameState = World ? World->GetGameState<AValorGameState>() : nullptr;
			Controller = World ? Cast<AValorPlayerController>(GEngine->GetFirstLocalPlayerController(World)) : nullptr;
			PlayerState = Controller ? Controller->GetPlayerState<AValorPlayerState>() : nullptr;
			Me = Controller ? Cast<AValorCharacter>(Controller->GetPawn()) : nullptr;
			if (Now - StartTime > 110.0)
			{
				Test->AddError(FString::Printf(TEXT("KIT 110초 안에 끝나지 않았습니다(%s)."), Steps.IsValidIndex(Index) ? *Steps[Index].Name : TEXT("끝")));
				return true;
			}
			if (!GameState || !PlayerState || !Me)
			{
				return false;
			}

			// 짧게 누른 키는 다음 업데이트에 뗀다(같은 프레임에 누르고 떼면 입력 시스템이 누름을 못 본다).
			if (PendingRelease.IsValid())
			{
				Release(PendingRelease);
				PendingRelease = FKey();
			}

			Enemy = nullptr;
			for (TActorIterator<AValorCharacter> It(World); It; ++It)
			{
				if (*It != Me && It->IsAlive() && ValorTeams::GetTeamOf(*It) != ValorTeams::GetTeamOf(Me))
				{
					Enemy = *It;
				}
			}

			while (Steps.IsValidIndex(Index))
			{
				const FStep& Step = Steps[Index];
				if (Now - StepStartTime < Step.Delay)
				{
					return false;
				}
				if (!Step.Run())
				{
					// 조건을 기다리는 단계. 너무 오래 걸리면 실패로 적고 다음으로 간다.
					if (Now - StepStartTime < Step.Delay + Step.Timeout)
					{
						return false;
					}
					Test->AddError(FString::Printf(TEXT("KIT 실패(시간 초과): %s"), *Step.Name));
				}
				++Index;
				StepStartTime = Now;
				if (Steps.IsValidIndex(Index) && Steps[Index].Delay > 0.0)
				{
					return false;
				}
			}
			Test->AddInfo(FString::Printf(TEXT("KIT 캡처 저장 위치: %s"), *OutputDirectory));
			return true;
		}

	private:
		struct FStep
		{
			FString Name;
			double Delay = 0.0;
			double Timeout = 0.0;
			TFunction<bool()> Run;
		};

		// === 단계 만들기 ===
		void Do(double Delay, TFunction<void()> Run)
		{
			Steps.Add({FString(), Delay, 0.0, [Run]() { Run(); return true; }});
		}

		void WaitFor(const TCHAR* Name, double Timeout, TFunction<bool()> Condition)
		{
			Steps.Add({Name, 0.0, Timeout, Condition});
		}

		void Check(double Delay, const TCHAR* Name, TFunction<bool()> Condition)
		{
			const FString NameCopy(Name);
			Steps.Add({NameCopy, Delay, 0.0, [this, NameCopy, Condition]()
			{
				const bool bPassed = Condition();
				if (bPassed)
				{
					Test->AddInfo(FString::Printf(TEXT("KIT 통과: %s"), *NameCopy));
				}
				else
				{
					Test->AddError(FString::Printf(TEXT("KIT 실패: %s"), *NameCopy));
				}
				return true;
			}});
		}

		void Shot(double Delay, const TCHAR* Name)
		{
			const FString NameCopy(Name);
			Do(Delay, [this, NameCopy]() { FScreenshotRequest::RequestScreenshot(OutputDirectory / (NameCopy + TEXT(".png")), true, false); });
			// 다음 단계가 화면을 바꾸기 전에 찍히도록 조금 쉰다.
			Do(0.12, []() {});
		}

		void Key(FKey InKey, double Delay = 0.1)
		{
			Do(Delay, [this, InKey]() { Tap(InKey); });
		}

		// === 입력과 상태 ===
		void Press(FKey InKey) const { Controller->InputKey(FInputKeyParams(InKey, IE_Pressed, 1.0, false)); }
		void Release(FKey InKey) const { Controller->InputKey(FInputKeyParams(InKey, IE_Released, 0.0, false)); }
		void Tap(FKey InKey)
		{
			Press(InKey);
			PendingRelease = InKey;
		}

		UValorAbilityCastComponent& Hand() const { return *Me->GetAbilityCastComponent(); }
		int32 Charges(EValorAbilitySlot Slot) const { return PlayerState->GetAbilityCharges(Slot); }
		static float GetHealth(const AValorCharacter* Character)
		{
			return Character ? Character->GetAbilitySystemComponent()->GetNumericAttribute(UValorCombatAttributeSet::GetHealthAttribute()) : -1.0f;
		}
		static void SetHealth(AValorCharacter* Character, float Health)
		{
			if (Character)
			{
				Character->GetAbilitySystemComponent()->SetNumericAttributeBase(UValorCombatAttributeSet::GetHealthAttribute(), Health);
			}
		}

		template <typename T>
		T* Find() const
		{
			T* Found = nullptr;
			for (TActorIterator<T> It(World); It; ++It)
			{
				Found = *It;
			}
			return Found;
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

		FVector Forward() const { return FRotator(0.0, HomeRotation.Yaw, 0.0).Vector(); }
		FVector Right() const { return FRotationMatrix(FRotator(0.0, HomeRotation.Yaw, 0.0)).GetUnitAxis(EAxis::Y); }

		void GoHome()
		{
			Me->GetCharacterMovement()->StopMovementImmediately();
			Me->TeleportTo(Home, HomeRotation);
			Controller->SetControlRotation(HomeRotation);
		}

		void PlaceEnemy(double ForwardCm, double RightCm = 0.0)
		{
			if (Enemy)
			{
				Enemy->GetCharacterMovement()->StopMovementImmediately();
				Enemy->TeleportTo(Home + (Forward() * ForwardCm) + (Right() * RightCm), (-Forward()).Rotation());
				if (Enemy->GetController())
				{
					Enemy->GetController()->SetControlRotation((-Forward()).Rotation());
				}
				// 여러 스킬을 이어서 맞아도 라운드가 끝나지 않게 체력을 크게 한다.
				Enemy->GetAbilitySystemComponent()->SetNumericAttributeBase(UValorCombatAttributeSet::GetMaxHealthAttribute(), 5000.0f);
				SetHealth(Enemy, 5000.0f);
			}
		}

		void PlaceWall(double ForwardCm)
		{
			RemoveWall();
			const FTransform Transform(HomeRotation, Home + (Forward() * ForwardCm) + FVector(0.0, 0.0, 60.0), FVector(1.0, 8.0, 3.2));
			AStaticMeshActor* NewWall = World->SpawnActorDeferred<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Transform);
			NewWall->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
			NewWall->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			NewWall->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
			NewWall->FinishSpawning(Transform);
			Wall = NewWall;
		}

		void RemoveWall()
		{
			if (Wall.IsValid())
			{
				Wall->Destroy();
			}
		}

		void MoveMouseToWorld(const FVector& Location) const
		{
			const AValorHUD* HUD = Controller->GetHUD<AValorHUD>();
			const FValorAbilityMapView* View = HUD ? HUD->GetAbilityMapView() : nullptr;
			FViewport* Viewport = Controller->GetLocalPlayer() && Controller->GetLocalPlayer()->ViewportClient ? Controller->GetLocalPlayer()->ViewportClient->Viewport : nullptr;
			if (View && Viewport)
			{
				const FVector2D Screen = View->WorldToScreen(FVector2D(Location));
				Viewport->SetMouse(FMath::RoundToInt(Screen.X), FMath::RoundToInt(Screen.Y));
			}
		}

		void ChooseAgent(const TCHAR* Name)
		{
			const FString NameCopy(Name);
			Do(0.3, [this, NameCopy]()
			{
				RemoveWall();
				GoHome();
				Controller->ValorAgent(NameCopy);
				PlayerState->SetCredits(9000);
			});
			Check(0.3, *FString::Printf(TEXT("%s: 요원이 바뀜"), Name), [this, NameCopy]() { return PlayerState->GetAgent() && PlayerState->GetAgent()->DisplayName.ToString() == NameCopy; });
			Do(0.0, [this]()
			{
				const UValorAgentDefinition* Agent = PlayerState->GetAgent();
				for (uint8 SlotIndex = 0; SlotIndex < 3; ++SlotIndex)
				{
					while (Charges(static_cast<EValorAbilitySlot>(SlotIndex)) < Agent->GetSlot(static_cast<EValorAbilitySlot>(SlotIndex)).MaxCharges)
					{
						const int32 Before = Charges(static_cast<EValorAbilitySlot>(SlotIndex));
						Controller->ServerBuyAbility(SlotIndex);
						if (Charges(static_cast<EValorAbilitySlot>(SlotIndex)) == Before)
						{
							break;
						}
					}
				}
				Controller->ValorUltPoints(8);
			});
			Check(0.1, *FString::Printf(TEXT("%s: 네 칸이 가득 참"), Name), [this]()
			{
				const UValorAgentDefinition* Agent = PlayerState->GetAgent();
				bool bFull = PlayerState->GetUltimatePoints() >= Agent->Ultimate.UltimatePointsRequired;
				for (uint8 SlotIndex = 0; SlotIndex < 3; ++SlotIndex)
				{
					bFull &= Charges(static_cast<EValorAbilitySlot>(SlotIndex)) == Agent->GetSlot(static_cast<EValorAbilitySlot>(SlotIndex)).MaxCharges;
				}
				return bFull;
			});
		}

		void BuildSteps()
		{
			WaitFor(TEXT("1라운드 구매 단계"), 60.0, [this]() { return GameState->GetRoundPhase() == EValorRoundPhase::BuyPhase && GameState->GetRoundNumber() == 1; });
			Do(0.5, [this]()
			{
				Home = Me->GetActorLocation();
				// 시험 맵은 +X 쪽으로 넓게 비어 있다.
				HomeRotation = FRotator::ZeroRotator;
				Controller->ValorAddBot(TEXT("B"));
				if (UClass* Vandal = LoadObject<UClass>(nullptr, TEXT("/Game/Valor/Gun/BP_Vandal.BP_Vandal_C")))
				{
					Me->GetCombatComponent()->GiveWeapon(Vandal, true, true);
				}
			});
			WaitFor(TEXT("적 봇"), 5.0, [this]() { return Enemy != nullptr; });

			if (AgentName == TEXT("Brimstone"))
			{
				BuildBrimstone();
			}
			else if (AgentName == TEXT("Omen"))
			{
				BuildOmen();
				StartCombat();
				BuildOmenCombat();
			}
			else if (AgentName == TEXT("Breach"))
			{
				BuildBreach();
			}
			else
			{
				BuildPhoenix();
				StartCombat();
				BuildPhoenixCombat();
			}
			BuildNextRound();
		}

		void BuildBrimstone()
		{
			ChooseAgent(TEXT("Brimstone"));

			Do(0.0, [this]() { SetHealth(Me, 40.0f); });
			Key(EKeys::C);
			WaitFor(TEXT("Brimstone C: 회복 지대"), 6.0, [this]() { return Find<AValorZone_Supply>() != nullptr; });
			Do(0.0, [this]() { Me->TeleportTo(Find<AValorZone_Supply>()->GetActorLocation() + FVector(0.0, 0.0, 95.0), HomeRotation); });
			Shot(0.5, TEXT("Brimstone_C"));
			Check(1.0, TEXT("Brimstone C: 지대 안에서 체력이 참, 충전 -1"), [this]()
			{
				Test->AddInfo(FString::Printf(TEXT("KIT   health=%.0f"), GetHealth(Me)));
				return GetHealth(Me) > 45.0f && Charges(EValorAbilitySlot::Ability1) == 0;
			});

			Do(0.0, [this]() { GoHome(); SetHealth(Me, 100.0f); });
			Key(EKeys::Q);
			Check(0.6, TEXT("Brimstone Q: 스킬을 들면 무기는 내려감"), [this]() { return Hand().IsHandBusy() && Me->GetCombatComponent()->IsHandBusyWithAbility(); });
			Shot(0.0, TEXT("Brimstone_Q_Held"));
			Key(EKeys::Q);
			Check(0.2, TEXT("Brimstone Q: 같은 키로 내리면 충전 유지"), [this]() { return !Hand().IsHandBusy() && Charges(EValorAbilitySlot::Ability2) == 1; });
			Key(EKeys::Q);
			Key(EKeys::LeftMouseButton, 0.7);
			WaitFor(TEXT("Brimstone Q: 불 지대"), 6.0, [this]() { return Find<AValorZone_Ember>() != nullptr; });
			Do(0.0, [this]()
			{
				PlaceEnemy(500.0);
				if (Enemy)
				{
					Enemy->TeleportTo(Find<AValorZone_Ember>()->GetActorLocation() + FVector(0.0, 0.0, 95.0), Enemy->GetActorRotation());
				}
				Controller->SetControlRotation((Find<AValorZone_Ember>()->GetActorLocation() - Me->GetPawnViewLocation()).Rotation());
			});
			Shot(0.8, TEXT("Brimstone_Q"));
			Check(0.5, TEXT("Brimstone Q: 지대 안의 적이 피해를 입음"), [this]()
			{
				Test->AddInfo(FString::Printf(TEXT("KIT   enemy lost %.0f"), 5000.0f - GetHealth(Enemy)));
				return GetHealth(Enemy) < 4960.0f && Charges(EValorAbilitySlot::Ability2) == 0;
			});

			Do(0.0, [this]() { GoHome(); });
			Key(EKeys::E);
			Check(0.7, TEXT("Brimstone E: 지도가 열리고 커서가 보임"), [this]() { return Hand().IsMapOpen() && Controller->bShowMouseCursor; });
			Do(0.2, [this]()
			{
				// 두 번째 연막은 옆으로 12m. 스폰이 맵 가장자리면(헤이븐) 한쪽은 지도 밖이라, 지도 가운데 쪽으로 놓는다.
				const AValorHUD* HUD = Controller->GetHUD<AValorHUD>();
				const FValorAbilityMapView* View = HUD ? HUD->GetAbilityMapView() : nullptr;
				SmokeSide = View && FVector2D::DotProduct(FVector2D(Right()), View->WorldCenter - FVector2D(Home)) < -100.0 ? -1.0 : 1.0;
				MoveMouseToWorld(Home + (Forward() * 1500.0));
			});
			Key(EKeys::LeftMouseButton, 0.3);
			Do(0.3, [this]() { MoveMouseToWorld(Home + (Forward() * 1500.0) + (Right() * 1200.0 * SmokeSide)); });
			Key(EKeys::LeftMouseButton, 0.3);
			Shot(0.3, TEXT("Brimstone_E_Map"));
			Check(0.0, TEXT("Brimstone E: 클릭으로 두 곳을 고름"), [this]() { return Hand().GetMapPoints().Num() == 2; });
			Key(EKeys::RightMouseButton);
			WaitFor(TEXT("Brimstone E: 연막 둘"), 4.0, [this]() { return Count<AValorSmokeCloud_Call>() == 2; });
			Check(2.5, TEXT("Brimstone E: 연막이 고른 자리에 다 펼쳐짐, 충전 -2"), [this]()
			{
				const FVector Wanted = Home + (Forward() * 1500.0);
				double Nearest = 1.0e9;
				float Radius = 0.0f;
				for (TActorIterator<AValorSmokeCloud_Call> It(World); It; ++It)
				{
					Nearest = FMath::Min(Nearest, FVector::Dist2D(It->GetActorLocation(), Wanted));
					Radius = It->GetRadius();
				}
				Test->AddInfo(FString::Printf(TEXT("KIT   offset=%.0fcm radius=%.0f charges=%d"), Nearest, Radius, Charges(EValorAbilitySlot::Signature)));
				return Nearest < 60.0 && Radius > 380.0f && Charges(EValorAbilitySlot::Signature) == 1 && !Controller->bShowMouseCursor;
			});
			Shot(0.0, TEXT("Brimstone_E"));
			// 연막 안에서는 밖이 보이지 않아야 한다(화면으로 확인).
			Do(0.1, [this]() { Me->TeleportTo(Find<AValorSmokeCloud_Call>()->GetActorLocation(), HomeRotation); });
			Shot(0.3, TEXT("Brimstone_E_Inside"));
			Do(0.1, [this]() { GoHome(); });

			Do(0.0, [this]() { PlaceEnemy(1700.0); });
			Key(EKeys::X);
			Do(0.9, [this]() { MoveMouseToWorld(Home + (Forward() * 1700.0)); });
			Shot(0.3, TEXT("Brimstone_X_Map"));
			Key(EKeys::LeftMouseButton);
			WaitFor(TEXT("Brimstone X: 포격"), 3.0, [this]() { return Find<AValorMortarStrike>() != nullptr; });
			Shot(3.5, TEXT("Brimstone_X"));
			Check(2.0, TEXT("Brimstone X: 포격이 적에게 피해, 포인트 소모"), [this]()
			{
				Test->AddInfo(FString::Printf(TEXT("KIT   enemy lost %.0f ult=%d"), 5000.0f - GetHealth(Enemy), PlayerState->GetUltimatePoints()));
				return GetHealth(Enemy) < 4950.0f && PlayerState->GetUltimatePoints() == 0;
			});
		}

		void BuildOmen()
		{
			ChooseAgent(TEXT("Omen"));

			Key(EKeys::C);
			Check(0.4, TEXT("Omen C: 구매 단계에는 못 씀"), [this]() { return !Hand().IsHandBusy(); });
			Key(EKeys::X);
			Check(0.4, TEXT("Omen X: 구매 단계에는 못 씀"), [this]() { return !Hand().IsHandBusy(); });

			Do(0.0, [this]() { PlaceEnemy(1200.0); });
			Key(EKeys::Q);
			Key(EKeys::LeftMouseButton, 0.8);
			WaitFor(TEXT("Omen Q: 파동"), 3.0, [this]() { return Find<AValorGloomWave>() != nullptr; });
			Shot(0.1, TEXT("Omen_Q"));
			WaitFor(TEXT("Omen Q: 지나간 적의 시야를 막음"), 3.0, [this]()
			{
				const AValorBotController* Bot = Enemy ? Cast<AValorBotController>(Enemy->GetController()) : nullptr;
				return Bot && Bot->IsFlashed();
			});

			// 재충전은 무료 충전 수(1)까지만 한다. 마지막 하나를 쓸 때를 본다.
			Do(0.0, [this]() { PlayerState->SetAbilityCharges(EValorAbilitySlot::Signature, 1); });
			Key(EKeys::E, 0.6);
			Do(0.6, [this]() { StartAmount = Hand().GetLocalAmount(); Press(EKeys::LeftMouseButton); });
			Do(0.4, [this]() { Release(EKeys::LeftMouseButton); });
			Check(0.1, TEXT("Omen E: 왼쪽 버튼으로 거리가 늘어남"), [this]() { return Hand().GetLocalAmount() > StartAmount + 0.1f; });
			Shot(0.0, TEXT("Omen_E_Distance"));
			Do(0.0, [this]()
			{
				const FValorAbilityPreview* Preview = Hand().GetPreview();
				PreviewLocation = Preview ? Preview->Location : FVector::ZeroVector;
			});
			Key(EKeys::E);
			WaitFor(TEXT("Omen E: 어둠 연막"), 5.0, [this]() { return Find<AValorSmokeCloud_Night>() != nullptr; });
			Check(1.2, TEXT("Omen E: 미리 본 자리에 연막, 충전 -1, 재충전 시작"), [this]()
			{
				const double Offset = FVector::Dist(Find<AValorSmokeCloud_Night>()->GetActorLocation(), PreviewLocation);
				const double Recharge = Hand().GetRecharges().IsValidIndex(2) ? Hand().GetRecharges()[2].EndServerTime - Hand().GetTime() : 0.0;
				Test->AddInfo(FString::Printf(TEXT("KIT   offset=%.0fcm recharge in %.1fs charges=%d"), Offset, Recharge, Charges(EValorAbilitySlot::Signature)));
				return Offset < 80.0 && Recharge > 20.0 && Charges(EValorAbilitySlot::Signature) == 0;
			});
			Shot(0.0, TEXT("Omen_E"));
		}

		void BuildBreach()
		{
			ChooseAgent(TEXT("Breach"));

			Do(0.0, [this]() { PlaceWall(400.0); PlaceEnemy(600.0); });
			Key(EKeys::C, 0.3);
			Do(0.9, [this]() {});
			Shot(0.0, TEXT("Breach_C_Preview"));
			Check(0.0, TEXT("Breach C: 벽 너머 자리를 미리 보임"), [this]()
			{
				const FValorAbilityPreview* Preview = Hand().GetPreview();
				const double Beyond = Preview ? FVector::DotProduct(Preview->Location - Home, Forward()) : 0.0;
				Test->AddInfo(FString::Printf(TEXT("KIT   exit at %.0fcm, valid=%d"), Beyond, Preview && Preview->bValid ? 1 : 0));
				return Preview && Preview->bValid && Beyond > 420.0 && Beyond < 520.0;
			});
			Key(EKeys::LeftMouseButton);
			WaitFor(TEXT("Breach C: 관통 폭약"), 3.0, [this]() { return Find<AValorWallCharge_Through>() != nullptr; });
			WaitFor(TEXT("Breach C: 벽 너머의 적이 피해를 입음"), 5.0, [this]() { return GetHealth(Enemy) < 4960.0f; });

			Do(2.0, [this]() { PlaceEnemy(900.0); });
			Key(EKeys::Q);
			Key(EKeys::LeftMouseButton, 0.8);
			WaitFor(TEXT("Breach Q: 벽 너머의 적이 눈부심, 나는 멀쩡"), 4.0, [this]()
			{
				const AValorBotController* Bot = Enemy ? Cast<AValorBotController>(Enemy->GetController()) : nullptr;
				return Bot && Bot->IsFlashed() && Controller->GetFlashAlpha() == 0.0f;
			});

			Do(0.5, [this]() { PlaceEnemy(2000.0); });
			Key(EKeys::E);
			Do(0.8, [this]() { Press(EKeys::LeftMouseButton); });
			Shot(0.7, TEXT("Breach_E_Charge"));
			Do(0.4, [this]() { Release(EKeys::LeftMouseButton); });
			WaitFor(TEXT("Breach E: 파동"), 2.0, [this]() { return Find<AValorGroundWave_Swell>() != nullptr; });
			WaitFor(TEXT("Breach E: 벽 뒤의 적이 어지러움"), 4.0, [this]()
			{
				return Find<AValorDazeEffect>() != nullptr;
			});
			Check(0.0, TEXT("Breach E: 충전 -1, 60초 재충전"), [this]()
			{
				return Charges(EValorAbilitySlot::Signature) == 0 && Hand().GetRecharges().IsValidIndex(2) && Hand().GetRecharges()[2].EndServerTime - Hand().GetTime() > 45.0;
			});

			Do(1.0, [this]() { RemoveWall(); PlaceEnemy(1500.0); });
			Key(EKeys::X, 0.4);
			Key(EKeys::LeftMouseButton, 1.1);
			WaitFor(TEXT("Breach X: 지진"), 3.0, [this]() { return Find<AValorGroundWave_Quake>() != nullptr; });
			WaitFor(TEXT("Breach X: 적이 공중에 뜸"), 5.0, [this]() { return Enemy && Enemy->GetCharacterMovement()->IsFalling() && Enemy->GetVelocity().Z > 200.0; });
			Shot(0.1, TEXT("Breach_X"));
		}

		void BuildPhoenix()
		{
			ChooseAgent(TEXT("Phoenix"));

			Do(0.0, [this]() { PlaceEnemy(1100.0); SetHealth(Me, 100.0f); });
			Key(EKeys::C);
			Do(0.8, [this]() { Press(EKeys::LeftMouseButton); });
			for (int32 Turn = 0; Turn < 10; ++Turn)
			{
				Do(0.1, [this]() { Controller->SetControlRotation(Controller->GetControlRotation() + FRotator(0.0, 6.0, 0.0)); });
			}
			Do(0.1, [this]() { Release(EKeys::LeftMouseButton); });
			WaitFor(TEXT("Phoenix C: 불벽"), 2.0, [this]() { return Find<AValorFlameCurtain>() != nullptr; });
			Shot(1.0, TEXT("Phoenix_C"));
			Check(0.0, TEXT("Phoenix C: 벽이 시야를 가리고 충전 -1"), [this]()
			{
				const FVector Behind = Find<AValorFlameCurtain>()->GetActorLocation() + (Forward() * 500.0) + (Right() * 300.0) + FVector(0.0, 0.0, 100.0);
				const FVector Before = Behind - (Right() * 700.0);
				return ValorAbilityEffects::IsSightBlocked(*World, Before, Behind) && Charges(EValorAbilitySlot::Ability1) == 0;
			});

			Do(0.0, [this]() { GoHome(); });
			Key(EKeys::Q);
			Key(EKeys::LeftMouseButton, 0.7);
			WaitFor(TEXT("Phoenix Q: 불 지대"), 5.0, [this]() { return Find<AValorZone_Cinder>() != nullptr; });
			Do(0.0, [this]()
			{
				PlaceEnemy(500.0);
				SetHealth(Me, 40.0f);
				if (Enemy)
				{
					Enemy->TeleportTo(Find<AValorZone_Cinder>()->GetActorLocation() + FVector(0.0, 0.0, 95.0), Enemy->GetActorRotation());
				}
				Me->TeleportTo(Find<AValorZone_Cinder>()->GetActorLocation() + (Right() * 130.0) + FVector(0.0, 0.0, 95.0), HomeRotation);
			});
			Shot(0.5, TEXT("Phoenix_Q"));
			Check(0.7, TEXT("Phoenix Q: 적은 타고 나는 회복"), [this]()
			{
				Test->AddInfo(FString::Printf(TEXT("KIT   enemy lost %.0f, my health %.0f"), 5000.0f - GetHealth(Enemy), GetHealth(Me)));
				return GetHealth(Enemy) < 4970.0f && GetHealth(Me) > 40.0f;
			});

			Do(0.0, [this]() { GoHome(); PlaceEnemy(1200.0, 400.0); PlayerState->SetAbilityCharges(EValorAbilitySlot::Signature, 1); });
			Key(EKeys::E);
			Key(EKeys::RightMouseButton, 0.7);
			WaitFor(TEXT("Phoenix E: 섬광"), 3.0, [this]()
			{
				if (const AValorFlashBurst_Sun* Burst = Find<AValorFlashBurst_Sun>())
				{
					const FVector Offset = Burst->GetActorLocation() - Home;
					Test->AddInfo(FString::Printf(TEXT("KIT   burst forward=%.0f right=%.0f"), FVector::DotProduct(Offset, Forward()), FVector::DotProduct(Offset, Right())));
					bCurvedRight = FVector::DotProduct(Offset, Right()) > 100.0;
					return true;
				}
				return false;
			});
			Check(0.1, TEXT("Phoenix E: 오른쪽으로 휘어 터짐, 충전 -1"), [this]() { return bCurvedRight && Charges(EValorAbilitySlot::Signature) == 0; });
			Do(0.0, [this]()
			{
				// 처치 두 번이면 하나가 돌아온다.
				Hand().NotifyEnemyKilled();
				Hand().NotifyEnemyKilled();
			});
			Check(0.2, TEXT("Phoenix E: 처치 두 번에 하나 재충전"), [this]() { return Charges(EValorAbilitySlot::Signature) == 1; });
		}

		void StartCombat()
		{
			Do(1.0, [this]() { PlaceEnemy(1700.0); Controller->ValorSkipPhase(); });
			WaitFor(TEXT("교전 단계"), 8.0, [this]() { return GameState->GetRoundPhase() == EValorRoundPhase::Combat; });
		}

		void BuildPhoenixCombat()
		{
			// Phoenix 궁극기: 떨어진 곳에서 죽어도 되돌아온다.
			Do(0.3, [this]() { GoHome(); });
			Key(EKeys::X);
			WaitFor(TEXT("Phoenix X: 되돌아올 자리"), 3.0, [this]() { return Find<AValorFlameReturn>() != nullptr; });
			Do(1.0, [this]() { Me->TeleportTo(Home + (Forward() * 900.0), HomeRotation); });
			Shot(0.3, TEXT("Phoenix_X"));
			Do(0.2, [this]() { DeathsBefore = PlayerState->GetDeaths(); Me->KillByEnvironment(nullptr); });
			Check(0.4, TEXT("Phoenix X: 죽지 않고 표시한 자리로 돌아옴"), [this]()
			{
				Test->AddInfo(FString::Printf(TEXT("KIT   alive=%d health=%.0f distance=%.0f deaths %d -> %d"), Me->IsAlive() ? 1 : 0, GetHealth(Me), FVector::Dist2D(Me->GetActorLocation(), Home), DeathsBefore, PlayerState->GetDeaths()));
				return Me->IsAlive() && GetHealth(Me) == 100.0f && FVector::Dist2D(Me->GetActorLocation(), Home) < 100.0 && PlayerState->GetDeaths() == DeathsBefore && !Find<AValorFlameReturn>();
			});

		}

		void BuildOmenCombat()
		{
			Do(0.2, [this]() { GoHome(); Controller->SetControlRotation(HomeRotation + FRotator(-9.0, 0.0, 0.0)); });
			Key(EKeys::C);
			Shot(0.8, TEXT("Omen_C_Preview"));
			Do(0.0, [this]()
			{
				const FValorAbilityPreview* Preview = Hand().GetPreview();
				PreviewLocation = Preview ? Preview->Location : FVector::ZeroVector;
			});
			Key(EKeys::LeftMouseButton);
			Check(1.4, TEXT("Omen C: 미리 본 자리로 이동, 충전 -1"), [this]()
			{
				const double Offset = FVector::Dist2D(Me->GetActorLocation(), PreviewLocation);
				Test->AddInfo(FString::Printf(TEXT("KIT   moved=%.0fcm offset=%.0fcm"), FVector::Dist2D(Me->GetActorLocation(), Home), Offset));
				return Offset < 60.0 && FVector::Dist2D(Me->GetActorLocation(), Home) > 300.0 && Charges(EValorAbilitySlot::Ability1) == 1;
			});

			Key(EKeys::X, 0.8);
			Do(0.9, [this]() { MoveMouseToWorld(Home + (Right() * 1000.0)); });
			Key(EKeys::LeftMouseButton, 0.3);
			Shot(1.0, TEXT("Omen_X"));
			Check(0.0, TEXT("Omen X: 시전 중에는 제자리에 묶임"), [this]() { return Hand().IsCasting() && Hand().IsRooted(); });
			Key(EKeys::X, 0.3);
			Check(2.5, TEXT("Omen X: 같은 키로 취소하면 가지 않음"), [this]() { return !Hand().IsHandBusy() && FVector::Dist2D(Me->GetActorLocation(), Home + (Right() * 1000.0)) > 300.0; });
			Do(0.0, [this]() { Controller->ValorUltPoints(7); });
			Key(EKeys::X, 0.3);
			Do(0.9, [this]() { MoveMouseToWorld(Home + (Right() * 1000.0)); });
			Key(EKeys::LeftMouseButton, 0.3);
			Check(3.6, TEXT("Omen X: 지도에서 고른 자리로 이동"), [this]()
			{
				const double Offset = FVector::Dist2D(Me->GetActorLocation(), Home + (Right() * 1000.0));
				Test->AddInfo(FString::Printf(TEXT("KIT   offset=%.0fcm"), Offset));
				return Offset < 80.0 && !Hand().IsHandBusy();
			});

		}

		void BuildNextRound()
		{
			Do(0.3, [this]() { ChargesBefore = Charges(EValorAbilitySlot::Ability1); Controller->ValorSkipPhase(); });
			WaitFor(TEXT("라운드 끝"), 8.0, [this]()
			{
				// 구매 단계에서 끝낸 요원은 교전을 한 번 더 건너뛴다.
				if (GameState->GetRoundPhase() == EValorRoundPhase::Combat && !bSkippedCombat)
				{
					bSkippedCombat = true;
					Controller->ValorSkipPhase();
				}
				return GameState->GetRoundNumber() == 2;
			});
			WaitFor(TEXT("2라운드"), 12.0, [this]() { return GameState->GetRoundNumber() == 2 && GameState->GetRoundPhase() == EValorRoundPhase::BuyPhase; });
			Check(0.3, TEXT("2라운드: 스킬 물체가 모두 정리됨"), [this]() { return Count<AValorAbilityActor>() == 0; });
			Check(0.0, TEXT("2라운드: 시그니처 무료 1 보장, 남은 C 유지"), [this]() { return Charges(EValorAbilitySlot::Signature) >= 1 && Charges(EValorAbilitySlot::Ability1) == ChargesBefore; });
		}

		FAutomationTestBase* Test = nullptr;
		FString AgentName;
		FString OutputDirectory;
		TArray<FStep> Steps;
		int32 Index = 0;
		double StartTime = -1.0;
		double StepStartTime = 0.0;
		FKey PendingRelease;

		UWorld* World = nullptr;
		AValorGameState* GameState = nullptr;
		AValorPlayerController* Controller = nullptr;
		AValorPlayerState* PlayerState = nullptr;
		AValorCharacter* Me = nullptr;
		AValorCharacter* Enemy = nullptr;
		TWeakObjectPtr<AStaticMeshActor> Wall;

		FVector Home = FVector::ZeroVector;
		FRotator HomeRotation = FRotator::ZeroRotator;
		// 브림스톤 E 두 번째 연막을 놓는 옆쪽(+1 오른쪽, -1 왼쪽).
		double SmokeSide = 1.0;
		FVector PreviewLocation = FVector::ZeroVector;
		float StartAmount = 0.0f;
		int32 DeathsBefore = 0;
		int32 ChargesBefore = 0;
		bool bSkippedCombat = false;
		bool bCurvedRight = false;
	};
}

#define VALOR_AGENT_KIT_TOOL(Agent) \
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorAgentKits##Agent##Tool, "Valor.Tools.AgentKits" #Agent, EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter) \
bool FValorAgentKits##Agent##Tool::RunTest(const FString& Parameters) \
{ \
	ADD_LATENT_AUTOMATION_COMMAND(ValorAgentKitsTool::FValorAgentKitsCommand(this, TEXT(#Agent))); \
	return true; \
}

VALOR_AGENT_KIT_TOOL(Brimstone)
VALOR_AGENT_KIT_TOOL(Omen)
VALOR_AGENT_KIT_TOOL(Breach)
VALOR_AGENT_KIT_TOOL(Phoenix)

#undef VALOR_AGENT_KIT_TOOL

#endif
