#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/MythInteractable.h"
#include "World/Interaction/MythSwitchable.h"
#include "MythTraps.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class UMythHealthComponent;
class AMythPhysicsProp;

UENUM()
enum class EMythSpikeState : uint8
{
	Idle,
	Warning,
	Extended,
	Cooldown
};

/**
 * Guild spike plate. Anyone who steps on it (enemies too) gets a short tell,
 * then bronze spikes shoot up. A momentary lever fires it at once:
 * lure enemies onto the plates and pull.
 */
UCLASS()
class MYTHFPS_API AMythSpikeTrap : public AActor, public IMythSwitchable, public IMythInteractable
{
	GENERATED_BODY()

public:
	AMythSpikeTrap();

	virtual void Tick(float DeltaSeconds) override;
	virtual void SetSwitchedOn(bool bOn, AActor* Source) override;

	virtual FText GetInteractionPrompt_Implementation(APawn* InteractingPawn) const override;
	virtual bool CanInteract_Implementation(APawn* InteractingPawn) const override { return false; }
	virtual void Interact_Implementation(APawn* InteractingPawn) override {}

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trap") float PlateSize = 220.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trap") float Damage = 65.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trap") float WarningTime = 0.45f;
	/** Steps set it off; when false only a lever does. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trap") bool bPressureTriggered = true;

	void Trigger(float Delay, AController* InInstigator);

protected:
	virtual void BeginPlay() override;
	void Strike();

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USceneComponent> SpikeRoot;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UPointLightComponent> WarningLight;

	EMythSpikeState State = EMythSpikeState::Idle;
	float StateTime = 0.f;
	float StateDuration = 0.f;
	float CheckAccumulator = 0.f;
	float SpikeAlpha = 0.f;
	TWeakObjectPtr<AController> PendingInstigator;
};

/**
 * Bronze brazier hanging on a chain from a gallows. Shoot the chain (any hit):
 * it falls and bursts into a pool of fire that burns everyone below,
 * lights the grass and detonates ichor.
 */
UCLASS()
class MYTHFPS_API AMythHangingBrazier : public AActor, public IMythInteractable
{
	GENERATED_BODY()

public:
	AMythHangingBrazier();

	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	virtual FText GetInteractionPrompt_Implementation(APawn* InteractingPawn) const override;
	virtual bool CanInteract_Implementation(APawn* InteractingPawn) const override { return false; }
	virtual void Interact_Implementation(APawn* InteractingPawn) override {}

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trap") float HangHeight = 430.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trap") float FireDamage = 80.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trap") float FireRadius = 380.f;

	bool HasFallen() const { return bFallen; }

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void HandleChainBroken(UMythHealthComponent* HealthComponent, AController* Killer);

	UFUNCTION()
	void HandleBowlHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

	void Erupt();

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UMythHealthComponent> Health;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> Bowl;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> Chain;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UPointLightComponent> FireLight;

	TWeakObjectPtr<AController> Breaker;
	bool bFallen = false;
	bool bErupted = false;
	float FallTime = 0.f;
	float Age = 0.f;
	FTimerHandle EruptTimer;
};

/**
 * A Guild boulder held by a wooden wedge on a ledge. Shoot the wedge, kick it
 * out with [E] or pull a lever: the boulder rolls along Direction and crushes
 * whatever stands in its way.
 */
UCLASS()
class MYTHFPS_API AMythBoulderTrap : public AActor, public IMythInteractable, public IMythSwitchable
{
	GENERATED_BODY()

public:
	AMythBoulderTrap();

	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	virtual FText GetInteractionPrompt_Implementation(APawn* InteractingPawn) const override;
	virtual bool CanInteract_Implementation(APawn* InteractingPawn) const override { return !bReleased; }
	virtual void Interact_Implementation(APawn* InteractingPawn) override;
	virtual void SetSwitchedOn(bool bOn, AActor* Source) override;

	/** Push speed along the actor's forward vector. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Trap") float RollSpeed = 1100.f;

	void Release(AController* InInstigator);

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> Wedge;

	TWeakObjectPtr<AMythPhysicsProp> Boulder;
	bool bReleased = false;
};
