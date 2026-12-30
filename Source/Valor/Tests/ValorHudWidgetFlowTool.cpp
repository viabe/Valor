#include "AbilitySystem/Attributes/ValorCombatAttributeSet.h"
#include "AbilitySystem/Effects/ValorDamageGameplayEffect.h"
#include "AbilitySystem/ValorGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Components/ValorCombatComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Player/ValorPlayerController.h"
#include "Player/ValorPlayerState.h"
#include "Tests/ValorWidgetToolCommon.h"
#include "UI/ValorHUD.h"
#include "UI/ValorHUDWidget.h"
#include "UnrealClient.h"
#include "ValorCharacter.h"
#include "ValorGameState.h"

#if WITH_DEV_AUTOMATION_TESTS

// =====================================================================================================
// 개발 도구: 인게임 HUD 위젯 확인(혼자 + 봇). 위젯에 적힌 글자가 게임 상태와 같은지 본다.
//  1) 구매 단계: 체력·탄약·크레딧·점수·스킬 칸이 상태와 같음. 2) 사격: 탄창 글자가 줄어듦. 3) 피해: 체력 글자.
//  4) 처치: 킬피드 한 줄 → 6초 뒤 사라짐. 5) 상점·점수판·설정 창: 겹치는 묶음이 숨고, 닫으면 돌아옴. 6) Valor.HUD.UMG 0/1. 7) 사망.
// 저장 위치: Saved/HudWidget. 로그는 HUDW로 시작한다.
// 실행:
//   UnrealEditor.exe Valor.uproject "/Game/Maps/ThridPersonExampleMap?game=Match?PreMatchTime=4?SelectTime=1?BuyTime=60?RoundTime=30?RoundEndTime=2"
//     -game -windowed -ResX=1280 -ResY=720 -ExecCmds="Automation RunTests Valor.Tools.HudWidget; Quit"
// =====================================================================================================

namespace ValorHudWidgetTool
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

	// 실제 피해 GE 경로로 피해를 준다.
	void Damage(AValorCharacter& Source, AValorCharacter& Target, float Amount)
	{
		UAbilitySystemComponent* SourceAbilitySystem = Source.GetAbilitySystemComponent();
		FGameplayEffectContextHandle Context = SourceAbilitySystem->MakeEffectContext();
		Context.AddInstigator(&Source, &Source);
		const FGameplayEffectSpecHandle Spec = SourceAbilitySystem->MakeOutgoingSpec(UValorDamageGameplayEffect::StaticClass(), 1.0f, Context);
		Spec.Data->SetSetByCallerMagnitude(ValorGameplayTags::SetByCaller_Damage, Amount);
		Spec.Data->AddDynamicAssetTag(ValorDamage::HitZoneToTag(EValorHitZone::Body));
		SourceAbilitySystem->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), Target.GetAbilitySystemComponent());
	}

	class FValorHudWidgetCommand : public IAutomationLatentCommand
	{
	public:
		explicit FValorHudWidgetCommand(FAutomationTestBase* InTest)
			: Test(InTest)
		{
			OutputDirectory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("HudWidget"));
			IFileManager::Get().MakeDirectory(*OutputDirectory, true);
		}

		virtual bool Update() override
		{
			const double Now = FPlatformTime::Seconds();
			StartTime = StartTime < 0.0 ? Now : StartTime;
			if (Now - StartTime > 75.0)
			{
				Test->AddError(FString::Printf(TEXT("HUDW 75초 안에 끝나지 않았습니다(단계 %d)."), Step));
				return true;
			}
			if (Now < WaitUntil)
			{
				return false;
			}

			UWorld* World = FindGameWorld();
			const AValorGameState* GameState = World ? World->GetGameState<AValorGameState>() : nullptr;
			AValorPlayerController* Controller = World ? Cast<AValorPlayerController>(GEngine->GetFirstLocalPlayerController(World)) : nullptr;
			const AValorPlayerState* MyState = Controller ? Controller->GetPlayerState<AValorPlayerState>() : nullptr;
			AValorCharacter* Me = Controller ? Cast<AValorCharacter>(Controller->GetPawn()) : nullptr;
			const AValorHUD* HUD = Controller ? Cast<AValorHUD>(Controller->GetHUD()) : nullptr;
			if (!GameState || !MyState || !Me || !HUD)
			{
				return false;
			}
			const UValorHUDWidget* Widget = HUD->GetHUDWidget();

			using namespace ValorWidgetTool;
			switch (Step++)
			{
			case 0:
				if (GameState->GetRoundPhase() != EValorRoundPhase::BuyPhase)
				{
					--Step;
					return false;
				}
				Controller->ValorAddBot(TEXT("B"));
				Controller->ValorAddBot(TEXT("B"));
				// 1라운드에는 총이 없다. 살 수 있는 가장 싼 총을 산다(탄약 칸 확인용).
				{
					const FValorShopWeaponEntry* Cheapest = nullptr;
					for (const FValorShopWeaponEntry& Entry : GameState->GetShopWeapons())
					{
						Cheapest = !Cheapest || Entry.Cost < Cheapest->Cost ? &Entry : Cheapest;
					}
					if (Cheapest)
					{
						Controller->ServerBuyWeapon(Cheapest->WeaponClass);
					}
				}
				// 꺼내는 시간까지.
				Wait(2.0);
				return false;

			case 1:
			{
				if (!Widget)
				{
					Test->AddError(TEXT("HUDW 실패: HUD 위젯이 화면에 없음"));
					return true;
				}
				const UValorCombatComponent* Combat = Me->GetCombatComponent();
				Test->AddInfo(FString::Printf(TEXT("HUDW start: hp=%s mag=%s/%s weapon=%s credits=%s time=%s phase=%s"), *GetText(Widget, TEXT("HealthText")), *GetText(Widget, TEXT("MagazineText")),
					*GetText(Widget, TEXT("ReserveText")), *GetText(Widget, TEXT("WeaponNameText")), *GetText(Widget, TEXT("CreditsText")), *GetText(Widget, TEXT("TimerText")), *GetText(Widget, TEXT("PhaseText"))));
				Expect(IsShown(Widget, TEXT("MatchGroup")) && IsShown(Widget, TEXT("CombatGroup")), TEXT("구매 단계: 점수와 체력·탄약이 보임"));
				Expect(GetText(Widget, TEXT("HealthText")) == FString::FromInt(FMath::CeilToInt(Me->GetCombatAttributeSet()->GetHealth())), TEXT("체력 글자 = 체력"));
				Expect(GetText(Widget, TEXT("CreditsText")) == FString::FromInt(MyState->GetCredits()), TEXT("크레딧 글자 = 크레딧"));
				Expect(Combat->GetEquippedWeapon() && GetText(Widget, TEXT("MagazineText")) == FString::FromInt(Combat->GetDisplayedMagazineAmmo()), TEXT("탄창 글자 = 탄창(총을 들고 있음)"));
				Expect(GetText(Widget, TEXT("PhaseText")).StartsWith(TEXT("ROUND 1")), TEXT("단계 글자"));
				const UUserWidget* Slot = Cast<UUserWidget>(Widget->GetWidgetFromName(TEXT("SignatureSlot")));
				Expect(MyState->GetAgent() && GetText(Slot, TEXT("NameText")) == MyState->GetAgent()->GetSlot(EValorAbilitySlot::Signature).DisplayName.ToString().ToUpper(), TEXT("시그니처 칸 이름 = 내 요원"));
				Shot(TEXT("1_Buy"));
				MagazineBefore = Combat->GetDisplayedMagazineAmmo();
				Me->HandleFireInputPressed();
				Wait(0.35);
				return false;
			}

			case 2:
			{
				Me->HandleFireInputReleased();
				const int32 Magazine = Me->GetCombatComponent()->GetDisplayedMagazineAmmo();
				Test->AddInfo(FString::Printf(TEXT("HUDW fired: %d -> %d, text=%s"), MagazineBefore, Magazine, *GetText(Widget, TEXT("MagazineText"))));
				Expect(Magazine < MagazineBefore, TEXT("쏘면 탄창이 줄어듦"));
				for (TActorIterator<AValorCharacter> It(World); It; ++It)
				{
					if (*It != Me)
					{
						Enemies.Add(*It);
					}
				}
				Expect(Enemies.Num() == 2, TEXT("적 봇 2"));
				if (Enemies.Num() < 2)
				{
					return true;
				}
				Damage(*Enemies[0], *Me, Me->GetCombatAttributeSet()->GetShield() * 2.0f + 80.0f);
				Damage(*Me, *Enemies[0], 500.0f);
				Wait(0.4);
				return false;
			}

			case 3:
			{
				const int32 Health = FMath::CeilToInt(Me->GetCombatAttributeSet()->GetHealth());
				Test->AddInfo(FString::Printf(TEXT("HUDW damaged: hp=%d text=%s, magText=%s mag=%d, killRows=%d"), Health, *GetText(Widget, TEXT("HealthText")),
					*GetText(Widget, TEXT("MagazineText")), Me->GetCombatComponent()->GetDisplayedMagazineAmmo(), Widget->GetKillFeedRowCount()));
				Expect(Health < 100 && Health > 0 && GetText(Widget, TEXT("HealthText")) == FString::FromInt(Health), TEXT("피해를 받으면 체력 글자가 따라옴"));
				Expect(GetText(Widget, TEXT("MagazineText")) == FString::FromInt(Me->GetCombatComponent()->GetDisplayedMagazineAmmo()), TEXT("쏜 뒤 탄창 글자 = 탄창"));
				Expect(Widget->GetKillFeedRowCount() == 1, TEXT("처치 하나 = 킬피드 한 줄"));
				Shot(TEXT("2_Damaged_Kill"));
				Wait(0.4);
				return false;
			}

			case 4:
				Controller->SetBuyMenuOpen(true);
				Wait(0.3);
				return false;

			case 5:
				Expect(Controller->IsBuyMenuOpen() && IsShown(Widget, TEXT("MatchGroup")) && !IsShown(Widget, TEXT("CombatGroup")) && !IsShown(Widget, TEXT("KillFeedBox")), TEXT("상점: 점수·시간만 남음"));
				Shot(TEXT("3_Shop"));
				Wait(0.3);
				return false;

			case 6:
				Controller->SetBuyMenuOpen(false);
				Controller->InputKey(FInputKeyParams(EKeys::Tab, IE_Pressed, 1.0, false));
				Wait(0.3);
				return false;

			case 7:
				Expect(!IsShown(Widget, TEXT("CombatGroup")), TEXT("점수판: 체력·탄약 숨김"));
				Shot(TEXT("4_Scoreboard"));
				Wait(0.3);
				return false;

			case 8:
				Controller->InputKey(FInputKeyParams(EKeys::Tab, IE_Released, 0.0, false));
				Controller->SetSettingsOpen(true);
				Wait(0.3);
				return false;

			case 9:
				Expect(!IsShown(Widget, TEXT("MatchGroup")) && !IsShown(Widget, TEXT("CombatGroup")), TEXT("설정 창: 모두 숨김"));
				Controller->SetSettingsOpen(false);
				Wait(0.3);
				return false;

			case 10:
				Expect(IsShown(Widget, TEXT("MatchGroup")) && IsShown(Widget, TEXT("CombatGroup")), TEXT("창을 닫으면 다시 보임"));
				SetUseWidgets(0);
				Wait(0.3);
				return false;

			case 11:
				Expect(!Widget->IsVisible(), TEXT("Valor.HUD.UMG 0: 캔버스 화면으로"));
				Shot(TEXT("5_Canvas"));
				Wait(0.3);
				return false;

			case 12:
				SetUseWidgets(1);
				// 처치한 지 6초가 지나면 줄이 사라진다.
				Wait(5.0);
				return false;

			case 13:
				Expect(Widget->IsVisible() && Widget->GetKillFeedRowCount() == 0, TEXT("위젯으로 돌아오고, 6초 지난 킬피드 줄은 사라짐"));
				Damage(*Enemies[1], *Me, 1000.0f);
				Wait(0.5);
				return false;

			case 14:
				Expect(!Me->IsAlive() && IsShown(Widget, TEXT("MatchGroup")) && !IsShown(Widget, TEXT("CombatGroup")), TEXT("사망: 체력·탄약·스킬 숨김"));
				Expect(Widget->GetKillFeedRowCount() == 1, TEXT("내가 죽은 줄"));
				Shot(TEXT("6_Dead"));
				Wait(0.5);
				return false;

			default:
				return true;
			}
		}

	private:
		void Expect(bool bCondition, const TCHAR* What)
		{
			if (!bCondition)
			{
				Test->AddError(FString::Printf(TEXT("HUDW 실패: %s"), What));
			}
		}

		void Wait(double Seconds)
		{
			WaitUntil = FPlatformTime::Seconds() + Seconds;
		}

		void Shot(const TCHAR* Name)
		{
			FScreenshotRequest::RequestScreenshot(OutputDirectory / (FString(Name) + TEXT(".png")), true, false);
		}

		static void SetUseWidgets(int32 Value)
		{
			if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(TEXT("Valor.HUD.UMG")))
			{
				Variable->Set(Value, ECVF_SetByConsole);
			}
		}

		FAutomationTestBase* Test = nullptr;
		FString OutputDirectory;
		int32 Step = 0;
		int32 MagazineBefore = 0;
		double StartTime = -1.0;
		double WaitUntil = 0.0;
		TArray<TWeakObjectPtr<AValorCharacter>> Enemies;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FValorHudWidgetTool, "Valor.Tools.HudWidget", EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FValorHudWidgetTool::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(ValorHudWidgetTool::FValorHudWidgetCommand(this));
	return true;
}

#endif
