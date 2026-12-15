#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MythFx.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class UAudioComponent;
class UMaterialInstanceDynamic;

/**
 * Placeholder VFX that needs no assets: a short-lived glowing beam (tracer).
 * Replace with Niagara systems once the art pipeline exists.
 */
UCLASS(NotPlaceable)
class MYTHFPS_API AMythTracer : public AActor
{
	GENERATED_BODY()

public:
	AMythTracer();

	static void Spawn(UWorld* World, const FVector& Start, const FVector& End, const FLinearColor& Color, float Thickness = 1.5f, float Duration = 0.06f);

	virtual void Tick(float DeltaSeconds) override;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Fx")
	TObjectPtr<UStaticMeshComponent> Beam;

	float Duration = 0.06f;
	float Age = 0.f;
	FVector BaseScale = FVector::OneVector;
};

/** Expanding sphere + flash of light: impacts, explosions, Spark powers. */
UCLASS(NotPlaceable)
class MYTHFPS_API AMythBurst : public AActor
{
	GENERATED_BODY()

public:
	AMythBurst();

	static AMythBurst* Spawn(UWorld* World, const FVector& Location, const FLinearColor& Color, float Radius, float Duration = 0.3f, float LightIntensity = 20000.f);

	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Bursts that carry a real light at the same time; the rest only glow (crowd fights spawn dozens). */
	static constexpr int32 MaxLights = 8;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Fx")
	TObjectPtr<UStaticMeshComponent> Ball;

	UPROPERTY(VisibleAnywhere, Category = "Fx")
	TObjectPtr<UPointLightComponent> Flash;

	float Radius = 50.f;
	float Duration = 0.3f;
	float Age = 0.f;
	float PeakIntensity = 20000.f;
	bool bOwnsLight = false;

	static int32 ActiveLights;
};

/**
 * Flickering fire: layered glowing cones and a dancing light. Used by burning grass,
 * burning ichor and braziers. Bloom + Lumen make it read as fire without particles.
 */
UCLASS(NotPlaceable)
class MYTHFPS_API AMythFlame : public AActor
{
	GENERATED_BODY()

public:
	AMythFlame();

	static AMythFlame* Spawn(UWorld* World, const FVector& Location, float Size, bool bCastLight = true);

	virtual void Tick(float DeltaSeconds) override;

	/** Shrinks the flame and destroys it. */
	void Extinguish(float FadeTime = 0.8f);

	void SetSize(float NewSize) { Size = NewSize; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, Category = "Fx")
	TObjectPtr<USceneComponent> Root;

	/** Crackling loop (only the first few flames get one: shared budget). */
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Sound;

	UPROPERTY(VisibleAnywhere, Category = "Fx")
	TArray<TObjectPtr<UStaticMeshComponent>> Tongues;

	UPROPERTY(VisibleAnywhere, Category = "Fx")
	TObjectPtr<UPointLightComponent> Light;

	/** Smoke quads above the fire (only with the procedural flame material). */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> SmokeQuads;

	/** True when the tongues are crossed quads with M_MythFire instead of glowing cones. */
	bool bQuadFire = false;

	float Size = 60.f;
	float Age = 0.f;
	float Seed = 0.f;
	float FadeLeft = -1.f;
	float FadeTotal = 1.f;
};

/**
 * White steam rising where rain put a fire out: two crossed quads with the smoke material
 * (M_MythSmoke, tinted pale), swelling and fading over ~2 s. Without the material a pale
 * AMythBurst stands in. Budgeted: past MaxActive puffs Spawn does nothing.
 */
UCLASS(NotPlaceable)
class MYTHFPS_API AMythSteamPuff : public AActor
{
	GENERATED_BODY()

public:
	AMythSteamPuff();

	static AMythSteamPuff* Spawn(UWorld* World, const FVector& Location, float Size, float Duration = 2.2f);

	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	static constexpr int32 MaxActive = 16;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Fx")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Fx")
	TArray<TObjectPtr<UStaticMeshComponent>> Quads;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Mids;

	float Size = 60.f;
	float Duration = 2.2f;
	float Age = 0.f;
	bool bCounted = false;

	static int32 Active;
};
