#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Engine/TimerHandle.h"
#include "MythDebrisSubsystem.generated.h"

class UPrimitiveComponent;
class UDecalComponent;

/**
 * Global budget for physics debris and impact chips.
 * Every broken piece (drums, ashlar blocks, planks, shards, coals) is registered here:
 * at most ~150 pieces simulate at once (the oldest freeze when the budget is spent),
 * pieces freeze after a few seconds anyway, then sink into the ground and are destroyed
 * 15-25 s after the break. No per-frame tick: a 0.1 s timer runs only while debris exists.
 * Also rate-limits the small crack decals left by shots on stone.
 */
UCLASS()
class MYTHFPS_API UMythDebrisSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UMythDebrisSubsystem* Get(const UObject* WorldContextObject);

	/** Registers a piece that has just started to simulate physics. */
	void Register(UPrimitiveComponent* Piece);

	/** Small crack decal where a shot or a blow hit stone (rate-limited and capped). */
	static void Chip(const UObject* WorldContextObject, const FVector& Location, const FVector& Normal, float Size = 16.f);

	int32 GetSimulatingCount() const { return SimulatingCount; }
	int32 GetPieceCount() const { return Pieces.Num(); }

	virtual void Deinitialize() override;

private:
	struct FPiece
	{
		TWeakObjectPtr<UPrimitiveComponent> Component;
		double FreezeAt = 0.0;
		double SinkAt = 0.0;
		double DestroyAt = 0.0;
		bool bFrozen = false;
	};

	void Update();
	void FreezePiece(FPiece& Piece);
	void EnsureTimer();
	void SpawnChip(const FVector& Location, const FVector& Normal, float Size);

	TArray<FPiece> Pieces;
	int32 SimulatingCount = 0;
	FTimerHandle UpdateTimer;

	TArray<TWeakObjectPtr<UDecalComponent>> Chips;
	double LastChipTime = -100.0;
};
