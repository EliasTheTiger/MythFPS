#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/MythTypes.h"
#include "Core/MythVisuals.h"
#include "MythArenaBuilder.generated.h"

class UStaticMeshComponent;
class UStaticMesh;
class AMythBreakable;

/**
 * Builds the playable test level "Святилище на скале" (Sanctuary on the Cliff)
 * at runtime from engine primitives: courtyard with broken columns, sniper
 * platforms, a temple with the altar, a secret room behind a bronze seal,
 * lighting, sky, a petrified god on the horizon, enemies and an ambush.
 * Lets the slice run on an empty map with zero content assets; level designers
 * can replace it with a hand-made map (any map with a PlayerStart disables it).
 */
UCLASS()
class MYTHFPS_API AMythArenaBuilder : public AActor
{
	GENERATED_BODY()

public:
	AMythArenaBuilder();

	void Build();
	void PlacePlayers();

	/** Shots on the generated stone leave small rate-limited cracks (UMythDebrisSubsystem). */
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	UPROPERTY(EditAnywhere, Category = "Arena")
	FVector PlayerSpawnLocation = FVector(-3800.f, 0.f, 120.f);

	UPROPERTY(EditAnywhere, Category = "Arena")
	FRotator PlayerSpawnRotation = FRotator::ZeroRotator;

protected:
	UStaticMeshComponent* AddShape(UStaticMesh* Mesh, const FVector& Center, const FVector& SizeCm, const FLinearColor& Color, const FRotator& Rotation = FRotator::ZeroRotator, bool bCollision = true);
	UStaticMeshComponent* AddBlock(const FVector& Center, const FVector& SizeCm, const FLinearColor& Color, const FRotator& Rotation = FRotator::ZeroRotator);
	/** Places a generated art mesh with an explicit scale (nullptr mesh = skipped). */
	UStaticMeshComponent* AddArt(UStaticMesh* Mesh, const FVector& Location, const FVector& Scale, const FRotator& Rotation, EMythSurface Surface, const FLinearColor& Color, bool bCollision = true);
	void ScatterRocks();
	/** Props, rubble, surface patches, decals and the new breakables of the sanctuary (after everything else is placed). */
	void DressSanctuary();
	/** Torches, lanterns, banners, birds, rock trickles and the reflecting pool (World/Ambient). */
	void SpawnAmbientLife();
	/**
	 * Per-piece surface variation (MythVisuals::SurfaceVariant): paving becomes cobbles here and there,
	 * walls get sandstone / plaster blocks, low old stones turn mossy. Huge pieces (ground slabs) keep their surface.
	 * Theme: 0 sanctuary, 1 dry (necropolis: no moss or mud), 2 damp (grove: more moss).
	 */
	EMythSurface VarySurface(EMythSurface Base, const FVector& Center, const FVector& SizeCm) const;
	/** Flat non-colliding ground patch (sand drift, gravel, mud) laid on the ground at Center. */
	void AddGroundPatch(const FVector& Center, const FVector2D& SizeCm, float Yaw, EMythSurface Surface, const FLinearColor& Color);
	/** Spawns a configured breakable (statue, wall section, barricade, brazier, urn cluster). */
	AMythBreakable* SpawnBreakableEx(uint8 InKind, const FVector& Location, float Yaw, float InHeight, float InWidth, int32 InSeed, const FLinearColor& InTint, uint8 InWallSurface = 255, int32 InCount = 4);
	UStaticMeshComponent* AddColumn(const FVector& Base, float Radius, float Height, const FLinearColor& Color);
	void AddStairs(const FVector& Start, const FVector& Direction, int32 Steps, float StepHeight, float StepDepth, float Width, const FLinearColor& Color);
	void AddWallWithDoor(const FVector& From, const FVector& To, float Height, float Thickness, float DoorWidth, const FLinearColor& Color);

	void BuildLighting();
	void BuildGround();
	void BuildCourtyard();
	void BuildTemple();
	void BuildSecretRoom();
	void BuildHorizon();
	void SpawnInteractables();
	void SpawnEnemies();
	void SpawnLivingWorld();

	void SpawnBreakable(uint8 InKind, const FVector& Location, float Yaw, float InHeight = 0.f, bool bIchor = false);
	void SpawnGrass(const FVector& Center, const FVector2D& HalfExtent);
	void SpawnIchorPool(const FVector& Location, float InRadius);

	void SpawnEnemy(EMythEnemyRole InRole, const FVector& Location, float Yaw);

	UPROPERTY(VisibleAnywhere, Category = "Arena")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> GeneratedMeshes;

	/** Surface preset used by AddShape for the section being built. */
	EMythSurface CurrentSurface = EMythSurface::Stone;
	/** Theme for VarySurface (0 sanctuary, 1 dry, 2 damp). */
	int32 SurfaceTheme = 0;
	/** false: AddShape paints CurrentSurface as is (no per-piece variation). */
	bool bVarySurfaces = true;
	double LastChipTime = -10.0;

	TWeakObjectPtr<class ADirectionalLight> SunActor;
	TWeakObjectPtr<class ASkyLight> SkyActor;
	TWeakObjectPtr<class AExponentialHeightFog> FogActor;

	bool bBuilt = false;
};
