#include "ValorPlayerController.h"

#include "Kismet/GameplayStatics.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
#include "ValorCharacter.h"
#include "ValorGameState.h"
#include "Player/ValorPlayerState.h"
#include "ValorMatchGameMode.h"
#include "Weapons/ValorWeaponBase.h"
#include "Sound/SoundBase.h"
#include "Components/ValorCombatComponent.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/IConsoleManager.h"
#include "Settings/ValorCrosshairCode.h"
#include "Settings/ValorUserSettings.h"
#include "Session/ValorSessionSubsystem.h"
#include "ValorMenuGameMode.h"
#include "GameFramework/GameStateBase.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "HAL/PlatformTime.h"
#include "Components/ValorAbilityCastComponent.h"
#include "Components/ValorViewEffectsComponent.h"
#include "UI/ValorHUD.h"
#include "UI/ValorAbilityMap.h"

namespace
{
	TAutoConsoleVariable<int32> CVarValorRawMouseLook(
		TEXT("Valor.Input.RawMouseLook"),
		1,
		TEXT("1이면 마우스 원시 이동량(카운트) × 설정 감도로 시점을 돌린다(발로란트 감도 숫자와 같음). 0이면 예전 경로(입력 매핑 IA_Look 값 × 엔진 배율, 비교용)."),
		ECVF_Default);
}

bool AValorPlayerController::UsesRawMouseLook()
{
	return CVarValorRawMouseLook.GetValueOnGameThread() > 0;
}

void AValorPlayerController::PawnLeavingGame()
{
	if (AValorMatchGameMode* MatchGameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AValorMatchGameMode>() : nullptr)
	{
		MatchGameMode->HandlePawnLeavingGame(*this);
		// 라운드 중이면 캐릭터를 치우지 않고 그 자리에 남긴다(8-1).
		if (MatchGameMode->TryAbandonPawn(*this))
		{
			return;
		}
	}
	Super::PawnLeavingGame();
}

AValorPlayerController::AValorPlayerController()
{
	ViewEffects = CreateDefaultSubobject<UValorViewEffectsComponent>(TEXT("ViewEffects"));
}

void AValorPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (!IsLocalController())
	{
		return;
	}

	// 소리 설정(9-1): 맵마다 오디오 장치가 새로 생길 수 있어(PIE 창 등) 내 컨트롤러가 시작할 때 다시 건다.
	UValorUserSettings::Get().ApplySavedAudio();

	// FPS 기본 입력 모드는 게임 전용으로 유지한다.
	FInputModeGameOnly InputMode;
	SetInputMode(InputMode);
	bShowMouseCursor = false;

	UValorUserSettings& Settings = UValorUserSettings::Get();
	if (IsInMainMenu())
	{
		// 메뉴: 커서를 켜고 입력 칸을 저장된 값으로 채운다.
		MenuNameText = Settings.GetPlayerName();
		MenuAddressText = Settings.GetLastJoinAddress();
		RefreshCursorMode();
		return;
	}
	if (const UValorSessionSubsystem* Session = UValorSessionSubsystem::Get(this); Session && Session->ShouldShowPieStartScreen())
	{
		OpenPieStartScreen();
	}

	// 게임: 내 이름을 서버에 알린다(리슨 호스트는 바로 실행된다).
	ServerSetProfileName(Settings.GetPlayerName());
}

float AValorPlayerController::GetServerSilenceSeconds() const
{
	const UWorld* World = GetWorld();
	const UNetDriver* NetDriver = World && World->GetNetMode() == NM_Client ? World->GetNetDriver() : nullptr;
	const UNetConnection* Connection = NetDriver ? NetDriver->ServerConnection : nullptr;
	if (!Connection || Connection->GetConnectionState() != USOCK_Open)
	{
		return 0.0f;
	}
	// LastReceiveRealtime은 FPlatformTime::Seconds 기준이다(엔진이 패킷을 받을 때 갱신).
	return static_cast<float>(FMath::Max(0.0, FPlatformTime::Seconds() - Connection->LastReceiveRealtime));
}

float AValorPlayerController::GetServerTimeoutSeconds() const
{
	const UWorld* World = GetWorld();
	const UNetDriver* NetDriver = World && World->GetNetMode() == NM_Client ? World->GetNetDriver() : nullptr;
	// PIE·-NoTimeouts는 엔진이 시간 초과를 끈다(그때는 0: 저절로 끊기지 않음).
	return NetDriver && !NetDriver->bNoTimeouts ? NetDriver->ConnectionTimeout : 0.0f;
}

bool AValorPlayerController::IsInMainMenu() const
{
	// 메뉴는 언제나 혼자(Standalone)라 게임 모드가 이 컴퓨터에 있다.
	const UWorld* World = GetWorld();
	return (bPieStartScreen && IsLocalController()) || (World && World->GetAuthGameMode<AValorMenuGameMode>() != nullptr);
}

void AValorPlayerController::OpenPieStartScreen()
{
	UValorUserSettings& Settings = UValorUserSettings::Get();
	MenuNameText = Settings.GetPlayerName();
	MenuAddressText = Settings.GetLastJoinAddress();
	bPieStartScreen = true;
	RefreshCursorMode();
	ServerSetAtPieStartScreen(true);
}

void AValorPlayerController::ClosePieStartScreen()
{
	if (UValorSessionSubsystem* Session = UValorSessionSubsystem::Get(this))
	{
		Session->MarkPieStartScreenDone();
	}
	SetMenuServerPageOpen(false);
	MenuMessage.Reset();
	bPieStartScreen = false;
	RefreshCursorMode();
	// 서버 화면에서 이름을 바꿨을 수 있다.
	ServerSetProfileName(UValorUserSettings::Get().GetPlayerName());
	ServerSetAtPieStartScreen(false);
}

void AValorPlayerController::ServerSetAtPieStartScreen_Implementation(bool bAtStartScreen)
{
	UWorld* World = GetWorld();
	if (!World || !World->IsPlayInEditor())
	{
		return;
	}
	bPieStartScreen = bAtStartScreen;
	if (AValorMatchGameMode* MatchGameMode = World->GetAuthGameMode<AValorMatchGameMode>())
	{
		MatchGameMode->UpdateStartScreenHold();
	}
}

void AValorPlayerController::UpdateHiddenComponents(const FVector& ViewLocation, TSet<FPrimitiveComponentId>& OutHiddenComponents)
{
	Super::UpdateHiddenComponents(ViewLocation, OutHiddenComponents);
	const APawn* OwnPawn = GetPawn();
	if (!bPieStartScreen || !OwnPawn)
	{
		return;
	}
	// PIE 시작 화면의 배경에 1인칭 팔과 무기가 비치지 않게 내 화면에서만 뺀다(캐릭터 상태는 건드리지 않아 되돌릴 것이 없다).
	TArray<AActor*> Actors;
	OwnPawn->GetAttachedActors(Actors, true, true);
	Actors.Add(GetPawn());
	for (const AActor* Actor : Actors)
	{
		Actor->ForEachComponent<UPrimitiveComponent>(false, [&OutHiddenComponents](const UPrimitiveComponent* Component)
		{
			if (Component->IsRegistered())
			{
				OutHiddenComponents.Add(Component->GetPrimitiveSceneId());
			}
		});
	}
}

void AValorPlayerController::BuildInputStack(TArray<UInputComponent*>& InputStack)
{
	// PIE 시작 화면 뒤에는 캐릭터가 이미 서 있다. 이동·사격 같은 게임 입력을 통째로 막는다(메뉴 키는 InputKey, 클릭은 위젯이 받는다).
	if (!bPieStartScreen)
	{
		Super::BuildInputStack(InputStack);
	}
}

void AValorPlayerController::ServerSetProfileName_Implementation(const FString& DesiredName)
{
	AGameModeBase* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode() : nullptr;
	AGameStateBase* GameState = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	const FString Sanitized = ValorSession::SanitizePlayerName(DesiredName);
	if (!GameMode || !GameState || !PlayerState || Sanitized.IsEmpty())
	{
		return;
	}

	TArray<FString> Taken;
	for (const APlayerState* Other : GameState->PlayerArray)
	{
		if (Other && Other != PlayerState)
		{
			Taken.Add(Other->GetPlayerName());
		}
	}
	GameMode->ChangeName(this, ValorSession::MakeUniqueName(Sanitized, Taken), true);
}

void AValorPlayerController::FocusMenuField(EValorMenuField Field)
{
	if (MenuFocus == EValorMenuField::Name && Field != EValorMenuField::Name)
	{
		CommitMenuName();
	}
	MenuFocus = Field;
}

void AValorPlayerController::CommitMenuName()
{
	UValorUserSettings& Settings = UValorUserSettings::Get();
	Settings.SetPlayerName(MenuNameText);
	Settings.Save();
	MenuNameText = Settings.GetPlayerName();
}

void AValorPlayerController::MenuPlay()
{
	const UValorSessionSubsystem* Session = UValorSessionSubsystem::Get(this);
	if (!Session || Session->IsConnecting())
	{
		return;
	}
	if (bPieStartScreen)
	{
		// PIE 창은 이미 경기 서버에 붙어 있다. 서버를 따로 띄우지 않고 화면만 걷는다.
		ClosePieStartScreen();
		return;
	}
	switch (ValorSession::ChoosePlayTarget(MenuAddressText, Session->HasServerOnThisPC(), Session->CanStartLocalServer()))
	{
	case ValorSession::EPlayTarget::ThisPC:
		MenuJoinAddress(FString::Printf(TEXT("127.0.0.1:%d"), ValorSession::DefaultPort));
		break;
	case ValorSession::EPlayTarget::StartLocalServer:
		MenuStartLocalServer();
		break;
	default:
		MenuJoin();
		break;
	}
}

void AValorPlayerController::SetMenuServerPageOpen(bool bOpen)
{
	FocusMenuField(EValorMenuField::None);
	bMenuServerPageOpen = bOpen;
}

void AValorPlayerController::MenuStartLocalServer()
{
	FocusMenuField(EValorMenuField::None);
	UValorSessionSubsystem* Session = UValorSessionSubsystem::Get(this);
	FString Error;
	if (Session && !Session->StartLocalServer(MenuHostMode, Error))
	{
		MenuMessage = Error;
	}
	else
	{
		MenuMessage.Reset();
	}
}

void AValorPlayerController::MenuStopLocalServer()
{
	if (UValorSessionSubsystem* Session = UValorSessionSubsystem::Get(this))
	{
		Session->CancelJoin();
		Session->StopLocalServer();
	}
}

void AValorPlayerController::MenuJoin()
{
	FocusMenuField(EValorMenuField::None);
	UValorSessionSubsystem* Session = UValorSessionSubsystem::Get(this);
	if (!Session)
	{
		return;
	}
	FString Error;
	if (Session->JoinGame(MenuAddressText, Error))
	{
		MenuMessage.Reset();
		Session->ClearLastError();
	}
	else
	{
		MenuMessage = Error;
	}
}

void AValorPlayerController::MenuJoinAddress(const FString& Address)
{
	MenuAddressText = Address;
	MenuJoin();
}

void AValorPlayerController::MenuCancelJoin()
{
	if (UValorSessionSubsystem* Session = UValorSessionSubsystem::Get(this))
	{
		Session->CancelJoin();
	}
}

void AValorPlayerController::MenuQuit()
{
	CommitMenuName();
	UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
}

void AValorPlayerController::DismissMenuMessage()
{
	MenuMessage.Reset();
	if (UValorSessionSubsystem* Session = UValorSessionSubsystem::Get(this))
	{
		Session->ClearLastError();
	}
}

bool AValorPlayerController::InputKey(const FInputKeyParams& Params)
{
	// 잠수 감지(8-2): 키·버튼 누름과 마우스 이동은 입력이 있는 것으로 본다.
	if (IsLocalController() && (Params.Event == IE_Pressed || (Params.Key.IsAnalog() && FMath::Abs(Params.Delta.X) + FMath::Abs(Params.Delta.Y) > 0.01)))
	{
		NoteLocalActivity();
	}

	// 맵 고르기(9-5): 경기 끝 결과 화면의 1·2·3.
	if (HandleMapVoteKey(Params))
	{
		return true;
	}

	// 설정 창 KEYS 탭에서 키를 기다리는 중: 누른 키를 묶고 게임·클릭으로 넘기지 않는다.
	// 마우스 이동(축)은 그대로 넘겨 커서가 움직이게 한다. ~(콘솔)도 넘긴다.
	if (Params.Event == IE_Pressed && !Params.Key.IsAnalog() && TryCaptureSettingsKey(Params.Key))
	{
		return true;
	}

	// 채팅·핑(7-4). 입력 칸이 열려 있으면 키보드 누름은 글자로 쓰고 게임으로 넘기지 않는다.
	// 떼기는 넘긴다(열기 전에 누르고 있던 이동 키가 눌린 채로 남지 않게). Shift·Ctrl은 대문자·붙여넣기 판단에 쓰도록 넘긴다.
	if (IsLocalController() && !IsInMainMenu() && !Params.Key.IsMouseButton() && !Params.Key.IsAnalog() && !Params.Key.IsGamepadKey())
	{
		if (bChatOpen)
		{
			if (!Params.Key.IsModifierKey() && Params.Event != IE_Released)
			{
				if (Params.Event == IE_Pressed || Params.Event == IE_Repeat)
				{
					HandleChatKey(Params);
				}
				return true;
			}
		}
		else if (Params.Event == IE_Pressed && Params.Key == EKeys::Enter && !bSettingsOpen)
		{
			const bool bShift = IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift);
			OpenChat(bShift ? EValorChatChannel::All : EValorChatChannel::Team);
			return true;
		}
	}
	// 핑 키(마우스 버튼에 묶을 수도 있다). 메뉴가 열려 있으면 그 클릭·키를 쓴다.
	if (IsLocalController() && !IsInMainMenu() && Params.Event == IE_Pressed && !bChatOpen && !IsGameplayMenuOpen() && !bAgentSelectOpen
		&& UValorUserSettings::Get().IsKeyFor(EValorKeyAction::Ping, Params.Key))
	{
		RequestPing();
		return true;
	}

	// 항복 투표(7-3): 우리 팀 투표 중이고 아직 투표하지 않았으면 F5 찬성, F6 반대(채팅 입력 중에는 위에서 글자로 받는다).
	if (IsLocalController() && !IsInMainMenu() && Params.Event == IE_Pressed && !bChatOpen && SurrenderVoteView.bActive && SurrenderVoteView.MyVote == 0
		&& (Params.Key == EKeys::F5 || Params.Key == EKeys::F6))
	{
		SurrenderVote(Params.Key == EKeys::F5);
		return true;
	}

	// 메인 메뉴 키보드: 캐릭터(입력 컴포넌트)가 없으므로 여기서 받는다. 마우스는 그대로 넘겨 클릭 영역이 동작하게 한다.
	// Shift·Ctrl 같은 보조 키는 엔진이 누름 상태를 기록해야(IsInputKeyDown) 대문자·붙여넣기가 되므로 그대로 넘긴다.
	if (IsLocalController() && !Params.Key.IsMouseButton() && !Params.Key.IsAnalog() && !Params.Key.IsModifierKey()
		&& (Params.Event == IE_Pressed || Params.Event == IE_Repeat) && IsInMainMenu())
	{
		if (Params.Key == EKeys::Escape || Params.Key == EKeys::F10)
		{
			if (bSettingsOpen)
			{
				SetSettingsOpen(false);
			}
			else if (MenuFocus != EValorMenuField::None)
			{
				FocusMenuField(EValorMenuField::None);
			}
			else
			{
				SetMenuServerPageOpen(false);
			}
			return true;
		}
		if (!bSettingsOpen && MenuFocus != EValorMenuField::None && HandleMenuTextKey(Params))
		{
			return true;
		}
	}
	return Super::InputKey(Params);
}

bool AValorPlayerController::TryCaptureSettingsKey(const FKey& Key)
{
	// 설정 창 KEYS 탭에서 키를 기다리는 중일 때만. ~(콘솔)는 넘긴다.
	if (!IsLocalController() || !bSettingsOpen || KeyCaptureAction == EValorKeyAction::Count || Key == EKeys::Tilde)
	{
		return false;
	}

	if (Key == EKeys::Escape || Key == EKeys::F10)
	{
		KeyBindMessage = TEXT("CANCELLED");
		KeyCaptureAction = EValorKeyAction::Count;
		return true;
	}

	const EValorKeyAction Action = KeyCaptureAction;
	const int32 Slot = KeyCaptureSlot;
	const TCHAR* SlotLabel = Slot == 0 ? TEXT("") : TEXT(" (2ND)");
	EValorKeyAction Swapped = EValorKeyAction::Count;
	int32 SwappedSlot = 0;
	// 보조 키(9-2): Backspace는 그 칸을 비운다.
	if (ValorKeyBindingRules::IsClearKey(Key))
	{
		UValorUserSettings::Get().ClearKey(Action, Slot);
		KeyBindMessage = FString::Printf(TEXT("%s%s CLEARED"), ValorKeyBindingRules::GetActionLabel(Action), SlotLabel);
		KeyCaptureAction = EValorKeyAction::Count;
	}
	else if (UValorUserSettings::Get().SetKey(Action, Slot, Key, Swapped, SwappedSlot))
	{
		const UValorUserSettings& Settings = UValorUserSettings::Get();
		KeyBindMessage = FString::Printf(TEXT("%s%s = %s"), ValorKeyBindingRules::GetActionLabel(Action), SlotLabel, *ValorKeyBindingRules::GetKeyLabel(Settings.GetKey(Action, Slot)));
		if (Swapped != EValorKeyAction::Count)
		{
			KeyBindMessage += FString::Printf(TEXT("   (%s%s MOVED TO %s)"), ValorKeyBindingRules::GetActionLabel(Swapped), SwappedSlot == 0 ? TEXT("") : TEXT(" (2ND)"),
				*ValorKeyBindingRules::GetKeyLabel(Settings.GetKey(Swapped, SwappedSlot)));
		}
		KeyCaptureAction = EValorKeyAction::Count;
	}
	else
	{
		// 게임패드 등 묶을 수 없는 키: 계속 기다린다.
		KeyBindMessage = FString::Printf(TEXT("%s CANNOT BE BOUND"), *ValorKeyBindingRules::GetKeyLabel(Key));
	}
	return true;
}

bool AValorPlayerController::HandleMenuTextKey(const FInputKeyParams& Params)
{
	const bool bNameField = MenuFocus == EValorMenuField::Name;
	FString& Text = bNameField ? MenuNameText : MenuAddressText;
	const int32 MaxLength = bNameField ? ValorSession::MaxNameLength : ValorSession::MaxAddressLength;
	auto IsAllowed = [bNameField](TCHAR Typed)
	{
		return bNameField ? ValorSession::IsAllowedNameChar(Typed) : ValorSession::IsAllowedAddressChar(Typed);
	};

	if (Params.Key == EKeys::BackSpace)
	{
		Text.LeftChopInline(1);
		return true;
	}
	if (Params.Key == EKeys::Enter)
	{
		if (bNameField)
		{
			FocusMenuField(EValorMenuField::None);
		}
		else
		{
			MenuJoin();
		}
		return true;
	}
	if (Params.Key == EKeys::Tab)
	{
		FocusMenuField(bNameField ? EValorMenuField::Address : EValorMenuField::Name);
		return true;
	}

	const bool bControl = IsInputKeyDown(EKeys::LeftControl) || IsInputKeyDown(EKeys::RightControl);
	if (bControl && Params.Key == EKeys::V)
	{
		// 붙여넣기(주소를 메신저에서 복사해 올 때). 칸에 맞지 않는 글자는 버린다.
		FString Clipboard;
		FPlatformApplicationMisc::ClipboardPaste(Clipboard);
		for (const TCHAR Typed : Clipboard.TrimStartAndEnd())
		{
			if (IsAllowed(Typed) && Text.Len() < MaxLength)
			{
				Text.AppendChar(Typed);
			}
		}
		return true;
	}

	const bool bShift = IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift);
	const TCHAR Typed = bControl ? 0 : ValorSession::KeyToChar(Params.Key, bShift);
	if (Typed != 0 && IsAllowed(Typed) && Text.Len() < MaxLength)
	{
		Text.AppendChar(Typed);
	}

	// 입력 칸이 선택된 동안은 글자가 아닌 키(방향키 등)도 게임으로 넘기지 않는다.
	return true;
}

void AValorPlayerController::ValorMainMenu()
{
	if (UValorSessionSubsystem* Session = UValorSessionSubsystem::Get(this))
	{
		Session->ReturnToMainMenu();
	}
}

void AValorPlayerController::AcknowledgePossession(APawn* InPawn)
{
	Super::AcknowledgePossession(InPawn);

	// 새 캐릭터로 부활: 이전 생의 사망 화면·피격 표시를 지우고 관전을 끝낸다.
	// 원격 클라(ClientRestart)와 리슨 호스트(OnPossess → 로컬 ClientRestart) 모두 이 함수를 거친다.
	ClearDeathFeedback();
	SpectateStartTime = -1.0;
	StopSpectating();
}

void AValorPlayerController::ClientNotifyHitConfirmed_Implementation(const FValorHitConfirm& HitConfirm)
{
	LastHitConfirm = HitConfirm;
	LastHitConfirmTime = GetLocalTime();
	RangeStats.AddHit(HitConfirm.Damage, HitConfirm.HitZone, HitConfirm.bKilled);

	USoundBase* Sound = HitConfirm.bKilled && KillConfirmSound ? KillConfirmSound.Get()
		: (HitConfirm.HitZone == EValorHitZone::Head && HeadshotConfirmSound ? HeadshotConfirmSound.Get() : HitConfirmSound.Get());
	ValorAudio::Play2D(this, Sound);
}

void AValorPlayerController::ClientNotifyDamageTaken_Implementation(FVector_NetQuantize SourceLocation, float Damage)
{
	FDamageIndicator& Indicator = DamageIndicators.AddDefaulted_GetRef();
	Indicator.SourceLocation = SourceLocation;
	Indicator.LocalTime = GetLocalTime();
	Indicator.Damage = Damage;

	if (DamageIndicators.Num() > MaxDamageIndicators)
	{
		DamageIndicators.RemoveAt(0, DamageIndicators.Num() - MaxDamageIndicators);
	}
}

void AValorPlayerController::ClientNotifyKilled_Implementation(const FValorDeathInfo& DeathInfo)
{
	LastDeathInfo = DeathInfo;
	bHasDeathInfo = true;

	// 라운드제(부활 없음)에서는 잠시 시체 시점을 보여 준 뒤 아군 관전으로 넘어간다.
	const AValorGameState* ValorGameState = GetWorld() ? GetWorld()->GetGameState<AValorGameState>() : nullptr;
	if (DeathInfo.RespawnServerTime < 0.0f && ValorGameState && ValorGameState->UsesRounds())
	{
		SpectateStartTime = GetLocalTime() + DeathCamSeconds;
	}
}

double AValorPlayerController::GetLocalTime() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetTimeSeconds() : 0.0;
}

void AValorPlayerController::ClearDeathFeedback()
{
	bHasDeathInfo = false;
	DamageIndicators.Reset();
}

void AValorPlayerController::ToggleBuyMenu()
{
	SetBuyMenuOpen(!bBuyMenuOpen);
}

void AValorPlayerController::SetBuyMenuOpen(bool bOpen)
{
	if (!IsLocalController())
	{
		return;
	}

	// 구매 단계에 살아 있을 때만 연다(닫기는 언제나 된다).
	if (bOpen)
	{
		// 설정 창 위에는 상점을 열지 않는다(설정 창을 닫고 연다).
		if (bSettingsOpen)
		{
			return;
		}

		const AValorGameState* ValorGameState = GetWorld() ? GetWorld()->GetGameState<AValorGameState>() : nullptr;
		const AValorCharacter* PossessedCharacter = Cast<AValorCharacter>(GetPawn());
		if (!ValorGameState || !ValorGameState->IsBuyPhase() || !PossessedCharacter || !PossessedCharacter->IsAlive())
		{
			return;
		}
	}

	if (bBuyMenuOpen == bOpen)
	{
		return;
	}

	bBuyMenuOpen = bOpen;
	RefreshCursorMode();
}

void AValorPlayerController::HandleMenuKey()
{
	if (!IsLocalController())
	{
		return;
	}

	// 열린 것부터 닫는다(설정 창 → 상점 → 스킬 지도). 아무것도 없으면 설정 창을 연다.
	const AValorCharacter* ValorCharacter = Cast<AValorCharacter>(GetPawn());
	if (bSettingsOpen)
	{
		SetSettingsOpen(false);
	}
	else if (bBuyMenuOpen)
	{
		SetBuyMenuOpen(false);
	}
	else if (ValorCharacter && ValorCharacter->GetAbilityCastComponent()->IsMapOpen())
	{
		ValorCharacter->GetAbilityCastComponent()->PutAwayAbility();
	}
	else
	{
		SetSettingsOpen(true);
	}
}

void AValorPlayerController::SetSettingsOpen(bool bOpen)
{
	if (!IsLocalController() || bSettingsOpen == bOpen)
	{
		return;
	}

	bSettingsOpen = bOpen;
	CancelKeyCapture();
	KeyBindMessage.Reset();
	if (!bOpen)
	{
		// 막대를 끄는 중에 닫혀도 마지막 값이 남도록 닫을 때 한 번 더 저장한다.
		UValorUserSettings::Get().Save();
	}
	RefreshCursorMode();
}

void AValorPlayerController::BeginKeyCapture(EValorKeyAction Action, int32 Slot)
{
	if (bSettingsOpen && Action != EValorKeyAction::Count)
	{
		KeyCaptureAction = Action;
		KeyCaptureSlot = FMath::Clamp(Slot, 0, ValorKeyBindingRules::NumSlots - 1);
		KeyBindMessage.Reset();
	}
}

void AValorPlayerController::CancelKeyCapture()
{
	KeyCaptureAction = EValorKeyAction::Count;
}

void AValorPlayerController::RefreshCursorMode()
{
	const AValorCharacter* ValorCharacter = Cast<AValorCharacter>(GetPawn());
	const bool bMapOpen = ValorCharacter && ValorCharacter->GetAbilityCastComponent()->IsMapOpen();
	ApplyCursorMode(bBuyMenuOpen || bAgentSelectOpen || bSettingsOpen || bMapOpen || IsInMainMenu());
}

void AValorPlayerController::UpdateRotation(float DeltaTime)
{
	// 왜 직접 돌리나: 입력 매핑(IMC_Player)의 IA_Look 값에는 에셋에 든 배율과 엔진 배율(2.5)이 곱해져
	//   "감도 1 = 몇 도"를 코드에서 알 수 없다. 이번 프레임 마우스 원시 카운트를 읽어 발로란트와 같은 0.07도 × 감도로 돌리면
	//   발로란트 감도를 그대로 옮겨 올 수 있고 프레임과도 무관하다. 회전 결과는 기존과 같이 이동 요청으로 서버에 간다.
	// 메뉴가 열려 시점이 멈춘 동안(IsLookInputIgnored)은 돌리지 않는다.
	if (IsLocalController() && PlayerInput && UsesRawMouseLook() && !IsLookInputIgnored())
	{
		// 한 축 키(MouseX/MouseY)의 원시 값은 X에 들어 있다. MouseY는 마우스를 앞으로 밀면 +.
		const FVector2D Counts(PlayerInput->GetRawVectorKeyValue(EKeys::MouseX).X, PlayerInput->GetRawVectorKeyValue(EKeys::MouseY).X);
		if (!Counts.IsZero())
		{
			const FValorControlSettings& Controls = UValorUserSettings::Get().GetControls();
			const FVector2D Degrees = ValorSettingsRules::ComputeLookDegrees(Counts, Controls.MouseSensitivity, GetCurrentLookSensitivityScale(), Controls.bInvertMouse);
			RotationInput.Yaw += Degrees.X;
			RotationInput.Pitch += Degrees.Y;
		}
	}

	Super::UpdateRotation(DeltaTime);
}

bool AValorPlayerController::HasRawMouseMovementThisFrame() const
{
	return PlayerInput && (PlayerInput->GetRawVectorKeyValue(EKeys::MouseX).X != 0.0 || PlayerInput->GetRawVectorKeyValue(EKeys::MouseY).X != 0.0);
}

float AValorPlayerController::GetCurrentLookSensitivityScale() const
{
	const AValorCharacter* PossessedCharacter = Cast<AValorCharacter>(GetPawn());
	const UValorCombatComponent* CombatComponent = PossessedCharacter ? PossessedCharacter->GetCombatComponent() : nullptr;
	if (!CombatComponent || !CombatComponent->IsLocallyZoomed())
	{
		return 1.0f;
	}
	return CombatComponent->GetLocalZoomSensitivityRatio() * UValorUserSettings::Get().GetControls().ScopedSensitivityMultiplier;
}

void AValorPlayerController::ValorBindKey(const FString& ActionName, const FString& KeyName)
{
	const EValorKeyAction Action = ValorKeyBindingRules::FindActionById(FName(*ActionName));
	if (Action == EValorKeyAction::Count)
	{
		ClientMessage(FString::Printf(TEXT("Unknown action '%s'. Use ValorKeys to list actions."), *ActionName));
		return;
	}
	EValorKeyAction Swapped = EValorKeyAction::Count;
	if (!UValorUserSettings::Get().SetKey(Action, FKey(FName(*KeyName)), Swapped))
	{
		ClientMessage(FString::Printf(TEXT("Cannot bind '%s' (unknown key, Esc/F10/~/Enter, mouse axis or gamepad)."), *KeyName));
		return;
	}
	const UValorUserSettings& Settings = UValorUserSettings::Get();
	FString Message = FString::Printf(TEXT("%s = %s"), *ActionName, *Settings.GetKey(Action).ToString());
	if (Swapped != EValorKeyAction::Count)
	{
		Message += FString::Printf(TEXT(" (%s moved to %s)"), *ValorKeyBindingRules::GetActionId(Swapped).ToString(), *Settings.GetKey(Swapped).ToString());
	}
	ClientMessage(Message);
}

void AValorPlayerController::ValorBindKey2(const FString& ActionName, const FString& KeyName)
{
	const EValorKeyAction Action = ValorKeyBindingRules::FindActionById(FName(*ActionName));
	if (Action == EValorKeyAction::Count)
	{
		ClientMessage(FString::Printf(TEXT("Unknown action '%s'. Use ValorKeys to list actions."), *ActionName));
		return;
	}
	UValorUserSettings& Settings = UValorUserSettings::Get();
	if (KeyName.Equals(TEXT("None"), ESearchCase::IgnoreCase))
	{
		Settings.ClearKey(Action, 1);
		ClientMessage(FString::Printf(TEXT("%s secondary cleared"), *ActionName));
		return;
	}
	EValorKeyAction Swapped = EValorKeyAction::Count;
	int32 SwappedSlot = 0;
	if (!Settings.SetKey(Action, 1, FKey(FName(*KeyName)), Swapped, SwappedSlot))
	{
		ClientMessage(FString::Printf(TEXT("Cannot bind '%s' (unknown key, Esc/F10/~/Enter, mouse axis or gamepad)."), *KeyName));
		return;
	}
	FString Message = FString::Printf(TEXT("%s (2nd) = %s"), *ActionName, *Settings.GetKey(Action, 1).ToString());
	if (Swapped != EValorKeyAction::Count)
	{
		Message += FString::Printf(TEXT(" (%s%s moved to %s)"), *ValorKeyBindingRules::GetActionId(Swapped).ToString(), SwappedSlot == 0 ? TEXT("") : TEXT(" 2nd"),
			*Settings.GetKey(Swapped, SwappedSlot).ToString());
	}
	ClientMessage(Message);
}

void AValorPlayerController::ValorResetKeys()
{
	UValorUserSettings& Settings = UValorUserSettings::Get();
	Settings.ResetKeyBindings();
	Settings.Save();
	ClientMessage(TEXT("Key bindings reset to defaults."));
}

void AValorPlayerController::ValorKeys()
{
	const UValorUserSettings& Settings = UValorUserSettings::Get();
	for (int32 Index = 0; Index < ValorKeyBindingRules::NumActions; ++Index)
	{
		const EValorKeyAction Action = static_cast<EValorKeyAction>(Index);
		const FKey Secondary = Settings.GetKey(Action, 1);
		ClientMessage(FString::Printf(TEXT("%s = %s%s"), *ValorKeyBindingRules::GetActionId(Action).ToString(), *Settings.GetKey(Action).ToString(),
			Secondary.IsValid() ? *FString::Printf(TEXT(" / %s"), *Secondary.ToString()) : TEXT("")));
	}
}

void AValorPlayerController::ValorSens(float Sensitivity)
{
	UValorUserSettings& Settings = UValorUserSettings::Get();
	Settings.EditControls().MouseSensitivity = Sensitivity;
	Settings.Save();
	ClientMessage(FString::Printf(TEXT("Sensitivity %.3f"), Settings.GetControls().MouseSensitivity));
}

void AValorPlayerController::ValorScopedSens(float Multiplier)
{
	UValorUserSettings& Settings = UValorUserSettings::Get();
	Settings.EditControls().ScopedSensitivityMultiplier = Multiplier;
	Settings.Save();
	ClientMessage(FString::Printf(TEXT("Scoped sensitivity multiplier %.3f"), Settings.GetControls().ScopedSensitivityMultiplier));
}

void AValorPlayerController::ValorCrosshairColor(const FString& HexColor)
{
	FColor Color;
	if (!ValorSettingsRules::TryParseHexColor(HexColor, Color))
	{
		ClientMessage(TEXT("ValorCrosshairColor: 6자리 16진수로 넣어 주세요(예: 00FF00)."));
		return;
	}
	UValorUserSettings& Settings = UValorUserSettings::Get();
	Settings.EditCrosshair().Color = Color;
	Settings.Save();
	ClientMessage(FString::Printf(TEXT("Crosshair color %s"), *Color.ToHex().Left(6)));
}

void AValorPlayerController::ValorCrosshairImport(const FString& Code)
{
	FValorCrosshairCodeData Imported;
	FString Error;
	if (!ValorCrosshairCode::TryParse(Code, Imported, Error))
	{
		ClientMessage(FString::Printf(TEXT("ValorCrosshairImport: %s"), *Error));
		return;
	}
	UValorUserSettings& Settings = UValorUserSettings::Get();
	Settings.ApplyCrosshairCode(Imported);
	Settings.Save();
	ClientMessage(FString::Printf(TEXT("Crosshair imported: %s"), *ValorCrosshairCode::Make(Settings.MakeCrosshairCodeData())));
}

void AValorPlayerController::ValorRangeReset()
{
	RangeStats.Reset();
	ClientMessage(TEXT("Range stats reset."));
}

void AValorPlayerController::ValorCrosshairExport()
{
	const FString Code = ValorCrosshairCode::Make(UValorUserSettings::Get().MakeCrosshairCodeData());
	FPlatformApplicationMisc::ClipboardCopy(*Code);
	ClientMessage(FString::Printf(TEXT("Crosshair code (copied): %s"), *Code));
}

void AValorPlayerController::ValorSettings()
{
	SetSettingsOpen(!bSettingsOpen);
}

void AValorPlayerController::ApplyCursorMode(bool bCursor)
{
	// 메뉴는 캔버스 HUD의 클릭 영역(HitBox)으로 고른다: 커서 + 클릭 이벤트를 켜고, 마우스가 시점을 돌리지 않게 한다.
	if (bShowMouseCursor == bCursor)
	{
		return;
	}

	bShowMouseCursor = bCursor;
	bEnableClickEvents = bCursor;
	if (bCursor)
	{
		FInputModeGameAndUI InputMode;
		InputMode.SetHideCursorDuringCapture(false);
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
		SetInputMode(InputMode);
		SetIgnoreLookInput(true);
	}
	else
	{
		SetInputMode(FInputModeGameOnly());
		ResetIgnoreLookInput();
	}
}

void AValorPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);

	// 관전: 예약 시각이 되면 시작, 보던 아군이 죽으면 다음 아군, 내가 다시 살아 있으면(새 라운드) 끝낸다.
	const AValorCharacter* OwnCharacter = Cast<AValorCharacter>(GetPawn());
	if (IsLocalController())
	{
		if (OwnCharacter && OwnCharacter->IsAlive())
		{
			SpectateStartTime = -1.0;
			if (IsSpectating())
			{
				StopSpectating();
			}
		}
		else if (SpectateStartTime >= 0.0 && GetLocalTime() >= SpectateStartTime)
		{
			SpectateStartTime = -1.0;
			CycleSpectate(1);
		}
		else if (IsSpectating())
		{
			const AValorCharacter* Target = SpectateTarget.Get();
			if (!Target || !Target->IsAlive())
			{
				CycleSpectate(1);
			}
			else
			{
				UpdateSpectateCamera(DeltaTime, false);
			}
		}
	}

	// 요원 선택 창: 선택 단계 동안 열어 둔다(확정한 뒤에도 팀 선택을 보도록 단계가 끝날 때까지).
	if (IsLocalController())
	{
		const AValorGameState* SelectGameState = GetWorld() ? GetWorld()->GetGameState<AValorGameState>() : nullptr;
		const bool bShouldOpen = SelectGameState && SelectGameState->UsesRounds() && SelectGameState->GetRoundPhase() == EValorRoundPhase::AgentSelect;
		if (bShouldOpen != bAgentSelectOpen)
		{
			bAgentSelectOpen = bShouldOpen;
			RefreshCursorMode();
		}
	}

	// 구매 단계가 끝나거나 죽으면 메뉴를 닫는다.
	if (bBuyMenuOpen)
	{
		const AValorGameState* ValorGameState = GetWorld() ? GetWorld()->GetGameState<AValorGameState>() : nullptr;
		const AValorCharacter* PossessedCharacter = Cast<AValorCharacter>(GetPawn());
		if (!ValorGameState || !ValorGameState->IsBuyPhase() || !PossessedCharacter || !PossessedCharacter->IsAlive())
		{
			SetBuyMenuOpen(false);
		}
	}
}

void AValorPlayerController::ServerBuyWeapon_Implementation(TSubclassOf<AValorWeaponBase> WeaponClass)
{
	if (AValorMatchGameMode* MatchGameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AValorMatchGameMode>() : nullptr)
	{
		MatchGameMode->TryBuyWeapon(this, WeaponClass);
	}
}

void AValorPlayerController::ServerSellWeapon_Implementation(TSubclassOf<AValorWeaponBase> WeaponClass)
{
	if (AValorMatchGameMode* MatchGameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AValorMatchGameMode>() : nullptr)
	{
		MatchGameMode->TrySellWeapon(this, WeaponClass);
	}
}

void AValorPlayerController::ServerBuyShield_Implementation(int32 ShieldIndex)
{
	if (AValorMatchGameMode* MatchGameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AValorMatchGameMode>() : nullptr)
	{
		MatchGameMode->TryBuyShield(this, ShieldIndex);
	}
}

void AValorPlayerController::ServerSellShield_Implementation(int32 ShieldIndex)
{
	if (AValorMatchGameMode* MatchGameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AValorMatchGameMode>() : nullptr)
	{
		MatchGameMode->TrySellShield(this, ShieldIndex);
	}
}

void AValorPlayerController::ValorCredits(int32 Amount)
{
	ServerDebugSetCredits(Amount);
}

void AValorPlayerController::ValorSkipPhase()
{
	ServerDebugSkipPhase();
}

// ======================================================================================
// 항복 투표(7-3)
// ======================================================================================

void AValorPlayerController::SurrenderVote(bool bYes)
{
	ServerSurrenderVote(bYes);
}

void AValorPlayerController::ValorSurrender()
{
	SurrenderVote(true);
}

void AValorPlayerController::ValorSurrenderNo()
{
	SurrenderVote(false);
}

void AValorPlayerController::ServerSurrenderVote_Implementation(bool bYes)
{
	if (AValorMatchGameMode* MatchGameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AValorMatchGameMode>() : nullptr)
	{
		MatchGameMode->HandleSurrenderVote(this, bYes);
	}
}

void AValorPlayerController::ClientSurrenderVote_Implementation(const FValorSurrenderVoteView& View)
{
	SurrenderVoteView = View;
	SurrenderVoteReceivedTime = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.0;
}

void AValorPlayerController::ClientSurrenderNotice_Implementation(const FString& Notice)
{
	SurrenderNotice = Notice;
	SurrenderNoticeTime = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.0;
}

// ======================================================================================
// 잠수 감지(8-2)
// ======================================================================================

void AValorPlayerController::NoteLocalActivity()
{
	const UWorld* World = GetWorld();
	if (!World || World->GetNetMode() != NM_Client)
	{
		return;
	}
	const double Now = World->GetRealTimeSeconds();
	if (LastActivityReportTime < 0.0 || Now - LastActivityReportTime >= 1.0)
	{
		LastActivityReportTime = Now;
		ServerNotifyActivity();
	}
}

void AValorPlayerController::ServerNotifyActivity_Implementation()
{
	if (const UWorld* World = GetWorld())
	{
		LastActivityServerTime = World->GetTimeSeconds();
	}
}

void AValorPlayerController::ClientAfkWarning_Implementation(float KickServerTime)
{
	AfkKickServerTime = KickServerTime;
}

void AValorPlayerController::ClientWasKicked_Implementation(const FText& KickReason)
{
	Super::ClientWasKicked_Implementation(KickReason);
	if (UValorSessionSubsystem* Session = UValorSessionSubsystem::Get(this))
	{
		Session->SetPendingDisconnectReason(KickReason.ToString());
	}
}

// ======================================================================================
// 대기실 팀 바꾸기(7-7)
// ======================================================================================

void AValorPlayerController::SwitchTeam()
{
	ServerSwitchTeam();
}

void AValorPlayerController::ValorSwitchTeam()
{
	SwitchTeam();
}

void AValorPlayerController::ServerSwitchTeam_Implementation()
{
	if (AValorMatchGameMode* MatchGameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AValorMatchGameMode>() : nullptr)
	{
		MatchGameMode->HandleTeamSwitchRequest(this);
	}
}

void AValorPlayerController::ServerDebugSetCredits_Implementation(int32 Amount)
{
#if !UE_BUILD_SHIPPING
	if (AValorPlayerState* ValorPlayerState = GetPlayerState<AValorPlayerState>())
	{
		ValorPlayerState->SetCredits(Amount);
	}
#endif
}

void AValorPlayerController::ServerDebugSkipPhase_Implementation()
{
#if !UE_BUILD_SHIPPING
	if (AValorMatchGameMode* MatchGameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AValorMatchGameMode>() : nullptr)
	{
		MatchGameMode->DebugSkipPhase();
	}
#endif
}

// ======================================================================================
// 개발용: 봇 추가, 즉사
// ======================================================================================

void AValorPlayerController::ValorAddBot(const FString& Team)
{
	const FString Upper = Team.ToUpper();
	const EValorTeam RequestedTeam = Upper == TEXT("A") ? EValorTeam::TeamA : (Upper == TEXT("B") ? EValorTeam::TeamB : EValorTeam::None);
	ServerDebugAddBot(static_cast<uint8>(RequestedTeam));
}

void AValorPlayerController::ValorKillMe()
{
	ServerDebugKillMe();
}

void AValorPlayerController::ServerDebugAddBot_Implementation(uint8 Team)
{
#if !UE_BUILD_SHIPPING
	if (AValorMatchGameMode* MatchGameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AValorMatchGameMode>() : nullptr)
	{
		MatchGameMode->AddBot(static_cast<EValorTeam>(Team));
	}
#endif
}

void AValorPlayerController::ValorBotMode(const FString& Mode)
{
	ServerDebugSetBotConfig(Mode, FString());
}

void AValorPlayerController::ValorBotSkill(const FString& SkillName)
{
	ServerDebugSetBotConfig(FString(), SkillName);
}

void AValorPlayerController::ServerDebugSetBotConfig_Implementation(const FString& Mode, const FString& SkillName)
{
#if !UE_BUILD_SHIPPING
	AValorMatchGameMode* MatchGameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AValorMatchGameMode>() : nullptr;
	if (!MatchGameMode)
	{
		ClientMessage(TEXT("봇은 경기 모드(?game=Match)에서만 쓸 수 있습니다."));
		return;
	}

	EValorBotBehavior Behavior = MatchGameMode->GetBotBehavior();
	EValorBotSkill Skill = MatchGameMode->GetBotSkill();
	if (!Mode.IsEmpty() && !ValorBotRules::ParseBehavior(Mode, Behavior))
	{
		ClientMessage(TEXT("ValorBotMode Idle|Strafe|Fight|Hunt"));
		return;
	}
	if (!SkillName.IsEmpty() && !ValorBotRules::ParseSkill(SkillName, Skill))
	{
		ClientMessage(TEXT("ValorBotSkill Easy|Normal|Hard"));
		return;
	}
	if (Behavior != MatchGameMode->GetBotBehavior())
	{
		MatchGameMode->SetBotBehavior(Behavior);
	}
	if (Skill != MatchGameMode->GetBotSkill())
	{
		MatchGameMode->SetBotSkill(Skill);
	}
	ClientMessage(FString::Printf(TEXT("봇: %s / %s"), ValorBotRules::BehaviorName(Behavior), ValorBotRules::SkillName(Skill)));
#endif
}

void AValorPlayerController::ValorTagMe(const FString& IntervalSeconds, const FString& StrengthPercent)
{
	const bool bOff = IntervalSeconds.Equals(TEXT("off"), ESearchCase::IgnoreCase) || (!IntervalSeconds.IsEmpty() && FCString::Atof(*IntervalSeconds) <= 0.0f);
	const float Interval = bOff ? 0.0f : (IntervalSeconds.IsEmpty() ? 1.5f : FCString::Atof(*IntervalSeconds));
	const float Strength = StrengthPercent.IsEmpty() ? 0.725f : FCString::Atof(*StrengthPercent) / 100.0f;
	bDebugTagLoopRequested = !bOff;
	ServerDebugTagLoop(Interval, Strength);
}

void AValorPlayerController::ServerDebugTagLoop_Implementation(float IntervalSeconds, float Strength)
{
#if !UE_BUILD_SHIPPING
	GetWorldTimerManager().ClearTimer(DebugTagTimerHandle);
	if (IntervalSeconds <= 0.0f)
	{
		return;
	}

	// 실제 총에 맞을 때와 같은 서버 경로(AValorCharacter::ApplyBulletTag)로 건다. 피해는 주지 않는다.
	DebugTagStrength = FMath::Clamp(Strength, 0.0f, 1.0f);
	DebugApplyTagToSelf();
	GetWorldTimerManager().SetTimer(DebugTagTimerHandle, this, &AValorPlayerController::DebugApplyTagToSelf, FMath::Max(0.3f, IntervalSeconds), true);
#endif
}

void AValorPlayerController::DebugApplyTagToSelf()
{
	if (AValorCharacter* PossessedCharacter = Cast<AValorCharacter>(GetPawn()))
	{
		PossessedCharacter->ApplyBulletTag(DebugTagStrength);
	}
}

void AValorPlayerController::ServerDebugKillMe_Implementation()
{
#if !UE_BUILD_SHIPPING
	if (AValorCharacter* PossessedCharacter = Cast<AValorCharacter>(GetPawn()))
	{
		PossessedCharacter->KillByEnvironment(nullptr);
	}
#endif
}

// ======================================================================================
// 관전
// ======================================================================================

void AValorPlayerController::GetSpectateCandidates(TArray<AValorCharacter*>& OutCandidates) const
{
	OutCandidates.Reset();
	const AValorPlayerState* OwnState = GetPlayerState<AValorPlayerState>();
	if (!OwnState || OwnState->GetTeam() == EValorTeam::None)
	{
		return;
	}

	for (TActorIterator<AValorCharacter> It(GetWorld()); It; ++It)
	{
		const AValorPlayerState* CandidateState = It->GetPlayerState<AValorPlayerState>();
		if (*It != GetPawn() && It->IsAlive() && CandidateState && CandidateState->GetTeam() == OwnState->GetTeam())
		{
			OutCandidates.Add(*It);
		}
	}

	// 순서를 고정한다(PlayerId 순). 서버·클라에서 같은 순서일 필요는 없지만 같은 화면에서 왼쪽·오른쪽 클릭 순서가 흔들리지 않아야 한다.
	OutCandidates.Sort([](const AValorCharacter& A, const AValorCharacter& B)
	{
		return A.GetPlayerState()->GetPlayerId() < B.GetPlayerState()->GetPlayerId();
	});
}

void AValorPlayerController::SpectateNext()
{
	CycleSpectate(1);
}

void AValorPlayerController::SpectatePrevious()
{
	CycleSpectate(-1);
}

void AValorPlayerController::CycleSpectate(int32 Direction)
{
	TArray<AValorCharacter*> Candidates;
	GetSpectateCandidates(Candidates);
	if (Candidates.Num() == 0)
	{
		// 볼 아군이 없다: 시체 시점으로 돌아간다(팀 전멸이면 곧 라운드가 끝난다).
		StopSpectating();
		return;
	}

	const int32 CurrentIndex = Candidates.IndexOfByKey(SpectateTarget.Get());
	const int32 NextIndex = CurrentIndex == INDEX_NONE ? 0 : (CurrentIndex + Direction + Candidates.Num()) % Candidates.Num();
	SetSpectateTarget(Candidates[NextIndex]);
}

void AValorPlayerController::SetSpectateTarget(AValorCharacter* NewTarget)
{
	if (!NewTarget || !IsLocalController())
	{
		return;
	}

	if (!SpectateCamera)
	{
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SpawnParameters.ObjectFlags |= RF_Transient;
		SpectateCamera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, SpawnParameters);
		if (SpectateCamera)
		{
			SpectateCamera->GetCameraComponent()->SetFieldOfView(103.0f);
			SpectateCamera->GetCameraComponent()->bConstrainAspectRatio = false;
		}
	}

	const bool bTargetChanged = SpectateTarget.Get() != NewTarget;
	SpectateTarget = NewTarget;
	if (SpectateCamera)
	{
		UpdateSpectateCamera(0.0f, bTargetChanged);
		SetViewTargetWithBlend(SpectateCamera, 0.0f);
	}
}

void AValorPlayerController::StopSpectating()
{
	SpectateTarget = nullptr;
	if (SpectateCamera)
	{
		SpectateCamera->Destroy();
		SpectateCamera = nullptr;
	}

	if (IsLocalController() && GetPawn())
	{
		SetViewTargetWithBlend(GetPawn(), 0.0f);
	}
}

void AValorPlayerController::UpdateSpectateCamera(float DeltaTime, bool bSnap)
{
	const AValorCharacter* Target = SpectateTarget.Get();
	if (!Target || !SpectateCamera)
	{
		return;
	}

	// 아군의 눈 위치와 시선(다른 머신에서는 복제된 조준 피치 + 몸 방향)으로 어깨 너머 카메라를 둔다. 벽에 막히면 당긴다.
	const FVector Pivot = Target->GetPawnViewLocation();
	const FRotator AimRotation = Target->GetBaseAimRotation();
	const FRotationMatrix AimAxes(AimRotation);
	const FVector Desired = Pivot - (AimAxes.GetUnitAxis(EAxis::X) * SpectateArmLength) + (AimAxes.GetUnitAxis(EAxis::Y) * SpectateShoulderOffset) + FVector(0.0f, 0.0f, 15.0f);

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ValorSpectateCamera), false);
	for (TActorIterator<AValorCharacter> It(GetWorld()); It; ++It)
	{
		QueryParams.AddIgnoredActor(*It);
	}
	FHitResult Hit;
	FVector CameraLocation = Desired;
	if (GetWorld()->SweepSingleByChannel(Hit, Pivot, Desired, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(12.0f), QueryParams))
	{
		CameraLocation = Hit.Location;
	}

	// 원격 캐릭터 위치는 복제 주기마다 조금씩 튀므로 위치만 살짝 부드럽게 따라간다(시선은 그대로).
	const FVector Smoothed = (bSnap || DeltaTime <= 0.0f) ? CameraLocation : FMath::VInterpTo(SpectateCamera->GetActorLocation(), CameraLocation, DeltaTime, 25.0f);
	SpectateCamera->SetActorLocationAndRotation(Smoothed, AimRotation);
}

// ======================================================================================
// 스킬 상점, 궁극기 포인트(개발용)
// ======================================================================================

void AValorPlayerController::ServerBuyAbility_Implementation(uint8 Slot)
{
	if (AValorMatchGameMode* MatchGameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AValorMatchGameMode>() : nullptr)
	{
		MatchGameMode->TryBuyAbility(this, static_cast<EValorAbilitySlot>(FMath::Min<uint8>(Slot, ValorAbilityRules::SlotCount - 1)));
	}
}

void AValorPlayerController::ServerSellAbility_Implementation(uint8 Slot)
{
	if (AValorMatchGameMode* MatchGameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AValorMatchGameMode>() : nullptr)
	{
		MatchGameMode->TrySellAbility(this, static_cast<EValorAbilitySlot>(FMath::Min<uint8>(Slot, ValorAbilityRules::SlotCount - 1)));
	}
}

void AValorPlayerController::ValorUltPoints(int32 Points)
{
	ServerDebugSetUltimatePoints(Points);
}

void AValorPlayerController::ServerDebugSetUltimatePoints_Implementation(int32 Points)
{
#if !UE_BUILD_SHIPPING
	if (AValorMatchGameMode* MatchGameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AValorMatchGameMode>() : nullptr)
	{
		MatchGameMode->DebugSetUltimatePoints(this, Points);
	}
#endif
}

void AValorPlayerController::ValorAgent(const FString& AgentName)
{
	ServerDebugSetAgent(AgentName);
}

void AValorPlayerController::ServerDebugSetAgent_Implementation(const FString& AgentName)
{
#if !UE_BUILD_SHIPPING
	if (AValorMatchGameMode* MatchGameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AValorMatchGameMode>() : nullptr)
	{
		MatchGameMode->SetAgentByName(this, AgentName);
	}
#endif
}

void AValorPlayerController::ClientFlashed_Implementation(float Seconds)
{
	// 이미 더 센 눈부심이 남아 있으면 그대로 둔다.
	const double Now = GetLocalTime();
	const double CurrentEnd = FlashStartTime + FlashSeconds;
	if (Now + Seconds > CurrentEnd)
	{
		FlashStartTime = Now;
		FlashSeconds = Seconds;
	}
}

void AValorPlayerController::ClientDazed_Implementation(float Seconds)
{
	ViewEffects->AddDaze(Seconds);
}

void AValorPlayerController::ClientNearsighted_Implementation(float Seconds)
{
	ViewEffects->AddNearsight(Seconds);
}

bool AValorPlayerController::GetAbilityMapCursor(FVector2D& OutLocation) const
{
	const AValorHUD* ValorHUD = GetHUD<AValorHUD>();
	const FValorAbilityMapView* View = ValorHUD ? ValorHUD->GetAbilityMapView() : nullptr;
	float X = 0.0f;
	float Y = 0.0f;
	return View && GetMousePosition(X, Y) && View->ScreenToWorld(FVector2D(X, Y), OutLocation);
}

float AValorPlayerController::GetFlashAlpha() const
{
	if (FlashSeconds <= 0.0f || FlashStartTime < 0.0)
	{
		return 0.0f;
	}

	const float Elapsed = static_cast<float>(GetLocalTime() - FlashStartTime);
	if (Elapsed >= FlashSeconds)
	{
		return 0.0f;
	}
	const float HoldSeconds = FlashSeconds * 0.7f;
	return Elapsed <= HoldSeconds ? 1.0f : 1.0f - ((Elapsed - HoldSeconds) / (FlashSeconds - HoldSeconds));
}

void AValorPlayerController::ServerSelectAgent_Implementation(TSubclassOf<UValorAgentDefinition> AgentClass)
{
	if (AValorMatchGameMode* MatchGameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AValorMatchGameMode>() : nullptr)
	{
		MatchGameMode->TrySelectAgent(this, AgentClass);
	}
}

void AValorPlayerController::ServerLockAgent_Implementation()
{
	if (AValorMatchGameMode* MatchGameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AValorMatchGameMode>() : nullptr)
	{
		MatchGameMode->TryLockAgent(this);
	}
}
