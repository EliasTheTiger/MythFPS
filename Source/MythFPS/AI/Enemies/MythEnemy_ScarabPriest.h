#pragma once

#include "CoreMinimal.h"
#include "AI/MythEnemy.h"
#include "MythEnemy_ScarabPriest.generated.h"

/**
 * "Жрец скарабеев" (Egyptian): a desiccated priest of a sun cult that outlived its god.
 * Artillery: lobs arcing curse orbs that burst on impact (stay mobile, don't hide in
 * one spot), every third cast is a fan of three. Fragile up close, so when the heroine
 * gets near it sand-steps away in a swirl of dust (cooldown). Weak point: the golden
 * scarab on its brow; hitting it interrupts the cast.
 */
UCLASS()
class MYTHFPS_API AMythEnemy_ScarabPriest : public AMythEnemy
{
	GENERATED_BODY()

public:
	AMythEnemy_ScarabPriest();

	virtual FText GetDisplayName() const override;
	virtual bool TickCombat(AMythEnemyAIController& AI, APawn* Target, bool bTargetVisible, float DeltaSeconds) override;

	UPROPERTY(EditAnywhere, Category = "Enemy|Priest") float BlinkTriggerDistance = 650.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Priest") float BlinkCooldown = 7.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Priest") float OrbBlastRadius = 260.f;

protected:
	virtual void ApplyRoleDefaults() override;
	virtual void BuildRoleLook() override;
	virtual void ExecuteAttack() override;

	void LaunchOrb(const FVector& Muzzle, const FVector& TargetPoint);
	bool TrySandStep(const FVector& AwayFrom);

	int32 CastCount = 0;
	float LastBlinkTime = -1000.f;
};
