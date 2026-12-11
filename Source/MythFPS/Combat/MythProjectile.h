#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MythProjectile.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UProjectileMovementComponent;
class UPointLightComponent;
class UDamageType;

/**
 * Physical projectile: crossbow bolts, ichor-charged bolts that stick and explode,
 * and the bronze sentinels' shots. Configure before FinishSpawning or via Launch.
 */
UCLASS()
class MYTHFPS_API AMythProjectile : public AActor
{
	GENERATED_BODY()

public:
	AMythProjectile();

	/** Starts flight. Call right after spawning. */
	void Launch(const FVector& Direction, float Speed, float GravityScale);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile") float Damage = 50.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile") float WeakPointMultiplier = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile") float Impulse = 15000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile") TSubclassOf<UDamageType> DamageType;

	/** Sticks into what it hits and detonates after FuseTime. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile|Explosive") bool bExplosive = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile|Explosive") float FuseTime = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile|Explosive") float ExplosionRadius = 450.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile|Explosive") float ExplosionDamage = 120.f;

	/** Damage multiplier when the explosion hurts its own instigator. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile|Explosive") float SelfDamageScale = 0.35f;

	void SetVisual(const FLinearColor& Color, const FVector& MeshScale);

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION()
	void OnProjectileHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

	void Explode();

	UPROPERTY(VisibleAnywhere, Category = "Projectile")
	TObjectPtr<USphereComponent> Collision;

	UPROPERTY(VisibleAnywhere, Category = "Projectile")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, Category = "Projectile")
	TObjectPtr<UProjectileMovementComponent> Movement;

	UPROPERTY(VisibleAnywhere, Category = "Projectile")
	TObjectPtr<UPointLightComponent> Glow;

	FLinearColor VisualColor = FLinearColor(1.f, 0.8f, 0.4f);
	bool bHasHit = false;
	bool bArmed = false;
	float ArmedTime = 0.f;
	FTimerHandle FuseTimer;
};
