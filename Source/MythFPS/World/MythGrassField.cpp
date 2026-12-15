#include "World/MythGrassField.h"
#include "World/MythFireSubsystem.h"
#include "Combat/MythDamageTypes.h"
#include "Combat/MythHealthComponent.h"
#include "Core/MythFx.h"
#include "Core/MythVisuals.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"

AMythGrassField::AMythGrassField()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;

	Blades = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Blades"));
	Blades->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Blades->SetCastShadow(false);
	Blades->SetGenerateOverlapEvents(false);
	// Thin blades add nothing to GI, and a burning field rewrites instances every 0.1 s: inside the Lumen
	// scene that forced ~300 card re-captures per frame (11 ms GPU on a grass fire).
	Blades->SetAffectDynamicIndirectLighting(false);
	Blades->SetAffectDistanceFieldLighting(false);
	Blades->bVisibleInRayTracing = false;
	Blades->NumCustomDataFloats = 1; // 0 = fresh, 0.5 = burning, 1 = ash
	RootComponent = Blades;
}

void AMythGrassField::BeginPlay()
{
	Super::BeginPlay();
	BuildBlades();
	if (UMythFireSubsystem* Fire = UMythFireSubsystem::Get(this))
	{
		Fire->RegisterField(this);
	}
}

void AMythGrassField::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UMythFireSubsystem* Fire = UMythFireSubsystem::Get(this))
	{
		Fire->UnregisterField(this);
	}
	for (FCell& Cell : Cells)
	{
		if (Cell.Flame.IsValid())
		{
			Cell.Flame->Destroy();
		}
	}
	Super::EndPlay(EndPlayReason);
}

void AMythGrassField::BuildBlades()
{
	Blades->SetStaticMesh(MythVisuals::Cone());
	Blades->SetMaterial(0, MythVisuals::MakeFoliage(Blades, Color));

	CellsX = FMath::Max(1, FMath::CeilToInt(HalfExtent.X * 2.f / CellSize));
	CellsY = FMath::Max(1, FMath::CeilToInt(HalfExtent.Y * 2.f / CellSize));
	Cells.SetNum(CellsX * CellsY);

	FRandomStream Random(GetUniqueID());
	TArray<FTransform> Transforms;
	Transforms.Reserve(Cells.Num() * BladesPerCell);
	for (int32 Y = 0; Y < CellsY; ++Y)
	{
		for (int32 X = 0; X < CellsX; ++X)
		{
			FCell& Cell = Cells[CellIndex(X, Y)];
			Cell.FirstInstance = Transforms.Num();
			Cell.NumInstances = BladesPerCell;
			for (int32 Blade = 0; Blade < BladesPerCell; ++Blade)
			{
				const FVector Local(
					-HalfExtent.X + (X + Random.FRand()) * CellSize,
					-HalfExtent.Y + (Y + Random.FRand()) * CellSize,
					0.f);
				const float Height = BladeHeight * Random.FRandRange(0.6f, 1.3f);
				const FRotator Tilt(Random.FRandRange(-14.f, 14.f), Random.FRandRange(0.f, 360.f), Random.FRandRange(-14.f, 14.f));
				Transforms.Add(FTransform(Tilt, Local + FVector(0.f, 0.f, Height * 0.5f), FVector(0.06f, 0.06f, Height / 100.f)));
			}
		}
	}
	BaseTransforms = Transforms;
	Blades->AddInstances(Transforms, false);
	for (int32 Index = 0; Index < Transforms.Num(); ++Index)
	{
		Blades->SetCustomDataValue(Index, 0, 0.f, false);
	}
	Blades->MarkRenderStateDirty();
}

FVector AMythGrassField::CellCenter(int32 Index) const
{
	const int32 X = Index % CellsX;
	const int32 Y = Index / CellsX;
	return GetActorTransform().TransformPosition(FVector(-HalfExtent.X + (X + 0.5f) * CellSize, -HalfExtent.Y + (Y + 0.5f) * CellSize, 0.f));
}

void AMythGrassField::IgniteSphere(const FVector& Location, float Radius, AController* InInstigator)
{
	if (InInstigator)
	{
		LastInstigator = InInstigator;
	}
	for (int32 Index = 0; Index < Cells.Num(); ++Index)
	{
		if (Cells[Index].State == ECellState::Fresh && FVector::Dist(CellCenter(Index), Location) <= Radius + CellSize * 0.5f)
		{
			IgniteCell(Index);
		}
	}
}

void AMythGrassField::IgniteCell(int32 Index)
{
	FCell& Cell = Cells[Index];
	if (Cell.State != ECellState::Fresh)
	{
		return;
	}
	if (BurningCount == 0)
	{
		RainCheckTimer = 0.f; // the cached rain value may be stale: poll on the next tick
	}
	Cell.State = ECellState::Burning;
	Cell.BurnTime = 0.f;
	++BurningCount;
	SetCellVisual(Index, 0.5f, 1.f);

	if (ActiveFlames < MaxFlames)
	{
		// Only every other flame casts light, to keep the light count sane.
		Cell.Flame = AMythFlame::Spawn(GetWorld(), CellCenter(Index), CellSize * 0.5f, (ActiveFlames % 2) == 0);
		++ActiveFlames;
	}
}

void AMythGrassField::SetCellVisual(int32 Index, float Burn, float HeightScale)
{
	const FCell& Cell = Cells[Index];
	for (int32 Offset = 0; Offset < Cell.NumInstances; ++Offset)
	{
		const int32 Instance = Cell.FirstInstance + Offset;
		FTransform Transform = BaseTransforms[Instance];
		FVector Scale = Transform.GetScale3D();
		Scale.Z *= HeightScale;
		Transform.SetScale3D(Scale);
		FVector Location = Transform.GetLocation();
		Location.Z *= HeightScale;
		Transform.SetLocation(Location);
		Blades->UpdateInstanceTransform(Instance, Transform, false, false, true);
		Blades->SetCustomDataValue(Instance, 0, Burn, false);
	}
	bVisualsDirty = true;
}

void AMythGrassField::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (BurningCount == 0)
	{
		return;
	}

	UMythFireSubsystem* Fire = UMythFireSubsystem::Get(this);
	const FVector2D Wind = Fire ? Fire->GetWind() : FVector2D::ZeroVector;
	const FVector2D LocalWind = FVector2D(GetActorTransform().InverseTransformVectorNoScale(FVector(Wind, 0.f)));

	// Rain: burning cells stop spreading and burn out much faster (Spark fire still lights them).
	RainCheckTimer -= DeltaSeconds;
	if (RainCheckTimer <= 0.f)
	{
		RainCheckTimer = 0.5f;
		RainDouse = Fire ? Fire->GetRainDouse(GetActorLocation(), this) : 0.f;
	}
	const bool bRaining = RainDouse > 0.f;
	const float BurnRate = bRaining ? FMath::Lerp(2.f, FMath::Max(RainBurnoutMultiplier, 1.f), RainDouse) : 1.f;
	int32 DousedThisTick = 0;

	TArray<int32> ToIgnite;
	TArray<FVector> BurningCenters;
	for (int32 Index = 0; Index < Cells.Num(); ++Index)
	{
		FCell& Cell = Cells[Index];
		if (Cell.State != ECellState::Burning)
		{
			continue;
		}
		Cell.BurnTime += DeltaSeconds * BurnRate;
		BurningCenters.Add(CellCenter(Index));

		// Grass shrinks as it burns.
		const float Progress = FMath::Clamp(Cell.BurnTime / BurnDuration, 0.f, 1.f);
		SetCellVisual(Index, 0.5f + 0.5f * Progress, FMath::Lerp(1.f, 0.06f, Progress));

		// Spread to neighbours, faster downwind (never in the rain).
		const int32 X = Index % CellsX;
		const int32 Y = Index / CellsX;
		for (int32 DY = bRaining ? 2 : -1; DY <= 1; ++DY)
		{
			for (int32 DX = -1; DX <= 1; ++DX)
			{
				const int32 NX = X + DX, NY = Y + DY;
				if ((DX == 0 && DY == 0) || NX < 0 || NY < 0 || NX >= CellsX || NY >= CellsY)
				{
					continue;
				}
				const int32 Neighbour = CellIndex(NX, NY);
				if (Cells[Neighbour].State != ECellState::Fresh)
				{
					continue;
				}
				const FVector2D Dir = FVector2D(DX, DY).GetSafeNormal();
				const float WindBoost = 1.f + 2.5f * FMath::Max(0.f, FVector2D::DotProduct(Dir, LocalWind));
				const float Diagonal = (DX != 0 && DY != 0) ? 0.6f : 1.f;
				if (FMath::FRand() < SpreadChancePerSecond * WindBoost * Diagonal * DeltaSeconds * 0.35f)
				{
					ToIgnite.Add(Neighbour);
				}
			}
		}

		if (Cell.BurnTime >= BurnDuration)
		{
			Cell.State = ECellState::Burnt;
			--BurningCount;
			// Burnt out: only a low stubble of ash is left (no black spikes standing in the field).
			SetCellVisual(Index, 1.f, 0.04f);
			if (Cell.Flame.IsValid())
			{
				if (bRaining && Fire && DousedThisTick < 2)
				{
					// Put out by the rain: steam and a hiss instead of a quiet fade.
					++DousedThisTick;
					Fire->NotifyDoused(Cell.Flame->GetActorLocation(), CellSize * 0.4f);
				}
				Cell.Flame->Extinguish(bRaining ? 0.4f : 0.8f);
				--ActiveFlames;
			}
			Cell.Flame = nullptr;
		}
	}
	for (const int32 Index : ToIgnite)
	{
		IgniteCell(Index);
	}

	// Burn whoever stands in the fire.
	DamageAccumulator += DeltaSeconds;
	if (DamageAccumulator >= 0.5f)
	{
		const float Damage = DamagePerSecond * DamageAccumulator;
		DamageAccumulator = 0.f;
		TSet<AActor*> Victims;
		for (const FVector& Center : BurningCenters)
		{
			TArray<FOverlapResult> Overlaps;
			GetWorld()->OverlapMultiByObjectType(Overlaps, Center + FVector(0.f, 0.f, 60.f), FQuat::Identity,
				FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeBox(FVector(CellSize * 0.5f, CellSize * 0.5f, 80.f)));
			for (const FOverlapResult& Overlap : Overlaps)
			{
				if (AActor* Victim = Overlap.GetActor())
				{
					Victims.Add(Victim);
				}
			}
		}
		for (AActor* Victim : Victims)
		{
			UGameplayStatics::ApplyDamage(Victim, Damage, LastInstigator.Get(), this, UMythDamageType_Fire::StaticClass());
			if (UMythHealthComponent* Health = Victim->FindComponentByClass<UMythHealthComponent>())
			{
				Health->ApplyBurn(5.f, 2.f, LastInstigator.Get(), this);
			}
		}
	}

	if (bVisualsDirty)
	{
		bVisualsDirty = false;
		Blades->MarkRenderStateDirty();
	}
}
