#include "Settings/ValorMinimapSettings.h"

namespace ValorMinimapRules
{
	void Sanitize(FValorMinimapSettings& Settings)
	{
		const FValorMinimapSettings Defaults;
		Settings.Size = FMath::IsNaN(Settings.Size) ? Defaults.Size : FMath::Clamp(Settings.Size, MinSize, MaxSize);
		Settings.Zoom = FMath::IsNaN(Settings.Zoom) ? Defaults.Zoom : FMath::Clamp(Settings.Zoom, MinZoom, MaxZoom);
	}
}
