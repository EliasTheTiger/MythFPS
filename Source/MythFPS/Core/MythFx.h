#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MythFx.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;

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

protected:
	UPROPERTY(VisibleAnywhere, Category = "Fx")
	TObjectPtr<UStaticMeshComponent> Ball;

	UPROPERTY(VisibleAnywhere, Category = "Fx")
	TObjectPtr<UPointLightComponent> Flash;

	float Radius = 50.f;
	float Duration = 0.3f;
	float Age = 0.f;
	float PeakIntensity = 20000.f;
};
