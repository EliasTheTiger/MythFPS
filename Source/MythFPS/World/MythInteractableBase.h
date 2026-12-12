#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/MythInteractable.h"
#include "Core/MythTypes.h"
#include "MythInteractableBase.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class UMythProgressionSubsystem;

/**
 * Base for exploration objects. Handles the prompt, single use, remembering use
 * across deaths (PersistentId), an optional Codex entry and objective events.
 */
UCLASS(Abstract)
class MYTHFPS_API AMythInteractableBase : public AActor, public IMythInteractable
{
	GENERATED_BODY()

public:
	AMythInteractableBase();

	/** Unique id; when set, single-use state is saved in the progression. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	FName PersistentId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	FText ObjectName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	FText ActionText;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	bool bSingleUse = true;

	/** Optional lore unlocked on use. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	FMythCodexEntry CodexEntry;

	/** Optional event sent to the game mode on use. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	FName ObjectiveEvent;

	/** Sound cue played on use (UMythAudioSubsystem); None for silence. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	FName InteractSound = TEXT("Pickup");

	virtual FText GetInteractionPrompt_Implementation(APawn* InteractingPawn) const override;
	virtual bool CanInteract_Implementation(APawn* InteractingPawn) const override;
	virtual void Interact_Implementation(APawn* InteractingPawn) override;

	bool IsUsed() const { return bUsed; }

protected:
	virtual void BeginPlay() override;

	/** Subclass effect of using the object. */
	virtual void OnInteract(APawn* InteractingPawn, UMythProgressionSubsystem* Progression) {}

	/** Visual change after use (dim the glow, open the lid...). */
	virtual void OnUsedStateChanged(bool bInstant);

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BaseMesh;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UPointLightComponent> Glow;

	FLinearColor GlowColor = FLinearColor(0.1f, 0.95f, 0.8f);
	float GlowIntensity = 5000.f;
	bool bUsed = false;
};
