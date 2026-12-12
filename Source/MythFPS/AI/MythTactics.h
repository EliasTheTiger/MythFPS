#pragma once

#include "CoreMinimal.h"

class UWorld;
class AActor;
class APawn;

/** A place to hide from the threat, with a step-out spot that has a clear shot. */
struct FMythCoverSpot
{
	FVector Cover = FVector::ZeroVector;
	FVector Peek = FVector::ZeroVector;
	bool bValid = false;
};

/**
 * Spatial queries for enemy tactics, done with a handful of line traces so they work
 * on generated levels without authored cover points.
 */
namespace MythTactics
{
	/** Eye position of the threat (the heroine's camera, or the pawn's eyes). */
	MYTHFPS_API FVector GetThreatEye(const APawn* Threat);

	/**
	 * Searches two rings around Self for a spot hidden from ThreatEye (something solid
	 * close in front of it) that has a side step with line of sight for peeking.
	 * Spots claimed by other shooters (combat director) are skipped.
	 */
	MYTHFPS_API FMythCoverSpot FindCover(UWorld* World, AActor* Self, const APawn* Threat, float MinThreatDistance, float MaxThreatDistance);

	/** Is this spot still hidden from the threat (cover still valid after she moved)? */
	MYTHFPS_API bool IsHiddenFrom(UWorld* World, const FVector& GroundLocation, const APawn* Threat, const AActor* Self);

	/** True if the heroine's crosshair is on (or very near) the actor. */
	MYTHFPS_API bool IsAimedAt(const APawn* Threat, const AActor* Self, float MaxDistance = 3200.f, float Tolerance = 90.f);
}
