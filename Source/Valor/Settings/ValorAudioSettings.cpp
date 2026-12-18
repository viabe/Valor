#include "Settings/ValorAudioSettings.h"

#include "AudioDevice.h"
#include "AudioDeviceManager.h"
#include "Engine/Engine.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Settings/ValorUserSettings.h"

namespace ValorAudioRules
{
	namespace
	{
		float ClampVolume(float Value)
		{
			return FMath::IsFinite(Value) ? FMath::Clamp(Value, 0.0f, 1.0f) : 1.0f;
		}
	}

	void Sanitize(FValorAudioSettings& Settings)
	{
		Settings.MasterVolume = ClampVolume(Settings.MasterVolume);
		Settings.SfxVolume = ClampVolume(Settings.SfxVolume);
		Settings.VoiceVolume = ClampVolume(Settings.VoiceVolume);
	}

	float GetCategoryVolume(const FValorAudioSettings& Settings, EValorSoundCategory Category)
	{
		return ClampVolume(Category == EValorSoundCategory::Voice ? Settings.VoiceVolume : Settings.SfxVolume);
	}

	float GetUnfocusedMultiplier(const FValorAudioSettings& Settings)
	{
		return Settings.bMuteWhenUnfocused ? 0.0f : 1.0f;
	}

	FString FormatPercent(float Volume)
	{
		return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(ClampVolume(Volume) * 100.0f));
	}

	void Apply(const FValorAudioSettings& Settings)
	{
		FApp::SetUnfocusedVolumeMultiplier(GetUnfocusedMultiplier(Settings));
		FAudioDeviceManager* Manager = GEngine ? GEngine->GetAudioDeviceManager() : nullptr;
		if (!Manager)
		{
			return;
		}
		const float Master = ClampVolume(Settings.MasterVolume);
		Manager->IterateOverAllDevices([Master](Audio::FDeviceId, FAudioDevice* Device)
		{
			if (Device)
			{
				Device->SetTransientPrimaryVolume(Master);
			}
		});
	}
}

namespace ValorAudio
{
	void Play2D(const UObject* WorldContext, USoundBase* Sound, EValorSoundCategory Category)
	{
		const float Volume = ValorAudioRules::GetCategoryVolume(UValorUserSettings::Get().GetAudio(), Category);
		if (Sound && Volume > 0.0f)
		{
			UGameplayStatics::PlaySound2D(WorldContext, Sound, Volume);
		}
	}

	void PlayAtLocation(const UObject* WorldContext, USoundBase* Sound, const FVector& Location, EValorSoundCategory Category)
	{
		const float Volume = ValorAudioRules::GetCategoryVolume(UValorUserSettings::Get().GetAudio(), Category);
		if (Sound && Volume > 0.0f)
		{
			UGameplayStatics::PlaySoundAtLocation(WorldContext, Sound, Location, Volume);
		}
	}
}
