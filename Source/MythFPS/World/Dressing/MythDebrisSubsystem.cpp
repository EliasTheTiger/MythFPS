#include "World/Dressing/MythDebrisSubsystem.h"
#include "Core/MythVisuals.h"
#include "Components/PrimitiveComponent.h"
#include "Components/DecalComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"

namespace MythDebrisTuning
{
	/** Pieces simulating physics at the same time, over the whole world. */
	constexpr int32 MaxSimulating = 150;
	/** A piece stops simulating after this long even when the budget is free. */
	constexpr float FreezeAfterMin = 7.f;
	constexpr float FreezeAfterMax = 10.f;
	/** Then it lies still and starts sinking at 15-22 s... */
	constexpr float SinkAfterMin = 15.f;
	constexpr float SinkAfterMax = 22.f;
	/** ...and is gone 3 s later (25 s at the latest). */
	constexpr float SinkDuration = 3.f;
	constexpr float SinkSpeed = 22.f; // cm/s
	constexpr float UpdateInterval = 0.1f;

	constexpr int32 MaxChips = 40;
	constexpr double ChipInterval = 0.05;
	constexpr float ChipLifeSpan = 18.f;
}

UMythDebrisSubsystem* UMythDebrisSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UMythDebrisSubsystem>() : nullptr;
}

void UMythDebrisSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(UpdateTimer);
	}
	Pieces.Reset();
	Chips.Reset();
	Super::Deinitialize();
}

void UMythDebrisSubsystem::Register(UPrimitiveComponent* Component)
{
	UWorld* World = GetWorld();
	if (!Component || !World)
	{
		return;
	}
	using namespace MythDebrisTuning;
	const double Now = World->GetTimeSeconds();
	FPiece& Piece = Pieces.AddDefaulted_GetRef();
	Piece.Component = Component;
	Piece.FreezeAt = Now + FMath::FRandRange(FreezeAfterMin, FreezeAfterMax);
	Piece.SinkAt = Now + FMath::FRandRange(SinkAfterMin, SinkAfterMax);
	Piece.DestroyAt = Piece.SinkAt + SinkDuration;
	++SimulatingCount;

	// Over budget: freeze the oldest pieces that still simulate (they are at the front).
	for (int32 Index = 0; SimulatingCount > MaxSimulating && Index < Pieces.Num(); ++Index)
	{
		if (!Pieces[Index].bFrozen)
		{
			FreezePiece(Pieces[Index]);
		}
	}
	EnsureTimer();
}

void UMythDebrisSubsystem::FreezePiece(FPiece& Piece)
{
	if (Piece.bFrozen)
	{
		return;
	}
	Piece.bFrozen = true;
	SimulatingCount = FMath::Max(0, SimulatingCount - 1);
	if (UPrimitiveComponent* Component = Piece.Component.Get())
	{
		Component->SetSimulatePhysics(false);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
}

void UMythDebrisSubsystem::EnsureTimer()
{
	UWorld* World = GetWorld();
	if (World && !World->GetTimerManager().IsTimerActive(UpdateTimer))
	{
		World->GetTimerManager().SetTimer(UpdateTimer, FTimerDelegate::CreateUObject(this, &UMythDebrisSubsystem::Update), MythDebrisTuning::UpdateInterval, true);
	}
}

void UMythDebrisSubsystem::Update()
{
	using namespace MythDebrisTuning;
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	for (int32 Index = Pieces.Num() - 1; Index >= 0; --Index)
	{
		FPiece& Piece = Pieces[Index];
		UPrimitiveComponent* Component = Piece.Component.Get();
		if (!Component || !IsValid(Component))
		{
			if (!Piece.bFrozen)
			{
				SimulatingCount = FMath::Max(0, SimulatingCount - 1);
			}
			Pieces.RemoveAt(Index);
			continue;
		}
		if (Now >= Piece.DestroyAt)
		{
			if (!Piece.bFrozen)
			{
				SimulatingCount = FMath::Max(0, SimulatingCount - 1);
			}
			Component->DestroyComponent();
			Pieces.RemoveAt(Index);
			continue;
		}
		if (!Piece.bFrozen && (Now >= Piece.FreezeAt || Now >= Piece.SinkAt))
		{
			FreezePiece(Piece);
		}
		if (Now >= Piece.SinkAt)
		{
			Component->AddWorldOffset(FVector(0.f, 0.f, -SinkSpeed * UpdateInterval));
		}
	}
	if (Pieces.Num() == 0)
	{
		World->GetTimerManager().ClearTimer(UpdateTimer);
	}
}

void UMythDebrisSubsystem::Chip(const UObject* WorldContextObject, const FVector& Location, const FVector& Normal, float Size)
{
	if (UMythDebrisSubsystem* Debris = Get(WorldContextObject))
	{
		Debris->SpawnChip(Location, Normal, Size);
	}
}

void UMythDebrisSubsystem::SpawnChip(const FVector& Location, const FVector& Normal, float Size)
{
	using namespace MythDebrisTuning;
	UWorld* World = GetWorld();
	if (!World || Normal.IsNearlyZero())
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	if (Now - LastChipTime < ChipInterval)
	{
		return;
	}
	LastChipTime = Now;

	// Cap: the oldest chip makes room for the new one.
	Chips.RemoveAll([](const TWeakObjectPtr<UDecalComponent>& Decal) { return !Decal.IsValid(); });
	while (Chips.Num() >= MaxChips)
	{
		if (UDecalComponent* Oldest = Chips[0].Get())
		{
			Oldest->DestroyComponent();
		}
		Chips.RemoveAt(0);
	}

	// Decals project along their X axis: point it into the surface, random spin around it.
	FRotator Rotation = (-Normal).Rotation();
	Rotation.Roll = FMath::FRandRange(0.f, 360.f);
	const float S = Size * FMath::FRandRange(0.8f, 1.3f);
	if (UDecalComponent* Decal = MythVisuals::SpawnDecal(this, EMythDecal::Cracks, Location, Rotation, FVector(8.f, S, S), ChipLifeSpan))
	{
		Chips.Add(Decal);
	}
}
