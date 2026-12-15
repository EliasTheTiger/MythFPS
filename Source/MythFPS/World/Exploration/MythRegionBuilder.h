#pragma once

#include "CoreMinimal.h"
#include "World/MythArenaBuilder.h"
#include "AI/MythEncounter.h"
#include "MythRegionBuilder.generated.h"

class AMythZoneGate;
class AMythPointOfInterest;
class AMythLoreTablet;
class AMythTreasury;
class AMythGodShard;
class AMythSecretDoor;
class AMythRuneStone;
class AMythDressingActor;

/**
 * Builds the regions of the Woven Lands beyond the sanctuary, procedurally and
 * from engine primitives (same toolkit as the sanctuary builder):
 *  - "Некрополь Ирсу": Egyptian-Mesopotamian city of the dead with an avenue of
 *    obelisks, a stepped ziggurat with a sealed burial chamber, a scribe's tomb
 *    and the Hall of Judges;
 *  - "Велесово урочище": Slavic-Norse forest with a four-faced idol, a petrified
 *    world tree to climb, a ship burial on a frozen lake and a barrow.
 * Regions float far apart and are linked by Gates of the Weave (two in the
 * sanctuary, two in each region). Each holds landmarks, lore, caches, god shards
 * and secrets (rune puzzle, pressure plate, cracked walls); patrols spawn on the
 * first visit of the session, ambushes wake on story beats.
 */
UCLASS()
class MYTHFPS_API AMythRegionBuilder : public AMythArenaBuilder
{
	GENERATED_BODY()

public:
	void BuildRegions();

	static const FName SanctuaryId;
	static const FName NecropolisId;
	static const FName GroveId;

	static FVector NecropolisOrigin() { return FVector(0.f, -120000.f, 0.f); }
	static FVector GroveOrigin() { return FVector(0.f, 120000.f, 0.f); }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	void RegisterRegions();
	void BuildSanctuaryGates();
	void BuildNecropolis();
	void BuildGrove();
	/** Scattered props, ruins, ground patches, decals and breakables of each region (after EndRegion). */
	void DressNecropolis();
	void DressGrove();

	// --- Region toolkit ---
	void BeginRegion();
	/** Applies a draw distance to every mesh made since BeginRegion (regions are far apart). */
	void EndRegion(float CullDistance);
	void BuildPlateau(const FVector& Origin, const FVector2D& Half, const FLinearColor& GroundColor, const FLinearColor& WallColor, int32 Seed);
	void AddObelisk(const FVector& Base, float Height, const FLinearColor& Color);
	/**
	 * Non-colliding architectural detail (courses, cornices, bands, mouldings): an instance on
	 * RegionDressing (basic shape, SizeCm for its 100 cm unit), or a plain component without it.
	 */
	void AddDetail(UStaticMesh* Mesh, const FVector& Center, const FVector& SizeCm, const FRotator& Rotation, EMythSurface Surface, const FLinearColor& Color, bool bCastShadow = true, float CullDistance = 20000.f);
	/** Invisible blocking box: keeps a gameplay footprint while the look is made of instanced details. */
	void AddCollider(const FVector& Center, const FVector& SizeCm, const FRotator& Rotation = FRotator::ZeroRotator);
	/** Base course and stepped crown along a wall made with AddWallWithDoor (same From, To, DoorWidth). */
	void AddWallCourses(const FVector& From, const FVector& To, float Height, float Thickness, float DoorWidth, const FLinearColor& Color, bool bCrown = true);
	/** Egyptian gate pylon: battered tower with corner rolls, a torus roll and a cavetto cornice. */
	void AddPylon(const FVector& Base, float Yaw, float Width, float Depth, float Height, const FLinearColor& Color);
	void AddStepPyramid(const FVector& Base, float HalfSize, float TierHeight, int32 Tiers, const FLinearColor& Color, bool bCollision);
	void AddRoom(const FVector& Min, const FVector& Max, float Height, float Thickness, int32 DoorSide, float DoorWidth, const FLinearColor& Color, bool bRoof);
	void AddBrazier(const FVector& Base, const FLinearColor& FireColor);
	void AddTree(const FVector& Base, FRandomStream& Random, bool bSpruce);

	AMythZoneGate* SpawnGate(const FVector& Location, float Yaw, FName Id, const FText& DestinationName, const FTransform& Destination, FName RequiredEvent, FName RequiredKey, const FText& LockedHint, const FLinearColor& Color);
	AMythPointOfInterest* SpawnLandmark(const FVector& Location, FName Id, const FText& Name, const FMythCodexEntry& Entry, const FLinearColor& Color, float Radius = 700.f);
	AMythLoreTablet* SpawnLore(const FVector& Location, float Yaw, FName Id, const FText& ObjectName, const FText& Action, const FMythCodexEntry& Entry);
	AMythTreasury* SpawnCache(const FVector& Location, float Yaw, FName Id, int32 Ichor);
	AMythGodShard* SpawnShard(const FVector& Location, FName Id);
	AMythSecretDoor* SpawnSecretDoor(const FVector& Location, float Yaw, FName Id, const FVector& Size, EMythSurface Surface, const FLinearColor& Color, FName Event);
	AMythRuneStone* SpawnRune(const FVector& Location, float Yaw, const FLinearColor& Color);
	void SpawnCrackedWall(const FVector& Center, float Yaw, FName Id, const FVector& Size, const FLinearColor& Color);
	void SpawnPressurePlate(const FVector& Location, AMythSecretDoor* Door, const FVector2D& Size, const FText& Message);

	/** Patrol spawned the first time the heroine enters the region this session. */
	void AddPatrol(FName RegionId, EMythEnemyRole InRole, const FVector& Location, float Yaw);
	/** Wave that bursts out of the ground on an objective event. */
	void AddAmbush(FName EventId, const TArray<FMythEncounterSpawn>& Spawns);
	static FMythEncounterSpawn MakeSpawn(EMythEnemyRole Role, const FVector& Location, float Yaw);

	void HandleRegionEntered(FName RegionId);

	TMap<FName, TArray<FMythEncounterSpawn>> PendingPatrols;
	TSet<FName> SpawnedPatrols;
	FDelegateHandle RegionEnteredHandle;
	int32 RegionMeshStart = 0;
	/** Instanced rocks, rubble and props of the region being built (spawned by BuildPlateau). */
	TWeakObjectPtr<AMythDressingActor> RegionDressing;
	bool bRegionsBuilt = false;
};
