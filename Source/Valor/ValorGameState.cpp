#include "ValorGameState.h"

#include "Misc/PackageName.h"
#include "Net/UnrealNetwork.h"
#include "Weapons/ValorWeaponBase.h"
#include "AbilitySystem/ValorAgentTypes.h"

AValorGameState::AValorGameState()
{
	// 상점 총 목록(발로란트 상점 순서: 권총 → 기관단총 → 산탄총 → 소총 → 저격총 → 중화기). 경로에 에셋이 없으면 건너뛴다.
	static const TCHAR* const WeaponBlueprintNames[] =
	{
		TEXT("BP_Classic"), TEXT("BP_Shorty"), TEXT("BP_Frenzy"), TEXT("BP_Ghost"), TEXT("BP_Sheriff"),
		TEXT("BP_STINGER"), TEXT("BP_Spectre"),
		TEXT("BP_BUCKY"), TEXT("BP_JUDGE"),
		TEXT("BP_BULLDOG"), TEXT("BP_GUARDIAN"), TEXT("BP_Phantom"), TEXT("BP_Vandal"),
		TEXT("BP_MARSHALL"), TEXT("BP_OUTLAW"), TEXT("BP_Operator"),
		TEXT("BP_ARES"), TEXT("BP_ODIN"), TEXT("BP_WARDEN")
	};
	for (const TCHAR* BlueprintName : WeaponBlueprintNames)
	{
		ShopWeaponClasses.Add(TSoftClassPtr<AValorWeaponBase>(FSoftObjectPath(FString::Printf(TEXT("/Game/Valor/Gun/%s.%s_C"), BlueprintName, BlueprintName))));
	}

	// 발로란트 실드: 경량 400 = 25, 중형 1000 = 50.
	auto AddShield = [this](const TCHAR* DisplayName, int32 Cost, float Amount)
	{
		FValorShieldOffer& Offer = ShopShields.AddDefaulted_GetRef();
		Offer.DisplayName = DisplayName;
		Offer.Cost = Cost;
		Offer.ShieldAmount = Amount;
	};
	AddShield(TEXT("Light Shield"), 400, 25.0f);
	AddShield(TEXT("Heavy Shield"), 1000, 50.0f);
}

void AValorGameState::BeginPlay()
{
	Super::BeginPlay();

	// 전용 서버도 구매 검증에 목록이 필요하므로 모든 머신에서 만든다.
	BuildShopCatalog();
}

void AValorGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AValorGameState, bUsesRounds);
	DOREPLIFETIME(AValorGameState, AgentRoster);
	DOREPLIFETIME(AValorGameState, bFreezeDuringBuyPhase);
	DOREPLIFETIME(AValorGameState, bBlockFireDuringBuyPhase);
	DOREPLIFETIME(AValorGameState, RoundPhase);
	DOREPLIFETIME(AValorGameState, PhaseEndServerTime);
	DOREPLIFETIME(AValorGameState, LobbyMinPlayers);
	DOREPLIFETIME(AValorGameState, RoundNumber);
	DOREPLIFETIME(AValorGameState, AttackingTeam);
	DOREPLIFETIME(AValorGameState, ScoreA);
	DOREPLIFETIME(AValorGameState, ScoreB);
	DOREPLIFETIME(AValorGameState, LastRoundWinner);
	DOREPLIFETIME(AValorGameState, LastRoundEndReason);
	DOREPLIFETIME(AValorGameState, MatchWinner);
	DOREPLIFETIME(AValorGameState, SurrenderedTeam);
	DOREPLIFETIME(AValorGameState, DisconnectedPlayers);
	DOREPLIFETIME(AValorGameState, MapVoteOptions);
	DOREPLIFETIME(AValorGameState, MapVoteCounts);
	DOREPLIFETIME(AValorGameState, RoundHistory);
	DOREPLIFETIME(AValorGameState, bPracticeRange);
	DOREPLIFETIME(AValorGameState, MatchMvpName);
	DOREPLIFETIME(AValorGameState, TeamMvpName);
}

void AValorGameState::BuildShopCatalog()
{
	ShopWeapons.Reset();
	ShopWeaponClassRefs.Reset();

	for (const TSoftClassPtr<AValorWeaponBase>& SoftClass : ShopWeaponClasses)
	{
		if (SoftClass.IsNull() || !FPackageName::DoesPackageExist(SoftClass.ToSoftObjectPath().GetLongPackageName()))
		{
			continue;
		}

		UClass* WeaponClass = SoftClass.LoadSynchronous();
		const AValorWeaponBase* WeaponDefaults = WeaponClass ? WeaponClass->GetDefaultObject<AValorWeaponBase>() : nullptr;
		if (!WeaponDefaults)
		{
			continue;
		}

		const FValorWeaponConfig& Config = WeaponDefaults->GetWeaponConfig();
		if (Config.Category == EValorWeaponCategory::Sidearm && !bAllowSidearmPurchases)
		{
			continue;
		}

		FValorShopWeaponEntry& Entry = ShopWeapons.AddDefaulted_GetRef();
		Entry.WeaponClass = WeaponClass;
		Entry.DisplayName = Config.DisplayName.IsEmpty() ? WeaponClass->GetName() : Config.DisplayName.ToString();
		Entry.Category = Config.Category;
		Entry.Cost = Config.Cost;
		ShopWeaponClassRefs.Add(WeaponClass);
	}
}

const FValorShopWeaponEntry* AValorGameState::FindShopWeapon(const UClass* WeaponClass) const
{
	return WeaponClass ? ShopWeapons.FindByPredicate([WeaponClass](const FValorShopWeaponEntry& Entry) { return Entry.WeaponClass == WeaponClass; }) : nullptr;
}

void AValorGameState::SetRoundPhase(EValorRoundPhase NewPhase, float DurationSeconds)
{
	if (!HasAuthority())
	{
		return;
	}

	RoundPhase = NewPhase;
	PhaseEndServerTime = DurationSeconds > 0.0f ? static_cast<float>(GetServerWorldTimeSeconds()) + DurationSeconds : 0.0f;
	// GameState는 초당 10번 복제(AInfo 기본)라 단계 전환이 클라에 최대 0.1초 늦게 닿는다. 이동 고정·사격 허용을 클라도 이 값으로 예측하므로
	// 바뀐 틱에 바로 보낸다(늦으면 그 사이 움직임이 서버 보정으로 되돌려진다).
	ForceNetUpdate();
}

void AValorGameState::SetLobbyMinPlayers(int32 NewMinPlayers)
{
	if (HasAuthority())
	{
		LobbyMinPlayers = NewMinPlayers;
		ForceNetUpdate();
	}
}

void AValorGameState::SetRoundNumber(int32 NewRoundNumber, EValorTeam NewAttackingTeam)
{
	if (HasAuthority())
	{
		RoundNumber = NewRoundNumber;
		AttackingTeam = NewAttackingTeam;
		ForceNetUpdate();
	}
}

void AValorGameState::SetTeamScores(int32 NewScoreA, int32 NewScoreB)
{
	if (HasAuthority())
	{
		ScoreA = NewScoreA;
		ScoreB = NewScoreB;
		ForceNetUpdate();
	}
}

void AValorGameState::SetRoundResult(EValorTeam Winner, EValorRoundEndReason Reason)
{
	if (HasAuthority())
	{
		LastRoundWinner = Winner;
		LastRoundEndReason = Reason;
		ForceNetUpdate();
	}
}

void AValorGameState::SetMatchWinner(EValorTeam Winner)
{
	if (HasAuthority())
	{
		MatchWinner = Winner;
		ForceNetUpdate();
	}
}

void AValorGameState::SetSurrenderedTeam(EValorTeam Team)
{
	if (HasAuthority())
	{
		SurrenderedTeam = Team;
		ForceNetUpdate();
	}
}

bool FValorDisconnectedPlayerView::operator==(const FValorDisconnectedPlayerView& Other) const
{
	return PlayerName == Other.PlayerName && Team == Other.Team && AgentClass == Other.AgentClass && Kills == Other.Kills && Deaths == Other.Deaths
		&& Assists == Other.Assists && CombatScore == Other.CombatScore && Credits == Other.Credits && UltimatePoints == Other.UltimatePoints;
}

void AValorGameState::SetDisconnectedPlayers(const TArray<FValorDisconnectedPlayerView>& Players)
{
	if (HasAuthority() && Players != DisconnectedPlayers)
	{
		DisconnectedPlayers = Players;
		ForceNetUpdate();
	}
}

void AValorGameState::SetMapVote(const TArray<FString>& Options, const TArray<int32>& Counts)
{
	if (HasAuthority() && (Options != MapVoteOptions || Counts != MapVoteCounts))
	{
		MapVoteOptions = Options;
		MapVoteCounts = Counts;
		ForceNetUpdate();
	}
}

void AValorGameState::AddRoundRecord(const FValorRoundRecord& Record)
{
	if (HasAuthority())
	{
		RoundHistory.Add(Record);
		ForceNetUpdate();
	}
}

void AValorGameState::SetMatchMvps(const FString& MatchMvp, const FString& TeamMvp)
{
	if (HasAuthority())
	{
		MatchMvpName = MatchMvp;
		TeamMvpName = TeamMvp;
		ForceNetUpdate();
	}
}

void AValorGameState::ClearMatchSummary()
{
	if (HasAuthority())
	{
		RoundHistory.Reset();
		MatchMvpName.Reset();
		TeamMvpName.Reset();
		ForceNetUpdate();
	}
}

EValorTeamSide AValorGameState::GetSideOfTeam(EValorTeam Team) const
{
	if (Team == EValorTeam::None)
	{
		return EValorTeamSide::None;
	}

	return Team == AttackingTeam ? EValorTeamSide::Attack : EValorTeamSide::Defense;
}

int32 AValorGameState::GetTeamScore(EValorTeam Team) const
{
	switch (Team)
	{
	case EValorTeam::TeamA: return ScoreA;
	case EValorTeam::TeamB: return ScoreB;
	default: return 0;
	}
}

float AValorGameState::GetPhaseTimeRemaining() const
{
	if (PhaseEndServerTime <= 0.0f)
	{
		return -1.0f;
	}

	return FMath::Max(0.0f, PhaseEndServerTime - static_cast<float>(GetServerWorldTimeSeconds()));
}

bool AValorGameState::IsWeaponFireAllowed() const
{
	if (!bUsesRounds)
	{
		return true;
	}

	return RoundPhase != EValorRoundPhase::MatchEnd && RoundPhase != EValorRoundPhase::AgentSelect && !(RoundPhase == EValorRoundPhase::BuyPhase && bBlockFireDuringBuyPhase);
}

bool AValorGameState::IsMovementLocked() const
{
	// 요원 선택 중에는 항상 묶는다(선택 창을 보는 시간).
	return bUsesRounds && (RoundPhase == EValorRoundPhase::AgentSelect || (bFreezeDuringBuyPhase && RoundPhase == EValorRoundPhase::BuyPhase));
}

void AValorGameState::BroadcastKill(const FValorKillFeedEntry& Entry)
{
	if (!HasAuthority())
	{
		return;
	}

	MulticastAddKillFeedEntry(Entry);
}

void AValorGameState::MulticastAddKillFeedEntry_Implementation(const FValorKillFeedEntry& Entry)
{
	// 전용 서버는 화면이 없으므로 쌓지 않는다(리슨 호스트는 서버이면서 화면이 있으므로 쌓는다).
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	FKillFeedRecord& Record = KillFeed.AddDefaulted_GetRef();
	Record.Entry = Entry;
	Record.Sequence = ++LastKillFeedSequence;
	Record.WeaponDisplayName = ValorWeaponDisplay::GetDisplayName(Entry.WeaponClass);

	const UWorld* World = GetWorld();
	Record.LocalTime = World ? World->GetTimeSeconds() : 0.0;

	if (KillFeed.Num() > MaxKillFeedEntries)
	{
		KillFeed.RemoveAt(0, KillFeed.Num() - MaxKillFeedEntries);
	}
}
