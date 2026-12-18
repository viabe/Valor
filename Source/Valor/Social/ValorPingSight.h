#pragma once

#include "CoreMinimal.h"
#include "ValorMatchTypes.h"

class AValorCharacter;
class UWorld;

// 적 발견 핑(7-6)의 "보이는 적" 판정. 클라는 고를 때, 서버는 믿기 전에 같은 규칙으로 본다.
// 시야 규칙은 봇과 같다: 연막 구를 지나는 선은 가린다(두 끝이 다 밖일 때), 벽은 ECC_Visibility, 캐릭터는 무시한다.
namespace ValorPingSight
{
	// 눈에서 그 점이 보이나.
	bool IsPointVisible(const UWorld& World, const FVector& EyeLocation, const FVector& Point);

	// 적이 보이나(머리 또는 몸통 중 하나라도).
	bool IsCharacterVisible(const UWorld& World, const FVector& EyeLocation, const AValorCharacter& Target);

	// 화면 가운데(ViewDirection)에서 ConeDegrees 안, MaxDistance 안에 보이는 산 적 중 가장 가운데에 가까운 것. 없으면 nullptr.
	AValorCharacter* FindAimedEnemy(const UWorld& World, const FVector& EyeLocation, const FVector& ViewDirection, EValorTeam SenderTeam,
		const AActor* Sender, float ConeDegrees, float MaxDistance);
}
