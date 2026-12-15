#pragma once

#include "CoreMinimal.h"
#include "AI/MythEnemy.h"
#include "MythEnemy_Harpy.generated.h"

/**
 * "Пепельная гарпия" (Greek): a winged hunter of the burned olive groves.
 * Flies (no navmesh needed), circles the heroine at a height out of melee reach,
 * then telegraphs with a shriek and dives in a straight line, clawing whatever it
 * passes. After the dive it climbs back up slowly: that is the moment to shoot it.
 * Weak point: the ember heart in its chest, visible only while it faces you (diving).
 * Falls out of the sky when killed.
 */
UCLASS()
class MYTHFPS_API AMythEnemy_Harpy : public AMythEnemy
{
	GENERATED_BODY()

public:
	AMythEnemy_Harpy();

	virtual FText GetDisplayName() const override;
	virtual bool TickCombat(AMythEnemyAIController& AI, APawn* Target, bool bTargetVisible, float DeltaSeconds) override;
	virtual bool UsesDirectSteering() const override { return true; }

	/** Height above the ground it hovers at while circling. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Harpy") float HoverHeight = 520.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Harpy") float CircleRadius = 750.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Harpy") float DiveSpeed = 2300.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Harpy") float DiveDuration = 0.9f;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void ApplyRoleDefaults() override;
	// Winged creature model (Art/Creatures/Harpy) when imported; never the humanoid mannequin.
	virtual bool SetupSkeletalBody() override { return SetupCreatureBody(); }
	virtual void ExecuteAttack() override;
	virtual void OnDied(AController* Killer) override;

	void TickDive(float DeltaSeconds);
	void EndDive();
	float GroundHeightBelow(const FVector& Location) const;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> WingLeft;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> WingRight;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Tail;

	bool bDiving = false;
	bool bDiveHit = false;
	float DiveEndTime = 0.f;
	FVector DiveDirection = FVector::ForwardVector;
	float CircleAngle = 0.f;
	float FlapPhase = 0.f;
};
