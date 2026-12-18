#pragma once

#include "CoreMinimal.h"
#include "ValorAudioSettings.generated.h"

class USoundBase;

// 소리 설정(9-1). UValorUserSettings가 저장한다. 0~1.
USTRUCT()
struct FValorAudioSettings
{
	GENERATED_BODY()

	// 모든 소리(엔진 오디오 장치의 전체 볼륨).
	UPROPERTY(config)
	float MasterVolume = 1.0f;

	// 총소리·명중음 등 게임 효과음(ValorAudio::Play*로 내는 소리).
	UPROPERTY(config)
	float SfxVolume = 1.0f;

	// 요원 대사·안내 음성(지금은 음성 소리가 없다. 음성 에셋이 생기면 Voice 분류로 낸다).
	UPROPERTY(config)
	float VoiceVolume = 1.0f;

	// 게임 창이 뒤로 가면 소리를 끈다.
	UPROPERTY(config)
	bool bMuteWhenUnfocused = false;

	bool operator==(const FValorAudioSettings& Other) const
	{
		return MasterVolume == Other.MasterVolume && SfxVolume == Other.SfxVolume && VoiceVolume == Other.VoiceVolume && bMuteWhenUnfocused == Other.bMuteWhenUnfocused;
	}
	bool operator!=(const FValorAudioSettings& Other) const { return !(*this == Other); }
};

enum class EValorSoundCategory : uint8
{
	Sfx,
	Voice
};

namespace ValorAudioRules
{
	// 0~1로 자른다(NaN은 1).
	VALOR_API void Sanitize(FValorAudioSettings& Settings);

	// 분류별 곱(전체 볼륨은 오디오 장치에 따로 건다).
	VALOR_API float GetCategoryVolume(const FValorAudioSettings& Settings, EValorSoundCategory Category);

	// 창이 뒤에 있을 때 곱할 값.
	VALOR_API float GetUnfocusedMultiplier(const FValorAudioSettings& Settings);

	// 막대 옆 글자: "75%".
	VALOR_API FString FormatPercent(float Volume);

	// 엔진에 적용: 모든 오디오 장치의 전체 볼륨, 창이 뒤에 있을 때 곱. 오디오가 없으면(데디·-nosound) 아무것도 안 한다.
	VALOR_API void Apply(const FValorAudioSettings& Settings);
}

namespace ValorAudio
{
	// 게임 소리는 이것으로 낸다: 분류 볼륨을 곱한다. 볼륨이 0이면 내지 않는다.
	VALOR_API void Play2D(const UObject* WorldContext, USoundBase* Sound, EValorSoundCategory Category = EValorSoundCategory::Sfx);
	VALOR_API void PlayAtLocation(const UObject* WorldContext, USoundBase* Sound, const FVector& Location, EValorSoundCategory Category = EValorSoundCategory::Sfx);
}
