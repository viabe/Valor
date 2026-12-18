#pragma once

#include "CoreMinimal.h"
#include "ValorMatchTypes.h"

// 같은 망(LAN) 서버 목록(8-3)의 한 줄. 서버가 알린 값 그대로.
struct FValorLanServer
{
	FString Name;
	// 참가 주소(IP:포트). 메뉴의 JOIN이 이 주소로 붙는다.
	FString Address;
	// 상태 한 줄(LOBBY, ROUND 3  2:1 등).
	FString Status;
	int32 Players = 0;
	int32 MaxPlayers = 0;
	int32 PingMs = 0;
};

// 같은 망 서버 목록 규칙(8-3). 서버 이름·상태 문구를 서버와 테스트가 같이 쓴다.
namespace ValorLanRules
{
	// 서버가 세션 설정에 넣는 키.
	inline const FName NameKey(TEXT("VALORNAME"));
	inline const FName StatusKey(TEXT("VALORSTATUS"));
	inline const FName PlayersKey(TEXT("VALORPLAYERS"));

	constexpr int32 MaxNameLength = 24;
	constexpr int32 DefaultMaxPlayers = 10;

	// 서버 이름: 대문자, 영문·숫자·공백·_-만, 최대 24자. 비면 VALOR SERVER.
	VALOR_API FString SanitizeServerName(const FString& Raw);

	// 상태 문구. 데스매치(라운드 없음)는 DEATHMATCH, 경기 전 대기실은 LOBBY, 경기 끝은 MATCH END, 그 밖에는 ROUND n  a:b.
	VALOR_API FString BuildStatus(bool bUsesRounds, EValorRoundPhase Phase, int32 RoundNumber, int32 ScoreA, int32 ScoreB);

	// 메뉴 한 줄 문구: "NAME   2/10   LOBBY   12 MS".
	VALOR_API FString FormatRow(const FValorLanServer& Server);
}
