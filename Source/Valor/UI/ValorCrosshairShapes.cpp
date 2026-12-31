#include "UI/ValorCrosshairShapes.h"

#include "Settings/ValorUserSettings.h"

namespace ValorCrosshairShapes
{
	namespace
	{
		void Add(TArray<FValorCrosshairRect>& Out, const FLinearColor& Color, float Opacity, float X, float Y, float Width, float Height)
		{
			FValorCrosshairRect& Rect = Out.AddDefaulted_GetRef();
			Rect.X = X;
			Rect.Y = Y;
			Rect.Width = Width;
			Rect.Height = Height;
			Rect.Color = Color;
			Rect.Color.A *= FMath::Clamp(Opacity, 0.0f, 1.0f);
		}

		// 가운데 정사각형 점(외곽선 포함).
		void AddDot(TArray<FValorCrosshairRect>& Out, const FLinearColor& Color, float Opacity, float CenterX, float CenterY, float Size, bool bOutline, float Outline, float OutlineOpacity)
		{
			if (bOutline)
			{
				Add(Out, FLinearColor::Black, OutlineOpacity, CenterX - (Size * 0.5f) - Outline, CenterY - (Size * 0.5f) - Outline, Size + (Outline * 2.0f), Size + (Outline * 2.0f));
			}
			Add(Out, Color, Opacity, CenterX - (Size * 0.5f), CenterY - (Size * 0.5f), Size, Size);
		}

		void AddLines(const FValorCrosshairSettings& Crosshair, const FValorCrosshairLineSettings& Lines, float CenterX, float CenterY, float Scale, float ExtraOffset,
			TArray<FValorCrosshairRect>& Out)
		{
			const float Length = Lines.Length * Scale;
			const float Thickness = Lines.Thickness * Scale;
			const float Offset = (Lines.Offset * Scale) + ExtraOffset;
			if (!Lines.bShow || Length <= 0.0f || Thickness <= 0.0f || Lines.Opacity <= 0.0f)
			{
				return;
			}

			const float Half = Thickness * 0.5f;
			const FVector4f Bars[] = {
				FVector4f(CenterX - Half, CenterY - Offset - Length, Thickness, Length),
				FVector4f(CenterX - Half, CenterY + Offset, Thickness, Length),
				FVector4f(CenterX - Offset - Length, CenterY - Half, Length, Thickness),
				FVector4f(CenterX + Offset, CenterY - Half, Length, Thickness),
			};
			if (Crosshair.bOutlines && Crosshair.OutlineThickness > 0.0f)
			{
				const float Outline = Crosshair.OutlineThickness * Scale;
				for (const FVector4f& Bar : Bars)
				{
					Add(Out, FLinearColor::Black, Crosshair.OutlineOpacity * Lines.Opacity, Bar.X - Outline, Bar.Y - Outline, Bar.Z + (Outline * 2.0f), Bar.W + (Outline * 2.0f));
				}
			}
			const FLinearColor Color = FLinearColor::FromSRGBColor(Crosshair.Color);
			for (const FVector4f& Bar : Bars)
			{
				Add(Out, Color, Lines.Opacity, Bar.X, Bar.Y, Bar.Z, Bar.W);
			}
		}
	}

	void AddCrosshair(const FValorCrosshairSettings& Crosshair, float CenterX, float CenterY, float Scale, float FiringErrorPixels, float MovementErrorPixels,
		TArray<FValorCrosshairRect>& Out)
	{
		for (const FValorCrosshairLineSettings* Lines : {&Crosshair.Inner, &Crosshair.Outer})
		{
			const float ExtraOffset = (Lines->bFiringError ? FiringErrorPixels : 0.0f) + (Lines->bMovementError ? MovementErrorPixels : 0.0f);
			AddLines(Crosshair, *Lines, CenterX, CenterY, Scale, ExtraOffset, Out);
		}
		if (Crosshair.bCenterDot && Crosshair.CenterDotOpacity > 0.0f)
		{
			AddDot(Out, FLinearColor::FromSRGBColor(Crosshair.Color), Crosshair.CenterDotOpacity, CenterX, CenterY, FMath::Max(1.0f, Crosshair.CenterDotThickness * Scale),
				Crosshair.bOutlines, Crosshair.OutlineThickness * Scale, Crosshair.OutlineOpacity * Crosshair.CenterDotOpacity);
		}
	}

	void AddAdsDot(const FValorCrosshairSettings& Crosshair, float CenterX, float CenterY, float Scale, float DotSize, TArray<FValorCrosshairRect>& Out)
	{
		AddDot(Out, FLinearColor::FromSRGBColor(Crosshair.Color), 1.0f, CenterX, CenterY, DotSize * Scale, Crosshair.bOutlines, Crosshair.OutlineThickness * Scale, Crosshair.OutlineOpacity);
	}

	void AddSniperDot(const FValorSniperCrosshairSettings& Sniper, float CenterX, float CenterY, float Scale, float BaseDotSize, TArray<FValorCrosshairRect>& Out)
	{
		if (!Sniper.bCenterDot || Sniper.CenterDotThickness <= 0.0f)
		{
			return;
		}
		AddDot(Out, FLinearColor::FromSRGBColor(Sniper.Color), Sniper.CenterDotOpacity, CenterX, CenterY, FMath::Max(1.0f, BaseDotSize * Sniper.CenterDotThickness * Scale), false, 0.0f, 0.0f);
	}
}
