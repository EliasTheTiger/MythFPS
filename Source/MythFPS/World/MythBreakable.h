#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MythBreakable.generated.h"

class UStaticMeshComponent;
class UStaticMesh;
class UMythHealthComponent;
class AMythFlame;

UENUM(BlueprintType)
enum class EMythBreakableKind : uint8
{
	Column,      // stack of marble drums; only explosions topple it
	Amphora,     // clay jar; shatters from any hit, may hold ichor
	Crate,       // Guild crate of planks
	Statue,      // marble figure on a plinth: breaks into head / torso / limbs, the head rolls
	WallSection, // ruined wall of ashlar blocks: explosions and heavy blows knock out blocks locally
	Barricade,   // Guild planks between two posts: hits chip planks off one by one, fire burns it down
	Brazier,     // bronze bowl on a tripod: knocked over, it spills coals that set grass on fire
	UrnCluster   // a few clay urns: each one breaks on its own
};

/**
 * Destructible prop built from physics pieces. Intact it is static cover;
 * when broken, every piece becomes a rigid body thrown away from the blast,
 * so falling drums can crush the arena layout and block or open paths.
 * Wall sections, barricades and urn clusters break locally (block by block,
 * plank by plank, urn by urn). All debris goes through UMythDebrisSubsystem
 * (global budget, freeze, sink and clean-up). Poly Haven props are used for the
 * intact look when installed (MythVisuals::PropMesh); a broken single-mesh prop
 * is swapped for primitive chunks tinted the same way.
 */
UCLASS()
class MYTHFPS_API AMythBreakable : public AActor
{
	GENERATED_BODY()

public:
	AMythBreakable();

	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breakable") EMythBreakableKind Kind = EMythBreakableKind::Column;
	/** 0 = default height for the kind (column 500, statue 300, wall 200, barricade 160). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breakable") float Height = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breakable") float Radius = 55.f;
	/** Length of wall sections and barricades (cm, along the actor's X axis). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breakable") float Width = 0.f;
	/** Thickness of wall sections (cm, along Y). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breakable") float Thickness = 70.f;
	/** Urns in an urn cluster. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breakable") int32 Count = 4;
	/** Variation seed (statue pose, missing blocks, urn shapes). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breakable") int32 Seed = 0;
	/** Stone tint for statues and wall sections (black = kind default). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breakable") FLinearColor Tint = FLinearColor::Black;
	/** Brazier fire colour (ember or ichor). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breakable") FLinearColor FireColor = FLinearColor(1.0f, 0.35f, 0.05f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breakable") bool bContainsIchor = false;

	/** Surface preset for wall sections (EMythSurface as uint8; 255 = Stone). Not a UPROPERTY: EMythSurface is not a UENUM. */
	uint8 WallSurface = 255;

	bool IsBroken() const { return bBroken; }

	/** Sets a flammable prop (barricade) on fire. Called by UMythFireSubsystem::IgniteAt and fire damage. */
	void Ignite(AController* InInstigator);
	bool IsBurning() const { return bBurning; }

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION()
	void HandleBroken(UMythHealthComponent* HealthComponent, AController* Killer);

	UFUNCTION()
	void HandleHealthChanged(UMythHealthComponent* HealthComponent, float NewHealth, float Delta, AActor* DamageCauser);

	void BuildPieces();
	UStaticMeshComponent* AddPiece(UStaticMesh* Mesh, const FVector& Location, const FVector& Scale, const FRotator& Rotation = FRotator::ZeroRotator);
	void Shatter(const FVector& FromLocation, float Strength);

	/** Kind-specific builders. */
	void BuildColumn();
	void BuildAmphora();
	void BuildCrate();
	void BuildStatue();
	void BuildWallSection();
	void BuildBarricade();
	void BuildBrazier();
	void BuildUrnCluster();

	/** Places a Poly Haven prop standing on Location (local), scaled so its height is TargetHeight (<= 0: real size). */
	UStaticMeshComponent* AddPropPiece(UStaticMesh* Mesh, const FVector& Location, float TargetHeight, float Yaw);
	/** Replaces intact single-mesh props by primitive chunks (called right before Shatter simulates). */
	void SwapPropsForChunks();
	/** Detaches a piece and throws it (registers it with the debris budget). */
	void ThrowPiece(UStaticMeshComponent* Piece, const FVector& FromLocation, float Speed);
	/** Clay / wood / stone shards around a local point. */
	void AddShards(const FVector& LocalCenter, int32 Num, float Spread, bool bWood, const FLinearColor& Color, TArray<UStaticMeshComponent*>& OutShards);

	// --- Local breaking (wall blocks, barricade planks, urns) ---
	struct FUnit
	{
		TArray<int32> PieceIndices;
		int32 Row = 0;
		float MinX = 0.f;
		float MaxX = 0.f;
		float HitPoints = 60.f;
		bool bIntact = true;
	};
	int32 FindUnit(const UPrimitiveComponent* Component) const;
	int32 FindNearestUnit(const FVector& WorldLocation) const;
	void BreakUnit(int32 UnitIndex, const FVector& FromLocation, float Speed);
	void DropUnsupportedBlocks(const FVector& FromLocation);
	int32 CountIntactUnits() const;
	float TakeLocalDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser);

	void AddStatueChunks();
	void AddCratePlanks();
	int32 GetPlankCount() const;
	void SpillCoals();
	void CheckBurning();
	void BreakFeedback(const FVector& Location, float Size);

	UPROPERTY(VisibleAnywhere, Category = "Breakable")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Breakable")
	TObjectPtr<UMythHealthComponent> Health;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Pieces;

	/** Intact Poly Haven meshes that are swapped for chunks when the prop breaks. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> PropPieces;

	/** Brazier coals (thrown on break, then they set the ground alight). */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Coals;

	UPROPERTY(Transient)
	TObjectPtr<AMythFlame> Flame;

private:
	float GetEffectiveHeight() const;
	float GetEffectiveWidth() const;
	FLinearColor GetStoneTint(const FLinearColor& Default) const;

	TArray<FUnit> Units;
	bool bBroken = false;
	bool bBuilt = false;
	bool bBurning = false;
	bool bBust = false;
	/** The first N pieces (plinths) stay in place when the prop breaks. */
	int32 AnchoredPieces = 0;
	int32 HeadPiece = INDEX_NONE;
	float FigureBottom = 0.f;
	float FigureHeight = 0.f;
	int32 TotalPlanks = 0;
	FVector LastHitLocation = FVector::ZeroVector;
	float LastHitStrength = 1.f;
	double LastChipTime = -10.0;
	TWeakObjectPtr<AController> FireInstigator;
	/** Seconds of rain on the burning barricade; put out at 2 s. */
	float RainExposure = 0.f;
	FTimerHandle BurnTimer;
	FTimerHandle CoalTimer;
};
