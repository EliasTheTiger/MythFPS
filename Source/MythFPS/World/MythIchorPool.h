#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MythIchorPool.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class UMaterialInstanceDynamic;

/**
 * A pool of spilled god-blood. Toxic to stand in; fire or an explosion
 * ignites it: a short hiss, then a blast that sets nearby grass and pools alight.
 * Lets the player turn the environment against enemies.
 */
UCLASS()
class MYTHFPS_API AMythIchorPool : public AActor
{
	GENERATED_BODY()

public:
	AMythIchorPool();

	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ichor") float Radius = 180.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ichor") float ToxicDamagePerSecond = 6.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ichor") float ExplosionDamage = 90.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ichor") float ExplosionRadius = 520.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ichor") float FuseTime = 0.5f;

	void Ignite(AController* InInstigator);
	bool IsIgnited() const { return bIgnited; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	void Explode();

	UPROPERTY(VisibleAnywhere, Category = "Ichor")
	TObjectPtr<UStaticMeshComponent> Surface;

	UPROPERTY(VisibleAnywhere, Category = "Ichor")
	TObjectPtr<UPointLightComponent> Glow;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> SurfaceMaterial;

private:
	bool bIgnited = false;
	bool bExploded = false;
	float Age = 0.f;
	float IgniteTime = 0.f;
	float ToxicAccumulator = 0.f;
	TWeakObjectPtr<AController> IgnitedBy;
	FTimerHandle FuseTimer;
};
