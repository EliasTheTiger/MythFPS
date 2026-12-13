#pragma once

#include "CoreMinimal.h"

class UStaticMesh;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UMeshComponent;
class UObject;
class UDecalComponent;

/** The "bronze and ash" palette from the art direction. */
namespace MythPalette
{
	inline const FLinearColor Marble(0.78f, 0.75f, 0.68f);
	inline const FLinearColor MarbleDark(0.45f, 0.43f, 0.40f);
	inline const FLinearColor Bronze(0.55f, 0.34f, 0.12f);
	inline const FLinearColor Patina(0.18f, 0.42f, 0.36f);
	inline const FLinearColor Rust(0.36f, 0.16f, 0.07f);
	inline const FLinearColor Soot(0.05f, 0.045f, 0.04f);
	inline const FLinearColor Basalt(0.035f, 0.04f, 0.05f);
	inline const FLinearColor Ichor(0.1f, 0.95f, 0.8f);
	inline const FLinearColor DivineGold(1.0f, 0.78f, 0.3f);
	inline const FLinearColor Ember(1.0f, 0.35f, 0.05f);
	inline const FLinearColor Flesh(0.38f, 0.24f, 0.2f);
	inline const FLinearColor Wood(0.22f, 0.13f, 0.07f);
	inline const FLinearColor DryGrass(0.42f, 0.36f, 0.16f);
}

/** Surface presets for the procedural master materials. */
enum class EMythSurface : uint8
{
	Plain,
	Marble,     // white stone with dark veins
	Stone,      // weathered sandstone
	Bronze,     // metallic with green patina
	Basalt,     // black rock with glowing ichor cracks
	Wood,
	Flesh,      // ichor-mutated skin (creature master)
	Automaton,  // bronze creature (creature master)
	Chthonian,  // basalt creature (creature master)
	HeroSkin,   // the heroine (creature master, no veins)
	HeroArmor,  // bronze bracers with Spark lines
	Glow,       // unlit glow (ichor, fire, divine)
	Rock,       // natural cliff stone (textured)
	Paving,     // worn flagstones (textured)
	Ground,     // ash-dusted earth with pebbles (textured)
	Leather,    // oiled leather (textured)
	// Photoscanned CC0 surfaces (MI_PBR_<Name>[_A|_B] from Tools/SetupArt.py). Without the CC0
	// layer they fall back to the closest generated surface (see LegacySurface in MythVisuals.cpp).
	Moss,       // mossy rock (-> Rock)
	Sand,       // coastal sand with pebbles (-> Ground)
	Mud,        // wet mud with leaves (-> Ground)
	Cobble,     // cobblestone floor (-> Paving)
	Plaster,    // plastered / damaged wall (-> Stone)
	RoofTile,   // clay roof tiles (-> Stone)
	Bark,       // tree bark (-> Wood)
	RustMetal,  // rusted iron (-> Bronze)
	Sandstone,  // sandstone blocks (-> Stone)
	Gravel      // loose gravel (-> Ground)
};

/** Decal kinds (MI_Decal_<Kind> in /Game/Myth/Materials, built by Tools/SetupArt.py). */
enum class EMythDecal : uint8
{
	Cracks,
	Moss,
	Dirt,
	Scorch,
	IchorStain,
	Blood
};

namespace MythVisuals
{
	MYTHFPS_API UStaticMesh* Cube();
	MYTHFPS_API UStaticMesh* Sphere();
	MYTHFPS_API UStaticMesh* Cylinder();
	MYTHFPS_API UStaticMesh* Cone();
	MYTHFPS_API UStaticMesh* Plane();
	MYTHFPS_API UMaterialInterface* BaseMaterial();

	/** Generated art mesh from /Game/Myth/Meshes (nullptr if the art isn't installed). */
	MYTHFPS_API UStaticMesh* ArtMesh(const TCHAR* Name);

	/** True when the master materials from Tools/SetupAssets.py are installed. */
	MYTHFPS_API bool HasMasterMaterials();

	/** True when the skinned creature master (usable on skeletal meshes) is installed. */
	MYTHFPS_API bool HasCreatureMaster();

	/** Creates a tinted material instance. Uses the procedural master if present. */
	MYTHFPS_API UMaterialInstanceDynamic* MakeTint(UObject* Outer, const FLinearColor& Color);

	/** Tints every slot. Bright colors (luminance > 1) become glowing surfaces. */
	MYTHFPS_API UMaterialInstanceDynamic* Tint(UMeshComponent* Mesh, const FLinearColor& Color);

	/** Applies a full surface preset (procedural veins, metal, cracks, glow). */
	MYTHFPS_API UMaterialInstanceDynamic* Paint(UMeshComponent* Mesh, EMythSurface Surface, const FLinearColor& Color);

	/** Same as Paint but returns an instance for any outer (e.g. instanced meshes). */
	MYTHFPS_API UMaterialInstanceDynamic* MakeSurface(UObject* Outer, EMythSurface Surface, const FLinearColor& Color);

	/** Grass/foliage material with wind and burn parameters (nullptr if not installed). */
	MYTHFPS_API UMaterialInstanceDynamic* MakeFoliage(UObject* Outer, const FLinearColor& Color);

	/**
	 * CC0 prop mesh imported by Tools/SetupArt.py: /Game/Myth/CC0/Props/<Id>/<Id>.<Id> (Id = Poly Haven
	 * slug, e.g. "rock_moss_set_01"). If the importer could not give the mesh that name, the largest
	 * StaticMesh in the folder is used (AssetRegistry lookup, once). Cached, including misses; nullptr
	 * when the prop is not installed.
	 */
	MYTHFPS_API UStaticMesh* PropMesh(FName Id);

	/** Decal material MI_Decal_<Kind> (nullptr if not installed). */
	MYTHFPS_API UMaterialInterface* DecalMaterial(EMythDecal Kind);

	/**
	 * Spawns a decal (UGameplayStatics::SpawnDecalAtLocation; Size is the decal box half-extent in cm,
	 * X = projection depth). Fades out below 0.002 screen size. LifeSpan 0 = permanent.
	 * nullptr if the material is not installed.
	 */
	MYTHFPS_API UDecalComponent* SpawnDecal(UObject* WorldContext, EMythDecal Kind, const FVector& Location, const FRotator& Rotation, const FVector& Size, float LifeSpan = 0.f);

	/** Stable variant index in [0, Count) from a world location (1 m grid); 0 when Count <= 1. */
	MYTHFPS_API int32 SurfaceVariant(const FVector& Location, int32 Count);

	/** Sets a scalar on the world parameter collection (wind, wetness, time of day). */
	MYTHFPS_API void SetWorldScalar(const UObject* WorldContext, FName Name, float Value);
	MYTHFPS_API void SetWorldVector(const UObject* WorldContext, FName Name, const FLinearColor& Value);
}
