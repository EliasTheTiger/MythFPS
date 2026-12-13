#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/MythVisuals.h"
#include "MythWaterBody.generated.h"

class UStaticMeshComponent;
class UBoxComponent;
class UPrimitiveComponent;
class UMaterialInstanceDynamic;
class ACharacter;

/**
 * Rectangular body of water: an animated surface (M_MythWater: panning normals, Fresnel,
 * depth tint, rain ripples), wading that slows characters down, splashes with sound when
 * something is shot or walks in, and light buoyancy for physics props.
 * The actor's location is the centre of the water surface.
 * Spawn it with MythWeatherWorld::SpawnPool / SpawnWater (World/Ambient/MythWeatherWorld.h).
 */
UCLASS()
class MYTHFPS_API AMythWaterBody : public AActor
{
	GENERATED_BODY()

public:
	AMythWaterBody();

	/** Half size of the surface in cm (local X/Y). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water") FVector2D HalfExtent = FVector2D(400.f, 250.f);
	/** How deep the water looks and how far the wading volume reaches below the surface (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water") float Depth = 60.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water") FLinearColor ShallowColor = FLinearColor(0.10f, 0.22f, 0.22f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water") FLinearColor DeepColor = FLinearColor(0.01f, 0.04f, 0.05f);
	/** Current in cm/s (world XY); zero for still pools, along the bed for streams. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water") FVector2D Flow = FVector2D::ZeroVector;
	/** Walking speed multiplier while wading. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water") float WadeSpeedScale = 0.65f;
	/** Upward push on simulating props, as a fraction of their weight when fully submerged. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Water") float Buoyancy = 1.25f;

	/** Low stone curb around the water (built in BeginPlay). Height 0 = no rim (streams). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rim") float RimHeight = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rim") float RimWidth = 35.f;
	EMythSurface RimSurface = EMythSurface::Marble;
	FLinearColor RimColor = MythPalette::Marble;

	/** A splash at Location (on the surface): ring, spout, droplets and sound. Strength ~0.3 pellet .. 1 bolt .. 2 body. */
	static void Splash(UWorld* World, const FVector& Location, float Strength);

	/** True if Location is inside the water volume (below the surface, within the extents). */
	bool IsInside(const FVector& Location) const;
	float GetSurfaceZ() const { return GetActorLocation().Z; }

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	void ApplyShape();
	void BuildRim();
	void UpdateFloaters();
	void UpdateWeatherParams();

	UFUNCTION()
	void OnWadeBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
	UFUNCTION()
	void OnWadeEnd(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

	void StartWading(ACharacter* Character);
	void StopWading(ACharacter* Character);

	UPROPERTY(VisibleAnywhere, Category = "Water")
	TObjectPtr<USceneComponent> Root;

	/** The visible surface (engine plane, M_MythWater). */
	UPROPERTY(VisibleAnywhere, Category = "Water")
	TObjectPtr<UStaticMeshComponent> Surface;

	/** Thin box at the surface that stops shots and projectiles (and nothing else). */
	UPROPERTY(VisibleAnywhere, Category = "Water")
	TObjectPtr<UBoxComponent> HitSurface;

	/** The water volume: wading characters and floating props. */
	UPROPERTY(VisibleAnywhere, Category = "Water")
	TObjectPtr<UBoxComponent> WadeVolume;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> SurfaceMID;

	/** Curb pieces and the dark basin floor (only with RimHeight > 0). */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> RimPieces;

private:
	struct FWader
	{
		TWeakObjectPtr<ACharacter> Character;
		float StepTimer = 0.f;
	};
	TArray<FWader> Waders;
	FTimerHandle FloatTimer;
	float WeatherTimer = 0.f;
	bool bUsingWaterMaterial = false;
};

/** Short-lived splash: an expanding ring on the surface, a spout and a few droplets. */
UCLASS(NotPlaceable)
class MYTHFPS_API AMythWaterSplash : public AActor
{
	GENERATED_BODY()

public:
	AMythWaterSplash();

	void Init(float InStrength);
	virtual void Tick(float DeltaSeconds) override;

	static int32 LiveCount;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, Category = "Fx")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Fx")
	TObjectPtr<UStaticMeshComponent> Ring;

	UPROPERTY(VisibleAnywhere, Category = "Fx")
	TObjectPtr<UStaticMeshComponent> Spout;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Drops;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> RingMID;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> SpoutMID;

	TArray<FVector> DropVelocity;
	float Strength = 1.f;
	float Age = 0.f;
	float Duration = 0.9f;
};
