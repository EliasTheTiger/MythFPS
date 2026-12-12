#pragma once

#include "CoreMinimal.h"
#include "MythTypes.generated.h"

/** Trace channel used by hitscan weapons (configured in DefaultEngine.ini). */
#define ECC_MythWeapon ECC_GameTraceChannel1
/** Object channel used by projectiles (configured in DefaultEngine.ini). */
#define ECC_MythProjectile ECC_GameTraceChannel2

MYTHFPS_API DECLARE_LOG_CATEGORY_EXTERN(LogMyth, Log, All);

namespace MythTags
{
	/** Component tag for glowing weak points ("светящиеся узлы"). */
	inline const FName WeakPoint(TEXT("WeakPoint"));
	/** Component tag for head hitboxes: headshots deal extra damage and poise damage. */
	inline const FName Head(TEXT("Head"));
}

/** Upgrades that can be bought in the progression menu. */
UENUM(BlueprintType)
enum class EMythUpgrade : uint8
{
	SlingForge,
	CrossbowForge,
	ForgeHeat,
	Vitality,
	Count UMETA(Hidden)
};

/** What a progression upgrade is paid with. */
UENUM(BlueprintType)
enum class EMythCurrency : uint8
{
	Ichor,
	SparkPoints
};

/**
 * Squad roles from the design doc. The first three are the slice's base archetypes;
 * the rest come from the other pantheons of the Woven Lands (see AI/MythBestiary.h).
 */
UENUM(BlueprintType)
enum class EMythEnemyRole : uint8
{
	Chaser,
	Shooter,
	Tank,
	Flyer,        // Greek: ash harpy, dives from the air
	Caster,       // Egyptian: scarab priest, lobbing artillery and sand-stepping away
	Summoner,     // Slavic: navka witch, raises the restless dead
	Shieldbearer, // Norse: draugr with a tower shield, must be flanked or broken
	Boss          // multi-phase bosses (their own classes)
};

namespace MythRoles
{
	/** Roles that compete for the director's ranged attack tokens. */
	inline bool IsRanged(EMythEnemyRole Role)
	{
		return Role == EMythEnemyRole::Shooter || Role == EMythEnemyRole::Caster || Role == EMythEnemyRole::Summoner;
	}
}

USTRUCT(BlueprintType)
struct FMythCodexEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Codex")
	FName Id;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Codex")
	FText Title;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Codex", meta = (MultiLine = true))
	FText Body;
};

USTRUCT(BlueprintType)
struct FMythUpgradeInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Upgrade")
	FText Name;

	UPROPERTY(BlueprintReadOnly, Category = "Upgrade")
	FText Description;

	UPROPERTY(BlueprintReadOnly, Category = "Upgrade")
	int32 MaxLevel = 3;

	UPROPERTY(BlueprintReadOnly, Category = "Upgrade")
	EMythCurrency Currency = EMythCurrency::Ichor;

	UPROPERTY(BlueprintReadOnly, Category = "Upgrade")
	int32 BaseCost = 50;

	UPROPERTY(BlueprintReadOnly, Category = "Upgrade")
	int32 CostPerLevel = 50;
};
