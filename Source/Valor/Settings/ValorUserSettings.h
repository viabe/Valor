#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Settings/ValorKeyBindingTypes.h"
#include "Settings/ValorSettingsTypes.h"
#include "Settings/ValorGraphicsSettings.h"
#include "Settings/ValorAudioSettings.h"
#include "Settings/ValorCrosshairCode.h"
#include "Settings/ValorMinimapSettings.h"
#include "ValorUserSettings.generated.h"

/**
 * 플레이어 설정(감도·조준 방식·조준선). 내 컴퓨터의 GameUserSettings.ini에 [/Script/Valor.ValorUserSettings]로 저장한다.
 *
 * 왜 클래스 기본 객체(CDO) 하나를 쓰나: config 클래스의 CDO는 엔진이 시작할 때 ini에서 값을 읽어 오므로,
 *   따로 만들고 불러올 필요 없이 어디서나 Get()으로 같은 값을 본다(에디터 PIE 창 여러 개도 같은 값을 쓴다).
 * 왜 UGameUserSettings를 상속하지 않나: 상속하면 저장할 때 해상도·창 모드까지 같이 써서, 도구 실행(-ResX=1280)이
 *   사용자의 화면 설정을 바꿔 버린다. 이 클래스는 자기 구역만 쓴다.
 * 네트워크: 복제하지 않는다. 서버는 결과(시점 회전, 조준 요청)만 받는다.
 */
UCLASS(config=GameUserSettings, configdonotcheckdefaults)
class VALOR_API UValorUserSettings : public UObject
{
	GENERATED_BODY()

public:
	static UValorUserSettings& Get();

	virtual void PostInitProperties() override;

	const FValorControlSettings& GetControls() const { return Controls; }
	const FValorCrosshairSettings& GetCrosshair() const { return Crosshair; }

	// 고친 뒤 Save()를 부른다(설정 창·콘솔 명령). 범위 밖 값은 Save가 잘라 낸다.
	FValorControlSettings& EditControls() { return Controls; }
	FValorCrosshairSettings& EditCrosshair() { return Crosshair; }

	// 범위 검사 → ini 파일에 바로 쓴다.
	void Save();

	void ResetControls();
	// 지금 설정 창이 고치는 조준선 칸(9-3)만 기본으로: 기본 / 조준(방식 포함) / 저격.
	void ResetCrosshair();

	// 조준·저격 조준선(9-3). 조준 중 그릴 조준선: Dot이면 nullptr(조준경 점), Primary면 기본, Custom이면 조준 전용.
	EValorAdsCrosshairMode GetAdsCrosshairMode() const { return AdsCrosshairMode; }
	void SetAdsCrosshairMode(EValorAdsCrosshairMode Mode) { AdsCrosshairMode = Mode; }
	const FValorCrosshairSettings* GetAdsCrosshair() const;
	const FValorCrosshairSettings& GetCustomAdsCrosshair() const { return AdsCrosshair; }
	FValorCrosshairSettings& EditCustomAdsCrosshair() { return AdsCrosshair; }
	const FValorSniperCrosshairSettings& GetSniperCrosshair() const { return SniperCrosshair; }
	FValorSniperCrosshairSettings& EditSniperCrosshair() { return SniperCrosshair; }

	// 설정 창 CROSSHAIR 탭이 고치는 칸: 0 기본, 1 조준, 2 저격. 저장하지 않는다(창을 열 때마다 기본부터는 아니다).
	int32 GetCrosshairEditProfile() const { return CrosshairEditProfile; }
	void SetCrosshairEditProfile(int32 Profile) { CrosshairEditProfile = FMath::Clamp(Profile, 0, 2); }
	// 설정 창 항목이 고치는 조준선: 칸이 조준이면 조준 전용, 아니면 기본.
	FValorCrosshairSettings& EditMenuCrosshair() { return CrosshairEditProfile == 1 ? AdsCrosshair : Crosshair; }

	// 발로란트 코드 ↔ 세 조준선(8-5, 9-3). 코드에 조준 전용(s;1)이 없으면 조준 방식이 CUSTOM일 때만 기본 조준선으로 바꾼다.
	FValorCrosshairCodeData MakeCrosshairCodeData() const;
	void ApplyCrosshairCode(const FValorCrosshairCodeData& Data);

	// 화면(8-5). 고친 뒤 Save()를 부르면 바뀐 값을 엔진에 바로 적용한다(해상도·창 모드는 그 값이 바뀌었을 때만).
	const FValorGraphicsSettings& GetGraphics() const { return Graphics; }
	FValorGraphicsSettings& EditGraphics() { return Graphics; }
	void ResetGraphics();
	// 켤 때 한 번(세션 서브시스템): 사용자가 바꾼 적이 있으면 적용. 명령줄에 창 크기를 줬으면 창은 그대로.
	void ApplySavedGraphics();

	// 소리(9-1). 고친 뒤 Save()를 부르면 바뀐 값을 바로 적용한다.
	const FValorAudioSettings& GetAudio() const { return Audio; }
	FValorAudioSettings& EditAudio() { return Audio; }
	void ResetAudio() { Audio = FValorAudioSettings(); }
	// 켤 때·내 컨트롤러가 시작할 때(새 오디오 장치가 생겼을 수 있다). 데디 서버는 오디오가 없어 아무것도 안 한다.
	void ApplySavedAudio();

	// 미니맵(설정 창 CONTROLS 탭 MINIMAP 열). 고친 뒤 Save()를 부른다. HUD가 매 프레임 읽는다.
	const FValorMinimapSettings& GetMinimap() const { return Minimap; }
	FValorMinimapSettings& EditMinimap() { return Minimap; }
	void ResetMinimap() { Minimap = FValorMinimapSettings(); }

	// 키 바꾸기(7-5). 동작별 지금 키(겹치는 키 없음, 키 없음은 EKeys::Invalid). Slot 0 기본 키, 1 보조 키(9-2).
	FKey GetKey(EValorKeyAction Action, int32 Slot = 0) const;
	// Key가 Action의 기본 키나 보조 키인가(키를 직접 보는 곳: 점수판·핑).
	bool IsKeyFor(EValorKeyAction Action, const FKey& Key) const;
	const TArray<FKey>& GetKeyTable() const;

	// Action에 Key를 묶고 바로 저장한다. 그 키를 쓰던 동작은 Action의 예전 키를 받는다(OutSwappedAction, 없으면 Count).
	// 묶을 수 없는 키(Esc·F10·~·Enter·마우스 이동·게임패드)면 아무것도 바꾸지 않고 false.
	bool SetKey(EValorKeyAction Action, const FKey& Key, EValorKeyAction& OutSwappedAction);
	// 칸을 골라 묶기·비우기(9-2). 바로 저장한다.
	bool SetKey(EValorKeyAction Action, int32 Slot, const FKey& Key, EValorKeyAction& OutSwappedAction, int32& OutSwappedSlot);
	void ClearKey(EValorKeyAction Action, int32 Slot);
	void ResetKeyBindings();

	// 저장값 그대로(확인 도구가 처음 설정을 되돌릴 때). 고친 뒤 Save()를 부른다.
	const FValorKeyBindings& GetKeyBindings() const { return KeyBindings; }
	void SetKeyBindings(const FValorKeyBindings& Bindings) { KeyBindings = Bindings; }

	// 키 표가 바뀌면(설정 창, 콘솔 ValorBindKey, 초기화 후 Save) 알린다. 입력 라우터가 입력 매핑을 다시 만든다.
	FSimpleMulticastDelegate OnKeyBindingsChanged;

	// 메인 메뉴: 이름(점수판·킬피드에 보이는 이름)과 마지막으로 참가한 주소. 이름이 비어 있으면 Player#### 를 만들어 저장한다.
	FString GetPlayerName();
	void SetPlayerName(const FString& NewName);
	const FString& GetLastJoinAddress() const { return LastJoinAddress; }
	void SetLastJoinAddress(const FString& Address) { LastJoinAddress = Address; }

	// 저장 파일 경로(로그·문서·도구 확인용).
	static FString GetSaveFilePath();

private:
	UPROPERTY(config)
	FValorControlSettings Controls;

	UPROPERTY(config)
	FValorCrosshairSettings Crosshair;

	UPROPERTY(config)
	FValorGraphicsSettings Graphics;

	UPROPERTY(config)
	EValorAdsCrosshairMode AdsCrosshairMode = EValorAdsCrosshairMode::Dot;

	UPROPERTY(config)
	FValorCrosshairSettings AdsCrosshair;

	UPROPERTY(config)
	FValorSniperCrosshairSettings SniperCrosshair;

	int32 CrosshairEditProfile = 0;

	UPROPERTY(config)
	FValorAudioSettings Audio;

	UPROPERTY(config)
	FValorMinimapSettings Minimap;

	// 마지막으로 엔진에 적용한 화면 설정(바뀐 것만 다시 적용한다).
	FValorGraphicsSettings AppliedGraphics;

	// 기본에서 바뀐 키만 저장한다(ValorKeyBindingTypes.h).
	UPROPERTY(config)
	FValorKeyBindings KeyBindings;

	UPROPERTY(config)
	FString PlayerName;

	UPROPERTY(config)
	FString LastJoinAddress = TEXT("127.0.0.1");

	// KeyBindings를 풀어 둔 표. 처음 읽을 때 만든다(CDO가 ini를 읽는 시점에는 키 목록(EKeys)이 아직 준비되지 않았을 수 있다).
	mutable TArray<FKey> CachedKeyTable;
	mutable bool bKeyTableCached = false;
};
