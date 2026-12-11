#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MythSparkPowerComponent.generated.h"

/**
 * The Spark in the heroine's chest: an energy pool and the first power,
 * "Кузнечный жар" (Forge Heat) - a cone of fire that burns enemies and melts bronze.
 * Every use raises Divinity (the humanity axis of progression).
 */
UCLASS(ClassGroup = (Myth), meta = (BlueprintSpawnableComponent))
class MYTHFPS_API UMythSparkPowerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMythSparkPowerComponent();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spark") float MaxEnergy = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spark") float EnergyRegenPerSecond = 9.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spark") float RegenDelay = 1.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spark|Forge Heat") float BaseCost = 35.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spark|Forge Heat") float BaseDamage = 45.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spark|Forge Heat") float BaseBurnPerSecond = 8.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spark|Forge Heat") float BurnDuration = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spark|Forge Heat") float Range = 480.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spark|Forge Heat") float ConeHalfAngleDegrees = 50.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spark|Forge Heat") float Cooldown = 0.9f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spark|Forge Heat") float Knockback = 700.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spark|Forge Heat") float DivinityPerUse = 1.5f;

	/** Upgrade tree level 0..5 (bought with Spark Points). */
	void SetForgeHeatLevel(int32 NewLevel) { ForgeHeatLevel = FMath::Clamp(NewLevel, 0, 5); }
	int32 GetForgeHeatLevel() const { return ForgeHeatLevel; }

	float GetEnergy() const { return Energy; }
	float GetEnergyFraction() const { return MaxEnergy > 0.f ? Energy / MaxEnergy : 0.f; }
	float GetForgeHeatCost() const;
	bool CanUseForgeHeat() const;

	/** Returns true if the power fired. */
	bool TryForgeHeat();

	void AddEnergy(float Amount);

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	float Energy = 100.f;
	float LastUseTime = -1000.f;
	int32 ForgeHeatLevel = 0;
};
