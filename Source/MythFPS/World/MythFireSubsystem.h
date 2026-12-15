#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "MythFireSubsystem.generated.h"

class AMythGrassField;
class AMythIchorPool;
class AMythBreakable;
class AMythEnvironmentDirector;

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

	/** Rain at or below this intensity does not touch fires. */
	static constexpr float RainDouseThreshold = 0.3f;

	/**
	 * How hard rain is putting out fire at Location: 0 (dry, light rain or under a roof) ..
	 * 1 (downpour). Any value > 0 means "raining on it": fires stop spreading and burn out
	 * faster. One upward trace per call (shelter): callers poll it every ~0.5 s.
	 */
	float GetRainDouse(const FVector& Location, const AActor* IgnoreActor = nullptr) const;

	/** A fire was put out by rain: steam puff (always) and a hiss (rate-limited). */
	void NotifyDoused(const FVector& Location, float Size);

private:
	TArray<TWeakObjectPtr<AMythGrassField>> Fields;
	TArray<TWeakObjectPtr<AMythIchorPool>> Pools;
	TArray<TWeakObjectPtr<AMythBreakable>> Flammables;
	FVector2D Wind = FVector2D(0.3f, 0.1f);
	mutable TWeakObjectPtr<AMythEnvironmentDirector> CachedDirector;
	float LastHissTime = -100.f;
};
