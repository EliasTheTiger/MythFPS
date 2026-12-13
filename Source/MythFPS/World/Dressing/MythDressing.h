#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/MythVisuals.h"
#include "MythDressing.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class UStaticMesh;

/** One kind of scattered prop: a Poly Haven mesh, or a generated / primitive fallback. */
struct MYTHFPS_API FMythScatterEntry
{
	/** Poly Haven prop id (MythVisuals::PropMesh). NAME_None = use the fallback directly. */
	FName PropId;
	/** Generated mesh (MythVisuals::ArtMesh, e.g. SM_Rock2) when the prop is not installed. NAME_None = skip the entry. */
	FName FallbackArt;
	EMythSurface FallbackSurface = EMythSurface::Rock;
	FLinearColor FallbackColor = FLinearColor(0.3f, 0.28f, 0.25f);
	/** Extra scale applied to the fallback mesh (generated rocks are ~1 m). */
	float FallbackScale = 1.f;
	/** Instances per 10 x 10 m. */
	float Density = 1.f;
	FVector2D Scale = FVector2D(0.8f, 1.2f);
	/** Instances per clump (min, max) and the clump radius in cm. */
	FIntPoint Clump = FIntPoint(1, 1);
	float ClumpRadius = 150.f;
	/** Sinks the prop into the ground (cm, at scale 1). */
	float Sink = 3.f;
	/** Random tilt in degrees on top of the slope. */
	float MaxTilt = 4.f;
	/** Radius kept free around exclusions (cm, at scale 1). */
	float Footprint = 50.f;
	float CullDistance = 9000.f;
	int32 MaxCount = 200;
	bool bCollision = false;
	bool bAlignToSlope = true;
	bool bCastShadow = true;
	/** Counts toward the big Nanite rock budget. */
	bool bBigRock = false;

	FMythScatterEntry() = default;
	FMythScatterEntry(FName InPropId, FName InFallbackArt, float InDensity, const FVector2D& InScale)
		: PropId(InPropId), FallbackArt(InFallbackArt), Density(InDensity), Scale(InScale) {}

	FMythScatterEntry& Fallback(EMythSurface Surface, const FLinearColor& Color, float InScale = 1.f) { FallbackSurface = Surface; FallbackColor = Color; FallbackScale = InScale; return *this; }
	FMythScatterEntry& Clumps(int32 Min, int32 Max, float Radius) { Clump = FIntPoint(Min, Max); ClumpRadius = Radius; return *this; }
	FMythScatterEntry& Solid(bool bInCollision = true) { bCollision = bInCollision; return *this; }
	FMythScatterEntry& Cull(float Distance) { CullDistance = Distance; return *this; }
	FMythScatterEntry& Shadow(bool bCast) { bCastShadow = bCast; return *this; }
	FMythScatterEntry& Limit(int32 InMax) { MaxCount = InMax; return *this; }
	FMythScatterEntry& Foot(float Radius) { Footprint = Radius; return *this; }
	FMythScatterEntry& Tilt(float Degrees) { MaxTilt = Degrees; return *this; }
	FMythScatterEntry& SinkCm(float Cm) { Sink = Cm; return *this; }
	FMythScatterEntry& Big() { bBigRock = true; return *this; }
};

/** A capsule (segment + radius) kept clear of props: paths, doors, spawn points. */
struct MYTHFPS_API FMythScatterExclusion
{
	FVector2D A = FVector2D::ZeroVector;
	FVector2D B = FVector2D::ZeroVector;
	float Radius = 0.f;
};

/** Everything one Scatter call places, and where it must not. */
struct MYTHFPS_API FMythScatterSet
{
	TArray<FMythScatterEntry> Entries;
	TArray<FBox2D> ExcludeBoxes;
	TArray<FMythScatterExclusion> ExcludeCapsules;
	/** A ground hit higher than GroundZ + this is a wall, roof or platform: skipped. */
	float MaxStepUp = 80.f;
	/** Steeper ground (normal Z below this) is skipped. */
	float MinNormalZ = 0.6f;
	/** Hard cap for the whole call (the region budget is ~1500). */
	int32 MaxInstances = 1100;
	/** Cap for instances flagged bBigRock (Nanite rocks: < 40 per region). */
	int32 MaxBigRocks = 30;

	FMythScatterSet& Add(const FMythScatterEntry& Entry) { Entries.Add(Entry); return *this; }
	FMythScatterSet& ExcludeBox(const FVector2D& Center, const FVector2D& HalfSize) { ExcludeBoxes.Add(FBox2D(Center - HalfSize, Center + HalfSize)); return *this; }
	FMythScatterSet& ExcludeCircle(const FVector2D& Center, float Radius) { ExcludeCapsules.Add({ Center, Center, Radius }); return *this; }
	FMythScatterSet& ExcludeSegment(const FVector2D& A, const FVector2D& B, float Radius) { ExcludeCapsules.Add({ A, B, Radius }); return *this; }
	bool IsExcluded(const FVector2D& Point, float Margin) const;
};

/**
 * Owner of the dressing of one area: one hierarchical instanced mesh per (mesh, look),
 * with draw distances and per-entry collision. No tick. Shots on its solid rocks leave chips.
 */
UCLASS(NotPlaceable)
class MYTHFPS_API AMythDressingActor : public AActor
{
	GENERATED_BODY()

public:
	AMythDressingActor();

	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	/**
	 * Adds one instance (world transform). Material: the mesh's own when bPaint is false
	 * (Poly Haven props), else MythVisuals::Paint(Surface, Color) on the shared component.
	 */
	void AddInstance(UStaticMesh* Mesh, const FTransform& WorldTransform, bool bPaint, EMythSurface Surface, const FLinearColor& Color,
		bool bCollision, float CullDistance, bool bCastShadow);

	int32 GetInstanceCount() const { return InstanceCount; }
	int32 BigRocks = 0;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Dressing")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> Batches;

	int32 InstanceCount = 0;
	double LastChipTime = -10.0;
};

/**
 * Deterministic set dressing for the code-built regions: scattered rocks, shrubs,
 * ferns, stumps, branches and moss (Poly Haven CC0 props when installed, generated
 * rocks otherwise), ruin helpers (rubble at column bases, toppled drums, broken
 * pediment pieces) and decal sprinkling (moss, dirt, ichor stains, scorch).
 */
namespace MythDressing
{
	/** Spawns an empty dressing owner centred on Location. */
	MYTHFPS_API AMythDressingActor* SpawnArea(UWorld* World, const FVector& Location);

	/**
	 * Scatters Set over Area (world XY) at GroundZ: random yaw and scale, slope-aligned via a
	 * downward trace, honouring exclusions. One HISM per mesh on a single owner per call.
	 */
	MYTHFPS_API AMythDressingActor* Scatter(UWorld* World, const FBox2D& Area, float GroundZ, FRandomStream& Random, const FMythScatterSet& Set);
	/** Same, adding to an existing owner (nullptr = spawn one). */
	MYTHFPS_API AMythDressingActor* ScatterInto(AMythDressingActor* Owner, UWorld* World, const FBox2D& Area, float GroundZ, FRandomStream& Random, const FMythScatterSet& Set);

	// --- Presets (entries only: the caller adds the exclusions) ---
	MYTHFPS_API FMythScatterSet SanctuaryGround();
	MYTHFPS_API FMythScatterSet NecropolisSand();
	MYTHFPS_API FMythScatterSet GroveFloor();

	// --- Ruins ---
	/** Heap of chipped blocks and stones (e.g. at a column base). */
	MYTHFPS_API void AddRubblePile(AMythDressingActor* Owner, const FVector& Center, float Radius, int32 Count, FRandomStream& Random, EMythSurface Surface, const FLinearColor& Color, bool bAllowCollision = true);
	/** Column drums lying in a row as they fell (Yaw = direction of the fall). */
	MYTHFPS_API void AddToppledDrums(AMythDressingActor* Owner, const FVector& Base, float Yaw, float DrumRadius, int32 Drums, FRandomStream& Random, const FLinearColor& Color);
	/** Broken entablature and pediment beams, half buried. */
	MYTHFPS_API void AddPedimentPieces(AMythDressingActor* Owner, const FVector& Center, float Yaw, FRandomStream& Random, const FLinearColor& Color);
	/** Loose flagstones / cobbles along a road (thin tilted slabs). */
	MYTHFPS_API void AddSlabs(AMythDressingActor* Owner, const FVector& From, const FVector& To, float HalfWidth, int32 Count, FRandomStream& Random, EMythSurface Surface, const FLinearColor& Color);

	// --- Decals (nothing happens when the decal materials are not installed) ---
	/** Ground decals at random points of Area (skipping exclusions). Returns how many were placed. */
	MYTHFPS_API int32 SprinkleDecals(UWorld* World, EMythDecal Kind, const FBox2D& Area, float GroundZ, int32 Count, const FVector2D& SizeRange, FRandomStream& Random, const FMythScatterSet* Exclusions = nullptr);
	/** Ground decals around one point (scorch near a brazier, stains around a pool). */
	MYTHFPS_API int32 DecalsAround(UWorld* World, EMythDecal Kind, const FVector& Center, float Radius, int32 Count, const FVector2D& SizeRange, FRandomStream& Random);
	/** Decals on the face of a wall, along its base (dirt splash, moss). Normal points out of the face. */
	/** Ground decals on a ring (wall bases of round arenas). */
	MYTHFPS_API int32 DecalsOnRing(UWorld* World, EMythDecal Kind, const FVector& Center, float Radius, int32 Count, const FVector2D& SizeRange, FRandomStream& Random);
	MYTHFPS_API int32 DecalsAlongWall(UWorld* World, EMythDecal Kind, const FVector& From, const FVector& To, const FVector& Normal, float Spacing, float DecalHeight, FRandomStream& Random);
}
