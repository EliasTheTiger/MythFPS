#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MythLifeCreatures.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMythLifeLightManager;
class UPrimitiveComponent;

enum class EMythFlockState : uint8 { Perched, Flying, Landing };

/** One bird of AMythBirdFlock (plain C++ state, simulated at 30 Hz). */
struct FMythLifeBird
{
	FVector Location = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	FVector Perch = FVector::ZeroVector;
	float Yaw = 0.f;
	float Phase = 0.f;
	float Flap = 0.f;
	bool bLanded = true;
};

struct FMythLifePebble
{
	TWeakObjectPtr<UStaticMeshComponent> Mesh;
	float Age = 0.f;
	int32 Clicks = 0;
};

struct FMythLifeDust
{
	TWeakObjectPtr<UStaticMeshComponent> Mesh;
	TWeakObjectPtr<UMaterialInstanceDynamic> Material;
	FVector Velocity = FVector::ZeroVector;
	float Age = 0.f;
	float Lifetime = 2.5f;
	float Size = 100.f;
};

/**
 * A flock of 8..20 birds (crows over the ruins) perched around a spot. Bodies and wings are two
 * instanced meshes, so a whole flock is two draw calls. With M_MythBird (Tools/SetupLifeFX.py) the
 * wings flap on the GPU (world position offset, per-instance flap amount and phase); without it the
 * wing span is pumped on the CPU.
 * Scatters when the heroine comes within ScatterRadius or a shot / hit is heard within HearingRadius
 * (noise relayed by UMythLifeLightManager from her combat events), flies a boids-lite circle above the
 * perch at 30 Hz and lands again after 20..40 s. Far away (> 40 m) it checks the player only once a second.
 */
UCLASS()
class MYTHFPS_API AMythBirdFlock : public AActor
{
	GENERATED_BODY()

public:
	AMythBirdFlock();

	virtual void Tick(float DeltaSeconds) override;

	/** Number of birds (8..20). */
	UPROPERTY(EditAnywhere, Category = "Flock") int32 Count = 12;
	/** Birds perch on a ring of this radius around the actor (cm). */
	UPROPERTY(EditAnywhere, Category = "Flock") float PerchRadius = 220.f;
	UPROPERTY(EditAnywhere, Category = "Flock") float ScatterRadius = 1000.f;
	UPROPERTY(EditAnywhere, Category = "Flock") float HearingRadius = 3000.f;
	/** Height of the circling flight above the perch (cm). */
	UPROPERTY(EditAnywhere, Category = "Flock") float FlightHeight = 1800.f;
	UPROPERTY(EditAnywhere, Category = "Flock") FLinearColor Plumage = FLinearColor(0.025f, 0.024f, 0.03f);

	/** Make the flock take off (e.g. from scripts). */
	void Scatter(const FVector& Threat);
	bool IsFlying() const { return State != EMythFlockState::Perched; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	void BuildBirds();
	void HandleNoise(const FVector& Location, float Radius);
	void StepFlight(float Dt);
	void StepPerched(float Dt);
	void PushTransforms();
	float GetViewDistance(FVector* OutView = nullptr) const;

	UPROPERTY(VisibleAnywhere, Category = "Flock") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "Flock") TObjectPtr<UInstancedStaticMeshComponent> Bodies;
	UPROPERTY(VisibleAnywhere, Category = "Flock") TObjectPtr<UInstancedStaticMeshComponent> Wings;

	TArray<FMythLifeBird> Birds;
	TWeakObjectPtr<UMythLifeLightManager> Manager;
	FDelegateHandle NoiseHandle;
	EMythFlockState State = EMythFlockState::Perched;
	FVector ThreatLocation = FVector::ZeroVector;
	FVector RoamCenter = FVector::ZeroVector;
	float FlightTimer = 0.f;
	float StepAccumulator = 0.f;
	float CheckTimer = 0.f;
	float IdleTimer = 0.f;
	float Time = 0.f;
	bool bGpuFlap = false;
	bool bDirty = true;
};

/**
 * Loose cliff edge: every 20..40 s, while the heroine is within 25 m, a few pebbles break off,
 * bounce down the slope with real physics (they ignore pawns) and a puff of dust rises. Pebbles
 * click on impact (ImpactStone cue) and disappear after 6 s. Actor origin = cliff top, Down = the
 * direction the stones fall/roll (outward and down).
 */
UCLASS()
class MYTHFPS_API AMythRockTrickle : public AActor
{
	GENERATED_BODY()

public:
	AMythRockTrickle();

	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(EditAnywhere, Category = "Trickle") FVector Down = FVector(1.f, 0.f, -0.4f);
	UPROPERTY(EditAnywhere, Category = "Trickle") float TriggerRadius = 2500.f;
	UPROPERTY(EditAnywhere, Category = "Trickle") FVector2D Interval = FVector2D(20.f, 40.f);
	UPROPERTY(EditAnywhere, Category = "Trickle") float PebbleLifetime = 6.f;
	UPROPERTY(EditAnywhere, Category = "Trickle") FLinearColor StoneColor = FLinearColor(0.32f, 0.27f, 0.22f);

	/** Drop a handful of stones now. */
	void Trigger();

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void HandlePebbleHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

	void UpdateDust(float DeltaSeconds);

	UPROPERTY(VisibleAnywhere, Category = "Trickle") TObjectPtr<USceneComponent> Root;

	/** Keeps the dynamically created pebble and dust components alive. */
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> LiveParts;

	TArray<FMythLifePebble> Pebbles;
	TArray<FMythLifeDust> Dust;
	float NextEvent = 0.f;
	float CheckTimer = 0.f;
	float AppliedInterval = -1.f;
};
