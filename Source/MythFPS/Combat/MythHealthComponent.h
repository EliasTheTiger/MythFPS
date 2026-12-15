#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MythHealthComponent.generated.h"

class UMythHealthComponent;
class UDamageType;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FMythHealthChangedSignature, UMythHealthComponent*, HealthComponent, float, NewHealth, float, Delta, AActor*, DamageCauser);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FMythDeathSignature, UMythHealthComponent*, HealthComponent, AController*, Killer);

/**
 * Health, armor, regeneration and burning for any damageable actor
 * (player, enemies, bronze seals). Listens to the owner's OnTakeAnyDamage.
 */
UCLASS(ClassGroup = (Myth), meta = (BlueprintSpawnableComponent))
class MYTHFPS_API UMythHealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMythHealthComponent();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health", meta = (ClampMin = 1))
	float MaxHealth = 100.f;

	/** Fraction of incoming damage that is ignored (armor). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health", meta = (ClampMin = 0, ClampMax = 0.95))
	float DamageReduction = 0.f;

	/** If set, only this damage type (or its children) can hurt the owner. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health")
	TSubclassOf<UDamageType> RequiredDamageType;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health|Regen")
	bool bRegenerates = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health|Regen", meta = (EditCondition = "bRegenerates"))
	float RegenDelay = 4.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health|Regen", meta = (EditCondition = "bRegenerates"))
	float RegenPerSecond = 10.f;

	/** Regeneration stops at this fraction of MaxHealth. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health|Regen", meta = (EditCondition = "bRegenerates", ClampMin = 0, ClampMax = 1))
	float RegenCapFraction = 0.6f;

	UPROPERTY(BlueprintAssignable, Category = "Health")
	FMythHealthChangedSignature OnHealthChanged;

	UPROPERTY(BlueprintAssignable, Category = "Health")
	FMythDeathSignature OnDeath;

	UFUNCTION(BlueprintPure, Category = "Health")
	float GetHealth() const { return Health; }

	UFUNCTION(BlueprintPure, Category = "Health")
	float GetHealthFraction() const { return MaxHealth > 0.f ? Health / MaxHealth : 0.f; }

	UFUNCTION(BlueprintPure, Category = "Health")
	bool IsDead() const { return bDead; }

	UFUNCTION(BlueprintPure, Category = "Health")
	bool IsBurning() const { return BurnTimeLeft > 0.f; }

	float GetLastDamageTime() const { return LastDamageTime; }

	UFUNCTION(BlueprintCallable, Category = "Health")
	void Heal(float Amount);

	UFUNCTION(BlueprintCallable, Category = "Health")
	void SetMaxHealth(float NewMaxHealth, bool bHealByDifference);

	/** Sets the owner on fire: damage over time attributed to the instigator. */
	UFUNCTION(BlueprintCallable, Category = "Health")
	void ApplyBurn(float DamagePerSecond, float Duration, AController* InstigatedBy, AActor* DamageCauser);

	/** Puts the burn out at once (rain on a burning barricade). */
	void ExtinguishBurn() { BurnTimeLeft = 0.f; BurnAccumulator = 0.f; BurnDamagePerSecond = 0.f; }

	/** Instantly kills the owner (falls, scripted events). */
	UFUNCTION(BlueprintCallable, Category = "Health")
	void Kill(AController* Killer);

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UFUNCTION()
	void HandleTakeAnyDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser);

private:
	void ApplyHealthDelta(float Delta, AController* InstigatedBy, AActor* DamageCauser);

	float Health = 100.f;
	bool bDead = false;
	float LastDamageTime = -1000.f;

	float BurnDamagePerSecond = 0.f;
	float BurnTimeLeft = 0.f;
	float BurnAccumulator = 0.f;
	TWeakObjectPtr<AController> BurnInstigator;
	TWeakObjectPtr<AActor> BurnCauser;
};
