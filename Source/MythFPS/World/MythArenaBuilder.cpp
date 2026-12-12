#include "World/MythArenaBuilder.h"
#include "World/MythWorldObjects.h"
#include "World/MythMeltableSeal.h"
#include "World/MythBreakable.h"
#include "World/MythGrassField.h"
#include "World/MythIchorPool.h"
#include "World/MythEnvironmentDirector.h"
#include "AI/MythEnemy.h"
#include "AI/MythEncounter.h"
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
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"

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
	SpawnInteractables();
	SpawnLivingWorld();
	SpawnEnemies();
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
	if (CurrentSurface == EMythSurface::Plain || Color.GetLuminance() > 1.f)
	{
		MythVisuals::Tint(Component, Color);
	}
	else
	{
		MythVisuals::Paint(Component, CurrentSurface, Color);
	}
	GeneratedMeshes.Add(Component);
	return Component;
}

UStaticMeshComponent* AMythArenaBuilder::AddBlock(const FVector& Center, const FVector& SizeCm, const FLinearColor& Color, const FRotator& Rotation)
{
	return AddShape(MythVisuals::Cube(), Center, SizeCm, Color, Rotation);
}

UStaticMeshComponent* AMythArenaBuilder::AddColumn(const FVector& Base, float Radius, float Height, const FLinearColor& Color)
{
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
			SkyLight->RecaptureSky();
		}
	}

	AExponentialHeightFog* Fog = World->SpawnActor<AExponentialHeightFog>(FVector(0.f, 0.f, -200.f), FRotator::ZeroRotator, Params);
	FogActor = Fog;
	if (Fog)
	{
		if (UExponentialHeightFogComponent* FogComponent = Fog->GetComponent())
		{
			FogComponent->SetFogDensity(0.012f);
			FogComponent->SetFogHeightFalloff(0.15f);
			FogComponent->SetVolumetricFog(true);
		}
	}
}

void AMythArenaBuilder::BuildGround()
{
	// Cliff-top plateau with a perimeter of ruined walls.
	CurrentSurface = EMythSurface::Stone;
	AddBlock(FVector(0.f, 0.f, -50.f), FVector(9200.f, 6200.f, 100.f), FLinearColor(0.3f, 0.28f, 0.25f));
	// Paved road from the spawn to the temple.
	CurrentSurface = EMythSurface::Marble;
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
		AddBlock(FVector(X, 3000.f, 600.f + Height * 0.5f), FVector(260.f, 160.f, Height), Wall * 0.9f);
		AddBlock(FVector(X + 300.f, -3000.f, 600.f + Height * 0.5f), FVector(260.f, 160.f, Height), Wall * 0.9f);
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
	AddShape(MythVisuals::Cylinder(), Center + FVector(250.f, 520.f, 55.f), FVector(110.f, 110.f, 260.f), MythPalette::Marble, FRotator(90.f, 20.f, 0.f));
	AddShape(MythVisuals::Cylinder(), Center + FVector(-420.f, -450.f, 55.f), FVector(110.f, 110.f, 200.f), MythPalette::Marble, FRotator(90.f, -40.f, 0.f));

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
	// Broken architrave on top of the portico.
	AddBlock(FVector(MinX - 300.f, -350.f, 620.f), FVector(160.f, 1500.f, 70.f), MythPalette::Marble, FRotator(0.f, 0.f, 3.f));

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
	CurrentSurface = EMythSurface::Basalt;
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

void AMythArenaBuilder::SpawnEnemy(EMythEnemyRole InRole, const FVector& Location, float Yaw)
{
	const FTransform Transform(FRotator(0.f, Yaw, 0.f), Location);
	AMythEnemy* Enemy = GetWorld()->SpawnActorDeferred<AMythEnemy>(AMythEnemy::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (Enemy)
	{
		Enemy->EnemyRole = InRole;
		Enemy->FinishSpawning(Transform);
	}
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
		Ambush->FinishSpawning(FTransform::Identity);
	}
}

#undef LOCTEXT_NAMESPACE
