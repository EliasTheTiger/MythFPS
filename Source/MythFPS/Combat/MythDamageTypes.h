#pragma once

#include "CoreMinimal.h"
#include "GameFramework/DamageType.h"
#include "MythDamageTypes.generated.h"

/** Bullets, bolts, blades, claws. */
UCLASS()
class MYTHFPS_API UMythDamageType_Physical : public UDamageType
{
	GENERATED_BODY()
};

/** Fire of the Spark ("Кузнечный жар") and burning. Melts bronze seals. */
UCLASS()
class MYTHFPS_API UMythDamageType_Fire : public UDamageType
{
	GENERATED_BODY()
};

/** Ichor explosions. */
UCLASS()
class MYTHFPS_API UMythDamageType_Explosive : public UDamageType
{
	GENERATED_BODY()

public:
	UMythDamageType_Explosive()
	{
		bCausedByWorld = false;
		DamageImpulse = 1200.f;
		bRadialDamageVelChange = true;
	}
};
