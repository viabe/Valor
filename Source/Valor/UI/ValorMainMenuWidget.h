#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ValorMainMenuWidget.generated.h"

class AValorPlayerController;
class UButton;
class UTextBlock;
class UValorSessionSubsystem;

/** 시작 화면 한 프레임의 값(위젯 없이 테스트할 수 있게 따로 둔다). */
struct VALOR_API FValorMainMenuView
{
	FString PlayerName;
	bool bConnecting = false;
	// 접속 중 안내 또는 실패 이유. 비어 있으면 상태 칸을 숨긴다.
	FString Status;
	bool bError = false;

	bool operator==(const FValorMainMenuView& Other) const
	{
		return bConnecting == Other.bConnecting && bError == Other.bError && PlayerName == Other.PlayerName && Status == Other.Status;
	}

	static FValorMainMenuView Build(const AValorPlayerController& Controller, const UValorSessionSubsystem* Session);
	// 접속 중 문구. 이 PC의 서버를 막 띄운 때는 뜨는 데 시간이 걸린다고 알린다.
	static FString FormatConnecting(const FString& Address, bool bStartingLocalServer);
};

/**
 * 시작 화면(WBP_ValorMainMenu). 플레이를 누르면 게임으로 들어간다. 아직 없는 화면(전적·요원·무기고·상점)의 버튼은 눌리지 않는다.
 *
 * 이름 규칙은 HUD 위젯과 같다: 아래 변수와 같은 이름의 버튼·글자만 동작한다. 없어도 오류는 나지 않는다.
 * 키보드: 글자 입력과 Esc는 컨트롤러(InputKey)가 받으므로, 버튼을 누른 뒤 초점을 게임 화면에 돌려준다.
 * 이름·서버 주소·LAN 목록은 기존 서버 화면(캔버스, ServerButton)에 있다.
 */
UCLASS(Abstract)
class VALOR_API UValorMainMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Apply(const FValorMainMenuView& View);

	const FValorMainMenuView& GetShownView() const { return Shown; }

protected:
	virtual void NativeOnInitialized() override;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UButton> PlayButton;

	// === 아직 없는 화면: 늘 비활성 ===
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UButton> RecordButton;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UButton> AgentsButton;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UButton> ArmoryButton;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UButton> StoreButton;

	// === 원래 있던 기능 ===
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UButton> ServerButton;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UButton> SettingsButton;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UButton> QuitButton;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> PlayerNameText;

	// === 접속 중·실패(그때만 보인다) ===
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> StatusPanel;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;

	// 접속 중에는 취소, 실패했으면 확인.
	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UButton> StatusButton;

	UPROPERTY(BlueprintReadOnly, Category="Valor|Widgets", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusButtonText;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Valor|Colors")
	FLinearColor ErrorColor = FLinearColor(1.0f, 0.4f, 0.35f, 1.0f);

	// 블루프린트에서 애니메이션을 붙일 자리.
	UFUNCTION(BlueprintImplementableEvent, Category="Valor|Events")
	void OnConnectingChanged(bool bConnecting);

private:
	UFUNCTION()
	void HandlePlay();

	UFUNCTION()
	void HandleServer();

	UFUNCTION()
	void HandleSettings();

	UFUNCTION()
	void HandleQuit();

	UFUNCTION()
	void HandleStatusButton();

	AValorPlayerController* GetValorController() const;

	FValorMainMenuView Shown;
	bool bApplied = false;
	FSlateColor NormalStatusColor;
};
