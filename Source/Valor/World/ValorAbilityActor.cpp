#include "World/ValorAbilityActor.h"

#include "AbilitySystem/Effects/ValorDamageGameplayEffect.h"
#include "AbilitySystem/ValorGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "ValorCharacter.h"

AValorAbilityActor::AValorAbilityActor()
{
	bReplicates = true;
}

void AValorAbilityActor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AValorAbilityActor, OwnerTeam);
}

void AValorAbilityActor::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	if (HasAuthority())
	{
		OwnerTeam = ValorTeams::GetTeamOf(GetInstigator());
		if (LifetimeSeconds > 0.0f)
		{
			SetLifeSpan(LifetimeSeconds);
		}
	}
}

double AValorAbilityActor::GetSyncedTime() const
{
	const AGameStateBase* GameState = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	return GameState ? GameState->GetServerWorldTimeSeconds() : (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0);
}

bool AValorAbilityActor::IsFriendly(const AValorCharacter& Character) const
{
	return &Character == GetInstigator() || (OwnerTeam != EValorTeam::None && ValorTeams::GetTeamOf(&Character) == OwnerTeam);
}

UStaticMeshComponent* AValorAbilityActor::AddShape(const TCHAR* Name, EValorAbilityShape Shape)
{
	UStaticMeshComponent* Component = CreateDefaultSubobject<UStaticMeshComponent>(Name);
	Component->SetStaticMesh(ValorAbilityVisuals::GetShape(Shape));
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCastShadow(false);
	Component->SetCanEverAffectNavigation(false);
	if (RootComponent)
	{
		Component->SetupAttachment(RootComponent);
	}
	else
	{
		RootComponent = Component;
	}
	return Component;
}

void AValorAbilityActor::DealDamage(AValorCharacter& Victim, float Damage, const FVector& Origin)
{
	// 만든 사람의 ASC로 보낸다(처치 기록·킬피드가 만든 사람에게 간다). 만든 사람이 없으면 맞는 쪽 ASC로.
	AValorCharacter* InstigatorCharacter = Cast<AValorCharacter>(GetInstigator());
	UAbilitySystemComponent* TargetAbilitySystem = Victim.GetAbilitySystemComponent();
	UAbilitySystemComponent* SourceAbilitySystem = InstigatorCharacter && InstigatorCharacter->GetAbilitySystemComponent() ? InstigatorCharacter->GetAbilitySystemComponent() : TargetAbilitySystem;
	if (!HasAuthority() || !Victim.IsAlive() || !SourceAbilitySystem || !TargetAbilitySystem)
	{
		return;
	}

	FGameplayEffectContextHandle Context = SourceAbilitySystem->MakeEffectContext();
	Context.AddInstigator(InstigatorCharacter, this);
	Context.AddOrigin(Origin);
	const FGameplayEffectSpecHandle Spec = SourceAbilitySystem->MakeOutgoingSpec(UValorDamageGameplayEffect::StaticClass(), 1.0f, Context);
	if (Spec.IsValid())
	{
		Spec.Data->SetSetByCallerMagnitude(ValorGameplayTags::SetByCaller_Damage, Damage * (IsFriendly(Victim) ? FriendlyDamageScale : 1.0f));
		SourceAbilitySystem->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), TargetAbilitySystem);
	}
}

void AValorAbilityActor::DestroyAll(UWorld* World)
{
	if (!World)
	{
		return;
	}

	TArray<AValorAbilityActor*> Actors;
	for (TActorIterator<AValorAbilityActor> It(World); It; ++It)
	{
		Actors.Add(*It);
	}
	for (AValorAbilityActor* Actor : Actors)
	{
		Actor->Destroy();
	}
}
