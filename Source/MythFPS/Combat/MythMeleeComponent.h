#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "MythMeleeComponent.generated.h"

class AMythCharacter;
class AMythEnemy;

/**
 * The heroine's bronze bracer in close combat.
 *  - Bash: a wide swing that hits up to three enemies, wears down poise and shoves them.
 *    After a dash it becomes a ram (more damage and push), during a slide a sweep that
 *    knocks enemies off their feet. On a burning enemy the blow bursts into embers.
 *  - Finisher: on a stunned or nearly dead enemy the same button lunges in and ends it,
 *    paying out health, Spark energy and ammo.
 */
UCLASS(ClassGroup = (Myth), meta = (BlueprintSpawnableComponent))
class MYTHFPS_API UMythMeleeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMythMeleeComponent();

	/** Melee button: finisher if one is available, otherwise a bash. */
	void TryMelee();

	/** The enemy a finisher would hit right now (the HUD shows the prompt over it). */
	AMythEnemy* FindFinisherTarget() const;

	bool IsExecuting() const { return bExecuting; }
	/** 0..1, 1 when the bracer is ready again. */
	float GetReadiness() const;

	UPROPERTY(EditAnywhere, Category = "Melee") float Damage = 40.f;
	UPROPERTY(EditAnywhere, Category = "Melee") float Range = 210.f;
	UPROPERTY(EditAnywhere, Category = "Melee") float ConeHalfAngleDegrees = 55.f;
	UPROPERTY(EditAnywhere, Category = "Melee") float Cooldown = 0.6f;
	UPROPERTY(EditAnywhere, Category = "Melee") float Knockback = 850.f;
	UPROPERTY(EditAnywhere, Category = "Melee") int32 MaxTargets = 3;
	UPROPERTY(EditAnywhere, Category = "Melee") float DashWindow = 0.45f;

	UPROPERTY(EditAnywhere, Category = "Melee|Finisher") float FinisherRange = 340.f;
	UPROPERTY(EditAnywhere, Category = "Melee|Finisher") float FinisherConeHalfAngleDegrees = 40.f;
	UPROPERTY(EditAnywhere, Category = "Melee|Finisher") float FinisherDelay = 0.16f;
	UPROPERTY(EditAnywhere, Category = "Melee|Finisher") float FinisherHeal = 20.f;
	UPROPERTY(EditAnywhere, Category = "Melee|Finisher") float FinisherHealFraction = 0.1f;
	UPROPERTY(EditAnywhere, Category = "Melee|Finisher") float FinisherEnergy = 25.f;
	UPROPERTY(EditAnywhere, Category = "Melee|Finisher") float FinisherAmmoFraction = 0.08f;

private:
	AMythCharacter* GetHero() const;
	void Bash();
	void BeginFinisher(AMythEnemy* Target);
	void CompleteFinisher();

	TWeakObjectPtr<AMythEnemy> FinisherTarget;
	FTimerHandle FinisherTimer;
	float LastMeleeTime = -1000.f;
	bool bExecuting = false;
};
