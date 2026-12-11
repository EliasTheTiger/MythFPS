#pragma once

#include "CoreMinimal.h"
#include "World/MythInteractableBase.h"
#include "MythWorldObjects.generated.h"

/** "Алтарь павшего бога": Spark Points, full heal and a fragment of the Twilight lore. */
UCLASS()
class MYTHFPS_API AMythAltar : public AMythInteractableBase
{
	GENERATED_BODY()

public:
	AMythAltar();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altar") int32 SparkPointsReward = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Altar") float EnergyReward = 100.f;

protected:
	virtual void BeginPlay() override;
	virtual void OnInteract(APawn* InteractingPawn, UMythProgressionSubsystem* Progression) override;
	virtual void OnUsedStateChanged(bool bInstant) override;

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> Pillar;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> Flame;
};

/** "Фреска / глиняная табличка": a Codex entry and a little experience. */
UCLASS()
class MYTHFPS_API AMythLoreTablet : public AMythInteractableBase
{
	GENERATED_BODY()

public:
	AMythLoreTablet();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lore") int32 ExperienceReward = 15;

protected:
	virtual void BeginPlay() override;
	virtual void OnInteract(APawn* InteractingPawn, UMythProgressionSubsystem* Progression) override;
};

/** "Сокровищница Гильдии": a chest full of ichor and bolts. The lid swings open. */
UCLASS()
class MYTHFPS_API AMythTreasury : public AMythInteractableBase
{
	GENERATED_BODY()

public:
	AMythTreasury();

	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Treasury") int32 IchorReward = 120;

protected:
	virtual void BeginPlay() override;
	virtual void OnInteract(APawn* InteractingPawn, UMythProgressionSubsystem* Progression) override;
	virtual void OnUsedStateChanged(bool bInstant) override;

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USceneComponent> LidHinge;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> Lid;

	float LidOpenAlpha = 0.f;
	bool bOpening = false;
};

/** "Источник ихора": reusable heal + ammo refill with a cooldown. */
UCLASS()
class MYTHFPS_API AMythIchorSpring : public AMythInteractableBase
{
	GENERATED_BODY()

public:
	AMythIchorSpring();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spring") float Cooldown = 25.f;

	virtual FText GetInteractionPrompt_Implementation(APawn* InteractingPawn) const override;
	virtual bool CanInteract_Implementation(APawn* InteractingPawn) const override;

protected:
	virtual void BeginPlay() override;
	virtual void OnInteract(APawn* InteractingPawn, UMythProgressionSubsystem* Progression) override;
	void Recharge();

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> Pool;

	float LastUseTime = -1000.f;
	FTimerHandle RechargeTimer;
};
