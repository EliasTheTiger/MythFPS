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

/** Squad roles from the design doc: chaser, shooter, tank. */
UENUM(BlueprintType)
enum class EMythEnemyRole : uint8
{
	Chaser,
	Shooter,
	Tank
};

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
