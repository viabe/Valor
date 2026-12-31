#include "UI/ValorMinimap.h"

#include "Engine/World.h"
#include "Settings/ValorMinimapSettings.h"

FString FValorMinimapCallout::GetLabel() const
{
	return (SuperRegion.IsEmpty() ? Region : SuperRegion + TEXT(" ") + Region).ToUpper();
}

FVector2D FValorMinimapMapInfo::WorldToMap(const FVector2D& World) const
{
	return FVector2D(World.Y * XMultiplier + XScalarToAdd, World.X * YMultiplier + YScalarToAdd);
}

FVector2D FValorMinimapMapInfo::MapToWorld(const FVector2D& Map) const
{
	const double SafeX = FMath::Abs(XMultiplier) > UE_SMALL_NUMBER ? XMultiplier : UE_SMALL_NUMBER;
	const double SafeY = FMath::Abs(YMultiplier) > UE_SMALL_NUMBER ? YMultiplier : UE_SMALL_NUMBER;
	return FVector2D((Map.Y - YScalarToAdd) / SafeY, (Map.X - XScalarToAdd) / SafeX);
}

namespace
{
	// 화면 좌표(아래로 +Y)에서 시계 방향으로 돌린다.
	FVector2D RotateClockwise(const FVector2D& Vector, double Degrees)
	{
		double Sin = 0.0;
		double Cos = 1.0;
		FMath::SinCos(&Sin, &Cos, FMath::DegreesToRadians(Degrees));
		return FVector2D(Vector.X * Cos - Vector.Y * Sin, Vector.X * Sin + Vector.Y * Cos);
	}

	// 화면 위(0,-1)에서 시계 방향으로 잰 각도(도).
	double AngleFromUp(const FVector2D& Vector)
	{
		return FMath::RadiansToDegrees(FMath::Atan2(Vector.X, -Vector.Y));
	}
}

FVector2D FValorMinimapView::MapToScreen(const FVector2D& Map) const
{
	const FVector2D Offset = (Map - CenterMap) / FMath::Max(MapSpan, UE_SMALL_NUMBER) * ScreenSize;
	return GetScreenCenter() + RotateClockwise(Offset, RotationDegrees);
}

FVector2D FValorMinimapView::ScreenToMap(const FVector2D& Screen) const
{
	const FVector2D Offset = RotateClockwise(Screen - GetScreenCenter(), -RotationDegrees);
	return CenterMap + Offset / FMath::Max(ScreenSize, UE_SMALL_NUMBER) * MapSpan;
}

double FValorMinimapView::WorldLengthToScreen(const FValorMinimapMapInfo& Info, double Centimeters) const
{
	return Centimeters / Info.GetMapUnitCentimeters() / FMath::Max(MapSpan, UE_SMALL_NUMBER) * ScreenSize;
}

FVector2D FValorMinimapView::YawToScreenDirection(const FValorMinimapMapInfo& Info, double YawDegrees) const
{
	double Sin = 0.0;
	double Cos = 1.0;
	FMath::SinCos(&Sin, &Cos, FMath::DegreesToRadians(YawDegrees));
	// 월드 방향 (cos, sin) → 지도 방향(지도 x는 월드 Y, 지도 y는 월드 X).
	// 배율(1e-4 정도)이 작아 그대로 정규화하면 0이 된다. 그림 한 변 길이를 곱해 1 근처로 맞춘 뒤 정규화한다.
	const double Unit = Info.GetMapUnitCentimeters();
	const FVector2D MapDirection = FVector2D(Sin * Info.XMultiplier * Unit, Cos * Info.YMultiplier * Unit).GetSafeNormal();
	return RotateClockwise(MapDirection, RotationDegrees);
}

bool FValorMinimapView::Contains(const FVector2D& Screen, double Margin) const
{
	return Screen.X >= ScreenMin.X + Margin && Screen.Y >= ScreenMin.Y + Margin && Screen.X <= ScreenMin.X + ScreenSize - Margin && Screen.Y <= ScreenMin.Y + ScreenSize - Margin;
}

namespace ValorMinimap
{
	namespace
	{
		// 헤이븐: valorant-api.com/v1/maps의 Haven 항목(xMultiplier 등, 콜아웃 21개).
		FValorMinimapMapInfo MakeHaven()
		{
			FValorMinimapMapInfo Info;
			// 레벨 이름: 이 프로젝트의 Haven_Map, 원래 게임 내부 이름 Triad.
			Info.LevelNames = {TEXT("Haven_Map"), TEXT("Triad")};
			Info.Texture = FSoftObjectPath(TEXT("/Game/Valor/UI/Image/HavenMap.HavenMap"));
			Info.XMultiplier = 7.5e-05;
			Info.YMultiplier = -7.5e-05;
			Info.XScalarToAdd = 1.09345;
			Info.YScalarToAdd = 0.642728;
			Info.AttackerSpawn = FVector2D(1741.7622, -2642.7925);
			Info.DefenderSpawn = FVector2D(2946.3042, -12714.707);
			Info.Callouts = {
				{TEXT("A"), TEXT("Garden"), FVector2D(3100.261, -4683.6016)},
				{TEXT("A"), TEXT("Link"), FVector2D(4244.4214, -10715.68)},
				{TEXT("A"), TEXT("Lobby"), FVector2D(3438.537, -6260.409)},
				{TEXT("A"), TEXT("Long"), FVector2D(6209.695, -6901.142)},
				{TEXT("A"), TEXT("Sewer"), FVector2D(3452.8735, -7915.7246)},
				{TEXT("A"), TEXT("Site"), FVector2D(6309.3076, -9225.703)},
				{TEXT("A"), TEXT("Tower"), FVector2D(6721.4043, -10472.5205)},
				{TEXT("Attacker Side"), TEXT("Spawn"), FVector2D(1741.7622, -2642.7925)},
				{TEXT("B"), TEXT("Back"), FVector2D(1966.1608, -10664.775)},
				{TEXT("B"), TEXT("Site"), FVector2D(1884.706, -9231.335)},
				{TEXT("C"), TEXT("Link"), FVector2D(-87.761444, -10004.415)},
				{TEXT("C"), TEXT("Lobby"), FVector2D(-1642.189, -5720.345)},
				{TEXT("C"), TEXT("Long"), FVector2D(-3356.814, -5990.872)},
				{TEXT("C"), TEXT("Garage"), FVector2D(180.07678, -7999.5845)},
				{TEXT("C"), TEXT("Window"), FVector2D(-10.126678, -8993.241)},
				{TEXT("C"), TEXT("Site"), FVector2D(-2378.1328, -9010.557)},
				{TEXT("C"), TEXT("Cubby"), FVector2D(-2119.7693, -6561.603)},
				{TEXT("Defender Side"), TEXT("Spawn"), FVector2D(2946.3042, -12714.707)},
				{TEXT("Mid"), TEXT("Doors"), FVector2D(151.11594, -6262.9155)},
				{TEXT("Mid"), TEXT("Courtyard"), FVector2D(1822.1299, -6712.6875)},
				{TEXT("Mid"), TEXT("Window"), FVector2D(1950.2218, -5567.912)},
			};
			return Info;
		}

		const TArray<FValorMinimapMapInfo>& GetMaps()
		{
			static const TArray<FValorMinimapMapInfo> Maps = {MakeHaven()};
			return Maps;
		}
	}

	const FValorMinimapMapInfo* FindMap(const FString& LevelName)
	{
		for (const FValorMinimapMapInfo& Info : GetMaps())
		{
			for (const FString& Name : Info.LevelNames)
			{
				if (Name.Equals(LevelName, ESearchCase::IgnoreCase))
				{
					return &Info;
				}
			}
		}
		return nullptr;
	}

	FString GetLevelName(const UWorld& World)
	{
		return UWorld::RemovePIEPrefix(World.GetMapName());
	}

	const FValorMinimapCallout* FindRegion(const FValorMinimapMapInfo& Info, const FVector2D& World)
	{
		const FValorMinimapCallout* Best = nullptr;
		double BestDistance = TNumericLimits<double>::Max();
		for (const FValorMinimapCallout& Callout : Info.Callouts)
		{
			const double Distance = FVector2D::DistSquared(Callout.Location, World);
			if (Distance < BestDistance)
			{
				BestDistance = Distance;
				Best = &Callout;
			}
		}
		return Best;
	}

	double GetSideRotationDegrees(const FValorMinimapMapInfo& Info, bool bAttackerSide)
	{
		const FVector2D Own = Info.WorldToMap(bAttackerSide ? Info.AttackerSpawn : Info.DefenderSpawn);
		const FVector2D Enemy = Info.WorldToMap(bAttackerSide ? Info.DefenderSpawn : Info.AttackerSpawn);
		if (Own.Equals(Enemy))
		{
			return 0.0;
		}
		const double Snapped = FMath::RoundToDouble(-AngleFromUp(Enemy - Own) / 90.0) * 90.0;
		return FMath::Fmod(Snapped + 360.0, 360.0);
	}

	FValorMinimapView MakeView(const FValorMinimapSettings& Settings, const FValorMinimapMapInfo& Info, const FVector2D& ViewerWorld, double ViewerYawDegrees,
		bool bAttackerSide, const FVector2D& ScreenMin, double ScreenSize)
	{
		FValorMinimapView View;
		View.ScreenMin = ScreenMin;
		View.ScreenSize = ScreenSize;
		const double Zoom = FMath::Max(static_cast<double>(Settings.Zoom), 0.1);

		if (Settings.bRotate)
		{
			// 보는 방향이 위로 오게 돌린다.
			View.RotationDegrees = 0.0;
			View.RotationDegrees = -AngleFromUp(View.YawToScreenDirection(Info, ViewerYawDegrees));
		}
		else
		{
			View.RotationDegrees = Settings.bFixedBasedOnSide ? GetSideRotationDegrees(Info, bAttackerSide) : 0.0;
		}

		const bool bCentered = Settings.bRotate || Settings.bKeepPlayerCentered;
		View.CenterMap = bCentered ? Info.WorldToMap(ViewerWorld) : FVector2D(0.5, 0.5);
		View.MapSpan = (bCentered ? CenteredMapSpan : FullMapSpan) / Zoom;
		return View;
	}

	FValorMinimapView MakeBigMapView(const FValorMinimapSettings& Settings, const FValorMinimapMapInfo& Info, bool bAttackerSide, const FVector2D& ScreenMin,
		double ScreenSize)
	{
		FValorMinimapView View;
		View.ScreenMin = ScreenMin;
		View.ScreenSize = ScreenSize;
		View.RotationDegrees = Settings.bFixedBasedOnSide ? GetSideRotationDegrees(Info, bAttackerSide) : 0.0;
		View.CenterMap = FVector2D(0.5, 0.5);
		View.MapSpan = FullMapSpan;
		return View;
	}

	void ClipToRect(TArray<FVertex>& Polygon, const FVector2D& Min, const FVector2D& Max)
	{
		// 서덜랜드-호지먼: 네 변마다 안쪽만 남긴다.
		auto ClipEdge = [&Polygon](int32 Axis, double Limit, bool bKeepGreater)
		{
			if (Polygon.Num() == 0)
			{
				return;
			}
			auto Inside = [&](const FVertex& V) { return bKeepGreater ? V.Position[Axis] >= Limit : V.Position[Axis] <= Limit; };
			TArray<FVertex> Result;
			Result.Reserve(Polygon.Num() + 2);
			for (int32 Index = 0; Index < Polygon.Num(); ++Index)
			{
				const FVertex& Current = Polygon[Index];
				const FVertex& Next = Polygon[(Index + 1) % Polygon.Num()];
				const bool bCurrentIn = Inside(Current);
				const bool bNextIn = Inside(Next);
				if (bCurrentIn)
				{
					Result.Add(Current);
				}
				if (bCurrentIn != bNextIn)
				{
					const double Denominator = Next.Position[Axis] - Current.Position[Axis];
					const double Alpha = FMath::Abs(Denominator) > UE_SMALL_NUMBER ? (Limit - Current.Position[Axis]) / Denominator : 0.0;
					FVertex Cut;
					Cut.Position = FMath::Lerp(Current.Position, Next.Position, Alpha);
					Cut.Position[Axis] = Limit;
					Cut.UV = FMath::Lerp(Current.UV, Next.UV, Alpha);
					Cut.Color = FMath::Lerp(Current.Color, Next.Color, static_cast<float>(Alpha));
					Result.Add(Cut);
				}
			}
			Polygon = MoveTemp(Result);
		};
		ClipEdge(0, Min.X, true);
		ClipEdge(0, Max.X, false);
		ClipEdge(1, Min.Y, true);
		ClipEdge(1, Max.Y, false);
		if (Polygon.Num() < 3)
		{
			Polygon.Reset();
		}
	}

	TArray<FVertex> MakeMapQuad(const FValorMinimapView& View, const FLinearColor& Color)
	{
		TArray<FVertex> Quad;
		for (const FVector2D& Corner : {FVector2D(0.0, 0.0), FVector2D(1.0, 0.0), FVector2D(1.0, 1.0), FVector2D(0.0, 1.0)})
		{
			Quad.Add({View.MapToScreen(Corner), Corner, Color});
		}
		return Quad;
	}

	TArray<FVertex> MakeCircle(const FVector2D& Center, double Radius, const FLinearColor& Color, int32 Segments)
	{
		TArray<FVertex> Circle;
		Segments = FMath::Max(Segments, 3);
		for (int32 Index = 0; Index < Segments; ++Index)
		{
			double Sin = 0.0;
			double Cos = 1.0;
			FMath::SinCos(&Sin, &Cos, UE_DOUBLE_TWO_PI * Index / Segments);
			Circle.Add({Center + FVector2D(Cos, Sin) * Radius, FVector2D(0.5 + Cos * 0.5, 0.5 + Sin * 0.5), Color});
		}
		return Circle;
	}

	TArray<FVertex> MakeCone(const FVector2D& Apex, const FVector2D& Direction, double Radius, double HalfAngleDegrees, const FLinearColor& ApexColor,
		const FLinearColor& EdgeColor, int32 Segments)
	{
		TArray<FVertex> Cone;
		Cone.Add({Apex, FVector2D::ZeroVector, ApexColor});
		Segments = FMath::Max(Segments, 1);
		for (int32 Index = 0; Index <= Segments; ++Index)
		{
			const double Angle = -HalfAngleDegrees + (2.0 * HalfAngleDegrees * Index / Segments);
			Cone.Add({Apex + RotateClockwise(Direction, Angle) * Radius, FVector2D::ZeroVector, EdgeColor});
		}
		return Cone;
	}
}
