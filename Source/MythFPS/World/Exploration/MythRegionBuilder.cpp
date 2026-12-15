#include "World/Exploration/MythRegionBuilder.h"
#include "World/Ambient/MythLifeDressing.h"
#include "World/Ambient/MythWeatherWorld.h"
#include "World/Exploration/MythExplorationObjects.h"
#include "World/Exploration/MythExplorationSubsystem.h"
#include "World/MythWorldObjects.h"
#include "World/MythBreakable.h"
#include "World/Dressing/MythDressing.h"
#include "AI/MythEncounter.h"
#include "Core/MythGameMode.h"
#include "Core/MythVisuals.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"

#define LOCTEXT_NAMESPACE "MythRegions"

const FName AMythRegionBuilder::SanctuaryId(TEXT("Sanctuary"));
const FName AMythRegionBuilder::NecropolisId(TEXT("Necropolis"));
const FName AMythRegionBuilder::GroveId(TEXT("Grove"));

namespace MythRegionBuild
{
	FMythCodexEntry Entry(const TCHAR* Id, const FText& Title, const FText& Body)
	{
		FMythCodexEntry Result;
		Result.Id = FName(Id);
		Result.Title = Title;
		Result.Body = Body;
		return Result;
	}

	template <typename T>
	T* Begin(UWorld* World, const FVector& Location, float Yaw)
	{
		return World->SpawnActorDeferred<T>(T::StaticClass(), FTransform(FRotator(0.f, Yaw, 0.f), Location), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	}

	template <typename T>
	T* Finish(T* Actor)
	{
		if (Actor)
		{
			Actor->FinishSpawning(Actor->GetActorTransform());
		}
		return Actor;
	}

	FTransform At(const FVector& Location, float Yaw)
	{
		return FTransform(FRotator(0.f, Yaw, 0.f), Location);
	}

	// Palette of the two new regions.
	const FLinearColor Sand(0.46f, 0.39f, 0.27f);
	const FLinearColor Sandstone(0.58f, 0.49f, 0.35f);
	const FLinearColor SandstoneDark(0.40f, 0.33f, 0.23f);
	const FLinearColor NecroAccent(0.95f, 0.70f, 0.35f);
	const FLinearColor Loam(0.20f, 0.20f, 0.16f);
	const FLinearColor MossStone(0.30f, 0.32f, 0.27f);
	const FLinearColor GroveAccent(0.55f, 0.90f, 0.75f);
	const FLinearColor Birch(0.80f, 0.78f, 0.72f);
	const FLinearColor Spruce(0.07f, 0.13f, 0.08f);
	const FLinearColor AutumnCrown(0.55f, 0.38f, 0.12f);
	const FLinearColor Ice(0.62f, 0.74f, 0.82f);
	const FLinearColor Bone(0.72f, 0.68f, 0.58f);
}

// ---------------------------------------------------------------------------
// Entry point
// ---------------------------------------------------------------------------

void AMythRegionBuilder::BuildRegions()
{
	if (bRegionsBuilt)
	{
		return;
	}
	bRegionsBuilt = true;

	RegisterRegions();
	BuildSanctuaryGates();
	BuildNecropolis();
	BuildGrove();

	if (UMythExplorationSubsystem* Exploration = UMythExplorationSubsystem::Get(this))
	{
		Exploration->RescanWorld();
		RegionEnteredHandle = Exploration->OnRegionEntered.AddUObject(this, &AMythRegionBuilder::HandleRegionEntered);
	}
}

void AMythRegionBuilder::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UMythExplorationSubsystem* Exploration = UMythExplorationSubsystem::Get(this))
	{
		Exploration->OnRegionEntered.Remove(RegionEnteredHandle);
	}
	Super::EndPlay(EndPlayReason);
}

void AMythRegionBuilder::RegisterRegions()
{
	UMythExplorationSubsystem* Exploration = UMythExplorationSubsystem::Get(this);
	if (!Exploration)
	{
		return;
	}

	FMythRegionInfo Sanctuary;
	Sanctuary.Id = SanctuaryId;
	Sanctuary.DisplayName = LOCTEXT("SanctuaryName", "Святилище на скале");
	Sanctuary.Subtitle = LOCTEXT("SanctuarySub", "Ахейское нагорье · храм бога-кузнеца");
	Sanctuary.Center = FVector::ZeroVector;
	Sanctuary.HalfExtent = FVector2D(4700.f, 3200.f);
	Sanctuary.Entry = MythRegionBuild::At(PlayerSpawnLocation, 0.f);
	Sanctuary.Accent = MythPalette::DivineGold;
	Sanctuary.KillZ = -3000.f;
	Sanctuary.bIsCheckpoint = false;
	Exploration->RegisterRegion(Sanctuary);

	FMythRegionInfo Necropolis;
	Necropolis.Id = NecropolisId;
	Necropolis.DisplayName = LOCTEXT("NecroName", "Некрополь Ирсу");
	Necropolis.Subtitle = LOCTEXT("NecroSub", "Где поля Иалу срослись с Домом праха");
	Necropolis.Center = NecropolisOrigin();
	Necropolis.HalfExtent = FVector2D(6200.f, 4700.f);
	Necropolis.Entry = MythRegionBuild::At(NecropolisOrigin() + FVector(-4800.f, 0.f, 120.f), 0.f);
	Necropolis.Accent = MythRegionBuild::NecroAccent;
	Exploration->RegisterRegion(Necropolis);

	FMythRegionInfo Grove;
	Grove.Id = GroveId;
	Grove.DisplayName = LOCTEXT("GroveName", "Велесово урочище");
	Grove.Subtitle = LOCTEXT("GroveSub", "Славянская чаща у корней мёртвого древа");
	Grove.Center = GroveOrigin();
	Grove.HalfExtent = FVector2D(6200.f, 4700.f);
	Grove.Entry = MythRegionBuild::At(GroveOrigin() + FVector(-4800.f, 0.f, 120.f), 0.f);
	Grove.Accent = MythRegionBuild::GroveAccent;
	Exploration->RegisterRegion(Grove);
}

// ---------------------------------------------------------------------------
// Toolkit
// ---------------------------------------------------------------------------

void AMythRegionBuilder::BeginRegion()
{
	RegionMeshStart = GeneratedMeshes.Num();
}

void AMythRegionBuilder::EndRegion(float CullDistance)
{
	for (int32 Index = RegionMeshStart; Index < GeneratedMeshes.Num(); ++Index)
	{
		if (UStaticMeshComponent* Mesh = GeneratedMeshes[Index])
		{
			Mesh->SetCullDistance(CullDistance);
		}
	}
	RegionMeshStart = GeneratedMeshes.Num();
}

void AMythRegionBuilder::BuildPlateau(const FVector& Origin, const FVector2D& Half, const FLinearColor& GroundColor, const FLinearColor& WallColor, int32 Seed)
{
	FRandomStream Random(Seed);

	CurrentSurface = EMythSurface::Ground;
	AddBlock(Origin + FVector(0.f, 0.f, -50.f), FVector(Half.X * 2.f + 400.f, Half.Y * 2.f + 400.f, 100.f), GroundColor);
	// Cliff skirt under the plateau so the edges read as a mesa in the fog.
	CurrentSurface = EMythSurface::Rock;
	AddBlock(Origin + FVector(0.f, 0.f, -1600.f), FVector(Half.X * 2.f + 200.f, Half.Y * 2.f + 200.f, 3000.f), WallColor * 0.6f);

	// Ruined perimeter walls.
	CurrentSurface = EMythSurface::Stone;
	const float WallHeight = 800.f;
	AddBlock(Origin + FVector(-Half.X - 100.f, 0.f, WallHeight * 0.5f), FVector(200.f, Half.Y * 2.f + 400.f, WallHeight), WallColor);
	AddBlock(Origin + FVector(Half.X + 100.f, 0.f, WallHeight * 0.5f), FVector(200.f, Half.Y * 2.f + 400.f, WallHeight), WallColor);
	AddBlock(Origin + FVector(0.f, -Half.Y - 100.f, WallHeight * 0.5f), FVector(Half.X * 2.f + 400.f, 200.f, WallHeight), WallColor);
	AddBlock(Origin + FVector(0.f, Half.Y + 100.f, WallHeight * 0.5f), FVector(Half.X * 2.f + 400.f, 200.f, WallHeight), WallColor);

	UStaticMesh* Chipped = MythVisuals::ArtMesh(TEXT("SM_BlockChipped"));
	const int32 Count = FMath::CeilToInt(Half.X * 2.f / 650.f);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const float X = -Half.X + 300.f + Index * 650.f;
		for (const float Side : { 1.f, -1.f })
		{
			const float Height = Random.FRandRange(60.f, 260.f);
			const FVector Location = Origin + FVector(X + (Side > 0.f ? 0.f : 280.f), Side * (Half.Y + 100.f), WallHeight + Height * 0.5f);
			if (Chipped)
			{
				AddArt(Chipped, Location, FVector(2.6f, 1.6f, Height / 100.f), FRotator(0.f, Random.FRandRange(-4.f, 4.f), 0.f), EMythSurface::Stone, WallColor * 0.9f);
			}
			else
			{
				AddBlock(Location, FVector(260.f, 160.f, Height), WallColor * 0.9f);
			}
		}
	}

	// Rubble against the walls and crags outside them: instanced (one batch per mesh, surface and tint).
	RegionDressing = MythDressing::SpawnArea(GetWorld(), Origin);
	AMythDressingActor* Rocks = RegionDressing.Get();
	const float Tints[] = { 0.75f, 0.9f, 1.05f };
	const TCHAR* RockNames[] = { TEXT("SM_Rock1"), TEXT("SM_Rock2"), TEXT("SM_Rock3"), TEXT("SM_Rock4") };
	if (Rocks && MythVisuals::ArtMesh(RockNames[0]))
	{
		for (int32 Index = 0; Index < 30; ++Index)
		{
			const bool bLongSide = Index % 2 == 0;
			const float T = Random.FRandRange(-0.95f, 0.95f);
			const float Side = Random.FRand() < 0.5f ? -1.f : 1.f;
			const FVector Local = bLongSide
				? FVector(T * Half.X, Side * Random.FRandRange(Half.Y - 220.f, Half.Y - 80.f), -10.f)
				: FVector(Side * Random.FRandRange(Half.X - 220.f, Half.X - 80.f), T * Half.Y, -10.f);
			// Keep the gate wall clear (gates stand on the west side).
			if (Local.X < -Half.X + 900.f && FMath::Abs(Local.Y) < 2200.f)
			{
				continue;
			}
			const float S = Random.FRandRange(0.8f, 2.0f);
			const FVector Scale(S, S, S * Random.FRandRange(0.6f, 1.1f));
			const FRotator Rotation(0.f, Random.FRandRange(0.f, 360.f), 0.f);
			UStaticMesh* Mesh = MythVisuals::ArtMesh(RockNames[Random.RandRange(0, 3)]);
			const FLinearColor Tint = WallColor * Tints[Random.RandRange(0, 2)];
			Rocks->AddInstance(Mesh, FTransform(Rotation, Origin + Local, Scale), true, VarySurface(EMythSurface::Rock, Origin + Local, Scale * 100.f), Tint, true, 15000.f, true);
		}
		for (int32 Index = 0; Index < 40; ++Index)
		{
			const float Angle = Random.FRandRange(0.f, 2.f * PI);
			const float Radius = Random.FRandRange(1.08f, 1.4f);
			const FVector Local(FMath::Cos(Angle) * Half.X * Radius, FMath::Sin(Angle) * Half.Y * Radius, Random.FRandRange(-1200.f, -150.f));
			const float S = Random.FRandRange(5.f, 13.f);
			const FVector Scale(S, S, S * Random.FRandRange(0.8f, 2.f));
			const FRotator Rotation(Random.FRandRange(-10.f, 10.f), Random.FRandRange(0.f, 360.f), 0.f);
			UStaticMesh* Mesh = MythVisuals::ArtMesh(RockNames[Random.RandRange(0, 3)]);
			const FLinearColor Tint = WallColor * Tints[Random.RandRange(0, 2)] * 0.85f;
			Rocks->AddInstance(Mesh, FTransform(Rotation, Origin + Local, Scale), true, VarySurface(EMythSurface::Rock, Origin + Local, FVector(900.f)), Tint, false, 40000.f, true);
		}
	}
}

void AMythRegionBuilder::AddDetail(UStaticMesh* Mesh, const FVector& Center, const FVector& SizeCm, const FRotator& Rotation, EMythSurface Surface, const FLinearColor& Color, bool bCastShadow, float CullDistance)
{
	if (!Mesh)
	{
		return;
	}
	if (AMythDressingActor* Dressing = RegionDressing.Get())
	{
		// Quantised tint: instances batch per (mesh, surface, colour).
		const FLinearColor Tint(FMath::RoundToFloat(Color.R * 50.f) / 50.f, FMath::RoundToFloat(Color.G * 50.f) / 50.f, FMath::RoundToFloat(Color.B * 50.f) / 50.f, 1.f);
		Dressing->AddInstance(Mesh, FTransform(Rotation, Center, SizeCm / 100.f), true, Surface, Tint, false, CullDistance, bCastShadow);
		return;
	}
	const EMythSurface SavedSurface = CurrentSurface;
	const bool bSavedVary = bVarySurfaces;
	CurrentSurface = Surface;
	bVarySurfaces = false;
	if (UStaticMeshComponent* Component = AddShape(Mesh, Center, SizeCm, Color, Rotation, false))
	{
		Component->SetCastShadow(bCastShadow);
	}
	CurrentSurface = SavedSurface;
	bVarySurfaces = bSavedVary;
}

void AMythRegionBuilder::AddCollider(const FVector& Center, const FVector& SizeCm, const FRotator& Rotation)
{
	if (UStaticMeshComponent* Box = AddShape(MythVisuals::Cube(), Center, SizeCm, FLinearColor::Gray, Rotation, true))
	{
		Box->SetVisibility(false);
		Box->SetCastShadow(false);
	}
}

void AMythRegionBuilder::AddWallCourses(const FVector& From, const FVector& To, float Height, float Thickness, float DoorWidth, const FLinearColor& Color, bool bCrown)
{
	const FVector Delta = To - From;
	const float Length = Delta.Size2D();
	if (Length < 1.f)
	{
		return;
	}
	const FVector Dir = Delta.GetSafeNormal2D();
	const FRotator Facing(0.f, Dir.Rotation().Yaw, 0.f);
	// Walls along Y sit 4 mm higher: no coplanar tops where two courses cross at a corner.
	const float Lift = FMath::Abs(Dir.Y) > 0.7f ? 0.4f : 0.f;
	UStaticMesh* Cube = MythVisuals::Cube();
	auto Course = [&](float Z0, float H, float Proud, const FLinearColor& Tint, EMythSurface Surface, bool bSkipDoor, bool bShadow)
	{
		const FVector Up(0.f, 0.f, Z0 + H * 0.5f + Lift);
		const float Depth = Thickness + Proud * 2.f;
		const float End = Thickness * 0.5f + Proud; // wraps the corner
		if (bSkipDoor && DoorWidth > 0.f)
		{
			const float Segment = (Length - DoorWidth) * 0.5f;
			AddDetail(Cube, From + Dir * (Segment - End) * 0.5f + Up, FVector(Segment + End, Depth, H), Facing, Surface, Tint, bShadow);
			AddDetail(Cube, To - Dir * (Segment - End) * 0.5f + Up, FVector(Segment + End, Depth, H), Facing, Surface, Tint, bShadow);
			return;
		}
		AddDetail(Cube, From + Delta * 0.5f + Up, FVector(Length + End * 2.f, Depth, H), Facing, Surface, Tint, bShadow);
	};
	Course(0.f, 55.f, 14.f, Color * 0.72f, EMythSurface::Sandstone, true, true);        // base course
	Course(55.f, 14.f, 7.f, Color * 0.86f, EMythSurface::Sandstone, true, false);       // fillet
	if (Height > 200.f)
	{
		Course(Height * 0.55f, 6.f, 1.5f, Color * 0.68f, EMythSurface::Stone, true, false); // masonry course line
	}
	if (bCrown)
	{
		Course(Height - 40.f, 22.f, 10.f, Color * 0.88f, EMythSurface::Sandstone, false, true); // cornice
		Course(Height - 18.f, 60.f, 22.f, Color * 0.96f, EMythSurface::Sandstone, false, true); // crown wrapping the roof edge
	}
}

void AMythRegionBuilder::AddPylon(const FVector& Base, float Yaw, float Width, float Depth, float Height, const FLinearColor& Color)
{
	const FRotator Facing(0.f, Yaw, 0.f);
	auto L = [&Base, &Facing](float X, float Y, float Z) { return Base + Facing.RotateVector(FVector(X, Y, Z)); };
	UStaticMesh* Cube = MythVisuals::Cube();
	UStaticMesh* Cylinder = MythVisuals::Cylinder();
	constexpr float Batter = 0.84f; // top / base width: the trapezoid silhouette
	AddCollider(L(0.f, 0.f, Height * 0.5f), FVector(Depth * 0.9f, Width * 0.9f, Height), Facing);

	// Battered tower: five courses, each a little narrower.
	constexpr int32 Tiers = 5;
	const float TierHeight = Height / Tiers;
	for (int32 Tier = 0; Tier < Tiers; ++Tier)
	{
		const float F = FMath::Lerp(1.f, Batter, (Tier + 0.5f) / Tiers);
		AddDetail(Cube, L(0.f, 0.f, TierHeight * (Tier + 0.5f)), FVector(Depth * F, Width * F, TierHeight + 1.f), Facing, EMythSurface::Sandstone, Color * (Tier % 2 == 0 ? 1.f : 0.95f), true, 30000.f);
	}
	// Corner rolls following the batter.
	for (const float SX : { -1.f, 1.f })
	{
		for (const float SY : { -1.f, 1.f })
		{
			const FVector Bottom = L(SX * Depth * 0.5f, SY * Width * 0.5f, 0.f);
			const FVector Top = L(SX * Depth * 0.5f * Batter, SY * Width * 0.5f * Batter, Height);
			const FVector Axis = (Top - Bottom).GetSafeNormal();
			AddDetail(Cylinder, (Bottom + Top) * 0.5f, FVector(18.f, 18.f, (Top - Bottom).Size()), FRotationMatrix::MakeFromZ(Axis).Rotator(), EMythSurface::Sandstone, Color * 0.9f, false, 15000.f);
		}
	}
	// Torus roll along the top edges, cavetto cornice and a capping slab.
	const float TopDepth = Depth * Batter, TopWidth = Width * Batter;
	const FRotator AlongX = FRotationMatrix::MakeFromZ(Facing.RotateVector(FVector::ForwardVector)).Rotator();
	const FRotator AlongY = FRotationMatrix::MakeFromZ(Facing.RotateVector(FVector::RightVector)).Rotator();
	for (const float Side : { -1.f, 1.f })
	{
		AddDetail(Cylinder, L(Side * TopDepth * 0.5f, 0.f, Height - 9.f), FVector(18.f, 18.f, TopWidth), AlongY, EMythSurface::Sandstone, Color * 0.9f, false, 15000.f);
		AddDetail(Cylinder, L(0.f, Side * TopWidth * 0.5f, Height - 9.f), FVector(18.f, 18.f, TopDepth), AlongX, EMythSurface::Sandstone, Color * 0.9f, false, 15000.f);
	}
	AddDetail(Cube, L(0.f, 0.f, Height + 11.f), FVector(TopDepth + 30.f, TopWidth + 30.f, 22.f), Facing, EMythSurface::Sandstone, Color * 0.9f, true, 30000.f);
	AddDetail(Cube, L(0.f, 0.f, Height + 36.f), FVector(TopDepth + 56.f, TopWidth + 56.f, 28.f), Facing, EMythSurface::Sandstone, Color * 1.04f, true, 30000.f);
	AddDetail(Cube, L(0.f, 0.f, Height + 56.f), FVector(TopDepth + 40.f, TopWidth + 40.f, 12.f), Facing, EMythSurface::Stone, Color * 0.8f, true, 30000.f);
	// Inscribed panel and two bands on the front and back faces (a few cm proud of the stepped batter, darker).
	for (const float Side : { -1.f, 1.f })
	{
		auto FaceX = [&](float Z) { return Depth * 0.5f * FMath::Lerp(1.f, Batter, Z / Height) + 3.f; };
		auto FaceWidth = [&](float Z) { return Width * FMath::Lerp(1.f, Batter, Z / Height); };
		AddDetail(Cube, L(Side * FaceX(Height * 0.5f), 0.f, Height * 0.5f), FVector(10.f, FaceWidth(Height * 0.5f) * 0.55f, Height * 0.42f), Facing, EMythSurface::Stone, Color * 0.55f, false, 12000.f);
		for (const float Band : { 0.2f, 0.78f })
		{
			AddDetail(Cube, L(Side * FaceX(Height * Band), 0.f, Height * Band), FVector(10.f, FaceWidth(Height * Band) - 4.f, 14.f), Facing, EMythSurface::Stone, Color * 0.6f, false, 12000.f);
		}
	}
}

void AMythRegionBuilder::AddObelisk(const FVector& Base, float Height, const FLinearColor& Color)
{
	// Collision keeps the old footprint (200 cm base, a two-step shaft); the look is instanced detail.
	UStaticMesh* Cube = MythVisuals::Cube();
	AddCollider(Base + FVector(0.f, 0.f, 40.f), FVector(200.f, 200.f, 80.f));
	AddCollider(Base + FVector(0.f, 0.f, 80.f + Height * 0.25f), FVector(116.f, 116.f, Height * 0.5f));
	AddCollider(Base + FVector(0.f, 0.f, 80.f + Height * 0.75f), FVector(88.f, 88.f, Height * 0.5f));
	// Two base steps and a dark fillet under the shaft.
	AddDetail(Cube, Base + FVector(0.f, 0.f, 12.f), FVector(260.f, 260.f, 24.f), FRotator::ZeroRotator, EMythSurface::Sandstone, Color * 0.78f, true, 20000.f);
	AddDetail(Cube, Base + FVector(0.f, 0.f, 46.f), FVector(225.f, 225.f, 44.f), FRotator::ZeroRotator, EMythSurface::Sandstone, Color * 0.86f, true, 20000.f);
	AddDetail(Cube, Base + FVector(0.f, 0.f, 74.f), FVector(198.f, 198.f, 12.f), FRotator::ZeroRotator, EMythSurface::Stone, Color * 0.6f, false, 12000.f);
	// Tapered shaft: six courses from 130 to 76 cm, inscribed columns on the lower four.
	constexpr int32 Courses = 6;
	const float CourseHeight = Height / Courses;
	auto WidthAt = [](float F) { return FMath::Lerp(130.f, 76.f, F); };
	float Z = 80.f;
	for (int32 Course = 0; Course < Courses; ++Course)
	{
		const float W = WidthAt((Course + 0.5f) / Courses);
		AddDetail(Cube, Base + FVector(0.f, 0.f, Z + CourseHeight * 0.5f), FVector(W, W, CourseHeight + 0.5f), FRotator::ZeroRotator, EMythSurface::Sandstone, Color * (Course % 2 == 0 ? 1.f : 0.95f), true, 30000.f);
		if (Course < 4)
		{
			for (int32 Face = 0; Face < 4; ++Face)
			{
				const FRotator FaceYaw(0.f, Face * 90.f, 0.f);
				AddDetail(Cube, Base + FaceYaw.RotateVector(FVector(W * 0.5f + 0.5f, 0.f, Z + CourseHeight * 0.5f)), FVector(3.f, W * 0.3f, CourseHeight * 0.82f), FaceYaw, EMythSurface::Stone, Color * 0.5f, false, 12000.f);
			}
		}
		Z += CourseHeight;
	}
	// Two darker bands around the shaft.
	for (const int32 Band : { 2, 4 })
	{
		const float W = WidthAt(static_cast<float>(Band) / Courses) + 10.f;
		AddDetail(Cube, Base + FVector(0.f, 0.f, 80.f + Band * CourseHeight), FVector(W, W, 14.f), FRotator::ZeroRotator, EMythSurface::Stone, Color * 0.6f, false, 12000.f);
	}
	// Gilded pyramidion catching the sun: stepped, with a point.
	const float Widths[] = { 84.f, 64.f, 44.f, 24.f };
	const float Heights[] = { 18.f, 16.f, 14.f, 12.f };
	for (int32 Step = 0; Step < 4; ++Step)
	{
		AddDetail(Cube, Base + FVector(0.f, 0.f, Z + Heights[Step] * 0.5f), FVector(Widths[Step], Widths[Step], Heights[Step] + 0.5f), FRotator(0.f, 0.f, 0.f), EMythSurface::Bronze, MythPalette::DivineGold, true, 30000.f);
		Z += Heights[Step];
	}
	AddDetail(MythVisuals::Cone(), Base + FVector(0.f, 0.f, Z + 11.f), FVector(18.f, 18.f, 22.f), FRotator::ZeroRotator, EMythSurface::Bronze, MythPalette::DivineGold, false, 30000.f);
}

void AMythRegionBuilder::AddStepPyramid(const FVector& Base, float HalfSize, float TierHeight, int32 Tiers, const FLinearColor& Color, bool bCollision)
{
	CurrentSurface = EMythSurface::Stone;
	for (int32 Tier = 0; Tier < Tiers; ++Tier)
	{
		const float H = HalfSize * (1.f - static_cast<float>(Tier) / Tiers);
		AddShape(MythVisuals::Cube(), Base + FVector(0.f, 0.f, TierHeight * (Tier + 0.5f)), FVector(H * 2.f, H * 2.f, TierHeight), Color * (1.f - 0.04f * Tier), FRotator::ZeroRotator, bCollision);
	}
}

void AMythRegionBuilder::AddRoom(const FVector& Min, const FVector& Max, float Height, float Thickness, int32 DoorSide, float DoorWidth, const FLinearColor& Color, bool bRoof)
{
	// DoorSide: 0 none, 1 east (+X), 2 west (-X), 3 north (+Y), 4 south (-Y). DoorWidth < 0: no wall on that side.
	const float Z = Min.Z;
	const FVector SW(Min.X, Min.Y, Z), SE(Max.X, Min.Y, Z), NW(Min.X, Max.Y, Z), NE(Max.X, Max.Y, Z);
	// A negative DoorWidth leaves that side fully open (the room leans on another wall).
	auto Side = [&](int32 SideIndex, const FVector& From, const FVector& To)
	{
		if (DoorSide == SideIndex && DoorWidth < 0.f)
		{
			return;
		}
		AddWallWithDoor(From, To, Height, Thickness, DoorSide == SideIndex ? DoorWidth : 0.f, Color);
	};
	Side(1, SE, NE);
	Side(2, SW, NW);
	Side(3, NW, NE);
	Side(4, SW, SE);
	if (bRoof)
	{
		const FVector Center = (Min + Max) * 0.5f;
		AddBlock(FVector(Center.X, Center.Y, Z + Height + 20.f), FVector(Max.X - Min.X + Thickness, Max.Y - Min.Y + Thickness, 40.f), Color * 0.9f);
	}
}

void AMythRegionBuilder::AddBrazier(const FVector& Base, const FLinearColor& FireColor)
{
	// A real fire in the bowl: the breakable brazier (bronze tripod, glowing coals, a flame);
	// knocked over, it spills coals that set the grass alight.
	SpawnBreakableEx(static_cast<uint8>(EMythBreakableKind::Brazier), Base, 0.f, 0.f, 0.f, FMath::RoundToInt(Base.X * 0.01f + Base.Y * 0.013f), FireColor);
}

void AMythRegionBuilder::AddTree(const FVector& Base, FRandomStream& Random, bool bSpruce)
{
	if (bSpruce)
	{
		const float Height = Random.FRandRange(1000.f, 1500.f);
		CurrentSurface = EMythSurface::Wood;
		AddShape(MythVisuals::Cylinder(), Base + FVector(0.f, 0.f, Height * 0.5f), FVector(55.f, 55.f, Height), MythPalette::Wood * 0.8f);
		CurrentSurface = EMythSurface::Plain;
		const int32 LayerCount = 4;
		for (int32 Layer = 0; Layer < LayerCount; ++Layer)
		{
			const float Alpha = static_cast<float>(Layer) / LayerCount;
			const float Size = FMath::Lerp(520.f, 180.f, Alpha) * Random.FRandRange(0.9f, 1.1f);
			const float Z = Height * FMath::Lerp(0.32f, 0.88f, Alpha);
			AddShape(MythVisuals::Cone(), Base + FVector(0.f, 0.f, Z), FVector(Size, Size, Size * 1.1f), MythRegionBuild::Spruce * Random.FRandRange(0.8f, 1.2f), FRotator(0.f, Random.FRandRange(0.f, 90.f), 0.f), false);
		}
		return;
	}
	const float Height = Random.FRandRange(850.f, 1300.f);
	const float Lean = Random.FRandRange(-4.f, 4.f);
	CurrentSurface = EMythSurface::Plain;
	AddShape(MythVisuals::Cylinder(), Base + FVector(0.f, 0.f, Height * 0.5f), FVector(40.f, 40.f, Height), MythRegionBuild::Birch * Random.FRandRange(0.9f, 1.05f), FRotator(Lean, Random.FRandRange(0.f, 360.f), 0.f));
	for (int32 Crown = 0; Crown < 2; ++Crown)
	{
		const float Size = Random.FRandRange(320.f, 480.f);
		const FVector Offset(Random.FRandRange(-90.f, 90.f), Random.FRandRange(-90.f, 90.f), Height * Random.FRandRange(0.78f, 0.98f));
		AddShape(MythVisuals::Sphere(), Base + Offset, FVector(Size, Size, Size * 0.75f), MythRegionBuild::AutumnCrown * Random.FRandRange(0.75f, 1.15f), FRotator::ZeroRotator, false);
	}
}

// ---------------------------------------------------------------------------
// Spawners
// ---------------------------------------------------------------------------

AMythZoneGate* AMythRegionBuilder::SpawnGate(const FVector& Location, float Yaw, FName Id, const FText& DestinationName, const FTransform& Destination, FName RequiredEvent, FName RequiredKey, const FText& LockedHint, const FLinearColor& Color)
{
	AMythZoneGate* Gate = MythRegionBuild::Begin<AMythZoneGate>(GetWorld(), Location, Yaw);
	if (Gate)
	{
		Gate->PersistentId = Id;
		Gate->DestinationName = DestinationName;
		Gate->Destination = Destination;
		Gate->RequiredEvent = RequiredEvent;
		Gate->RequiredKey = RequiredKey;
		Gate->LockedHint = LockedHint;
		Gate->MembraneColor = Color;
		Gate->ObjectName = FText::Format(LOCTEXT("GateTo", "Врата Сплетения: {0}"), DestinationName);
	}
	return MythRegionBuild::Finish(Gate);
}

AMythPointOfInterest* AMythRegionBuilder::SpawnLandmark(const FVector& Location, FName Id, const FText& Name, const FMythCodexEntry& Entry, const FLinearColor& Color, float Radius)
{
	AMythPointOfInterest* Poi = MythRegionBuild::Begin<AMythPointOfInterest>(GetWorld(), Location, 0.f);
	if (Poi)
	{
		Poi->PersistentId = Id;
		Poi->DisplayName = Name;
		Poi->CodexEntry = Entry;
		Poi->BeaconColor = Color;
		Poi->DiscoveryRadius = Radius;
	}
	return MythRegionBuild::Finish(Poi);
}

AMythLoreTablet* AMythRegionBuilder::SpawnLore(const FVector& Location, float Yaw, FName Id, const FText& ObjectName, const FText& Action, const FMythCodexEntry& Entry)
{
	AMythLoreTablet* Tablet = MythRegionBuild::Begin<AMythLoreTablet>(GetWorld(), Location, Yaw);
	if (Tablet)
	{
		Tablet->PersistentId = Id;
		if (!ObjectName.IsEmpty())
		{
			Tablet->ObjectName = ObjectName;
		}
		if (!Action.IsEmpty())
		{
			Tablet->ActionText = Action;
		}
		Tablet->CodexEntry = Entry;
		Tablet->ExperienceReward = 20;
	}
	return MythRegionBuild::Finish(Tablet);
}

AMythTreasury* AMythRegionBuilder::SpawnCache(const FVector& Location, float Yaw, FName Id, int32 Ichor)
{
	AMythTreasury* Treasury = MythRegionBuild::Begin<AMythTreasury>(GetWorld(), Location, Yaw);
	if (Treasury)
	{
		Treasury->PersistentId = Id;
		Treasury->IchorReward = Ichor;
		Treasury->ObjectName = LOCTEXT("CacheName", "Тайник");
	}
	return MythRegionBuild::Finish(Treasury);
}

AMythGodShard* AMythRegionBuilder::SpawnShard(const FVector& Location, FName Id)
{
	AMythGodShard* Shard = MythRegionBuild::Begin<AMythGodShard>(GetWorld(), Location, 0.f);
	if (Shard)
	{
		Shard->PersistentId = Id;
	}
	return MythRegionBuild::Finish(Shard);
}

AMythSecretDoor* AMythRegionBuilder::SpawnSecretDoor(const FVector& Location, float Yaw, FName Id, const FVector& Size, EMythSurface Surface, const FLinearColor& Color, FName Event)
{
	AMythSecretDoor* Door = MythRegionBuild::Begin<AMythSecretDoor>(GetWorld(), Location, Yaw);
	if (Door)
	{
		Door->PersistentId = Id;
		Door->DoorSize = Size;
		Door->Surface = Surface;
		Door->Color = Color;
		Door->ObjectiveEvent = Event;
	}
	return MythRegionBuild::Finish(Door);
}

AMythRuneStone* AMythRegionBuilder::SpawnRune(const FVector& Location, float Yaw, const FLinearColor& Color)
{
	AMythRuneStone* Rune = MythRegionBuild::Begin<AMythRuneStone>(GetWorld(), Location, Yaw);
	if (Rune)
	{
		Rune->RuneColor = Color;
	}
	return MythRegionBuild::Finish(Rune);
}

void AMythRegionBuilder::SpawnCrackedWall(const FVector& Center, float Yaw, FName Id, const FVector& Size, const FLinearColor& Color)
{
	if (AMythCrackedWall* Wall = MythRegionBuild::Begin<AMythCrackedWall>(GetWorld(), Center, Yaw))
	{
		Wall->PersistentId = Id;
		Wall->WallSize = Size;
		Wall->Color = Color;
		MythRegionBuild::Finish(Wall);
	}
}

void AMythRegionBuilder::SpawnPressurePlate(const FVector& Location, AMythSecretDoor* Door, const FVector2D& Size, const FText& Message)
{
	// The trigger box is 120 high and centred on the actor: lift it so the plate sits on the floor.
	if (AMythPressurePlate* Plate = MythRegionBuild::Begin<AMythPressurePlate>(GetWorld(), Location + FVector(0.f, 0.f, 60.f), 0.f))
	{
		Plate->Door = Door;
		Plate->PlateSize = Size;
		if (!Message.IsEmpty())
		{
			Plate->Message = Message;
		}
		MythRegionBuild::Finish(Plate);
	}
}

FMythEncounterSpawn AMythRegionBuilder::MakeSpawn(EMythEnemyRole Role, const FVector& Location, float Yaw)
{
	FMythEncounterSpawn Spawn;
	Spawn.Role = Role;
	Spawn.Transform = MythRegionBuild::At(Location, Yaw);
	return Spawn;
}

void AMythRegionBuilder::AddPatrol(FName RegionId, EMythEnemyRole InRole, const FVector& Location, float Yaw)
{
	PendingPatrols.FindOrAdd(RegionId).Add(MakeSpawn(InRole, Location, Yaw));
}

void AMythRegionBuilder::AddAmbush(FName EventId, const TArray<FMythEncounterSpawn>& Spawns)
{
	AMythEncounter* Ambush = GetWorld()->SpawnActorDeferred<AMythEncounter>(AMythEncounter::StaticClass(), FTransform::Identity, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Ambush)
	{
		Ambush->ActivationEvent = EventId;
		Ambush->SpawnInterval = 0.5f;
		Ambush->Spawns = Spawns;
		Ambush->FinishSpawning(FTransform::Identity);
	}
}

void AMythRegionBuilder::HandleRegionEntered(FName RegionId)
{
	if (SpawnedPatrols.Contains(RegionId))
	{
		return;
	}
	SpawnedPatrols.Add(RegionId);
	if (const TArray<FMythEncounterSpawn>* Patrols = PendingPatrols.Find(RegionId))
	{
		for (const FMythEncounterSpawn& Spawn : *Patrols)
		{
			SpawnEnemy(Spawn.Role, Spawn.Transform.GetLocation(), Spawn.Transform.Rotator().Yaw);
		}
	}
}

// ---------------------------------------------------------------------------
// Sanctuary: two gates beside the spawn
// ---------------------------------------------------------------------------

void AMythRegionBuilder::BuildSanctuaryGates()
{
	const FVector N = NecropolisOrigin();
	const FVector G = GroveOrigin();

	SpawnGate(FVector(-3700.f, 1900.f, 0.f), -90.f, TEXT("Gate_Sanctuary_Necropolis"),
		LOCTEXT("ToNecro", "Некрополь Ирсу"), MythRegionBuild::At(N + FVector(-4800.f, 0.f, 120.f), 0.f),
		AMythGameMode::EventAltarActivated, NAME_None,
		LOCTEXT("NecroLocked", "Врата Сплетения спят. Их разбудит дар алтаря бога-кузнеца"),
		MythRegionBuild::NecroAccent);

	SpawnGate(FVector(-3700.f, -1900.f, 0.f), 90.f, TEXT("Gate_Sanctuary_Grove"),
		LOCTEXT("ToGrove", "Велесово урочище"), MythRegionBuild::At(G + FVector(-4800.f, 0.f, 120.f), 0.f),
		NAME_None, TEXT("Necropolis_Ziggurat"),
		LOCTEXT("GroveLocked", "Врата спят. Путь откроется с вершины зиккурата в Некрополе Ирсу"),
		MythRegionBuild::GroveAccent);

	// Low plinths so the gates read as part of the ruin.
	CurrentSurface = EMythSurface::Stone;
	AddBlock(FVector(-3700.f, 1900.f, 6.f), FVector(700.f, 400.f, 12.f), MythPalette::MarbleDark);
	AddBlock(FVector(-3700.f, -1900.f, 6.f), FVector(700.f, 400.f, 12.f), MythPalette::MarbleDark);
}

// ---------------------------------------------------------------------------
// Necropolis of Irsu (Egyptian + Mesopotamian)
// ---------------------------------------------------------------------------

void AMythRegionBuilder::BuildNecropolis()
{
	using namespace MythRegionBuild;
	const FVector O = NecropolisOrigin();
	auto P = [&O](float X, float Y, float Z = 0.f) { return O + FVector(X, Y, Z); };
	const FName Region = NecropolisId;

	BeginRegion();
	SurfaceTheme = 1; // dry: sandstone blocks, sand patches, no moss
	BuildPlateau(O, FVector2D(6000.f, 4500.f), Sand, Sandstone, 3141);

	// --- Gates (west wall) ---
	SpawnGate(P(-5300.f, 0.f), 0.f, TEXT("Gate_Necropolis_Sanctuary"),
		LOCTEXT("ToSanctuary", "Святилище на скале"), At(FVector(-3700.f, 1450.f, 120.f), -90.f), NAME_None, NAME_None, FText::GetEmpty(), MythPalette::DivineGold);
	SpawnGate(P(-5300.f, -1600.f), 0.f, TEXT("Gate_Necropolis_Grove"),
		LOCTEXT("ToGrove2", "Велесово урочище"), At(GroveOrigin() + FVector(-4800.f, 1600.f, 120.f), 0.f), NAME_None, TEXT("Necropolis_Ziggurat"),
		LOCTEXT("GroveLocked2", "Врата спят. Поднимитесь на вершину зиккурата"), GroveAccent);
	// Pylons flank both gates (the arch pillars stand at +-230 cm).
	for (const float GateY : { 0.f, -1600.f })
	{
		for (const float Side : { -1.f, 1.f })
		{
			AddPylon(P(-5300.f, GateY + Side * 470.f), 0.f, 360.f, 220.f, 760.f, Sandstone);
		}
	}

	// --- Avenue of obelisks ---
	CurrentSurface = EMythSurface::Paving;
	AddBlock(P(-1950.f, 0.f, 1.f), FVector(6100.f, 700.f, 4.f), SandstoneDark);
	for (int32 Index = 0; Index < 5; ++Index)
	{
		const float X = -4000.f + Index * 1000.f;
		AddObelisk(P(X, 620.f), 900.f + (Index % 2) * 150.f, Sandstone);
		if (Index != 3)
		{
			AddObelisk(P(X, -620.f), 900.f + ((Index + 1) % 2) * 150.f, Sandstone);
		}
	}
	// One obelisk has fallen across the avenue's edge: cover and a silhouette.
	CurrentSurface = EMythSurface::Stone;
	AddBlock(P(-1150.f, -900.f, 60.f), FVector(900.f, 120.f, 120.f), Sandstone, FRotator(0.f, 25.f, 0.f));
	AddBlock(P(-500.f, -1150.f, 50.f), FVector(380.f, 100.f, 100.f), Sandstone, FRotator(0.f, 25.f, 0.f));

	AddBrazier(P(-4600.f, 450.f), MythPalette::Ember);
	AddBrazier(P(-4600.f, -450.f), MythPalette::Ember);

	SpawnLandmark(P(-2500.f, 0.f), TEXT("Necropolis_Avenue"), LOCTEXT("AvenueName", "Аллея обелисков"),
		Entry(TEXT("Codex_Irsu"), LOCTEXT("IrsuTitle", "Ирсу, город погребённых"),
			LOCTEXT("IrsuBody", "Когда в Сумерки рухнули небеса, загробные царства тоже потеряли опору. Тростниковые поля Иалу провалились в серый Дом праха, где мёртвые едят глину. Теперь их обитатели живут бок о бок: одни строят гробницы на века, другие помнят только пыль. Город назвали Ирсу — «шов».")),
		NecroAccent, 800.f);

	SpawnLore(P(-4300.f, 380.f), -90.f, TEXT("Necropolis_Tablet_Gate"), LOCTEXT("StelaName", "Стела у врат"), LOCTEXT("StelaAction", "Прочесть"),
		Entry(TEXT("Codex_Gates"), LOCTEXT("GatesTitle", "Врата Сплетения"),
			LOCTEXT("GatesBody", "«Земли срослись, но не смешались: между ними остались швы, и по швам течёт ихор. Гильдия ставит на них базальтовые арки и зовёт их вратами. Кто войдёт без Искры в груди, выйдет по ту сторону без памяти. Кто войдёт с Искрой — выйдет без страха.»")));

	// --- Rune puzzle: three runes on the obelisks guard the burial chamber ---
	const FLinearColor RuneColor(0.25f, 0.85f, 1.f);
	AMythRuneStone* RuneA = SpawnRune(P(-3000.f, 430.f), -90.f, RuneColor);
	AMythRuneStone* RuneB = SpawnRune(P(-1000.f, -430.f), 90.f, RuneColor);
	AMythRuneStone* RuneC = SpawnRune(P(0.f, 430.f), -90.f, RuneColor);

	// --- Ziggurat of the Tablet of Destinies ---
	const FVector C = P(3200.f, 0.f);
	const float Half0 = 1600.f, Tier0 = 400.f;
	CurrentSurface = EMythSurface::Stone;
	// Tier 0 is hollow: the burial chamber, entered from the east through a sealed slab.
	AddWallWithDoor(C + FVector(-1200.f, -Half0, 0.f), C + FVector(-1200.f, Half0, 0.f), Tier0 - 40.f, 800.f, 0.f, Sandstone);
	AddWallWithDoor(C + FVector(1200.f, -Half0, 0.f), C + FVector(1200.f, Half0, 0.f), Tier0 - 40.f, 800.f, 300.f, Sandstone);
	AddWallWithDoor(C + FVector(-800.f, Half0 - 400.f, 0.f), C + FVector(800.f, Half0 - 400.f, 0.f), Tier0 - 40.f, 800.f, 0.f, Sandstone);
	AddWallWithDoor(C + FVector(-800.f, -Half0 + 400.f, 0.f), C + FVector(800.f, -Half0 + 400.f, 0.f), Tier0 - 40.f, 800.f, 0.f, Sandstone);
	AddBlock(C + FVector(0.f, 0.f, Tier0 - 20.f), FVector(Half0 * 2.f, Half0 * 2.f, 40.f), Sandstone * 0.95f);
	AddStairs(C + FVector(-Half0 - 400.f, 0.f, 0.f), FVector(1.f, 0.f, 0.f), 10, 40.f, 40.f, 500.f, SandstoneDark);

	const float TierHalves[] = { 1200.f, 800.f, 450.f };
	float TierBase = Tier0;
	for (int32 Tier = 0; Tier < 3; ++Tier)
	{
		const float H = TierHalves[Tier];
		AddBlock(C + FVector(0.f, 0.f, TierBase + 160.f), FVector(H * 2.f, H * 2.f, 320.f), Sandstone * (0.97f - 0.03f * Tier));
		AddStairs(C + FVector(-H - 336.f, 0.f, TierBase), FVector(1.f, 0.f, 0.f), 8, 40.f, 42.f, 400.f, SandstoneDark);
		TierBase += 320.f;
	}
	const float Top = TierBase; // 1360
	// Courses on the tiers (no collision): a crown under the edge of the burial-chamber roof, then
	// a base course and a dark band under the edge of each tier.
	AddDetail(MythVisuals::Cube(), C + FVector(0.f, 0.f, Tier0 - 30.f), FVector(Half0 * 2.f + 20.f, Half0 * 2.f + 20.f, 30.f), FRotator::ZeroRotator, EMythSurface::Sandstone, Sandstone * 0.8f, true, 30000.f);
	for (int32 Tier = 0; Tier < 3; ++Tier)
	{
		const float H = TierHalves[Tier];
		const float TierFloor = Tier0 + Tier * 320.f;
		AddDetail(MythVisuals::Cube(), C + FVector(0.f, 0.f, TierFloor + 18.f), FVector(H * 2.f + 24.f, H * 2.f + 24.f, 36.f), FRotator::ZeroRotator, EMythSurface::Sandstone, SandstoneDark * 0.9f, true, 30000.f);
		AddDetail(MythVisuals::Cube(), C + FVector(0.f, 0.f, TierFloor + 290.f), FVector(H * 2.f + 16.f, H * 2.f + 16.f, 26.f), FRotator::ZeroRotator, EMythSurface::Stone, SandstoneDark * 0.7f, false, 30000.f);
	}
	// Shrine of the Tablet on the summit.
	for (const FVector2D Corner : { FVector2D(300.f, 300.f), FVector2D(300.f, -300.f), FVector2D(-300.f, 300.f), FVector2D(-300.f, -300.f) })
	{
		CurrentSurface = EMythSurface::Stone;
		AddShape(MythVisuals::Cylinder(), C + FVector(Corner.X, Corner.Y, Top + 180.f), FVector(70.f, 70.f, 360.f), Sandstone);
	}
	AddBlock(C + FVector(0.f, 0.f, Top + 380.f), FVector(800.f, 800.f, 40.f), SandstoneDark);
	AddBrazier(C + FVector(250.f, 250.f, Top), MythPalette::Ichor);
	AddBrazier(C + FVector(250.f, -250.f, Top), MythPalette::Ichor);

	SpawnLandmark(C + FVector(0.f, 0.f, Top), TEXT("Necropolis_Ziggurat"), LOCTEXT("ZigName", "Вершина зиккурата"),
		FMythCodexEntry(), NecroAccent, 420.f);
	SpawnLore(C + FVector(-120.f, 150.f, Top), 180.f, TEXT("Necropolis_Tablet_Destinies"), LOCTEXT("DestName", "Обломок Таблицы судеб"), LOCTEXT("DestAction", "Прочесть"),
		Entry(TEXT("Codex_Destinies"), LOCTEXT("DestTitle", "Таблица судеб"),
			LOCTEXT("DestBody", "Тот, кто держал Таблицу судеб, правил миром: так говорили писцы Дома праха. В день Сумерек таблица раскололась на столько частей, сколько было богов. Говорят, на каждом обломке выбито одно имя — и одно из них ещё не дописано.")));
	SpawnShard(C + FVector(150.f, -150.f, Top), TEXT("Necropolis_Shard_Summit"));

	// Burial chamber interior (x ±800, y ±800 around C).
	CurrentSurface = EMythSurface::Basalt;
	AddBlock(C + FVector(0.f, 0.f, 45.f), FVector(260.f, 120.f, 90.f), MythPalette::Basalt * 3.f);
	CurrentSurface = EMythSurface::Bronze;
	AddBlock(C + FVector(0.f, 0.f, 96.f), FVector(270.f, 130.f, 12.f), MythPalette::DivineGold * 0.8f);
	CurrentSurface = EMythSurface::Glow;
	AddShape(MythVisuals::Cube(), C + FVector(-350.f, 200.f, 2.f), FVector(500.f, 18.f, 6.f), MythPalette::Ichor * 3.f, FRotator(0.f, 30.f, 0.f), false);
	AddBrazier(C + FVector(-600.f, 600.f, 0.f), MythPalette::Ichor);
	AddBrazier(C + FVector(-600.f, -600.f, 0.f), MythPalette::Ichor);
	SpawnCache(C + FVector(-550.f, 0.f, 0.f), 0.f, TEXT("Necropolis_Cache_Chamber"), 180);
	SpawnShard(C + FVector(0.f, 0.f, 120.f), TEXT("Necropolis_Shard_Chamber"));
	SpawnLore(C + FVector(500.f, 550.f, 0.f), 180.f, TEXT("Necropolis_Tablet_Nennu"), LOCTEXT("NennuName", "Погребальный свиток"), LOCTEXT("NennuAction", "Развернуть"),
		Entry(TEXT("Codex_Nennu"), LOCTEXT("NennuTitle", "Писец Неннуи"),
			LOCTEXT("NennuBody", "«Я, Неннуи, писец двух загробий, положен здесь с обломком Таблицы на груди. Я не верну его ни Гильдии, ни богам: богов больше нет, а Гильдия не умеет читать. Пусть его возьмёт тот, кто разбудит трёх стражей одним дыханием.»")));

	AMythSecretDoor* ChamberDoor = SpawnSecretDoor(C + FVector(Half0 + 30.f, 0.f, 0.f), 0.f, TEXT("Necropolis_Door_Chamber"),
		FVector(60.f, 340.f, 320.f), EMythSurface::Stone, SandstoneDark, TEXT("Necropolis_ChamberOpened"));
	if (AMythRunePuzzle* Puzzle = Begin<AMythRunePuzzle>(GetWorld(), C, 0.f))
	{
		Puzzle->PersistentId = TEXT("Necropolis_Puzzle_Guardians");
		Puzzle->Runes = { RuneA, RuneB, RuneC };
		Puzzle->Door = ChamberDoor;
		Puzzle->Window = 15.f; // the three runes stand 3000 cm apart along the avenue
		Puzzle->SolvedMessage = LOCTEXT("GuardiansSolved", "Три стража пробудились разом. За зиккуратом сдвинулась погребальная плита");
		Finish(Puzzle);
		for (AMythRuneStone* Rune : Puzzle->Runes)
		{
			if (Rune)
			{
				Rune->Puzzle = Puzzle;
			}
		}
	}
	AddAmbush(TEXT("Necropolis_ChamberOpened"), {
		MakeSpawn(EMythEnemyRole::Chaser, C + FVector(2300.f, 600.f, 110.f), 180.f),
		MakeSpawn(EMythEnemyRole::Chaser, C + FVector(2300.f, -600.f, 110.f), 180.f),
		MakeSpawn(EMythEnemyRole::Tank, C + FVector(2500.f, 0.f, 140.f), 180.f) });

	// --- Tomb of the scribe (mastaba) with a niche behind cracked masonry ---
	CurrentSurface = EMythSurface::Stone;
	AddWallWithDoor(P(-2300.f, 2100.f), P(-700.f, 2100.f), 350.f, 100.f, 320.f, Sandstone);
	AddWallWithDoor(P(-2300.f, 2100.f), P(-2300.f, 3300.f), 350.f, 100.f, 0.f, Sandstone);
	AddWallWithDoor(P(-700.f, 2100.f), P(-700.f, 3300.f), 350.f, 100.f, 0.f, Sandstone);
	AddWallWithDoor(P(-2300.f, 3300.f), P(-700.f, 3300.f), 350.f, 100.f, 260.f, Sandstone);
	// Mastaba profile: base course, fillet, a course line and a stepped crown round the roof edge.
	AddWallCourses(P(-2300.f, 2100.f), P(-700.f, 2100.f), 350.f, 100.f, 320.f, Sandstone);
	AddWallCourses(P(-2300.f, 2100.f), P(-2300.f, 3300.f), 350.f, 100.f, 0.f, Sandstone);
	AddWallCourses(P(-700.f, 2100.f), P(-700.f, 3300.f), 350.f, 100.f, 0.f, Sandstone);
	AddWallCourses(P(-2300.f, 3300.f), P(-700.f, 3300.f), 350.f, 100.f, 260.f, Sandstone);
	// Half the roof has collapsed: light falls into the tomb.
	AddBlock(P(-2000.f, 2700.f, 370.f), FVector(700.f, 1300.f, 40.f), SandstoneDark);
	AddBlock(P(-1000.f, 2700.f, 370.f), FVector(700.f, 1300.f, 40.f), SandstoneDark);
	AddBlock(P(-1500.f, 2500.f, 30.f), FVector(380.f, 160.f, 60.f), SandstoneDark, FRotator(0.f, 12.f, 18.f));
	SpawnBreakable(static_cast<uint8>(EMythBreakableKind::Amphora), P(-2050.f, 2350.f), 0.f, 0.f, true);
	SpawnBreakable(static_cast<uint8>(EMythBreakableKind::Amphora), P(-2000.f, 2450.f), 30.f);
	SpawnBreakable(static_cast<uint8>(EMythBreakableKind::Amphora), P(-950.f, 3100.f), 60.f);
	SpawnLore(P(-1000.f, 2900.f), 180.f, TEXT("Necropolis_Tablet_Scribe"), LOCTEXT("ScribeName", "Восковая дощечка"), FText::GetEmpty(),
		Entry(TEXT("Codex_LastLetter"), LOCTEXT("LetterTitle", "Последнее письмо"),
			LOCTEXT("LetterBody", "«Учитель, мёртвые из Дома праха снова приходили к стене. Они не злые, они просто голодны и ничего не помнят. Я замуровал нишу за северной стеной и сложил туда всё, что успел. Если кладка выдержит, Гильдия ничего не найдёт. Если не выдержит — значит, мир снова грохочет.»")));
	SpawnLandmark(P(-1500.f, 2700.f), TEXT("Necropolis_Mastaba"), LOCTEXT("MastabaName", "Гробница писца"), FMythCodexEntry(), NecroAccent, 500.f);
	SpawnCrackedWall(P(-1500.f, 3300.f, 135.f), -90.f, TEXT("Necropolis_Wall_Niche"), FVector(100.f, 270.f, 270.f), Sandstone * 0.92f);
	AddRoom(P(-1800.f, 3300.f), P(-1200.f, 3800.f), 350.f, 100.f, 4, -1.f, Sandstone, true);
	AddWallCourses(P(-1200.f, 3300.f), P(-1200.f, 3800.f), 350.f, 100.f, 0.f, Sandstone);
	AddWallCourses(P(-1800.f, 3300.f), P(-1800.f, 3800.f), 350.f, 100.f, 0.f, Sandstone);
	AddWallCourses(P(-1800.f, 3800.f), P(-1200.f, 3800.f), 350.f, 100.f, 0.f, Sandstone);
	SpawnCache(P(-1500.f, 3620.f), -90.f, TEXT("Necropolis_Cache_Niche"), 120);
	SpawnShard(P(-1350.f, 3650.f), TEXT("Necropolis_Shard_Niche"));

	// --- Hall of Judges with a pressure plate under the scales ---
	const FVector J = P(-1500.f, -2300.f);
	CurrentSurface = EMythSurface::Paving;
	AddBlock(J + FVector(0.f, -300.f, 4.f), FVector(2600.f, 1800.f, 8.f), SandstoneDark);
	for (int32 Index = 0; Index < 7; ++Index)
	{
		const float Angle = FMath::DegreesToRadians(200.f + Index * (140.f / 6.f));
		const FVector Base = J + FVector(FMath::Cos(Angle) * 950.f, FMath::Sin(Angle) * 950.f, 0.f);
		const float Facing = FMath::RadiansToDegrees(Angle) + 180.f;
		CurrentSurface = EMythSurface::Stone;
		AddBlock(Base + FVector(0.f, 0.f, 50.f), FVector(220.f, 220.f, 100.f), SandstoneDark, FRotator(0.f, Facing, 0.f));
		CurrentSurface = EMythSurface::Basalt;
		AddBlock(Base + FVector(0.f, 0.f, 170.f), FVector(160.f, 150.f, 140.f), MythPalette::Basalt * 3.f, FRotator(0.f, Facing, 0.f));
		AddBlock(Base + FVector(0.f, 0.f, 320.f), FVector(110.f, 130.f, 160.f), MythPalette::Basalt * 3.f, FRotator(0.f, Facing, 0.f));
		AddShape(MythVisuals::Sphere(), Base + FVector(0.f, 0.f, 445.f), FVector(90.f, 90.f, 100.f), MythPalette::Basalt * 3.f);
		CurrentSurface = EMythSurface::Glow;
		const FVector Eyes = Base + FRotator(0.f, Facing, 0.f).RotateVector(FVector(44.f, 0.f, 455.f));
		AddShape(MythVisuals::Cube(), Eyes, FVector(6.f, 50.f, 8.f), NecroAccent * 4.f, FRotator(0.f, Facing, 0.f), false);
	}
	// The great scales: the heart pan rests low, right above a loose flagstone.
	CurrentSurface = EMythSurface::Bronze;
	AddShape(MythVisuals::Cylinder(), J + FVector(0.f, 0.f, 160.f), FVector(40.f, 40.f, 320.f), MythPalette::Bronze);
	AddBlock(J + FVector(0.f, 0.f, 330.f), FVector(20.f, 520.f, 18.f), MythPalette::Bronze, FRotator(0.f, 0.f, -9.f));
	AddShape(MythVisuals::Cylinder(), J + FVector(0.f, -250.f, 150.f), FVector(160.f, 160.f, 10.f), MythPalette::Bronze * 0.9f, FRotator::ZeroRotator, false);
	AddShape(MythVisuals::Cylinder(), J + FVector(0.f, 250.f, 230.f), FVector(160.f, 160.f, 10.f), MythPalette::Bronze * 0.9f, FRotator::ZeroRotator, false);
	CurrentSurface = EMythSurface::Glow;
	AddShape(MythVisuals::Sphere(), J + FVector(0.f, 250.f, 252.f), FVector(28.f, 28.f, 28.f), MythPalette::DivineGold * 3.f, FRotator::ZeroRotator, false);
	SpawnLandmark(J + FVector(0.f, -200.f, 0.f), TEXT("Necropolis_Judges"), LOCTEXT("JudgesName", "Зал судей"), FMythCodexEntry(), NecroAccent, 750.f);

	// Archive of Hearts behind the judges, sealed until the plate is pressed.
	CurrentSurface = EMythSurface::Stone;
	AddRoom(J + FVector(-500.f, -1800.f, 0.f), J + FVector(500.f, -1200.f, 0.f), 320.f, 100.f, 3, 280.f, Sandstone, true);
	AMythSecretDoor* ArchiveDoor = SpawnSecretDoor(J + FVector(0.f, -1200.f, 0.f), 90.f, TEXT("Necropolis_Door_Archive"),
		FVector(70.f, 300.f, 260.f), EMythSurface::Stone, Sandstone * 0.95f, NAME_None);
	SpawnPressurePlate(J + FVector(0.f, -250.f, 0.f), ArchiveDoor, FVector2D(170.f, 170.f),
		LOCTEXT("ScalesPlate", "Чаша весов опустилась до земли. Позади судей отворился архив"));
	SpawnCache(J + FVector(-250.f, -1550.f, 0.f), 90.f, TEXT("Necropolis_Cache_Archive"), 140);
	SpawnLore(J + FVector(250.f, -1600.f, 0.f), 90.f, TEXT("Necropolis_Tablet_Heart"), LOCTEXT("HeartName", "Папирус суда"), LOCTEXT("HeartAction", "Прочесть"),
		Entry(TEXT("Codex_Weighing"), LOCTEXT("WeighTitle", "Взвешивание сердца"),
			LOCTEXT("WeighBody", "Прежде сердце умершего клали на весы против пера истины. Теперь судьи окаменели, а весы застыли: одна чаша навсегда внизу. Писцы Дома праха говорят, что перо унесли Хтонийцы — и что без него мёртвые обоих народов больше не могут уйти дальше.")));

	// --- Oasis of dead reeds, a fallen colossus ---
	SpawnIchorPool(P(-3500.f, -1500.f, 2.f), 220.f);
	SpawnIchorPool(P(1300.f, 2300.f, 2.f), 160.f);
	SpawnGrass(P(-3400.f, -2700.f), FVector2D(700.f, 550.f));
	SpawnGrass(P(1300.f, 3000.f), FVector2D(600.f, 650.f));
	CurrentSurface = EMythSurface::Stone;
	AddShape(MythVisuals::Sphere(), P(900.f, -2700.f, 120.f), FVector(700.f, 640.f, 640.f), Sandstone * 0.9f, FRotator(15.f, 30.f, 0.f));
	AddShape(MythVisuals::Cylinder(), P(1700.f, -3300.f, 120.f), FVector(420.f, 420.f, 1400.f), Sandstone * 0.85f, FRotator(88.f, -35.f, 0.f));
	SpawnBreakable(static_cast<uint8>(EMythBreakableKind::Crate), P(500.f, -2100.f), 15.f);
	SpawnBreakable(static_cast<uint8>(EMythBreakableKind::Crate), P(620.f, -2000.f), 40.f);
	SpawnBreakable(static_cast<uint8>(EMythBreakableKind::Amphora), P(-3300.f, -1250.f), 0.f, 0.f, true);

	EndRegion(40000.f);
	DressNecropolis();
	SurfaceTheme = 0;
	// Living world (World/Ambient): standards along the avenue, torches in the tombs, vultures, dust from the ledges, a black pool.
	{
		UWorld* World = GetWorld();
		MythLife::SpawnBannerStandard(World, P(-5000.f, 520.f), 0.f, 4);
		MythLife::SpawnBannerStandard(World, P(-5000.f, -520.f), 0.f, 1);
		for (const float X : { -3500.f, -1500.f })
		{
			MythLife::SpawnBannerStandard(World, P(X, 480.f), -90.f, X < -2000.f ? 4 : 1);
			MythLife::SpawnBannerStandard(World, P(X, -480.f), 90.f, X < -2000.f ? 1 : 4);
		}
		for (const float Side : { 1.f, -1.f })
		{
			MythLife::SpawnWallTorch(World, C + FVector(-790.f, 400.f * Side, 220.f), FRotator(0.f, 0.f, 0.f));
			MythLife::SpawnWallTorch(World, C + FVector(0.f, 790.f * Side, 220.f), FRotator(0.f, -90.f * Side, 0.f));
			MythLife::SpawnWallTorch(World, P(-1500.f + 260.f * Side, 2050.f, 220.f), FRotator(0.f, -90.f, 0.f));
			MythLife::SpawnWallTorch(World, P(-1500.f + 260.f * Side, 2150.f, 220.f), FRotator(0.f, 90.f, 0.f));
			MythLife::SpawnRockTrickle(World, C + FVector(0.f, 1210.f * Side, 720.f), FVector(0.f, Side, -0.3f));
		}
		MythLife::SpawnHangingLantern(World, C + FVector(-300.f, 0.f, 360.f));
		MythLife::SpawnBirdFlock(World, P(-1150.f, -900.f, 120.f), 14);
		MythLife::SpawnRockTrickle(World, P(1500.f, -4490.f, 800.f), FVector(0.f, 1.f, -0.4f));
		MythWeatherWorld::SpawnWater(World, P(-3600.f, 1500.f), FVector2D(500.f, 260.f), 0.f, EMythWaterStyle::Black);
	}

	// --- Horizon: step pyramids and a dead sun-disc in the haze ---
	AddStepPyramid(P(16000.f, -9000.f, -2000.f), 4500.f, 1400.f, 6, Sandstone * 0.7f, false);
	AddStepPyramid(P(-14000.f, -12000.f, -2500.f), 3500.f, 1200.f, 5, Sandstone * 0.65f, false);
	AddStepPyramid(P(9000.f, 15000.f, -3000.f), 3000.f, 1300.f, 5, Sandstone * 0.6f, false);
	CurrentSurface = EMythSurface::Glow;
	AddShape(MythVisuals::Cylinder(), P(26000.f, 4000.f, 9000.f), FVector(9000.f, 9000.f, 200.f), NecroAccent * 1.6f, FRotator(90.f, 0.f, 0.f), false);
	CurrentSurface = EMythSurface::Stone;

	// --- Patrols on first visit ---
	AddPatrol(Region, EMythEnemyRole::Chaser, P(-2500.f, 300.f, 110.f), 180.f);
	AddPatrol(Region, EMythEnemyRole::Chaser, P(-1800.f, -500.f, 110.f), 160.f);
	AddPatrol(Region, EMythEnemyRole::Chaser, P(-1500.f, 2400.f, 110.f), 200.f);
	AddPatrol(Region, EMythEnemyRole::Chaser, P(-3200.f, -1900.f, 110.f), 90.f);
	AddPatrol(Region, EMythEnemyRole::Shooter, C + FVector(-1000.f, 700.f, Tier0 + 320.f + 120.f), 180.f);
	AddPatrol(Region, EMythEnemyRole::Shooter, C + FVector(-1000.f, -700.f, Tier0 + 320.f + 120.f), 180.f);
	AddPatrol(Region, EMythEnemyRole::Tank, J + FVector(0.f, 700.f, 140.f), 90.f);
}

// ---------------------------------------------------------------------------
// Veles' Grove (Slavic + Norse)
// ---------------------------------------------------------------------------

void AMythRegionBuilder::BuildGrove()
{
	using namespace MythRegionBuild;
	const FVector O = GroveOrigin();
	auto P = [&O](float X, float Y, float Z = 0.f) { return O + FVector(X, Y, Z); };
	const FName Region = GroveId;

	BeginRegion();
	SurfaceTheme = 2; // damp: moss on old stones, mud patches
	BuildPlateau(O, FVector2D(6000.f, 4500.f), Loam, MossStone, 2718);

	// --- Gates ---
	SpawnGate(P(-5300.f, 0.f), 0.f, TEXT("Gate_Grove_Sanctuary"),
		LOCTEXT("ToSanctuary2", "Святилище на скале"), At(FVector(-3700.f, -1450.f, 120.f), 90.f), NAME_None, NAME_None, FText::GetEmpty(), MythPalette::DivineGold);
	SpawnGate(P(-5300.f, 1600.f), 0.f, TEXT("Gate_Grove_Necropolis"),
		LOCTEXT("ToNecro2", "Некрополь Ирсу"), At(NecropolisOrigin() + FVector(-4800.f, -1600.f, 120.f), 0.f), NAME_None, NAME_None, FText::GetEmpty(), NecroAccent);

	// Landmark anchors (relative), used to keep the forest out of clearings.
	const FVector2D Idol(-2600.f, -2300.f), Tree(-600.f, 2400.f), Lake(1700.f, -2000.f), Barrow(3000.f, 2400.f), Circle(1500.f, 700.f);

	// --- Path of packed earth ---
	CurrentSurface = EMythSurface::Paving;
	// Passes beside the stone circle, never through it: the plate in its centre is a secret.
	const FVector2D PathPoints[] = { FVector2D(-5000.f, 0.f), FVector2D(-2600.f, 0.f), FVector2D(-600.f, 1000.f), FVector2D(1100.f, 1500.f), FVector2D(1800.f, 2050.f) };
	constexpr int32 PathCount = UE_ARRAY_COUNT(PathPoints);
	for (int32 Index = 0; Index + 1 < PathCount; ++Index)
	{
		const FVector2D A = PathPoints[Index], B = PathPoints[Index + 1];
		const FVector2D Mid = (A + B) * 0.5f;
		const FVector2D Delta = B - A;
		AddBlock(P(Mid.X, Mid.Y, 1.f), FVector(Delta.Size() + 300.f, 380.f, 4.f), Loam * 1.5f, FRotator(0.f, FMath::RadiansToDegrees(FMath::Atan2(Delta.Y, Delta.X)), 0.f));
	}

	// --- Forest ---
	{
		FRandomStream Random(4242);
		struct FClearing { FVector2D Center; float Radius; };
		const FClearing Clearings[] = {
			{ FVector2D(-4700.f, 800.f), 1700.f }, { Idol, 1100.f }, { Tree, 1400.f }, { Lake, 1950.f }, { Barrow, 1800.f }, { Circle, 900.f },
			// breakables and ruins placed by DressGrove
			{ FVector2D(-1500.f, -800.f), 500.f }, { FVector2D(3500.f, -300.f), 500.f }, { FVector2D(700.f, 400.f), 350.f },
			{ FVector2D(2400.f, 1000.f), 350.f }, { FVector2D(-1450.f, -2100.f), 300.f } };
		auto DistToPath = [&PathPoints, PathCount](const FVector2D& Point)
		{
			float Best = TNumericLimits<float>::Max();
			for (int32 Index = 0; Index + 1 < PathCount; ++Index)
			{
				const FVector2D A = PathPoints[Index], B = PathPoints[Index + 1];
				const FVector2D AB = B - A;
				const float T = FMath::Clamp(FVector2D::DotProduct(Point - A, AB) / FMath::Max(AB.SizeSquared(), 1.f), 0.f, 1.f);
				Best = FMath::Min(Best, FVector2D::Distance(Point, A + AB * T));
			}
			return Best;
		};
		int32 Placed = 0;
		for (int32 Attempt = 0; Attempt < 600 && Placed < 150; ++Attempt)
		{
			const FVector2D Point(Random.FRandRange(-5600.f, 5600.f), Random.FRandRange(-4100.f, 4100.f));
			bool bBlocked = DistToPath(Point) < 320.f;
			for (const FClearing& Clearing : Clearings)
			{
				bBlocked |= FVector2D::Distance(Point, Clearing.Center) < Clearing.Radius;
			}
			if (bBlocked)
			{
				continue;
			}
			AddTree(P(Point.X, Point.Y), Random, Random.FRand() < 0.45f);
			++Placed;
		}
	}

	// --- Four-faced idol on a hill (Slavic) ---
	const FVector I = P(Idol.X, Idol.Y);
	CurrentSurface = EMythSurface::Ground;
	AddShape(MythVisuals::Sphere(), I + FVector(0.f, 0.f, -250.f), FVector(1800.f, 1800.f, 700.f), Loam * 1.1f);
	const FVector Hilltop = I + FVector(0.f, 0.f, 100.f);
	CurrentSurface = EMythSurface::Wood;
	AddBlock(Hilltop + FVector(0.f, 0.f, 260.f), FVector(130.f, 130.f, 520.f), MythPalette::Wood * 1.3f);
	AddShape(MythVisuals::Cylinder(), Hilltop + FVector(0.f, 0.f, 560.f), FVector(170.f, 170.f, 70.f), MythPalette::Wood * 1.1f);
	AddShape(MythVisuals::Sphere(), Hilltop + FVector(0.f, 0.f, 610.f), FVector(150.f, 150.f, 90.f), MythPalette::Wood * 1.1f);
	for (int32 Face = 0; Face < 4; ++Face)
	{
		const FRotator Facing(0.f, Face * 90.f, 0.f);
		CurrentSurface = EMythSurface::Wood;
		AddShape(MythVisuals::Sphere(), Hilltop + Facing.RotateVector(FVector(62.f, 0.f, 450.f)), FVector(60.f, 90.f, 110.f), MythPalette::Wood * 1.4f, Facing);
		CurrentSurface = EMythSurface::Glow;
		AddShape(MythVisuals::Cube(), Hilltop + Facing.RotateVector(FVector(92.f, 0.f, 470.f)), FVector(4.f, 60.f, 7.f), MythPalette::Ember * 3.f, Facing, false);
	}
	for (int32 Post = 0; Post < 8; ++Post)
	{
		const float Angle = Post * (2.f * PI / 8.f);
		const FVector Base = Hilltop + FVector(FMath::Cos(Angle) * 520.f, FMath::Sin(Angle) * 520.f, -70.f);
		CurrentSurface = EMythSurface::Wood;
		AddShape(MythVisuals::Cylinder(), Base + FVector(0.f, 0.f, 100.f), FVector(32.f, 32.f, 200.f), MythPalette::Wood);
		CurrentSurface = EMythSurface::Plain;
		AddShape(MythVisuals::Sphere(), Base + FVector(0.f, 0.f, 220.f), FVector(48.f, 48.f, 44.f), Bone);
	}
	AddBrazier(Hilltop + FVector(260.f, 0.f, -20.f), MythPalette::Ember);
	AddBrazier(Hilltop + FVector(-260.f, 0.f, -20.f), MythPalette::Ember);
	SpawnLandmark(Hilltop, TEXT("Grove_Idol"), LOCTEXT("IdolName", "Четырёхликий идол"), FMythCodexEntry(), GroveAccent, 700.f);
	SpawnLore(Hilltop + FVector(320.f, 260.f, -25.f), -135.f, TEXT("Grove_Tablet_Idol"), LOCTEXT("BirchName", "Берестяная грамота"), LOCTEXT("BirchAction", "Прочесть"),
		Entry(TEXT("Codex_FourFaced"), LOCTEXT("FourTitle", "Четырёхликий"),
			LOCTEXT("FourBody", "Идолу режут четыре лица, потому что смотреть надо во все стороны: на небо, на землю, на живых и на навий. Когда пришли Сумерки, все четыре лица одновременно закрыли глаза. Волхвы говорят — не от страха. Идол просто не захотел видеть, что будет дальше.")));

	// --- Petrified world tree with a spiral of shelf fungus ---
	const FVector T = P(Tree.X, Tree.Y);
	const FLinearColor Petrified(0.32f, 0.31f, 0.30f);
	CurrentSurface = EMythSurface::Rock;
	AddShape(MythVisuals::Cylinder(), T + FVector(0.f, 0.f, 1600.f), FVector(900.f, 900.f, 3200.f), Petrified);
	for (int32 RootIndex = 0; RootIndex < 6; ++RootIndex)
	{
		const float Yaw = RootIndex * 60.f;
		if (FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, 90.f)) < 35.f)
		{
			continue; // leave the north side free for the root cave
		}
		const FRotator Dir(0.f, Yaw, 0.f);
		AddShape(MythVisuals::Cylinder(), T + Dir.RotateVector(FVector(800.f, 0.f, 120.f)), FVector(240.f, 240.f, 1300.f), Petrified * 0.9f, FRotator(-72.f, Yaw, 0.f));
	}
	for (int32 Branch = 0; Branch < 3; ++Branch)
	{
		const float Yaw = Branch * 120.f + 40.f;
		const FRotator Dir(0.f, Yaw, 0.f);
		AddShape(MythVisuals::Cylinder(), T + Dir.RotateVector(FVector(900.f, 0.f, 3000.f)), FVector(300.f, 300.f, 1800.f), Petrified, FRotator(-55.f, Yaw, 0.f), false);
	}
	const int32 Steps = 15;
	float Angle = 210.f; // between the roots at 180 and 240 degrees
	float StepZ = 110.f;
	CurrentSurface = EMythSurface::Wood;
	for (int32 Step = 0; Step < Steps; ++Step)
	{
		const FRotator Dir(0.f, Angle, 0.f);
		AddBlock(T + Dir.RotateVector(FVector(560.f, 0.f, StepZ - 20.f)), FVector(280.f, 310.f, 40.f), FLinearColor(0.5f, 0.34f, 0.18f), Dir);
		Angle += 28.f;
		StepZ += 110.f;
	}
	const FRotator TopDir(0.f, Angle, 0.f);
	const FVector Ledge = T + TopDir.RotateVector(FVector(700.f, 0.f, StepZ - 20.f));
	AddBlock(Ledge, FVector(560.f, 460.f, 40.f), FLinearColor(0.5f, 0.34f, 0.18f), TopDir);
	SpawnShard(Ledge + TopDir.RotateVector(FVector(120.f, 0.f, 20.f)), TEXT("Grove_Shard_Tree"));
	SpawnLore(Ledge + TopDir.RotateVector(FVector(-60.f, 140.f, 20.f)), TopDir.Yaw + 180.f, TEXT("Grove_Tablet_Tree"), LOCTEXT("RuneTwigName", "Рунная палочка"), LOCTEXT("RuneTwigAction", "Прочесть"),
		Entry(TEXT("Codex_WorldTree"), LOCTEXT("TreeTitle", "Древо-столп"),
			LOCTEXT("TreeBody", "Северяне звали его ясенем, что держит девять миров; славяне — дубом, в корнях которого спит змей, а на вершине сидит птица. Оба народа были правы. В день Сумерек дерево окаменело за один вдох. Корни ещё пьют ихор из-под земли — значит, оно не мертво, а только ждёт.")));
	SpawnLandmark(T + FVector(-1000.f, 0.f, 0.f), TEXT("Grove_WorldTree"), LOCTEXT("TreeName", "Окаменевшее древо"), FMythCodexEntry(), GroveAccent, 800.f);
	SpawnIchorPool(T + FVector(-1150.f, -500.f, 2.f), 160.f);

	// Root cave on the north side, walled up with cracked masonry.
	CurrentSurface = EMythSurface::Stone;
	AddWallWithDoor(T + FVector(-350.f, 200.f, 0.f), T + FVector(-350.f, 1030.f, 0.f), 330.f, 100.f, 0.f, MossStone);
	AddWallWithDoor(T + FVector(350.f, 200.f, 0.f), T + FVector(350.f, 1030.f, 0.f), 330.f, 100.f, 0.f, MossStone);
	AddWallWithDoor(T + FVector(-350.f, 1030.f, 0.f), T + FVector(350.f, 1030.f, 0.f), 330.f, 100.f, 260.f, MossStone);
	AddBlock(T + FVector(0.f, 615.f, 350.f), FVector(800.f, 930.f, 40.f), MossStone * 0.9f);
	SpawnCrackedWall(T + FVector(0.f, 1030.f, 125.f), 90.f, TEXT("Grove_Wall_Roots"), FVector(100.f, 270.f, 250.f), MossStone * 0.92f);
	SpawnCache(T + FVector(-150.f, 720.f, 0.f), 90.f, TEXT("Grove_Cache_Roots"), 130);
	SpawnShard(T + FVector(170.f, 760.f, 0.f), TEXT("Grove_Shard_Roots"));

	// --- Frozen lake with a ship burial (Norse) ---
	const FVector L = P(Lake.X, Lake.Y);
	CurrentSurface = EMythSurface::Plain;
	AddShape(MythVisuals::Cylinder(), L + FVector(0.f, 0.f, 3.f), FVector(3400.f, 3200.f, 10.f), Ice);
	{
		FRandomStream Random(77);
		for (int32 Index = 0; Index < 16; ++Index)
		{
			const float A = Index * (2.f * PI / 16.f) + Random.FRandRange(-0.1f, 0.1f);
			const FVector Shore = L + FVector(FMath::Cos(A) * 1750.f, FMath::Sin(A) * 1650.f, 20.f);
			if (UStaticMesh* Rock = MythVisuals::ArtMesh(Index % 2 ? TEXT("SM_Rock2") : TEXT("SM_Rock3")))
			{
				const float S = Random.FRandRange(0.8f, 1.6f);
				AddArt(Rock, Shore, FVector(S, S, S * 0.7f), FRotator(0.f, Random.FRandRange(0.f, 360.f), 0.f), EMythSurface::Rock, MossStone);
			}
		}
	}
	const FVector Ship = L + FVector(0.f, 0.f, 8.f);
	const float ShipYaw = 25.f;
	const FRotator ShipRot(0.f, ShipYaw, 0.f);
	CurrentSurface = EMythSurface::Wood;
	AddBlock(Ship + FVector(0.f, 0.f, 30.f), FVector(1400.f, 280.f, 60.f), MythPalette::Wood, ShipRot);
	for (const float Side : { 1.f, -1.f })
	{
		AddBlock(Ship + ShipRot.RotateVector(FVector(0.f, 150.f * Side, 95.f)), FVector(1300.f, 30.f, 120.f), MythPalette::Wood * 1.1f, FRotator(0.f, ShipYaw, 12.f * Side));
		for (int32 Shield = 0; Shield < 5; ++Shield)
		{
			const FVector ShieldAt = Ship + ShipRot.RotateVector(FVector(-480.f + Shield * 240.f, 172.f * Side, 110.f));
			CurrentSurface = EMythSurface::Bronze;
			AddShape(MythVisuals::Cylinder(), ShieldAt, FVector(110.f, 110.f, 10.f), Shield % 2 ? MythPalette::Bronze : MythPalette::Rust * 1.4f, FRotator(0.f, ShipYaw, 90.f * Side), false);
			CurrentSurface = EMythSurface::Wood;
		}
	}
	for (const float End : { 1.f, -1.f })
	{
		AddShape(MythVisuals::Cylinder(), Ship + ShipRot.RotateVector(FVector(720.f * End, 0.f, 230.f)), FVector(50.f, 50.f, 420.f), MythPalette::Wood * 1.2f, FRotator(-35.f * End, ShipYaw, 0.f));
	}
	AddShape(MythVisuals::Cylinder(), Ship + FVector(0.f, 0.f, 400.f), FVector(40.f, 40.f, 760.f), MythPalette::Wood);
	// Boarding plank from the ice.
	AddBlock(Ship + ShipRot.RotateVector(FVector(-200.f, -360.f, 40.f)), FVector(140.f, 380.f, 12.f), MythPalette::Wood * 1.2f, FRotator(0.f, ShipYaw, -14.f));
	SpawnLandmark(Ship, TEXT("Grove_Ship"), LOCTEXT("ShipName", "Погребальная ладья"), FMythCodexEntry(), GroveAccent, 950.f);
	SpawnLore(Ship + ShipRot.RotateVector(FVector(300.f, 0.f, 60.f)), ShipYaw + 180.f, TEXT("Grove_Tablet_Ship"), LOCTEXT("ShipStoneName", "Рунный камень ярла"), LOCTEXT("ShipStoneAction", "Прочесть"),
		Entry(TEXT("Codex_Ship"), LOCTEXT("ShipTitle", "Ладья, что не уплыла"),
			LOCTEXT("ShipBody", "Ярла положили в ладью и подожгли, чтобы дым донёс его до чертогов павших. Ладья не успела сгореть: в ту же ночь озеро замёрзло до дна, а чертоги рухнули. Ярл так и лежит здесь, на полпути. Под льдом что-то шевелится — может быть, дружина ещё ждёт приказа.")));
	SpawnCache(Ship + ShipRot.RotateVector(FVector(-350.f, 0.f, 60.f)), ShipYaw, TEXT("Grove_Cache_Ship"), 110);
	AddAmbush(TEXT("Grove_Ship"), {
		MakeSpawn(EMythEnemyRole::Chaser, L + FVector(900.f, 700.f, 120.f), 200.f),
		MakeSpawn(EMythEnemyRole::Chaser, L + FVector(-900.f, -600.f, 120.f), 20.f),
		MakeSpawn(EMythEnemyRole::Chaser, L + FVector(700.f, -900.f, 120.f), 120.f),
		MakeSpawn(EMythEnemyRole::Shooter, L + FVector(-1100.f, 800.f, 120.f), -40.f) });

	// --- Stone circle and the barrow it guards ---
	const FVector S = P(Circle.X, Circle.Y);
	{
		FRandomStream Random(99);
		for (int32 Stone = 0; Stone < 9; ++Stone)
		{
			const float A = Stone * (2.f * PI / 9.f);
			const float Height = Random.FRandRange(220.f, 330.f);
			CurrentSurface = EMythSurface::Rock;
			AddBlock(S + FVector(FMath::Cos(A) * 560.f, FMath::Sin(A) * 560.f, Height * 0.5f), FVector(70.f, 120.f, Height), MossStone * Random.FRandRange(0.85f, 1.1f), FRotator(Random.FRandRange(-4.f, 4.f), FMath::RadiansToDegrees(A), 0.f));
		}
	}
	SpawnLore(S + FVector(-430.f, 200.f, 0.f), -20.f, TEXT("Grove_Tablet_Circle"), LOCTEXT("CircleName", "Резной столбик"), LOCTEXT("CircleAction", "Рассмотреть"),
		Entry(TEXT("Codex_Circle"), LOCTEXT("CircleTitle", "Камни-сторожа"),
			LOCTEXT("CircleBody", "Девять камней стоят вокруг пустого места, и трава в середине не растёт. Здесь стоял тот, кто провожал князя в курган. Сказано: «Встань на его место — и князь откроет дверь, думая, что пришёл свой».")));

	const FVector K = P(Barrow.X, Barrow.Y);
	CurrentSurface = EMythSurface::Ground;
	AddShape(MythVisuals::Sphere(), K + FVector(900.f, 0.f, -300.f), FVector(2600.f, 2600.f, 1300.f), Loam * 1.15f);
	CurrentSurface = EMythSurface::Rock;
	AddRoom(K + FVector(-1000.f, -300.f, 0.f), K + FVector(-450.f, 300.f, 0.f), 300.f, 120.f, 2, 260.f, MossStone, false);
	AddBlock(K + FVector(-720.f, 0.f, 340.f), FVector(800.f, 820.f, 80.f), MossStone * 0.85f, FRotator(0.f, 4.f, 2.f));
	AMythSecretDoor* BarrowDoor = SpawnSecretDoor(K + FVector(-1000.f, 0.f, 0.f), 0.f, TEXT("Grove_Door_Barrow"),
		FVector(90.f, 300.f, 260.f), EMythSurface::Rock, MossStone * 0.9f, TEXT("Grove_BarrowOpened"));
	SpawnPressurePlate(S, BarrowDoor, FVector2D(180.f, 180.f), LOCTEXT("CirclePlate", "Камни-сторожа признали своего. За холмом застонала плита кургана"));
	SpawnLandmark(K + FVector(-1500.f, 0.f, 0.f), TEXT("Grove_Barrow"), LOCTEXT("BarrowName", "Курган безымянного князя"), FMythCodexEntry(), GroveAccent, 700.f);
	SpawnCache(K + FVector(-620.f, -120.f, 0.f), 180.f, TEXT("Grove_Cache_Barrow"), 160);
	SpawnShard(K + FVector(-620.f, 150.f, 0.f), TEXT("Grove_Shard_Barrow"));
	SpawnLore(K + FVector(-900.f, 220.f, 0.f), 0.f, TEXT("Grove_Tablet_Barrow"), LOCTEXT("BarrowStoneName", "Надгробный камень"), LOCTEXT("BarrowStoneAction", "Прочесть"),
		Entry(TEXT("Codex_Barrow"), LOCTEXT("BarrowTitle", "Безымянный князь"),
			LOCTEXT("BarrowBody", "Имя князя выскоблили с камня, чтобы навьи не позвали его назад. Помогло: никто не позвал. Но и сам князь забыл, кем был, и теперь стережёт курган от всех, даже от тех, кто пришёл с дарами. Только Искра в груди заставляет его тень отступить.")));
	AddAmbush(TEXT("Grove_BarrowOpened"), {
		MakeSpawn(EMythEnemyRole::Tank, K + FVector(-1700.f, 600.f, 140.f), 0.f),
		MakeSpawn(EMythEnemyRole::Chaser, K + FVector(-1700.f, -600.f, 110.f), 0.f) });

	SpawnGrass(P(-4000.f, -1300.f), FVector2D(700.f, 600.f));
	SpawnGrass(P(-500.f, -2700.f), FVector2D(500.f, 600.f));
	SpawnGrass(P(-4300.f, 2600.f), FVector2D(600.f, 700.f));
	SpawnBreakable(static_cast<uint8>(EMythBreakableKind::Crate), P(-4300.f, -700.f), 20.f);
	SpawnBreakable(static_cast<uint8>(EMythBreakableKind::Amphora), P(-4200.f, -820.f), 0.f, 0.f, true);

	EndRegion(40000.f);
	DressGrove();
	SurfaceTheme = 0;
	// Living world (World/Ambient): gate standards, torches in the root room, birds at the stone circle, a stream.
	{
		UWorld* World = GetWorld();
		const FVector RootRoom = P(-600.f, 2400.f);
		MythLife::SpawnBannerStandard(World, P(-5000.f, 520.f), 0.f, 3);
		MythLife::SpawnBannerStandard(World, P(-5000.f, -520.f), 0.f, 2);
		for (const float Side : { 1.f, -1.f })
		{
			MythLife::SpawnWallTorch(World, RootRoom + FVector(230.f * Side, 980.f, 200.f), FRotator(0.f, -90.f, 0.f));
		}
		MythLife::SpawnBirdFlock(World, P(1500.f, 700.f), 16);
		MythLife::SpawnRockTrickle(World, P(2500.f, 4490.f, 800.f), FVector(0.f, -1.f, -0.4f));
		MythLife::SpawnRockTrickle(World, P(-3000.f, -4490.f, 800.f), FVector(0.f, 1.f, -0.4f));
		MythWeatherWorld::SpawnWater(World, P(-3900.f, 1000.f), FVector2D(650.f, 90.f), 15.f, EMythWaterStyle::Stream);
	}

	// --- Horizon: colossal dead branches and a frozen giant's hand ---
	const FLinearColor Distant = Petrified * 0.6f;
	CurrentSurface = EMythSurface::Rock;
	AddShape(MythVisuals::Cylinder(), P(18000.f, 9000.f, 6000.f), FVector(3000.f, 3000.f, 20000.f), Distant, FRotator(-20.f, 30.f, 0.f), false);
	AddShape(MythVisuals::Cylinder(), P(-16000.f, 14000.f, 4000.f), FVector(2200.f, 2200.f, 16000.f), Distant, FRotator(30.f, -60.f, 0.f), false);
	for (int32 Finger = 0; Finger < 4; ++Finger)
	{
		AddShape(MythVisuals::Cylinder(), P(14000.f + Finger * 1400.f, -15000.f, 1500.f), FVector(900.f, 900.f, 6000.f - Finger * 600.f), Ice * 0.7f, FRotator(8.f - Finger * 5.f, 0.f, 10.f), false);
	}

	// --- Patrols on first visit ---
	AddPatrol(Region, EMythEnemyRole::Chaser, P(-2000.f, 600.f, 110.f), 0.f);
	AddPatrol(Region, EMythEnemyRole::Chaser, P(0.f, -500.f, 110.f), 90.f);
	AddPatrol(Region, EMythEnemyRole::Chaser, P(600.f, 1300.f, 110.f), 200.f);
	AddPatrol(Region, EMythEnemyRole::Tank, P(-2000.f, -1500.f, 140.f), 200.f);
	AddPatrol(Region, EMythEnemyRole::Shooter, K + FVector(900.f, 0.f, 350.f + 120.f), 180.f);
	AddPatrol(Region, EMythEnemyRole::Shooter, K + FVector(700.f, 500.f, 300.f + 120.f), 200.f);
}

// ---------------------------------------------------------------------------
// Set dressing of the regions
// ---------------------------------------------------------------------------

void AMythRegionBuilder::DressNecropolis()
{
	using namespace MythRegionBuild;
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const FVector O = NecropolisOrigin();
	auto P = [&O](float X, float Y, float Z = 0.f) { return O + FVector(X, Y, Z); };
	auto Q = [&O](float X, float Y) { return FVector2D(O.X + X, O.Y + Y); };
	const FVector C = P(3200.f, 0.f);
	FRandomStream Random(31415);
	const uint8 SandstoneSurface = static_cast<uint8>(EMythSurface::Sandstone);

	// --- Breakables: ruined sandstone walls, a Guild barricade, statues in the burial chamber, urns ---
	SpawnBreakableEx(static_cast<uint8>(EMythBreakableKind::WallSection), P(-3500.f, 1500.f), 0.f, 220.f, 500.f, 51, Sandstone * 0.9f, SandstoneSurface);
	SpawnBreakableEx(static_cast<uint8>(EMythBreakableKind::WallSection), P(-200.f, 1500.f), 20.f, 180.f, 420.f, 52, Sandstone * 0.85f, SandstoneSurface);
	SpawnBreakableEx(static_cast<uint8>(EMythBreakableKind::WallSection), P(400.f, -1300.f), -30.f, 200.f, 380.f, 53, SandstoneDark * 1.2f, SandstoneSurface);
	SpawnBreakableEx(static_cast<uint8>(EMythBreakableKind::Barricade), P(250.f, -1750.f), 60.f, 0.f, 300.f, 54, FLinearColor::Black);
	SpawnBreakableEx(static_cast<uint8>(EMythBreakableKind::Statue), C + FVector(620.f, -620.f, 0.f), 135.f, 280.f, 0.f, 55, Sandstone * 1.15f);
	SpawnBreakableEx(static_cast<uint8>(EMythBreakableKind::Statue), C + FVector(0.f, 650.f, 0.f), -90.f, 280.f, 0.f, 56, Sandstone * 1.1f);
	SpawnBreakableEx(static_cast<uint8>(EMythBreakableKind::UrnCluster), P(-2150.f, 3150.f), 0.f, 0.f, 0.f, 57, FLinearColor::Black, 255, 5);
	SpawnBreakableEx(static_cast<uint8>(EMythBreakableKind::UrnCluster), P(-4300.f, -380.f), 0.f, 0.f, 0.f, 58, FLinearColor::Black, 255, 3);

	// --- Exclusions ---
	FMythScatterSet Set = MythDressing::NecropolisSand();
	Set.ExcludeCircle(Q(-5300.f, 0.f), 700.f).ExcludeCircle(Q(-5300.f, -1600.f), 700.f).ExcludeCircle(Q(-4800.f, 0.f), 500.f) // gates, entry
		.ExcludeBox(Q(-1950.f, 0.f), FVector2D(3150.f, 800.f))                    // avenue of obelisks
		.ExcludeCircle(Q(-1150.f, -900.f), 550.f).ExcludeCircle(Q(-500.f, -1150.f), 300.f) // fallen obelisk
		.ExcludeBox(Q(3050.f, 0.f), FVector2D(1950.f, 1750.f))                    // ziggurat and its stairs
		.ExcludeBox(Q(5400.f, 0.f), FVector2D(600.f, 900.f))                      // chamber door, ambush
		.ExcludeBox(Q(-1500.f, 3000.f), FVector2D(900.f, 900.f))                  // scribe's tomb and niche
		.ExcludeBox(Q(-1500.f, -2750.f), FVector2D(1400.f, 1450.f))               // hall of judges, archive, plate
		.ExcludeCircle(Q(-3500.f, -1500.f), 400.f).ExcludeCircle(Q(1300.f, 2300.f), 350.f) // ichor pools
		.ExcludeCircle(Q(900.f, -2700.f), 450.f).ExcludeSegment(Q(1127.f, -2899.f), Q(2273.f, -3701.f), 300.f); // colossus
	const FVector2D Points[] = {
		{ 500.f, -2100.f }, { 620.f, -2000.f }, { -3300.f, -1250.f }, { -3200.f, -1900.f },   // props, patrol
		{ -3500.f, 1500.f }, { -200.f, 1500.f }, { 400.f, -1300.f }, { 250.f, -1750.f } };    // new breakables
	for (const FVector2D& Point : Points)
	{
		Set.ExcludeCircle(Q(Point.X, Point.Y), 380.f);
	}

	const FBox2D Area(Q(-5800.f, -4300.f), Q(5800.f, 4300.f));
	AMythDressingActor* Dressing = MythDressing::ScatterInto(RegionDressing.Get(), World, Area, O.Z, Random, Set);
	if (!Dressing)
	{
		return;
	}

	// --- Ruins ---
	MythDressing::AddRubblePile(Dressing, P(-1000.f, -640.f), 220.f, 12, Random, EMythSurface::Sandstone, SandstoneDark, false); // the missing obelisk
	MythDressing::AddRubblePile(Dressing, P(-3200.f, 1380.f), 200.f, 9, Random, EMythSurface::Sandstone, Sandstone * 0.9f);
	MythDressing::AddRubblePile(Dressing, P(2700.f, -2600.f), 260.f, 12, Random, EMythSurface::Sandstone, Sandstone * 0.85f);
	MythDressing::AddRubblePile(Dressing, P(-200.f, 3700.f), 240.f, 10, Random, EMythSurface::Sandstone, Sandstone * 0.85f);
	MythDressing::AddSlabs(Dressing, P(-5000.f, 0.f), P(1100.f, 0.f), 400.f, 60, Random, EMythSurface::Sandstone, SandstoneDark);

	// --- Perimeter walls: base course, course lines, stepped cornice, buttresses (inner faces) ---
	{
		struct FWallFace { FVector2D A, B, Normal; };
		// Inner faces of the plateau walls (BuildPlateau: half extent 6000 x 4500). The east and west
		// faces stop short of the corners by each course's projection, so no two courses overlap.
		const FWallFace Faces[] = {
			{ { -6000.f, 4500.f }, { 6000.f, 4500.f }, { 0.f, -1.f } },
			{ { -6000.f, -4500.f }, { 6000.f, -4500.f }, { 0.f, 1.f } },
			{ { 6000.f, -4500.f }, { 6000.f, 4500.f }, { -1.f, 0.f } },
			{ { -6000.f, -4500.f }, { -6000.f, 4500.f }, { 1.f, 0.f } } };
		UStaticMesh* Cube = MythVisuals::Cube();
		auto Course = [&](const FWallFace& Face, bool bShort, float Z0, float H, float Proud, EMythSurface Surface, const FLinearColor& Color, bool bShadow)
		{
			const FVector2D Along = (Face.B - Face.A).GetSafeNormal();
			const float Trim = bShort ? Proud : 0.f;
			const float Length = (Face.B - Face.A).Size() - Trim * 2.f;
			const FVector2D Mid = (Face.A + Face.B) * 0.5f + Face.Normal * (Proud * 0.5f - 5.f);
			const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Along.Y, Along.X));
			AddDetail(Cube, P(Mid.X, Mid.Y, Z0 + H * 0.5f + (bShort ? 0.4f : 0.f)), FVector(Length, Proud + 10.f, H), FRotator(0.f, Yaw, 0.f), Surface, Color, bShadow, 30000.f);
		};
		constexpr int32 FaceCount = UE_ARRAY_COUNT(Faces);
		for (int32 FaceIndex = 0; FaceIndex < FaceCount; ++FaceIndex)
		{
			const FWallFace& Face = Faces[FaceIndex];
			const bool bShort = FaceIndex >= 2;
			Course(Face, bShort, 0.f, 90.f, 18.f, EMythSurface::Sandstone, SandstoneDark * 0.85f, true);
			Course(Face, bShort, 90.f, 15.f, 9.f, EMythSurface::Sandstone, Sandstone * 0.8f, false);
			for (const float LineZ : { 260.f, 430.f, 600.f })
			{
				Course(Face, bShort, LineZ, 6.f, 2.f, EMythSurface::Stone, SandstoneDark * 0.7f, false);
			}
			Course(Face, bShort, 740.f, 30.f, 14.f, EMythSurface::Sandstone, Sandstone * 0.85f, true);
			Course(Face, bShort, 770.f, 30.f, 26.f, EMythSurface::Sandstone, Sandstone * 0.95f, true);
			// Buttresses every 15 m (solid: 35 cm proud), not behind the gates or where something stands.
			const float Span = (Face.B - Face.A).Size();
			const FVector2D Along = (Face.B - Face.A).GetSafeNormal();
			const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Along.Y, Along.X));
			for (float T = 750.f; T < Span - 500.f; T += 1500.f)
			{
				const FVector2D At = Face.A + Along * T + Face.Normal * 12.5f;
				if ((FaceIndex == 3 && FMath::Abs(At.Y) < 2400.f) || Set.IsExcluded(FVector2D(O.X + At.X, O.Y + At.Y) + Face.Normal * 40.f, 0.f))
				{
					continue;
				}
				Dressing->AddInstance(Cube, FTransform(FRotator(0.f, Yaw, 0.f), P(At.X, At.Y, 422.5f), FVector(1.4f, 0.45f, 6.35f)), true,
					EMythSurface::Sandstone, Sandstone * 0.9f, true, 30000.f, true);
			}
		}

		// Chipped blocks and sand drifts at the foot of the walls (none in front of the gates).
		UStaticMesh* Chipped = MythVisuals::ArtMesh(TEXT("SM_BlockChipped"));
		UStaticMesh* Sphere = MythVisuals::Sphere();
		const float BlockTints[] = { 0.8f, 0.95f };
		const float SandTints[] = { 1.12f, 1.25f };
		int32 Blocks = 0, Drifts = 0;
		for (int32 Attempt = 0; Attempt < 140 && (Blocks < 40 || Drifts < 26); ++Attempt)
		{
			const int32 FaceIndex = Random.RandRange(0, 3);
			const FWallFace& Face = Faces[FaceIndex];
			const FVector2D Along = (Face.B - Face.A).GetSafeNormal();
			const float T = Random.FRandRange(300.f, (Face.B - Face.A).Size() - 300.f);
			const FVector2D OnFace = Face.A + Along * T;
			if (FaceIndex == 3 && FMath::Abs(OnFace.Y) < 2400.f)
			{
				continue;
			}
			const float Yaw = FMath::RadiansToDegrees(FMath::Atan2(Along.Y, Along.X));
			const bool bDrift = (Attempt % 2 == 0) ? Drifts < 26 : Blocks >= 40;
			if (bDrift)
			{
				const FVector Size(Random.FRandRange(450.f, 900.f), Random.FRandRange(280.f, 460.f), Random.FRandRange(50.f, 70.f));
				if (Set.IsExcluded(FVector2D(O.X + OnFace.X, O.Y + OnFace.Y) + Face.Normal * Size.Y * 0.5f, 120.f))
				{
					continue;
				}
				// A flattened dune leaning on the wall, its top 15-30 cm above the ground.
				Dressing->AddInstance(Sphere, FTransform(FRotator(0.f, Yaw, 0.f), P(OnFace.X, OnFace.Y, Size.Z * 0.5f - 35.f), Size / 100.f), true,
					EMythSurface::Sand, Sand * SandTints[Random.RandRange(0, 1)], false, 14000.f, false);
				++Drifts;
			}
			else if (Chipped)
			{
				const float S = Random.FRandRange(0.25f, 0.7f);
				const FVector2D At = OnFace + Face.Normal * (S * 50.f + Random.FRandRange(5.f, 90.f));
				if (Set.IsExcluded(FVector2D(O.X + At.X, O.Y + At.Y), 60.f))
				{
					continue;
				}
				const FVector Scale(S * Random.FRandRange(0.9f, 1.5f), S * Random.FRandRange(0.8f, 1.1f), S * Random.FRandRange(0.6f, 0.9f));
				const bool bSolid = S > 0.45f;
				Dressing->AddInstance(Chipped, FTransform(FRotator(Random.FRandRange(-8.f, 8.f), Yaw + Random.FRandRange(-20.f, 20.f), Random.FRandRange(-8.f, 8.f)), P(At.X, At.Y, Scale.Z * 30.f), Scale), true,
					EMythSurface::Sandstone, Sandstone * BlockTints[Random.RandRange(0, 1)], bSolid, bSolid ? 15000.f : 8000.f, true);
				++Blocks;
			}
		}
		// Fallen facing blocks round the scribe's tomb (outside, no collision).
		if (Chipped)
		{
			const FVector2D TombFeet[] = { { -2390.f, 2450.f }, { -2380.f, 3050.f }, { -610.f, 2550.f }, { -620.f, 3150.f }, { -1950.f, 2010.f }, { -1050.f, 2020.f } };
			for (const FVector2D& Foot : TombFeet)
			{
				const float S = Random.FRandRange(0.22f, 0.35f);
				Dressing->AddInstance(Chipped, FTransform(FRotator(Random.FRandRange(-12.f, 12.f), Random.FRandRange(0.f, 360.f), Random.FRandRange(-12.f, 12.f)), P(Foot.X, Foot.Y, S * 25.f), FVector(S * 1.3f, S, S * 0.7f)), true,
					EMythSurface::Sandstone, Sandstone * 0.95f, false, 8000.f, true);
			}
		}
	}

	// --- Sand drifts and gravel ---
	AddGroundPatch(P(-4000.f, 2800.f), FVector2D(1400.f, 700.f), 15.f, EMythSurface::Sand, Sand * 1.2f);
	AddGroundPatch(P(3000.f, -3300.f), FVector2D(1500.f, 600.f), -10.f, EMythSurface::Sand, Sand * 1.2f);
	AddGroundPatch(P(4200.f, 3000.f), FVector2D(1200.f, 800.f), 30.f, EMythSurface::Sand, Sand * 1.15f);
	AddGroundPatch(P(-300.f, -3900.f), FVector2D(900.f, 400.f), 0.f, EMythSurface::Sand, Sand * 1.2f);
	AddGroundPatch(P(2000.f, 3500.f), FVector2D(900.f, 500.f), -20.f, EMythSurface::Gravel, SandstoneDark * 1.2f);

	// --- Decals ---
	MythDressing::SprinkleDecals(World, EMythDecal::Dirt, Area, O.Z, 50, FVector2D(180.f, 450.f), Random, &Set);
	MythDressing::SprinkleDecals(World, EMythDecal::Cracks, FBox2D(Q(-5000.f, -330.f), Q(1100.f, 330.f)), O.Z, 25, FVector2D(120.f, 280.f), Random);
	MythDressing::SprinkleDecals(World, EMythDecal::Cracks, FBox2D(Q(-2700.f, -3400.f), Q(-300.f, -1800.f)), O.Z, 10, FVector2D(120.f, 240.f), Random);
	MythDressing::DecalsAround(World, EMythDecal::IchorStain, P(-3500.f, -1500.f), 420.f, 3, FVector2D(140.f, 260.f), Random);
	MythDressing::DecalsAround(World, EMythDecal::IchorStain, P(1300.f, 2300.f), 380.f, 3, FVector2D(140.f, 240.f), Random);
	MythDressing::DecalsAround(World, EMythDecal::IchorStain, C + FVector(-350.f, 200.f, 0.f), 200.f, 2, FVector2D(120.f, 200.f), Random);
	for (const FVector& Brazier : { P(-4600.f, 450.f), P(-4600.f, -450.f), C + FVector(-600.f, 600.f, 0.f), C + FVector(-600.f, -600.f, 0.f) })
	{
		MythDressing::DecalsAround(World, EMythDecal::Scorch, Brazier, 100.f, 2, FVector2D(100.f, 170.f), Random);
	}
	MythDressing::DecalsAlongWall(World, EMythDecal::Dirt, P(-5900.f, 4500.f), P(5900.f, 4500.f), FVector(0.f, -1.f, 0.f), 800.f, 180.f, Random);
	MythDressing::DecalsAlongWall(World, EMythDecal::Dirt, P(-5900.f, -4500.f), P(5900.f, -4500.f), FVector(0.f, 1.f, 0.f), 800.f, 180.f, Random);
	MythDressing::DecalsAlongWall(World, EMythDecal::Dirt, P(6000.f, -4400.f), P(6000.f, 4400.f), FVector(-1.f, 0.f, 0.f), 800.f, 180.f, Random);

	UE_LOG(LogTemp, Log, TEXT("MythRegionBuilder: Necropolis dressing %d instances (%d big rocks)."), Dressing->GetInstanceCount(), Dressing->BigRocks);
}

void AMythRegionBuilder::DressGrove()
{
	using namespace MythRegionBuild;
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const FVector O = GroveOrigin();
	auto P = [&O](float X, float Y, float Z = 0.f) { return O + FVector(X, Y, Z); };
	auto Q = [&O](float X, float Y) { return FVector2D(O.X + X, O.Y + Y); };
	// Same anchors as BuildGrove.
	const FVector2D Idol(-2600.f, -2300.f), Tree(-600.f, 2400.f), Lake(1700.f, -2000.f), Barrow(3000.f, 2400.f), Circle(1500.f, 700.f);
	const FVector K = P(Barrow.X, Barrow.Y);
	FRandomStream Random(27182);
	const uint8 MossSurface = static_cast<uint8>(EMythSurface::Moss);

	// --- Breakables: mossy ruined walls, barricades by the circle, stone guardians at the barrow, urns below the idol ---
	SpawnBreakableEx(static_cast<uint8>(EMythBreakableKind::WallSection), P(-1500.f, -800.f), 70.f, 200.f, 450.f, 61, MossStone * 1.3f, MossSurface);
	SpawnBreakableEx(static_cast<uint8>(EMythBreakableKind::WallSection), P(3500.f, -300.f), 0.f, 220.f, 500.f, 62, MossStone * 1.25f, MossSurface);
	SpawnBreakableEx(static_cast<uint8>(EMythBreakableKind::Barricade), P(700.f, 400.f), 30.f, 0.f, 300.f, 63, FLinearColor::Black);
	SpawnBreakableEx(static_cast<uint8>(EMythBreakableKind::Barricade), P(2400.f, 1000.f), -20.f, 0.f, 300.f, 64, FLinearColor::Black);
	SpawnBreakableEx(static_cast<uint8>(EMythBreakableKind::Statue), K + FVector(-1150.f, 330.f, 0.f), 180.f, 260.f, 0.f, 65, MossStone * 1.8f);
	SpawnBreakableEx(static_cast<uint8>(EMythBreakableKind::Statue), K + FVector(-1150.f, -330.f, 0.f), 180.f, 260.f, 0.f, 66, MossStone * 1.7f);
	SpawnBreakableEx(static_cast<uint8>(EMythBreakableKind::UrnCluster), P(-1450.f, -2100.f), 0.f, 0.f, 0.f, 67, FLinearColor::Black, 255, 4);

	// --- Exclusions ---
	FMythScatterSet Set = MythDressing::GroveFloor();
	Set.ExcludeCircle(Q(-5300.f, 0.f), 700.f).ExcludeCircle(Q(-5300.f, 1600.f), 700.f).ExcludeCircle(Q(-4800.f, 0.f), 500.f) // gates, entry
		.ExcludeCircle(Q(Idol.X, Idol.Y), 1100.f)                     // idol hill
		.ExcludeCircle(Q(Tree.X, Tree.Y), 1500.f)                     // world tree, stairs, root cave
		.ExcludeCircle(Q(Lake.X, Lake.Y), 1850.f)                     // frozen lake and ship
		.ExcludeCircle(Q(Barrow.X + 900.f, Barrow.Y), 1400.f)         // barrow hill
		.ExcludeCircle(Q(Barrow.X - 750.f, Barrow.Y), 650.f)          // barrow chamber and door
		.ExcludeCircle(Q(Circle.X, Circle.Y), 700.f)                  // stone circle and its plate
		.ExcludeCircle(Q(-1750.f, 1900.f), 300.f);                    // ichor pool
	const FVector2D PathPoints[] = { FVector2D(-5000.f, 0.f), FVector2D(-2600.f, 0.f), FVector2D(-600.f, 1000.f), FVector2D(1100.f, 1500.f), FVector2D(1800.f, 2050.f) };
	constexpr int32 PathCount = UE_ARRAY_COUNT(PathPoints);
	for (int32 Index = 0; Index + 1 < PathCount; ++Index)
	{
		Set.ExcludeSegment(Q(PathPoints[Index].X, PathPoints[Index].Y), Q(PathPoints[Index + 1].X, PathPoints[Index + 1].Y), 350.f);
	}
	const FVector2D Points[] = {
		{ -4300.f, -700.f }, { -4200.f, -820.f },                                             // crate, ichor jar
		{ -2000.f, 600.f }, { 0.f, -500.f }, { 600.f, 1300.f }, { -2000.f, -1500.f },          // patrols
		{ 1300.f, 3000.f }, { 1300.f, 1800.f },                                               // barrow ambush
		{ -1500.f, -800.f }, { 3500.f, -300.f }, { 700.f, 400.f }, { 2400.f, 1000.f }, { -1450.f, -2100.f } }; // breakables
	for (const FVector2D& Point : Points)
	{
		Set.ExcludeCircle(Q(Point.X, Point.Y), 330.f);
	}

	const FBox2D Area(Q(-5800.f, -4300.f), Q(5800.f, 4300.f));
	AMythDressingActor* Dressing = MythDressing::ScatterInto(RegionDressing.Get(), World, Area, O.Z, Random, Set);
	if (!Dressing)
	{
		return;
	}

	// --- Ruins: tumbled blocks of the old walls ---
	MythDressing::AddRubblePile(Dressing, P(-1350.f, -1050.f), 200.f, 9, Random, EMythSurface::Moss, MossStone * 1.2f);
	MythDressing::AddRubblePile(Dressing, P(3800.f, -250.f), 220.f, 10, Random, EMythSurface::Moss, MossStone * 1.2f);
	MythDressing::AddRubblePile(Dressing, P(-3600.f, 3300.f), 260.f, 12, Random, EMythSurface::Rock, MossStone);

	// --- Mud by the lake and in the hollows, a moss carpet ---
	AddGroundPatch(P(Lake.X - 1950.f, Lake.Y + 300.f), FVector2D(700.f, 400.f), 20.f, EMythSurface::Mud, Loam * 0.9f);
	AddGroundPatch(P(Lake.X + 1500.f, Lake.Y + 1300.f), FVector2D(800.f, 450.f), -30.f, EMythSurface::Mud, Loam * 0.9f);
	AddGroundPatch(P(-3800.f, 500.f), FVector2D(900.f, 500.f), 5.f, EMythSurface::Mud, Loam);
	AddGroundPatch(P(-200.f, -1800.f), FVector2D(900.f, 700.f), 40.f, EMythSurface::Moss, MossStone);
	AddGroundPatch(P(4500.f, -2800.f), FVector2D(1000.f, 700.f), 0.f, EMythSurface::Moss, MossStone);

	// --- Decals ---
	MythDressing::SprinkleDecals(World, EMythDecal::Moss, Area, O.Z, 60, FVector2D(200.f, 500.f), Random, &Set);
	MythDressing::SprinkleDecals(World, EMythDecal::Dirt, Area, O.Z, 30, FVector2D(180.f, 400.f), Random, &Set);
	MythDressing::DecalsAround(World, EMythDecal::IchorStain, P(-1750.f, 1900.f), 360.f, 3, FVector2D(130.f, 240.f), Random);
	MythDressing::DecalsAround(World, EMythDecal::Blood, K + FVector(-1300.f, 0.f, 0.f), 220.f, 3, FVector2D(80.f, 150.f), Random);
	MythDressing::DecalsAlongWall(World, EMythDecal::Moss, P(-5900.f, 4500.f), P(5900.f, 4500.f), FVector(0.f, -1.f, 0.f), 650.f, 200.f, Random);
	MythDressing::DecalsAlongWall(World, EMythDecal::Moss, P(-5900.f, -4500.f), P(5900.f, -4500.f), FVector(0.f, 1.f, 0.f), 650.f, 200.f, Random);
	MythDressing::DecalsAlongWall(World, EMythDecal::Moss, P(6000.f, -4400.f), P(6000.f, 4400.f), FVector(-1.f, 0.f, 0.f), 650.f, 200.f, Random);

	UE_LOG(LogTemp, Log, TEXT("MythRegionBuilder: Grove dressing %d instances (%d big rocks)."), Dressing->GetInstanceCount(), Dressing->BigRocks);
}

#undef LOCTEXT_NAMESPACE
