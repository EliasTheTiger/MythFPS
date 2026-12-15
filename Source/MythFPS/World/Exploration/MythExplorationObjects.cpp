#include "World/Exploration/MythExplorationObjects.h"
#include "Core/MythTypes.h"
#include "World/Exploration/MythExplorationSubsystem.h"
#include "Combat/MythHealthComponent.h"
#include "Combat/MythDamageTypes.h"
#include "Core/MythFx.h"
#include "Core/MythGameMode.h"
#include "Progression/MythProgressionSubsystem.h"
#include "Components/SphereComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "Core/MythAudio.h"

#define LOCTEXT_NAMESPACE "MythExplorationObjects"

namespace MythExploreObjects
{
	bool IsPlayerPawn(const AActor* Actor)
	{
		const APawn* Pawn = Cast<APawn>(Actor);
		return Pawn && Pawn->IsPlayerControlled();
	}

	void SendObjectiveEvent(const UObject* Context, FName EventId)
	{
		if (EventId.IsNone() || !Context || !Context->GetWorld())
		{
			return;
		}
		if (AMythGameMode* GameMode = Context->GetWorld()->GetAuthGameMode<AMythGameMode>())
		{
			GameMode->NotifyObjectiveEvent(EventId);
		}
	}

	UStaticMeshComponent* MakeVisual(AActor* Owner, USceneComponent* Parent, const TCHAR* Name, bool bCollision)
	{
		UStaticMeshComponent* Mesh = Owner->CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Mesh->SetupAttachment(Parent);
		if (bCollision)
		{
			Mesh->SetCollisionProfileName(TEXT("BlockAll"));
		}
		else
		{
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->SetCastShadow(false);
		}
		return Mesh;
	}
}

// ---------------------------------------------------------------------------
// Point of interest
// ---------------------------------------------------------------------------

AMythPointOfInterest::AMythPointOfInterest()
{
	PrimaryActorTick.bCanEverTick = false;

	Trigger = CreateDefaultSubobject<USphereComponent>(TEXT("Trigger"));
	Trigger->SetCollisionProfileName(TEXT("Trigger"));
	// The engine Trigger profile leaves custom channels at their default (Block): without this,
	// the invisible volume stops shots and bolts (it hid a Necropolis rune stone).
	Trigger->SetCollisionResponseToChannel(ECC_MythWeapon, ECR_Ignore);
	Trigger->SetCollisionResponseToChannel(ECC_MythProjectile, ECR_Ignore);
	Trigger->InitSphereRadius(700.f);
	RootComponent = Trigger;

	Beacon = MythExploreObjects::MakeVisual(this, Trigger, TEXT("Beacon"), false);
	BeaconLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("BeaconLight"));
	BeaconLight->SetupAttachment(Trigger);
	BeaconLight->SetRelativeLocation(FVector(0.f, 0.f, 300.f));
	BeaconLight->SetAttenuationRadius(900.f);
	BeaconLight->SetCastShadows(false);

	DisplayName = LOCTEXT("PoiName", "Место силы");
}

void AMythPointOfInterest::BeginPlay()
{
	Trigger->SetSphereRadius(DiscoveryRadius);

	// A thin pillar of unlit light reaching into the sky: visible from across the region.
	Beacon->SetStaticMesh(MythVisuals::Cylinder());
	Beacon->SetRelativeLocation(FVector(0.f, 0.f, 3000.f));
	Beacon->SetRelativeScale3D(FVector(0.35f, 0.35f, 60.f));
	MythVisuals::Tint(Beacon, BeaconColor * 2.5f);
	BeaconLight->SetLightColor(BeaconColor);
	BeaconLight->SetIntensity(6000.f);

	Super::BeginPlay();

	if (const UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		bDiscovered = Progression->IsInteractableUsed(PersistentId);
	}
	SetBeaconVisible(!bDiscovered);
	Trigger->OnComponentBeginOverlap.AddDynamic(this, &AMythPointOfInterest::HandleOverlap);
}

void AMythPointOfInterest::SetBeaconVisible(bool bVisible)
{
	Beacon->SetVisibility(bVisible);
	BeaconLight->SetVisibility(bVisible);
}

void AMythPointOfInterest::HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (!bDiscovered && MythExploreObjects::IsPlayerPawn(OtherActor))
	{
		Discover(Cast<APawn>(OtherActor));
	}
}

void AMythPointOfInterest::Discover(APawn* Discoverer)
{
	bDiscovered = true;
	SetBeaconVisible(false);
	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		Progression->Toast(FText::Format(LOCTEXT("Discovered", "Обнаружено: {0}  +{1} опыта"), DisplayName, ExperienceReward), BeaconColor);
		Progression->AddExperience(ExperienceReward);
		if (!CodexEntry.Id.IsNone())
		{
			Progression->AddCodexEntry(CodexEntry);
		}
		Progression->MarkInteractableUsed(PersistentId);
	}
	AMythBurst::Spawn(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, 150.f), BeaconColor, 180.f, 0.6f, 30000.f);
	UMythAudioSubsystem::Play2D(this, TEXT("Discovery"));
	MythExploreObjects::SendObjectiveEvent(this, PersistentId);
}

// ---------------------------------------------------------------------------
// God shard
// ---------------------------------------------------------------------------

AMythGodShard::AMythGodShard()
{
	PrimaryActorTick.bCanEverTick = true;

	Pickup = CreateDefaultSubobject<USphereComponent>(TEXT("Pickup"));
	Pickup->SetCollisionProfileName(TEXT("Trigger"));
	// The engine Trigger profile leaves custom channels at their default (Block): without this,
	// the invisible volume stops shots and bolts (it hid a Necropolis rune stone).
	Pickup->SetCollisionResponseToChannel(ECC_MythWeapon, ECR_Ignore);
	Pickup->SetCollisionResponseToChannel(ECC_MythProjectile, ECR_Ignore);
	Pickup->InitSphereRadius(110.f);
	RootComponent = Pickup;

	Pivot = CreateDefaultSubobject<USceneComponent>(TEXT("Pivot"));
	Pivot->SetupAttachment(Pickup);

	// Two cones tip to tip: a crystal octahedron.
	Upper = MythExploreObjects::MakeVisual(this, Pivot, TEXT("Upper"), false);
	Upper->SetRelativeLocation(FVector(0.f, 0.f, 22.f));
	Upper->SetRelativeScale3D(FVector(0.32f, 0.32f, 0.45f));
	Lower = MythExploreObjects::MakeVisual(this, Pivot, TEXT("Lower"), false);
	Lower->SetRelativeLocation(FVector(0.f, 0.f, -22.f));
	Lower->SetRelativeRotation(FRotator(180.f, 0.f, 0.f));
	Lower->SetRelativeScale3D(FVector(0.32f, 0.32f, 0.45f));

	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Pivot);
	Light->SetAttenuationRadius(450.f);
	Light->SetCastShadows(false);
}

void AMythGodShard::BeginPlay()
{
	Upper->SetStaticMesh(MythVisuals::Cone());
	Lower->SetStaticMesh(MythVisuals::Cone());
	MythVisuals::Tint(Upper, MythPalette::DivineGold * 5.f);
	MythVisuals::Tint(Lower, MythPalette::DivineGold * 3.f);
	Light->SetLightColor(MythPalette::DivineGold);
	Light->SetIntensity(5000.f);
	Phase = FMath::FRandRange(0.f, 6.f);

	Super::BeginPlay();

	if (const UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		if (Progression->IsInteractableUsed(PersistentId))
		{
			bCollected = true;
			SetActorHiddenInGame(true);
			SetActorEnableCollision(false);
			SetActorTickEnabled(false);
			return;
		}
	}
	Pickup->OnComponentBeginOverlap.AddDynamic(this, &AMythGodShard::HandleOverlap);
}

void AMythGodShard::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Phase += DeltaSeconds;
	Pivot->SetRelativeLocation(FVector(0.f, 0.f, 70.f + FMath::Sin(Phase * 1.7f) * 12.f));
	Pivot->SetRelativeRotation(FRotator(0.f, Phase * 70.f, 0.f));
}

void AMythGodShard::HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (bCollected || !MythExploreObjects::IsPlayerPawn(OtherActor))
	{
		return;
	}
	bCollected = true;
	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		Progression->MarkInteractableUsed(PersistentId);
		Progression->AddExperience(ExperienceReward);
		Progression->AddDivinity(DivinityReward);
	}
	if (UMythExplorationSubsystem* Exploration = UMythExplorationSubsystem::Get(this))
	{
		Exploration->NotifyShardCollected();
	}
	AMythBurst::Spawn(GetWorld(), Pivot->GetComponentLocation(), MythPalette::DivineGold, 160.f, 0.6f, 50000.f);
	UMythAudioSubsystem::Play2D(this, TEXT("LevelUp"));
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
	SetActorTickEnabled(false);
}

// ---------------------------------------------------------------------------
// Gate of the Weave
// ---------------------------------------------------------------------------

AMythZoneGate::AMythZoneGate()
{
	InteractSound = TEXT("Altar");
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.f;
	bSingleUse = false;
	ObjectName = LOCTEXT("GateName", "Врата Сплетения");
	ActionText = LOCTEXT("GateAction", "Шагнуть во врата");
	GlowColor = MythPalette::Ichor;
	GlowIntensity = 12000.f;

	PillarLeft = MythExploreObjects::MakeVisual(this, Root, TEXT("PillarLeft"), true);
	PillarRight = MythExploreObjects::MakeVisual(this, Root, TEXT("PillarRight"), true);
	Lintel = MythExploreObjects::MakeVisual(this, Root, TEXT("Lintel"), true);
	Threshold = MythExploreObjects::MakeVisual(this, Root, TEXT("Threshold"), true);
}

void AMythZoneGate::BeginPlay()
{
	// Arch: 360 wide, 460 high opening. The membrane (BaseMesh) is what the heroine aims at.
	PillarLeft->SetStaticMesh(MythVisuals::Cube());
	PillarLeft->SetRelativeLocation(FVector(0.f, -230.f, 260.f));
	PillarLeft->SetRelativeScale3D(FVector(1.1f, 1.0f, 5.2f));
	MythVisuals::Paint(PillarLeft, EMythSurface::Basalt, MythPalette::Basalt * 3.f);
	PillarRight->SetStaticMesh(MythVisuals::Cube());
	PillarRight->SetRelativeLocation(FVector(0.f, 230.f, 260.f));
	PillarRight->SetRelativeScale3D(FVector(1.1f, 1.0f, 5.2f));
	MythVisuals::Paint(PillarRight, EMythSurface::Basalt, MythPalette::Basalt * 3.f);
	Lintel->SetStaticMesh(MythVisuals::Cube());
	Lintel->SetRelativeLocation(FVector(0.f, 0.f, 560.f));
	Lintel->SetRelativeScale3D(FVector(1.3f, 6.2f, 0.9f));
	MythVisuals::Paint(Lintel, EMythSurface::Basalt, MythPalette::Basalt * 3.f);
	Threshold->SetStaticMesh(MythVisuals::Cube());
	Threshold->SetRelativeLocation(FVector(0.f, 0.f, 5.f));
	Threshold->SetRelativeScale3D(FVector(1.6f, 6.0f, 0.1f));
	MythVisuals::Paint(Threshold, EMythSurface::Basalt, MythPalette::Basalt * 3.f);

	BaseMesh->SetStaticMesh(MythVisuals::Cube());
	BaseMesh->SetRelativeLocation(FVector(0.f, 0.f, 255.f));
	BaseMesh->SetRelativeScale3D(FVector(0.06f, 3.6f, 4.9f));
	BaseMesh->SetCollisionProfileName(TEXT("BlockAll"));
	BaseMesh->SetCastShadow(false);
	Glow->SetRelativeLocation(FVector(120.f, 0.f, 260.f));
	Glow->SetAttenuationRadius(900.f);
	GlowColor = MembraneColor;

	Super::BeginPlay();
	RefreshAwakeState(false);
}

FName AMythZoneGate::GetUnlockKey() const
{
	return PersistentId.IsNone() ? NAME_None : FName(*FString::Printf(TEXT("%s_Awake"), *PersistentId.ToString()));
}

bool AMythZoneGate::IsAwake() const
{
	if (RequiredEvent.IsNone() && RequiredKey.IsNone())
	{
		return true;
	}
	const UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this);
	if (Progression && Progression->IsInteractableUsed(GetUnlockKey()))
	{
		return true;
	}
	if (Progression && !RequiredKey.IsNone() && Progression->IsInteractableUsed(RequiredKey))
	{
		return true;
	}
	if (!RequiredEvent.IsNone())
	{
		const AMythGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AMythGameMode>() : nullptr;
		if (GameMode && GameMode->HasObjectiveEvent(RequiredEvent))
		{
			return true;
		}
	}
	return false;
}

void AMythZoneGate::RefreshAwakeState(bool bAnnounce)
{
	const bool bNowAwake = IsAwake();
	if (bNowAwake == bAwake && bVisualsApplied)
	{
		return;
	}
	bVisualsApplied = true;
	const bool bJustWoke = bNowAwake && !bAwake;
	bAwake = bNowAwake;
	MythVisuals::Tint(BaseMesh, bAwake ? MembraneColor * 2.5f : MythPalette::Soot);
	Glow->SetIntensity(bAwake ? GlowIntensity : GlowIntensity * 0.04f);

	if (bJustWoke && bAnnounce)
	{
		if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
		{
			Progression->MarkInteractableUsed(GetUnlockKey());
			Progression->Toast(FText::Format(LOCTEXT("GateAwake", "Врата Сплетения пробудились: путь в {0} открыт"), DestinationName), MembraneColor);
		}
		AMythBurst::Spawn(GetWorld(), BaseMesh->GetComponentLocation(), MembraneColor, 300.f, 0.8f, 60000.f);
	}
	else if (bJustWoke)
	{
		if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
		{
			Progression->MarkInteractableUsed(GetUnlockKey());
		}
	}
}

void AMythZoneGate::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Pulse += DeltaSeconds;
	if (!bAwake)
	{
		// Polling is cheap and keeps gates independent from who raises the event.
		if (FMath::Fmod(Pulse, 0.5f) < DeltaSeconds)
		{
			RefreshAwakeState(true);
		}
		return;
	}
	Glow->SetIntensity(GlowIntensity * (0.75f + 0.25f * FMath::Sin(Pulse * 2.3f)));
}

FText AMythZoneGate::GetInteractionPrompt_Implementation(APawn* InteractingPawn) const
{
	if (!bAwake)
	{
		return LockedHint.IsEmpty() ? LOCTEXT("GateSleeps", "Врата Сплетения спят") : LockedHint;
	}
	return FText::Format(LOCTEXT("GatePrompt", "[E] {0}: {1}"), ActionText, DestinationName);
}

bool AMythZoneGate::CanInteract_Implementation(APawn* InteractingPawn) const
{
	return bAwake;
}

void AMythZoneGate::OnInteract(APawn* InteractingPawn, UMythProgressionSubsystem* Progression)
{
	AMythBurst::Spawn(GetWorld(), BaseMesh->GetComponentLocation(), MembraneColor, 260.f, 0.5f, 40000.f);
	if (UMythExplorationSubsystem* Exploration = UMythExplorationSubsystem::Get(this))
	{
		Exploration->TravelTo(InteractingPawn, Destination);
	}
}

// ---------------------------------------------------------------------------
// Secret door
// ---------------------------------------------------------------------------

AMythSecretDoor::AMythSecretDoor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Slab = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Slab"));
	Slab->SetupAttachment(Root);
	Slab->SetCollisionProfileName(TEXT("BlockAll"));
}

void AMythSecretDoor::BeginPlay()
{
	Slab->SetStaticMesh(MythVisuals::Cube());
	Slab->SetRelativeScale3D(DoorSize / 100.f);
	Slab->SetRelativeLocation(FVector(0.f, 0.f, DoorSize.Z * 0.5f));
	MythVisuals::Paint(Slab, Surface, Color);
	Super::BeginPlay();

	if (const UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		if (Progression->IsInteractableUsed(PersistentId))
		{
			Open(true);
		}
	}
}

void AMythSecretDoor::Open(bool bInstant)
{
	if (bOpen)
	{
		return;
	}
	bOpen = true;
	UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this);
	if (Progression && !Progression->IsInteractableUsed(PersistentId))
	{
		Progression->MarkInteractableUsed(PersistentId);
	}
	if (bInstant)
	{
		OpenAlpha = 1.f;
		Slab->SetRelativeLocation(FVector(0.f, 0.f, -DoorSize.Z * 0.5f - 10.f));
		Slab->SetVisibility(false);
		Slab->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		return;
	}
	AMythBurst::Spawn(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, 40.f), FLinearColor(0.5f, 0.45f, 0.38f), 220.f, 1.2f, 0.f);
	UMythAudioSubsystem::PlayAt(this, TEXT("Altar"), GetActorLocation());
	MythExploreObjects::SendObjectiveEvent(this, ObjectiveEvent);
	SetActorTickEnabled(true);
}

void AMythSecretDoor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	OpenAlpha = FMath::Min(1.f, OpenAlpha + DeltaSeconds / 2.2f);
	const float Eased = FMath::InterpEaseInOut(0.f, 1.f, OpenAlpha, 2.f);
	// Grinding shudder while it sinks.
	const float Shake = (1.f - OpenAlpha) * FMath::Sin(GetWorld()->GetTimeSeconds() * 60.f) * 1.5f;
	Slab->SetRelativeLocation(FVector(0.f, Shake, DoorSize.Z * 0.5f - (DoorSize.Z + 10.f) * Eased));
	if (OpenAlpha >= 1.f)
	{
		Slab->SetVisibility(false);
		Slab->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SetActorTickEnabled(false);
	}
}

// ---------------------------------------------------------------------------
// Pressure plate
// ---------------------------------------------------------------------------

AMythPressurePlate::AMythPressurePlate()
{
	PrimaryActorTick.bCanEverTick = false;
	Trigger = CreateDefaultSubobject<UBoxComponent>(TEXT("Trigger"));
	Trigger->SetCollisionProfileName(TEXT("Trigger"));
	// The engine Trigger profile leaves custom channels at their default (Block): without this,
	// the invisible volume stops shots and bolts (it hid a Necropolis rune stone).
	Trigger->SetCollisionResponseToChannel(ECC_MythWeapon, ECR_Ignore);
	Trigger->SetCollisionResponseToChannel(ECC_MythProjectile, ECR_Ignore);
	RootComponent = Trigger;
	Plate = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Plate"));
	Plate->SetupAttachment(Trigger);
	Plate->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Message = LOCTEXT("PlateMsg", "Камень под ногой подался. Где-то рядом сдвинулась плита");
}

void AMythPressurePlate::BeginPlay()
{
	Trigger->SetBoxExtent(FVector(PlateSize.X * 0.5f, PlateSize.Y * 0.5f, 60.f));
	Plate->SetStaticMesh(MythVisuals::Cube());
	Plate->SetRelativeLocation(FVector(0.f, 0.f, -57.f));
	Plate->SetRelativeScale3D(FVector(PlateSize.X / 100.f, PlateSize.Y / 100.f, 0.06f));
	MythVisuals::Paint(Plate, EMythSurface::Paving, FLinearColor(0.36f, 0.33f, 0.29f));
	Super::BeginPlay();

	if (Door && Door->IsOpen())
	{
		bPressed = true;
		Plate->AddRelativeLocation(FVector(0.f, 0.f, -3.f));
	}
	Trigger->OnComponentBeginOverlap.AddDynamic(this, &AMythPressurePlate::HandleOverlap);
}

void AMythPressurePlate::HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (bPressed || !MythExploreObjects::IsPlayerPawn(OtherActor))
	{
		return;
	}
	bPressed = true;
	Plate->AddRelativeLocation(FVector(0.f, 0.f, -3.f));
	if (Door && !Door->IsOpen())
	{
		Door->Open(false);
		if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
		{
			Progression->Toast(Message, FLinearColor(0.9f, 0.85f, 0.7f));
		}
	}
}

// ---------------------------------------------------------------------------
// Rune stone
// ---------------------------------------------------------------------------

AMythRuneStone::AMythRuneStone()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Stone = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Stone"));
	Stone->SetupAttachment(Root);
	// Dynamic so explosions (radial damage queries dynamic objects) can wake it too.
	Stone->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Glyph = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Glyph"));
	Glyph->SetupAttachment(Root);
	Glyph->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Glyph->SetCastShadow(false);
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Root);
	Light->SetAttenuationRadius(500.f);
	Light->SetCastShadows(false);
}

void AMythRuneStone::BeginPlay()
{
	Stone->SetStaticMesh(MythVisuals::Cube());
	Stone->SetRelativeLocation(FVector(0.f, 0.f, StoneHeight * 0.5f));
	Stone->SetRelativeScale3D(FVector(0.6f, 1.1f, StoneHeight / 100.f));
	Stone->SetRelativeRotation(FRotator(0.f, 0.f, 2.f));
	MythVisuals::Paint(Stone, EMythSurface::Rock, FLinearColor(0.27f, 0.26f, 0.25f));
	// The rune: a glowing bar on the face (front = +X).
	Glyph->SetStaticMesh(MythVisuals::Cube());
	Glyph->SetRelativeLocation(FVector(31.f, 0.f, StoneHeight * 0.62f));
	Glyph->SetRelativeScale3D(FVector(0.04f, 0.18f, StoneHeight * 0.0045f));
	Light->SetRelativeLocation(FVector(90.f, 0.f, StoneHeight * 0.62f));
	Light->SetLightColor(RuneColor);
	Super::BeginPlay();
	ApplyGlow(0.f);
}

bool AMythRuneStone::IsLit() const
{
	if (bLocked)
	{
		return true;
	}
	const float Window = Puzzle ? Puzzle->GetWindow() : 8.f;
	return GetWorld() && GetWorld()->GetTimeSeconds() - LitTime <= Window;
}

void AMythRuneStone::LockLit()
{
	bLocked = true;
	ApplyGlow(1.f);
	SetActorTickEnabled(false);
}

float AMythRuneStone::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (bLocked || (Puzzle && Puzzle->IsSolved()))
	{
		return Applied;
	}
	const bool bWasLit = IsLit();
	LitTime = GetWorld()->GetTimeSeconds();
	ApplyGlow(1.f);
	if (!bWasLit)
	{
		AMythBurst::Spawn(GetWorld(), Glyph->GetComponentLocation(), RuneColor, 90.f, 0.35f, 15000.f);
		UMythAudioSubsystem::PlayAt(this, TEXT("Pickup"), Glyph->GetComponentLocation(), 0.8f, 0.8f);
	}
	// Only a newly woken rune changes the count: re-hitting a lit one just refreshes its
	// window (notifying on every pellet spammed "Rune woke: N of 3" toasts).
	if (Puzzle && !bWasLit)
	{
		Puzzle->NotifyRuneLit(this);
	}
	return DamageAmount;
}

void AMythRuneStone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bLocked)
	{
		return;
	}
	const float Window = Puzzle ? Puzzle->GetWindow() : 8.f;
	const float Age = GetWorld()->GetTimeSeconds() - LitTime;
	// Fades over the window, flickering in the last two seconds as a warning.
	float Strength = Age <= Window ? 1.f - 0.6f * (Age / Window) : 0.f;
	if (Strength > 0.f && Window - Age < 2.f && FMath::Fmod(Age * 6.f, 1.f) < 0.3f)
	{
		Strength *= 0.3f;
	}
	ApplyGlow(Strength);
}

void AMythRuneStone::ApplyGlow(float Strength)
{
	if (FMath::IsNearlyEqual(Strength, LastGlow, 0.02f))
	{
		return;
	}
	LastGlow = Strength;
	MythVisuals::Tint(Glyph, Strength > 0.f ? RuneColor * (1.f + 4.f * Strength) : RuneColor * 0.15f);
	Light->SetIntensity(Strength * 9000.f);
}

FText AMythRuneStone::GetInteractionPrompt_Implementation(APawn* InteractingPawn) const
{
	if (bLocked)
	{
		return LOCTEXT("RuneAwake", "Руна горит ровным светом");
	}
	return LOCTEXT("RuneHint", "Руна дремлет. Её будит удар — но она засыпает снова, если её сёстры молчат");
}

// ---------------------------------------------------------------------------
// Rune puzzle
// ---------------------------------------------------------------------------

AMythRunePuzzle::AMythRunePuzzle()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SolvedMessage = LOCTEXT("RuneSolved", "Руны откликнулись друг другу. Где-то открылся проход");
}

void AMythRunePuzzle::BeginPlay()
{
	Super::BeginPlay();
	if (const UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		if (Progression->IsInteractableUsed(PersistentId))
		{
			Solve(true);
		}
	}
}

void AMythRunePuzzle::NotifyRuneLit(AMythRuneStone* Rune)
{
	if (bSolved || Runes.Num() == 0)
	{
		return;
	}
	int32 LitCount = 0;
	for (const AMythRuneStone* Each : Runes)
	{
		LitCount += (Each && Each->IsLit()) ? 1 : 0;
	}
	if (LitCount >= Runes.Num())
	{
		Solve(false);
	}
	else if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		Progression->Toast(FText::Format(LOCTEXT("RuneProgress", "Руна пробудилась: {0} из {1}"), LitCount, Runes.Num()), FLinearColor(0.6f, 0.95f, 0.9f));
	}
}

void AMythRunePuzzle::Solve(bool bInstant)
{
	bSolved = true;
	for (AMythRuneStone* Each : Runes)
	{
		if (Each)
		{
			Each->LockLit();
		}
	}
	if (Door)
	{
		Door->Open(bInstant);
	}
	if (!bInstant)
	{
		if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
		{
			Progression->MarkInteractableUsed(PersistentId);
			Progression->AddExperience(35);
			Progression->Toast(SolvedMessage, MythPalette::DivineGold);
		}
		UMythAudioSubsystem::Play2D(this, TEXT("Discovery"));
	}
}

// ---------------------------------------------------------------------------
// Cracked wall
// ---------------------------------------------------------------------------

AMythCrackedWall::AMythCrackedWall()
{
	PrimaryActorTick.bCanEverTick = false;
	Wall = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Wall"));
	// Dynamic object type: radial damage only finds dynamic objects.
	Wall->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	RootComponent = Wall;
	Crack = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Crack"));
	Crack->SetupAttachment(Wall);
	Crack->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Crack->SetCastShadow(false);

	Health = CreateDefaultSubobject<UMythHealthComponent>(TEXT("Health"));
	Health->MaxHealth = 40.f;
	Health->RequiredDamageType = UMythDamageType_Explosive::StaticClass();
}

void AMythCrackedWall::BeginPlay()
{
	Wall->SetStaticMesh(MythVisuals::Cube());
	Wall->SetWorldScale3D(WallSize / 100.f);
	MythVisuals::Paint(Wall, EMythSurface::Stone, Color);
	// A dark zig-zag seam across the outer face (relative units: the wall is scaled).
	Crack->SetStaticMesh(MythVisuals::Cube());
	Crack->SetRelativeLocation(FVector(51.f, 0.f, 0.f)); // cube face is at 50 in local units
	Crack->SetRelativeRotation(FRotator(0.f, 0.f, 38.f));
	Crack->SetRelativeScale3D(FVector(0.02f, 0.05f, 0.9f));
	MythVisuals::Tint(Crack, MythPalette::Soot);

	Super::BeginPlay();

	if (const UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		if (Progression->IsInteractableUsed(PersistentId))
		{
			Wall->SetVisibility(false);
			Wall->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Crack->SetVisibility(false);
			SetLifeSpan(0.1f);
			return;
		}
	}
	Health->OnDeath.AddDynamic(this, &AMythCrackedWall::HandleBroken);
}

FText AMythCrackedWall::GetInteractionPrompt_Implementation(APawn* InteractingPawn) const
{
	return LOCTEXT("CrackedPrompt", "Треснувшая кладка. За ней пустота — стену свалит взрыв (ихоровый болт, ПКМ)");
}

void AMythCrackedWall::HandleBroken(UMythHealthComponent* HealthComponent, AController* Killer)
{
	UWorld* World = GetWorld();
	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		Progression->MarkInteractableUsed(PersistentId);
		Progression->Toast(LOCTEXT("CrackedOpen", "Кладка обрушилась. За ней тайник"), FLinearColor(0.9f, 0.85f, 0.7f));
	}
	AMythBurst::Spawn(World, GetActorLocation(), FLinearColor(0.55f, 0.5f, 0.42f), 280.f, 1.0f, 0.f);
	UMythAudioSubsystem::PlayAt(this, TEXT("BreakStone"), GetActorLocation());

	// Rubble: a handful of physics blocks thrown out of the wall.
	const FVector Center = GetActorLocation();
	const FVector Out = GetActorForwardVector();
	for (int32 Index = 0; Index < 8; ++Index)
	{
		UStaticMeshComponent* Chunk = NewObject<UStaticMeshComponent>(this);
		Chunk->SetMobility(EComponentMobility::Movable);
		Chunk->SetStaticMesh(MythVisuals::Cube());
		const FVector Offset(0.f, FMath::FRandRange(-0.4f, 0.4f) * WallSize.Y, FMath::FRandRange(-0.4f, 0.4f) * WallSize.Z);
		Chunk->SetWorldTransform(FTransform(FRotator(FMath::FRandRange(0.f, 90.f), FMath::FRandRange(0.f, 360.f), 0.f), Center + GetActorRotation().RotateVector(Offset), FVector(FMath::FRandRange(0.25f, 0.5f))));
		Chunk->SetCollisionProfileName(TEXT("PhysicsActor"));
		Chunk->RegisterComponent();
		MythVisuals::Paint(Chunk, EMythSurface::Stone, Color);
		Chunk->SetSimulatePhysics(true);
		Chunk->AddImpulse((Out * FMath::FRandRange(200.f, 500.f) + FVector(0.f, 0.f, 150.f)), NAME_None, true);
	}
	Wall->SetVisibility(false);
	Wall->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Crack->SetVisibility(false);
	SetLifeSpan(8.f);
}

#undef LOCTEXT_NAMESPACE
