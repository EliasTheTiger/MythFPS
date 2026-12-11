#include "AI/MythCombatDirector.h"
#include "Combat/MythHealthComponent.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"

UMythCombatDirector* UMythCombatDirector::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UMythCombatDirector>() : nullptr;
}

void UMythCombatDirector::Cleanup()
{
	for (auto It = TokenHolders.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
}

bool UMythCombatDirector::IsPlayerStruggling() const
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	const UMythHealthComponent* Health = Player ? Player->FindComponentByClass<UMythHealthComponent>() : nullptr;
	return Health && Health->GetHealthFraction() < LowHealthThreshold;
}

bool UMythCombatDirector::RequestAttackToken(AActor* Requester, EMythEnemyRole Role)
{
	if (!Requester)
	{
		return false;
	}
	Cleanup();
	if (TokenHolders.Contains(TWeakObjectPtr<AActor>(Requester)))
	{
		return true;
	}

	const bool bRanged = Role == EMythEnemyRole::Shooter;
	int32 Count = 0;
	for (const TPair<TWeakObjectPtr<AActor>, EMythEnemyRole>& Pair : TokenHolders)
	{
		if ((Pair.Value == EMythEnemyRole::Shooter) == bRanged)
		{
			++Count;
		}
	}

	int32 Limit = bRanged ? MaxRangedAttackers : MaxMeleeAttackers;
	if (IsPlayerStruggling())
	{
		Limit = FMath::Max(1, Limit - 1);
	}
	if (Count >= Limit)
	{
		return false;
	}
	TokenHolders.Add(TWeakObjectPtr<AActor>(Requester), Role);
	return true;
}

void UMythCombatDirector::ReleaseAttackToken(AActor* Holder)
{
	TokenHolders.Remove(TWeakObjectPtr<AActor>(Holder));
}

bool UMythCombatDirector::HasToken(const AActor* Holder) const
{
	return TokenHolders.Contains(TWeakObjectPtr<AActor>(const_cast<AActor*>(Holder)));
}

float UMythCombatDirector::GetIntensity() const
{
	const int32 Max = FMath::Max(1, MaxMeleeAttackers + MaxRangedAttackers);
	return FMath::Clamp(static_cast<float>(TokenHolders.Num()) / Max, 0.f, 1.f);
}
