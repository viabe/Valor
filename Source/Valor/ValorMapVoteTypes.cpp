#include "ValorMapVoteTypes.h"

namespace ValorMapVoteRules
{
	TArray<FString> ParsePool(const FString& PoolOption)
	{
		TArray<FString> Parts;
		PoolOption.ParseIntoArray(Parts, TEXT(","), true);
		TArray<FString> Result;
		for (FString Part : Parts)
		{
			Part.TrimStartAndEndInline();
			if (Part.IsEmpty())
			{
				continue;
			}
			const FString Path = Part.StartsWith(TEXT("/")) ? Part : FString::Printf(TEXT("/Game/Maps/%s"), *Part);
			Result.AddUnique(Path);
		}
		return Result;
	}

	FString GetDisplayName(const FString& MapPath)
	{
		FString Name = MapPath;
		int32 Slash = INDEX_NONE;
		if (Name.FindLastChar(TEXT('/'), Slash))
		{
			Name.RightChopInline(Slash + 1);
		}
		int32 Dot = INDEX_NONE;
		if (Name.FindChar(TEXT('.'), Dot))
		{
			Name.LeftInline(Dot);
		}
		return Name.ToUpper();
	}

	TArray<FString> PickOptions(const TArray<FString>& Pool)
	{
		if (Pool.Num() < 2)
		{
			return TArray<FString>();
		}
		TArray<FString> Options;
		for (int32 Index = 0; Index < FMath::Min(Pool.Num(), MaxOptions); ++Index)
		{
			Options.Add(Pool[Index]);
		}
		return Options;
	}

	int32 PickWinner(const TArray<int32>& Counts)
	{
		int32 Best = Counts.IsEmpty() ? INDEX_NONE : 0;
		for (int32 Index = 1; Index < Counts.Num(); ++Index)
		{
			if (Counts[Index] > Counts[Best])
			{
				Best = Index;
			}
		}
		return Best;
	}

	TArray<int32> CountVotes(const TArray<int32>& ChosenIndices, int32 NumOptions)
	{
		TArray<int32> Counts;
		Counts.Init(0, FMath::Max(NumOptions, 0));
		for (const int32 Chosen : ChosenIndices)
		{
			if (Counts.IsValidIndex(Chosen))
			{
				++Counts[Chosen];
			}
		}
		return Counts;
	}
}
