#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MythInteractionComponent.generated.h"

class AMythPhysicsProp;
class UPhysicsHandleComponent;

/**
 * Finds the interactable object the player is looking at and uses it.
 * Also carries physics props: [E] lifts, [LMB] throws, [E] / [RMB] puts down.
 */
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

	// --- Carrying physics props ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction|Carry") float HoldDistance = 170.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction|Carry") float ThrowSpeed = 1900.f;
	/** The prop is dropped if it gets stuck this far from where it should be. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction|Carry") float BreakDistance = 240.f;

	bool BeginHold(AMythPhysicsProp* Prop);
	void Drop();
	void Throw();
	bool IsHolding() const;
	AMythPhysicsProp* GetHeldProp() const;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	void UpdateHold();
	void ReleaseHeld(bool bThrown);
	bool GetView(FVector& OutLocation, FRotator& OutRotation) const;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	TWeakObjectPtr<AActor> FocusedActor;
	TWeakObjectPtr<AMythPhysicsProp> HeldProp;

	UPROPERTY(Transient)
	TObjectPtr<UPhysicsHandleComponent> Handle;

	float HeldYawOffset = 0.f;
	float HoldStartTime = 0.f;
};
