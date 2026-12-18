#include "ValorRangeTypes.h"

namespace ValorRangeRules
{
	int32 ParseBotCount(const FString& Value)
	{
		const FString Trimmed = Value.TrimStartAndEnd();
		if (Trimmed.IsEmpty() || !Trimmed.IsNumeric())
		{
			return DefaultBots;
		}
		return FMath::Clamp(FCString::Atoi(*Trimmed), 0, MaxBots);
	}
}

void FValorRangeStats::AddHit(float Damage, EValorHitZone Zone, bool bKilled)
{
	++Hits;
	HeadHits += Zone == EValorHitZone::Head ? 1 : 0;
	BodyHits += Zone == EValorHitZone::Body ? 1 : 0;
	LegHits += Zone == EValorHitZone::Leg ? 1 : 0;
	Kills += bKilled ? 1 : 0;
	TotalDamage += FMath::Max(Damage, 0.0f);
	LastDamage = FMath::Max(Damage, 0.0f);
	LastZone = Zone;
}

int32 FValorRangeStats::GetHeadshotPercent() const
{
	return Hits > 0 ? FMath::RoundToInt((100.0f * HeadHits) / Hits) : 0;
}

FString FValorRangeStats::FormatSummary() const
{
	return FString::Printf(TEXT("HITS %d   HEAD %d%%   BODY %d   LEGS %d"), Hits, GetHeadshotPercent(), BodyHits, LegHits);
}

FString FValorRangeStats::FormatLast() const
{
	if (Hits == 0)
	{
		return TEXT("SHOOT A BOT TO SEE DAMAGE");
	}
	const TCHAR* ZoneText = LastZone == EValorHitZone::Head ? TEXT("HEAD") : (LastZone == EValorHitZone::Leg ? TEXT("LEGS") : TEXT("BODY"));
	return FString::Printf(TEXT("LAST %d (%s)   TOTAL %d   KILLS %d"), FMath::RoundToInt(LastDamage), ZoneText, FMath::RoundToInt(TotalDamage), Kills);
}
