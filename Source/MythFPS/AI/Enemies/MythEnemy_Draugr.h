#pragma once

#include "CoreMinimal.h"
#include "AI/MythEnemy.h"
#include "MythEnemy_Draugr.generated.h"

/**
 * "Драугр-щитоносец" (Norse): a barrow-dead warrior behind a rune-carved tower shield.
 * The shield stops every bolt and sling stone from the front (sparks fly), turns slowly,
 * and can be broken: once it has soaked enough damage it shatters and the draugr
 * goes berserk (faster, attacks more often). Explosions and fire go around the shield.
 * Attacks: a shield bash with heavy knockback up close, a shield charge from mid range.
 * Weak point: the frost rune on its back. Flank it, blow it up, or break the shield.
 */
UCLASS()
class MYTHFPS_API AMythEnemy_Draugr : public AMythEnemy
{
	GENERATED_BODY()

public:
	AMythEnemy_Draugr();

	virtual FText GetDisplayName() const override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	virtual bool TickCombat(AMythEnemyAIController& AI, APawn* Target, bool bTargetVisible, float DeltaSeconds) override;

	UPROPERTY(EditAnywhere, Category = "Enemy|Draugr") float ShieldMaxHealth = 260.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Draugr") float ChargeMinDistance = 450.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Draugr") float ChargeMaxDistance = 1100.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Draugr") float ChargeSpeed = 1500.f;

	bool HasShield() const { return ShieldHealth > 0.f; }

protected:
	virtual void ApplyRoleDefaults() override;
	virtual void BuildRoleLook() override;
	virtual void BuildCreatureLook() override;
	virtual void ExecuteAttack() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void OnDied(AController* Killer) override;

	void BreakShield(AController* Breaker);

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Shield;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> ShieldBoss;

	float ShieldHealth = 260.f;
	bool bCharging = false;
	bool bChargeHit = false;
	float ChargeEndTime = 0.f;
	FVector ChargeDirection = FVector::ForwardVector;
	bool bNextAttackIsCharge = false;
};
