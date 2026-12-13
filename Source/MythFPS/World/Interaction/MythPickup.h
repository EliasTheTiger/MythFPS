#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MythPickup.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;

UENUM(BlueprintType)
enum class EMythPickupKind : uint8
{
	Ichor,        // currency: forge upgrades
	Bronze,       // rare currency: celestial bronze
	Health,       // pomegranate seed: instant heal
	Ammo,         // bundle of bolts and sling stones
	SparkEnergy,  // a spark of divinity: refills the Spark
	Flask,        // nectar flask: consumable heal, used with [H]
	Key,          // opens a locked door or chest
	Relic         // a relic of the pantheons
};

/** How valuable a chest is; also sets the colour of its glow. */
UENUM(BlueprintType)
enum class EMythLootTier : uint8
{
	Common,   // clay coffer
	Rare,     // Guild chest
	Divine    // reliquary of a dead god
};

/**
 * Loot lying in the world. Spills out of chests and broken crates with a small
 * hop, glows in its colour and flies to the heroine once she is close
 * (the magnet modern shooters use), so collecting never interrupts a fight.
 */
UCLASS()
class MYTHFPS_API AMythPickup : public AActor
{
	GENERATED_BODY()

public:
	AMythPickup();

	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup") EMythPickupKind Kind = EMythPickupKind::Ichor;
	/** Ichor / bronze count, heal amount, ammo percent or Spark energy. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup") float Amount = 10.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup") FName KeyId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup") FText KeyName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup") float MagnetRadius = 380.f;

	/** Throws the pickup out with this velocity (it lands by itself). */
	void Launch(const FVector& Velocity);

	static AMythPickup* Spawn(UWorld* World, EMythPickupKind InKind, float InAmount, const FVector& Location, const FVector& LaunchVelocity = FVector::ZeroVector);

	FLinearColor GetColor() const;

protected:
	virtual void BeginPlay() override;
	void BuildLook();
	bool TryCollect(APawn* Collector);

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USceneComponent> Spinner;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UPointLightComponent> Light;

	FVector Velocity = FVector::ZeroVector;
	bool bFalling = false;
	bool bAttracted = false;
	float Age = 0.f;
	float Phase = 0.f;
	float RestZ = 0.f;
	float LastFullWarningTime = -1000.f;
	float MagnetBlockedUntil = 0.f;
};

namespace MythLoot
{
	/** Fills a chest of the tier with loot, sprayed out of Origin towards Forward. */
	MYTHFPS_API void SpawnChestLoot(UWorld* World, const FVector& Origin, const FVector& Forward, EMythLootTier Tier);

	/** Small random drop from a broken crate or jar (may drop nothing). */
	MYTHFPS_API void SpawnBreakableLoot(UWorld* World, const FVector& Origin, bool bCrate);

	/** Random hop velocity for a spilled pickup. */
	MYTHFPS_API FVector RandomSpill(const FVector& Forward, float Strength = 1.f);
}
