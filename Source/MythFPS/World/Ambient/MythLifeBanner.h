#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MythLifeBanner.generated.h"

class UProceduralMeshComponent;
class UBoxComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class AMythFlame;
class UMythLifeLightManager;

/**
 * Cloth banner or hanging drape of one of the five pantheons. The cloth is a subdivided
 * procedural plane hanging from a pole at the actor origin (down -Z, across Y, facing +X).
 * With M_MythBanner (Tools/SetupLifeFX.py) the waving is done on the GPU (world position offset
 * driven by MPC_MythWorld wind) and the emblem and border are drawn by the material; without it
 * the vertices are waved on the CPU at 20 Hz near the player.
 * Fire (Spark, burning, explosions) ignites it: it burns away in ~3 s, drops embers, can light
 * the grass below and neighbouring banners. Shots make it flutter.
 */
UCLASS()
class MYTHFPS_API AMythBanner : public AActor
{
	GENERATED_BODY()

public:
	AMythBanner();

	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	/** Width across Y and hanging length down -Z (cm). */
	UPROPERTY(EditAnywhere, Category = "Banner") float Width = 140.f;
	UPROPERTY(EditAnywhere, Category = "Banner") float Length = 320.f;
	/** 0 Greek, 1 Mesopotamian, 2 Norse, 3 Slavic, 4 Egyptian. */
	UPROPERTY(EditAnywhere, Category = "Banner") uint8 Pantheon = 0;
	/** Draw a top pole with finials (off for drapes nailed to a beam). */
	UPROPERTY(EditAnywhere, Category = "Banner") bool bPole = true;
	/** Free-standing standard: a vertical post from the ground to the pole (PostHeight below the origin). */
	UPROPERTY(EditAnywhere, Category = "Banner") bool bFreeStanding = false;
	UPROPERTY(EditAnywhere, Category = "Banner") float PostHeight = 450.f;
	/** 0 sheltered .. 1 open air. */
	UPROPERTY(EditAnywhere, Category = "Banner") float WindExposure = 1.f;
	UPROPERTY(EditAnywhere, Category = "Banner") float BurnDuration = 3.f;

	/** Sets the cloth on fire (no effect if already burning or burnt). */
	void Ignite(AController* InInstigator);
	bool IsBurning() const { return bBurning; }
	bool IsBurnt() const { return bBurnt; }
	/** A shot or a blast: the cloth snaps and flutters for a moment. */
	void Disturb(float Amount);

	FVector GetClothCenter() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	void BuildCloth();
	void BuildPole();
	void ApplyLook();
	void UpdateCpuWave(float DeltaSeconds);
	void UpdateBurn(float DeltaSeconds);
	void FinishBurn();
	/** Rain put the fire out: the cloth stays half-charred and can be lit again. */
	void DouseBurn();
	void UpdateTickRate();

	UPROPERTY(VisibleAnywhere, Category = "Banner") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "Banner") TObjectPtr<UProceduralMeshComponent> Cloth;
	UPROPERTY(VisibleAnywhere, Category = "Banner") TObjectPtr<UBoxComponent> HitBox;

	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ClothMaterial;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> PoleParts;

	TWeakObjectPtr<AMythFlame> BurnFlame;
	TWeakObjectPtr<AController> BurnInstigator;
	TWeakObjectPtr<UMythLifeLightManager> Manager;

	/** Rest pose and working copy for the CPU fallback. */
	TArray<FVector> RestVertices;
	TArray<FVector> Vertices;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FLinearColor> Colors;
	int32 GridColumns = 8;
	int32 GridRows = 12;
	int32 ClothVertexCount = 0;

	/** CPU fallback only: the "Color" value of the plain lit MID (the burn darkens it, never to zero). */
	FLinearColor FallbackTint = FLinearColor::White;
	bool bGpuWave = false;
	bool bBurning = false;
	bool bBurnt = false;
	bool bSpreadDone = false;
	bool bGroundIgnited = false;
	float Burn = 0.f;
	float Flutter = 1.f;
	float Time = 0.f;
	float Seed = 0.f;
	float CpuAccumulator = 0.f;
	float RateTimer = 0.f;
	float RainCheckTimer = 0.f;
	float AppliedTickInterval = -1.f;
	bool bNear = false;
};

/** A handful of glowing embers that drift up with the wind and die out (burnt banners). */
UCLASS(NotPlaceable)
class MYTHFPS_API AMythLifeEmbers : public AActor
{
	GENERATED_BODY()

public:
	AMythLifeEmbers();

	static AMythLifeEmbers* Spawn(UWorld* World, const FVector& Location, const FVector& Extent, int32 Count = 10, float Lifetime = 2.5f);

	virtual void Tick(float DeltaSeconds) override;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Fx") TObjectPtr<USceneComponent> Root;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Sparks;

	TArray<FVector> Velocities;
	TArray<float> Sizes;
	float Lifetime = 2.5f;
	float Age = 0.f;
};
