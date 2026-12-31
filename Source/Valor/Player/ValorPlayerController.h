#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/PlayerController.h"
#include "Weapons/Data/ValorWeaponDataAsset.h"
#include "Session/ValorSessionTypes.h"
#include "Settings/ValorKeyBindingTypes.h"
#include "ValorMatchTypes.h"
#include "Social/ValorChatTypes.h"
#include "ValorRangeTypes.h"
#include "ValorPlayerController.generated.h"

class AValorWeaponBase;
class USoundBase;

// 서버가 확정한 명중 1건(사수에게 보냄). 한 발이 한 대상에게 준 피해의 합(산탄은 펠릿 합산)이다.
USTRUCT()
struct FValorHitConfirm
{
	GENERATED_BODY()

	// 실드 + 체력에서 실제로 깎인 양(남은 체력보다 큰 피해는 잘린 값).
	UPROPERTY()
	float Damage = 0.0f;

	// 대표 부위(산탄은 가장 치명적인 펠릿).
	UPROPERTY()
	EValorHitZone HitZone = EValorHitZone::None;

	UPROPERTY()
	bool bKilled = false;
};

// 내가 죽었을 때의 정보(피해자에게 보냄). 사망 화면이 읽는다.
USTRUCT()
struct FValorDeathInfo
{
	GENERATED_BODY()

	// 비어 있으면 처치자 없음(낙사 등 이후 환경 피해).
	UPROPERTY()
	FString KillerName;

	// 처치 무기 클래스(총 또는 칼). 이름(FText) 대신 클래스 참조를 보내 NetGUID 하나로 끝내고, 클라가 CDO에서 이름을 읽는다.
	UPROPERTY()
	TSubclassOf<AActor> WeaponClass;

	UPROPERTY()
	bool bHeadshot = false;

	// 부활 시각(서버 월드 시간). 클라는 GameState의 서버 시간 추정치와 비교해 남은 시간을 표시한다.
	UPROPERTY()
	float RespawnServerTime = 0.0f;
};

/**
 * 플레이어 컨트롤러: 입력 모드 설정 + "이 플레이어 화면에만" 필요한 전투 피드백의 수신 창구.
 *
 * 왜 컨트롤러인가: 명중 확인·피격 방향·사망 정보는 그 플레이어 한 명에게만 의미가 있다. 컨트롤러는 소유 연결에만 존재하는
 *   액터이므로 Client RPC가 정확히 그 플레이어에게만 가고, 캐릭터가 죽어 다른 캐릭터로 바뀌어도(리스폰) 그대로 남는다.
 * 네트워크:
 *   - 명중 확인/피격 방향: Client Unreliable. 연사 중 매 발 오는 순수 연출이라 유실돼도 다음 발이 덮는다.
 *   - 사망 정보: Client Reliable. 한 번뿐이고 빠지면 사망 화면이 비므로 신뢰성으로 보낸다.
 * 트레이드오프: HUD가 매 프레임 여기 값을 읽는 폴링 방식이다. 이벤트 구독보다 단순하고, 값이 몇 개뿐이라 비용이 없다.
 */
UCLASS()
class VALOR_API AValorPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AValorPlayerController();

	// 피격 방향 표시 1건(로컬 전용 기록).
	struct FDamageIndicator
	{
		FVector SourceLocation = FVector::ZeroVector;
		double LocalTime = 0.0;
		float Damage = 0.0f;
	};

	UFUNCTION(Client, Unreliable)
	void ClientNotifyHitConfirmed(const FValorHitConfirm& HitConfirm);

	UFUNCTION(Client, Unreliable)
	void ClientNotifyDamageTaken(FVector_NetQuantize SourceLocation, float Damage);

	UFUNCTION(Client, Reliable)
	void ClientNotifyKilled(const FValorDeathInfo& DeathInfo);

	// 섬광에 눈이 부심(서버가 시선·가림으로 시간을 정해 이 플레이어에게만 보낸다). 화면 연출만 한다.
	UFUNCTION(Client, Reliable)
	void ClientFlashed(float Seconds);

	// 어지러움·근시에 걸림(서버가 이 플레이어에게만 보낸다). 화면 연출이고, 어지러움의 감속은 서버가 따로 건다.
	UFUNCTION(Client, Reliable)
	void ClientDazed(float Seconds);

	UFUNCTION(Client, Reliable)
	void ClientNearsighted(float Seconds);

	class UValorViewEffectsComponent* GetViewEffects() const { return ViewEffects; }

	// 스킬 지도 위 커서가 가리키는 곳(월드 XY). 지도가 없거나 커서가 지도 밖이면 false.
	bool GetAbilityMapCursor(FVector2D& OutLocation) const;

	// 메뉴·스킬 지도가 열려 있으면 커서를 켠다. 상태가 바뀔 때마다 부른다.
	void RefreshCursorMode();

	// 지금 눈부심 세기(0~1). 처음 70%는 하얗게 가득, 남은 시간에 걸쳐 걷힌다.
	float GetFlashAlpha() const;

	// === 상점 ===
	// 구매 메뉴(로컬 화면). 구매 단계에 살아 있을 때만 열린다. 열려 있으면 마우스 커서가 보이고 시점 회전이 멈춘다.
	void ToggleBuyMenu();
	void SetBuyMenuOpen(bool bOpen);
	bool IsBuyMenuOpen() const { return bBuyMenuOpen; }

	// 서버 RPC: 규칙 검사(구매 단계·크레딧·상점 목록)는 서버 게임 모드가 한다. 실패는 조용히 무시한다(크레딧 복제로 결과가 보인다).
	UFUNCTION(Server, Reliable)
	void ServerBuyWeapon(TSubclassOf<AValorWeaponBase> WeaponClass);

	UFUNCTION(Server, Reliable)
	void ServerSellWeapon(TSubclassOf<AValorWeaponBase> WeaponClass);

	UFUNCTION(Server, Reliable)
	void ServerBuyShield(int32 ShieldIndex);

	UFUNCTION(Server, Reliable)
	void ServerSellShield(int32 ShieldIndex);

	// 요원 선택 단계: 고르기·확정(규칙 검사는 서버 게임 모드).
	UFUNCTION(Server, Reliable)
	void ServerSelectAgent(TSubclassOf<UValorAgentDefinition> AgentClass);

	UFUNCTION(Server, Reliable)
	void ServerLockAgent();

	// 요원 선택 창이 열려 있나(선택 단계 동안 자동으로 열리고 커서가 보인다).
	bool IsAgentSelectOpen() const { return bAgentSelectOpen; }

	// === 설정 창(로컬 화면) ===
	// Esc(패키지·-game) 또는 F10(에디터 PIE는 Esc가 플레이를 끝내므로)으로 연다. 구매 메뉴가 열려 있으면 Esc는 그것부터 닫는다.
	// 열려 있으면 커서가 보이고 시점·사격·스킬 입력이 멈춘다(이동은 된다). 언제든(요원 선택·관전 중에도) 열 수 있다.
	void HandleMenuKey();
	void SetSettingsOpen(bool bOpen);
	// 설정 창 KEYS 탭에서 키를 기다리는 중이면 이 키를 묶고 true(Esc·F10은 취소). 위젯 설정 창이 마우스 버튼·휠을 여기로 넘긴다.
	bool TryCaptureSettingsKey(const FKey& Key);
	bool IsSettingsOpen() const { return bSettingsOpen; }

	// 사격·조준·스킬·관전 클릭을 막는 메뉴(구매·설정)가 열려 있나. 요원 선택 창은 캐릭터 입력과 따로 막힌다.
	bool IsGameplayMenuOpen() const { return bBuyMenuOpen || bSettingsOpen; }

	// 설정 창이 보고 있는 탭(0 = 조작, 1 = 조준선, 2 = 키). HUD가 그리고 바꾼다.
	int32 SettingsTab = 0;

	// 설정 창 KEYS 탭(7-5): 키를 기다리는 동작(Count면 기다리지 않음). 다음에 누른 키(마우스 버튼·휠 포함)를 묶는다.
	// Esc는 취소(창은 닫히지 않는다). 탭을 바꾸거나 창을 닫으면 취소된다. HUD가 클릭으로 시작하고, 키는 InputKey가 받는다.
	EValorKeyAction KeyCaptureAction = EValorKeyAction::Count;
	// 기다리는 칸(9-2): 0 기본 키, 1 보조 키. 기다리는 중 Backspace는 그 칸을 비운다.
	int32 KeyCaptureSlot = 0;

	// 마지막 키 바꾸기 결과(설정 창 아래에 보인다. 예: "JUMP = V  (MELEE MOVED TO SPACE)").
	FString KeyBindMessage;

	FValorRangeStats RangeStats;

	void BeginKeyCapture(EValorKeyAction Action, int32 Slot = 0);
	void CancelKeyCapture();

	// === 채팅·핑(7-4, ValorPlayerControllerChat.cpp) ===
	// Enter = 팀 채팅, Shift+Enter = 모두 채팅 입력 칸. 글자는 InputKey가 받는다: Enter 보내기, Esc 닫기, Tab 팀↔모두, Ctrl+V 붙여넣기.
	// 입력 칸이 열린 동안 키보드는 게임으로 가지 않는다(마우스·이미 누르고 있던 키를 떼는 것은 그대로). 메인 메뉴·설정 창에서는 열리지 않는다.
	// 핑 키(기본 Z): 화면 가운데가 닿은 곳을 우리 팀(팀이 없으면 나만)에게 4초 보여 준다. 한 사람의 핑은 하나.
	// 네트워크: 서버 RPC로 보내면 서버가 거르고(글자·길이·보내기 제한·핑 거리) 받을 사람마다 Client RPC로 보낸다.
	struct FChatLogEntry
	{
		FValorChatMessage Message;
		double LocalTime = 0.0;
		// 서버 안내(보내기 제한 등). 보낸 사람 없이 한 줄.
		bool bNotice = false;
		// 핑이 남긴 무전 줄(7-6, "Enemy spotted"). 핑을 음소거하면 같이 숨는다.
		bool bPing = false;
	};

	struct FPingMarker
	{
		FVector Location = FVector::ZeroVector;
		FString SenderName;
		double LocalTime = 0.0;
		EValorPingType Type = EValorPingType::Location;
	};

	void OpenChat(EValorChatChannel Channel);
	void CloseChat();
	bool IsChatOpen() const { return bChatOpen; }
	EValorChatChannel GetChatChannel() const { return ChatChannel; }
	const FString& GetChatDraft() const { return ChatDraft; }
	const TArray<FChatLogEntry>& GetChatLog() const { return ChatLog; }
	// 아직 보이는 핑(오래된 것은 읽을 때 거른다).
	const TArray<FPingMarker>& GetPings() const { return Pings; }
	double GetChatTime() const { return GetLocalTime(); }

	// 화면 가운데가 닿은 곳에 핑을 보낸다. 닿은 곳이 없으면(하늘·너무 멂) false.
	// 종류(7-6): 가운데 가까이 보이는 적이 있으면 적 발견(적 위치), 0.35초 안에 두 번 누르면 위험.
	bool RequestPing();

	UFUNCTION(Server, Reliable)
	void ServerSendChat(const FString& Text, EValorChatChannel Channel);

	// 적 발견이면 Target = 그 적. 서버가 보이는 산 적인지 다시 보고, 아니면 위치 핑으로 바꾼다.
	UFUNCTION(Server, Reliable)
	void ServerPing(FVector_NetQuantize Location, EValorPingType Type, AActor* Target);

	UFUNCTION(Client, Reliable)
	void ClientReceiveChat(const FValorChatMessage& Message);

	UFUNCTION(Client, Reliable)
	void ClientReceivePing(FVector_NetQuantize Location, const FString& SenderName, EValorPingType Type);

	UFUNCTION(Client, Reliable)
	void ClientChatNotice(const FString& Text);

	// 콘솔: ValorSay gg(모두), ValorTeamSay rotate b(팀).
	UFUNCTION(Exec)
	void ValorSay(const FString& Text);

	UFUNCTION(Exec)
	void ValorTeamSay(const FString& Text);

	// === 음소거(7-6, ValorPlayerControllerSocial.cpp) ===
	// 이 화면에서만 그 사람의 채팅·핑을 숨긴다(서버는 그대로 보낸다. HUD가 그릴 때 거른다 → 풀면 지난 줄도 다시 보인다).
	// 이름 기준(서버가 이름이 겹치지 않게 한다). 컨트롤러와 함께 사라지므로 서버를 나가면 풀린다.
	// 설정 창 PLAYERS 탭, 콘솔 ValorMute <이름>(채팅·핑 둘 다 켜기/끄기), ValorUnmuteAll.
	bool IsChatMuted(const FString& PlayerName) const { return MutedChatNames.Contains(PlayerName); }
	bool IsPingMuted(const FString& PlayerName) const { return MutedPingNames.Contains(PlayerName); }
	void SetChatMuted(const FString& PlayerName, bool bMuted);
	void SetPingMuted(const FString& PlayerName, bool bMuted);
	void ClearMutes();

	UFUNCTION(Exec)
	void ValorMute(const FString& PlayerName);

	UFUNCTION(Exec)
	void ValorUnmuteAll();

	// 채팅 거르기(9-6): ValorChatFilter 0/1(저장). 인자 없이(-1)는 지금 상태만 알림.
	UFUNCTION(Exec)
	void ValorChatFilter(int32 Enable = -1);

	// 서버가 받아들여 보낸 채팅·핑 수(서버에서만 센다. 도구 확인용).
	int32 GetServerAcceptedChatCount() const { return ServerAcceptedChats; }
	int32 GetServerAcceptedPingCount() const { return ServerAcceptedPings; }
	// 적 발견 요청 수와 그중 서버가 적 발견으로 인정한 수(7-6).
	int32 GetServerEnemyPingRequestCount() const { return ServerEnemyPingRequests; }
	int32 GetServerEnemyPingAcceptedCount() const { return ServerEnemyPingsAccepted; }

	// 설정 창의 "나가기"는 두 번 눌러야 한다(실수 방지). 첫 클릭부터 이 시각까지 다시 누르면 나간다(로컬 시각).
	double LeaveConfirmUntil = -1.0;

	// === 항복 투표(7-3) ===
	// 찬성(우리 팀 투표가 없으면 새 투표 시작) / 반대. 키 F5·F6(투표 중에만), 설정 창 SURRENDER 버튼, 콘솔 ValorSurrender·ValorSurrenderNo.
	void SurrenderVote(bool bYes);

	// 서버가 보낸 우리 팀 투표 상태와 받은 시각(로컬 실제 시간). 끝난 투표의 결과는 잠시 보인다.
	const FValorSurrenderVoteView& GetSurrenderVoteView() const { return SurrenderVoteView; }
	double GetSurrenderVoteReceivedTime() const { return SurrenderVoteReceivedTime; }
	// 시작할 수 없을 때 서버가 보낸 이유(예: "YOU CAN SURRENDER FROM ROUND 5")와 받은 시각.
	const FString& GetSurrenderNotice() const { return SurrenderNotice; }
	double GetSurrenderNoticeTime() const { return SurrenderNoticeTime; }

	UFUNCTION(Client, Reliable)
	void ClientSurrenderVote(const FValorSurrenderVoteView& View);

	UFUNCTION(Client, Reliable)
	void ClientSurrenderNotice(const FString& Notice);

	UFUNCTION(Exec)
	void ValorSurrender();

	UFUNCTION(Exec)
	void ValorSurrenderNo();

	// === 잠수 감지(8-2) ===
	// 서버: 마지막으로 입력이 있었던 서버 시각(클라가 알린다). 잠수 시간을 세지 않는 동안은 게임 모드가 지금으로 맞춘다.
	double GetLastActivityServerTime() const { return LastActivityServerTime; }
	void ResetActivity(double ServerTime) { LastActivityServerTime = ServerTime; }
	// 서버: 경고를 보냈는가(같은 경고를 거듭 보내지 않는다).
	bool bAfkWarned = false;
	// 클라: 내보낼 서버 시각(경고 중), 없으면 음수.
	float GetAfkKickServerTime() const { return AfkKickServerTime; }

	UFUNCTION(Client, Reliable)
	void ClientAfkWarning(float KickServerTime);

	// 서버가 내보낼 때(엔진 GameSession::KickPlayer). 이유를 메뉴에 보이도록 세션에 남긴다.
	virtual void ClientWasKicked_Implementation(const FText& KickReason) override;

	// === 대기실 팀 바꾸기(7-7) ===
	// 상대 팀으로 옮긴다(대기실에서만, 서버가 판정). 설정 창 SWITCH TEAM 버튼, 콘솔 ValorSwitchTeam. 결과는 채팅 창 안내.
	void SwitchTeam();

	UFUNCTION(Exec)
	void ValorSwitchTeam();

	// === 맵 고르기(9-5, ValorPlayerControllerMapVote.cpp) ===
	// 경기 끝 결과 화면에서 다음 맵 투표. Index는 0부터(키 1·2·3, 콘솔 ValorVoteMap 1~3). 다시 고르면 바뀐다.
	void VoteMap(int32 Index);
	// 내가 고른 칸(이번 투표, 없으면 INDEX_NONE). 투표가 바뀌면(칸 이름이 달라지면) 풀린다.
	int32 GetMyMapVote() const;

	UFUNCTION(Exec)
	void ValorVoteMap(int32 Number);

	// === 서버 연결 상태(클라) ===
	// 서버에서 마지막으로 패킷을 받은 뒤 지난 실제 시간(초). 서버에 붙은 클라가 아니면 0.
	// 서버 프로세스가 갑자기 죽으면 접속을 닫는 신호가 오지 않아 엔진은 시간 초과까지 아무것도 알리지 않는다. HUD가 이 값으로 경고를 띄운다.
	float GetServerSilenceSeconds() const;
	// 엔진이 끊김으로 판정하는 시간(초, IpNetDriver ConnectionTimeout). 서버에 붙은 클라가 아니거나 시간 초과가 꺼져 있으면(PIE) 0.
	float GetServerTimeoutSeconds() const;

	// === 메인 메뉴(ValorMenuGameMode, 혼자) ===
	// 이름·주소 입력 칸, 방 모드, 확인 메시지. HUD가 그리고 클릭을 넘긴다. 키보드 글자는 InputKey에서 받는다.
	// PIE에서 경기 위에 띄운 시작 화면도 메뉴로 친다(아래 IsAtPieStartScreen).
	bool IsInMainMenu() const;

	// 에디터 PIE의 시작 화면(UValorSessionSubsystem::ShouldShowPieStartScreen). 서버 쪽 컨트롤러에도 값이 있어
	// 경기 모드가 모두 플레이를 누를 때까지 시작을 미룬다. PIE가 아니면 서버는 이 알림을 무시한다(클라가 경기를 붙잡아 둘 수 없게).
	bool IsAtPieStartScreen() const { return bPieStartScreen; }
	UFUNCTION(Server, Reliable)
	void ServerSetAtPieStartScreen(bool bAtStartScreen);
	EValorMenuField GetMenuFocus() const { return MenuFocus; }
	const FString& GetMenuNameText() const { return MenuNameText; }
	const FString& GetMenuAddressText() const { return MenuAddressText; }
	EValorHostMode GetMenuHostMode() const { return MenuHostMode; }
	const FString& GetMenuMessage() const { return MenuMessage; }

	void FocusMenuField(EValorMenuField Field);
	void SetMenuHostMode(EValorHostMode Mode) { MenuHostMode = Mode; }
	// 시작 화면의 플레이: 저장된 서버 → 이 PC에 떠 있는 서버 → 새로 띄운 로컬 서버 순으로 고른다(ValorSession::ChoosePlayTarget).
	void MenuPlay();
	// 시작 화면 뒤의 서버 화면(이름·주소·LAN 목록·로컬 서버, 캔버스). 시작 화면 위젯이 없으면 늘 이 화면이 보인다.
	bool IsMenuServerPageOpen() const { return bMenuServerPageOpen; }
	void SetMenuServerPageOpen(bool bOpen);
	// 개발용: 이 PC에 데디 서버를 띄우고 붙는다 / 끈다.
	void MenuStartLocalServer();
	void MenuStopLocalServer();
	void MenuJoin();
	// 같은 망 서버 목록(8-3)의 JOIN: 주소 칸에 넣고 MenuJoin과 같이 참가.
	void MenuJoinAddress(const FString& Address);
	void MenuCancelJoin();
	void MenuQuit();
	void DismissMenuMessage();

	// 키 입력: 메인 메뉴 입력 칸이 선택돼 있으면 글자를 받고, 메뉴에서 Esc는 설정 창·입력 칸을 닫는다.
	virtual bool InputKey(const FInputKeyParams& Params) override;

	// ValorMainMenu: 메인 메뉴로(서버에서 나간다). PIE에서 메뉴를 볼 때도 쓴다.
	UFUNCTION(Exec)
	void ValorMainMenu();

	// 설정의 이름을 서버에 알린다(접속 URL의 Name은 온라인 서브시스템 별명이 덮어써서 직접 보낸다). 서버가 거르고 중복이면 번호를 붙인다.
	UFUNCTION(Server, Reliable)
	void ServerSetProfileName(const FString& DesiredName);

	// 스킬 충전 구매·되팔기(칸 번호 = EValorAbilitySlot).
	UFUNCTION(Server, Reliable)
	void ServerBuyAbility(uint8 Slot);

	UFUNCTION(Server, Reliable)
	void ServerSellAbility(uint8 Slot);

	virtual void PlayerTick(float DeltaTime) override;
	virtual void BuildInputStack(TArray<UInputComponent*>& InputStack) override;
	virtual void UpdateHiddenComponents(const FVector& ViewLocation, TSet<FPrimitiveComponentId>& OutHiddenComponents) override;

	// 마우스 시점: 이번 프레임 마우스 원시 이동량(카운트) × 설정 감도로 직접 돌린다(아래 cpp 설명).
	virtual void UpdateRotation(float DeltaTime) override;

	// 지금 조준 감도 배율(조준 중이면 조준 감도 배율 × 줌 비율, 아니면 1). 도구·HUD 확인용.
	float GetCurrentLookSensitivityScale() const;

	// 콘솔 변수 Valor.Input.RawMouseLook(기본 1). 켜져 있으면 캐릭터는 마우스가 움직인 프레임에 IA_Look으로 시점을 돌리지 않는다.
	static bool UsesRawMouseLook();

	// 이번 프레임에 마우스 원시 이동량이 있나(IA_Look 값이 마우스에서 왔는지 게임패드에서 왔는지 가른다).
	bool HasRawMouseMovementThisFrame() const;

	// === 설정 콘솔 명령(정확한 숫자를 넣을 때). 바로 저장된다 ===
	// ValorSens 0.4: 감도(발로란트와 같은 숫자). ValorScopedSens 1: 조준 감도 배율. ValorCrosshairColor 00FF00: 조준선 색.
	// ValorSettings: 설정 창 열기·닫기.
	UFUNCTION(Exec)
	void ValorSens(float Sensitivity);

	UFUNCTION(Exec)
	void ValorScopedSens(float Multiplier);

	UFUNCTION(Exec)
	void ValorCrosshairColor(const FString& HexColor);

	// 발로란트 조준선 코드(8-5). ValorCrosshairImport 0;P;c;1;d;1: 가져오기. ValorCrosshairExport: 지금 조준선 코드를 콘솔에 쓰고 클립보드에.
	UFUNCTION(Exec)
	void ValorCrosshairImport(const FString& Code);

	UFUNCTION(Exec)
	void ValorCrosshairExport();

	// 사격장(8-6): 내 명중 기록(서버 명중 확인으로 센다, 로컬). ValorRangeReset으로 지운다. 사격장 HUD가 읽는다.
	const FValorRangeStats& GetRangeStats() const { return RangeStats; }

	UFUNCTION(Exec)
	void ValorRangeReset();

	UFUNCTION(Exec)
	void ValorSettings();

	// ValorBindKey Jump V: 키 바꾸기(동작 이름은 Settings.md, 키 이름은 엔진 키 이름: SpaceBar, LeftMouseButton, MouseScrollUp, One...).
	// ValorResetKeys: 모든 키를 기본으로. ValorKeys: 지금 키 목록을 콘솔에 쓴다.
	UFUNCTION(Exec)
	void ValorBindKey(const FString& ActionName, const FString& KeyName);

	// ValorBindKey2 Jump MouseScrollDown: 보조 키(9-2). 키 이름 None이면 보조 키를 비운다.
	UFUNCTION(Exec)
	void ValorBindKey2(const FString& ActionName, const FString& KeyName);

	UFUNCTION(Exec)
	void ValorResetKeys();

	UFUNCTION(Exec)
	void ValorKeys();

	// === 개발용 콘솔 명령(경기 모드 테스트). 출시 빌드에서는 서버가 무시한다 ===
	// ValorCredits 9000: 내 크레딧을 정한다.
	UFUNCTION(Exec)
	void ValorCredits(int32 Amount);

	// ValorSkipPhase: 지금 단계(대기·구매·교전·라운드 종료·경기 종료)를 바로 끝낸다. 교전을 건너뛰면 시간 종료(수비 승)로 처리된다.
	UFUNCTION(Exec)
	void ValorSkipPhase();

	UFUNCTION(Server, Reliable)
	void ServerDebugSetCredits(int32 Amount);

	UFUNCTION(Server, Reliable)
	void ServerDebugSkipPhase();

	// ValorAddBot [A|B]: 봇을 팀에 넣는다(생략하면 인원이 적은 팀). 행동은 ValorBotMode(기본 Idle = 허수아비).
	UFUNCTION(Exec)
	void ValorAddBot(const FString& Team);

	// ValorKillMe: 내 캐릭터를 즉사시킨다(관전 확인용).
	UFUNCTION(Exec)
	void ValorKillMe();

	// ValorUltPoints 6: 내 궁극기 포인트를 정한다.
	UFUNCTION(Exec)
	void ValorUltPoints(int32 Points);

	// ValorAgent Omen: 경기 중에 요원을 바꾼다(개발용).
	UFUNCTION(Exec)
	void ValorAgent(const FString& AgentName);

	UFUNCTION(Server, Reliable)
	void ServerDebugSetAgent(const FString& AgentName);

	UFUNCTION(Server, Reliable)
	void ServerDebugSetUltimatePoints(int32 Points);

	UFUNCTION(Server, Reliable)
	void ServerDebugAddBot(uint8 Team);

	// ValorBotMode Idle|Strafe|Fight|Hunt: 모든 봇(지금 + 앞으로 넣을 봇)의 행동. 기본 Idle(허수아비).
	//   Strafe = 제자리 좌우 무빙만, Fight = 무빙하다 보이는 적을 쏜다, Hunt = 적 쪽으로 걸어가며 싸운다.
	UFUNCTION(Exec)
	void ValorBotMode(const FString& Mode);

	// ValorBotSkill Easy|Normal|Hard: 봇 실력(반응 시간·조준 오차·회전 속도·머리 조준 확률).
	UFUNCTION(Exec)
	void ValorBotSkill(const FString& SkillName);

	UFUNCTION(Server, Reliable)
	void ServerDebugSetBotConfig(const FString& Mode, const FString& SkillName);

	UFUNCTION(Server, Reliable)
	void ServerDebugKillMe();

	// ValorTagMe [간격초|off] [세기%]: 서버가 일정 간격으로 내 캐릭터에 피격 감속을 건다(피해 없음). 혼자 창 하나로 감속을 확인하는 용도.
	// 생략하면 1.5초마다 72.5%, "ValorTagMe off" 또는 0이면 끈다. 예) ValorTagMe 1 25 = 1초마다 벽 관통 세기.
	UFUNCTION(Exec)
	void ValorTagMe(const FString& IntervalSeconds, const FString& StrengthPercent);

	UFUNCTION(Server, Reliable)
	void ServerDebugTagLoop(float IntervalSeconds, float Strength);

	// === 관전(로컬 화면 전용) ===
	// 경기 모드에서 죽으면 DeathCamSeconds 동안 시체 시점을 보여 준 뒤 살아 있는 아군 뒤 3인칭 카메라로 넘어간다.
	// 왼쪽 클릭 = 다음 아군, 오른쪽 클릭 = 이전 아군. 보던 아군이 죽으면 다음 아군으로, 아군이 없으면 시체 시점으로 돌아간다.
	// 네트워크: 카메라는 이 화면에만 있으면 되므로 복제하지 않는다. 아군 위치·시선(조준 피치)은 이미 복제되는 캐릭터 값을 쓴다.
	bool IsSpectating() const { return SpectateTarget.IsValid(); }
	class AValorCharacter* GetSpectateTarget() const { return SpectateTarget.Get(); }
	void SpectateNext();
	void SpectatePrevious();

	// === HUD가 읽는 값(로컬 월드 시간 기준) ===
	const FValorHitConfirm& GetLastHitConfirm() const { return LastHitConfirm; }
	double GetLastHitConfirmTime() const { return LastHitConfirmTime; }
	const TArray<FDamageIndicator>& GetDamageIndicators() const { return DamageIndicators; }
	const FValorDeathInfo& GetLastDeathInfo() const { return LastDeathInfo; }
	bool HasDeathInfo() const { return bHasDeathInfo; }

	// ValorTagMe를 켠 상태인지(HUD 개발 표시용, 이 화면에서 켠 경우).
	bool IsDebugTagLoopRequested() const { return bDebugTagLoopRequested; }

protected:
	virtual void BeginPlay() override;
	// 접속이 끊겨 캐릭터를 치우기 직전(서버). 재접속(7-2)용으로 경기 모드가 지금 장비를 기록한다(Logout은 캐릭터를 치운 뒤에 불린다).
	virtual void PawnLeavingGame() override;
	virtual void AcknowledgePossession(APawn* InPawn) override;

	// 명중 확인음(선택). 비워 두면 소리 없이 히트마커만 그린다. 발로란트처럼 헤드샷은 따로 구분할 수 있다.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Feedback")
	TObjectPtr<USoundBase> HitConfirmSound;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Feedback")
	TObjectPtr<USoundBase> HeadshotConfirmSound;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Feedback")
	TObjectPtr<USoundBase> KillConfirmSound;

	// 죽은 뒤 관전으로 넘어가기 전 시체 시점 시간(초).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Spectate", meta=(ClampMin="0.0"))
	float DeathCamSeconds = 2.0f;

	// 관전 카메라: 아군 눈 뒤로 이만큼, 오른쪽으로 ShoulderOffset만큼(어깨 너머 시점).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Spectate", meta=(ClampMin="50.0"))
	float SpectateArmLength = 230.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Spectate")
	float SpectateShoulderOffset = 40.0f;

	// 동시에 기억할 피격 방향 표시 수. 오래된 것부터 버린다.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Feedback", meta=(ClampMin="1"))
	int32 MaxDamageIndicators = 8;

private:
	FValorHitConfirm LastHitConfirm;
	double LastHitConfirmTime = -1000.0;

	TArray<FDamageIndicator> DamageIndicators;

	// UPROPERTY: 안에 든 무기 클래스 참조를 GC가 추적하게 한다(사망 화면이 읽는 동안 클래스가 내려가지 않게).
	UPROPERTY(Transient)
	FValorDeathInfo LastDeathInfo;

	bool bHasDeathInfo = false;

	bool bBuyMenuOpen = false;
	bool bAgentSelectOpen = false;
	bool bSettingsOpen = false;

	// 메인 메뉴 입력 상태.
	EValorMenuField MenuFocus = EValorMenuField::None;
	FString MenuNameText;
	FString MenuAddressText;
	EValorHostMode MenuHostMode = EValorHostMode::Match;
	FString MenuMessage;
	bool bMenuServerPageOpen = false;

	bool bPieStartScreen = false;
	void OpenPieStartScreen();
	void ClosePieStartScreen();
	bool HandleMenuTextKey(const FInputKeyParams& Params);
	void CommitMenuName();

	// 캔버스 HUD 클릭 영역용 커서 모드(구매 메뉴·요원 선택 창·설정 창이 같이 쓴다). 하나라도 열려 있으면 커서를 켠다.
	void ApplyCursorMode(bool bCursor);

	UPROPERTY(VisibleAnywhere, Category="Valor|View")
	TObjectPtr<class UValorViewEffectsComponent> ViewEffects;

	double FlashStartTime = -1.0;
	float FlashSeconds = 0.0f;

	// 관전
	void CycleSpectate(int32 Direction);
	void SetSpectateTarget(class AValorCharacter* NewTarget);
	void StopSpectating();
	void UpdateSpectateCamera(float DeltaTime, bool bSnap);
	void GetSpectateCandidates(TArray<class AValorCharacter*>& OutCandidates) const;

	TWeakObjectPtr<class AValorCharacter> SpectateTarget;

	UPROPERTY(Transient)
	TObjectPtr<class ACameraActor> SpectateCamera;

	// 관전을 시작할 로컬 시각(죽은 뒤 DeathCamSeconds). 음수면 예약 없음.
	double SpectateStartTime = -1.0;

	// 항복 투표(7-3): 서버에 보내는 표, 클라가 받은 상태.
	UFUNCTION(Server, Reliable)
	void ServerSurrenderVote(bool bYes);

	// 대기실 팀 바꾸기(7-7).
	UFUNCTION(Server, Reliable)
	void ServerSwitchTeam();

	// 맵 고르기(9-5).
	UFUNCTION(Server, Reliable)
	void ServerVoteMap(int32 Index);
	bool HandleMapVoteKey(const FInputKeyParams& Params);
	int32 MyMapVote = INDEX_NONE;
	TArray<FString> MyMapVoteOptions;

	// 잠수 감지(8-2): 클라는 입력이 있으면 1초에 한 번까지 서버에 알린다.
	UFUNCTION(Server, Unreliable)
	void ServerNotifyActivity();
	void NoteLocalActivity();
	double LastActivityServerTime = 0.0;
	double LastActivityReportTime = -1.0;
	float AfkKickServerTime = -1.0f;

	FValorSurrenderVoteView SurrenderVoteView;
	double SurrenderVoteReceivedTime = -1.0;
	FString SurrenderNotice;
	double SurrenderNoticeTime = -1.0;

	double GetLocalTime() const;
	void ClearDeathFeedback();

	// 채팅·핑(클라: 입력 칸·받은 줄·핑, 서버: 보내기 제한).
	bool bChatOpen = false;
	EValorChatChannel ChatChannel = EValorChatChannel::Team;
	FString ChatDraft;
	TArray<FChatLogEntry> ChatLog;
	TArray<FPingMarker> Pings;
	ValorChatRules::FRateLimiter ChatLimiter;
	ValorChatRules::FRateLimiter PingLimiter;
	int32 ServerAcceptedChats = 0;
	int32 ServerAcceptedPings = 0;
	int32 ServerEnemyPingRequests = 0;
	int32 ServerEnemyPingsAccepted = 0;
	void HandleChatKey(const FInputKeyParams& Params);
	void AddChatLogEntry(const FChatLogEntry& Entry);

	// 위험 핑(두 번 누름)을 가르는 마지막 핑 키 시각(로컬).
	double LastPingPressTime = -10.0;

	// 음소거한 이름(로컬).
	TSet<FString> MutedChatNames;
	TSet<FString> MutedPingNames;

	// ValorTagMe(서버): 반복 타이머와 세기. 클라: 켰는지(HUD 표시).
	FTimerHandle DebugTagTimerHandle;
	float DebugTagStrength = 0.725f;
	bool bDebugTagLoopRequested = false;
	void DebugApplyTagToSelf();
};
