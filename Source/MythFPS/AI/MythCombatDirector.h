#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Core/MythTypes.h"
#include "MythCombatDirector.generated.h"

/**
 * Combat director from the design doc: keeps a mix of roles and never lets
 * everyone attack at once. Enemies must hold an attack token to strike.
 * Adaptive pacing: fewer tokens while the player is hurt or has just taken a beating
 * (a short "relax" beat), one more while she has been untouchable for a while.
 * Squad coordination: surround slots that spread waiting melee enemies around the
 * heroine (flanks first), cover claims so shooters don't stack in one spot, and
 * rate-limited alerts when one enemy spots her.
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

	/** The heroine lost this fraction of her max health (feeds the pacing). */
	void NotifyPlayerDamaged(float HealthFraction);
	/** True during the breather after she took heavy damage. */
	bool IsRelaxing() const;

	/** Where a melee enemy waiting for its turn should stand around the target. */
	FVector GetSurroundLocation(AActor* Requester, const AActor* Target, float Radius);
	void ReleaseSurroundSlot(AActor* Holder);

	/** Cover spots: a shooter claims one so the next picks another. */
	bool IsCoverClaimed(const FVector& Location, const AActor* Asker, float Radius = 160.f) const;
	void ClaimCover(AActor* Holder, const FVector& Location);
	void ReleaseCover(AActor* Holder);

	/** Rate limit for "I see her!" alerts (one per enemy every few seconds). */
	bool TryAlert(AActor* Caller);

	/** Frees everything an enemy holds (death, unpossess). */
	void ReleaseAll(AActor* Holder);

	UPROPERTY(EditAnywhere, Category = "Director") int32 MaxMeleeAttackers = 2;
	UPROPERTY(EditAnywhere, Category = "Director") int32 MaxRangedAttackers = 2;
	UPROPERTY(EditAnywhere, Category = "Director") float LowHealthThreshold = 0.35f;
	/** Damage (fraction of max health) within PressureWindow that triggers a breather. */
	UPROPERTY(EditAnywhere, Category = "Director") float RelaxDamageThreshold = 0.35f;
	UPROPERTY(EditAnywhere, Category = "Director") float PressureWindow = 4.f;
	UPROPERTY(EditAnywhere, Category = "Director") float RelaxDuration = 3.5f;
	/** Untouched this long at good health, the director allows one extra attacker. */
	UPROPERTY(EditAnywhere, Category = "Director") float DominatingTime = 9.f;

private:
	void Cleanup();
	bool IsPlayerStruggling() const;
	bool IsPlayerDominating() const;

	TMap<TWeakObjectPtr<AActor>, EMythEnemyRole> TokenHolders;
	TMap<TWeakObjectPtr<AActor>, int32> SurroundSlots;
	TMap<TWeakObjectPtr<AActor>, FVector> CoverClaims;
	TMap<TWeakObjectPtr<AActor>, float> LastAlertTimes;
	TArray<TPair<float, float>> RecentPlayerDamage;
	float RelaxUntil = -1000.f;
	float LastPlayerDamageTime = 0.f;
	float SurroundBaseYaw = 0.f;
	float LastSurroundUpdateTime = -1.f;
};
