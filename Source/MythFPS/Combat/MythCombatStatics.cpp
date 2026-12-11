#include "Combat/MythCombatStatics.h"
#include "Combat/MythHealthComponent.h"
#include "Core/MythTypes.h"
#include "Player/MythCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Controller.h"

bool MythCombat::IsWeakPoint(const UPrimitiveComponent* Component)
{
	return Component && Component->ComponentHasTag(MythTags::WeakPoint);
}

FMythHitOutcome MythCombat::DealPointDamage(
	AActor* DamageCauser,
	AController* InstigatorController,
	const FHitResult& Hit,
	const FVector& ShotDirection,
	float BaseDamage,
	float WeakPointMultiplier,
	TSubclassOf<UDamageType> DamageType,
	float Impulse)
{
	FMythHitOutcome Outcome;
	AActor* HitActor = Hit.GetActor();
	if (!HitActor)
	{
		return Outcome;
	}

	UPrimitiveComponent* HitComponent = Hit.GetComponent();
	Outcome.bWeakPoint = IsWeakPoint(HitComponent);
	const float FinalDamage = BaseDamage * (Outcome.bWeakPoint ? WeakPointMultiplier : 1.f);

	UMythHealthComponent* Health = HitActor->FindComponentByClass<UMythHealthComponent>();
	const bool bWasAlive = Health && !Health->IsDead();

	Outcome.DamageDealt = UGameplayStatics::ApplyPointDamage(HitActor, FinalDamage, ShotDirection, Hit, InstigatorController, DamageCauser, DamageType);
	Outcome.bHitDamageable = Health != nullptr && bWasAlive;
	Outcome.bKilled = bWasAlive && Health->IsDead();

	if (HitComponent && HitComponent->IsSimulatingPhysics() && Impulse > 0.f)
	{
		HitComponent->AddImpulseAtLocation(ShotDirection.GetSafeNormal() * Impulse, Hit.ImpactPoint);
	}

	if (Outcome.bHitDamageable && InstigatorController)
	{
		if (AMythCharacter* Player = Cast<AMythCharacter>(InstigatorController->GetPawn()))
		{
			Player->NotifyDamageDealt(Outcome.bWeakPoint, Outcome.bKilled);
		}
	}
	return Outcome;
}
