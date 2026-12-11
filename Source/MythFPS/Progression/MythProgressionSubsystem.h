#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Progression/MythSaveGame.h"
#include "MythProgressionSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FMythProgressionChangedSignature);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FMythToastSignature, const FText&, Message, FLinearColor, Color);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMythCodexSignature, const FMythCodexEntry&, Entry);

/**
 * Owns the heroine's progression on four axes from the design doc:
 * Spark powers (Spark Points), weapons (Ichor at the forge), body (Vitality)
 * and humanity (Divinity). Lives in the GameInstance so it survives death/level reloads,
 * and autosaves to disk.
 */
UCLASS()
class MYTHFPS_API UMythProgressionSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UMythProgressionSubsystem* Get(const UObject* WorldContextObject);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	// --- Queries ---
	UFUNCTION(BlueprintPure, Category = "Progression") int32 GetLevel() const { return Data.Level; }
	UFUNCTION(BlueprintPure, Category = "Progression") int32 GetExperience() const { return Data.Experience; }
	UFUNCTION(BlueprintPure, Category = "Progression") int32 GetExperienceToNextLevel() const;
	UFUNCTION(BlueprintPure, Category = "Progression") int32 GetIchor() const { return Data.Ichor; }
	UFUNCTION(BlueprintPure, Category = "Progression") int32 GetSparkPoints() const { return Data.SparkPoints; }
	UFUNCTION(BlueprintPure, Category = "Progression") float GetDivinity() const { return Data.Divinity; }
	UFUNCTION(BlueprintPure, Category = "Progression") int32 GetUpgradeLevel(EMythUpgrade Upgrade) const;
	UFUNCTION(BlueprintPure, Category = "Progression") int32 GetUpgradeCost(EMythUpgrade Upgrade) const;
	const TArray<FMythCodexEntry>& GetCodex() const { return Data.Codex; }

	static FMythUpgradeInfo GetUpgradeInfo(EMythUpgrade Upgrade);

	/** Returns false and an explanation if the upgrade cannot be bought now. */
	bool CanPurchase(EMythUpgrade Upgrade, FText* OutReason = nullptr) const;

	// --- Mutations ---
	UFUNCTION(BlueprintCallable, Category = "Progression") void AddExperience(int32 Amount);
	UFUNCTION(BlueprintCallable, Category = "Progression") void AddIchor(int32 Amount);
	UFUNCTION(BlueprintCallable, Category = "Progression") void AddSparkPoints(int32 Amount);
	UFUNCTION(BlueprintCallable, Category = "Progression") void AddDivinity(float Amount);
	UFUNCTION(BlueprintCallable, Category = "Progression") bool TryPurchase(EMythUpgrade Upgrade);

	/** Returns true if the entry is new. */
	bool AddCodexEntry(const FMythCodexEntry& Entry);

	bool IsInteractableUsed(FName PersistentId) const;
	void MarkInteractableUsed(FName PersistentId);

	/** Broadcasts a HUD notification. */
	void Toast(const FText& Message, const FLinearColor& Color = FLinearColor::White);

	UFUNCTION(BlueprintCallable, Category = "Progression") void SaveToDisk();
	UFUNCTION(BlueprintCallable, Category = "Progression") void ResetProgress();

	UPROPERTY(BlueprintAssignable) FMythProgressionChangedSignature OnProgressionChanged;
	UPROPERTY(BlueprintAssignable) FMythToastSignature OnToast;
	UPROPERTY(BlueprintAssignable) FMythCodexSignature OnCodexEntryAdded;

private:
	void LoadFromDisk();
	void NormalizeData();
	void NotifyChanged(bool bSave = true);

	UPROPERTY()
	FMythProgressionData Data;

	static const FString SlotName;
};
