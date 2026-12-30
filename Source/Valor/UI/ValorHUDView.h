#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/ValorAgentTypes.h"
#include "ValorMatchTypes.h"

class AValorCharacter;
class AValorGameState;
class AValorPlayerController;
struct FValorAbilityRecharge;
struct FValorKillFeedEntry;

/**
 * 인게임 HUD 한 프레임의 값. 게임 상태를 읽어 화면에 보일 값으로 바꾼 결과만 담는다(위젯 없이 단위 테스트할 수 있다).
 *
 * 왜 따로 두는가: 위젯(ValorHUDWidget)이 캐릭터·PlayerState·GameState를 직접 읽으면 모양을 바꿀 때마다 게임 코드를 건드리게 된다.
 *   위젯은 이 값만 받아 지난 값과 다를 때만 화면을 바꾼다.
 * 네트워크: 이 화면에 있는 값(복제된 값, 탄약은 소유 클라 예측값)을 읽기만 한다.
 */
struct VALOR_API FValorHUDAbilityView
{
	FString Key;
	FText Name;
	// "x2", "3/7", "12s", "1/2 KILLS".
	FString Amount;
	bool bReady = false;
	bool bHeld = false;
	// 재충전 진행도 0~1. 재충전 중이 아니면 0.
	float Recharge = 0.0f;

	bool operator==(const FValorHUDAbilityView& Other) const;
};

struct VALOR_API FValorHUDWeaponSlotView
{
	FString Key;
	FString Name;
	bool bActive = false;
	// 장착 진행도 0~1. 장착이 끝났거나 든 칸이 아니면 1.
	float EquipProgress = 1.0f;

	bool operator==(const FValorHUDWeaponSlotView& Other) const;
};

struct VALOR_API FValorHUDView
{
	// === 보일 묶음 ===
	bool bMatchVisible = false;
	bool bCombatVisible = false;
	bool bKillFeedVisible = false;

	// === 위 가운데: 점수·시간 ===
	// 라운드제가 아니면(데스매치) 점수·시간 없이 내 전적만 보인다.
	bool bUsesRounds = false;
	int32 AllyScore = 0;
	int32 EnemyScore = 0;
	FString Timer;
	bool bTimeLow = false;
	FString Phase;
	FString Lobby;
	FString Record;

	// === 체력·크레딧 ===
	int32 Health = 0;
	int32 MaxHealth = 100;
	int32 Shield = 0;
	int32 MaxShield = 0;
	int32 Credits = 0;

	// === 무기 ===
	// 칼을 들었으면 false(탄약을 숨긴다).
	bool bHasGun = false;
	int32 Magazine = 0;
	int32 MagazineSize = 0;
	int32 Reserve = 0;
	FString WeaponName;
	// "RELOADING", "EQUIPPING" 또는 빈 문자열.
	FString WeaponStatus;
	// 1 주무기, 2 보조무기, 3 칼.
	TStaticArray<FValorHUDWeaponSlotView, 3> Weapons;

	// === 스킬 ===
	// 요원이 없으면(데스매치) nullptr.
	const UValorAgentDefinition* Agent = nullptr;
	TStaticArray<FValorHUDAbilityView, ValorAbilityRules::SlotCount> Abilities;
};

/** 열려 있는 창. 위젯은 캔버스보다 위에 그려지므로 캔버스 창(상점·점수판·설정 등)과 겹치는 묶음은 숨겨야 한다. */
struct VALOR_API FValorHUDWindowState
{
	bool bAlive = true;
	bool bSettings = false;
	bool bAgentSelect = false;
	bool bBuyMenu = false;
	bool bScoreboard = false;
	bool bAbilityMap = false;
};

namespace ValorHUDViews
{
	VALOR_API void ApplyVisibility(const FValorHUDWindowState& Windows, FValorHUDView& InOutView);

	// 지금 상태로 화면 값을 채운다. bScoreboard·bAbilityMap은 HUD만 아는 값이라 받아 온다.
	VALOR_API FValorHUDView Build(const AValorPlayerController& Controller, bool bScoreboard, bool bAbilityMap);
}

/** 캔버스 HUD와 위젯이 같이 쓰는 글자. */
namespace ValorHUDText
{
	// 초 → "1:05"(올림).
	VALOR_API FString FormatTime(float Seconds);

	FString GetPhaseText(const AValorGameState& GameState, EValorTeam LocalTeam);
	bool IsTimeLow(const AValorGameState& GameState);
	// 대기실이 아니면 빈 문자열.
	FString GetLobbyText(const AValorGameState& GameState);

	FString GetAbilityKeyLabel(EValorAbilitySlot Slot);
	// 충전·궁극기 포인트·재충전 표시. OutRecharge는 재충전 진행도(0~1, 재충전이 아니면 0).
	VALOR_API FString GetAbilityAmount(const FValorAbilitySlotConfig& Config, int32 Charges, int32 UltimatePoints, const FValorAbilityRecharge* Recharge, double Now, float& OutRecharge);

	// "VANDAL + HEADSHOT + WALLBANG".
	VALOR_API FString GetKillTag(const FValorKillFeedEntry& Entry, const FString& WeaponName);
}
