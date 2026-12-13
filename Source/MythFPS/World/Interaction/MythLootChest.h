#pragma once

#include "CoreMinimal.h"
#include "World/MythInteractableBase.h"
#include "World/Interaction/MythSwitchable.h"
#include "World/Interaction/MythPickup.h"
#include "MythLootChest.generated.h"

class AMythSwitchRelay;

/**
 * A chest of loot in three tiers: a clay coffer, a bronze Guild chest and the
 * reliquary of a dead god. The lid swings open and the loot spills out in a fan.
 * It can need a key, or stay sealed until a lever / plate / relay switches it on.
 */
UCLASS()
class MYTHFPS_API AMythLootChest : public AMythInteractableBase, public IMythSwitchable
{
	GENERATED_BODY()

public:
	AMythLootChest();

	virtual void Tick(float DeltaSeconds) override;
	virtual FText GetInteractionPrompt_Implementation(APawn* InteractingPawn) const override;
	virtual bool CanInteract_Implementation(APawn* InteractingPawn) const override;
	virtual void SetSwitchedOn(bool bOn, AActor* Source) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest") EMythLootTier Tier = EMythLootTier::Common;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest") FName RequiredKey;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest") FText KeyName;
	/** Sealed until a mechanism switches it on. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest") bool bSealed = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest") FText SealedHint;
	/** Optional: shows its progress ("2 of 3") next to the sealed hint. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest") TObjectPtr<AMythSwitchRelay> SealRelay;
	/** Optional key lying in the chest besides the loot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest") FName ContainedKey;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chest") FText ContainedKeyName;

protected:
	virtual void BeginPlay() override;
	virtual void OnInteract(APawn* InteractingPawn, UMythProgressionSubsystem* Progression) override;
	virtual void OnUsedStateChanged(bool bInstant) override;

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USceneComponent> LidHinge;

	float LidAlpha = 0.f;
	bool bOpening = false;
	float Pulse = 0.f;
	FVector BoxSize = FVector(70.f, 100.f, 55.f);
};
