#pragma once

#include "CoreMinimal.h"
#include "AI/MythEnemy.h"
#include "MythBoss.generated.h"

class AMythBoss;

DECLARE_MULTICAST_DELEGATE_TwoParams(FMythBossPhaseChanged, AMythBoss*, int32 /*NewPhase*/);

/**
 * Base for multi-phase bosses (one per pantheon). Provides:
 *  - phases by health thresholds, with an invulnerable roar between them;
 *  - poise instead of stagger: weak point hits build it up, a full bar staggers for long;
 *  - the big health bar in the HUD (IsBoss) and a phase-change event for arenas.
 * Subclasses implement the move set in TickCombat / ExecuteAttack and OnPhaseStarted.
 */
UCLASS(Abstract)
class MYTHFPS_API AMythBoss : public AMythEnemy
{
	GENERATED_BODY()

public:
	AMythBoss();

	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	virtual bool UsesDirectSteering() const override { return true; }
	virtual bool IsBoss() const override { return true; }

	/** Second line under the name on the boss bar. */
	virtual FText GetBossTitle() const { return FText::GetEmpty(); }

	int32 GetPhase() const { return Phase; }
	int32 GetPhaseCount() const { return PhaseThresholds.Num() + 1; }
	bool IsTransitioning() const { return bTransitioning; }
	float GetBossPoiseFraction() const { return FMath::Clamp(BossPoise / BossMaxPoise, 0.f, 1.f); }

	/** Health fractions at which the next phase begins, descending (e.g. 0.66, 0.33). */
	UPROPERTY(EditAnywhere, Category = "Boss") TArray<float> PhaseThresholds;
	UPROPERTY(EditAnywhere, Category = "Boss") float PhaseTransitionTime = 2.6f;
	UPROPERTY(EditAnywhere, Category = "Boss") float BossMaxPoise = 100.f;
	UPROPERTY(EditAnywhere, Category = "Boss") float PoiseStaggerTime = 2.2f;

	/** Where the boss fights (set by the arena): hazards and summons stay inside it. */
	FVector ArenaCenter = FVector::ZeroVector;
	float ArenaRadius = 0.f;

	FMythBossPhaseChanged OnPhaseChanged;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void Stagger(float Duration) override;

	/** Called when a new phase begins (after the roar). */
	virtual void OnPhaseStarted(int32 NewPhase) {}
	/** Called at the start of the roar between phases. */
	virtual void OnPhaseTransitionBegin(int32 NewPhase) {}

	void BeginPhaseTransition(int32 NewPhase);
	void EndPhaseTransition();
	/** A random point on the arena floor (or around the boss without an arena). */
	FVector RandomFloorPoint(float MinDistanceFromCenter = 0.f) const;
	FVector ProjectToFloor(const FVector& Location) const;

	int32 Phase = 1;
	int32 PendingPhase = 1;
	bool bTransitioning = false;
	float BossPoise = 0.f;
	float LastPoiseHitTime = -1000.f;
	FTimerHandle PhaseTimer;
};
