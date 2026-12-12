#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MythBossHazards.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;

/**
 * Expanding ring of force along the ground (boss slams). Hurts and throws the
 * heroine if she is standing on the ground when the ring passes: jump or dash over it.
 */
UCLASS(NotPlaceable)
class MYTHFPS_API AMythShockwave : public AActor
{
	GENERATED_BODY()

public:
	AMythShockwave();

	static AMythShockwave* Spawn(UWorld* World, const FVector& Origin, float MaxRadius, float Speed, float Damage, AActor* Source, const FLinearColor& Color);

	virtual void Tick(float DeltaSeconds) override;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Hazard")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Hazard")
	TArray<TObjectPtr<UStaticMeshComponent>> Segments;

	UPROPERTY(VisibleAnywhere, Category = "Hazard")
	TObjectPtr<UPointLightComponent> Light;

	void Setup(float InMaxRadius, float InSpeed, float InDamage, AActor* InSource, const FLinearColor& Color);

	TWeakObjectPtr<AActor> Source;
	float Radius = 100.f;
	float MaxRadius = 2000.f;
	float Speed = 1200.f;
	float Damage = 25.f;
	bool bHitPlayer = false;
};

/**
 * A telegraphed eruption: a glowing crack appears on the ground, then bursts upward,
 * hurting and launching whoever stands on it.
 */
UCLASS(NotPlaceable)
class MYTHFPS_API AMythGeyser : public AActor
{
	GENERATED_BODY()

public:
	AMythGeyser();

	static AMythGeyser* Spawn(UWorld* World, const FVector& GroundLocation, float Radius, float TelegraphTime, float Damage, AActor* Source, const FLinearColor& Color);

	virtual void Tick(float DeltaSeconds) override;

protected:
	void Erupt();

	UPROPERTY(VisibleAnywhere, Category = "Hazard")
	TObjectPtr<UStaticMeshComponent> Disk;

	UPROPERTY(VisibleAnywhere, Category = "Hazard")
	TObjectPtr<UStaticMeshComponent> Column;

	UPROPERTY(VisibleAnywhere, Category = "Hazard")
	TObjectPtr<UPointLightComponent> Light;

	TWeakObjectPtr<AActor> Source;
	FLinearColor Color = FLinearColor::White;
	float Radius = 180.f;
	float TelegraphTime = 1.2f;
	float Damage = 25.f;
	float Age = 0.f;
	bool bErupted = false;
};
