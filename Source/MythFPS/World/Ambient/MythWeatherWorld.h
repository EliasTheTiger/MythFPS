#pragma once

#include "CoreMinimal.h"

class UWorld;
class UMaterialInterface;
class AMythWaterBody;

/** Look presets for MythWeatherWorld::SpawnWater. */
enum class EMythWaterStyle : uint8
{
	/** Clear, shallow, marble curb: temple reflecting pools. */
	Reflecting,
	/** No curb, flowing along local +X, greenish: brooks in the Grove. */
	Stream,
	/** Ink-black, deep-looking, basalt curb: Necropolis pools. */
	Black
};

/** Dressing helpers for weather and water (used by the world builders). */
namespace MythWeatherWorld
{
	/**
	 * Spawns a reflecting pool. Center is the ground point under the middle of the pool;
	 * the water surface sits just below the top of a low curb (step over, never blocks a path).
	 */
	MYTHFPS_API AMythWaterBody* SpawnPool(UWorld* World, const FVector& Center, const FVector2D& HalfExtent, float Yaw);

	/** Same with a look preset (stream: no curb, surface 3 cm above the ground, flowing along local +X). */
	MYTHFPS_API AMythWaterBody* SpawnWater(UWorld* World, const FVector& Center, const FVector2D& HalfExtent, float Yaw, EMythWaterStyle Style);

	/** Material from Tools/SetupWeatherFX.py (/Game/Myth/Materials/FX/<Name>), nullptr if not installed. Cached. */
	MYTHFPS_API UMaterialInterface* FxMaterial(const TCHAR* Name);
}
