#pragma once

#include "CoreMinimal.h"
#include "Combat/MythWeapon.h"
#include "MythWeapon_Blunderbuss.generated.h"

/**
 * "Громовой раструб": a Guild blunderbuss with a flared bronze mouth. A wide fan of
 * bronze shot: devastating up close (a full load shoves the target back), weak at range.
 * Alt fire "Громовой выдох": a point-blank thunderclap that throws enemies and loose
 * objects away, wears down poise and swats enemy projectiles out of the air.
 */
UCLASS()
class MYTHFPS_API AMythWeapon_Blunderbuss : public AMythWeapon
{
	GENERATED_BODY()

public:
	AMythWeapon_Blunderbuss();

	virtual void AltFire() override;

protected:
	virtual void BeginPlay() override;
	virtual void FireShot() override;

	/** Pellets lose damage between these distances (down to FalloffMinScale). */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Shot") float FalloffStart = 700.f;
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Shot") float FalloffEnd = 2200.f;
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Shot") float FalloffMinScale = 0.3f;
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Shot") float PointBlankRange = 550.f;
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Shot") float PointBlankShove = 750.f;

	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Thunderclap") int32 ThunderclapAmmoCost = 2;
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Thunderclap") float ThunderclapRange = 600.f;
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Thunderclap") float ThunderclapHalfAngleDegrees = 50.f;
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Thunderclap") float ThunderclapDamage = 30.f;
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Thunderclap") float ThunderclapPoise = 45.f;
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Thunderclap") float ThunderclapPush = 1500.f;
};
