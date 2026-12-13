#pragma once

#include "CoreMinimal.h"

class AActor;
class UWorld;

/**
 * One-line spawners for the living-world props (World builders call these after the geometry is up).
 * All of them return nullptr only when there is no world; missing art falls back to primitives.
 */
namespace MythLife
{
	/** Wall torch; Location = wall surface, Rotation yaw = direction away from the wall (+X out). */
	MYTHFPS_API AActor* SpawnWallTorch(UWorld* World, const FVector& Location, const FRotator& Rotation);

	/** Lantern on a chain hanging from a ceiling / beam point (Anchor = hook). */
	MYTHFPS_API AActor* SpawnHangingLantern(UWorld* World, const FVector& Anchor);

	/** Lantern on an iron wall arm: Anchor = end of the arm, Yaw points away from the wall. */
	MYTHFPS_API AActor* SpawnWallLantern(UWorld* World, const FVector& Anchor, float Yaw, float ArmLength = 55.f);

	/**
	 * Pantheon banner hanging from a pole at Top (cloth faces Rotation's +X, hangs down Length).
	 * Pantheon: 0 Greek, 1 Mesopotamian, 2 Norse, 3 Slavic, 4 Egyptian.
	 */
	MYTHFPS_API AActor* SpawnBanner(UWorld* World, const FVector& Top, const FRotator& Rotation, float Width, float Length, uint8 Pantheon);

	/** Free-standing standard: post from the ground (GroundLocation) up to the pole (PostHeight). */
	MYTHFPS_API AActor* SpawnBannerStandard(UWorld* World, const FVector& GroundLocation, float Yaw, uint8 Pantheon, float PostHeight = 480.f);

	/** Flock of Count (8..20) birds perched around Perch. */
	MYTHFPS_API AActor* SpawnBirdFlock(UWorld* World, const FVector& Perch, int32 Count);

	/** Crumbling cliff edge at CliffTop; Down = where the stones fall (outward and down). */
	MYTHFPS_API AActor* SpawnRockTrickle(UWorld* World, const FVector& CliffTop, const FVector& Down);
}
