#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/MythInteractable.h"
#include "MythPhysicsProp.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
enum class EMythSurface : uint8;

UENUM(BlueprintType)
enum class EMythPropKind : uint8
{
	Crate,       // Guild crate: stack it to climb, throw it, smash it for loot
	StoneBlock,  // carved ashlar: heavy, weighs down pressure plates
	IchorJar,    // sealed jar of ichor: shatters into a pool that fire detonates
	FirePot,     // pot of Greek fire: bursts into flame where it lands
	Boulder      // too heavy to lift; a boulder trap lets it roll
};

/**
 * A physics object of the world. [E] lifts it (UMythInteractionComponent holds it
 * with a physics handle), [LMB] throws it, [E]/[RMB] puts it down. A fast object
 * hurts and knocks back whatever it hits, so crates, stones and pots are weapons
 * too; jars and pots break on impact with their own effects.
 */
UCLASS()
class MYTHFPS_API AMythPhysicsProp : public AActor, public IMythInteractable
{
	GENERATED_BODY()

public:
	AMythPhysicsProp();

	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	virtual FText GetInteractionPrompt_Implementation(APawn* InteractingPawn) const override;
	virtual bool CanInteract_Implementation(APawn* InteractingPawn) const override;
	virtual void Interact_Implementation(APawn* InteractingPawn) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prop") EMythPropKind Kind = EMythPropKind::Crate;
	/** Starts as a static object until Unfreeze (boulder traps). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prop") bool bStartFrozen = false;

	UStaticMeshComponent* GetBody() const { return Body; }
	bool CanBeGrabbed() const;
	bool IsHeld() const { return bHeld; }
	bool IsBroken() const { return bShattered; }
	FText GetDisplayName() const;
	/** One line under the prompt that says what the object is good for. */
	FText GetUsageHint() const;
	/** Weight felt by pressure plates (the heroine weighs 50). */
	float GetPlateWeight() const;
	/** Multiplier on the throw speed (heavy things fly shorter). */
	float GetThrowSpeedScale() const;

	void NotifyGrabbed(APawn* Holder);
	void NotifyReleased(APawn* Holder, bool bThrown);

	/** Releases a frozen prop with a velocity change; damage it deals is credited to InInstigator. */
	void Unfreeze(const FVector& VelocityChange, AController* InInstigator);

	/** Breaks a jar / pot / crate with its effect. */
	void Shatter(AController* InInstigator, bool bIgnite = false);

protected:
	virtual void BeginPlay() override;
	void BuildLook();
	UStaticMeshComponent* AddDetail(UStaticMesh* Mesh, const FVector& Location, const FVector& SizeCm, const FRotator& Rotation, EMythSurface Surface, const FLinearColor& Color);
	AController* GetCreditedController() const;
	FVector FindGround(const FVector& From) const;
	void RestorePawnCollision();

	UFUNCTION()
	void HandleHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UPointLightComponent> Glow;

	FVector LastVelocity = FVector::ZeroVector;
	TWeakObjectPtr<APawn> ThrownBy;
	TWeakObjectPtr<APawn> HeldBy;
	TWeakObjectPtr<AController> TrapInstigator;
	TWeakObjectPtr<AActor> LastVictim;
	float LastVictimTime = -1000.f;
	float ThrowTime = -1000.f;
	float ReleaseTime = -1000.f;
	float Age = 0.f;
	float Health = 1.f;
	bool bHeld = false;
	bool bShattered = false;
	bool bFrozen = false;
	FTimerHandle CollisionTimer;
};
