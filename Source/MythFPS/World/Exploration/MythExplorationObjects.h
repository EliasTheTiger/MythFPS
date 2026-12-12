#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/MythInteractable.h"
#include "World/MythInteractableBase.h"
#include "Core/MythTypes.h"
#include "Core/MythVisuals.h"
#include "MythExplorationObjects.generated.h"

class USphereComponent;
class UBoxComponent;
class UStaticMeshComponent;
class UPointLightComponent;
class UMythHealthComponent;
class AMythRunePuzzle;

/**
 * "Место силы": a landmark discovered by walking up to it. A pillar of light
 * guides the heroine until she arrives; discovery gives experience, an optional
 * Codex entry and sends PersistentId as an objective event (encounters can wake on it).
 */
UCLASS()
class MYTHFPS_API AMythPointOfInterest : public AActor
{
	GENERATED_BODY()

public:
	AMythPointOfInterest();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Exploration") FName PersistentId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Exploration") FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Exploration") FMythCodexEntry CodexEntry;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Exploration") int32 ExperienceReward = 30;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Exploration") float DiscoveryRadius = 700.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Exploration") FLinearColor BeaconColor = FLinearColor(1.0f, 0.78f, 0.3f);

	bool IsDiscovered() const { return bDiscovered; }

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	void Discover(APawn* Discoverer);
	void SetBeaconVisible(bool bVisible);

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USphereComponent> Trigger;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> Beacon;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UPointLightComponent> BeaconLight;

	bool bDiscovered = false;
};

/**
 * "Осколок бога": a floating shard of a dead god's body. Hidden off the compass;
 * the Spark resonates when one is near. Every third shard gives a Spark Point.
 */
UCLASS()
class MYTHFPS_API AMythGodShard : public AActor
{
	GENERATED_BODY()

public:
	AMythGodShard();

	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Exploration") FName PersistentId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Exploration") int32 ExperienceReward = 20;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Exploration") float DivinityReward = 2.f;

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USphereComponent> Pickup;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USceneComponent> Pivot;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> Upper;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> Lower;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UPointLightComponent> Light;

	float Phase = 0.f;
	bool bCollected = false;
};

/**
 * "Врата Сплетения": a stone arch with a membrane of ichor that carries the heroine
 * between regions. Can sleep until an objective event or a progression key wakes it.
 */
UCLASS()
class MYTHFPS_API AMythZoneGate : public AMythInteractableBase
{
	GENERATED_BODY()

public:
	AMythZoneGate();

	virtual void Tick(float DeltaSeconds) override;
	virtual FText GetInteractionPrompt_Implementation(APawn* InteractingPawn) const override;
	virtual bool CanInteract_Implementation(APawn* InteractingPawn) const override;

	/** Region display name shown in the prompt. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gate") FText DestinationName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gate") FTransform Destination;
	/** Wakes when the game mode has seen this objective event... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gate") FName RequiredEvent;
	/** ...or when this progression key is set (e.g. a landmark discovered). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gate") FName RequiredKey;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gate") FText LockedHint;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gate") FLinearColor MembraneColor = FLinearColor(0.1f, 0.95f, 0.8f);

	bool IsAwake() const;

protected:
	virtual void BeginPlay() override;
	virtual void OnInteract(APawn* InteractingPawn, UMythProgressionSubsystem* Progression) override;
	void RefreshAwakeState(bool bAnnounce);
	FName GetUnlockKey() const;

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> PillarLeft;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> PillarRight;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> Lintel;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> Threshold;

	bool bAwake = false;
	bool bVisualsApplied = false;
	float Pulse = 0.f;
};

/**
 * Hidden stone slab that sinks into the ground when opened by a puzzle,
 * a pressure plate or script. Remembers being open.
 */
UCLASS()
class MYTHFPS_API AMythSecretDoor : public AActor
{
	GENERATED_BODY()

public:
	AMythSecretDoor();

	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Secret") FName PersistentId;
	/** Size of the slab in cm (X = thickness, Y = width, Z = height). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Secret") FVector DoorSize = FVector(60.f, 320.f, 300.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Secret") FLinearColor Color = FLinearColor(0.45f, 0.43f, 0.40f);
	/** Sent to the game mode when the door opens (encounters can wake on it). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Secret") FName ObjectiveEvent;

	EMythSurface Surface = EMythSurface::Stone;

	UFUNCTION(BlueprintCallable, Category = "Secret")
	void Open(bool bInstant = false);

	bool IsOpen() const { return bOpen; }

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> Slab;

	bool bOpen = false;
	float OpenAlpha = 0.f;
};

/** Worn flagstone that opens a secret door when the heroine steps on it. */
UCLASS()
class MYTHFPS_API AMythPressurePlate : public AActor
{
	GENERATED_BODY()

public:
	AMythPressurePlate();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Secret") TObjectPtr<AMythSecretDoor> Door;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Secret") FVector2D PlateSize = FVector2D(160.f, 160.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Secret") FText Message;

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UBoxComponent> Trigger;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> Plate;

	bool bPressed = false;
};

/**
 * Standing stone with a carved rune. Any hit (sling, bolt, fire) wakes the rune
 * for a few seconds; wake all runes of a puzzle together to solve it.
 */
UCLASS()
class MYTHFPS_API AMythRuneStone : public AActor, public IMythInteractable
{
	GENERATED_BODY()

public:
	AMythRuneStone();

	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	virtual void Tick(float DeltaSeconds) override;

	virtual FText GetInteractionPrompt_Implementation(APawn* InteractingPawn) const override;
	virtual bool CanInteract_Implementation(APawn* InteractingPawn) const override { return false; }
	virtual void Interact_Implementation(APawn* InteractingPawn) override {}

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune") TObjectPtr<AMythRunePuzzle> Puzzle;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune") FLinearColor RuneColor = FLinearColor(0.1f, 0.95f, 0.8f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune") float StoneHeight = 260.f;

	bool IsLit() const;
	float GetLitTime() const { return LitTime; }
	/** Keeps the rune burning forever (puzzle solved). */
	void LockLit();

protected:
	virtual void BeginPlay() override;
	void ApplyGlow(float Strength);

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> Stone;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> Glyph;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UPointLightComponent> Light;

	float LitTime = -1000.f;
	bool bLocked = false;
	float LastGlow = -1.f;
};

/** Ties rune stones to a secret door: all runes awake within Window seconds opens it. */
UCLASS()
class MYTHFPS_API AMythRunePuzzle : public AActor
{
	GENERATED_BODY()

public:
	AMythRunePuzzle();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune") FName PersistentId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune") TArray<TObjectPtr<AMythRuneStone>> Runes;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune") TObjectPtr<AMythSecretDoor> Door;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune") float Window = 8.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Rune") FText SolvedMessage;

	void NotifyRuneLit(AMythRuneStone* Rune);
	bool IsSolved() const { return bSolved; }
	float GetWindow() const { return Window; }

protected:
	virtual void BeginPlay() override;
	void Solve(bool bInstant);

	bool bSolved = false;
};

/**
 * "Треснувшая кладка": a weak wall hiding a niche. Only an explosion
 * (ichor bolt, ichor pool, a bursting worker) brings it down.
 */
UCLASS()
class MYTHFPS_API AMythCrackedWall : public AActor, public IMythInteractable
{
	GENERATED_BODY()

public:
	AMythCrackedWall();

	virtual FText GetInteractionPrompt_Implementation(APawn* InteractingPawn) const override;
	virtual bool CanInteract_Implementation(APawn* InteractingPawn) const override { return false; }
	virtual void Interact_Implementation(APawn* InteractingPawn) override {}

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Secret") FName PersistentId;
	/** X = thickness, Y = width, Z = height. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Secret") FVector WallSize = FVector(60.f, 260.f, 260.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Secret") FLinearColor Color = FLinearColor(0.38f, 0.35f, 0.31f);

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void HandleBroken(UMythHealthComponent* HealthComponent, AController* Killer);

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> Wall;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> Crack;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UMythHealthComponent> Health;
};
