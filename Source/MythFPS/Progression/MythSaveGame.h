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

	/** 0..100. High Divinity = stronger powers, less humanity. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Progression") float Divinity = 0.f;

	/** Indexed by EMythUpgrade. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Progression") TArray<int32> UpgradeLevels;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Progression") TArray<FMythCodexEntry> Codex;

	/** Single-use world objects already used (altars, treasuries...). */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Progression") TArray<FName> UsedInteractables;
};

UCLASS()
class MYTHFPS_API UMythSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY(SaveGame)
	int32 SaveVersion = 1;

	UPROPERTY(SaveGame)
	FMythProgressionData Data;
};
