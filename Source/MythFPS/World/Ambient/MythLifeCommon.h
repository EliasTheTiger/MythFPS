#pragma once

#include "CoreMinimal.h"
#include "Core/MythVisuals.h"

class AActor;
class UWorld;
class UStaticMesh;
class UMaterialInterface;
class USceneComponent;
class UStaticMeshComponent;

/**
 * Small shared helpers of the "living world" layer (torches, lanterns, banners, birds,
 * falling pebbles). Everything degrades gracefully: missing props fall back to engine
 * primitives, missing materials fall back to the MythVisuals presets.
 */
namespace MythLifeUtil
{
	/** CC0 prop from /Game/Myth/CC0/Props/<Id>/<Id> (Poly Haven imports; legacy /Game/Myth/Props also tried); nullptr if not installed. Cached. */
	MYTHFPS_API UStaticMesh* PropMesh(const TCHAR* Id);

	/** Material from /Game/Myth/Materials/Life (Tools/SetupLifeFX.py); nullptr if not installed. Cached. */
	MYTHFPS_API UMaterialInterface* LifeMaterial(const TCHAR* Name);

	/** Material from /Game/Myth/Materials (Tools/SetupAssets.py, e.g. M_MythFire, M_MythSmoke); nullptr if missing. Cached. */
	MYTHFPS_API UMaterialInterface* MythMaterial(const TCHAR* Name);

	/**
	 * Adds a decorative mesh part at runtime (call from BeginPlay or later).
	 * SizeCm is the size of the engine primitive (they are 100 units wide), so the scale is SizeCm / 100.
	 * No collision, no overlap events.
	 */
	MYTHFPS_API UStaticMeshComponent* AddPart(AActor* Owner, USceneComponent* Parent, UStaticMesh* Mesh, const FVector& RelativeLocation,
		const FVector& SizeCm, const FRotator& RelativeRotation, EMythSurface Surface, const FLinearColor& Color, bool bCastShadow = true);

	/**
	 * Adds an imported prop keeping its own materials, scaled uniformly to TargetHeightCm and placed so that
	 * the centre of its top face sits at TopRelativeLocation (lanterns hang from it). No collision.
	 */
	MYTHFPS_API UStaticMeshComponent* AddHangingProp(AActor* Owner, USceneComponent* Parent, UStaticMesh* Mesh, const FVector& TopRelativeLocation,
		float TargetHeightCm, bool bCastShadow = true);

	/** Where the local player looks from (camera, else pawn). False when there is no local player yet. */
	MYTHFPS_API bool GetViewLocation(const UWorld* World, FVector& OutLocation);
}
