// 맵 고르기(9-5, AValorMatchGameMode의 일부). 규칙은 ValorMapVoteTypes.

#include "ValorMatchGameMode.h"

#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "ValorGameState.h"
#include "ValorMapVoteTypes.h"

DEFINE_LOG_CATEGORY_STATIC(LogValorMapVote, Log, All);

void AValorMatchGameMode::InitMapPool(const FString& Options)
{
	MapPool.Reset();
	const FString PoolOption = UGameplayStatics::ParseOption(Options, TEXT("MapPool"));
	for (const FString& Path : ValorMapVoteRules::ParsePool(PoolOption))
	{
		if (FPackageName::DoesPackageExist(Path))
		{
			MapPool.Add(Path);
		}
		else
		{
			UE_LOG(LogValorMapVote, Warning, TEXT("맵 풀에서 뺌(없는 맵): %s"), *Path);
		}
	}
	if (!MapPool.IsEmpty())
	{
		UE_LOG(LogValorMapVote, Log, TEXT("맵 풀 %d개: %s"), MapPool.Num(), *FString::Join(MapPool, TEXT(", ")));
	}
}

void AValorMatchGameMode::StartMapVote()
{
	MapVotes.Reset();
	MapVoteOptionPaths = ValorMapVoteRules::PickOptions(MapPool);
	AValorGameState* ValorGameState = GetValorGameState();
	if (!ValorGameState)
	{
		return;
	}
	TArray<FString> Names;
	for (const FString& Path : MapVoteOptionPaths)
	{
		Names.Add(ValorMapVoteRules::GetDisplayName(Path));
	}
	ValorGameState->SetMapVote(Names, ValorMapVoteRules::CountVotes(TArray<int32>(), Names.Num()));
}

void AValorMatchGameMode::HandleMapVote(AController* Player, int32 Index)
{
	if (!Player || CurrentPhase != EValorRoundPhase::MatchEnd || !MapVoteOptionPaths.IsValidIndex(Index))
	{
		return;
	}
	MapVotes.Add(Player, Index);
	RefreshMapVoteCounts();
}

void AValorMatchGameMode::RefreshMapVoteCounts()
{
	AValorGameState* ValorGameState = GetValorGameState();
	if (!ValorGameState)
	{
		return;
	}
	// 나간 사람의 표는 뺀다.
	TArray<int32> Chosen;
	for (auto It = MapVotes.CreateIterator(); It; ++It)
	{
		if (!It->Key.IsValid())
		{
			It.RemoveCurrent();
			continue;
		}
		Chosen.Add(It->Value);
	}
	ValorGameState->SetMapVote(ValorGameState->GetMapVoteOptions(), ValorMapVoteRules::CountVotes(Chosen, MapVoteOptionPaths.Num()));
}

bool AValorMatchGameMode::TravelToVotedMap()
{
	if (MapVoteOptionPaths.IsEmpty())
	{
		return false;
	}
	RefreshMapVoteCounts();
	const AValorGameState* ValorGameState = GetValorGameState();
	const int32 Winner = ValorMapVoteRules::PickWinner(ValorGameState ? ValorGameState->GetMapVoteCounts() : TArray<int32>());
	if (!MapVoteOptionPaths.IsValidIndex(Winner))
	{
		return false;
	}
	// 같은 옵션(?Lobby=1?MapPool=... 등)으로 그 맵을 연다. 클라는 엔진이 따라오게 한다(심리스 아님 → 다시 접속).
	const FString Url = MapVoteOptionPaths[Winner] + OptionsString;
	UE_LOG(LogValorMapVote, Log, TEXT("다음 맵(투표 %d칸 중 %d): %s"), MapVoteOptionPaths.Num(), Winner + 1, *Url);
	MapVoteOptionPaths.Reset();
	MapVotes.Reset();
	GetWorld()->ServerTravel(Url, false);
	return true;
}
