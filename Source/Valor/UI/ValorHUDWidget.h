#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ValorGameState.h"
#include "UI/ValorHUDView.h"
#include "ValorHUDWidget.generated.h"

class UBorder;
class UImage;
class UPanelWidget;
class UProgressBar;
class UTextBlock;
class UTexture2D;

/**
 * 인게임 HUD 위젯들의 C++ 부모. 모양(배치·색·글꼴·애니메이션)은 위젯 블루프린트가 정하고, 여기서는 값만 넣는다.
 *
 * 이름 규칙: 아래 BindWidgetOptional 변수와 "같은 이름"의 위젯에 값이 들어간다. 이름이 다르거나 위젯이 없으면 그 값만 안 보인다(오류 없음).
 * 색 규칙: 블루프린트에서 칠한 색이 평상시 색이다. 위급·처치처럼 상태에 따라 바뀌는 색만 클래스 기본값(Valor|Colors)에서 고른다.
 * 갱신: AValorHUD가 매 프레임 값을 넘기고, 지난 값과 다른 것만 화면에 쓴다(위젯은 스스로 Tick하지 않는다).
 */

/** 스킬 한 칸. */
UCLASS(Abstract)
class VALOR_API UValorAbilitySlotWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Apply(const FValorHUDAbilityView& View, const FLinearColor& AgentColor, UTexture2D* Icon);

protected:
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> KeyText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> NameText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> AmountText;

	// HUD 위젯의 Ability Icons에 그림이 있을 때만 보인다.
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UImage> IconImage;

	// 스킬을 손에 들고 있는 동안만 보인다. 요원 색으로 칠한다.
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UBorder> HeldFrame;

	// 재충전 중에만 보인다.
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UProgressBar> RechargeBar;

	// 쓸 수 없을 때 칸 전체 투명도.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors", meta=(ClampMin="0.0", ClampMax="1.0"))
	float NotReadyOpacity = 0.45f;

	// 블루프린트에서 애니메이션을 붙일 자리.
	UFUNCTION(BlueprintImplementableEvent, Category="Valor|Events")
	void OnReadyChanged(bool bReady);

	UFUNCTION(BlueprintImplementableEvent, Category="Valor|Events")
	void OnHeldChanged(bool bHeld);

private:
	FValorHUDAbilityView Shown;
	FLinearColor ShownColor = FLinearColor::Transparent;
	TWeakObjectPtr<UTexture2D> ShownIcon;
	bool bApplied = false;
};

/** 무기 한 칸(1 주무기 / 2 보조무기 / 3 칼). 빈 칸은 접힌다. */
UCLASS(Abstract)
class VALOR_API UValorWeaponSlotWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Apply(const FValorHUDWeaponSlotView& View);

protected:
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> KeyText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> NameText;

	// 든 무기에만 보인다.
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> ActiveMark;

	// 꺼내는 동안만 보인다.
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UProgressBar> EquipBar;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors", meta=(ClampMin="0.0", ClampMax="1.0"))
	float InactiveOpacity = 0.55f;

	UFUNCTION(BlueprintImplementableEvent, Category="Valor|Events")
	void OnActiveChanged(bool bActive);

private:
	FValorHUDWeaponSlotView Shown;
	bool bApplied = false;
};

/** 킬피드 한 줄. HUD 위젯이 처치마다 하나씩 만든다. */
UCLASS(Abstract)
class VALOR_API UValorKillFeedRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(const AValorGameState::FKillFeedRecord& Record, EValorTeam LocalTeam, const FString& LocalName);

	uint32 Sequence = 0;
	double LocalTime = 0.0;

protected:
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UBorder> RowBackground;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> KillerText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> WeaponText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> VictimText;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors")
	FLinearColor AllyNameColor = FLinearColor(0.35f, 0.95f, 0.8f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors")
	FLinearColor EnemyNameColor = FLinearColor(1.0f, 0.35f, 0.35f, 1.0f);

	// 내가 처치한 줄 / 내가 죽은 줄 배경. 나머지는 블루프린트에서 칠한 배경.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors")
	FLinearColor MyKillColor = FLinearColor(0.1f, 0.45f, 0.25f, 0.8f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Colors")
	FLinearColor MyDeathColor = FLinearColor(0.55f, 0.1f, 0.1f, 0.8f);

	// 줄이 만들어진 직후(나타나는 애니메이션, 헤드샷 아이콘 등).
	UFUNCTION(BlueprintImplementableEvent, Category="Valor|Events")
	void OnRowShown(bool bHeadshot, bool bWallbang, bool bMyKill, bool bMyDeath);
};

/** 요원 한 명의 스킬 그림 네 장. */
USTRUCT(BlueprintType)
struct VALOR_API FValorAbilityIconSet
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Icons")
	TObjectPtr<UTexture2D> Ability1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Icons")
	TObjectPtr<UTexture2D> Ability2;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Icons")
	TObjectPtr<UTexture2D> Signature;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Valor|Icons")
	TObjectPtr<UTexture2D> Ultimate;

	UTexture2D* Get(EValorAbilitySlot Slot) const;
};

/** 인게임 HUD 전체(WBP_ValorHUD). 조준선·조준경·상점·점수판·채팅은 아직 캔버스(AValorHUD)가 그린다. */
UCLASS(Abstract)
class VALOR_API UValorHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Apply(const FValorHUDView& View);

	// 새 처치를 줄로 만들고, 오래된 줄을 흐리게 하다가 지운다.
	void UpdateKillFeed(const AValorGameState& GameState, EValorTeam LocalTeam, const FString& LocalName);

	// 도구·테스트: 화면에 넣은 마지막 값과 킬피드 줄 수.
	const FValorHUDView& GetShownView() const { return Shown; }
	int32 GetKillFeedRowCount() const { return KillFeedRows.Num(); }

protected:
	virtual void NativeOnInitialized() override;

	// === 묶음(창이 열리면 C++이 통째로 숨긴다) ===
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> MatchGroup;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> CombatGroup;

	// 킬피드 줄이 쌓이는 칸(Vertical Box). 새 줄은 맨 아래에 붙는다.
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UPanelWidget> KillFeedBox;

	// === 위 가운데 ===
	// 라운드제에서만 보이는 부분(점수·시간). 데스매치는 전적만 남는다.
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> ScoreGroup;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> AllyScoreText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> EnemyScoreText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> TimerText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> PhaseText;

	// 대기실 안내(없으면 접힌다).
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> LobbyText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> RecordText;

	// === 체력·크레딧 ===
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> HealthText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UProgressBar> HealthBar;

	// 실드가 있을 때만 보인다.
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> ShieldGroup;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> ShieldText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UProgressBar> ShieldBar;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> CreditsGroup;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> CreditsText;

	// === 무기 ===
	// 총을 들었을 때만 보인다.
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> AmmoGroup;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> MagazineText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UProgressBar> MagazineBar;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> ReserveText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> WeaponNameText;

	// RELOADING / EQUIPPING.
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> WeaponStatusText;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UValorWeaponSlotWidget> PrimarySlot;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UValorWeaponSlotWidget> SecondarySlot;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UValorWeaponSlotWidget> MeleeSlot;

	// === 스킬(요원이 있을 때만 보인다) ===
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> AbilityGroup;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UValorAbilitySlotWidget> Ability1Slot;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UValorAbilitySlotWidget> Ability2Slot;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UValorAbilitySlotWidget> SignatureSlot;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UValorAbilitySlotWidget> UltimateSlot;

	// === 클래스 기본값에서 고르는 것 ===
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Valor|KillFeed")
	TSubclassOf<UValorKillFeedRowWidget> KillFeedRowClass;

	// 한 줄이 남아 있는 시간(초). 마지막 1초 동안 흐려진다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Valor|KillFeed", meta=(ClampMin="1.0"))
	float KillFeedSeconds = 6.0f;

	// 요원별 스킬 그림. 비어 있으면 글자만 나온다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Valor|Icons")
	TMap<TSubclassOf<UValorAgentDefinition>, FValorAbilityIconSet> AbilityIcons;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Valor|Colors", meta=(ClampMin="0"))
	int32 LowHealth = 30;

	// 체력이 적을 때, 탄창이 비었을 때, 시간이 얼마 없을 때.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Valor|Colors")
	FLinearColor WarningColor = FLinearColor(1.0f, 0.35f, 0.35f, 1.0f);

	// === 블루프린트에서 애니메이션을 붙일 자리 ===
	UFUNCTION(BlueprintImplementableEvent, Category="Valor|Events")
	void OnHealthChanged(int32 OldHealth, int32 NewHealth);

	UFUNCTION(BlueprintImplementableEvent, Category="Valor|Events")
	void OnShieldChanged(int32 OldShield, int32 NewShield);

	UFUNCTION(BlueprintImplementableEvent, Category="Valor|Events")
	void OnMagazineChanged(int32 OldMagazine, int32 NewMagazine);

	UFUNCTION(BlueprintImplementableEvent, Category="Valor|Events")
	void OnScoreChanged(int32 NewAllyScore, int32 NewEnemyScore);

	UFUNCTION(BlueprintImplementableEvent, Category="Valor|Events")
	void OnPhaseChanged(const FString& NewPhase);

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UValorKillFeedRowWidget>> KillFeedRows;

	uint32 LastKillFeedSequence = 0;
	FValorHUDView Shown;
	bool bApplied = false;

	// 블루프린트에서 칠한 평상시 색.
	FSlateColor NormalHealthColor;
	FSlateColor NormalMagazineColor;
	FSlateColor NormalTimerColor;
};
