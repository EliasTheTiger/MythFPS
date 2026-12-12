#pragma once

#include "CoreMinimal.h"

class AActor;
class AController;
class UDamageType;
struct FHitResult;

struct FMythHitOutcome
{
	bool bHitDamageable = false;
	bool bWeakPoint = false;
	bool bHeadshot = false;
	bool bKilled = false;
	float DamageDealt = 0.f;
};

namespace MythCombat
{
	/**
	 * Applies point damage to whatever the hit result touched, handling weak points,
	 * physics impulses and hit feedback for the instigating player.
	 */
	MYTHFPS_API FMythHitOutcome DealPointDamage(
		AActor* DamageCauser,
		AController* InstigatorController,
		const FHitResult& Hit,
		const FVector& ShotDirection,
		float BaseDamage,
		float WeakPointMultiplier,
		TSubclassOf<UDamageType> DamageType,
		float Impulse);

	/** True if the component is tagged as a glowing weak point. */
	MYTHFPS_API bool IsWeakPoint(const UPrimitiveComponent* Component);

	/** True if the component is an enemy's head hitbox. */
	MYTHFPS_API bool IsHead(const UPrimitiveComponent* Component);
}
