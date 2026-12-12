#pragma once

#include "CoreMinimal.h"
#include "AI/MythEnemy.h"
#include "MythEnemy_NavkaWitch.generated.h"

/**
 * "Навья ворожея" (Slavic): a marsh witch who calls up the navki, the restless dead.
 * Keeps far back behind her summons and backs away from the heroine.
 * Summoning is a long, glowing channel: hit her weak point (the wreath of corpse-lights)
 * to break it. With enough dead around her she throws slow will-o'-wisps instead.
 * Her navki are bound to her: kill the witch and they collapse.
 */
UCLASS()
class MYTHFPS_API AMythEnemy_NavkaWitch : public AMythEnemy
{
	GENERATED_BODY()

public:
	AMythEnemy_NavkaWitch();

	virtual FText GetDisplayName() const override;
	virtual bool TickCombat(AMythEnemyAIController& AI, APawn* Target, bool bTargetVisible, float DeltaSeconds) override;

	UPROPERTY(EditAnywhere, Category = "Enemy|Witch") int32 MaxMinions = 4;
	UPROPERTY(EditAnywhere, Category = "Enemy|Witch") int32 MinionsPerSummon = 2;
	UPROPERTY(EditAnywhere, Category = "Enemy|Witch") float SummonCooldown = 10.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Witch") float SummonChannelTime = 1.6f;

protected:
	virtual void ApplyRoleDefaults() override;
	virtual void BuildRoleLook() override;
	virtual void ExecuteAttack() override;
	virtual void OnDied(AController* Killer) override;
	virtual void Tick(float DeltaSeconds) override;

	int32 CountLivingMinions();
	void SummonMinions();
	void ThrowWisp(AActor* Target);

	TArray<TWeakObjectPtr<AMythEnemy>> Minions;
	float LastSummonTime = -1000.f;
	bool bChannelingSummon = false;
	float BaseWindup = 0.7f;
};
