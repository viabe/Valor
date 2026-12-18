#include "Settings/ValorCrosshairCode.h"

namespace ValorCrosshairCode
{
	namespace
	{
		// 숫자 칸: 정수면 "4", 아니면 소수 셋째 자리까지(끝의 0 없이, "0.5").
		FString FormatNumber(float Value)
		{
			const float Rounded = static_cast<float>(FMath::RoundToDouble(static_cast<double>(Value) * 1000.0) / 1000.0);
			if (FMath::IsNearlyEqual(Rounded, FMath::RoundToFloat(Rounded)))
			{
				return FString::FromInt(FMath::RoundToInt(Rounded));
			}
			FString Text = FString::Printf(TEXT("%.3f"), Rounded);
			while (Text.EndsWith(TEXT("0")))
			{
				Text.LeftChopInline(1);
			}
			return Text;
		}

		bool ParseNumber(const FString& Text, float& OutValue)
		{
			if (Text.IsEmpty() || !Text.IsNumeric())
			{
				return false;
			}
			OutValue = FCString::Atof(*Text);
			return FMath::IsFinite(OutValue);
		}

		// 선 한 겹 키(b t l o a m f). 모르는 키면 false.
		bool ApplyLineKey(FValorCrosshairLineSettings& Lines, TCHAR Key, float Value)
		{
			switch (Key)
			{
			case TEXT('b'): Lines.bShow = Value != 0.0f; return true;
			case TEXT('t'): Lines.Thickness = Value; return true;
			case TEXT('l'): Lines.Length = Value; return true;
			case TEXT('o'): Lines.Offset = Value; return true;
			case TEXT('a'): Lines.Opacity = Value; return true;
			case TEXT('m'): Lines.bMovementError = Value != 0.0f; return true;
			case TEXT('f'): Lines.bFiringError = Value != 0.0f; return true;
			default: return false;
			}
		}

		void AddPair(TArray<FString>& Parts, const FString& Key, const FString& Value)
		{
			Parts.Add(Key);
			Parts.Add(Value);
		}

		void AddLineDiffs(TArray<FString>& Parts, const TCHAR* Prefix, const FValorCrosshairLineSettings& Lines, const FValorCrosshairLineSettings& Defaults)
		{
			const FString P(Prefix);
			if (Lines.bShow != Defaults.bShow) { AddPair(Parts, P + TEXT("b"), Lines.bShow ? TEXT("1") : TEXT("0")); }
			if (!FMath::IsNearlyEqual(Lines.Thickness, Defaults.Thickness)) { AddPair(Parts, P + TEXT("t"), FormatNumber(Lines.Thickness)); }
			if (!FMath::IsNearlyEqual(Lines.Length, Defaults.Length)) { AddPair(Parts, P + TEXT("l"), FormatNumber(Lines.Length)); }
			if (!FMath::IsNearlyEqual(Lines.Offset, Defaults.Offset)) { AddPair(Parts, P + TEXT("o"), FormatNumber(Lines.Offset)); }
			if (!FMath::IsNearlyEqual(Lines.Opacity, Defaults.Opacity)) { AddPair(Parts, P + TEXT("a"), FormatNumber(Lines.Opacity)); }
			if (Lines.bMovementError != Defaults.bMovementError) { AddPair(Parts, P + TEXT("m"), Lines.bMovementError ? TEXT("1") : TEXT("0")); }
			if (Lines.bFiringError != Defaults.bFiringError) { AddPair(Parts, P + TEXT("f"), Lines.bFiringError ? TEXT("1") : TEXT("0")); }
		}
	}

	bool TryParse(const FString& Code, FValorCrosshairSettings& OutSettings, FString& OutError)
	{
		TArray<FString> Parts;
		Code.TrimStartAndEnd().ParseIntoArray(Parts, TEXT(";"), false);
		for (FString& Part : Parts)
		{
			Part.TrimStartAndEndInline();
		}
		if (Parts.Num() == 0 || Parts[0] != TEXT("0"))
		{
			OutError = TEXT("Not a crosshair code (must start with 0).");
			return false;
		}

		FValorCrosshairSettings Result;
		const TArray<FColor>& Presets = ValorSettingsRules::GetCrosshairColorPresets();
		int32 ColorIndex = 0;
		FColor CustomColor = FColor::White;
		bool bHasCustomColor = false;
		// 구역: ' ' = 머리(구역 표시 전, 공통 설정), 'P' 기본, 'A' 조준, 'S' 저격. P만 쓴다.
		TCHAR Section = TEXT(' ');
		int32 Index = 1;
		while (Index < Parts.Num())
		{
			const FString& Key = Parts[Index];
			// 키는 대소문자를 가린다(머리의 s와 S 구역, 점 투명도 a와 A 구역이 다르다). FString ==는 가리지 않으므로 Equals로 비교한다.
			auto Is = [&Key](const TCHAR* Text) { return Key.Equals(Text, ESearchCase::CaseSensitive); };
			if (Is(TEXT("P")) || Is(TEXT("A")) || Is(TEXT("S")))
			{
				Section = Key[0];
				++Index;
				continue;
			}
			if (Index + 1 >= Parts.Num())
			{
				OutError = FString::Printf(TEXT("Key '%s' has no value."), *Key);
				return false;
			}
			const FString& ValueText = Parts[Index + 1];
			Index += 2;
			if (Section != TEXT('P'))
			{
				continue;
			}

			if (Is(TEXT("u")))
			{
				// RRGGBBAA(알파는 버린다, 투명도는 따로 있다).
				if (!ValorSettingsRules::TryParseHexColor(ValueText.Left(6), CustomColor))
				{
					OutError = FString::Printf(TEXT("Bad custom color '%s'."), *ValueText);
					return false;
				}
				bHasCustomColor = true;
				continue;
			}

			float Value = 0.0f;
			if (!ParseNumber(ValueText, Value))
			{
				OutError = FString::Printf(TEXT("Bad value '%s' for '%s'."), *ValueText, *Key);
				return false;
			}
			if (Key.Len() == 2 && (Key[0] == TEXT('0') || Key[0] == TEXT('1')))
			{
				ApplyLineKey(Key[0] == TEXT('0') ? Result.Inner : Result.Outer, Key[1], Value);
				continue;
			}
			if (Is(TEXT("c"))) { ColorIndex = FMath::RoundToInt(Value); }
			else if (Is(TEXT("h"))) { Result.bOutlines = Value != 0.0f; }
			else if (Is(TEXT("t"))) { Result.OutlineThickness = Value; }
			else if (Is(TEXT("o"))) { Result.OutlineOpacity = Value; }
			else if (Is(TEXT("d"))) { Result.bCenterDot = Value != 0.0f; }
			else if (Is(TEXT("z"))) { Result.CenterDotThickness = Value; }
			else if (Is(TEXT("a"))) { Result.CenterDotOpacity = Value; }
		}

		if (ColorIndex == 8)
		{
			Result.Color = bHasCustomColor ? CustomColor : FColor::White;
		}
		else
		{
			Result.Color = Presets.IsValidIndex(ColorIndex) ? Presets[ColorIndex] : Presets[0];
		}
		ValorSettingsRules::Sanitize(Result);
		OutSettings = Result;
		return true;
	}

	FString Make(const FValorCrosshairSettings& Settings)
	{
		const FValorCrosshairSettings Defaults;
		TArray<FString> Parts;

		const TArray<FColor>& Presets = ValorSettingsRules::GetCrosshairColorPresets();
		FColor Opaque = Settings.Color;
		Opaque.A = 255;
		const int32 Preset = Presets.IndexOfByKey(Opaque);
		if (Preset == INDEX_NONE)
		{
			AddPair(Parts, TEXT("c"), TEXT("8"));
			AddPair(Parts, TEXT("u"), Opaque.ToHex());
		}
		else if (Preset != 0)
		{
			AddPair(Parts, TEXT("c"), FString::FromInt(Preset));
		}
		if (Settings.bOutlines != Defaults.bOutlines) { AddPair(Parts, TEXT("h"), Settings.bOutlines ? TEXT("1") : TEXT("0")); }
		if (!FMath::IsNearlyEqual(Settings.OutlineThickness, Defaults.OutlineThickness)) { AddPair(Parts, TEXT("t"), FormatNumber(Settings.OutlineThickness)); }
		if (!FMath::IsNearlyEqual(Settings.OutlineOpacity, Defaults.OutlineOpacity)) { AddPair(Parts, TEXT("o"), FormatNumber(Settings.OutlineOpacity)); }
		if (Settings.bCenterDot != Defaults.bCenterDot) { AddPair(Parts, TEXT("d"), Settings.bCenterDot ? TEXT("1") : TEXT("0")); }
		if (!FMath::IsNearlyEqual(Settings.CenterDotThickness, Defaults.CenterDotThickness)) { AddPair(Parts, TEXT("z"), FormatNumber(Settings.CenterDotThickness)); }
		if (!FMath::IsNearlyEqual(Settings.CenterDotOpacity, Defaults.CenterDotOpacity)) { AddPair(Parts, TEXT("a"), FormatNumber(Settings.CenterDotOpacity)); }
		AddLineDiffs(Parts, TEXT("0"), Settings.Inner, Defaults.Inner);
		AddLineDiffs(Parts, TEXT("1"), Settings.Outer, Defaults.Outer);

		if (Parts.Num() == 0)
		{
			return TEXT("0");
		}
		return TEXT("0;P;") + FString::Join(Parts, TEXT(";"));
	}
}
