#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Core/MythTypes.h"
#include "Core/MythVisuals.h"
#include "MythEnemy.generated.h"

class UMythHealthComponent;
class UStaticMeshComponent;
class UPointLightComponent;
class UMaterialInstanceDynamic;
class UAnimSequence;
class AMythEnemyAIController;
class AMythEnemy;

/** Fired once when an enemy dies (bosses, arenas and summoners listen to it). */
DECLARE_MULTICAST_DELEGATE_OneParam(FMythEnemyDiedEvent, AMythEnemy*);

/**
 * Enemy with a squad role. Three archetypes from the bestiary:
 *  - Chaser  "Изъеденный рабочий" (ichor mutant): fast melee, explodes on death.
 *  - Shooter "Часовой Гильдии" (bronze automaton): ranged, keeps distance.
 *  - Tank    "Слепой страж" (chthonian): armored, blind but hears everything,
 *            weak point on its back.
 * Every enemy has a glowing weak point; hitting it staggers and interrupts attacks.
 *
 * Other archetypes (flyers, casters, summoners, shieldbearers, bosses) are subclasses
 * that override the virtual hooks below; see AI/MythBestiary.h for the full roster.
 */
UCLASS()
class MYTHFPS_API AMythEnemy : public ACharacter
{
	GENERATED_BODY()

public:
	AMythEnemy();

	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy", meta = (ExposeOnSpawn = true))
	EMythEnemyRole EnemyRole = EMythEnemyRole::Chaser;

	// --- Stats (filled from EnemyRole in BeginPlay, can be tweaked per instance) ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Stats") float MoveSpeed = 500.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Stats") float AttackRange = 170.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Stats") float PreferredDistance = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Stats") float AttackDamage = 14.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Stats") float AttackWindup = 0.45f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Stats") float AttackRecovery = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Stats") float AttackCooldown = 1.1f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Stats") float Knockback = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Stats") float ProjectileSpeed = 2600.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Stats") float SightRadius = 2600.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Stats") float HearingRange = 3000.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Stats") float WeakPointBonus = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Stats") bool bExplodesOnDeath = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Rewards") int32 ExperienceReward = 25;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Rewards") int32 IchorReward = 10;

	UMythHealthComponent* GetHealth() const { return Health; }
	bool IsDead() const;
	bool IsAttacking() const { return bAttacking; }
	bool IsStaggered() const;
	bool CanStartAttack() const;
	virtual FText GetDisplayName() const;

	/**
	 * Custom combat behaviour, called by the AI controller every tick while chasing a
	 * visible or remembered target. Return true when the enemy handled its own
	 * positioning and attacks; false falls back to the generic melee/ranged logic.
	 */
	virtual bool TickCombat(AMythEnemyAIController& AI, APawn* Target, bool bTargetVisible, float DeltaSeconds) { return false; }

	/** Flyers and bosses steer themselves instead of following the navmesh. */
	virtual bool UsesDirectSteering() const { return false; }

	/** Bosses get the big bar at the top of the screen instead of a floating one. */
	virtual bool IsBoss() const { return false; }

	/** Fired once on death. */
	FMythEnemyDiedEvent OnEnemyDied;

	/** Starts the telegraphed attack against the target. */
	void BeginAttack(AActor* Target);

	/** Cancels the current attack (stagger, death). */
	void InterruptAttack();

	/** Movement direction for direct steering when no navmesh exists. */
	FVector GetHeadLocation() const;

	/** Creature voice <VoiceSet><Kind> (Alert, Attack, Pain, Death) from the head, rate-limited. */
	void PlayVoice(const TCHAR* Kind, float Chance = 1.f);

	/** Voice set of this creature (Tools/gen/audio_voice.py): Ghoul, Harpy, Draugr, Navka, Scarab, Ushumgal. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Sound") FName VoiceSet = TEXT("Ghoul");

protected:
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	virtual void ApplyRoleDefaults();
	virtual void ExecuteAttack();
	void FinishAttack();
	virtual void Stagger(float Duration);
	/** Subclass hook, called from HandleDeath before rewards are paid out. */
	virtual void OnDied(AController* Killer) {}
	/** Applies speed and tints after a subclass has set up its primitive body in ApplyRoleDefaults. */
	void FinishRoleDefaults(const FLinearColor& BodyColor);
	/** Paints the skeletal body with the creature master (end of BuildRoleLook). */
	void ApplySkin(EMythSurface Skin, const FLinearColor& SkinColor, const FLinearColor& InRimColor);
	void DeathExplosion();

	// --- Skeletal body (Epic mannequin skeleton + original armor, horns, crystals) ---
	/** Swaps the primitive body for an animated skeletal one if the assets are installed. */
	virtual bool SetupSkeletalBody();
	virtual void BuildRoleLook();
	/** Attaches a component to a bone, keeping a placement given relative to the bone in character axes. */
	void AttachToBone(USceneComponent* Component, FName Bone, const FVector& Offset, const FRotator& Rotation, const FVector& Scale);
	/** Generated creature part (Art/Generated) at real size; returns nullptr if not installed. */
	UStaticMeshComponent* AddArtPart(const TCHAR* ArtName, FName Bone, const FVector& Offset, const FRotator& Rotation, float Scale, EMythSurface Surface, const FLinearColor& Color);
	UStaticMeshComponent* AddDecoration(UStaticMesh* InMesh, FName Bone, const FVector& Offset, const FRotator& Rotation, const FVector& SizeCm, EMythSurface Surface, const FLinearColor& Color);
	void PlayBodyAnim(UAnimSequence* Sequence, float DesiredDuration);
	void UpdateDeathDissolve();

	UFUNCTION()
	void HandleDeath(UMythHealthComponent* HealthComponent, AController* Killer);

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UMythHealthComponent> Health;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> HeadMesh;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> WeakPoint;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UPointLightComponent> WeakPointGlow;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> HeadMaterial;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Decorations;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> SkinMaterial;

	bool bSkeletal = false;
	float BodyScale = 1.f;
	float DeathTime = -1.f;
	FLinearColor RimColor = FLinearColor::Black;
	FLinearColor HeadColor = FLinearColor::White;
	TWeakObjectPtr<AActor> AttackTarget;
	bool bAttacking = false;
	float LastAttackEndTime = -1000.f;
	float StaggerUntil = -1000.f;
	float AttackStartTime = 0.f;
	float LastVoiceTime = -100.f;
	FTimerHandle AttackTimer;
};
