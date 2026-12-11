#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MythInteractionComponent.generated.h"

/** Finds the interactable object the player is looking at and uses it. */
UCLASS(ClassGroup = (Myth), meta = (BlueprintSpawnableComponent))
class MYTHFPS_API UMythInteractionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMythInteractionComponent();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction") float InteractionRange = 280.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction") float TraceRadius = 18.f;

	AActor* GetFocusedActor() const { return FocusedActor.Get(); }

	/** Prompt for the HUD; bOutCanInteract tells whether pressing E will work. */
	bool GetFocusPrompt(FText& OutPrompt, bool& bOutCanInteract) const;

	UFUNCTION(BlueprintCallable, Category = "Interaction")
	bool TryInteract();

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	TWeakObjectPtr<AActor> FocusedActor;
};
