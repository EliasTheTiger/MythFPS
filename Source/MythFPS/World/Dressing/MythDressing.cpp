#include "World/Dressing/MythDressing.h"
#include "World/Dressing/MythDebrisSubsystem.h"
#include "Core/MythVisuals.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/DecalComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"

namespace
{
	const FLinearColor RockGrey(0.30f, 0.28f, 0.25f);
	const FLinearColor RockSand(0.50f, 0.42f, 0.30f);
	const FLinearColor RockMoss(0.30f, 0.32f, 0.27f);

	/** Generated / primitive fallback by name. "SM_Rock" picks one of SM_Rock1..4 at random. */
	UStaticMesh* ResolveFallback(FName Name, FRandomStream& Random)
	{
		if (Name.IsNone())
		{
			return nullptr;
		}
		static const FName RockAny(TEXT("SM_Rock"));
		static const FName CubeName(TEXT("Cube"));
		static const FName SphereName(TEXT("Sphere"));
		static const FName CylinderName(TEXT("Cylinder"));
		static const FName ConeName(TEXT("Cone"));
		if (Name == RockAny)
		{
			const FString Rock = FString::Printf(TEXT("SM_Rock%d"), Random.RandRange(1, 4));
			return MythVisuals::ArtMesh(*Rock);
		}
		if (Name == CubeName) { return MythVisuals::Cube(); }
		if (Name == SphereName) { return MythVisuals::Sphere(); }
		if (Name == CylinderName) { return MythVisuals::Cylinder(); }
		if (Name == ConeName) { return MythVisuals::Cone(); }
		const FString Art = Name.ToString();
		return MythVisuals::ArtMesh(*Art);
	}

	/** Ground under a point: returns false when it is a wall, roof or a cliff. */
	bool FindGround(UWorld* World, const FVector2D& Point, float GroundZ, float MaxStepUp, float MinNormalZ, const AActor* Ignore, FVector& OutLocation, FVector& OutNormal)
	{
		OutLocation = FVector(Point.X, Point.Y, GroundZ);
		OutNormal = FVector::UpVector;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(MythDressingGround), false, Ignore);
		FHitResult Hit;
		const FVector Start(Point.X, Point.Y, GroundZ + MaxStepUp + 400.f);
		const FVector End(Point.X, Point.Y, GroundZ - 600.f);
		if (World->LineTraceSingleByObjectType(Hit, Start, End, FCollisionObjectQueryParams(ECC_WorldStatic), Params))
		{
			if (Hit.ImpactPoint.Z > GroundZ + MaxStepUp || Hit.ImpactNormal.Z < MinNormalZ)
			{
				return false;
			}
			OutLocation = Hit.ImpactPoint;
			OutNormal = Hit.ImpactNormal;
		}
		// No hit (collision not ready yet, or a hole): fall back to the flat ground height.
		return true;
	}

	float DistToSegment(const FVector2D& P, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D AB = B - A;
		const float LengthSq = AB.SizeSquared();
		if (LengthSq < KINDA_SMALL_NUMBER)
		{
			return FVector2D::Distance(P, A);
		}
		const float T = FMath::Clamp(FVector2D::DotProduct(P - A, AB) / LengthSq, 0.f, 1.f);
		return FVector2D::Distance(P, A + AB * T);
	}
}

// ---------------------------------------------------------------------------
// Scatter set
// ---------------------------------------------------------------------------

bool FMythScatterSet::IsExcluded(const FVector2D& Point, float Margin) const
{
	for (const FBox2D& Box : ExcludeBoxes)
	{
		if (Point.X >= Box.Min.X - Margin && Point.X <= Box.Max.X + Margin && Point.Y >= Box.Min.Y - Margin && Point.Y <= Box.Max.Y + Margin)
		{
			return true;
		}
	}
	for (const FMythScatterExclusion& Capsule : ExcludeCapsules)
	{
		if (DistToSegment(Point, Capsule.A, Capsule.B) < Capsule.Radius + Margin)
		{
			return true;
		}
	}
	return false;
}

// ---------------------------------------------------------------------------
// Owner actor
// ---------------------------------------------------------------------------

AMythDressingActor::AMythDressingActor()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	RootComponent = Root;
}

void AMythDressingActor::AddInstance(UStaticMesh* Mesh, const FTransform& WorldTransform, bool bPaint, EMythSurface Surface, const FLinearColor& Color,
	bool bCollision, float CullDistance, bool bCastShadow)
{
	if (!Mesh)
	{
		return;
	}
	// One batch per mesh and look: Poly Haven props keep their own textures (one batch per mesh),
	// fallbacks are painted, so the tint is part of the key (callers quantise it).
	const FString Key = bPaint
		? FString::Printf(TEXT("%s|%d|%d_%d_%d|%d%d"), *Mesh->GetPathName(), static_cast<int32>(Surface),
			FMath::RoundToInt(Color.R * 100.f), FMath::RoundToInt(Color.G * 100.f), FMath::RoundToInt(Color.B * 100.f), bCollision ? 1 : 0, bCastShadow ? 1 : 0)
		: FString::Printf(TEXT("%s|prop|%d%d"), *Mesh->GetPathName(), bCollision ? 1 : 0, bCastShadow ? 1 : 0);
	const FName BatchName(*Key);

	UHierarchicalInstancedStaticMeshComponent* Batch = nullptr;
	if (TObjectPtr<UHierarchicalInstancedStaticMeshComponent>* Found = Batches.Find(BatchName))
	{
		Batch = Found->Get();
	}
	if (!Batch)
	{
		Batch = NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
		Batch->SetupAttachment(Root);
		Batch->SetMobility(EComponentMobility::Static);
		Batch->SetStaticMesh(Mesh);
		if (bCollision)
		{
			Batch->SetCollisionProfileName(TEXT("BlockAll"));
		}
		else
		{
			Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Batch->SetCanEverAffectNavigation(false);
		}
		Batch->SetCastShadow(bCastShadow);
		Batch->bAffectDistanceFieldLighting = bCollision;
		// Per-instance fade: small props vanish early, big rocks stay.
		Batch->SetCullDistances(FMath::RoundToInt(CullDistance * 0.8f), FMath::RoundToInt(CullDistance));
		Batch->RegisterComponent();
		AddInstanceComponent(Batch);
		if (bPaint)
		{
			MythVisuals::Paint(Batch, Surface, Color);
		}
		Batches.Add(BatchName, Batch);
	}
	Batch->AddInstance(WorldTransform, /*bWorldSpace*/ true);
	++InstanceCount;
}

float AMythDressingActor::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& Point = static_cast<const FPointDamageEvent&>(DamageEvent);
		const double Now = GetWorld()->GetTimeSeconds();
		if (Now - LastChipTime > 0.1)
		{
			LastChipTime = Now;
			UMythDebrisSubsystem::Chip(this, Point.HitInfo.ImpactPoint, Point.HitInfo.ImpactNormal, 14.f);
		}
	}
	return Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
}

// ---------------------------------------------------------------------------
// Scatter
// ---------------------------------------------------------------------------

AMythDressingActor* MythDressing::SpawnArea(UWorld* World, const FVector& Location)
{
	if (!World)
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	return World->SpawnActor<AMythDressingActor>(AMythDressingActor::StaticClass(), FTransform(Location), Params);
}

AMythDressingActor* MythDressing::Scatter(UWorld* World, const FBox2D& Area, float GroundZ, FRandomStream& Random, const FMythScatterSet& Set)
{
	return ScatterInto(nullptr, World, Area, GroundZ, Random, Set);
}

AMythDressingActor* MythDressing::ScatterInto(AMythDressingActor* Owner, UWorld* World, const FBox2D& Area, float GroundZ, FRandomStream& Random, const FMythScatterSet& Set)
{
	if (!World || !Area.bIsValid)
	{
		return Owner;
	}
	if (!Owner)
	{
		const FVector2D Center = Area.GetCenter();
		Owner = SpawnArea(World, FVector(Center.X, Center.Y, GroundZ));
		if (!Owner)
		{
			return nullptr;
		}
	}
	const FVector2D Size = Area.GetSize();
	const float Units = Size.X * Size.Y / 1000000.f; // 10 x 10 m cells
	const float Tints[] = { 0.85f, 1.f, 1.12f };
	int32 Total = 0;

	for (const FMythScatterEntry& Entry : Set.Entries)
	{
		UStaticMesh* PropMesh = Entry.PropId.IsNone() ? nullptr : MythVisuals::PropMesh(Entry.PropId);
		if (!PropMesh && Entry.FallbackArt.IsNone())
		{
			continue; // e.g. ferns: no primitive stand-in looks better than nothing
		}
		const int32 Wanted = FMath::Min(Entry.MaxCount, FMath::RoundToInt(Entry.Density * Units));
		int32 Placed = 0;
		int32 Attempts = 0;
		while (Placed < Wanted && Attempts < Wanted * 3 + 10 && Total < Set.MaxInstances)
		{
			++Attempts;
			if (Entry.bBigRock && Owner->BigRocks >= Set.MaxBigRocks)
			{
				break;
			}
			const FVector2D ClumpCenter(Random.FRandRange(Area.Min.X, Area.Max.X), Random.FRandRange(Area.Min.Y, Area.Max.Y));
			const int32 InClump = Random.RandRange(FMath::Max(1, Entry.Clump.X), FMath::Max(Entry.Clump.X, Entry.Clump.Y));
			for (int32 Index = 0; Index < InClump && Placed < Wanted && Total < Set.MaxInstances; ++Index)
			{
				FVector2D Point = ClumpCenter;
				if (InClump > 1)
				{
					Point += FVector2D(Random.FRandRange(-1.f, 1.f), Random.FRandRange(-1.f, 1.f)) * Entry.ClumpRadius;
				}
				const float RandomScale = Random.FRandRange(Entry.Scale.X, Entry.Scale.Y);
				const float Yaw = Random.FRandRange(0.f, 360.f);
				const FVector TiltNoise = Random.VRand();
				const int32 TintIndex = Random.RandRange(0, 2);
				UStaticMesh* Mesh = PropMesh ? PropMesh : ResolveFallback(Entry.FallbackArt, Random);
				if (!Mesh || !Area.IsInside(Point) || Set.IsExcluded(Point, Entry.Footprint * RandomScale))
				{
					continue;
				}
				FVector Location, Up;
				if (!FindGround(World, Point, GroundZ, Set.MaxStepUp, Set.MinNormalZ, Owner, Location, Up))
				{
					continue;
				}
				if (!Entry.bAlignToSlope)
				{
					Up = FVector::UpVector;
				}
				if (Entry.MaxTilt > 0.f)
				{
					Up = (Up + TiltNoise * FMath::Tan(FMath::DegreesToRadians(Entry.MaxTilt))).GetSafeNormal();
					if (Up.Z < 0.3f)
					{
						Up = FVector::UpVector;
					}
				}
				const float S = RandomScale * (PropMesh ? 1.f : Entry.FallbackScale);
				const FVector Scale3(S, S, S * Random.FRandRange(0.85f, 1.15f));
				const FQuat Rotation = FRotationMatrix::MakeFromZX(Up, FRotator(0.f, Yaw, 0.f).Vector()).ToQuat();
				// Stand the mesh on its lowest point (Poly Haven pivots are usually at the base, not always).
				const FBoxSphereBounds Bounds = Mesh->GetBounds();
				const float BottomZ = Bounds.Origin.Z - Bounds.BoxExtent.Z;
				const FVector Translation = Location - Rotation.RotateVector(FVector(0.f, 0.f, BottomZ * Scale3.Z)) - Up * (Entry.Sink * RandomScale);
				Owner->AddInstance(Mesh, FTransform(Rotation, Translation, Scale3), PropMesh == nullptr, Entry.FallbackSurface,
					Entry.FallbackColor * Tints[TintIndex], Entry.bCollision, Entry.CullDistance, Entry.bCastShadow);
				++Placed;
				++Total;
				if (Entry.bBigRock)
				{
					++Owner->BigRocks;
				}
			}
		}
	}
	return Owner;
}

// ---------------------------------------------------------------------------
// Presets
// ---------------------------------------------------------------------------

FMythScatterSet MythDressing::SanctuaryGround()
{
	// Dry Achaean hilltop: grey rocks, gravel, a few thorny shrubs and dead wood.
	FMythScatterSet Set;
	const FName Rock(TEXT("SM_Rock"));
	Set.Add(FMythScatterEntry(TEXT("rock_07"), Rock, 1.1f, FVector2D(0.6f, 1.3f)).Fallback(EMythSurface::Rock, RockGrey, 0.45f).Clumps(1, 3, 220.f).Solid().Foot(70.f).Cull(12000.f));
	Set.Add(FMythScatterEntry(TEXT("rock_09"), Rock, 0.7f, FVector2D(0.6f, 1.2f)).Fallback(EMythSurface::Rock, RockGrey, 0.5f).Clumps(1, 2, 200.f).Solid().Foot(70.f).Cull(12000.f));
	Set.Add(FMythScatterEntry(TEXT("stone_01"), Rock, 2.6f, FVector2D(0.6f, 1.4f)).Fallback(EMythSurface::Gravel, RockGrey, 0.14f).Clumps(3, 6, 120.f).Foot(15.f).Shadow(false).Cull(5000.f).SinkCm(2.f));
	Set.Add(FMythScatterEntry(TEXT("boulder_01"), TEXT("SM_Rock4"), 0.15f, FVector2D(0.8f, 1.3f)).Fallback(EMythSurface::Rock, RockGrey, 1.1f).Solid().Foot(220.f).Cull(25000.f).SinkCm(15.f).Big().Limit(10));
	Set.Add(FMythScatterEntry(TEXT("namaqualand_boulder_02"), TEXT("SM_Rock2"), 0.1f, FVector2D(0.7f, 1.1f)).Fallback(EMythSurface::Rock, RockGrey, 1.3f).Solid().Foot(220.f).Cull(25000.f).SinkCm(15.f).Big().Limit(6));
	Set.Add(FMythScatterEntry(TEXT("shrub_02"), NAME_None, 0.9f, FVector2D(0.7f, 1.2f)).Clumps(1, 3, 160.f).Foot(60.f).Cull(7000.f).Tilt(6.f));
	Set.Add(FMythScatterEntry(TEXT("shrub_04"), NAME_None, 0.5f, FVector2D(0.7f, 1.1f)).Clumps(1, 2, 160.f).Foot(60.f).Cull(7000.f).Tilt(6.f));
	Set.Add(FMythScatterEntry(TEXT("dry_branches_medium_01"), NAME_None, 0.5f, FVector2D(0.8f, 1.2f)).Foot(60.f).Shadow(false).Cull(5000.f).Tilt(8.f));
	Set.Add(FMythScatterEntry(TEXT("tree_stump_02"), NAME_None, 0.08f, FVector2D(0.8f, 1.1f)).Solid().Foot(90.f).Cull(9000.f).Limit(5));
	Set.Add(FMythScatterEntry(TEXT("dead_tree_trunk"), NAME_None, 0.05f, FVector2D(0.8f, 1.0f)).Solid().Foot(260.f).Cull(14000.f).Limit(3).Tilt(3.f));
	Set.MaxInstances = 700;
	Set.MaxBigRocks = 14;
	return Set;
}

FMythScatterSet MythDressing::NecropolisSand()
{
	// Dead oasis desert: sandstone rubble, wind-polished boulders, dry roots and thorn bushes.
	FMythScatterSet Set;
	const FName Rock(TEXT("SM_Rock"));
	Set.Add(FMythScatterEntry(TEXT("stone_01"), Rock, 1.8f, FVector2D(0.6f, 1.4f)).Fallback(EMythSurface::Sandstone, RockSand, 0.14f).Clumps(3, 6, 140.f).Foot(15.f).Shadow(false).Cull(5000.f).SinkCm(3.f));
	Set.Add(FMythScatterEntry(TEXT("rock_07"), Rock, 0.5f, FVector2D(0.6f, 1.2f)).Fallback(EMythSurface::Sandstone, RockSand, 0.45f).Clumps(1, 3, 240.f).Solid().Foot(70.f).Cull(12000.f).SinkCm(8.f));
	Set.Add(FMythScatterEntry(TEXT("rock_09"), Rock, 0.4f, FVector2D(0.6f, 1.2f)).Fallback(EMythSurface::Sandstone, RockSand, 0.5f).Clumps(1, 2, 200.f).Solid().Foot(70.f).Cull(12000.f).SinkCm(8.f));
	Set.Add(FMythScatterEntry(TEXT("namaqualand_boulder_02"), TEXT("SM_Rock2"), 0.11f, FVector2D(0.8f, 1.3f)).Fallback(EMythSurface::Sandstone, RockSand, 1.4f).Solid().Foot(240.f).Cull(25000.f).SinkCm(20.f).Big().Limit(12));
	Set.Add(FMythScatterEntry(TEXT("boulder_01"), TEXT("SM_Rock4"), 0.06f, FVector2D(0.8f, 1.2f)).Fallback(EMythSurface::Sandstone, RockSand, 1.1f).Solid().Foot(220.f).Cull(25000.f).SinkCm(20.f).Big().Limit(7));
	Set.Add(FMythScatterEntry(TEXT("shrub_03"), NAME_None, 0.3f, FVector2D(0.6f, 1.0f)).Clumps(1, 3, 200.f).Foot(60.f).Cull(7000.f).Tilt(6.f));
	Set.Add(FMythScatterEntry(TEXT("dry_branches_medium_01"), NAME_None, 0.45f, FVector2D(0.8f, 1.2f)).Foot(60.f).Shadow(false).Cull(5000.f).Tilt(8.f));
	Set.Add(FMythScatterEntry(TEXT("root_cluster_01"), NAME_None, 0.07f, FVector2D(0.8f, 1.2f)).Solid().Foot(120.f).Cull(9000.f).Limit(8).SinkCm(10.f));
	Set.Add(FMythScatterEntry(TEXT("dead_tree_trunk_02"), NAME_None, 0.04f, FVector2D(0.8f, 1.0f)).Solid().Foot(260.f).Cull(14000.f).Limit(5).Tilt(3.f));
	Set.MaxInstances = 800;
	Set.MaxBigRocks = 18;
	return Set;
}

FMythScatterSet MythDressing::GroveFloor()
{
	// Slavic-Norse forest floor: ferns, moss, mossy rocks, stumps, roots and fallen trunks.
	FMythScatterSet Set;
	const FName Rock(TEXT("SM_Rock"));
	Set.Add(FMythScatterEntry(TEXT("fern_02"), NAME_None, 2.2f, FVector2D(0.7f, 1.3f)).Clumps(2, 5, 160.f).Foot(40.f).Shadow(false).Cull(6000.f).Tilt(8.f).SinkCm(1.f));
	Set.Add(FMythScatterEntry(TEXT("moss_01"), NAME_None, 1.4f, FVector2D(0.8f, 1.4f)).Clumps(2, 4, 140.f).Foot(30.f).Shadow(false).Cull(5000.f).SinkCm(1.f));
	Set.Add(FMythScatterEntry(TEXT("shrub_02"), NAME_None, 0.7f, FVector2D(0.7f, 1.3f)).Clumps(1, 3, 180.f).Foot(60.f).Cull(7000.f).Tilt(6.f));
	Set.Add(FMythScatterEntry(TEXT("shrub_03"), NAME_None, 0.5f, FVector2D(0.7f, 1.2f)).Clumps(1, 3, 180.f).Foot(60.f).Cull(7000.f).Tilt(6.f));
	Set.Add(FMythScatterEntry(TEXT("rock_moss_set_01"), Rock, 0.55f, FVector2D(0.6f, 1.2f)).Fallback(EMythSurface::Moss, RockMoss, 0.5f).Clumps(1, 3, 220.f).Solid().Foot(80.f).Cull(12000.f).SinkCm(6.f));
	Set.Add(FMythScatterEntry(TEXT("rock_moss_set_02"), Rock, 0.35f, FVector2D(0.6f, 1.2f)).Fallback(EMythSurface::Moss, RockMoss, 0.55f).Clumps(1, 2, 220.f).Solid().Foot(80.f).Cull(12000.f).SinkCm(6.f));
	Set.Add(FMythScatterEntry(TEXT("stone_01"), Rock, 0.9f, FVector2D(0.6f, 1.3f)).Fallback(EMythSurface::Moss, RockMoss, 0.14f).Clumps(2, 5, 120.f).Foot(15.f).Shadow(false).Cull(5000.f).SinkCm(2.f));
	Set.Add(FMythScatterEntry(TEXT("tree_stump_01"), NAME_None, 0.22f, FVector2D(0.8f, 1.2f)).Solid().Foot(90.f).Cull(10000.f).Limit(24));
	Set.Add(FMythScatterEntry(TEXT("tree_stump_02"), NAME_None, 0.18f, FVector2D(0.8f, 1.2f)).Solid().Foot(90.f).Cull(10000.f).Limit(18));
	Set.Add(FMythScatterEntry(TEXT("root_cluster_01"), NAME_None, 0.12f, FVector2D(0.8f, 1.2f)).Solid().Foot(120.f).Cull(9000.f).Limit(14).SinkCm(8.f));
	Set.Add(FMythScatterEntry(TEXT("pine_roots"), NAME_None, 0.1f, FVector2D(0.8f, 1.2f)).Solid().Foot(120.f).Cull(9000.f).Limit(12).SinkCm(8.f));
	Set.Add(FMythScatterEntry(TEXT("dead_tree_trunk"), NAME_None, 0.1f, FVector2D(0.8f, 1.1f)).Solid().Foot(260.f).Cull(14000.f).Limit(12).Tilt(3.f));
	Set.Add(FMythScatterEntry(TEXT("dry_branches_medium_01"), NAME_None, 0.7f, FVector2D(0.8f, 1.2f)).Foot(60.f).Shadow(false).Cull(5000.f).Tilt(8.f));
	Set.Add(FMythScatterEntry(TEXT("boulder_01"), TEXT("SM_Rock4"), 0.05f, FVector2D(0.8f, 1.2f)).Fallback(EMythSurface::Moss, RockMoss, 1.1f).Solid().Foot(220.f).Cull(25000.f).SinkCm(20.f).Big().Limit(6));
	Set.MaxInstances = 1100;
	Set.MaxBigRocks = 10;
	Set.MaxStepUp = 150.f; // gentle hills
	return Set;
}

// ---------------------------------------------------------------------------
// Ruins
// ---------------------------------------------------------------------------

void MythDressing::AddRubblePile(AMythDressingActor* Owner, const FVector& Center, float Radius, int32 Count, FRandomStream& Random, EMythSurface Surface, const FLinearColor& Color, bool bAllowCollision)
{
	if (!Owner)
	{
		return;
	}
	UStaticMesh* Block = MythVisuals::ArtMesh(TEXT("SM_BlockChipped"));
	if (!Block)
	{
		Block = MythVisuals::Cube();
	}
	UStaticMesh* Stone = MythVisuals::PropMesh(TEXT("stone_01"));
	const float Tints[] = { 0.82f, 0.95f, 1.08f };
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const float Angle = Random.FRandRange(0.f, 2.f * PI);
		const float Distance = Radius * FMath::Sqrt(Random.FRand());
		// Bigger blocks near the centre of the heap, chips at the edge.
		const float S = FMath::Lerp(0.42f, 0.14f, Distance / FMath::Max(Radius, 1.f)) * Random.FRandRange(0.8f, 1.2f);
		const FVector Location = Center + FVector(FMath::Cos(Angle) * Distance, FMath::Sin(Angle) * Distance, 0.f);
		const FRotator Rotation(Random.FRandRange(-25.f, 25.f), Random.FRandRange(0.f, 360.f), Random.FRandRange(-25.f, 25.f));
		const FLinearColor Tint = Color * Tints[Random.RandRange(0, 2)];
		if (Stone && Index % 3 == 2)
		{
			const FBoxSphereBounds Bounds = Stone->GetBounds();
			const float StoneScale = Random.FRandRange(1.f, 2.2f);
			Owner->AddInstance(Stone, FTransform(Rotation, Location - FVector(0.f, 0.f, (Bounds.Origin.Z - Bounds.BoxExtent.Z) * StoneScale + 4.f), FVector(StoneScale)),
				false, Surface, Tint, false, 6000.f, false);
			continue;
		}
		const FVector Scale(S * Random.FRandRange(0.8f, 1.3f), S * Random.FRandRange(0.8f, 1.3f), S * Random.FRandRange(0.5f, 0.9f));
		// Pivot at the block centre: half buried.
		const FVector At = Location + FVector(0.f, 0.f, 50.f * Scale.Z * 0.6f);
		const bool bSolid = bAllowCollision && S > 0.32f;
		Owner->AddInstance(Block, FTransform(Rotation, At, Scale), true, Surface, Tint, bSolid, bSolid ? 12000.f : 6000.f, bSolid);
	}
}

void MythDressing::AddToppledDrums(AMythDressingActor* Owner, const FVector& Base, float Yaw, float DrumRadius, int32 Drums, FRandomStream& Random, const FLinearColor& Color)
{
	if (!Owner)
	{
		return;
	}
	UStaticMesh* Shaft = MythVisuals::ArtMesh(TEXT("SM_ColumnShaft"));
	const bool bBasePivot = Shaft != nullptr; // SM_ColumnShaft has its pivot at the base, the engine cylinder at its centre
	if (!Shaft)
	{
		Shaft = MythVisuals::Cylinder();
	}
	const FVector Fall = FRotator(0.f, Yaw, 0.f).Vector();
	const FVector Side = FRotator(0.f, Yaw + 90.f, 0.f).Vector();
	float Along = DrumRadius * 1.2f;
	for (int32 Index = 0; Index < Drums; ++Index)
	{
		const float Length = DrumRadius * 2.f * Random.FRandRange(0.85f, 1.15f);
		const FVector Axis = FRotator(0.f, Yaw + Random.FRandRange(-18.f, 18.f), 0.f).Vector();
		const FVector Center = Base + Fall * (Along + Length * 0.5f) + Side * Random.FRandRange(-35.f, 35.f) * Index + FVector(0.f, 0.f, DrumRadius * 0.93f);
		const FQuat Lying = FQuat(Axis, Random.FRandRange(0.f, 2.f * PI)) * FRotationMatrix::MakeFromZ(Axis).ToQuat();
		const FVector Scale(DrumRadius / 50.f, DrumRadius / 50.f, Length / 100.f);
		const FVector Translation = bBasePivot ? Center - Axis * Length * 0.5f : Center;
		const EMythSurface Surface = MythVisuals::SurfaceVariant(Center, 3) == 0 ? EMythSurface::Moss : EMythSurface::Marble;
		Owner->AddInstance(Shaft, FTransform(Lying, Translation, Scale), true, Surface, Color, true, 16000.f, true);
		Along += Length + Random.FRandRange(10.f, 70.f);
	}
}

void MythDressing::AddPedimentPieces(AMythDressingActor* Owner, const FVector& Center, float Yaw, FRandomStream& Random, const FLinearColor& Color)
{
	if (!Owner)
	{
		return;
	}
	const FRotator Facing(0.f, Yaw, 0.f);
	if (UStaticMesh* Entablature = MythVisuals::ArtMesh(TEXT("SM_Entablature")))
	{
		for (int32 Index = 0; Index < 2; ++Index)
		{
			const FVector Offset = Facing.RotateVector(FVector(Index * 320.f - 160.f, Random.FRandRange(-80.f, 80.f), 0.f));
			const FRotator Rotation(Random.FRandRange(-6.f, 6.f), Yaw + Random.FRandRange(-25.f, 25.f), Random.FRandRange(40.f, 80.f) * (Index % 2 ? 1.f : -1.f));
			const FVector Scale(Random.FRandRange(1.6f, 2.6f), 1.2f, 1.f);
			Owner->AddInstance(Entablature, FTransform(Rotation, Center + Offset - FVector(0.f, 0.f, 25.f), Scale), true, EMythSurface::Marble, Color, true, 16000.f, true);
		}
	}
	UStaticMesh* Beam = MythVisuals::ArtMesh(TEXT("SM_PedimentBeam"));
	const float BeamSize = Beam ? 1.f : 0.f;
	if (!Beam)
	{
		Beam = MythVisuals::Cube();
	}
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const FVector Offset = Facing.RotateVector(FVector(Random.FRandRange(-350.f, 350.f), Random.FRandRange(-250.f, 250.f), 0.f));
		const FRotator Rotation(Random.FRandRange(-12.f, 12.f), Random.FRandRange(0.f, 360.f), Random.FRandRange(-10.f, 10.f));
		// SM_PedimentBeam is 100 x 12 x 8: scale to a 1.5-3 m beam about 30 x 20 cm; the cube is 100^3.
		const FVector Scale = BeamSize > 0.f
			? FVector(Random.FRandRange(1.5f, 3.f), 2.6f, 2.6f)
			: FVector(Random.FRandRange(1.5f, 3.f), 0.3f, 0.2f);
		Owner->AddInstance(Beam, FTransform(Rotation, Center + Offset + FVector(0.f, 0.f, 8.f), Scale), true, EMythSurface::Marble, Color * 0.92f, true, 12000.f, true);
	}
}

void MythDressing::AddSlabs(AMythDressingActor* Owner, const FVector& From, const FVector& To, float HalfWidth, int32 Count, FRandomStream& Random, EMythSurface Surface, const FLinearColor& Color)
{
	if (!Owner)
	{
		return;
	}
	const FVector Delta = To - From;
	const FVector Dir = Delta.GetSafeNormal2D();
	const FVector Side(-Dir.Y, Dir.X, 0.f);
	const float RoadYaw = Dir.Rotation().Yaw;
	const float Tints[] = { 0.8f, 0.92f, 1.05f };
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const float T = Random.FRand();
		const float Lateral = HalfWidth * Random.FRandRange(0.55f, 1.05f) * (Random.FRand() < 0.5f ? -1.f : 1.f);
		const FVector Location = From + Delta * T + Side * Lateral + FVector(0.f, 0.f, Random.FRandRange(1.f, 3.f));
		const FRotator Rotation(Random.FRandRange(-3.f, 3.f), RoadYaw + Random.FRandRange(-14.f, 14.f), Random.FRandRange(-3.f, 3.f));
		const FVector Scale(Random.FRandRange(0.8f, 1.4f), Random.FRandRange(0.6f, 1.f), 0.06f);
		Owner->AddInstance(MythVisuals::Cube(), FTransform(Rotation, Location, Scale), true, Surface, Color * Tints[Random.RandRange(0, 2)], false, 6000.f, false);
	}
}

// ---------------------------------------------------------------------------
// Decals
// ---------------------------------------------------------------------------

int32 MythDressing::SprinkleDecals(UWorld* World, EMythDecal Kind, const FBox2D& Area, float GroundZ, int32 Count, const FVector2D& SizeRange, FRandomStream& Random, const FMythScatterSet* Exclusions)
{
	if (!World || !Area.bIsValid)
	{
		return 0;
	}
	int32 Placed = 0;
	for (int32 Attempt = 0; Attempt < Count * 3 && Placed < Count; ++Attempt)
	{
		const FVector2D Point(Random.FRandRange(Area.Min.X, Area.Max.X), Random.FRandRange(Area.Min.Y, Area.Max.Y));
		const float Size = Random.FRandRange(SizeRange.X, SizeRange.Y);
		const float Yaw = Random.FRandRange(0.f, 360.f);
		if (Exclusions && Exclusions->IsExcluded(Point, Size * 0.5f))
		{
			continue;
		}
		FVector Location, Normal;
		if (!FindGround(World, Point, GroundZ, 80.f, 0.5f, nullptr, Location, Normal))
		{
			continue;
		}
		// Ground decals project downward (X axis along -Z).
		if (!MythVisuals::SpawnDecal(World, Kind, Location, FRotator(-90.f, Yaw, 0.f), FVector(40.f, Size, Size), 0.f))
		{
			return Placed; // decal materials not installed
		}
		++Placed;
	}
	return Placed;
}

int32 MythDressing::DecalsAround(UWorld* World, EMythDecal Kind, const FVector& Center, float Radius, int32 Count, const FVector2D& SizeRange, FRandomStream& Random)
{
	if (!World)
	{
		return 0;
	}
	int32 Placed = 0;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const float Angle = Random.FRandRange(0.f, 2.f * PI);
		const float Distance = Radius * FMath::Sqrt(Random.FRand());
		const float Size = Random.FRandRange(SizeRange.X, SizeRange.Y);
		const FVector Location = Center + FVector(FMath::Cos(Angle) * Distance, FMath::Sin(Angle) * Distance, 0.f);
		if (!MythVisuals::SpawnDecal(World, Kind, Location, FRotator(-90.f, Random.FRandRange(0.f, 360.f), 0.f), FVector(40.f, Size, Size), 0.f))
		{
			return Placed;
		}
		++Placed;
	}
	return Placed;
}

int32 MythDressing::DecalsOnRing(UWorld* World, EMythDecal Kind, const FVector& Center, float Radius, int32 Count, const FVector2D& SizeRange, FRandomStream& Random)
{
	if (!World || Count <= 0)
	{
		return 0;
	}
	int32 Placed = 0;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const float Angle = (Index + Random.FRandRange(-0.3f, 0.3f)) * (2.f * PI / Count);
		const float Size = Random.FRandRange(SizeRange.X, SizeRange.Y);
		const FVector Location = Center + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.f);
		if (!MythVisuals::SpawnDecal(World, Kind, Location, FRotator(-90.f, Random.FRandRange(0.f, 360.f), 0.f), FVector(40.f, Size, Size), 0.f))
		{
			return Placed;
		}
		++Placed;
	}
	return Placed;
}

int32 MythDressing::DecalsAlongWall(UWorld* World, EMythDecal Kind, const FVector& From, const FVector& To, const FVector& Normal, float Spacing, float DecalHeight, FRandomStream& Random)
{
	if (!World || Spacing <= 1.f)
	{
		return 0;
	}
	const FVector Delta = To - From;
	const float Length = Delta.Size2D();
	const FVector Dir = Delta.GetSafeNormal2D();
	const FVector Out = Normal.GetSafeNormal2D();
	// The decal looks into the wall; no roll so the splash stays on the ground line.
	const FRotator Rotation = (-Out).Rotation();
	int32 Placed = 0;
	float Along = Spacing * Random.FRandRange(0.2f, 0.8f);
	while (Along < Length && Placed < 40)
	{
		const float Width = Spacing * Random.FRandRange(0.45f, 0.75f);
		const float Height = DecalHeight * Random.FRandRange(0.7f, 1.2f);
		const FVector Location = From + Dir * Along + Out * 4.f + FVector(0.f, 0.f, Height * 0.45f);
		if (!MythVisuals::SpawnDecal(World, Kind, Location, Rotation, FVector(25.f, Width * 0.5f, Height * 0.5f), 0.f))
		{
			return Placed;
		}
		++Placed;
		Along += Spacing * Random.FRandRange(0.7f, 1.4f);
	}
	return Placed;
}
