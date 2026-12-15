#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MythGrassField.generated.h"

class UInstancedStaticMeshComponent;
class AMythFlame;

/**
 * A field of dry grass simulated as a fire grid. Thousands of instanced blades
 * sway in the wind (foliage material); cells catch fire from Spark fire and
 * explosions, spread downwind, hurt anyone standing in them and leave ash.
 */
UCLASS()
class MYTHFPS_API AMythGrassField : public AActor
{
	GENERATED_BODY()

public:
	AMythGrassField();

	virtual void Tick(float DeltaSeconds) override;

	/** Half size of the field in cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grass") FVector2D HalfExtent = FVector2D(800.f, 500.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grass") float CellSize = 160.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grass") int32 BladesPerCell = 14;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grass") float BladeHeight = 70.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grass") FLinearColor Color = FLinearColor(0.42f, 0.36f, 0.16f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fire") float BurnDuration = 4.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fire") float SpreadChancePerSecond = 0.9f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fire") float DamagePerSecond = 14.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fire") int32 MaxFlames = 36;
	/** Burn speed multiplier under a full downpour (cells burn out this much faster; no spreading in rain). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fire") float RainBurnoutMultiplier = 3.5f;

	void IgniteSphere(const FVector& Location, float Radius, AController* InInstigator);
	int32 GetBurningCellCount() const { return BurningCount; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, Category = "Grass")
	TObjectPtr<UInstancedStaticMeshComponent> Blades;

private:
	enum class ECellState : uint8 { Fresh, Burning, Burnt };

	struct FCell
	{
		ECellState State = ECellState::Fresh;
		float BurnTime = 0.f;
		int32 FirstInstance = 0;
		int32 NumInstances = 0;
		TWeakObjectPtr<AMythFlame> Flame;
	};

	void BuildBlades();
	void IgniteCell(int32 Index);
	void SetCellVisual(int32 Index, float Burn, float HeightScale);
	FVector CellCenter(int32 Index) const;
	int32 CellIndex(int32 X, int32 Y) const { return Y * CellsX + X; }

	TArray<FCell> Cells;
	TArray<FTransform> BaseTransforms;
	int32 CellsX = 0;
	int32 CellsY = 0;
	int32 BurningCount = 0;
	int32 ActiveFlames = 0;
	float DamageAccumulator = 0.f;
	TWeakObjectPtr<AController> LastInstigator;
	bool bVisualsDirty = false;
	/** Rain on the field (UMythFireSubsystem::GetRainDouse), polled every 0.5 s while burning. */
	float RainDouse = 0.f;
	float RainCheckTimer = 0.f;
};
