#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Core/MythTypes.h"
#include "MythCombatDirector.generated.h"

/**
 * Combat director from the design doc: keeps a mix of roles and never lets
 * everyone attack at once. Enemies must hold an attack token to strike.
 * Adaptive: grants fewer tokens while the player is on low health.
 */
UCLASS()
class MYTHFPS_API UMythCombatDirector : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UMythCombatDirector* Get(const UObject* WorldContextObject);

	bool RequestAttackToken(AActor* Requester, EMythEnemyRole Role);
	void ReleaseAttackToken(AActor* Holder);
	bool HasToken(const AActor* Holder) const;

	/** 0..1, how hard the director is pushing right now (for music, spawns). */
	float GetIntensity() const;

	UPROPERTY(EditAnywhere, Category = "Director") int32 MaxMeleeAttackers = 2;
	UPROPERTY(EditAnywhere, Category = "Director") int32 MaxRangedAttackers = 2;
	UPROPERTY(EditAnywhere, Category = "Director") float LowHealthThreshold = 0.35f;

private:
	void Cleanup();
	bool IsPlayerStruggling() const;

	TMap<TWeakObjectPtr<AActor>, EMythEnemyRole> TokenHolders;
};
