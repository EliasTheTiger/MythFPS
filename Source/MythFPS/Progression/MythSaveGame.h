#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Core/MythTypes.h"
#include "MythSaveGame.generated.h"

/** Everything the heroine keeps between deaths and sessions ("Летопись" state). */
USTRUCT(BlueprintType)
struct FMythProgressionData
{
	GENERATED_BODY()

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Progression") int32 Level = 1;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Progression") int32 Experience = 0;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Progression") int32 Ichor = 0;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Progression") int32 SparkPoints = 0;

	/** Celestial bronze shards: rare forge currency for advanced weapon mods. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Progression") int32 Bronze = 0;

	/** 0..100. High Divinity = stronger powers, less humanity. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Progression") float Divinity = 0.f;

	/** Indexed by EMythUpgrade (forge levels and the core Spark upgrades). */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Progression") TArray<int32> UpgradeLevels;

	/** Spark skill tree: node id -> rank. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Progression") TMap<FName, int32> SkillRanks;

	/** Weapon mods bought at the forge, and those currently fitted (alternatives in a group swap freely). */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Progression") TArray<FName> OwnedWeaponMods;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Progression") TArray<FName> FittedWeaponMods;

	/** Relics found and the ones worn in relic slots. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Progression") TArray<FName> OwnedRelics;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Progression") TArray<FName> EquippedRelics;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Progression") TArray<FMythCodexEntry> Codex;

	/** Single-use world objects already used (altars, treasuries...). */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Progression") TArray<FName> UsedInteractables;

	// --- Chronicle statistics (shown on save slots and the summary screen) ---
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Progression") float PlayTimeSeconds = 0.f;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Progression") int32 TotalKills = 0;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Progression") int32 Deaths = 0;
	/** Display name of the place the save was made in. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Progression") FText LocationName;
};

UCLASS()
class MYTHFPS_API UMythSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	/** 1 = vertical slice; 2 = skill tree, mods, relics, slots. */
	UPROPERTY(SaveGame)
	int32 SaveVersion = 2;

	/** When the slot was last written (local time), shown in the load menu. */
	UPROPERTY(SaveGame)
	FDateTime SavedAt;

	UPROPERTY(SaveGame)
	FMythProgressionData Data;
};
