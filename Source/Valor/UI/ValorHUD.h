#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "UI/ValorAbilityMap.h"
#include "UI/ValorMinimap.h"
#include "ValorMatchTypes.h"
#include "ValorHUD.generated.h"

struct FValorShooterStance;
struct FValorSprayEvaluation;
struct FValorCrosshairSettings;
struct FValorCrosshairLineSettings;
struct FValorSniperCrosshairSettings;
struct FValorCrosshairRect;
class AValorCharacter;
class AValorFlameReturn;
class UValorAbilityCastComponent;
class UValorAgentAbility;
class UValorAgentDefinition;
class UValorHUDWidget;
class UValorMainMenuWidget;
class UValorShopWidget;
class UValorScoreboardWidget;
class UValorAgentSelectWidget;
class UValorSettingsWidget;
class UWidget;
class UTexture;
class UTexture2D;

/**
 * 발로란트식 크로스헤어 HUD(로컬 플레이어 전용).
 *
 * 왜 필요한가: 발로란트 힙파이어는 반동이 와도 크로스헤어(화면 중앙)가 움직이지 않고 탄만 크로스헤어 위로 올라간다.
 *   화면 중앙 기준점이 없으면 "탄이 조준점에서 벗어난다"는 것을 인지할 수 없어 반동이 없는 것처럼 느껴진다.
 *   그래서 기본 크로스헤어 + 발로란트의 "Firing Error / Movement Error" 표시(탄퍼짐만큼 선이 벌어짐)를 그린다.
 * 구현: UMG 에셋 없이 AHUD 캔버스로 그려 C++만으로 동작한다(에셋 의존 0). 서버에는 HUD가 없으므로 비용이 없다.
 * 네트워크: 로컬 스프레이 상태(예측값)를 읽기만 한다. 서버 판정과 무관.
 * 조준선 모양과 설정 창(ValorHUDSettingsMenu.cpp)은 플레이어 설정(UValorUserSettings)을 읽고 쓴다.
 * 트레이드오프: 캔버스 드로잉은 UMG보다 꾸미기 어렵다. 그래서 화면을 하나씩 위젯으로 옮긴다(Docs/UI.md).
 *   옮긴 것: 시작 화면, 체력·탄약·스킬·점수·킬피드. 위젯 블루프린트가 없으면 캔버스로 그린다.
 */
UCLASS()
class VALOR_API AValorHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
	virtual void ShowHUD() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// 구매 메뉴 칸 클릭(캔버스 클릭 영역). 이번 라운드에 산 칸이면 되팔고, 아니면 산다.
	virtual void NotifyHitBoxClick(FName BoxName) override;

	// 지금 화면에 그려진 스킬 지도(열려 있지 않으면 nullptr). 커서 위치를 월드 자리로 바꿀 때 쓴다.
	const FValorAbilityMapView* GetAbilityMapView() const { return bAbilityMapVisible ? &AbilityMapView : nullptr; }

	// 이번 프레임에 그린 미니맵(그리지 않았으면 nullptr). 도구·테스트 확인용. 왼쪽 패널은 그 아래(GetMinimapBottom)부터 놓는다.
	const FValorMinimapView* GetMinimapView() const { return bMinimapVisible ? &MinimapView : nullptr; }
	float GetMinimapBottom() const { return MinimapBottom; }
	// 이 적이 지금 미니맵에 보이나(시야에 있거나 잠깐 남은 마지막 자리).
	bool IsEnemyOnMinimap(const AActor* Enemy) const { return MinimapEnemyMarks.Contains(Enemy); }
	// 이번 프레임에 큰 지도(지도 키를 누르고 있는 동안 화면 가운데에 맵 전체)를 그렸나. 그때 GetMinimapView는 큰 지도다.
	bool IsBigMapOpen() const { return bBigMapOpen; }

	// 화면에 올린 위젯(없으면 nullptr). 도구·테스트 확인용.
	UValorHUDWidget* GetHUDWidget() const { return HUDWidget; }
	UValorMainMenuWidget* GetMainMenuWidget() const { return MainMenuWidget; }
	UValorShopWidget* GetShopWidget() const { return ShopWidget; }
	UValorScoreboardWidget* GetScoreboardWidget() const { return ScoreboardWidget; }
	UValorAgentSelectWidget* GetAgentSelectWidget() const { return AgentSelectWidget; }
	UValorSettingsWidget* GetSettingsWidget() const { return SettingsWidget; }

	// 도구·테스트: 이 클릭 이름(BuyShield_0, SelectAgent_2, Set_Tab_1, LockIn 등)을 누를 수 있는 화면 자리(뷰포트 픽셀, 가운데).
	// 위젯 창이면 그 버튼, 캔버스 창이면 클릭 영역에서 찾는다. 지금 누를 수 없으면 false.
	// 위젯 버튼이면 OutAbsolute에 Slate 절대 좌표도 준다(그 자리를 Slate로 눌러야 버튼이 받는다). 캔버스면 그대로 둔다.
	bool FindClickableAction(const FString& Action, FVector2D& OutViewportPixel, FVector2D* OutAbsolute = nullptr) const;

protected:
	// 화면에 쓸 위젯 블루프린트. 소프트 참조라 없어도 캔버스 화면으로 동작한다. 다른 위젯으로 바꾸려면 AValorHUD를 부모로 BP를 만들어 여기를 고친다.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Widget")
	TSoftClassPtr<UValorHUDWidget> HUDWidgetClass = TSoftClassPtr<UValorHUDWidget>(FSoftObjectPath(TEXT("/Game/Valor/UI/WBP_ValorHUD.WBP_ValorHUD_C")));

	UPROPERTY(EditDefaultsOnly, Category="Valor|Widget")
	TSoftClassPtr<UValorMainMenuWidget> MainMenuWidgetClass = TSoftClassPtr<UValorMainMenuWidget>(FSoftObjectPath(TEXT("/Game/Valor/UI/WBP_ValorMainMenu.WBP_ValorMainMenu_C")));

	// 상점·점수판·요원 선택·설정 창. 없으면 그 창만 캔버스로 그린다.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Widget")
	TSoftClassPtr<UValorShopWidget> ShopWidgetClass = TSoftClassPtr<UValorShopWidget>(FSoftObjectPath(TEXT("/Game/Valor/UI/WBP_ValorShop.WBP_ValorShop_C")));

	UPROPERTY(EditDefaultsOnly, Category="Valor|Widget")
	TSoftClassPtr<UValorScoreboardWidget> ScoreboardWidgetClass = TSoftClassPtr<UValorScoreboardWidget>(FSoftObjectPath(TEXT("/Game/Valor/UI/WBP_ValorScoreboard.WBP_ValorScoreboard_C")));

	UPROPERTY(EditDefaultsOnly, Category="Valor|Widget")
	TSoftClassPtr<UValorAgentSelectWidget> AgentSelectWidgetClass = TSoftClassPtr<UValorAgentSelectWidget>(FSoftObjectPath(TEXT("/Game/Valor/UI/WBP_ValorAgentSelect.WBP_ValorAgentSelect_C")));

	UPROPERTY(EditDefaultsOnly, Category="Valor|Widget")
	TSoftClassPtr<UValorSettingsWidget> SettingsWidgetClass = TSoftClassPtr<UValorSettingsWidget>(FSoftObjectPath(TEXT("/Game/Valor/UI/WBP_ValorSettings.WBP_ValorSettings_C")));

	// 조준선 모양(색·외곽선·가운데 점·안쪽/바깥 선)은 플레이어 설정(UValorUserSettings::Crosshair)에서 읽는다.
	// 길이/두께/간격은 1080p 기준 픽셀이며 해상도에 비례해 확대된다.

	// 탄퍼짐(도)을 화면 픽셀로 바꾼 값에 곱하는 배율. 1이면 선이 실제 탄퍼짐 원뿔 가장자리에 맞는다.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Crosshair")
	float ErrorDisplayMultiplier = 1.0f;

	// ADS 중에는 발로란트처럼 무기 조준점(작은 점)만 표시한다. 1080p 기준 픽셀 크기.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Crosshair")
	float ADSDotSize = 4.0f;

	// === 조준경 오버레이(저격총 조준 중). 무기 데이터에 조준경 머티리얼이 있으면 그것을, 없으면 아래 값으로 직접 그린다 ===

	// 조준경 원 반지름(화면 높이 대비). 원 밖은 검게 칠한다.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Scope", meta=(ClampMin="0.1", ClampMax="0.5"))
	float ScopeRadiusRatio = 0.47f;

	// 원 가장자리 부드러움용 분할 수(많을수록 매끈하지만 삼각형이 늘어난다).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Scope", meta=(ClampMin="16", ClampMax="256"))
	int32 ScopeCircleSegments = 96;

	// 조준선 두께와 중앙 빈틈(1080p 기준 픽셀). 발로란트 저격 조준경처럼 가는 선 + 가운데는 비워 둔다.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Scope")
	float ScopeReticleThickness = 2.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Scope")
	float ScopeReticleCenterGap = 24.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Scope")
	FLinearColor ScopeReticleColor = FLinearColor(0.0f, 0.0f, 0.0f, 0.9f);

	// 정중앙 점(탄이 가는 곳). 1080p 기준 픽셀 크기, 색은 크로스헤어 색을 쓴다.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Scope")
	float ScopeCenterDotSize = 3.0f;

	// === 전투 피드백(명중 확인 / 피격 방향 / 킬피드 / 체력·탄약 / 사망 화면) ===
	// 발로란트 기본 HUD에는 히트마커가 없다(소리와 피격 리액션으로 안다). 개발 중 판정 확인용으로 기본 켜 두고
	// 콘솔 Valor.HUD.HitMarker 0으로 끌 수 있다.

	// 명중 표시 유지 시간(초). 처치는 더 오래 보여 준다.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Feedback", meta=(ClampMin="0.05"))
	float HitMarkerDuration = 0.3f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Feedback", meta=(ClampMin="0.05"))
	float KillHitMarkerDuration = 0.5f;

	// 히트마커 대각선 길이와 중앙 빈틈(1080p 기준 픽셀).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Feedback")
	float HitMarkerLength = 12.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Feedback")
	float HitMarkerGap = 10.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Feedback")
	FLinearColor BodyHitColor = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);

	UPROPERTY(EditDefaultsOnly, Category="Valor|Feedback")
	FLinearColor HeadHitColor = FLinearColor(1.0f, 0.85f, 0.2f, 1.0f);

	UPROPERTY(EditDefaultsOnly, Category="Valor|Feedback")
	FLinearColor KillHitColor = FLinearColor(1.0f, 0.25f, 0.25f, 1.0f);

	// 피격 방향 표시: 화면 중앙을 둘러싼 고리에서 피해가 온 방향의 붉은 호.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Feedback", meta=(ClampMin="0.1"))
	float DamageIndicatorDuration = 1.2f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Feedback")
	float DamageIndicatorRadius = 150.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Feedback")
	float DamageIndicatorThickness = 10.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Feedback", meta=(ClampMin="5.0", ClampMax="180.0"))
	float DamageIndicatorArcDegrees = 40.0f;

	UPROPERTY(EditDefaultsOnly, Category="Valor|Feedback")
	FLinearColor DamageIndicatorColor = FLinearColor(0.9f, 0.1f, 0.1f, 0.85f);

	// === 글자·패널 크기 ===
	// 글자가 있는 HUD(체력·탄약, 무기 칸, 킬피드, 점수판, 크레딧, 라운드 배너, 구매 메뉴, 사망 화면) 전체의 배율. 1080p 기준 크기에 곱한다.
	// 콘솔 Valor.HUD.TextScale <값>으로 실행 중에 바꿀 수 있다(0이면 이 기본값). 크로스헤어·히트마커·조준경은 이 값을 쓰지 않는다.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Text", meta=(ClampMin="0.5", ClampMax="3.0"))
	float TextScale = 1.4f;

	// 창이 작아도(PIE) 글자가 이 배율(1080p 대비) 아래로 줄지 않는다. 예: 720p 창이면 창 비율 0.67 대신 0.9를 쓴다.
	UPROPERTY(EditDefaultsOnly, Category="Valor|Text", meta=(ClampMin="0.3", ClampMax="2.0"))
	float MinTextUIScale = 0.9f;

	// 서버에서 이만큼(초) 아무것도 오지 않으면 연결 경고를 띄운다(정상 간격은 수십 ms).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Network", meta=(ClampMin="0.5", ClampMax="10.0"))
	float ConnectionWarningSeconds = 2.0f;

	// 킬피드 한 줄이 화면에 남아 있는 시간(초).
	UPROPERTY(EditDefaultsOnly, Category="Valor|Feedback", meta=(ClampMin="0.5"))
	float KillFeedDuration = 6.0f;

private:
	// 위젯을 올리고 이번 프레임 값을 넘긴다(ValorHUDWidgetHost.cpp). true면 같은 내용을 캔버스로 그리지 않는다.
	bool UpdateHUDWidget();
	bool UpdateStartScreen();

	// 상점·점수판·요원 선택·설정 창 위젯(ValorHUDWidgetHost.cpp). 열려 있지 않으면 숨긴다. true면 그 창을 캔버스로 그리지 않는다.
	bool UpdateShopWidget(bool bAllowed);
	bool UpdateScoreboardWidget(bool bShown);
	bool UpdateAgentSelectWidget(bool bAllowed);
	bool UpdateSettingsWidget();
	void HideMenuWidgets();

	UPROPERTY(Transient)
	TObjectPtr<UValorHUDWidget> HUDWidget;

	UPROPERTY(Transient)
	TObjectPtr<UValorMainMenuWidget> MainMenuWidget;

	UPROPERTY(Transient)
	TObjectPtr<UValorShopWidget> ShopWidget;

	UPROPERTY(Transient)
	TObjectPtr<UValorScoreboardWidget> ScoreboardWidget;

	UPROPERTY(Transient)
	TObjectPtr<UValorAgentSelectWidget> AgentSelectWidget;

	UPROPERTY(Transient)
	TObjectPtr<UValorSettingsWidget> SettingsWidget;

	bool bHUDWidgetTried = false;
	bool bMainMenuWidgetTried = false;
	bool bShopWidgetTried = false;
	bool bScoreboardWidgetTried = false;
	bool bAgentSelectWidgetTried = false;
	bool bSettingsWidgetTried = false;

	// 조준경 화면: 머티리얼이 있으면 화면 전체에 그리고, 없으면 원형 마스크 + 조준선을 직접 그린다.
	void DrawScopeOverlay(const class AValorWeaponBase& Weapon, float CenterX, float CenterY, float UIScale);
	// 조준선(설정값) 한 벌: 안쪽·바깥 선 + 가운데 점. Scale = 1080p 대비 배율, 오차는 이미 화면 픽셀.
	// 게임 화면과 설정 창 미리보기가 같은 함수를 쓴다(보이는 모양이 같도록).
	void DrawCrosshair(const FValorCrosshairSettings& Crosshair, float CenterX, float CenterY, float Scale, float FiringErrorPixels, float MovementErrorPixels);
	void DrawCrosshairLines(const FValorCrosshairSettings& Crosshair, const FValorCrosshairLineSettings& Lines, float CenterX, float CenterY, float Scale, float ExtraOffset);
	// 조준 중 조준경 점(조준 방식 SCOPE DOT)과 저격 조준경 가운데 점(9-3). 설정 창 미리보기도 쓴다.
	void DrawAdsDot(const FValorCrosshairSettings& Crosshair, float CenterX, float CenterY, float Scale);
	void DrawSniperDot(const FValorSniperCrosshairSettings& Sniper, float CenterX, float CenterY, float Scale);
	void DrawCrosshairRects(const TArray<FValorCrosshairRect>& Rects);
	void DrawRect2D(const FLinearColor& Color, float X, float Y, float Width, float Height, float Opacity);
	void DrawRecoilDebug(float CenterX, float CenterY, float FocalLengthPixels, const FValorSprayEvaluation& Spray, const FValorShooterStance& Stance, const FRotator& AppliedViewOffset);

	// 전투 피드백. 데이터는 로컬 컨트롤러(명중/피격/사망), GameState(킬피드), PlayerState(전적), 캐릭터(체력/실드)에서 읽기만 한다.
	void DrawHitMarker(float CenterX, float CenterY, float UIScale);

	// 점수판(Tab을 누르고 있는 동안, 경기 종료 단계에는 항상). 경기 모드는 내 팀 위·상대 팀 아래, 데스매치는 한 목록.
	// 열: 이름(요원) / 궁극기 / 크레딧(아군만) / ACS / K / D / A. 전투 점수 순으로 정렬한다.
	void DrawScoreboard(float CenterX, float CenterY, float UIScale);
	bool ShouldShowScoreboard() const;

	// 개발 표시: 피격 감속 중이면 크로스헤어 아래에 지금 속도 비율, ValorTagMe를 켰으면 위치 보정 횟수(클라 예측 확인용)도.
	void DrawTagDebug(const AValorCharacter& Character, float CenterX, float CenterY, float UIScale);
	void DrawDamageIndicators(float CenterX, float CenterY, float UIScale);
	void DrawVitals(const class AValorCharacter& Character, const class UValorCombatComponent* CombatComponent, float CenterX, float UIScale);

	// 무기 슬롯 목록(오른쪽 아래, 1 주무기 / 2 보조무기 / 3 칼). 든 슬롯은 밝게, 장착 중이면 진행 막대를 그린다.
	void DrawWeaponSlots(const class UValorCombatComponent& CombatComponent, float UIScale);
	void DrawKillFeed(float UIScale);
	void DrawScore(float CenterX, float UIScale);
	void DrawDeathOverlay(float CenterX, float CenterY, float UIScale);

	// 경기 모드(라운드제) 화면: 위 가운데 점수·남은 시간·단계, 왼쪽 아래 크레딧, 라운드 결과 배너, 구매 메뉴.
	void DrawMatchStatus(float CenterX, float UIScale);
	void DrawCredits(float UIScale);
	void DrawRoundBanner(float CenterX, float CenterY, float UIScale);
	void DrawBuyMenu(float CenterX, float UIScale);

	// 스파이크: 지점 표시(A·B와 거리), 스파이크 위치(설치되면 모두, 떨어지면 공격 팀), 설치·해체 안내와 진행 막대.
	void DrawSpikeStatus(float CenterX, float CenterY, float UIScale);

	// 스킬 화면(ValorHUDAbilities.cpp): 네 칸(이름·충전·재충전·궁극기 포인트), 들고 있는 스킬의 조작 안내, 지도에서 자리 고르기.
	void DrawAbilityBar(float CenterX, float UIScale);
	void DrawHeldAbility(float CenterX, float CenterY, float UIScale);
	void DrawAbilityMap(const AValorCharacter& Character, const UValorAbilityCastComponent& CastComponent, const UValorAgentAbility& Ability,
		const UValorAgentDefinition& Agent, float CenterX, float CenterY, float UIScale);
	const AValorFlameReturn* FindOwnReturn(const AValorCharacter& Character) const;

	UPROPERTY(Transient)
	TObjectPtr<UValorAbilityMapComponent> AbilityMap;

	FValorAbilityMapView AbilityMapView;
	bool bAbilityMapVisible = false;
	// 지도를 펼 때마다 한 번만 찍는다.
	bool bAbilityMapCaptured = false;

	// 미니맵(ValorHUDMinimap.cpp): 왼쪽 위에 맵 그림 + 나·아군·보이는 적·스파이크·연막·핑. 맵 그림이 없는 레벨은 그리지 않는다.
	void DrawMinimap(float UIScale);
	// 이 레벨의 미니맵 정보(맵이 바뀌면 다시 찾고 그림을 불러 MinimapTexture에 둔다). 없으면 nullptr. 스킬 지도도 쓴다.
	const FValorMinimapMapInfo* RefreshMinimapMap();
	// 다각형 하나(꼭짓점 색·UV)를 그린다. bClip이면 미니맵 사각형으로 자른다. Texture가 없으면 흰 텍스처(색만).
	void DrawMinimapPolygon(TArray<ValorMinimap::FVertex> Polygon, UTexture* Texture, bool bClip);
	// 사람 아이콘: 테두리 색 + 얼굴 그림(없으면 이름 첫 글자), Facing이 있으면 보는 방향 화살표.
	void DrawMinimapIcon(const FVector2D& Center, double Radius, const FLinearColor& RingColor, const UValorAgentDefinition* Agent, const FVector2D* Facing,
		float Alpha, const TCHAR* OverrideLetter);
	// 가운데 정렬 글자(외곽선). bClipToMap이면 사각형을 넘는 글자는 그리지 않는다.
	void DrawMinimapText(const FString& Text, const FVector2D& Center, const FLinearColor& Color, float Scale, bool bClipToMap);
	// 나와 아군 시야에 있는 적을 0.1초마다 다시 본다.
	void UpdateMinimapVision(const UWorld& World, EValorTeam LocalTeam, const AValorCharacter* LocalCharacter);
	// 지도 키(기본 Caps Lock)를 누르고 있나. 채팅·메뉴·요원 선택 중에는 열지 않는다.
	bool ShouldShowBigMap() const;

	struct FMinimapEnemyMark
	{
		FVector2D Location = FVector2D::ZeroVector;
		double Yaw = 0.0;
		double LastSeenTime = 0.0;
	};

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> MinimapTexture;

	// 불러온 요원 아이콘(가비지 컬렉션에서 지킨다).
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTexture2D>> MinimapIconCache;

	const FValorMinimapMapInfo* MinimapInfo = nullptr;
	FString MinimapLevelName;
	FValorMinimapView MinimapView;
	bool bMinimapVisible = false;
	bool bBigMapOpen = false;
	float MinimapBottom = 0.0f;
	// 키는 적 캐릭터(헤더에서는 AValorCharacter가 앞선언뿐이라 AActor로 둔다).
	TMap<TWeakObjectPtr<const AActor>, FMinimapEnemyMark> MinimapEnemyMarks;
	double NextMinimapVisionTime = 0.0;

	// 정찰로 드러난 적 위치(벽 너머로 보이는 표시)와 섬광 눈부심(화면 전체 흰색).
	void DrawRevealedEnemies(float UIScale);
	void DrawFlashOverlay();
	// 채팅 창(왼쪽 아래: 받은 줄, Enter로 연 입력 칸)과 팀 핑 표시(화면 밖이면 가장자리). ValorHUDChat.cpp.
	void DrawChat(float UIScale);
	void DrawPings(float UIScale);

	// 사격장(8-6): 왼쪽 가운데 내 명중 기록(맞힌 수·머리 비율·마지막 피해). ValorHUDRange.cpp.
	void DrawRangeStats(float UIScale);

	// 서버 응답이 끊기면(서버가 죽음, 네트워크 문제) 화면 가운데 경고와 끊김까지 남은 시간.
	void DrawConnectionWarning(float CenterX, float CenterY, float UIScale);

	// 항복 투표(7-3, ValorHUDSurrender.cpp): 왼쪽 가운데에 우리 팀 투표(시작한 사람·찬성 수·남은 시간·F5/F6), 끝난 결과, 시작할 수 없는 이유.
	void DrawSurrenderVote(float UIScale);

	// 잠수 경고(8-2, ValorHUDAfk.cpp): 곧 내보낸다는 경고와 남은 초(화면 위쪽 가운데).
	void DrawAfkWarning(float CenterX, float CenterY, float UIScale);

	// 맵 고르기(9-5, ValorHUDMapVote.cpp): 경기 끝 다음 맵 투표 칸(화면 아래 가운데).
	void DrawMapVote(float CenterX, float UIScale);

	// 요원 선택 창: 요원 카드(이름·스킬 네 칸), 팀원 선택 상황, LOCK IN 버튼.
	void DrawAgentSelect(float CenterX, float UIScale);

	// 설정 창(ValorHUDSettingsMenu.cpp): 조작 탭(감도·조준 방식) / 조준선 탭(미리보기·색·선) / 키 탭(키 바꾸기). 바꾸면 바로 저장·적용된다.
	// 클릭 영역 이름은 "Set_<항목>_<동작>"(예: Set_Sens_Plus, Set_InnerLength_Minus, Set_ADS_Off, Set_Color_3, Set_Tab_1, Set_Key_Jump).
	void DrawSettingsMenu(float UIScale);
	bool IsSettingsMenuOpen() const;

	// 메인 메뉴(ValorHUDMainMenu.cpp): 제목, 이름, 서버 참가(주소), 로컬 데디 서버(개발용), 접속 중·실패 표시. 설정 창은 위 창을 그대로 쓴다.
	// 클릭 영역 이름은 "Menu_<동작>"(예: Menu_Field_Name, Menu_Join, Menu_Mode_1, Menu_StartServer, Menu_StopServer, Menu_Cancel, Menu_Ok).
	void DrawMainMenu(float UIScale);
	void HandleMainMenuHitBox(const FString& BoxName);
	bool HandleSettingsHitBox(const FString& BoxName);
	void UpdateActiveSettingsSlider(float MouseX);

	// 끌고 있는 막대(왼쪽 버튼을 누르고 있는 동안). 막대 위치는 매 프레임 그릴 때 기록한다.
	FName ActiveSettingsSlider;
	TMap<FName, FVector2D> SettingsSliderSpans;
	bool UsesRounds() const;

	// 그림자 있는 텍스트. AlignX: 0 = 왼쪽 정렬, 0.5 = 가운데, 1 = 오른쪽. 그린 높이를 돌려준다(줄 쌓기용).
	float DrawShadowedText(const FString& Text, const FLinearColor& Color, float X, float Y, class UFont* Font, float Scale, float AlignX);

	// 화면 중앙에서 각도(도)만큼 떨어진 지점까지의 픽셀 거리. 원근 투영이므로 tan(각도) × 초점거리(픽셀)이다.
	static float AngleToPixels(float AngleDegrees, float FocalLengthPixels);
};
