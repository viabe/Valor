#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "InputCoreTypes.h"
#include "ValorMatchTypes.h"
#include "ValorChatTypes.generated.h"

// 채팅·핑(7-4). 규칙은 여기 순수 함수로 두고(테스트), 보내고 받기는 컨트롤러(서버 RPC → 받을 사람마다 Client RPC)가 한다.

UENUM()
enum class EValorChatChannel : uint8
{
	// 모두에게(Shift+Enter).
	All,
	// 우리 팀에게(Enter). 팀이 없으면(데스매치) 모두에게로 바뀐다.
	Team
};

// 핑 종류(7-6). 핑 키를 누르면 위치, 화면 가운데 가까이 보이는 적이 있으면 적 발견, 0.35초 안에 두 번 누르면 위험.
UENUM()
enum class EValorPingType : uint8
{
	Location,
	Enemy,
	Danger
};

// 채팅 한 줄(서버가 거른 뒤 받을 사람마다 보낸다).
USTRUCT()
struct FValorChatMessage
{
	GENERATED_BODY()

	UPROPERTY()
	FString SenderName;

	UPROPERTY()
	EValorTeam SenderTeam = EValorTeam::None;

	UPROPERTY()
	EValorChatChannel Channel = EValorChatChannel::All;

	UPROPERTY()
	FString Text;

	// 보낸 사람이 죽어 있었나(화면에 *DEAD* 표시).
	UPROPERTY()
	bool bSenderDead = false;
};

namespace ValorChatRules
{
	// 한 줄 최대 글자 수.
	inline constexpr int32 MaxMessageLength = 120;

	// 보내기 제한(서버): 이 시간(초) 안에 이만큼까지. 넘는 것은 버리고 보낸 사람에게만 안내한다.
	inline constexpr int32 MaxMessagesPerWindow = 5;
	inline constexpr double MessageWindowSeconds = 5.0;
	inline constexpr int32 MaxPingsPerWindow = 3;
	inline constexpr double PingWindowSeconds = 3.0;

	// 핑: 화면 가운데에서 이 거리(cm)까지 닿은 곳. 서버는 보낸 사람 시점에서 이 거리 + 여유 안인지 본다.
	inline constexpr float PingMaxDistance = 10000.0f;
	inline constexpr float PingServerSlack = 500.0f;
	// 핑 표시 시간(초). 한 사람의 핑은 하나만(새 핑이 앞 핑을 바꾼다).
	inline constexpr float PingLifetimeSeconds = 4.0f;

	// 핑 종류(7-6): 두 번 누름 간격(초), 적 발견으로 볼 조준 원뿔(도, 화면 가운데에서).
	inline constexpr double DangerDoubleTapSeconds = 0.35;
	inline constexpr float EnemyPingConeDegrees = 4.0f;

	// 핑 표시 글자(위치는 없음)와 팀 채팅에 남는 무전 한 줄(위치는 남기지 않는다).
	const TCHAR* GetPingLabel(EValorPingType Type);
	const TCHAR* GetPingRadioText(EValorPingType Type);

	// 서버가 정하는 최종 종류: 적 발견을 요청했어도 적이 맞지 않으면(안 보임·아군·죽음) 위치 핑.
	EValorPingType ResolvePingType(EValorPingType Requested, bool bValidEnemyTarget);

	// 적인가: 둘 다 팀이 있으면 다른 팀, 보낸 사람 팀이 없으면(데스매치) 나 아닌 모두.
	bool IsEnemyTeam(EValorTeam SenderTeam, EValorTeam TargetTeam);

	// 화면에 남는 시간(초, 채팅 창을 닫은 동안). 열면 지난 줄도 보인다. 기억하는 줄 수.
	inline constexpr float MessageVisibleSeconds = 10.0f;
	inline constexpr int32 MaxLogLines = 50;

	// 캔버스 기본 폰트로 그릴 수 있는 글자(영문 자판의 출력 가능한 ASCII와 공백).
	bool IsAllowedChatChar(TCHAR Character);

	// 서버가 받은 글을 거른다: 못 쓰는 글자(제어 문자 등)를 빼고, 앞뒤 공백을 자르고, 길이를 자른다. 빈 글이면 빈 문자열.
	FString SanitizeMessage(const FString& Text);

	// 팀이 없으면(데스매치·관전) 팀 채팅은 모두에게.
	EValorChatChannel ResolveChannel(EValorChatChannel Requested, EValorTeam SenderTeam);

	// 받을 수 있나: 모두 채팅은 모두, 팀 채팅은 같은 팀만. 핑도 팀 채팅과 같다(팀이 없으면 자기만).
	bool CanReceive(EValorChatChannel Channel, EValorTeam SenderTeam, EValorTeam ReceiverTeam);
	bool CanReceivePing(EValorTeam SenderTeam, EValorTeam ReceiverTeam, bool bSameSender);

	// 키 → 채팅 글자(영문 QWERTY, Shift 반영). 글자가 아닌 키는 0.
	TCHAR KeyToChatChar(const FKey& Key, bool bShift);

	// 화면 한 줄: "(TEAM) NetA: hello", 죽었으면 "*DEAD* (ALL) NetA: gg".
	FString FormatPrefix(const FValorChatMessage& Message);

	// 채팅 거르기(9-6): 금지어에 맞는 낱말(영문·숫자 덩어리, 대소문자 무시)을 같은 길이의 *로 바꾼다.
	// 목록 항목이 *로 끝나면 그 글자로 시작하는 낱말 모두("shit*" → shitty), 아니면 낱말 전체가 같을 때만(class 속 ass는 그대로).
	FString FilterProfanity(const FString& Text, const TArray<FString>& BlockedWords);

	// 보내기 제한: 최근 보낸 시각을 기억하고 창 안의 개수를 센다.
	struct FRateLimiter
	{
		TArray<double> Times;

		// 지금 하나 더 보내도 되면 기록하고 true.
		bool TryConsume(double Now, int32 MaxCount, double WindowSeconds);
	};
}

// 채팅 거르기 설정(9-6). 받는 쪽 화면에서만 가린다(서버·로그는 원문). 켜고 끔은 GameUserSettings.ini에 저장(기본 켬).
// 금지어 목록: DefaultGame.ini [/Script/Valor.ValorChatFilter] +BlockedWords=..., 없으면 코드의 기본 목록.
namespace ValorChatFilter
{
	bool IsEnabled();
	void SetEnabled(bool bEnabled);
	const TArray<FString>& GetBlockedWords();
	// 화면에 보일 글: 켜져 있으면 거른 글, 꺼져 있으면 원문.
	FString GetDisplayText(const FString& Text);
}
