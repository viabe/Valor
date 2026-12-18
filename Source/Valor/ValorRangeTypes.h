#pragma once

#include "CoreMinimal.h"
#include "Weapons/Data/ValorWeaponDataAsset.h"

/**
 * 사격장(8-6) 규칙. 서버 GameMode(ValorMatchGameModeRange.cpp)와 HUD·테스트가 같이 쓴다.
 * 사격장 = 경기 모드(`?game=Match?Range=1`)의 끝나지 않는 구매 단계: 상점이 열려 있고, 움직이고 쏠 수 있고, 스파이크·라운드 끝이 없다.
 */
namespace ValorRangeRules
{
	// 크레딧은 늘 이만큼(사도 다시 채운다).
	inline constexpr int32 Credits = 9000;
	// 죽으면 이 시간(초) 뒤 스폰에서 다시 시작(사람·봇 모두).
	inline constexpr float RespawnSeconds = 2.0f;
	// 크레딧·스킬·궁극기를 채우는 간격(초).
	inline constexpr float RefillIntervalSeconds = 0.5f;
	// URL ?Bots=N 기본값과 최대.
	inline constexpr int32 DefaultBots = 3;
	inline constexpr int32 MaxBots = 10;

	// ?Bots= 값(없거나 숫자가 아니면 기본, 0~최대로 자름).
	VALOR_API int32 ParseBotCount(const FString& Value);
}

// 내 사격 기록(사격장 HUD, 클라 로컬). 서버가 보내는 명중 확인(ClientNotifyHitConfirmed)으로 센다.
struct VALOR_API FValorRangeStats
{
	int32 Hits = 0;
	int32 HeadHits = 0;
	int32 BodyHits = 0;
	int32 LegHits = 0;
	int32 Kills = 0;
	float TotalDamage = 0.0f;
	float LastDamage = 0.0f;
	EValorHitZone LastZone = EValorHitZone::None;

	void AddHit(float Damage, EValorHitZone Zone, bool bKilled);
	void Reset() { *this = FValorRangeStats(); }

	// 머리 맞힌 비율(0~100, 정수 반올림). 맞힌 게 없으면 0.
	int32 GetHeadshotPercent() const;

	// HUD 줄: "HITS 12  HEAD 33%  BODY 7  LEGS 1", "LAST 160 (HEAD)  TOTAL 1240  KILLS 3".
	FString FormatSummary() const;
	FString FormatLast() const;
};
