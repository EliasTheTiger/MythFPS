#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/MythInteractable.h"
#include "World/MythInteractableBase.h"
#include "World/Interaction/MythSwitchable.h"
#include "MythMechanisms.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class UMythHealthComponent;
class AMythFlame;
class AMythDoor;
enum class EMythSurface : uint8;

/** Shared helper: a collision-free or solid primitive part, sized in centimetres. */
namespace MythMechanismParts
{
	UStaticMeshComponent* Add(AActor* Owner, USceneComponent* Parent, UStaticMesh* Mesh, const FVector& Location, const FVector& SizeCm, const FRotator& Rotation, EMythSurface Surface, const FLinearColor& Color, bool bCollision);
}

/**
 * "Рычаг Гильдии": a bronze lever. Toggles its targets (gates, doors, chests),
 * or, when Momentary, fires them on every pull (spike traps).
 */
UCLASS()
class MYTHFPS_API AMythLever : public AMythInteractableBase
{
	GENERATED_BODY()

public:
	AMythLever();

	virtual void Tick(float DeltaSeconds) override;
	virtual FText GetInteractionPrompt_Implementation(APawn* InteractingPawn) const override;
	virtual bool CanInteract_Implementation(APawn* InteractingPawn) const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lever") TArray<TObjectPtr<AActor>> Targets;
	/** Sends "on" on every pull and springs back (for traps). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lever") bool bMomentary = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lever") float Cooldown = 0.8f;

	bool IsOn() const { return bOn; }

protected:
	virtual void BeginPlay() override;
	virtual void OnInteract(APawn* InteractingPawn, UMythProgressionSubsystem* Progression) override;

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USceneComponent> HandlePivot;

	bool bOn = false;
	float LastPullTime = -1000.f;
	float HandleAngle = -40.f;
};

/**
 * A wooden door with bronze bands. [E] opens it away from the heroine and closes it.
 * Optionally locked: a key from the satchel opens it once and for good.
 * Levers can open and close it too.
 */
UCLASS()
class MYTHFPS_API AMythDoor : public AMythInteractableBase, public IMythSwitchable
{
	GENERATED_BODY()

public:
	AMythDoor();

	virtual void Tick(float DeltaSeconds) override;
	virtual FText GetInteractionPrompt_Implementation(APawn* InteractingPawn) const override;
	virtual bool CanInteract_Implementation(APawn* InteractingPawn) const override;
	virtual void SetSwitchedOn(bool bOn, AActor* Source) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door") FVector2D DoorSize = FVector2D(170.f, 260.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door") FName RequiredKey;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door") FText KeyName;
	/** Knowledge (from a studied document) needed to work the lock. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door") FName RequiredKnowledge;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door") FText KnowledgeHint;

	bool IsOpen() const { return bOpen; }
	bool LacksKnowledge() const;
	bool IsLocked() const { return !RequiredKey.IsNone() && !bUnlocked; }

protected:
	virtual void BeginPlay() override;
	virtual void OnInteract(APawn* InteractingPawn, UMythProgressionSubsystem* Progression) override;
	void SetOpen(bool bNewOpen, const FVector& FromLocation);

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USceneComponent> Hinge;

	bool bOpen = false;
	bool bUnlocked = false;
	float OpenSign = 1.f;
	float Angle = 0.f;
	float LastToggleTime = -1000.f;
};

/**
 * Ties several sources (braziers, plates, levers) together: when RequiredInputs
 * of them are on, the targets switch on. Latched relays stay solved.
 */
UCLASS()
class MYTHFPS_API AMythSwitchRelay : public AActor, public IMythSwitchable
{
	GENERATED_BODY()

public:
	AMythSwitchRelay();

	virtual void SetSwitchedOn(bool bOn, AActor* Source) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Relay") TArray<TObjectPtr<AActor>> Targets;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Relay") int32 RequiredInputs = 3;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Relay") bool bLatch = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Relay") FText SolvedMessage;

	int32 GetActiveInputs() const { return ActiveSources.Num(); }
	bool IsSolved() const { return bSolved; }

private:
	TArray<TWeakObjectPtr<AActor>> ActiveSources;
	bool bSolved = false;
};

/**
 * Worn flagstone with ichor runes that sinks under weight and powers its targets
 * while pressed. The heroine alone (50) is too light for the default 100:
 * carry a stone block (120) or two crates onto it.
 */
UCLASS()
class MYTHFPS_API AMythWeightPlate : public AActor, public IMythInteractable
{
	GENERATED_BODY()

public:
	AMythWeightPlate();

	virtual void Tick(float DeltaSeconds) override;
	virtual FText GetInteractionPrompt_Implementation(APawn* InteractingPawn) const override;
	virtual bool CanInteract_Implementation(APawn* InteractingPawn) const override { return false; }
	virtual void Interact_Implementation(APawn* InteractingPawn) override {}

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plate") TArray<TObjectPtr<AActor>> Targets;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plate") float RequiredWeight = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Plate") FVector2D PlateSize = FVector2D(180.f, 180.f);

	bool IsPressed() const { return bPressed; }
	float GetCurrentWeight() const { return CurrentWeight; }

protected:
	virtual void BeginPlay() override;
	float MeasureWeight() const;

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USceneComponent> PlateTop;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UPointLightComponent> Light;

	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Runes;

	bool bPressed = false;
	float CurrentWeight = 0.f;
	float SinkAlpha = 0.f;
	float MeasureAccumulator = 0.f;
};

/**
 * Bronze brazier on a tripod. Any fire lights it: the Spark's Forge Heat (Q),
 * a pot of Greek fire, burning ichor, an explosion. Lit, it powers its targets.
 */
UCLASS()
class MYTHFPS_API AMythFireBowl : public AActor, public IMythInteractable
{
	GENERATED_BODY()

public:
	AMythFireBowl();

	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	virtual FText GetInteractionPrompt_Implementation(APawn* InteractingPawn) const override;
	virtual bool CanInteract_Implementation(APawn* InteractingPawn) const override { return false; }
	virtual void Interact_Implementation(APawn* InteractingPawn) override {}

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Brazier") TArray<TObjectPtr<AActor>> Targets;

	void Light(AController* InInstigator);
	bool IsLit() const { return bLit; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UMythHealthComponent> Health;

	UPROPERTY(Transient) TObjectPtr<AMythFlame> Flame;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Coals;

	bool bLit = false;
};

/**
 * A small stone building made in code: a storeroom behind a bronze portcullis
 * (opened by a lever, plate or relay) or a hut with a wooden door (optionally locked).
 * Local +X is the front.
 */
UCLASS()
class MYTHFPS_API AMythSmallBuilding : public AActor, public IMythSwitchable
{
	GENERATED_BODY()

public:
	AMythSmallBuilding();

	virtual void Tick(float DeltaSeconds) override;
	virtual void SetSwitchedOn(bool bOn, AActor* Source) override;

	/** X = depth, Y = width, Z = wall height. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building") FVector Size = FVector(500.f, 600.f, 330.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building") float DoorWidth = 180.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building") float DoorHeight = 260.f;
	/** true: bronze portcullis; false: wooden door. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building") bool bPortcullis = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building") FName DoorKey;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building") FText DoorKeyName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building") FName DoorPersistentId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building") FText DoorName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building") FName DoorKnowledge;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building") FText DoorKnowledgeHint;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Building") FLinearColor WallColor = FLinearColor(0.42f, 0.38f, 0.33f);

	bool IsGateOpen() const { return bGateOpen; }
	AMythDoor* GetDoor() const { return Door.Get(); }

protected:
	virtual void BeginPlay() override;
	void Build();

	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USceneComponent> GateRoot;

	TWeakObjectPtr<AMythDoor> Door;
	bool bGateOpen = false;
	float GateAlpha = 0.f;
};
