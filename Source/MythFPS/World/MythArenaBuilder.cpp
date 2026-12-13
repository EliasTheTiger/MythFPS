#include "World/MythArenaBuilder.h"
#include "World/Ambient/MythLifeDressing.h"
#include "World/Ambient/MythWeatherWorld.h"
#include "World/MythWorldObjects.h"
#include "World/MythMeltableSeal.h"
#include "World/MythBreakable.h"
#include "World/MythGrassField.h"
#include "World/MythIchorPool.h"
#include "World/MythEnvironmentDirector.h"
#include "World/Dressing/MythDressing.h"
#include "World/Dressing/MythDebrisSubsystem.h"
#include "World/Interaction/MythInteractionSetPieces.h"
#include "AI/MythEnemy.h"
#include "AI/MythEncounter.h"
#include "AI/MythBestiary.h"
#include "AI/Bosses/MythBossArena.h"
#include "Core/MythGameMode.h"
#include "Core/MythVisuals.h"
#include "Components/StaticMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Engine/DamageEvents.h"

#define LOCTEXT_NAMESPACE "MythArena"

namespace
{
	FMythCodexEntry MakeEntry(const TCHAR* Id, const FText& Title, const FText& Body)
	{
		FMythCodexEntry Entry;
		Entry.Id = FName(Id);
		Entry.Title = Title;
		Entry.Body = Body;
		return Entry;
	}

	template <typename T>
	T* BeginSpawn(UWorld* World, const FVector& Location, float Yaw)
	{
		return World->SpawnActorDeferred<T>(T::StaticClass(), FTransform(FRotator(0.f, Yaw, 0.f), Location), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	}

	template <typename T>
	void FinishSpawn(T* Actor)
	{
		if (Actor)
		{
			Actor->FinishSpawning(Actor->GetActorTransform());
		}
	}
}

AMythArenaBuilder::AMythArenaBuilder()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	RootComponent = Root;
}

void AMythArenaBuilder::Build()
{
	if (bBuilt)
	{
		return;
	}
	bBuilt = true;

	BuildLighting();
	BuildGround();
	BuildCourtyard();
	BuildTemple();
	BuildSecretRoom();
	BuildHorizon();
	ScatterRocks();
	SpawnInteractables();
	SpawnLivingWorld();
	SpawnEnemies();
	MythInteractionSetPieces::BuildSanctuary(GetWorld());
	DressSanctuary();
	SpawnAmbientLife();
}

void AMythArenaBuilder::SpawnAmbientLife()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	// Torches on both faces of the temple wall beside the 700 cm door, and on the interior columns.
	for (const float Side : { 1.f, -1.f })
	{
		MythLife::SpawnWallTorch(World, FVector(2140.f, 470.f * Side, 230.f), FRotator(0.f, 180.f, 0.f));
		MythLife::SpawnWallTorch(World, FVector(2260.f, 470.f * Side, 230.f), FRotator(0.f, 0.f, 0.f));
		MythLife::SpawnWallTorch(World, FVector(2600.f, 650.f * Side, 280.f), FRotator(0.f, -90.f * Side, 0.f));
		MythLife::SpawnWallTorch(World, FVector(3440.f, 650.f * Side, 280.f), FRotator(0.f, -90.f * Side, 0.f));
		// Greek banners on the inner side walls and standards before the portico.
		MythLife::SpawnBanner(World, FVector(2810.f, 1135.f * Side, 600.f), FRotator(0.f, -90.f * Side, 0.f), 150.f, 380.f, 0);
		MythLife::SpawnBanner(World, FVector(3230.f, 1135.f * Side, 600.f), FRotator(0.f, -90.f * Side, 0.f), 150.f, 380.f, 0);
		MythLife::SpawnBannerStandard(World, FVector(1700.f, 700.f * Side, 0.f), 180.f, 0);
	}
	MythLife::SpawnHangingLantern(World, FVector(2200.f, 0.f, 570.f));
	MythLife::SpawnHangingLantern(World, FVector(0.f, 2750.f, 420.f));
	// Gate standards: Egyptian towards the Necropolis, Slavic towards the Grove.
	for (const float Offset : { 480.f, -480.f })
	{
		MythLife::SpawnBannerStandard(World, FVector(-3700.f + Offset, 1900.f, 12.f), -90.f, 4);
		MythLife::SpawnBannerStandard(World, FVector(-3700.f + Offset, -1900.f, 12.f), 90.f, 3);
	}
	MythLife::SpawnBirdFlock(World, FVector(252.f, 550.f, 400.f), 10);
	MythLife::SpawnBirdFlock(World, FVector(3300.f, 300.f, 0.f), 12);
	MythLife::SpawnRockTrickle(World, FVector(-2200.f, 2990.f, 600.f), FVector(0.f, -1.f, -0.4f));
	MythLife::SpawnRockTrickle(World, FVector(2800.f, -2990.f, 600.f), FVector(0.f, 1.f, -0.4f));
	MythLife::SpawnRockTrickle(World, FVector(4490.f, 1800.f, 700.f), FVector(-1.f, 0.f, -0.4f));
	// Reflecting pool between the courtyard columns and the portico, north of the path to the door.
	MythWeatherWorld::SpawnPool(World, FVector(820.f, 300.f, 0.f), FVector2D(300.f, 90.f), 0.f);
}

float AMythArenaBuilder::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	// Generated walls, columns and floors: a shot leaves a small crack (rate-limited here and globally capped).
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& Point = static_cast<const FPointDamageEvent&>(DamageEvent);
		const double Now = GetWorld()->GetTimeSeconds();
		if (Now - LastChipTime > 0.08 && !Point.HitInfo.ImpactNormal.IsNearlyZero())
		{
			LastChipTime = Now;
			UMythDebrisSubsystem::Chip(this, Point.HitInfo.ImpactPoint, Point.HitInfo.ImpactNormal, 14.f);
		}
	}
	return Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
}

void AMythArenaBuilder::PlacePlayers()
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (!PC)
		{
			continue;
		}
		if (APawn* PlayerPawn = PC->GetPawn())
		{
			PlayerPawn->TeleportTo(PlayerSpawnLocation, PlayerSpawnRotation);
		}
		PC->SetControlRotation(PlayerSpawnRotation);
	}
}

// ---------------------------------------------------------------------------
// Geometry helpers
// ---------------------------------------------------------------------------

UStaticMeshComponent* AMythArenaBuilder::AddShape(UStaticMesh* Mesh, const FVector& Center, const FVector& SizeCm, const FLinearColor& Color, const FRotator& Rotation, bool bCollision)
{
	UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(this);
	Component->SetMobility(EComponentMobility::Static);
	Component->SetStaticMesh(Mesh);
	Component->SetupAttachment(Root);
	Component->SetWorldTransform(FTransform(Rotation, Center, SizeCm / 100.f));
	Component->SetCollisionProfileName(bCollision ? TEXT("BlockAll") : TEXT("NoCollision"));
	Component->RegisterComponent();
	AddInstanceComponent(Component);
	const EMythSurface Surface = VarySurface(CurrentSurface, Center, SizeCm);
	if (Surface == EMythSurface::Plain || Color.GetLuminance() > 1.f)
	{
		MythVisuals::Tint(Component, Color);
	}
	else
	{
		MythVisuals::Paint(Component, Surface, Color);
	}
	GeneratedMeshes.Add(Component);
	return Component;
}

EMythSurface AMythArenaBuilder::VarySurface(EMythSurface Base, const FVector& Center, const FVector& SizeCm) const
{
	// Ground slabs, giants on the horizon and other huge pieces keep one look.
	if (!bVarySurfaces || SizeCm.GetMax() > 3000.f)
	{
		return Base;
	}
	// Old stones touching the ground (not tall walls) can be mossy.
	const bool bLow = Center.Z - SizeCm.Z * 0.5f < 60.f && SizeCm.Z < 400.f;
	const bool bDry = SurfaceTheme == 1;
	const bool bDamp = SurfaceTheme == 2;
	switch (Base)
	{
	case EMythSurface::Paving:
		return MythVisuals::SurfaceVariant(Center, 3) == 2 ? EMythSurface::Cobble : EMythSurface::Paving;
	case EMythSurface::Stone:
	{
		const int32 Variant = MythVisuals::SurfaceVariant(Center, 6);
		if (bLow && !bDry && (Variant == 5 || (bDamp && Variant == 4)))
		{
			return EMythSurface::Moss;
		}
		if (Variant == 3 || (bDry && (Variant == 2 || Variant == 4)))
		{
			return EMythSurface::Sandstone;
		}
		if (Variant == 4 && !bDamp)
		{
			return EMythSurface::Plaster;
		}
		return Base;
	}
	case EMythSurface::Marble:
		return (bLow && !bDry && MythVisuals::SurfaceVariant(Center, 5) == 4) ? EMythSurface::Moss : Base;
	case EMythSurface::Rock:
		if (bDry)
		{
			return MythVisuals::SurfaceVariant(Center, 3) == 0 ? EMythSurface::Sandstone : Base;
		}
		return MythVisuals::SurfaceVariant(Center, bDamp ? 2 : 3) == 0 ? EMythSurface::Moss : Base;
	case EMythSurface::Ground:
		if (MythVisuals::SurfaceVariant(Center, 4) == 3)
		{
			return bDry ? EMythSurface::Sand : (bDamp ? EMythSurface::Mud : EMythSurface::Gravel);
		}
		return Base;
	default:
		return Base;
	}
}

void AMythArenaBuilder::AddGroundPatch(const FVector& Center, const FVector2D& SizeCm, float Yaw, EMythSurface Surface, const FLinearColor& Color)
{
	const EMythSurface SavedSurface = CurrentSurface;
	const bool bSavedVary = bVarySurfaces;
	CurrentSurface = Surface;
	bVarySurfaces = false;
	// A flat disc 2 cm thick lying on the ground: no collision, no shadow, short draw distance.
	if (UStaticMeshComponent* Patch = AddShape(MythVisuals::Cylinder(), Center + FVector(0.f, 0.f, 1.f), FVector(SizeCm.X, SizeCm.Y, 2.f), Color, FRotator(0.f, Yaw, 0.f), false))
	{
		Patch->SetCastShadow(false);
		Patch->SetCullDistance(9000.f);
	}
	CurrentSurface = SavedSurface;
	bVarySurfaces = bSavedVary;
}

UStaticMeshComponent* AMythArenaBuilder::AddBlock(const FVector& Center, const FVector& SizeCm, const FLinearColor& Color, const FRotator& Rotation)
{
	return AddShape(MythVisuals::Cube(), Center, SizeCm, Color, Rotation);
}

UStaticMeshComponent* AMythArenaBuilder::AddArt(UStaticMesh* Mesh, const FVector& Location, const FVector& Scale, const FRotator& Rotation, EMythSurface Surface, const FLinearColor& Color, bool bCollision)
{
	if (!Mesh)
	{
		return nullptr;
	}
	const EMythSurface Saved = CurrentSurface;
	CurrentSurface = Surface;
	UStaticMeshComponent* Component = AddShape(Mesh, Location, Scale * 100.f, Color, Rotation, bCollision);
	CurrentSurface = Saved;
	return Component;
}

UStaticMeshComponent* AMythArenaBuilder::AddColumn(const FVector& Base, float Radius, float Height, const FLinearColor& Color)
{
	// Generated art: attic base, fluted shaft (or a broken stump), cushion capital and abacus.
	UStaticMesh* ShaftMesh = MythVisuals::ArtMesh(Height > 350.f ? TEXT("SM_ColumnShaft") : TEXT("SM_ColumnBroken"));
	if (ShaftMesh)
	{
		const float S = Radius / 50.f;
		AddArt(MythVisuals::ArtMesh(TEXT("SM_ColumnBase")), Base, FVector(S), FRotator::ZeroRotator, EMythSurface::Marble, Color * 0.9f);
		UStaticMeshComponent* Shaft = AddArt(ShaftMesh, Base + FVector(0.f, 0.f, 26.f * S), FVector(S, S, Height / 100.f), FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f), EMythSurface::Marble, Color);
		if (Height > 350.f)
		{
			const float Top = 26.f * S + Height;
			AddArt(MythVisuals::ArtMesh(TEXT("SM_CapitalEchinus")), Base + FVector(0.f, 0.f, Top), FVector(S), FRotator::ZeroRotator, EMythSurface::Marble, Color * 0.95f);
			AddArt(MythVisuals::ArtMesh(TEXT("SM_CapitalAbacus")), Base + FVector(0.f, 0.f, Top + 30.f * S + 11.f * S), FVector(S), FRotator::ZeroRotator, EMythSurface::Marble, Color * 0.9f);
		}
		return Shaft;
	}

	// Fluted marble column with a plinth and a capital.
	AddBlock(Base + FVector(0.f, 0.f, 15.f), FVector(Radius * 2.6f, Radius * 2.6f, 30.f), Color * 0.85f);
	UStaticMeshComponent* Shaft = AddShape(MythVisuals::Cylinder(), Base + FVector(0.f, 0.f, 30.f + Height * 0.5f), FVector(Radius * 2.f, Radius * 2.f, Height), Color);
	if (Height > 350.f)
	{
		AddBlock(Base + FVector(0.f, 0.f, 30.f + Height + 15.f), FVector(Radius * 2.8f, Radius * 2.8f, 30.f), Color * 0.9f);
	}
	return Shaft;
}

void AMythArenaBuilder::AddStairs(const FVector& Start, const FVector& Direction, int32 Steps, float StepHeight, float StepDepth, float Width, const FLinearColor& Color)
{
	const FVector Forward = Direction.GetSafeNormal2D();
	const FRotator Facing = Forward.Rotation();
	for (int32 Step = 0; Step < Steps; ++Step)
	{
		const float Height = StepHeight * (Step + 1);
		const FVector Center = Start + Forward * (StepDepth * (Step + 0.5f)) + FVector(0.f, 0.f, Height * 0.5f);
		AddBlock(Center, FVector(StepDepth, Width, Height), Color, Facing);
	}
}

void AMythArenaBuilder::AddWallWithDoor(const FVector& From, const FVector& To, float Height, float Thickness, float DoorWidth, const FLinearColor& Color)
{
	const FVector Delta = To - From;
	const float Length = Delta.Size2D();
	const FVector Dir = Delta.GetSafeNormal2D();
	const FRotator Facing = Dir.Rotation();
	if (DoorWidth <= 0.f)
	{
		AddBlock(From + Delta * 0.5f + FVector(0.f, 0.f, Height * 0.5f), FVector(Length, Thickness, Height), Color, Facing);
		return;
	}
	const float Segment = (Length - DoorWidth) * 0.5f;
	AddBlock(From + Dir * Segment * 0.5f + FVector(0.f, 0.f, Height * 0.5f), FVector(Segment, Thickness, Height), Color, Facing);
	AddBlock(To - Dir * Segment * 0.5f + FVector(0.f, 0.f, Height * 0.5f), FVector(Segment, Thickness, Height), Color, Facing);
	// Lintel over the doorway.
	AddBlock(From + Delta * 0.5f + FVector(0.f, 0.f, Height - 40.f), FVector(DoorWidth, Thickness, 80.f), Color * 0.9f, Facing);
}

// ---------------------------------------------------------------------------
// Sections
// ---------------------------------------------------------------------------

void AMythArenaBuilder::BuildLighting()
{
	UWorld* World = GetWorld();
	FActorSpawnParameters Params;
	Params.Owner = this;

	// Low warm sun: long shadows of the columns across the courtyard.
	ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(FVector(0.f, 0.f, 3000.f), FRotator(-32.f, 35.f, 0.f), Params);
	SunActor = Sun;
	if (Sun)
	{
		if (UDirectionalLightComponent* SunLight = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
		{
			SunLight->SetMobility(EComponentMobility::Movable);
			SunLight->SetIntensity(8.f);
			SunLight->SetLightColor(FLinearColor(1.f, 0.82f, 0.62f));
			SunLight->SetAtmosphereSunLight(true);
			// God rays through the columns and dust.
			SunLight->bEnableLightShaftBloom = true;
			SunLight->BloomScale = 0.35f;
			SunLight->BloomThreshold = 4.f;
			SunLight->SetVolumetricScatteringIntensity(1.6f);
		}
	}

	World->SpawnActor<ASkyAtmosphere>(FVector::ZeroVector, FRotator::ZeroRotator, Params);

	ASkyLight* Sky = World->SpawnActor<ASkyLight>(FVector(0.f, 0.f, 500.f), FRotator::ZeroRotator, Params);
	SkyActor = Sky;
	if (Sky)
	{
		if (USkyLightComponent* SkyLight = Sky->GetLightComponent())
		{
			SkyLight->SetMobility(EComponentMobility::Movable);
			SkyLight->SetIntensity(1.f);
			// Real-time capture of the sky atmosphere: follows the moving sun every frame
			// without the hitch of a full RecaptureSky().
			SkyLight->bRealTimeCapture = true;
			SkyLight->MarkRenderStateDirty();
		}
	}

	// Film look: warm highlights, cool teal shadows, soft bloom, vignette and a little grain.
	if (APostProcessVolume* Post = World->SpawnActor<APostProcessVolume>(FVector::ZeroVector, FRotator::ZeroRotator, Params))
	{
		Post->bUnbound = true;
		FPostProcessSettings& S = Post->Settings;
		S.bOverride_BloomIntensity = true; S.BloomIntensity = 0.9f;
		S.bOverride_BloomThreshold = true; S.BloomThreshold = 1.2f;
		S.bOverride_VignetteIntensity = true; S.VignetteIntensity = 0.45f;
		S.bOverride_FilmGrainIntensity = true; S.FilmGrainIntensity = 0.08f;
		S.bOverride_ColorSaturation = true; S.ColorSaturation = FVector4(1.f, 0.97f, 0.92f, 1.05f);
		S.bOverride_ColorContrast = true; S.ColorContrast = FVector4(1.f, 1.f, 1.f, 1.08f);
		S.bOverride_ColorGainHighlights = true; S.ColorGainHighlights = FVector4(1.04f, 1.0f, 0.93f, 1.f);
		S.bOverride_ColorGainShadows = true; S.ColorGainShadows = FVector4(0.92f, 1.0f, 1.06f, 1.f);
		S.bOverride_SceneFringeIntensity = true; S.SceneFringeIntensity = 0.25f;
		S.bOverride_AmbientOcclusionIntensity = true; S.AmbientOcclusionIntensity = 0.7f;
	}

	AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(FVector(0.f, 0.f, -200.f), FRotator::ZeroRotator, Params);
	FogActor = Fog;
	if (Fog)
	{
		if (UExponentialHeightFogComponent* FogComponent = Fog->GetComponent())
		{
			// Light haze: the far mountains must stay readable, not wash out to white.
			FogComponent->SetFogDensity(0.0035f);
			FogComponent->SetFogHeightFalloff(0.22f);
			FogComponent->SetFogMaxOpacity(0.85f);
			FogComponent->SetStartDistance(1500.f);
			FogComponent->SetFogInscatteringColor(FLinearColor(0.32f, 0.34f, 0.4f));
			FogComponent->SetVolumetricFog(true);
		}
	}
}

void AMythArenaBuilder::BuildGround()
{
	// Cliff-top plateau with a perimeter of ruined walls; beyond them a gorge and ash mountains.
	if (UStaticMesh* Terrain = MythVisuals::ArtMesh(TEXT("SM_Terrain")))
	{
		// Real-size mesh at scale 1: keep one surface over the whole terrain.
		bVarySurfaces = false;
		AddArt(Terrain, FVector(0.f, 0.f, 0.f), FVector(1.f), FRotator::ZeroRotator, EMythSurface::Ground, FLinearColor(0.3f, 0.28f, 0.25f));
		bVarySurfaces = true;
		// Safety floor under the plateau (the terrain is flat there but this guarantees no gaps).
		CurrentSurface = EMythSurface::Ground;
		AddBlock(FVector(0.f, 0.f, -53.f), FVector(9200.f, 6200.f, 100.f), FLinearColor(0.3f, 0.28f, 0.25f));
	}
	else
	{
		CurrentSurface = EMythSurface::Ground;
		AddBlock(FVector(0.f, 0.f, -50.f), FVector(9200.f, 6200.f, 100.f), FLinearColor(0.3f, 0.28f, 0.25f));
	}
	// Paved road from the spawn to the temple.
	CurrentSurface = EMythSurface::Paving;
	AddBlock(FVector(-200.f, 0.f, 1.f), FVector(7800.f, 500.f, 4.f), MythPalette::MarbleDark);
	CurrentSurface = EMythSurface::Stone;

	const FLinearColor Wall = FLinearColor(0.38f, 0.35f, 0.31f);
	AddBlock(FVector(-4600.f, 0.f, 350.f), FVector(200.f, 6200.f, 700.f), Wall);
	AddBlock(FVector(4600.f, 0.f, 350.f), FVector(200.f, 6200.f, 700.f), Wall);
	AddBlock(FVector(0.f, -3100.f, 300.f), FVector(9200.f, 200.f, 600.f), Wall);
	AddBlock(FVector(0.f, 3100.f, 300.f), FVector(9200.f, 200.f, 600.f), Wall);

	// Broken battlements along the walls.
	for (int32 Index = 0; Index < 14; ++Index)
	{
		const float X = -4200.f + Index * 650.f;
		const float Height = 80.f + (Index * 37 % 5) * 40.f;
		if (UStaticMesh* Chipped = MythVisuals::ArtMesh(TEXT("SM_BlockChipped")))
		{
			AddArt(Chipped, FVector(X, 3000.f, 600.f + Height * 0.5f), FVector(2.6f, 1.6f, Height / 100.f), FRotator(0.f, (Index * 13) % 9 - 4.f, 0.f), EMythSurface::Stone, Wall * 0.9f);
			AddArt(Chipped, FVector(X + 300.f, -3000.f, 600.f + Height * 0.5f), FVector(2.6f, 1.6f, Height / 100.f), FRotator(0.f, (Index * 7) % 9 - 4.f, 0.f), EMythSurface::Stone, Wall * 0.9f);
		}
		else
		{
			AddBlock(FVector(X, 3000.f, 600.f + Height * 0.5f), FVector(260.f, 160.f, Height), Wall * 0.9f);
			AddBlock(FVector(X + 300.f, -3000.f, 600.f + Height * 0.5f), FVector(260.f, 160.f, Height), Wall * 0.9f);
		}
	}
}

void AMythArenaBuilder::BuildCourtyard()
{
	const FVector Center(-700.f, 0.f, 0.f);
	CurrentSurface = EMythSurface::Marble;

	// Ring of columns, some broken short. The intact ones are destructible:
	// an explosive bolt topples them drum by drum onto whoever hides behind.
	for (int32 Index = 0; Index < 12; ++Index)
	{
		const float Angle = Index * (2.f * PI / 12.f);
		const FVector Base = Center + FVector(FMath::Cos(Angle) * 1100.f, FMath::Sin(Angle) * 1100.f, 0.f);
		const bool bBroken = (Index % 3) != 0;
		if (bBroken)
		{
			AddColumn(Base, 55.f, 150.f + (Index % 4) * 70.f, MythPalette::Marble);
		}
		else
		{
			SpawnBreakable(static_cast<uint8>(EMythBreakableKind::Column), Base, Index * 30.f, 520.f);
		}
	}
	// Fallen column drums lying in the yard.
	if (UStaticMesh* Drum = MythVisuals::ArtMesh(TEXT("SM_ColumnShaft")))
	{
		// Shaft pivot is at its base: offset half the length along the lying axis.
		const FRotator A(90.f, 20.f, 0.f), B(90.f, -40.f, 0.f);
		AddArt(Drum, Center + FVector(250.f, 520.f, 55.f) - A.RotateVector(FVector(0.f, 0.f, 130.f)), FVector(1.1f, 1.1f, 2.6f), A, EMythSurface::Marble, MythPalette::Marble);
		AddArt(Drum, Center + FVector(-420.f, -450.f, 55.f) - B.RotateVector(FVector(0.f, 0.f, 100.f)), FVector(1.1f, 1.1f, 2.0f), B, EMythSurface::Marble, MythPalette::Marble);
	}
	else
	{
		AddShape(MythVisuals::Cylinder(), Center + FVector(250.f, 520.f, 55.f), FVector(110.f, 110.f, 260.f), MythPalette::Marble, FRotator(90.f, 20.f, 0.f));
		AddShape(MythVisuals::Cylinder(), Center + FVector(-420.f, -450.f, 55.f), FVector(110.f, 110.f, 200.f), MythPalette::Marble, FRotator(90.f, -40.f, 0.f));
	}

	// Low cover walls and Guild crates (crates and amphorae break).
	CurrentSurface = EMythSurface::Stone;
	AddBlock(Center + FVector(-300.f, -200.f, 60.f), FVector(60.f, 360.f, 120.f), MythPalette::MarbleDark);
	AddBlock(Center + FVector(450.f, -150.f, 60.f), FVector(360.f, 60.f, 120.f), MythPalette::MarbleDark);
	AddBlock(Center + FVector(-100.f, 300.f, 60.f), FVector(260.f, 60.f, 120.f), MythPalette::MarbleDark, FRotator(0.f, 30.f, 0.f));
	const uint8 Crate = static_cast<uint8>(EMythBreakableKind::Crate);
	const uint8 Amphora = static_cast<uint8>(EMythBreakableKind::Amphora);
	SpawnBreakable(Crate, Center + FVector(700.f, 450.f, 0.f), 0.f);
	SpawnBreakable(Crate, Center + FVector(800.f, 360.f, 0.f), 25.f);
	SpawnBreakable(Crate, Center + FVector(-800.f, 180.f, 0.f), 10.f);
	SpawnBreakable(Amphora, Center + FVector(620.f, 540.f, 0.f), 0.f, 0.f, true);
	SpawnBreakable(Amphora, Center + FVector(-860.f, 300.f, 0.f), 40.f);
	SpawnBreakable(Amphora, Center + FVector(-250.f, -420.f, 0.f), 70.f, 0.f, true);
	SpawnBreakable(Amphora, Center + FVector(-180.f, -470.f, 0.f), 10.f);
	CurrentSurface = EMythSurface::Marble;

	// Two raised platforms for Guild sentinels, each with stairs facing the yard.
	const float PlatformHeight = 240.f;
	for (const float Side : { 1.f, -1.f })
	{
		const FVector PlatformCenter(300.f, 1700.f * Side, 0.f);
		AddBlock(PlatformCenter + FVector(0.f, 0.f, PlatformHeight * 0.5f), FVector(900.f, 700.f, PlatformHeight), MythPalette::MarbleDark);
		// Parapet for cover.
		AddBlock(PlatformCenter + FVector(0.f, -330.f * Side, PlatformHeight + 50.f), FVector(500.f, 40.f, 100.f), MythPalette::Marble);
		AddStairs(PlatformCenter + FVector(-450.f, 0.f, 0.f) + FVector(-6 * 70.f, 0.f, 0.f), FVector(1.f, 0.f, 0.f), 6, 40.f, 70.f, 300.f, MythPalette::Marble);
	}
}

void AMythArenaBuilder::BuildTemple()
{
	// Temple of the fallen smith-god: walls with a wide entrance facing west.
	const float MinX = 2200.f, MaxX = 4200.f, HalfY = 1200.f, Height = 650.f;
	const FLinearColor Stone = MythPalette::Marble * 0.92f;
	CurrentSurface = EMythSurface::Marble;

	AddWallWithDoor(FVector(MinX, -HalfY, 0.f), FVector(MinX, HalfY, 0.f), Height, 120.f, 700.f, Stone);
	AddWallWithDoor(FVector(MinX, -HalfY, 0.f), FVector(MaxX, -HalfY, 0.f), Height, 120.f, 0.f, Stone);
	AddWallWithDoor(FVector(MinX, HalfY, 0.f), FVector(MaxX, HalfY, 0.f), Height, 120.f, 0.f, Stone);
	AddWallWithDoor(FVector(MaxX, -HalfY, 0.f), FVector(MaxX, HalfY, 0.f), Height, 120.f, 0.f, Stone);

	// Portico of columns before the entrance.
	for (int32 Index = 0; Index < 6; ++Index)
	{
		const float Y = -1000.f + Index * 400.f;
		AddColumn(FVector(MinX - 300.f, Y, 0.f), 60.f, 560.f, MythPalette::Marble);
	}
	// Broken entablature on top of the portico, and the gable over the temple front.
	if (UStaticMesh* Entablature = MythVisuals::ArtMesh(TEXT("SM_Entablature")))
	{
		const float Top = 26.f * 1.2f + 560.f + 30.f * 1.2f + 22.f * 1.2f; // base + shaft + capital + abacus
		AddArt(Entablature, FVector(MinX - 300.f, -420.f, Top), FVector(14.5f, 1.6f, 1.4f), FRotator(0.f, 90.f, 0.f), EMythSurface::Marble, MythPalette::Marble);
		AddArt(Entablature, FVector(MinX - 300.f, 900.f, Top), FVector(4.5f, 1.6f, 1.4f), FRotator(0.f, 90.f, 2.f), EMythSurface::Marble, MythPalette::Marble * 0.95f);
		// The fallen middle piece lies cracked on the steps.
		AddArt(Entablature, FVector(MinX - 620.f, 380.f, 0.f), FVector(4.f, 1.6f, 1.4f), FRotator(0.f, 70.f, 84.f), EMythSurface::Marble, MythPalette::Marble * 0.9f);
		AddArt(MythVisuals::ArtMesh(TEXT("SM_Pediment")), FVector(MinX, 0.f, Height), FVector(3.f, 24.4f, 11.f), FRotator::ZeroRotator, EMythSurface::Marble, Stone);
	}
	else
	{
		AddBlock(FVector(MinX - 300.f, -350.f, 620.f), FVector(160.f, 1500.f, 70.f), MythPalette::Marble, FRotator(0.f, 0.f, 3.f));
	}

	// Interior: columns rows and a stepped dais for the altar.
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const float X = MinX + 400.f + Index * 420.f;
		AddColumn(FVector(X, -700.f, 0.f), 50.f, 520.f, Stone);
		AddColumn(FVector(X, 700.f, 0.f), 50.f, 520.f, Stone);
	}
	AddBlock(FVector(3600.f, 0.f, 20.f), FVector(700.f, 700.f, 40.f), MythPalette::MarbleDark);
	// Ichor seeping through cracks in the floor: the reason the Chthonians woke up.
	CurrentSurface = EMythSurface::Glow;
	AddShape(MythVisuals::Cube(), FVector(3000.f, 250.f, 2.f), FVector(600.f, 25.f, 6.f), MythPalette::Ichor * 3.f, FRotator(0.f, 25.f, 0.f), false);
	AddShape(MythVisuals::Cube(), FVector(3150.f, -300.f, 2.f), FVector(450.f, 20.f, 6.f), MythPalette::Ichor * 3.f, FRotator(0.f, -35.f, 0.f), false);
}

void AMythArenaBuilder::BuildSecretRoom()
{
	// Small vault between the north platform and the outer wall, sealed with bronze.
	const float FrontY = 2350.f, BackY = 3000.f, HalfX = 450.f, Height = 420.f;
	const FLinearColor Stone = MythPalette::Bronze * 0.6f;
	CurrentSurface = EMythSurface::Bronze;
	AddWallWithDoor(FVector(-HalfX, FrontY, 0.f), FVector(HalfX, FrontY, 0.f), Height, 100.f, 300.f, Stone);
	AddWallWithDoor(FVector(-HalfX, FrontY, 0.f), FVector(-HalfX, BackY, 0.f), Height, 100.f, 0.f, Stone);
	AddWallWithDoor(FVector(HalfX, FrontY, 0.f), FVector(HalfX, BackY, 0.f), Height, 100.f, 0.f, Stone);
	AddBlock(FVector(0.f, (FrontY + BackY) * 0.5f, Height + 30.f), FVector(HalfX * 2.f + 100.f, BackY - FrontY + 100.f, 60.f), Stone);

	if (AMythMeltableSeal* Seal = BeginSpawn<AMythMeltableSeal>(GetWorld(), FVector(0.f, FrontY, 170.f), 90.f))
	{
		Seal->SealSize = FVector(50.f, 300.f, 340.f);
		FinishSpawn(Seal);
	}
}

void AMythArenaBuilder::BuildHorizon()
{
	// A petrified god the size of a mountain: the constant reminder of the Twilight.
	const FLinearColor Petrified = FLinearColor(0.16f, 0.15f, 0.17f);
	// Rock, not Basalt: at this size the basalt crack emission mip-averages into a cyan glow over the whole giant.
	CurrentSurface = EMythSurface::Rock;
	AddShape(MythVisuals::Cylinder(), FVector(22000.f, 14000.f, 5000.f), FVector(5000.f, 5000.f, 14000.f), Petrified, FRotator(0.f, 0.f, 8.f), false);
	AddShape(MythVisuals::Sphere(), FVector(22600.f, 13200.f, 13500.f), FVector(4200.f, 4200.f, 4200.f), Petrified, FRotator::ZeroRotator, false);
	// One arm raised to the sky, one shattered on the ground.
	AddShape(MythVisuals::Cylinder(), FVector(19000.f, 9500.f, 12000.f), FVector(1600.f, 1600.f, 9000.f), Petrified, FRotator(0.f, 0.f, -35.f), false);
	AddShape(MythVisuals::Cylinder(), FVector(-20000.f, -15000.f, 600.f), FVector(2200.f, 2200.f, 16000.f), Petrified, FRotator(84.f, 30.f, 0.f), false);
	// Glowing ichor veins on the giant.
	AddShape(MythVisuals::Cube(), FVector(19600.f, 12500.f, 6000.f), FVector(150.f, 150.f, 6000.f), MythPalette::Ichor * 4.f, FRotator(0.f, 0.f, 12.f), false);
}

void AMythArenaBuilder::SpawnInteractables()
{
	UWorld* World = GetWorld();

	if (AMythIchorSpring* Spring = BeginSpawn<AMythIchorSpring>(World, FVector(-3500.f, 700.f, 0.f), 0.f))
	{
		FinishSpawn(Spring);
	}

	if (AMythLoreTablet* Tablet = BeginSpawn<AMythLoreTablet>(World, FVector(-3450.f, -700.f, 0.f), 180.f))
	{
		Tablet->PersistentId = TEXT("Sanctuary_Tablet_Twilight");
		Tablet->CodexEntry = MakeEntry(TEXT("Codex_Twilight"),
			LOCTEXT("TwilightTitle", "Сумерки"),
			LOCTEXT("TwilightBody", "Сто лет назад все боги умерли в один день. Небеса и царства мёртвых пяти народов рухнули и срослись в один континент. Мы зовём его Сплетёнными землями, а тот день — Сумерками."));
		FinishSpawn(Tablet);
	}

	if (AMythLoreTablet* Tablet = BeginSpawn<AMythLoreTablet>(World, FVector(-1500.f, -900.f, 0.f), 200.f))
	{
		Tablet->PersistentId = TEXT("Sanctuary_Tablet_Guild");
		Tablet->ObjectName = LOCTEXT("GuildNoteName", "Записка рабочего Гильдии");
		Tablet->CodexEntry = MakeEntry(TEXT("Codex_GuildNote"),
			LOCTEXT("GuildTitle", "Записка рабочего Гильдии"),
			LOCTEXT("GuildBody", "«Ихор под святилищем течёт сам, его даже не надо качать. Мастер велит копать глубже. Ночью из шахты слышен стук, будто кто-то стучит в ответ.»"));
		FinishSpawn(Tablet);
	}

	if (AMythAltar* Altar = BeginSpawn<AMythAltar>(World, FVector(3600.f, 0.f, 40.f), 180.f))
	{
		Altar->PersistentId = TEXT("Sanctuary_Altar_Smith");
		Altar->ObjectiveEvent = AMythGameMode::EventAltarActivated;
		Altar->CodexEntry = MakeEntry(TEXT("Codex_SmithAltar"),
			LOCTEXT("AltarTitle", "Алтарь бога-кузнеца"),
			LOCTEXT("AltarBody", "Каждый народ звал его своим именем. Он ковал оружие для всех пантеонов и первым понял, что Сумерки близко. Искра в груди отзывается на этот камень теплом, словно узнаёт дом."));
		FinishSpawn(Altar);
	}

	if (AMythLoreTablet* Fresco = BeginSpawn<AMythLoreTablet>(World, FVector(4050.f, 600.f, 0.f), 180.f))
	{
		Fresco->PersistentId = TEXT("Sanctuary_Fresco_Chthonians");
		Fresco->ObjectName = LOCTEXT("FrescoName", "Фреска");
		Fresco->ActionText = LOCTEXT("FrescoAction", "Рассмотреть");
		Fresco->CodexEntry = MakeEntry(TEXT("Codex_Chthonians"),
			LOCTEXT("ChthTitle", "Хтонийцы"),
			LOCTEXT("ChthBody", "На фреске боги всех народов держат щиты над трещиной в земле. Под трещиной — безликие фигуры без глаз. Подпись стёрта, уцелело одно слово: «старше»."));
		FinishSpawn(Fresco);
	}

	if (AMythTreasury* Treasury = BeginSpawn<AMythTreasury>(World, FVector(0.f, 2750.f, 0.f), -90.f))
	{
		Treasury->PersistentId = TEXT("Sanctuary_Treasury_Vault");
		Treasury->ObjectiveEvent = AMythGameMode::EventSecretFound;
		Treasury->IchorReward = 150;
		FinishSpawn(Treasury);
	}

	if (AMythLoreTablet* Tablet = BeginSpawn<AMythLoreTablet>(World, FVector(320.f, 2850.f, 0.f), -90.f))
	{
		Tablet->PersistentId = TEXT("Sanctuary_Tablet_Seal");
		Tablet->CodexEntry = MakeEntry(TEXT("Codex_BronzeSeals"),
			LOCTEXT("SealTitle", "Бронзовые печати"),
			LOCTEXT("SealBody", "Гильдия запечатывает свои тайники бронзой, отлитой на ихоре: ни один лом её не возьмёт. Только жар, достойный кузнечного горна богов."));
		FinishSpawn(Tablet);
	}
}

void AMythArenaBuilder::ScatterRocks()
{
	const TCHAR* Names[] = { TEXT("SM_Rock1"), TEXT("SM_Rock2"), TEXT("SM_Rock3"), TEXT("SM_Rock4") };
	if (!MythVisuals::ArtMesh(Names[0]))
	{
		return;
	}
	// One instanced batch per (mesh, surface, tint): ~90 rocks in a handful of draw calls.
	AMythDressingActor* Rocks = MythDressing::SpawnArea(GetWorld(), FVector::ZeroVector);
	if (!Rocks)
	{
		return;
	}
	FRandomStream Random(1977);
	const FLinearColor RockColor(0.3f, 0.28f, 0.25f);
	const float Tints[] = { 0.8f, 0.95f, 1.1f };
	// Rubble heaped against the inside of the walls (cover and silhouette breakup).
	for (int32 Index = 0; Index < 26; ++Index)
	{
		const bool bLongSide = Index % 2 == 0;
		const float T = Random.FRandRange(-1.f, 1.f);
		const float Side = Random.FRand() < 0.5f ? -1.f : 1.f;
		const FVector Location = bLongSide
			? FVector(T * 4200.f, Side * Random.FRandRange(2780.f, 2920.f), 0.f)
			: FVector(Side * Random.FRandRange(4300.f, 4420.f), T * 2700.f, 0.f);
		if (FMath::Abs(Location.Y) < 400.f && FMath::Abs(Location.X) > 4000.f)
		{
			continue; // keep the road ends clear
		}
		const float S = Random.FRandRange(0.8f, 2.2f);
		const FVector Scale(S, S, S * Random.FRandRange(0.6f, 1.1f));
		const FRotator Rotation(0.f, Random.FRandRange(0.f, 360.f), 0.f);
		UStaticMesh* Mesh = MythVisuals::ArtMesh(Names[Random.RandRange(0, 3)]);
		const FLinearColor Tint = RockColor * Tints[Random.RandRange(0, 2)];
		Rocks->AddInstance(Mesh, FTransform(Rotation, Location - FVector(0.f, 0.f, 10.f), Scale), true, VarySurface(EMythSurface::Rock, Location, Scale * 100.f), Tint, true, 15000.f, true);
	}
	// Crags along the gorge outside the walls.
	for (int32 Index = 0; Index < 60; ++Index)
	{
		const float Angle = Random.FRandRange(0.f, 2.f * PI);
		const float Radius = Random.FRandRange(1.f, 1.35f);
		const FVector Location(FMath::Cos(Angle) * 5600.f * Radius, FMath::Sin(Angle) * 4100.f * Radius, Random.FRandRange(-900.f, -100.f));
		const float S = Random.FRandRange(4.f, 12.f);
		const FVector Scale(S, S, S * Random.FRandRange(0.8f, 2.f));
		const FRotator Rotation(Random.FRandRange(-10.f, 10.f), Random.FRandRange(0.f, 360.f), 0.f);
		UStaticMesh* Mesh = MythVisuals::ArtMesh(Names[Random.RandRange(0, 3)]);
		const FLinearColor Tint = RockColor * Tints[Random.RandRange(0, 2)] * 0.9f;
		Rocks->AddInstance(Mesh, FTransform(Rotation, Location, Scale), true, VarySurface(EMythSurface::Rock, Location, FVector(900.f)), Tint, false, 40000.f, true);
	}
}

void AMythArenaBuilder::SpawnBreakable(uint8 InKind, const FVector& Location, float Yaw, float InHeight, bool bIchor)
{
	if (AMythBreakable* Prop = BeginSpawn<AMythBreakable>(GetWorld(), Location, Yaw))
	{
		Prop->Kind = static_cast<EMythBreakableKind>(InKind);
		if (InHeight > 0.f)
		{
			Prop->Height = InHeight;
		}
		Prop->bContainsIchor = bIchor;
		FinishSpawn(Prop);
	}
}

AMythBreakable* AMythArenaBuilder::SpawnBreakableEx(uint8 InKind, const FVector& Location, float Yaw, float InHeight, float InWidth, int32 InSeed, const FLinearColor& InTint, uint8 InWallSurface, int32 InCount)
{
	AMythBreakable* Prop = BeginSpawn<AMythBreakable>(GetWorld(), Location, Yaw);
	if (!Prop)
	{
		return nullptr;
	}
	Prop->Kind = static_cast<EMythBreakableKind>(InKind);
	if (InHeight > 0.f)
	{
		Prop->Height = InHeight;
	}
	if (InWidth > 0.f)
	{
		Prop->Width = InWidth;
	}
	Prop->Seed = InSeed;
	Prop->Count = InCount;
	Prop->WallSurface = InWallSurface;
	// Braziers take the tint as their fire colour; everything else as its stone tint.
	if (Prop->Kind == EMythBreakableKind::Brazier)
	{
		if (!InTint.Equals(FLinearColor::Black))
		{
			Prop->FireColor = InTint;
		}
	}
	else
	{
		Prop->Tint = InTint;
	}
	FinishSpawn(Prop);
	return Prop;
}

void AMythArenaBuilder::SpawnGrass(const FVector& Center, const FVector2D& HalfExtent)
{
	if (AMythGrassField* Field = BeginSpawn<AMythGrassField>(GetWorld(), Center, 0.f))
	{
		Field->HalfExtent = HalfExtent;
		FinishSpawn(Field);
	}
}

void AMythArenaBuilder::SpawnIchorPool(const FVector& Location, float InRadius)
{
	if (AMythIchorPool* Pool = BeginSpawn<AMythIchorPool>(GetWorld(), Location, 0.f))
	{
		Pool->Radius = InRadius;
		FinishSpawn(Pool);
	}
}

void AMythArenaBuilder::SpawnLivingWorld()
{
	UWorld* World = GetWorld();

	// Day/night, clouds, weather and wind drive the lights spawned in BuildLighting.
	if (AMythEnvironmentDirector* Director = BeginSpawn<AMythEnvironmentDirector>(World, FVector::ZeroVector, 0.f))
	{
		FinishSpawn(Director);
		Director->Initialize(SunActor.Get(), SkyActor.Get(), FogActor.Get());
	}

	// Dry grass meadows on both sides of the road: Forge Heat or an ichor blast
	// sets them alight and the wind carries the fire toward the enemies (or you).
	SpawnGrass(FVector(-2450.f, 1550.f, 0.f), FVector2D(950.f, 1150.f));
	SpawnGrass(FVector(-2450.f, -1550.f, 0.f), FVector2D(950.f, 1150.f));
	SpawnGrass(FVector(1350.f, 850.f, 0.f), FVector2D(450.f, 380.f));
	SpawnGrass(FVector(1350.f, -900.f, 0.f), FVector2D(450.f, 380.f));
	SpawnGrass(FVector(-1100.f, 2050.f, 0.f), FVector2D(550.f, 380.f));

	// Spilled ichor: shoot an explosive bolt (or burn it) when enemies stand close.
	SpawnIchorPool(FVector(-1650.f, 950.f, 2.f), 170.f);
	SpawnIchorPool(FVector(-700.f, -150.f, 2.f), 150.f);
	SpawnIchorPool(FVector(1350.f, -450.f, 2.f), 190.f);
	SpawnIchorPool(FVector(2900.f, 0.f, 2.f), 200.f);
	SpawnIchorPool(FVector(400.f, 1700.f, 242.f), 120.f);
}

// ---------------------------------------------------------------------------
// Set dressing
// ---------------------------------------------------------------------------

void AMythArenaBuilder::DressSanctuary()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	FRandomStream Random(8191);
	const FLinearColor WallStone(0.42f, 0.39f, 0.35f);
	const FLinearColor RockGrey(0.30f, 0.28f, 0.25f);

	// --- New breakables (placed first: the scatter keeps clear of them) ---
	const uint8 Statue = static_cast<uint8>(EMythBreakableKind::Statue);
	const uint8 WallSection = static_cast<uint8>(EMythBreakableKind::WallSection);
	const uint8 Barricade = static_cast<uint8>(EMythBreakableKind::Barricade);
	const uint8 Brazier = static_cast<uint8>(EMythBreakableKind::Brazier);
	const uint8 Urns = static_cast<uint8>(EMythBreakableKind::UrnCluster);
	// Marble statues of the smith-god's servants between the north columns and behind the altar.
	SpawnBreakableEx(Statue, FVector(3230.f, 1020.f, 0.f), -90.f, 300.f, 0.f, 1, MythPalette::Marble);
	SpawnBreakableEx(Statue, FVector(3650.f, 1020.f, 0.f), -90.f, 300.f, 0.f, 2, MythPalette::Marble * 0.95f);
	SpawnBreakableEx(Statue, FVector(4030.f, 300.f, 0.f), 180.f, 260.f, 0.f, 3, MythPalette::Marble);
	SpawnBreakableEx(Statue, FVector(4030.f, -300.f, 0.f), 180.f, 260.f, 0.f, 5, MythPalette::Marble * 0.92f);
	// Ruined walls before the portico: cover that explosions and dash rams take apart block by block.
	SpawnBreakableEx(WallSection, FVector(950.f, 520.f, 0.f), 0.f, 190.f, 420.f, 11, WallStone);
	SpawnBreakableEx(WallSection, FVector(950.f, -600.f, 0.f), 0.f, 160.f, 380.f, 12, WallStone * 0.95f);
	// Guild barricades in the dry meadows: fire spreads from the grass into the planks.
	SpawnBreakableEx(Barricade, FVector(-2300.f, 900.f, 0.f), 15.f, 0.f, 300.f, 21, FLinearColor::Black);
	SpawnBreakableEx(Barricade, FVector(-2350.f, -950.f, 0.f), -15.f, 0.f, 300.f, 22, FLinearColor::Black);
	// Braziers flanking the temple door (knock one over to set the floor alight).
	SpawnBreakableEx(Brazier, FVector(2030.f, 500.f, 0.f), 0.f, 0.f, 0.f, 31, MythPalette::Ember);
	SpawnBreakableEx(Brazier, FVector(2030.f, -500.f, 0.f), 0.f, 0.f, 0.f, 32, MythPalette::Ember);
	// Clay urns in the temple corner and in the sealed vault.
	SpawnBreakableEx(Urns, FVector(2400.f, 1000.f, 0.f), 0.f, 0.f, 0.f, 41, FLinearColor::Black, 255, 5);
	SpawnBreakableEx(Urns, FVector(-330.f, 2850.f, 0.f), 0.f, 0.f, 0.f, 42, FLinearColor::Black, 255, 3);

	// --- Exclusions: road, spawn, gates, structures, interactables, encounters ---
	FMythScatterSet Set = MythDressing::SanctuaryGround();
	Set.ExcludeSegment(FVector2D(-4600.f, 0.f), FVector2D(4300.f, 0.f), 330.f)   // paved road (and spike plates)
		.ExcludeCircle(FVector2D(-3800.f, 0.f), 600.f)                            // player spawn
		.ExcludeCircle(FVector2D(-700.f, 0.f), 1250.f)                            // courtyard ring
		.ExcludeBox(FVector2D(75.f, 1700.f), FVector2D(725.f, 450.f))             // north platform + stairs
		.ExcludeBox(FVector2D(75.f, -1700.f), FVector2D(725.f, 450.f))            // south platform + stairs
		.ExcludeBox(FVector2D(2925.f, 0.f), FVector2D(1375.f, 1350.f))            // temple and portico
		.ExcludeBox(FVector2D(0.f, 2675.f), FVector2D(600.f, 450.f))              // bronze vault
		.ExcludeCircle(FVector2D(-3700.f, 1900.f), 650.f)                         // gates of the Weave
		.ExcludeCircle(FVector2D(-3700.f, -1900.f), 650.f)
		.ExcludeBox(FVector2D(-4100.f, 2550.f), FVector2D(400.f, 450.f))          // warden's hut
		.ExcludeBox(FVector2D(-800.f, -2550.f), FVector2D(400.f, 550.f))          // Guild store + weight plate
		.ExcludeCircle(FVector2D(1450.f, -1900.f), 650.f)                         // fallen pediment (below)
		.ExcludeSegment(FVector2D(-1653.f, 550.f), FVector2D(-2100.f, 810.f), 220.f); // toppled drums (below)
	const FVector2D Points[] = {
		// interactables, documents, chests, props of the set pieces
		{ -3500.f, 700.f }, { -3450.f, -700.f }, { -1500.f, -900.f }, { -3300.f, 430.f }, { -4440.f, -950.f }, { -4315.f, -380.f },
		{ -4150.f, -680.f }, { -3850.f, -1220.f }, { -3250.f, -1150.f }, { -3900.f, -520.f }, { -3420.f, 860.f }, { -2300.f, -430.f },
		{ -2210.f, -585.f }, { -1600.f, -300.f }, { 1450.f, 150.f }, { 1250.f, -650.f }, { 1900.f, 900.f }, { -50.f, 1140.f },
		{ 620.f, 1520.f }, { 0.f, -1950.f }, { 2000.f, 2700.f }, { -2900.f, -2650.f }, { 2450.f, -950.f },
		// ichor pools
		{ -1650.f, 950.f }, { 1350.f, -450.f }, { 400.f, 1700.f },
		// enemy spawns and ambush points outside the temple
		{ -1300.f, 350.f }, { -650.f, -700.f }, { -500.f, 150.f }, { 1700.f, 0.f }, { 1500.f, 600.f }, { 1650.f, -400.f },
		{ 1300.f, 1900.f }, { 1600.f, 900.f }, { 1700.f, -600.f },
		// new breakables
		{ 950.f, 520.f }, { 950.f, -600.f }, { -2300.f, 900.f }, { -2350.f, -950.f } };
	for (const FVector2D& Point : Points)
	{
		Set.ExcludeCircle(Point, 330.f);
	}

	// --- Scatter: rocks, gravel, shrubs, dead wood (one instanced batch per mesh) ---
	const FBox2D Plateau(FVector2D(-4450.f, -2950.f), FVector2D(4450.f, 2950.f));
	AMythDressingActor* Dressing = MythDressing::Scatter(World, Plateau, 0.f, Random, Set);
	if (!Dressing)
	{
		return;
	}

	// --- Ruins: rubble at the broken columns, drums of a toppled column, a fallen pediment, loose road slabs ---
	const FVector Courtyard(-700.f, 0.f, 0.f);
	for (int32 Index = 0; Index < 12; ++Index)
	{
		if (Index % 3 == 0)
		{
			continue; // intact (breakable) columns
		}
		const float Angle = Index * (2.f * PI / 12.f) + 0.12f;
		const FVector Base = Courtyard + FVector(FMath::Cos(Angle) * 1180.f, FMath::Sin(Angle) * 1180.f, 0.f);
		MythDressing::AddRubblePile(Dressing, Base, 170.f, 8, Random, EMythSurface::Marble, MythPalette::Marble * 0.9f, false);
	}
	MythDressing::AddToppledDrums(Dressing, FVector(-1653.f, 550.f, 0.f), 150.f, 55.f, 3, Random, MythPalette::Marble * 0.95f);
	MythDressing::AddPedimentPieces(Dressing, FVector(1450.f, -1900.f, 0.f), 0.f, Random, MythPalette::Marble * 0.9f);
	MythDressing::AddSlabs(Dressing, FVector(-4100.f, 0.f, 0.f), FVector(-2300.f, 0.f, 0.f), 300.f, 26, Random, EMythSurface::Paving, MythPalette::MarbleDark);
	MythDressing::AddSlabs(Dressing, FVector(-1700.f, 0.f, 0.f), FVector(1600.f, 0.f, 0.f), 300.f, 40, Random, EMythSurface::Cobble, MythPalette::MarbleDark);
	// Rubble where the perimeter wall crumbled.
	MythDressing::AddRubblePile(Dressing, FVector(2600.f, 2850.f, 0.f), 260.f, 12, Random, EMythSurface::Stone, WallStone);
	MythDressing::AddRubblePile(Dressing, FVector(-2200.f, -2850.f, 0.f), 260.f, 12, Random, EMythSurface::Stone, WallStone);
	MythDressing::AddRubblePile(Dressing, FVector(4350.f, -2300.f, 0.f), 240.f, 10, Random, EMythSurface::Moss, WallStone);

	// --- Ground patches: gravel by the walls, sand drifts ---
	AddGroundPatch(FVector(-3000.f, 2600.f, 0.f), FVector2D(900.f, 500.f), 10.f, EMythSurface::Gravel, RockGrey * 1.3f);
	AddGroundPatch(FVector(2500.f, -2600.f, 0.f), FVector2D(1000.f, 450.f), -5.f, EMythSurface::Gravel, RockGrey * 1.3f);
	AddGroundPatch(FVector(4100.f, 1900.f, 0.f), FVector2D(500.f, 900.f), 0.f, EMythSurface::Gravel, RockGrey * 1.2f);
	AddGroundPatch(FVector(1200.f, 2500.f, 0.f), FVector2D(800.f, 500.f), 25.f, EMythSurface::Sand, FLinearColor(0.55f, 0.47f, 0.34f));
	AddGroundPatch(FVector(3300.f, -2300.f, 0.f), FVector2D(1000.f, 500.f), -15.f, EMythSurface::Sand, FLinearColor(0.55f, 0.47f, 0.34f));

	// --- Decals: dirt, road cracks, moss at the wall feet, ichor stains, scorch ---
	MythDressing::SprinkleDecals(World, EMythDecal::Dirt, Plateau, 0.f, 45, FVector2D(150.f, 420.f), Random, &Set);
	MythDressing::SprinkleDecals(World, EMythDecal::Cracks, FBox2D(FVector2D(-4000.f, -230.f), FVector2D(1600.f, 230.f)), 0.f, 18, FVector2D(120.f, 260.f), Random);
	MythDressing::SprinkleDecals(World, EMythDecal::Cracks, FBox2D(FVector2D(2350.f, -1050.f), FVector2D(4050.f, 1050.f)), 0.f, 10, FVector2D(120.f, 240.f), Random);
	MythDressing::DecalsAlongWall(World, EMythDecal::Moss, FVector(-4400.f, 3000.f, 0.f), FVector(4400.f, 3000.f, 0.f), FVector(0.f, -1.f, 0.f), 700.f, 170.f, Random);
	MythDressing::DecalsAlongWall(World, EMythDecal::Moss, FVector(-4400.f, -3000.f, 0.f), FVector(4400.f, -3000.f, 0.f), FVector(0.f, 1.f, 0.f), 700.f, 170.f, Random);
	MythDressing::DecalsAlongWall(World, EMythDecal::Dirt, FVector(-4500.f, -2900.f, 0.f), FVector(-4500.f, 2900.f, 0.f), FVector(1.f, 0.f, 0.f), 750.f, 140.f, Random);
	MythDressing::DecalsAlongWall(World, EMythDecal::Dirt, FVector(4500.f, -2900.f, 0.f), FVector(4500.f, 2900.f, 0.f), FVector(-1.f, 0.f, 0.f), 750.f, 140.f, Random);
	MythDressing::DecalsAround(World, EMythDecal::IchorStain, FVector(3000.f, 250.f, 0.f), 320.f, 3, FVector2D(120.f, 220.f), Random);
	MythDressing::DecalsAround(World, EMythDecal::IchorStain, FVector(3150.f, -300.f, 0.f), 260.f, 2, FVector2D(120.f, 200.f), Random);
	MythDressing::DecalsAround(World, EMythDecal::Scorch, FVector(2030.f, 500.f, 0.f), 110.f, 2, FVector2D(110.f, 180.f), Random);
	MythDressing::DecalsAround(World, EMythDecal::Scorch, FVector(2030.f, -500.f, 0.f), 110.f, 2, FVector2D(110.f, 180.f), Random);
	MythDressing::DecalsAround(World, EMythDecal::Blood, FVector(-800.f, -2350.f, 0.f), 200.f, 2, FVector2D(80.f, 140.f), Random);

	UE_LOG(LogTemp, Log, TEXT("MythArenaBuilder: sanctuary dressing %d instances (%d big rocks)."), Dressing->GetInstanceCount(), Dressing->BigRocks);
}

void AMythArenaBuilder::SpawnEnemy(EMythEnemyRole InRole, const FVector& Location, float Yaw)
{
	MythBestiary::SpawnEnemy(GetWorld(), InRole, FTransform(FRotator(0.f, Yaw, 0.f), Location), false);
}

void AMythArenaBuilder::SpawnEnemies()
{
	// Courtyard: ichor-mutated workers wandering among the columns.
	SpawnEnemy(EMythEnemyRole::Chaser, FVector(-1300.f, 350.f, 110.f), 180.f);
	SpawnEnemy(EMythEnemyRole::Chaser, FVector(-650.f, -700.f, 110.f), 160.f);  // clear of the amphorae at (-950,-420)/(-880,-470)
	SpawnEnemy(EMythEnemyRole::Chaser, FVector(-500.f, 150.f, 110.f), 200.f);
	// Guild sentinels on the platforms.
	SpawnEnemy(EMythEnemyRole::Shooter, FVector(450.f, 1700.f, 360.f), 200.f);
	SpawnEnemy(EMythEnemyRole::Shooter, FVector(450.f, -1700.f, 360.f), 160.f);
	// A blind guardian before the temple: sneak, or flank to hit its back.
	SpawnEnemy(EMythEnemyRole::Tank, FVector(1700.f, 0.f, 140.f), 180.f);
	SpawnEnemy(EMythEnemyRole::Chaser, FVector(1500.f, 600.f, 110.f), 180.f);
	// Guests from the other pantheons, drawn by the ichor.
	SpawnEnemy(EMythEnemyRole::Flyer, FVector(-200.f, -1200.f, 500.f), 150.f);    // harpy over the south meadow
	SpawnEnemy(EMythEnemyRole::Flyer, FVector(600.f, 1100.f, 500.f), 210.f);      // and one over the north platform
	SpawnEnemy(EMythEnemyRole::Caster, FVector(450.f, -1550.f, 360.f), 170.f);    // scarab priest beside the south sentinel
	SpawnEnemy(EMythEnemyRole::Shieldbearer, FVector(1650.f, -400.f, 110.f), 180.f); // draugr guarding the portico
	SpawnEnemy(EMythEnemyRole::Summoner, FVector(1300.f, 1900.f, 110.f), 220.f);  // navka witch at the edge of the grass

	// Ambush: when the altar is touched, Chthonians break out of the temple floor.
	AMythEncounter* Ambush = GetWorld()->SpawnActorDeferred<AMythEncounter>(AMythEncounter::StaticClass(), FTransform::Identity, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Ambush)
	{
		Ambush->ActivationEvent = AMythGameMode::EventAltarActivated;
		Ambush->SpawnInterval = 0.45f;
		auto AddSpawn = [Ambush](EMythEnemyRole InRole, const FVector& Location, float Yaw)
		{
			FMythEncounterSpawn Spawn;
			Spawn.Role = InRole;
			Spawn.Transform = FTransform(FRotator(0.f, Yaw, 0.f), Location);
			Ambush->Spawns.Add(Spawn);
		};
		AddSpawn(EMythEnemyRole::Chaser, FVector(2700.f, 800.f, 110.f), 0.f);
		AddSpawn(EMythEnemyRole::Chaser, FVector(2700.f, -800.f, 110.f), 0.f);
		AddSpawn(EMythEnemyRole::Tank, FVector(1700.f, -600.f, 140.f), 0.f);
		AddSpawn(EMythEnemyRole::Chaser, FVector(3900.f, 800.f, 110.f), 180.f);
		AddSpawn(EMythEnemyRole::Shooter, FVector(3900.f, -800.f, 120.f), 180.f);
		AddSpawn(EMythEnemyRole::Chaser, FVector(1600.f, 900.f, 110.f), 0.f);
		AddSpawn(EMythEnemyRole::Shieldbearer, FVector(2600.f, 0.f, 110.f), 0.f);
		AddSpawn(EMythEnemyRole::Flyer, FVector(3200.f, 900.f, 450.f), 180.f);
		Ambush->FinishSpawning(FTransform::Identity);
	}

	// Boss: once the ambush is beaten, a portal in the temple opens onto the Cedar Gates,
	// a walled arena far south of the sanctuary where Ushumgal waits.
	AMythBossArena* BossArena = GetWorld()->SpawnActorDeferred<AMythBossArena>(AMythBossArena::StaticClass(), FTransform(FVector(0.f, -12000.f, 0.f)), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (BossArena)
	{
		BossArena->ActivationEvent = AMythGameMode::EventAltarActivated;
		BossArena->bRequireAreaCleared = true;
		BossArena->EntryPortalLocation = FVector(3950.f, -950.f, 0.f); // temple, between the south columns and the wall
		BossArena->EntryPortalYaw = 90.f;
		BossArena->ReturnLocation = FVector(3300.f, -500.f, 120.f);
		BossArena->FinishSpawning(FTransform(FVector(0.f, -12000.f, 0.f)));
	}
}

#undef LOCTEXT_NAMESPACE
