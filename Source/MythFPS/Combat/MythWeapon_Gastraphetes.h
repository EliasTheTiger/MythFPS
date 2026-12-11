#pragma once

#include "CoreMinimal.h"
#include "Combat/MythWeapon.h"
#include "MythWeapon_Gastraphetes.generated.h"

class AMythProjectile;

/**
 * "Гастрафет": heavy crossbow. Precise bolts with high weak-point damage.
 * Alt fire: an ichor-charged bolt that sticks and explodes after 2 seconds.
 */
UCLASS()
class MYTHFPS_API AMythWeapon_Gastraphetes : public AMythWeapon
{
	GENERATED_BODY()

public:
	AMythWeapon_Gastraphetes();

	virtual void AltFire() override;

protected:
	virtual void FireShot() override;

	AMythProjectile* SpawnBolt(bool bExplosive);

	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Bolt") float BoltSpeed = 9000.f;
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Bolt") float BoltGravity = 0.15f;
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Bolt") float ExplosionDamage = 130.f;
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Bolt") float ExplosionRadius = 450.f;
};
