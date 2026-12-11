#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "MythInteractable.generated.h"

UINTERFACE(MinimalAPI, Blueprintable)
class UMythInteractable : public UInterface
{
	GENERATED_BODY()
};

/** Anything the heroine can use with [E]: altars, tablets, treasuries, springs. */
class MYTHFPS_API IMythInteractable
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Interaction")
	FText GetInteractionPrompt(APawn* InteractingPawn) const;

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Interaction")
	bool CanInteract(APawn* InteractingPawn) const;

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Interaction")
	void Interact(APawn* InteractingPawn);
};
