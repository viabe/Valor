#include "Settings/ValorGraphicsSettings.h"

#include "Engine/Engine.h"
#include "GenericPlatform/GenericApplication.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Scalability.h"
#include "UnrealEngine.h"

namespace ValorGraphicsRules
{
	const TArray<int32>& GetFrameRateOptions()
	{
		// 0 = 제한 없음. 흔한 모니터 주사율과 30·60.
		static const TArray<int32> Options = {0, 30, 60, 120, 144, 165, 240, 360};
		return Options;
	}

	const TCHAR* GetQualityLabel(int32 Quality)
	{
		switch (Quality)
		{
		case 0: return TEXT("LOW");
		case 1: return TEXT("MEDIUM");
		case 2: return TEXT("HIGH");
		default: return TEXT("EPIC");
		}
	}

	const TCHAR* GetWindowModeLabel(int32 WindowMode)
	{
		switch (WindowMode)
		{
		case 0: return TEXT("FULLSCREEN");
		case 2: return TEXT("WINDOWED");
		default: return TEXT("BORDERLESS");
		}
	}

	FString GetFrameRateLabel(int32 FrameRateLimit)
	{
		return FrameRateLimit > 0 ? FString::Printf(TEXT("%d FPS"), FrameRateLimit) : FString(TEXT("UNLIMITED"));
	}

	FString GetResolutionLabel(int32 X, int32 Y)
	{
		return X > 0 && Y > 0 ? FString::Printf(TEXT("%d x %d"), X, Y) : FString(TEXT("DESKTOP"));
	}

	int32& GetDetail(FValorGraphicsSettings& Settings, EDetail Detail)
	{
		switch (Detail)
		{
		case EDetail::Shadows: return Settings.ShadowQuality;
		case EDetail::Textures: return Settings.TextureQuality;
		case EDetail::Effects: return Settings.EffectsQuality;
		case EDetail::PostProcess: return Settings.PostProcessQuality;
		case EDetail::AntiAliasing: return Settings.AntiAliasingQuality;
		default: return Settings.ViewDistanceQuality;
		}
	}

	int32 GetDetail(const FValorGraphicsSettings& Settings, EDetail Detail)
	{
		return GetDetail(const_cast<FValorGraphicsSettings&>(Settings), Detail);
	}

	void SetOverallQuality(FValorGraphicsSettings& Settings, int32 Quality)
	{
		Settings.Quality = FMath::Clamp(Quality, 0, MaxQuality);
		for (int32 Index = 0; Index < static_cast<int32>(EDetail::Count); ++Index)
		{
			GetDetail(Settings, static_cast<EDetail>(Index)) = Settings.Quality;
		}
	}

	void BuildQualityLevels(const FValorGraphicsSettings& InSettings, int32& OutViewDistance, int32& OutAntiAliasing, int32& OutShadow, int32& OutPostProcess,
		int32& OutTexture, int32& OutEffects, float& OutResolution)
	{
		FValorGraphicsSettings Settings = InSettings;
		Sanitize(Settings);
		OutViewDistance = Settings.ViewDistanceQuality;
		OutAntiAliasing = Settings.AntiAliasingQuality;
		OutShadow = Settings.ShadowQuality;
		OutPostProcess = Settings.PostProcessQuality;
		OutTexture = Settings.TextureQuality;
		OutEffects = Settings.EffectsQuality;
		OutResolution = static_cast<float>(Settings.RenderScale);
	}

	bool QualityDiffers(const FValorGraphicsSettings& A, const FValorGraphicsSettings& B)
	{
		if (A.Quality != B.Quality || A.RenderScale != B.RenderScale || A.FrameRateLimit != B.FrameRateLimit || A.bVSync != B.bVSync)
		{
			return true;
		}
		for (int32 Index = 0; Index < static_cast<int32>(EDetail::Count); ++Index)
		{
			if (GetDetail(A, static_cast<EDetail>(Index)) != GetDetail(B, static_cast<EDetail>(Index)))
			{
				return true;
			}
		}
		return false;
	}

	const TArray<int32>& GetRenderScaleOptions()
	{
		static const TArray<int32> Options = {50, 60, 70, 80, 90, 100};
		return Options;
	}

	void Sanitize(FValorGraphicsSettings& Settings)
	{
		Settings.Quality = FMath::Clamp(Settings.Quality, 0, MaxQuality);
		// 항목별 품질(9-4): 없으면(-1, 이전 저장 파일) 전체 품질을 따른다.
		for (int32 Index = 0; Index < static_cast<int32>(EDetail::Count); ++Index)
		{
			int32& Detail = GetDetail(Settings, static_cast<EDetail>(Index));
			Detail = Detail < 0 ? Settings.Quality : FMath::Min(Detail, MaxQuality);
		}
		Settings.RenderScale = FMath::Clamp(Settings.RenderScale, MinRenderScale, 100);
		Settings.FrameRateLimit = Settings.FrameRateLimit <= 0 ? 0 : FMath::Clamp(Settings.FrameRateLimit, 30, 1000);
		Settings.WindowMode = FMath::Clamp(Settings.WindowMode, 0, 2);
		if (Settings.ResolutionX < 640 || Settings.ResolutionY < 480 || Settings.ResolutionX > 16384 || Settings.ResolutionY > 16384)
		{
			Settings.ResolutionX = 0;
			Settings.ResolutionY = 0;
		}
	}

	int32 StepOption(const TArray<int32>& Options, int32 Current, int32 Direction)
	{
		if (Options.Num() == 0)
		{
			return Current;
		}
		if (Direction > 0)
		{
			for (const int32 Option : Options)
			{
				if (Option > Current)
				{
					return Option;
				}
			}
			return Options.Last();
		}
		for (int32 Index = Options.Num() - 1; Index >= 0; --Index)
		{
			if (Options[Index] < Current)
			{
				return Options[Index];
			}
		}
		return Options[0];
	}

	bool ShouldApplySavedWindow(const TCHAR* CommandLine)
	{
		if (!CommandLine)
		{
			return true;
		}
		int32 Ignored = 0;
		return !FParse::Value(CommandLine, TEXT("ResX="), Ignored) && !FParse::Value(CommandLine, TEXT("ResY="), Ignored)
			&& !FParse::Param(CommandLine, TEXT("windowed")) && !FParse::Param(CommandLine, TEXT("fullscreen"));
	}

	void Apply(const FValorGraphicsSettings& InSettings, bool bApplyWindow)
	{
		if (!GEngine || !FApp::CanEverRender())
		{
			return;
		}
		FValorGraphicsSettings Settings = InSettings;
		Sanitize(Settings);

		Scalability::FQualityLevels Levels = Scalability::GetQualityLevels();
		Levels.SetFromSingleQualityLevel(Settings.Quality);
		// 항목별 품질·렌더 배율(9-4).
		BuildQualityLevels(Settings, Levels.ViewDistanceQuality, Levels.AntiAliasingQuality, Levels.ShadowQuality, Levels.PostProcessQuality, Levels.TextureQuality,
			Levels.EffectsQuality, Levels.ResolutionQuality);
		Scalability::SetQualityLevels(Levels, true);

		GEngine->SetMaxFPS(static_cast<float>(Settings.FrameRateLimit));
		if (IConsoleVariable* VSync = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VSync")))
		{
			VSync->Set(Settings.bVSync ? 1 : 0, ECVF_SetByGameSetting);
		}

		if (bApplyWindow)
		{
			int32 X = Settings.ResolutionX;
			int32 Y = Settings.ResolutionY;
			if (X <= 0 || Y <= 0)
			{
				FDisplayMetrics Metrics;
				FDisplayMetrics::RebuildDisplayMetrics(Metrics);
				X = Metrics.PrimaryDisplayWidth;
				Y = Metrics.PrimaryDisplayHeight;
			}
			const EWindowMode::Type Mode = Settings.WindowMode == 0 ? EWindowMode::Fullscreen : (Settings.WindowMode == 2 ? EWindowMode::Windowed : EWindowMode::WindowedFullscreen);
			FSystemResolution::RequestResolutionChange(X, Y, Mode);
		}
	}

	TArray<int32> GetResolutionOptions()
	{
		TArray<int32> Options;
		TArray<FIntPoint> Resolutions;
		if (UKismetSystemLibrary::GetSupportedFullscreenResolutions(Resolutions))
		{
			for (const FIntPoint& Resolution : Resolutions)
			{
				if (Resolution.X >= 640 && Resolution.Y >= 480)
				{
					Options.AddUnique(PackResolution(Resolution.X, Resolution.Y));
				}
			}
		}
		if (Options.Num() == 0)
		{
			Options = {PackResolution(1280, 720), PackResolution(1600, 900), PackResolution(1920, 1080), PackResolution(2560, 1440), PackResolution(3840, 2160)};
		}
		Options.Sort();
		// 0 = 바탕 화면 해상도(맨 앞).
		Options.Insert(0, 0);
		return Options;
	}
}
