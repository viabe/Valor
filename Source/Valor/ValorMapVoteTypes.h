#pragma once

#include "CoreMinimal.h"

// 맵 고르기(9-5). 서버 URL ?MapPool=MapA,MapB,... 에 둘 이상 있으면 경기 끝 결과 화면 동안 다음 맵 투표(키 1·2·3).
// 결과 화면이 끝나면 가장 많이 받은 맵으로 서버가 옮긴다(같으면 앞 칸, 아무도 안 하면 첫 칸). 옮긴 맵에서 같은 URL 옵션으로 다시 대기실.
namespace ValorMapVoteRules
{
	// 투표 칸 수(앞에서부터).
	constexpr int32 MaxOptions = 3;

	// "A, B,/Game/X/C" → 맵 경로 목록. 이름만 있으면 /Game/Maps/이름. 빈 칸·같은 맵은 뺀다.
	VALOR_API TArray<FString> ParsePool(const FString& PoolOption);

	// 이름(경로 끝, 대문자) "/Game/Maps/Ascent" → "ASCENT".
	VALOR_API FString GetDisplayName(const FString& MapPath);

	// 투표할 칸: 풀의 앞 MaxOptions개. 둘보다 적으면 투표 없음(빈 배열).
	VALOR_API TArray<FString> PickOptions(const TArray<FString>& Pool);

	// 이긴 칸: 가장 많은 표, 같으면 앞 칸, 표가 없으면 0. 칸이 없으면 INDEX_NONE.
	VALOR_API int32 PickWinner(const TArray<int32>& Counts);

	// 표 세기: 사람마다 고른 칸(범위 밖은 무시).
	VALOR_API TArray<int32> CountVotes(const TArray<int32>& ChosenIndices, int32 NumOptions);
}
