#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/MythTypes.h"
#include "Core/MythVisuals.h"
#include "MythBossArena.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UStaticMesh;
class UPointLightComponent;
class AMythBoss;
class AMythEnemy;
class AMythFlame;
class AMythDressingActor;

/**
 * A ring of glowing stone that carries the heroine to a destination when she steps in.
 * Inactive portals are dark stone and do nothing.
 */
UCLASS()
class MYTHFPS_API AMythBossPortal : public AActor
{
	GENERATED_BODY()

public:
	AMythBossPortal();

	void SetDestination(const FVector& Location, const FRotator& Rotation) { Destination = Location; DestinationRotation = Rotation; }
	void SetActive(bool bInActive);
	bool IsActive() const { return bActive; }

	/** Fired after the player has been carried through. */
	DECLARE_MULTICAST_DELEGATE_OneParam(FMythPortalUsed, APawn*);
	FMythPortalUsed OnUsed;

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UPROPERTY(VisibleAnywhere, Category = "Portal")
	TObjectPtr<UBoxComponent> Trigger;

	UPROPERTY(VisibleAnywhere, Category = "Portal")
	TArray<TObjectPtr<UStaticMeshComponent>> Stones;

	UPROPERTY(VisibleAnywhere, Category = "Portal")
	TObjectPtr<UStaticMeshComponent> Veil;

	UPROPERTY(VisibleAnywhere, Category = "Portal")
	TObjectPtr<UPointLightComponent> Light;

	FVector Destination = FVector::ZeroVector;
	FRotator DestinationRotation = FRotator::ZeroRotator;
	bool bActive = false;
	float LastUseTime = -1000.f;
};

UENUM()
enum class EMythBossArenaState : uint8
{
	Dormant,    // waiting for the unlock condition
	Open,       // the portal in the level is lit
	Intro,      // the heroine has arrived, the boss is rising
	Fight,
	Victory
};

/**
 * Self-contained boss arena: builds a walled circular battleground away from the main
 * level, a portal that leads there (lit once ActivationEvent has happened and the area
 * is clear of enemies), the boss itself, braziers that flare up with each phase, and
 * the way back after victory. If the heroine dies or leaves, the fight resets.
 * Reports EventBossDefeated to the game mode and pays the boss reward (Spark points).
 */
UCLASS()
class MYTHFPS_API AMythBossArena : public AActor
{
	GENERATED_BODY()

public:
	AMythBossArena();

	virtual void Tick(float DeltaSeconds) override;

	/** Which boss lives here (defaults to the role's class from the bestiary). */
	UPROPERTY(EditAnywhere, Category = "Arena")
	TSubclassOf<AMythBoss> BossClass;

	UPROPERTY(EditAnywhere, Category = "Arena") float ArenaRadius = 2300.f;
	UPROPERTY(EditAnywhere, Category = "Arena") float WallHeight = 1000.f;

	/** Objective event that unlocks the portal (None: open from the start). */
	UPROPERTY(EditAnywhere, Category = "Arena") FName ActivationEvent;
	/** Also wait until no enemies are left alive in the level. */
	UPROPERTY(EditAnywhere, Category = "Arena") bool bRequireAreaCleared = true;

	/** World location/rotation of the portal into the arena, and where the way back leads. */
	UPROPERTY(EditAnywhere, Category = "Arena") FVector EntryPortalLocation = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, Category = "Arena") float EntryPortalYaw = 0.f;
	UPROPERTY(EditAnywhere, Category = "Arena") FVector ReturnLocation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "Arena") int32 SparkPointReward = 2;

	static const FName EventBossDefeated;

	EMythBossArenaState GetState() const { return State; }

protected:
	virtual void BeginPlay() override;

	void Build();
	/** Guardians, planters, fallen drums and debris around the court (instanced on Dressing). */
	void DressCourt(AMythDressingActor* Dressing, FRandomStream& Random);
	UStaticMeshComponent* AddPart(UStaticMesh* Mesh, const FVector& LocalCenter, const FVector& SizeCm, const FRotator& Rotation, EMythSurface Surface, const FLinearColor& Color, bool bCollision = true);
	bool IsUnlocked() const;
	bool IsPlayerInside() const;
	void SetState(EMythBossArenaState NewState);
	void SpawnBoss();
	void ResetFight();
	void HandleEntered(APawn* Player);
	void HandleBossPhase(AMythBoss* Boss, int32 NewPhase);
	void HandleBossDied(AMythEnemy* Enemy);
	void Toast(const FText& Message, const FLinearColor& Color);

	UPROPERTY(VisibleAnywhere, Category = "Arena")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Parts;

	UPROPERTY(Transient)
	TObjectPtr<AMythBossPortal> EntryPortal;

	UPROPERTY(Transient)
	TObjectPtr<AMythBossPortal> ExitPortal;

	UPROPERTY(Transient)
	TObjectPtr<AMythBoss> Boss;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UPointLightComponent>> BrazierLights;

	TArray<FVector> BrazierLocations;
	TArray<TWeakObjectPtr<AMythFlame>> BrazierFlames;
	/** Small fires that always burn in the brazier bowls (the phase flames flare up on top of them). */
	TArray<TWeakObjectPtr<AMythFlame>> IdleFlames;
	EMythBossArenaState State = EMythBossArenaState::Dormant;
	float StateTime = 0.f;
	float OutsideTime = 0.f;
};
