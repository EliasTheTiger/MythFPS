#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Progression/MythSaveGame.h"
#include "Progression/MythProgressionCatalog.h"
#include "MythProgressionSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FMythProgressionChangedSignature);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FMythToastSignature, const FText&, Message, FLinearColor, Color);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMythCodexSignature, const FMythCodexEntry&, Entry);

/** What the load menu shows for one save slot. */
struct FMythSlotSummary
{
	bool bExists = false;
	bool bActive = false;
	int32 Level = 1;
	float Divinity = 0.f;
	float PlayTimeSeconds = 0.f;
	int32 SkillsLearned = 0;
	int32 RelicsFound = 0;
	FDateTime SavedAt;
	FText LocationName;
};

/**
 * Owns the heroine's progression from the design doc:
 * - experience and levels (Spark Points, celestial bronze);
 * - the Spark skill tree, one branch per pantheon, with keystones gated by Divinity;
 * - the forge: weapon levels (ichor) and weapon mods (ichor + bronze);
 * - relics worn in a limited number of slots;
 * - Divinity, the humanity axis.
 * Lives in the GameInstance so it survives death and level reloads, autosaves to the
 * active save slot (three slots) and aggregates every bonus into one stat block for the player.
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
	UFUNCTION(BlueprintPure, Category = "Progression") int32 GetBronze() const { return Data.Bronze; }
	UFUNCTION(BlueprintPure, Category = "Progression") float GetDivinity() const { return Data.Divinity; }
	UFUNCTION(BlueprintPure, Category = "Progression") int32 GetUpgradeLevel(EMythUpgrade Upgrade) const;
	UFUNCTION(BlueprintPure, Category = "Progression") int32 GetUpgradeCost(EMythUpgrade Upgrade) const;
	const TArray<FMythCodexEntry>& GetCodex() const { return Data.Codex; }
	const FMythProgressionData& GetData() const { return Data; }

	static FMythUpgradeInfo GetUpgradeInfo(EMythUpgrade Upgrade);

	/** Returns false and an explanation if the upgrade cannot be bought now. */
	bool CanPurchase(EMythUpgrade Upgrade, FText* OutReason = nullptr) const;

	// --- Aggregated bonuses (skills + relics; weapon mods only in GetWeaponStats) ---
	const FMythStatBlock& GetTotalStats() const { return CachedStats; }
	/** Global bonuses plus the mods fitted on that weapon. */
	FMythStatBlock GetWeaponStats(EMythWeaponKind Weapon) const;

	// --- Spark skill tree ---
	int32 GetSkillRank(FName SkillId) const;
	int32 GetBranchPoints(EMythPantheon Pantheon) const;
	int32 GetSpentSkillPoints() const;
	bool CanBuySkill(FName SkillId, FText* OutReason = nullptr) const;
	bool TryBuySkill(FName SkillId);
	/** "Перековка Искры": refunds every Spark Point spent in the tree for ichor. Divinity stays. */
	int32 GetRespecCost() const;
	bool CanRespec(FText* OutReason = nullptr) const;
	bool TryRespec();

	// --- Forge: weapon mods ---
	bool IsWeaponModOwned(FName ModId) const { return Data.OwnedWeaponMods.Contains(ModId); }
	bool IsWeaponModFitted(FName ModId) const { return Data.FittedWeaponMods.Contains(ModId); }
	int32 GetForgeLevel(EMythWeaponKind Weapon) const;
	bool CanBuyWeaponMod(FName ModId, FText* OutReason = nullptr) const;
	/** Buys the mod, or fits an owned alternative of its group. */
	bool TryBuyOrFitWeaponMod(FName ModId);

	// --- Relics ---
	bool IsRelicOwned(FName RelicId) const { return Data.OwnedRelics.Contains(RelicId); }
	bool IsRelicEquipped(FName RelicId) const { return Data.EquippedRelics.Contains(RelicId); }
	int32 GetRelicSlots() const;
	/** Equips into a free slot or takes the relic off. */
	bool TryToggleRelic(FName RelicId);
	/** Returns true if the relic is new. */
	bool AddRelic(FName RelicId);
	/** Grants a random relic the heroine does not own yet. Returns false if she has them all. */
	bool GrantRandomRelic();

	// --- Mutations ---
	UFUNCTION(BlueprintCallable, Category = "Progression") void AddExperience(int32 Amount);
	UFUNCTION(BlueprintCallable, Category = "Progression") void AddIchor(int32 Amount);
	UFUNCTION(BlueprintCallable, Category = "Progression") void AddSparkPoints(int32 Amount);
	UFUNCTION(BlueprintCallable, Category = "Progression") void AddBronze(int32 Amount);
	UFUNCTION(BlueprintCallable, Category = "Progression") void AddDivinity(float Amount);
	UFUNCTION(BlueprintCallable, Category = "Progression") bool TryPurchase(EMythUpgrade Upgrade);

	/** Kill credited to the heroine: chronicle stats and relic / bronze drops. */
	void RegisterKill();
	void RegisterDeath();
	/** Accumulates play time; saved with the next autosave. */
	void AddPlayTime(float Seconds) { Data.PlayTimeSeconds += FMath::Max(0.f, Seconds); }
	void SetLocationName(const FText& Location) { Data.LocationName = Location; }

	/** Returns true if the entry is new. */
	bool AddCodexEntry(const FMythCodexEntry& Entry);

	bool IsInteractableUsed(FName PersistentId) const;
	void MarkInteractableUsed(FName PersistentId);

	/** Broadcasts a HUD notification. */
	void Toast(const FText& Message, const FLinearColor& Color = FLinearColor::White);

	// --- Save slots ---
	static constexpr int32 NumSlots = 3;
	int32 GetActiveSlot() const { return ActiveSlot; }
	FMythSlotSummary GetSlotSummary(int32 Slot) const;
	bool HasAnySave() const;
	/** Writes the current progress to a slot and makes it the active one. */
	void SaveToSlot(int32 Slot);
	/** Replaces the progress with the slot's. The caller reloads the level. */
	bool LoadSlot(int32 Slot);
	/** Fresh progress in the given slot (overwrites it). The caller reloads the level. */
	void StartNewGame(int32 Slot);
	/** Deletes a slot that is not the active one. */
	bool DeleteSlot(int32 Slot);

	/** Autosave into the active slot. */
	UFUNCTION(BlueprintCallable, Category = "Progression") void SaveToDisk();
	UFUNCTION(BlueprintCallable, Category = "Progression") void ResetProgress();

	/** The title screen shows once per launch and when the player quits to it. */
	bool IsMainMenuPending() const { return bMainMenuPending; }
	void SetMainMenuPending(bool bPending) { bMainMenuPending = bPending; }

	UPROPERTY(BlueprintAssignable) FMythProgressionChangedSignature OnProgressionChanged;
	UPROPERTY(BlueprintAssignable) FMythToastSignature OnToast;
	UPROPERTY(BlueprintAssignable) FMythCodexSignature OnCodexEntryAdded;

private:
	void LoadFromDisk();
	void NormalizeData();
	void RecalculateStats();
	void NotifyChanged(bool bSave = true);
	/** Divinity change with the gain multiplier and threshold warnings. */
	void ApplyDivinityDelta(float Amount);
	void TrimEquippedRelics();
	void OnLevelReached(int32 NewLevel);

	static FString GetSlotName(int32 Slot);

	UPROPERTY()
	FMythProgressionData Data;

	FMythStatBlock CachedStats;
	int32 ActiveSlot = 1;
	/** The active slot is described from memory; the others are read from disk once and cached. */
	bool bActiveSlotOnDisk = false;
	FDateTime ActiveSavedAt;
	mutable TMap<int32, FMythSlotSummary> SlotSummaryCache;
	bool bMainMenuPending = true;

	static const FString LegacySlotName;
};
