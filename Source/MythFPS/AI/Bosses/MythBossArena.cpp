#include "AI/Bosses/MythBossArena.h"
#include "Core/MythTypes.h"
#include "AI/Bosses/MythBoss.h"
#include "AI/Bosses/MythBoss_Ushumgal.h"
#include "AI/MythEnemyAIController.h"
#include "Combat/MythHealthComponent.h"
#include "Core/MythFx.h"
#include "Core/MythGameMode.h"
#include "Core/MythVisuals.h"
#include "World/Dressing/MythDressing.h"
#include "World/Ambient/MythLifeDressing.h"
#include "Progression/MythProgressionSubsystem.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"

#define LOCTEXT_NAMESPACE "MythBossArena"

const FName AMythBossArena::EventBossDefeated(TEXT("BossDefeated"));

namespace
{
	constexpr int32 PortalStones = 14;
	const FLinearColor CedarGold(1.0f, 0.7f, 0.3f);
}

// ---------------------------------------------------------------------------
// Portal
// ---------------------------------------------------------------------------

AMythBossPortal::AMythBossPortal()
{
	PrimaryActorTick.bCanEverTick = true;

	Trigger = CreateDefaultSubobject<UBoxComponent>(TEXT("Trigger"));
	Trigger->SetBoxExtent(FVector(60.f, 160.f, 200.f));
	Trigger->SetCollisionProfileName(TEXT("Trigger"));
	// The engine Trigger profile leaves custom channels at their default (Block): without this,
	// the invisible volume stops shots and bolts (it hid a Necropolis rune stone).
	Trigger->SetCollisionResponseToChannel(ECC_MythWeapon, ECR_Ignore);
	Trigger->SetCollisionResponseToChannel(ECC_MythProjectile, ECR_Ignore);
	RootComponent = Trigger;

	// An upright ring of stones around a shimmering veil.
	for (int32 Index = 0; Index < PortalStones; ++Index)
	{
		UStaticMeshComponent* Stone = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Stone%d"), Index));
		Stone->SetupAttachment(Trigger);
		Stone->SetStaticMesh(MythVisuals::Cube());
		const float Angle = 2.f * PI * Index / PortalStones;
		Stone->SetRelativeLocation(FVector(0.f, FMath::Cos(Angle) * 180.f, FMath::Sin(Angle) * 200.f + 20.f));
		Stone->SetRelativeRotation(FRotator(0.f, 0.f, -FMath::RadiansToDegrees(Angle)));
		Stone->SetRelativeScale3D(FVector(0.5f, 0.4f, 0.7f));
		Stone->SetCollisionEnabled(ECollisionEnabled::NoCollision); // walk-through: the trigger does the work
		Stones.Add(Stone);
	}
	Veil = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Veil"));
	Veil->SetupAttachment(Trigger);
	Veil->SetStaticMesh(MythVisuals::Cylinder());
	Veil->SetRelativeLocation(FVector(0.f, 0.f, 20.f));
	Veil->SetRelativeRotation(FRotator(90.f, 0.f, 0.f)); // disk facing the portal's forward axis
	Veil->SetRelativeScale3D(FVector(3.8f, 3.4f, 0.04f));
	Veil->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Veil->SetCastShadow(false);
	Veil->SetVisibility(false);

	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Trigger);
	Light->SetRelativeLocation(FVector(80.f, 0.f, 20.f));
	Light->SetIntensity(0.f);
	Light->SetAttenuationRadius(900.f);
	Light->SetLightColor(CedarGold);
	Light->SetCastShadows(false);
}

void AMythBossPortal::BeginPlay()
{
	Super::BeginPlay();
	Trigger->OnComponentBeginOverlap.AddDynamic(this, &AMythBossPortal::HandleOverlap);
	for (UStaticMeshComponent* Stone : Stones)
	{
		MythVisuals::Paint(Stone, EMythSurface::Basalt, MythPalette::Basalt * 2.f);
	}
	MythVisuals::Tint(Veil, CedarGold * 3.f);
}

void AMythBossPortal::SetActive(bool bInActive)
{
	bActive = bInActive;
	Veil->SetVisibility(bActive);
	Light->SetIntensity(bActive ? 20000.f : 0.f);
	if (bActive)
	{
		AMythBurst::Spawn(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, 20.f), CedarGold, 260.f, 0.6f, 40000.f);
	}
}

void AMythBossPortal::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bActive)
	{
		const float Time = GetWorld()->GetTimeSeconds();
		Light->SetIntensity(16000.f + 6000.f * FMath::Sin(Time * 3.f));
		Veil->AddLocalRotation(FRotator(0.f, DeltaSeconds * 40.f, 0.f));
	}
}

void AMythBossPortal::HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	APawn* PlayerPawn = Cast<APawn>(OtherActor);
	const float Now = GetWorld()->GetTimeSeconds();
	if (!bActive || !PlayerPawn || !PlayerPawn->IsPlayerControlled() || Now - LastUseTime < 1.5f)
	{
		return;
	}
	LastUseTime = Now;
	AMythBurst::Spawn(GetWorld(), PlayerPawn->GetActorLocation(), CedarGold, 200.f, 0.4f, 30000.f);
	PlayerPawn->TeleportTo(Destination, DestinationRotation);
	if (AController* Controller = PlayerPawn->GetController())
	{
		Controller->SetControlRotation(DestinationRotation);
	}
	AMythBurst::Spawn(GetWorld(), Destination, CedarGold, 200.f, 0.4f, 30000.f);
	OnUsed.Broadcast(PlayerPawn);
}

// ---------------------------------------------------------------------------
// Arena
// ---------------------------------------------------------------------------

AMythBossArena::AMythBossArena()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static); // the arena geometry is static
	RootComponent = Root;
	BossClass = AMythBoss_Ushumgal::StaticClass();
}

void AMythBossArena::BeginPlay()
{
	Super::BeginPlay();
	Build();

	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector Center = GetActorLocation();
	const FVector Arrival = Center + FVector(-ArenaRadius * 0.75f, 0.f, 120.f);

	// The way in: in the level, carrying the heroine to the west edge of the arena.
	EntryPortal = GetWorld()->SpawnActor<AMythBossPortal>(AMythBossPortal::StaticClass(), FTransform(FRotator(0.f, EntryPortalYaw, 0.f), EntryPortalLocation + FVector(0.f, 0.f, 200.f)), Params);
	if (EntryPortal)
	{
		EntryPortal->SetDestination(Arrival, FRotator::ZeroRotator);
		EntryPortal->OnUsed.AddUObject(this, &AMythBossArena::HandleEntered);
	}
	// The way back: in the middle of the arena, lit after victory.
	ExitPortal = GetWorld()->SpawnActor<AMythBossPortal>(AMythBossPortal::StaticClass(), FTransform(FRotator::ZeroRotator, Center + FVector(ArenaRadius * 0.6f, 0.f, 200.f)), Params);
	if (ExitPortal)
	{
		const FVector Back = ReturnLocation.IsNearlyZero() ? EntryPortalLocation + FRotator(0.f, EntryPortalYaw, 0.f).RotateVector(FVector(300.f, 0.f, 120.f)) : ReturnLocation;
		ExitPortal->SetDestination(Back, FRotator(0.f, EntryPortalYaw + 180.f, 0.f));
	}
	SetState(EMythBossArenaState::Dormant);
}

UStaticMeshComponent* AMythBossArena::AddPart(UStaticMesh* Mesh, const FVector& LocalCenter, const FVector& SizeCm, const FRotator& Rotation, EMythSurface Surface, const FLinearColor& Color, bool bCollision)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
	Part->SetMobility(EComponentMobility::Static);
	Part->SetStaticMesh(Mesh);
	Part->SetupAttachment(Root);
	Part->SetRelativeTransform(FTransform(Rotation, LocalCenter, SizeCm / 100.f));
	Part->SetCollisionProfileName(bCollision ? TEXT("BlockAll") : TEXT("NoCollision"));
	Part->RegisterComponent();
	AddInstanceComponent(Part);
	if (Surface == EMythSurface::Glow)
	{
		MythVisuals::Tint(Part, Color);
		Part->SetCastShadow(false);
	}
	else
	{
		MythVisuals::Paint(Part, Surface, Color);
	}
	Parts.Add(Part);
	return Part;
}

void AMythBossArena::Build()
{
	UStaticMesh* Cube = MythVisuals::Cube();
	UStaticMesh* Cylinder = MythVisuals::Cylinder();
	UStaticMesh* Cone = MythVisuals::Cone();
	const float R = ArenaRadius;

	// "Кедровые врата": a sunken court of the cedar forest, paved in baked brick,
	// ringed by a brick wall with glazed lapis bands, cedar trunks as cover.
	// Pale sandstone flags under the walls, light marble in the fighting ring (both still read as
	// stone in the wall shadow; the old cobble and dark paving went almost black there).
	AddPart(Cylinder, FVector(0.f, 0.f, -50.f), FVector(R * 2.f + 600.f, R * 2.f + 600.f, 100.f), FRotator::ZeroRotator, EMythSurface::Sandstone, FLinearColor(0.98f, 0.84f, 0.64f));
	UStaticMeshComponent* Ring = AddPart(Cylinder, FVector(0.f, 0.f, 0.f), FVector(R * 1.6f, R * 1.6f, 2.f), FRotator::ZeroRotator, EMythSurface::Marble, FLinearColor(0.93f, 0.88f, 0.78f), false);
	Ring->SetCastShadow(false);
	// Low central dais (two shallow steps, 3 and 5 cm: no collision, nothing to trip the charge),
	// the lapis seal with its gold ring raised on top of it.
	AddPart(Cylinder, FVector(0.f, 0.f, 1.5f), FVector(1700.f, 1700.f, 3.f), FRotator::ZeroRotator, EMythSurface::Sandstone, FLinearColor(0.80f, 0.68f, 0.52f), false)->SetCastShadow(false);
	AddPart(Cylinder, FVector(0.f, 0.f, 3.f), FVector(1300.f, 1300.f, 4.f), FRotator::ZeroRotator, EMythSurface::Marble, FLinearColor(0.86f, 0.82f, 0.74f), false)->SetCastShadow(false);
	AddPart(Cylinder, FVector(0.f, 0.f, 5.f), FVector(900.f, 900.f, 4.f), FRotator::ZeroRotator, EMythSurface::Plain, FLinearColor(0.08f, 0.12f, 0.4f), false); // lapis seal in the middle
	AddPart(Cylinder, FVector(0.f, 0.f, 6.f), FVector(700.f, 700.f, 4.f), FRotator::ZeroRotator, EMythSurface::Glow, CedarGold * 1.5f, false);
	AddPart(Cylinder, FVector(0.f, 0.f, 7.f), FVector(660.f, 660.f, 4.f), FRotator::ZeroRotator, EMythSurface::Plain, FLinearColor(0.08f, 0.12f, 0.4f), false);

	// Instanced dressing of the court (one HISM per mesh and look): paving joints, wall courses,
	// guardians, planters, fallen drums and debris. Arena is unrotated (see AMythArenaBuilder).
	UWorld* World = GetWorld();
	const FVector Center = GetActorLocation();
	AMythDressingActor* Dressing = MythDressing::SpawnArea(World, Center);
	auto Strip = [Dressing, Cube, &Center](const FVector& Local, const FVector& SizeCm, float Yaw, EMythSurface Surface, const FLinearColor& Color, bool bShadow = false)
	{
		if (Dressing)
		{
			Dressing->AddInstance(Cube, FTransform(FRotator(0.f, Yaw, 0.f), Center + Local, SizeCm / 100.f), true, Surface, Color, false, 14000.f, bShadow);
		}
	};
	// Radial paving: concentric joint rings, a darker kerb at the edge of the marble, radial joints.
	{
		const FLinearColor Joint(0.34f, 0.31f, 0.27f);
		const FLinearColor Kerb(0.46f, 0.39f, 0.29f);
		const float RingRadii[] = { 862.f, R * 0.35f, R * 0.55f, R * 0.8f };
		constexpr int32 RingCount = UE_ARRAY_COUNT(RingRadii);
		for (int32 RingIndex = 0; RingIndex < RingCount; ++RingIndex)
		{
			const float Radius = RingRadii[RingIndex];
			const bool bKerb = RingIndex == RingCount - 1;
			const int32 Count = FMath::Max(12, FMath::CeilToInt(2.f * PI * Radius / 220.f));
			const float Chord = 2.f * Radius * FMath::Sin(PI / Count) + 3.f;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const float Angle = 2.f * PI * (Index + 0.5f) / Count;
				Strip(FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 1.4f), FVector(Chord, bKerb ? 34.f : 12.f, 1.f),
					FMath::RadiansToDegrees(Angle) + 90.f, bKerb ? EMythSurface::Sandstone : EMythSurface::Stone, bKerb ? Kerb : Joint);
			}
		}
		const int32 Radials = 24;
		const float Inner = 870.f, Outer = R * 0.8f - 20.f;
		for (int32 Index = 0; Index < Radials; ++Index)
		{
			const float Angle = 2.f * PI * Index / Radials;
			const float Mid = (Inner + Outer) * 0.5f;
			Strip(FVector(FMath::Cos(Angle) * Mid, FMath::Sin(Angle) * Mid, 1.4f), FVector(Outer - Inner, 12.f, 1.f), FMath::RadiansToDegrees(Angle), EMythSurface::Stone, Joint);
		}
		// Bronze studs around the upper step of the dais.
		if (Dressing)
		{
			for (int32 Index = 0; Index < 16; ++Index)
			{
				const float Angle = 2.f * PI * Index / 16.f;
				Dressing->AddInstance(Cylinder, FTransform(FRotator::ZeroRotator, Center + FVector(FMath::Cos(Angle) * 610.f, FMath::Sin(Angle) * 610.f, 6.f), FVector(0.34f, 0.34f, 0.04f)),
					true, EMythSurface::Bronze, MythPalette::Bronze, false, 9000.f, false);
			}
		}
	}

	const int32 WallSegments = 28;
	const float WallRadius = R + 150.f;
	const float SegmentLength = 2.f * PI * WallRadius / WallSegments + 40.f;
	// Weathered segments instead of one flat orange: sandstone and ashlar in lighter / darker tints.
	struct FWallLook { EMythSurface Surface; FLinearColor Color; };
	const FWallLook WallLooks[] = {
		{ EMythSurface::Sandstone, FLinearColor(0.62f, 0.52f, 0.40f) },
		{ EMythSurface::Sandstone, FLinearColor(0.53f, 0.45f, 0.35f) },
		{ EMythSurface::Stone, FLinearColor(0.47f, 0.42f, 0.36f) },
		{ EMythSurface::Sandstone, FLinearColor(0.58f, 0.47f, 0.34f) } };
	FRandomStream WallRandom(2024);
	const float BannerAngles[] = { 30.f, 90.f, 150.f, 210.f, 270.f, 330.f }; // torches and banners (see the end of Build): no pilaster next to them
	for (int32 Index = 0; Index < WallSegments; ++Index)
	{
		const float Angle = 2.f * PI * Index / WallSegments;
		const FVector Dir(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
		const FRotator Facing(0.f, FMath::RadiansToDegrees(Angle) + 90.f, 0.f);
		const FWallLook& Look = WallLooks[WallRandom.RandRange(0, 3)];
		AddPart(Cube, Dir * WallRadius + FVector(0.f, 0.f, WallHeight * 0.5f), FVector(SegmentLength, 220.f, WallHeight), Facing, Look.Surface, Look.Color);
		// Dark base course (10 cm proud of the face) and a cornice under the crenellations: no collision.
		Strip(Dir * WallRadius + FVector(0.f, 0.f, 55.f), FVector(SegmentLength, 240.f, 110.f), Facing.Yaw, EMythSurface::Stone, FLinearColor(0.24f, 0.22f, 0.19f), true);
		Strip(Dir * WallRadius + FVector(0.f, 0.f, 128.f), FVector(SegmentLength, 232.f, 36.f), Facing.Yaw, EMythSurface::Stone, FLinearColor(0.34f, 0.31f, 0.27f), true);
		Strip(Dir * WallRadius + FVector(0.f, 0.f, WallHeight - 15.f), FVector(SegmentLength, 250.f, 30.f), Facing.Yaw, EMythSurface::Sandstone, FLinearColor(0.44f, 0.37f, 0.28f), true);
		// Shallow pilaster on the joint to the next segment.
		const float JointDegrees = 360.f * (Index + 0.5f) / WallSegments;
		bool bNearBanner = false;
		for (const float Banner : BannerAngles)
		{
			bNearBanner |= FMath::Abs(FMath::FindDeltaAngleDegrees(JointDegrees, Banner)) < 4.f;
		}
		if (!bNearBanner)
		{
			const FVector JointDir = FRotator(0.f, JointDegrees, 0.f).Vector();
			Strip(JointDir * (R + 22.f) + FVector(0.f, 0.f, (WallHeight - 30.f + 146.f) * 0.5f), FVector(70.f, 40.f, WallHeight - 30.f - 146.f), JointDegrees + 90.f, EMythSurface::Stone, FLinearColor(0.42f, 0.38f, 0.33f), true);
		}
		AddPart(Cube, Dir * (WallRadius - 112.f) + FVector(0.f, 0.f, WallHeight * 0.55f), FVector(SegmentLength, 8.f, 60.f), Facing, EMythSurface::Plain, FLinearColor(0.06f, 0.12f, 0.5f), false);
		AddPart(Cube, Dir * (WallRadius - 112.f) + FVector(0.f, 0.f, WallHeight * 0.55f + 45.f), FVector(SegmentLength, 6.f, 10.f), Facing, EMythSurface::Glow, CedarGold * 2.f, false);
		// Stepped crenellations on top.
		if (Index % 2 == 0)
		{
			AddPart(Cube, Dir * WallRadius + FVector(0.f, 0.f, WallHeight + 60.f), FVector(SegmentLength * 0.6f, 220.f, 120.f), Facing, Look.Surface, Look.Color * 0.92f);
		}
	}

	// Cedar trunks: cover from volleys, and something to make the charge ram into.
	const int32 Trunks = 8;
	for (int32 Index = 0; Index < Trunks; ++Index)
	{
		const float Angle = 2.f * PI * (Index + 0.5f) / Trunks;
		const float Distance = (Index % 2 == 0) ? R * 0.62f : R * 0.45f;
		const FVector Base(FMath::Cos(Angle) * Distance, FMath::Sin(Angle) * Distance, 0.f);
		AddPart(Cylinder, Base + FVector(0.f, 0.f, 450.f), FVector(150.f, 150.f, 900.f), FRotator(0.f, 0.f, 0.f), EMythSurface::Wood, FLinearColor(0.2f, 0.12f, 0.07f));
		AddPart(Cone, Base + FVector(0.f, 0.f, 1150.f), FVector(700.f, 700.f, 600.f), FRotator::ZeroRotator, EMythSurface::Plain, FLinearColor(0.06f, 0.14f, 0.07f), false);
		AddPart(Cone, Base + FVector(0.f, 0.f, 1450.f), FVector(500.f, 500.f, 500.f), FRotator::ZeroRotator, EMythSurface::Plain, FLinearColor(0.07f, 0.16f, 0.08f), false);
	}

	// Braziers between the trunks: they flare up with each phase of the fight.
	for (int32 Index = 0; Index < 6; ++Index)
	{
		const float Angle = 2.f * PI * Index / 6.f;
		const FVector Base(FMath::Cos(Angle) * (R - 120.f), FMath::Sin(Angle) * (R - 120.f), 0.f);
		AddPart(Cylinder, Base + FVector(0.f, 0.f, 60.f), FVector(70.f, 70.f, 120.f), FRotator::ZeroRotator, EMythSurface::Bronze, MythPalette::Bronze);
		AddPart(Cylinder, Base + FVector(0.f, 0.f, 128.f), FVector(110.f, 110.f, 16.f), FRotator::ZeroRotator, EMythSurface::Bronze, MythPalette::Bronze);
		// Bed of glowing coals in the bowl and a small fire that always burns (phases make it roar).
		AddPart(MythVisuals::Sphere(), Base + FVector(0.f, 0.f, 137.f), FVector(86.f, 86.f, 22.f), FRotator::ZeroRotator, EMythSurface::Glow, MythPalette::Ember * 5.f, false);
		BrazierLocations.Add(GetActorLocation() + Base + FVector(0.f, 0.f, 140.f));
		if (AMythFlame* Idle = AMythFlame::Spawn(GetWorld(), GetActorLocation() + Base + FVector(0.f, 0.f, 140.f), 38.f, false))
		{
			Idle->SetActorTickInterval(0.05f);
			IdleFlames.Add(Idle);
		}
		UPointLightComponent* Light = NewObject<UPointLightComponent>(this);
		Light->SetupAttachment(Root);
		Light->SetRelativeLocation(Base + FVector(0.f, 0.f, 220.f));
		Light->SetIntensity(6000.f);
		Light->SetAttenuationRadius(1600.f);
		Light->SetLightColor(MythPalette::Ember);
		Light->SetCastShadows(false);
		Light->RegisterComponent();
		AddInstanceComponent(Light);
		BrazierLights.Add(Light);
	}

	// Dressing: dust and cracks on the flags, soot under the braziers, rubble at the foot of the wall
	// (no collision, outside the fighting ring: the charge and the dodges stay free).
	FRandomStream Random(4096);
	MythDressing::SprinkleDecals(World, EMythDecal::Cracks, FBox2D(FVector2D(Center.X - R * 0.8f, Center.Y - R * 0.8f), FVector2D(Center.X + R * 0.8f, Center.Y + R * 0.8f)), Center.Z, 18, FVector2D(150.f, 320.f), Random);
	MythDressing::DecalsOnRing(World, EMythDecal::Dirt, Center, R - 60.f, 22, FVector2D(220.f, 420.f), Random);
	for (const FVector& Location : BrazierLocations)
	{
		MythDressing::DecalsAround(World, EMythDecal::Scorch, FVector(Location.X, Location.Y, Center.Z), 90.f, 2, FVector2D(120.f, 190.f), Random);
	}
	if (Dressing)
	{
		for (int32 Index = 0; Index < 6; ++Index)
		{
			// Between the braziers (which stand at 0, 60, 120... degrees).
			const float Angle = 2.f * PI * (Index + 0.5f) / 6.f;
			const FVector At = Center + FVector(FMath::Cos(Angle) * (R + 20.f), FMath::Sin(Angle) * (R + 20.f), 0.f);
			MythDressing::AddRubblePile(Dressing, At, 140.f, 8, Random, EMythSurface::Sandstone, FLinearColor(0.52f, 0.44f, 0.34f), false);
		}
		DressCourt(Dressing, Random);
		UE_LOG(LogTemp, Log, TEXT("MythBossArena: court dressing %d instances."), Dressing->GetInstanceCount());
	}
	// Living world (World/Ambient): torches and cedar-gold banners on the wall between the braziers, birds over the court.
	if (UWorld* AmbientWorld = GetWorld())
	{
		const FTransform& ArenaTransform = GetActorTransform();
		for (int32 Index = 0; Index < 6; ++Index)
		{
			const float Angle = 2.f * PI * (Index + 0.5f) / 6.f;
			const FVector Dir(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
			const float Yaw = ArenaTransform.Rotator().Yaw + FMath::RadiansToDegrees(Angle) + 180.f;
			MythLife::SpawnWallTorch(AmbientWorld, ArenaTransform.TransformPosition(Dir * (R + 40.f) + FVector(0.f, 0.f, 300.f)), FRotator(0.f, Yaw, 0.f));
			MythLife::SpawnBanner(AmbientWorld, ArenaTransform.TransformPosition(Dir * (R + 30.f) + FVector(0.f, 0.f, WallHeight - 40.f)), FRotator(0.f, Yaw, 0.f), 140.f, 260.f, 1);
		}
		MythLife::SpawnBirdFlock(AmbientWorld, ArenaTransform.TransformPosition(FVector(0.f, 0.f, 2200.f)), 12);
	}
}

namespace
{
	/** Instance of a Poly Haven prop (own textures) standing on Base, scaled to Height, centred on its footprint. */
	void AddFittedProp(AMythDressingActor* Dressing, UStaticMesh* Mesh, const FVector& Base, float Height, const FRotator& Rotation, bool bCastShadow)
	{
		if (!Dressing || !Mesh)
		{
			return;
		}
		const FBoxSphereBounds Bounds = Mesh->GetBounds();
		const float Scale = Height / FMath::Max(static_cast<float>(Bounds.BoxExtent.Z) * 2.f, 1.f);
		const FVector Foot(Bounds.Origin.X, Bounds.Origin.Y, Bounds.Origin.Z - Bounds.BoxExtent.Z);
		Dressing->AddInstance(Mesh, FTransform(Rotation, Base - Rotation.RotateVector(Foot * Scale), FVector(Scale)), false, EMythSurface::Plain, FLinearColor::White, false, 16000.f, bCastShadow);
	}
}

void AMythBossArena::DressCourt(AMythDressingActor* Dressing, FRandomStream& Random)
{
	// Layout around the wall (degrees): braziers 0, 60...; torches, banners and rubble 30, 90...;
	// guardians 45, 135, 225, 315; planters 15, 165, 255, 345; fallen drums 97-108 and 277-288;
	// debris heaps 75 and 195. Everything with collision stays beyond 0.9 R (the fighting ring is
	// 0.8 R and only the cedar trunks stand in it); the court itself gets flat, non-colliding detail.
	const float R = ArenaRadius;
	const FVector Center = GetActorLocation();
	UStaticMesh* Cube = MythVisuals::Cube();
	UStaticMesh* Cylinder = MythVisuals::Cylinder();
	UStaticMesh* Block = MythVisuals::ArtMesh(TEXT("SM_BlockChipped"));
	const float BlockHeight = Block ? 104.f : 100.f;
	if (!Block)
	{
		Block = Cube;
	}
	auto Radial = [&Center](float Degrees, float Distance, float Z = 0.f)
	{
		const FVector Dir = FRotator(0.f, Degrees, 0.f).Vector();
		return Center + Dir * Distance + FVector(0.f, 0.f, Z);
	};
	auto Paint = [Dressing](UStaticMesh* Mesh, const FVector& Location, const FRotator& Rotation, const FVector& Scale, EMythSurface Surface, const FLinearColor& Color, bool bCollision, bool bShadow)
	{
		Dressing->AddInstance(Mesh, FTransform(Rotation, Location, Scale), true, Surface, Color, bCollision, bCollision ? 16000.f : 9000.f, bShadow);
	};
	const FLinearColor PlinthColor(0.47f, 0.41f, 0.33f);
	const FLinearColor StatueColor(0.74f, 0.70f, 0.62f);

	// --- Broken guardians on plinths, against the wall ---
	UStaticMesh* Figure = MythVisuals::PropMesh(TEXT("gothic_statue"));
	UStaticMesh* Heads[] = { MythVisuals::PropMesh(TEXT("bull_head")), MythVisuals::PropMesh(TEXT("lion_head")) };
	const float GuardianAngles[] = { 45.f, 135.f, 225.f, 315.f };
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const float Degrees = GuardianAngles[Index];
		const FRotator Facing(0.f, Degrees + 180.f, 0.f); // towards the centre
		const bool bHead = Index % 2 == 1;
		UStaticMesh* HeadMesh = Heads[Index / 2] ? Heads[Index / 2] : Heads[1 - Index / 2];
		const float PlinthHeight = bHead && HeadMesh ? 170.f : 130.f;
		const FVector Base = Radial(Degrees, R - 110.f);
		// Stepped plinth: a non-colliding footing, the solid chipped block, a thin cap.
		Paint(Cube, Base + FVector(0.f, 0.f, 12.f), Facing, FVector(1.9f, 1.9f, 0.24f), EMythSurface::Stone, PlinthColor * 0.7f, false, false);
		Paint(Block, Base + FVector(0.f, 0.f, PlinthHeight * 0.5f), Facing, FVector(1.6f, 1.6f, PlinthHeight / BlockHeight), EMythSurface::Sandstone, PlinthColor, true, true);
		Paint(Cube, Base + FVector(0.f, 0.f, PlinthHeight + 7.f), Facing, FVector(1.8f, 1.8f, 0.14f), EMythSurface::Sandstone, PlinthColor * 0.85f, false, true);
		const FVector Top = Base + FVector(0.f, 0.f, PlinthHeight + 14.f);
		if (bHead && HeadMesh)
		{
			AddFittedProp(Dressing, HeadMesh, Top, 115.f, Facing, true);
		}
		else if (Figure && !bHead)
		{
			// Leaning a little on its cracked footing.
			AddFittedProp(Dressing, Figure, Top, 240.f, Facing + FRotator(0.f, 0.f, Random.FRandRange(-4.f, 4.f)), true);
		}
		else
		{
			// Primitive guardian with its head broken off (the head lies at the foot of the plinth).
			const float H = 220.f;
			for (const float Side : { -1.f, 1.f })
			{
				Paint(Cylinder, Top + Facing.RotateVector(FVector(0.f, Side * H * 0.07f, H * 0.21f)), Facing, FVector(H * 0.0011f, H * 0.0011f, H * 0.0042f), EMythSurface::Marble, StatueColor, false, true);
			}
			Paint(Cube, Top + FVector(0.f, 0.f, H * 0.56f), Facing, FVector(H * 0.0016f, H * 0.0029f, H * 0.0030f), EMythSurface::Marble, StatueColor, false, true);
			Paint(Cylinder, Top + Facing.RotateVector(FVector(0.f, -H * 0.18f, H * 0.52f)), Facing + FRotator(0.f, 0.f, -8.f), FVector(H * 0.0007f, H * 0.0007f, H * 0.0028f), EMythSurface::Marble, StatueColor * 0.95f, false, true);
			Paint(MythVisuals::Sphere(), Base + Facing.RotateVector(FVector(150.f, 60.f, 30.f)), FRotator(Random.FRandRange(0.f, 40.f), Random.FRandRange(0.f, 360.f), 0.f), FVector(0.6f), EMythSurface::Marble, StatueColor * 0.9f, false, true);
		}
		// Fragments at the foot.
		for (int32 Chip = 0; Chip < 3; ++Chip)
		{
			const FVector At = Base + Facing.RotateVector(FVector(Random.FRandRange(100.f, 160.f), Random.FRandRange(-110.f, 110.f), 6.f));
			const float S = Random.FRandRange(0.12f, 0.22f);
			Paint(Block, At, FRotator(Random.FRandRange(-20.f, 20.f), Random.FRandRange(0.f, 360.f), Random.FRandRange(-20.f, 20.f)), FVector(S, S * 0.8f, S * 0.6f), EMythSurface::Marble, StatueColor * 0.9f, false, false);
		}
	}

	// --- Toppled column drums lying along the wall (solid: cover at the edge, not in the ring) ---
	for (const float Start : { 97.f, 277.f })
	{
		MythDressing::AddToppledDrums(Dressing, Radial(Start, R - 100.f), Start + 90.f, 50.f, 3, Random, StatueColor * 0.95f);
	}

	// --- Planters with dead trees and roots ---
	UStaticMesh* Roots = MythVisuals::PropMesh(TEXT("root_cluster_01"));
	UStaticMesh* Shrubs[] = { MythVisuals::PropMesh(TEXT("shrub_02")), MythVisuals::PropMesh(TEXT("shrub_03")), MythVisuals::PropMesh(TEXT("shrub_04")) };
	const FLinearColor BarkColor(0.22f, 0.17f, 0.13f);
	for (const float Degrees : { 15.f, 165.f, 255.f, 345.f })
	{
		const FRotator Facing(0.f, Degrees + 180.f, 0.f);
		const FVector Base = Radial(Degrees, R - 100.f);
		Paint(Block, Base + FVector(0.f, 0.f, 35.f), Facing, FVector(2.2f, 2.2f, 70.f / BlockHeight), EMythSurface::Sandstone, PlinthColor * 0.95f, true, true);
		Paint(Cube, Base + FVector(0.f, 0.f, 72.f), Facing, FVector(1.9f, 1.9f, 0.08f), EMythSurface::Ground, FLinearColor(0.16f, 0.13f, 0.10f), false, false);
		const FVector Soil = Base + FVector(0.f, 0.f, 76.f);
		// Dead trunk (slightly leaning) with three bare limbs.
		const float TrunkHeight = Random.FRandRange(320.f, 420.f);
		const FRotator Lean(Random.FRandRange(-5.f, 5.f), Random.FRandRange(0.f, 360.f), 0.f);
		const FVector Up = Lean.RotateVector(FVector::UpVector);
		Paint(Cylinder, Soil + Up * (TrunkHeight * 0.5f - 10.f), Lean, FVector(0.46f, 0.46f, TrunkHeight / 100.f), EMythSurface::Bark, BarkColor, false, true);
		for (int32 Limb = 0; Limb < 3; ++Limb)
		{
			const FVector From = Soil + Up * (TrunkHeight * Random.FRandRange(0.55f, 0.92f));
			const FRotator Angle(Random.FRandRange(35.f, 60.f), Limb * 120.f + Random.FRandRange(-30.f, 30.f), 0.f);
			const float Length = Random.FRandRange(120.f, 190.f);
			Paint(Cylinder, From + Angle.RotateVector(FVector::UpVector) * Length * 0.5f, Angle, FVector(0.16f, 0.16f, Length / 100.f), EMythSurface::Bark, BarkColor * 0.9f, false, true);
		}
		if (Roots)
		{
			AddFittedProp(Dressing, Roots, Soil - FVector(0.f, 0.f, 6.f), 80.f, FRotator(0.f, Random.FRandRange(0.f, 360.f), 0.f), true);
		}
		else
		{
			for (int32 RootIndex = 0; RootIndex < 4; ++RootIndex)
			{
				const FRotator Angle(Random.FRandRange(65.f, 78.f), RootIndex * 90.f + Random.FRandRange(-20.f, 20.f), 0.f);
				Paint(Cylinder, Soil + Angle.RotateVector(FVector::UpVector) * 45.f, Angle, FVector(0.12f, 0.12f, 0.9f), EMythSurface::Bark, BarkColor * 0.8f, false, false);
			}
		}
		if (UStaticMesh* Shrub = Shrubs[Random.RandRange(0, 2)])
		{
			AddFittedProp(Dressing, Shrub, Soil + Facing.RotateVector(FVector(55.f, Random.FRandRange(-50.f, 50.f), -4.f)), 60.f, FRotator(0.f, Random.FRandRange(0.f, 360.f), 0.f), false);
		}
	}

	// --- Debris heaps at the foot of the wall and loose chips (no collision) ---
	for (const float Degrees : { 75.f, 195.f })
	{
		MythDressing::AddRubblePile(Dressing, Radial(Degrees, R - 40.f), 170.f, 10, Random, EMythSurface::Sandstone, FLinearColor(0.55f, 0.47f, 0.36f), false);
	}
	for (int32 Index = 0; Index < 30; ++Index)
	{
		const FVector At = Radial(Random.FRandRange(0.f, 360.f), Random.FRandRange(R * 0.9f, R + 30.f), 4.f);
		const float S = Random.FRandRange(0.07f, 0.16f);
		Paint(Block, At, FRotator(Random.FRandRange(-25.f, 25.f), Random.FRandRange(0.f, 360.f), Random.FRandRange(-25.f, 25.f)), FVector(S, S * 0.8f, S * 0.6f), EMythSurface::Sandstone, FLinearColor(0.5f, 0.43f, 0.33f), false, false);
	}
	// Chips and a few cracked, sunken flags across the court: flat, nothing to block a dodge.
	for (int32 Index = 0; Index < 24; ++Index)
	{
		const FVector At = Radial(Random.FRandRange(0.f, 360.f), Random.FRandRange(R * 0.25f, R * 0.78f), 3.f);
		const float S = Random.FRandRange(0.06f, 0.12f);
		Paint(Block, At, FRotator(Random.FRandRange(-20.f, 20.f), Random.FRandRange(0.f, 360.f), Random.FRandRange(-20.f, 20.f)), FVector(S, S * 0.8f, S * 0.5f), EMythSurface::Marble, StatueColor * 0.85f, false, false);
	}
	for (int32 Index = 0; Index < 10; ++Index)
	{
		const FVector At = Radial(Random.FRandRange(0.f, 360.f), Random.FRandRange(R * 0.3f, R * 0.75f), 1.6f);
		Paint(Cube, At, FRotator(Random.FRandRange(-1.5f, 1.5f), Random.FRandRange(0.f, 360.f), Random.FRandRange(-1.5f, 1.5f)), FVector(Random.FRandRange(0.7f, 1.2f), Random.FRandRange(0.5f, 0.9f), 0.025f),
			EMythSurface::Marble, FLinearColor(0.62f, 0.58f, 0.52f), false, false);
	}
}

void AMythBossArena::Toast(const FText& Message, const FLinearColor& Color)
{
	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		Progression->Toast(Message, Color);
	}
}

bool AMythBossArena::IsUnlocked() const
{
	const AMythGameMode* GameMode = GetWorld()->GetAuthGameMode<AMythGameMode>();
	if (!GameMode)
	{
		return true;
	}
	if (!ActivationEvent.IsNone() && !GameMode->HasObjectiveEvent(ActivationEvent))
	{
		return false;
	}
	return !bRequireAreaCleared || GameMode->GetAliveEnemyCount() == 0;
}

bool AMythBossArena::IsPlayerInside() const
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Player)
	{
		return false;
	}
	const UMythHealthComponent* Health = Player->FindComponentByClass<UMythHealthComponent>();
	if (Health && Health->IsDead())
	{
		return false;
	}
	const FVector Local = Player->GetActorLocation() - GetActorLocation();
	return Local.Size2D() < ArenaRadius + 400.f && Local.Z > -500.f && Local.Z < WallHeight + 1500.f;
}

void AMythBossArena::SetState(EMythBossArenaState NewState)
{
	State = NewState;
	StateTime = 0.f;
	if (EntryPortal)
	{
		EntryPortal->SetActive(State == EMythBossArenaState::Open || State == EMythBossArenaState::Victory);
	}
	if (ExitPortal)
	{
		ExitPortal->SetActive(State == EMythBossArenaState::Victory);
	}
}

void AMythBossArena::HandleEntered(APawn* Player)
{
	if (State == EMythBossArenaState::Open)
	{
		SetState(EMythBossArenaState::Intro);
		Toast(LOCTEXT("Intro", "Кедровые врата. Земля дрожит: страж пробуждается"), CedarGold);
	}
}

void AMythBossArena::SpawnBoss()
{
	UClass* Class = BossClass ? BossClass.Get() : AMythBoss_Ushumgal::StaticClass();
	const FVector Center = GetActorLocation();
	const float HalfHeight = 240.f;
	const FTransform Transform(FRotator(0.f, 180.f, 0.f), Center + FVector(ArenaRadius * 0.15f, 0.f, HalfHeight + 20.f));

	Boss = GetWorld()->SpawnActorDeferred<AMythBoss>(Class, Transform, this, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (!Boss)
	{
		return;
	}
	Boss->ArenaCenter = Center;
	Boss->ArenaRadius = ArenaRadius;
	Boss->FinishSpawning(Transform);
	Boss->OnPhaseChanged.AddUObject(this, &AMythBossArena::HandleBossPhase);
	Boss->OnEnemyDied.AddUObject(this, &AMythBossArena::HandleBossDied);
	if (AMythEnemyAIController* AI = Cast<AMythEnemyAIController>(Boss->GetController()))
	{
		AI->NotifyDamaged(UGameplayStatics::GetPlayerPawn(this, 0));
	}
	AMythBurst::Spawn(GetWorld(), Center, CedarGold, 700.f, 0.8f, 80000.f);
	Toast(FText::Format(LOCTEXT("BossRises", "{0}, {1}"), Boss->GetDisplayName(), Boss->GetBossTitle()), MythPalette::Ember);
}

void AMythBossArena::HandleBossPhase(AMythBoss* InBoss, int32 NewPhase)
{
	// The braziers answer the guardian's rage.
	for (UPointLightComponent* Light : BrazierLights)
	{
		Light->SetIntensity(NewPhase >= 3 ? 30000.f : 14000.f);
		Light->SetLightColor(NewPhase >= 3 ? MythPalette::Ember : CedarGold);
	}
	if (NewPhase == 2)
	{
		for (const FVector& Location : BrazierLocations)
		{
			BrazierFlames.Add(AMythFlame::Spawn(GetWorld(), Location, 70.f, false));
		}
		Toast(LOCTEXT("Phase2", "Страж зовёт лес на помощь. Бейте в лазуритовое ядро на спине"), CedarGold);
	}
	else if (NewPhase >= 3)
	{
		for (const TWeakObjectPtr<AMythFlame>& Flame : BrazierFlames)
		{
			if (Flame.IsValid())
			{
				Flame->SetSize(140.f);
			}
		}
		Toast(LOCTEXT("Phase3", "Ушумгаль в ярости! Сердце обнажено: бейте в грудь"), MythPalette::Ember);
	}
}

void AMythBossArena::HandleBossDied(AMythEnemy* Enemy)
{
	SetState(EMythBossArenaState::Victory);
	if (AMythGameMode* GameMode = GetWorld()->GetAuthGameMode<AMythGameMode>())
	{
		GameMode->NotifyObjectiveEvent(EventBossDefeated);
	}
	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		Progression->AddSparkPoints(SparkPointReward);
	}
	Toast(LOCTEXT("Victory", "Страж кедровых врат повержен. Портал в центре арены ведёт назад"), MythPalette::DivineGold);
}

void AMythBossArena::ResetFight()
{
	if (Boss && !Boss->IsDead())
	{
		Boss->OnPhaseChanged.RemoveAll(this);
		Boss->OnEnemyDied.RemoveAll(this);
		// Its summons go back into the earth with it.
		for (TActorIterator<AMythEnemy> It(GetWorld()); It; ++It)
		{
			if (It->GetOwner() == Boss && !It->IsDead())
			{
				It->Destroy();
			}
		}
		Boss->Destroy();
	}
	Boss = nullptr;
	for (const TWeakObjectPtr<AMythFlame>& Flame : BrazierFlames)
	{
		if (Flame.IsValid())
		{
			Flame->Extinguish();
		}
	}
	BrazierFlames.Reset();
	for (UPointLightComponent* Light : BrazierLights)
	{
		Light->SetIntensity(6000.f);
		Light->SetLightColor(MythPalette::Ember);
	}
	SetState(EMythBossArenaState::Open);
}

void AMythBossArena::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	StateTime += DeltaSeconds;

	switch (State)
	{
	case EMythBossArenaState::Dormant:
		if (IsUnlocked())
		{
			SetState(EMythBossArenaState::Open);
			Toast(LOCTEXT("Open", "Где-то открылись Кедровые врата: в храме загорелся портал"), CedarGold);
		}
		break;

	case EMythBossArenaState::Intro:
		if (StateTime >= 2.5f)
		{
			SpawnBoss();
			SetState(EMythBossArenaState::Fight);
		}
		break;

	case EMythBossArenaState::Fight:
		// Death or leaving the arena resets the fight; the portal stays open for a retry.
		OutsideTime = IsPlayerInside() ? 0.f : OutsideTime + DeltaSeconds;
		if (OutsideTime > 3.f || !Boss)
		{
			OutsideTime = 0.f;
			ResetFight();
		}
		break;

	default:
		break;
	}
}

#undef LOCTEXT_NAMESPACE
