#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/MythInteractable.h"
#include "MythMeltableSeal.generated.h"

class UStaticMeshComponent;
class UMythHealthComponent;
class UMaterialInstanceDynamic;

/**
 * "Бронзовая печать": a sealed passage that only the fire of the Spark can melt.
 * Example of a power used as an exploration tool (design pillar "Миф как механика").
 */
UCLASS()
class MYTHFPS_API AMythMeltableSeal : public AActor, public IMythInteractable
{
	GENERATED_BODY()

public:
	AMythMeltableSeal();

	/** Size of the doorway in cm (X = thickness, Y = width, Z = height). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Seal")
	FVector SealSize = FVector(40.f, 300.f, 360.f);

	virtual FText GetInteractionPrompt_Implementation(APawn* InteractingPawn) const override;
	virtual bool CanInteract_Implementation(APawn* InteractingPawn) const override { return false; }
	virtual void Interact_Implementation(APawn* InteractingPawn) override {}

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void HandleHealthChanged(UMythHealthComponent* HealthComponent, float NewHealth, float Delta, AActor* DamageCauser);

	UFUNCTION()
	void HandleMelted(UMythHealthComponent* HealthComponent, AController* Killer);

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Plate;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UMythHealthComponent> Health;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> PlateMaterial;
};
