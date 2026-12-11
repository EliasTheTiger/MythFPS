#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/MythTypes.h"
#include "MythEncounter.generated.h"

class UBoxComponent;

USTRUCT(BlueprintType)
struct FMythEncounterSpawn
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter", meta = (MakeEditWidget = true))
	FTransform Transform;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter")
	EMythEnemyRole Role = EMythEnemyRole::Chaser;
};

/**
 * A scripted wave. Activates on an objective event (e.g. "AltarActivated")
 * or when the player walks into its trigger box; enemies burst out of the ground.
 */
UCLASS()
class MYTHFPS_API AMythEncounter : public AActor
{
	GENERATED_BODY()

public:
	AMythEncounter();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter")
	FName ActivationEvent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter")
	bool bActivateOnOverlap = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter")
	TArray<FMythEncounterSpawn> Spawns;

	/** Delay between individual spawns, for a rolling emergence. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Encounter")
	float SpawnInterval = 0.35f;

	UFUNCTION(BlueprintCallable, Category = "Encounter")
	void Activate();

	bool IsActivated() const { return bActivated; }

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	void SpawnNext();

	UPROPERTY(VisibleAnywhere, Category = "Encounter")
	TObjectPtr<UBoxComponent> Trigger;

private:
	bool bActivated = false;
	int32 NextSpawnIndex = 0;
	FTimerHandle SpawnTimer;
};
