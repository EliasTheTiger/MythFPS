#pragma once

#include "CoreMinimal.h"
#include "Combat/MythWeapon.h"
#include "MythWeapon_Sling.generated.h"

/**
 * "Пращница Гильдии": automatic lead-shot sling-gun.
 * Alt fire: a heavy shot that ricochets off walls (reach weak points behind cover).
 */
UCLASS()
class MYTHFPS_API AMythWeapon_Sling : public AMythWeapon
{
	GENERATED_BODY()

public:
	AMythWeapon_Sling();

	virtual void AltFire() override;

protected:
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Ricochet") int32 RicochetAmmoCost = 3;
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Ricochet") int32 MaxBounces = 2;
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Ricochet") float RicochetDamageScale = 3.f;
};
