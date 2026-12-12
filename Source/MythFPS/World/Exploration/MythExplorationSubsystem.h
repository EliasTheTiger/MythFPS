#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "MythExplorationSubsystem.generated.h"

class AActor;
class APawn;
class AController;

/** What a compass marker points at. */
UENUM(BlueprintType)
enum class EMythMarkerKind : uint8
{
	Landmark,   // point of interest, altar: shown as "?" until discovered
	Gate,       // Gate of the Weave: always shown
	Lore,       // tablet / fresco: shown when close
	Cache,      // treasury: hidden, only the Spark's resonance hints at it
	Shard       // god shard collectible: hidden, resonance only
};

/** A region of the Woven Lands built in the world (sanctuary, necropolis, grove...). */
struct FMythRegionInfo
{
	FName Id;
	FText DisplayName;
	FText Subtitle;
	FVector Center = FVector::ZeroVector;
	FVector2D HalfExtent = FVector2D(5000.f, 5000.f);
	/** Where the heroine appears when she enters through a gate or respawns here. */
	FTransform Entry;
	FLinearColor Accent = FLinearColor::White;
	/** Falling below this height returns the heroine to the region entry. */
	float KillZ = -2500.f;
	/** Respawn here after death (false for the sanctuary, which has its own spawn). */
	bool bIsCheckpoint = true;

	bool Contains(const FVector& Location) const
	{
		return FMath::Abs(Location.X - Center.X) <= HalfExtent.X && FMath::Abs(Location.Y - Center.Y) <= HalfExtent.Y;
	}
};

struct FMythMapMarker
{
	TWeakObjectPtr<AActor> Actor;
	FVector Location = FVector::ZeroVector;
	EMythMarkerKind Kind = EMythMarkerKind::Landmark;
	FText Label;
	/** Progression key that means "done" (discovered, looted, read). None = never done. */
	FName CompletionKey;
	FName RegionId;
};

struct FMythRegionStats
{
	int32 Landmarks = 0, LandmarksDone = 0;
	int32 Caches = 0, CachesDone = 0;
	int32 Shards = 0, ShardsDone = 0;
	int32 Lore = 0, LoreDone = 0;

	int32 Total() const { return Landmarks + Caches + Shards + Lore; }
	int32 Done() const { return LandmarksDone + CachesDone + ShardsDone + LoreDone; }
};

DECLARE_MULTICAST_DELEGATE_OneParam(FMythRegionEnteredSignature, FName /*RegionId*/);

/**
 * Remembers the region checkpoint across RestartLevel (death reloads the level,
 * which recreates world subsystems).
 */
UCLASS()
class MYTHFPS_API UMythJourneySubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	FName CheckpointRegion;
};

/**
 * Exploration layer of the Woven Lands: knows the regions and every point of
 * interest, tracks which region the heroine is in (banner, checkpoint, first-visit
 * reward, fall rescue), drives gate travel and feeds the compass / region panel
 * of the HUD. Completion state lives in the progression save (used interactables),
 * so it survives death and sessions without a save format change.
 */
UCLASS()
class MYTHFPS_API UMythExplorationSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UMythExplorationSubsystem* Get(const UObject* WorldContextObject);

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// --- Setup ---
	void RegisterRegion(const FMythRegionInfo& Region);
	/** Rebuilds the marker list from the exploration actors present in the world. */
	void RescanWorld();

	// --- Queries ---
	const TArray<FMythRegionInfo>& GetRegions() const { return Regions; }
	const FMythRegionInfo* FindRegion(FName RegionId) const;
	FName FindRegionAt(const FVector& Location) const;
	const FMythRegionInfo* GetCurrentRegion() const { return FindRegion(CurrentRegion); }
	FName GetCurrentRegionId() const { return CurrentRegion; }
	const TArray<FMythMapMarker>& GetMarkers() const { return Markers; }
	bool IsMarkerDone(const FMythMapMarker& Marker) const;
	FMythRegionStats GetRegionStats(FName RegionId) const;
	int32 GetShardsCollected() const;
	int32 GetShardsTotal() const;

	/** 0..1: how strongly the Spark resonates with an unfound cache or shard nearby. */
	float GetResonance() const { return Resonance; }

	// --- Region banner ---
	float GetBannerAlpha() const;
	const FText& GetBannerTitle() const { return BannerTitle; }
	const FText& GetBannerSubtitle() const { return BannerSubtitle; }
	FLinearColor GetBannerColor() const { return BannerColor; }

	// --- Travel and checkpoints ---
	/** Fades out, teleports the pawn and fades back in. */
	void TravelTo(APawn* Pawn, const FTransform& Destination);
	/** Moves the controller's pawn to the checkpoint region entry. Returns true if it did. */
	bool ApplyCheckpoint(AController* Controller);

	/** Called by god shards after pickup: every third shard feeds the Spark. */
	void NotifyShardCollected();

	FMythRegionEnteredSignature OnRegionEntered;

	static constexpr int32 ShardsPerSparkPoint = 3;

private:
	void EnterRegion(FName RegionId, APawn* Pawn);
	void TeleportNow(APawn* Pawn, const FTransform& Destination);

	TArray<FMythRegionInfo> Regions;
	TArray<FMythMapMarker> Markers;
	FName CurrentRegion;
	float Resonance = 0.f;

	FText BannerTitle;
	FText BannerSubtitle;
	FLinearColor BannerColor = FLinearColor::White;
	float BannerStartTime = -100.f;

	bool bTraveling = false;
	bool bScanned = false;
	float NextResonanceUpdate = 0.f;
};
