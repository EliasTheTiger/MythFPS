#pragma once

#include "CoreMinimal.h"
#include "AI/Bosses/MythBoss.h"
#include "MythBoss_Ushumgal.generated.h"

UENUM()
enum class EUshumgalMove : uint8
{
	None,
	Slam,     // ground slam + shockwave ring (jump it)
	Charge,   // horned rush across the arena, winded afterwards
	Volley,   // fan of burning cedar-sap bolts (phase 2+)
	Geysers,  // telegraphed eruptions under the heroine (phase 2+)
	Summon,   // calls the guardians of the forest (phase 2+)
	Leap      // leaps onto the heroine, lands with a slam (phase 3)
};

/**
 * "Ушумгаль, Страж кедровых врат" (Mesopotamian): a colossal guardian of the sacred
 * cedar forest, bound by the gods to keep the gates. Lion-faced, wearing the horned
 * tiara of divinity, a lapis beard, bark-plated hide bristling with cedar spikes.
 *
 * Phase 1 (100-66%): slams with a shockwave ring and horned charges.
 *   Weak point: the gem on the tiara (head).
 * Phase 2 (66-33%): adds burning sap volleys, eruptions under your feet and summons
 *   forest guardians. The tiara gem dims, the lapis core on its back opens.
 * Phase 3 (33-0%): enraged. Faster, leaps onto the heroine, double shockwaves,
 *   eruptions in clusters, harpies from the sky. The heart in its chest is bared.
 * Every phase change is an invulnerable roar that throws the heroine back.
 */
UCLASS()
class MYTHFPS_API AMythBoss_Ushumgal : public AMythBoss
{
	GENERATED_BODY()

public:
	AMythBoss_Ushumgal();

	virtual FText GetDisplayName() const override;
	virtual FText GetBossTitle() const override;
	virtual bool TickCombat(AMythEnemyAIController& AI, APawn* Target, bool bTargetVisible, float DeltaSeconds) override;

	UPROPERTY(EditAnywhere, Category = "Boss|Ushumgal") float SlamRange = 480.f;
	UPROPERTY(EditAnywhere, Category = "Boss|Ushumgal") float ChargeSpeed = 1700.f;
	UPROPERTY(EditAnywhere, Category = "Boss|Ushumgal") int32 MaxAdds = 4;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void ApplyRoleDefaults() override;
	virtual void BuildRoleLook() override;
	virtual void ExecuteAttack() override;
	virtual void OnDied(AController* Killer) override;
	virtual void OnPhaseTransitionBegin(int32 NewPhase) override;
	virtual void OnPhaseStarted(int32 NewPhase) override;

	void StartMove(EUshumgalMove Move, APawn* Target);
	void DoSlam(float DamageScale);
	void SecondShockwave();
	void DoVolley(AActor* Target);
	void DoGeysers(AActor* Target);
	void DoSummon();
	void StartLeap(AActor* Target);
	void Land();
	void TickCharge(float DeltaSeconds);
	void EndMoveWithRecovery(float Recovery);
	void PlaceWeakPointForPhase(int32 ForPhase);
	int32 CountLivingAdds();
	UStaticMeshComponent* AddPrimitivePart(UStaticMesh* InMesh, const FVector& Location, const FRotator& Rotation, const FVector& SizeCm, EMythSurface Surface, const FLinearColor& Color);

	EUshumgalMove CurrentMove = EUshumgalMove::None;
	float NextChargeTime = 0.f;
	float NextVolleyTime = 0.f;
	float NextGeyserTime = 0.f;
	float NextSummonTime = 0.f;
	float NextLeapTime = 0.f;

	bool bCharging = false;
	bool bChargeHit = false;
	float ChargeStartTime = 0.f;
	float ChargeEndTime = 0.f;
	FVector ChargeDirection = FVector::ForwardVector;

	bool bLeaping = false;
	float LeapStartTime = 0.f;

	TArray<TWeakObjectPtr<AMythEnemy>> Adds;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> PrimitiveParts;
};
