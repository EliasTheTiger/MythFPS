#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Perception/AIPerceptionTypes.h"
#include "MythEnemyAIController.generated.h"

class AMythEnemy;
class UAISenseConfig_Sight;
class UAISenseConfig_Hearing;

UENUM(BlueprintType)
enum class EMythAIState : uint8
{
	Idle,
	Chase,
	Search,
	Dead
};

/**
 * Lightweight state machine for enemies: idle wandering, chasing with sight and
 * hearing, attack-token negotiation with the combat director, role-specific
 * positioning (shooters keep distance and strafe, chasers circle while waiting),
 * and searching the last known position.
 * Uses navmesh pathfinding when the level has one, otherwise steers directly.
 */
UCLASS()
class MYTHFPS_API AMythEnemyAIController : public AAIController
{
	GENERATED_BODY()

public:
	AMythEnemyAIController();

	virtual void Tick(float DeltaSeconds) override;

	void NotifyDamaged(APawn* Attacker);
	void HandlePawnDeath();
	/** A squadmate spotted the heroine: come and fight (close) or go and look (far). */
	void ReceiveAlert(APawn* Threat, const FVector& Location, float Distance);

	EMythAIState GetAIState() const { return AIState; }

	// --- Helpers for enemies with custom combat (AMythEnemy::TickCombat) ---

	/** Walks (navmesh) or steers (no navmesh, flyers, bosses) toward a point. */
	void MoveTowardLocation(const FVector& Destination, float AcceptanceRadius);
	void StopMoving();
	bool HasLineOfSightTo(const AActor* Other) const;
	/** Asks the combat director for a token and starts the telegraphed attack. */
	bool TryBeginAttack(APawn* Victim);
	APawn* GetTargetPawn() const { return Target.Get(); }
	FVector GetLastKnownTargetLocation() const { return LastKnownTargetLocation; }
	/** Randomly flips every couple of seconds: use it to strafe left/right. */
	float GetStrafeSign() const { return StrafeSign; }

protected:
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;

	UFUNCTION()
	void HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);

	void SetAIState(EMythAIState NewState);
	void SetTarget(APawn* NewTarget);
	void TickIdle(float DeltaSeconds);
	void TickChase(float DeltaSeconds);
	void TickSearch(float DeltaSeconds);

	/** Shooters: find cover, hide, step out to shoot, hide again. Returns true while it drives movement. */
	bool TickCoverTactics(APawn* Victim, bool bVisible, float Distance);
	void DropCover();
	/** Sidestep when she aims and fires at us. */
	void TryReactiveEvade(APawn* Victim, const FVector& Side);
	/** Tells nearby idle or searching squadmates where she is. */
	void AlertSquad(APawn* Threat);

	bool HasNavigation() const;
	/** Navmesh pathing is used only when it exists and the pawn walks. */
	bool UsesNavigation() const;
	bool IsValidTarget(const APawn* Candidate) const;

	UPROPERTY(VisibleAnywhere, Category = "AI")
	TObjectPtr<UAISenseConfig_Sight> SightConfig;

	UPROPERTY(VisibleAnywhere, Category = "AI")
	TObjectPtr<UAISenseConfig_Hearing> HearingConfig;

	UPROPERTY(EditAnywhere, Category = "AI") float WanderRadius = 600.f;
	UPROPERTY(EditAnywhere, Category = "AI") float LoseTargetTime = 6.f;
	UPROPERTY(EditAnywhere, Category = "AI") float SearchDuration = 7.f;

private:
	TWeakObjectPtr<AMythEnemy> Enemy;
	TWeakObjectPtr<APawn> Target;
	EMythAIState AIState = EMythAIState::Idle;
	FVector HomeLocation = FVector::ZeroVector;
	FVector LastKnownTargetLocation = FVector::ZeroVector;
	FVector MoveGoal = FVector::ZeroVector;
	float MoveAcceptance = 50.f;
	bool bHasMoveGoal = false;
	float LastSeenTime = -1000.f;
	float StateEnterTime = 0.f;
	float NextWanderTime = 0.f;
	float NextRepathTime = 0.f;
	float StrafeSign = 1.f;
	float NextStrafeFlipTime = 0.f;

	// Squad and tactics
	float LastDamagedTime = -1000.f;
	float LastEvadeRollShotTime = -1000.f;
	float ZigzagPhase = 0.f;
	FVector CoverLocation = FVector::ZeroVector;
	FVector PeekLocation = FVector::ZeroVector;
	bool bHasCover = false;
	bool bPeeking = false;
	float CoverPhaseUntil = 0.f;
	float NextCoverSearchTime = 0.f;
	float NextCoverCheckTime = 0.f;
};
