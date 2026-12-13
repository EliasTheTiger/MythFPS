#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "MythFireSubsystem.generated.h"

class AMythGrassField;
class AMythIchorPool;
class AMythBreakable;

/**
 * Routes fire through the world: Spark fire, explosions and burning ichor
 * ignite grass fields and ichor pools, which in turn ignite their neighbours.
 * Also owns the global wind, used by fire spread and by foliage materials.
 */
UCLASS()
class MYTHFPS_API UMythFireSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UMythFireSubsystem* Get(const UObject* WorldContextObject);

	void RegisterField(AMythGrassField* Field);
	void UnregisterField(AMythGrassField* Field);
	void RegisterPool(AMythIchorPool* Pool);
	void UnregisterPool(AMythIchorPool* Pool);
	/** Wooden props (Guild barricades) that catch fire from IgniteAt. */
	void RegisterFlammable(AMythBreakable* Prop);
	void UnregisterFlammable(AMythBreakable* Prop);

	/** Sets everything flammable inside the sphere on fire. */
	void IgniteAt(const FVector& Location, float Radius, AController* Instigator);

	/** Wind in the XY plane; length = strength (0..1). */
	void SetWind(const FVector2D& NewWind) { Wind = NewWind; }
	FVector2D GetWind() const { return Wind; }

	/** Number of burning grass cells (for music/intensity and debugging). */
	int32 GetBurningCellCount() const;

private:
	TArray<TWeakObjectPtr<AMythGrassField>> Fields;
	TArray<TWeakObjectPtr<AMythIchorPool>> Pools;
	TArray<TWeakObjectPtr<AMythBreakable>> Flammables;
	FVector2D Wind = FVector2D(0.3f, 0.1f);
};
