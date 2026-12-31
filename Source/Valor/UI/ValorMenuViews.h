#pragma once

#include "CoreMinimal.h"
#include "ValorMatchTypes.h"
#include "Weapons/Data/ValorWeaponDataAsset.h"

class AValorPlayerController;
class UValorAgentDefinition;

/**
 * 상점·점수판·요원 선택 창 한 프레임의 값(위젯 없이 단위 테스트할 수 있다). ValorHUDView와 같은 방식이다.
 *
 * 버튼은 Action 이름을 가진다. 위젯은 누르면 그 이름을 AValorHUD::NotifyHitBoxClick에 넘긴다(캔버스 창의 클릭 영역과 같은 이름이라
 * 사고팔기·고르기 처리는 한 곳에만 있다).
 * 네트워크: 복제된 값을 읽기만 한다. 사고팔기는 컨트롤러의 서버 RPC가 한다.
 */

// === 상점 ===
struct VALOR_API FValorShopItemView
{
	FString Name;
	// "800", "OWNED", "SELL 800".
	FString Cost;
	// BuyWeapon_3 / BuyShield_0 / BuyAbility_1.
	FString Action;
	bool bOwned = false;
	bool bAffordable = false;
	// 이번 라운드에 산 것(누르면 되판다).
	bool bSellable = false;

	bool operator==(const FValorShopItemView& Other) const;
};

struct VALOR_API FValorShopColumnView
{
	FString Title;
	TArray<FValorShopItemView> Items;

	bool operator==(const FValorShopColumnView& Other) const { return Title == Other.Title && Items == Other.Items; }
};

struct VALOR_API FValorShopView
{
	int32 Credits = 0;
	FString Timer;
	// 상점 키 이름(닫기 안내).
	FString CloseKey;
	// 총 분류(발로란트 순서) → 실드 → 요원 스킬(살 수 있는 것이 있을 때).
	TArray<FValorShopColumnView> Columns;
};

// === 점수판 ===
struct VALOR_API FValorScoreboardRowView
{
	FString Name;
	FString Agent;
	// "MATCH MVP" / "TEAM MVP" / "DISCONNECTED" / "MUTED" 또는 빈 문자열.
	FString Tag;
	// "3/7", "READY" 또는 빈 문자열(궁극기가 없는 요원).
	FString Ultimate;
	bool bUltimateReady = false;
	// 상대 팀은 "-".
	FString Credits;
	int32 Score = 0;
	int32 Kills = 0;
	int32 Deaths = 0;
	int32 Assists = 0;
	bool bAlly = true;
	bool bLocal = false;
	// 라운드제에서 죽었거나 나간 사람(흐리게).
	bool bDimmed = false;
	bool bDisconnected = false;

	bool operator==(const FValorScoreboardRowView& Other) const;
};

struct VALOR_API FValorRoundCellView
{
	// E 전멸, D 해체, S 폭발, T 시간.
	FString Reason;
	bool bAllyWon = false;
	// 공수가 바뀐 첫 라운드(앞에 틈을 둔다).
	bool bSideSwitch = false;

	bool operator==(const FValorRoundCellView& Other) const { return Reason == Other.Reason && bAllyWon == Other.bAllyWon && bSideSwitch == Other.bSideSwitch; }
};

struct VALOR_API FValorScoreboardView
{
	bool bUsesRounds = false;
	int32 Round = 0;
	int32 AllyScore = 0;
	int32 EnemyScore = 0;
	// "ACS"(라운드제) / "SCORE"(데스매치).
	FString ScoreLabel;
	TArray<FValorRoundCellView> History;
	// 전투 점수 순. 나간 사람은 팀 줄 아래에 붙는다. 데스매치는 모두 Allies.
	TArray<FValorScoreboardRowView> Allies;
	TArray<FValorScoreboardRowView> Enemies;
};

// === 요원 선택 ===
struct VALOR_API FValorAgentCardView
{
	const UValorAgentDefinition* Agent = nullptr;
	FString Name;
	FString Role;
	FLinearColor Color = FLinearColor::White;
	// 스킬 네 칸: "C  이름".
	TArray<FString> Abilities;
	// "SELECTED" / "LOCKED" / "TAKEN: 이름" 또는 빈 문자열.
	FString Status;
	bool bMine = false;
	bool bTaken = false;
	// 누를 수 있으면 SelectAgent_<순번>, 아니면 빈 문자열.
	FString Action;

	bool operator==(const FValorAgentCardView& Other) const;
};

struct VALOR_API FValorAgentTeamRowView
{
	FString Name;
	FString Agent;
	bool bLocked = false;
	bool bLocal = false;

	bool operator==(const FValorAgentTeamRowView& Other) const { return Name == Other.Name && Agent == Other.Agent && bLocked == Other.bLocked && bLocal == Other.bLocal; }
};

struct VALOR_API FValorAgentSelectView
{
	FString Timer;
	TArray<FValorAgentCardView> Cards;
	bool bCanLock = false;
	bool bLocked = false;
	TArray<FValorAgentTeamRowView> Team;
};

namespace ValorMenuViews
{
	// 창이 열려 있지 않거나 필요한 상태가 없으면 false.
	VALOR_API bool BuildShop(const AValorPlayerController& Controller, FValorShopView& OutView);
	VALOR_API bool BuildScoreboard(const AValorPlayerController& Controller, FValorScoreboardView& OutView);
	VALOR_API bool BuildAgentSelect(const AValorPlayerController& Controller, FValorAgentSelectView& OutView);

	// 상점 분류 이름("RIFLES").
	VALOR_API const TCHAR* GetCategoryLabel(EValorWeaponCategory Category);
}
