#include "World/Interaction/MythMechanisms.h"
#include "World/Interaction/MythPhysicsProp.h"
#include "World/Exploration/MythExplorationObjects.h"
#include "Player/MythInventorySubsystem.h"
#include "Combat/MythHealthComponent.h"
#include "Combat/MythDamageTypes.h"
#include "Core/MythFx.h"
#include "Core/MythVisuals.h"
#include "Progression/MythProgressionSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Perception/AISense_Hearing.h"
#include "Engine/DamageEvents.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"

#define LOCTEXT_NAMESPACE "MythMechanisms"

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

void MythSwitch::Broadcast(const TArray<TObjectPtr<AActor>>& Targets, bool bOn, AActor* Source)
{
	for (AActor* Target : Targets)
	{
		if (!IsValid(Target))
		{
			continue;
		}
		if (IMythSwitchable* Switchable = Cast<IMythSwitchable>(Target))
		{
			Switchable->SetSwitchedOn(bOn, Source);
		}
		else if (AMythSecretDoor* SecretDoor = Cast<AMythSecretDoor>(Target))
		{
			if (bOn)
			{
				SecretDoor->Open(false);
			}
		}
	}
}

UStaticMeshComponent* MythMechanismParts::Add(AActor* Owner, USceneComponent* Parent, UStaticMesh* Mesh, const FVector& Location, const FVector& SizeCm, const FRotator& Rotation, EMythSurface Surface, const FLinearColor& Color, bool bCollision)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(Owner);
	Part->SetStaticMesh(Mesh);
	Part->SetupAttachment(Parent);
	Part->SetRelativeTransform(FTransform(Rotation, Location, SizeCm / 100.f));
	Part->SetCollisionProfileName(bCollision ? TEXT("BlockAll") : TEXT("NoCollision"));
	if (!bCollision)
	{
		Part->SetCastShadow(Surface != EMythSurface::Glow);
	}
	Part->RegisterComponent();
	Owner->AddInstanceComponent(Part);
	MythVisuals::Paint(Part, Surface, Color);
	return Part;
}

namespace
{
	APawn* GetHeroPawn(const UObject* Context)
	{
		return UGameplayStatics::GetPlayerPawn(Context, 0);
	}
}

// ---------------------------------------------------------------------------
// Lever
// ---------------------------------------------------------------------------

AMythLever::AMythLever()
{
	PrimaryActorTick.bCanEverTick = true;
	bSingleUse = false;
	ObjectName = LOCTEXT("LeverName", "Рычаг Гильдии");
	ActionText = LOCTEXT("LeverAction", "Потянуть");
	GlowColor = MythPalette::Ember;
	GlowIntensity = 1200.f;

	HandlePivot = CreateDefaultSubobject<USceneComponent>(TEXT("HandlePivot"));
	HandlePivot->SetupAttachment(Root);
	HandlePivot->SetRelativeLocation(FVector(0.f, 0.f, 75.f));
}

void AMythLever::BeginPlay()
{
	BaseMesh->SetStaticMesh(MythVisuals::Cube());
	BaseMesh->SetRelativeLocation(FVector(0.f, 0.f, 37.f));
	BaseMesh->SetRelativeScale3D(FVector(0.45f, 0.6f, 0.75f));
	MythVisuals::Paint(BaseMesh, EMythSurface::Stone, MythPalette::MarbleDark);

	MythMechanismParts::Add(this, Root, MythVisuals::Cube(), FVector(0.f, 0.f, 76.f), FVector(50.f, 64.f, 6.f), FRotator::ZeroRotator, EMythSurface::Bronze, MythPalette::Bronze, false);
	MythMechanismParts::Add(this, Root, MythVisuals::Cube(), FVector(0.f, 0.f, 79.f), FVector(36.f, 6.f, 2.f), FRotator::ZeroRotator, EMythSurface::Glow, MythPalette::Ember * 3.f, false);
	MythMechanismParts::Add(this, HandlePivot, MythVisuals::Cylinder(), FVector(0.f, 0.f, 45.f), FVector(7.f, 7.f, 90.f), FRotator::ZeroRotator, EMythSurface::Bronze, MythPalette::Bronze * 1.2f, true);
	MythMechanismParts::Add(this, HandlePivot, MythVisuals::Sphere(), FVector(0.f, 0.f, 92.f), FVector(16.f, 16.f, 16.f), FRotator::ZeroRotator, EMythSurface::Leather, FLinearColor(0.3f, 0.16f, 0.08f), true);
	Glow->SetRelativeLocation(FVector(30.f, 0.f, 110.f));
	Glow->SetAttenuationRadius(250.f);
	Super::BeginPlay();
	HandlePivot->SetRelativeRotation(FRotator(HandleAngle, 0.f, 0.f));
}

FText AMythLever::GetInteractionPrompt_Implementation(APawn* InteractingPawn) const
{
	if (!Execute_CanInteract(this, InteractingPawn))
	{
		return FText::Format(LOCTEXT("LeverWait", "{0}…"), ObjectName);
	}
	return Super::GetInteractionPrompt_Implementation(InteractingPawn);
}

bool AMythLever::CanInteract_Implementation(APawn* InteractingPawn) const
{
	return GetWorld()->GetTimeSeconds() - LastPullTime >= Cooldown;
}

void AMythLever::OnInteract(APawn* InteractingPawn, UMythProgressionSubsystem* Progression)
{
	LastPullTime = GetWorld()->GetTimeSeconds();
	if (bMomentary)
	{
		MythSwitch::Broadcast(Targets, true, this);
	}
	else
	{
		bOn = !bOn;
		MythSwitch::Broadcast(Targets, bOn, this);
	}
	UAISense_Hearing::ReportNoiseEvent(GetWorld(), GetActorLocation(), 0.5f, InteractingPawn, 1500.f);
	AMythBurst::Spawn(GetWorld(), HandlePivot->GetComponentLocation() + FVector(0.f, 0.f, 60.f), MythPalette::Ember, 25.f, 0.2f, 3000.f);
}

void AMythLever::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const bool bThrown = bMomentary ? GetWorld()->GetTimeSeconds() - LastPullTime < 0.45f : bOn;
	const float Target = bThrown ? 40.f : -40.f;
	HandleAngle = FMath::FInterpConstantTo(HandleAngle, Target, DeltaSeconds, 360.f);
	HandlePivot->SetRelativeRotation(FRotator(HandleAngle, 0.f, 0.f));
	Glow->SetIntensity((bThrown ? 4.f : 1.f) * GlowIntensity);
}

// ---------------------------------------------------------------------------
// Door
// ---------------------------------------------------------------------------

AMythDoor::AMythDoor()
{
	PrimaryActorTick.bCanEverTick = true;
	bSingleUse = false;
	ObjectName = LOCTEXT("DoorName", "Дверь");
	ActionText = LOCTEXT("DoorOpen", "Открыть");
	KeyName = LOCTEXT("DefaultKey", "ключ");
	GlowColor = MythPalette::DivineGold;
	GlowIntensity = 600.f;

	Hinge = CreateDefaultSubobject<USceneComponent>(TEXT("Hinge"));
	Hinge->SetupAttachment(Root);
}

void AMythDoor::BeginPlay()
{
	const float W = DoorSize.X, H = DoorSize.Y;
	BaseMesh->SetStaticMesh(MythVisuals::Cube());
	BaseMesh->SetRelativeLocation(FVector(0.f, 0.f, 2.f));
	BaseMesh->SetRelativeScale3D(FVector(0.4f, (W + 20.f) / 100.f, 0.04f));
	MythVisuals::Paint(BaseMesh, EMythSurface::Stone, MythPalette::MarbleDark);

	Hinge->SetRelativeLocation(FVector(0.f, -W * 0.5f, 0.f));
	const FLinearColor WoodColor = MythPalette::Wood * 1.25f;
	MythMechanismParts::Add(this, Hinge, MythVisuals::Cube(), FVector(0.f, W * 0.5f, H * 0.5f + 4.f), FVector(10.f, W - 6.f, H - 6.f), FRotator::ZeroRotator, EMythSurface::Wood, WoodColor, true);
	for (const float Z : { 0.22f, 0.78f })
	{
		MythMechanismParts::Add(this, Hinge, MythVisuals::Cube(), FVector(0.f, W * 0.5f, H * Z), FVector(13.f, W - 4.f, 12.f), FRotator::ZeroRotator, EMythSurface::Bronze, MythPalette::Bronze, false);
	}
	// Ring pulls on both faces.
	for (const float Side : { 1.f, -1.f })
	{
		MythMechanismParts::Add(this, Hinge, MythVisuals::Cylinder(), FVector(9.f * Side, W - 30.f, H * 0.48f), FVector(14.f, 14.f, 3.f), FRotator(0.f, 0.f, 90.f), EMythSurface::Bronze, MythPalette::Bronze * 1.4f, false);
	}
	Glow->SetRelativeLocation(FVector(60.f, 0.f, H + 20.f));
	Glow->SetAttenuationRadius(300.f);

	if (!RequiredKey.IsNone())
	{
		if (const UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
		{
			bUnlocked = Progression->IsInteractableUsed(PersistentId);
		}
		if (!bUnlocked)
		{
			// A bronze padlock shows the door is locked.
			MythMechanismParts::Add(this, Hinge, MythVisuals::Cube(), FVector(10.f, W - 30.f, H * 0.55f), FVector(8.f, 16.f, 20.f), FRotator::ZeroRotator, EMythSurface::Bronze, MythPalette::Bronze * 1.6f, false)->ComponentTags.Add(TEXT("Padlock"));
		}
	}
	Super::BeginPlay();
}

bool AMythDoor::LacksKnowledge() const
{
	if (RequiredKnowledge.IsNone() || bUnlocked)
	{
		return false;
	}
	const UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this);
	return !Progression || !Progression->IsInteractableUsed(RequiredKnowledge);
}

FText AMythDoor::GetInteractionPrompt_Implementation(APawn* InteractingPawn) const
{
	if (LacksKnowledge())
	{
		return FText::Format(LOCTEXT("NeedKnowledge", "{0}: {1}"), ObjectName, KnowledgeHint.IsEmpty() ? LOCTEXT("Glyphs", "засов покрыт непонятными знаками") : KnowledgeHint);
	}
	if (IsLocked())
	{
		const UMythInventorySubsystem* Inventory = UMythInventorySubsystem::Get(this);
		if (Inventory && Inventory->HasKey(RequiredKey))
		{
			return FText::Format(LOCTEXT("Unlock", "[E] Отпереть ({0}): {1}"), KeyName, ObjectName);
		}
		return FText::Format(LOCTEXT("Locked", "{0}: заперто. Нужен {1}"), ObjectName, KeyName);
	}
	return FText::Format(LOCTEXT("DoorPrompt", "[E] {0}: {1}"), bOpen ? LOCTEXT("Close", "Закрыть") : LOCTEXT("Open", "Открыть"), ObjectName);
}

bool AMythDoor::CanInteract_Implementation(APawn* InteractingPawn) const
{
	if (GetWorld()->GetTimeSeconds() - LastToggleTime < 0.4f || LacksKnowledge())
	{
		return false;
	}
	if (IsLocked())
	{
		const UMythInventorySubsystem* Inventory = UMythInventorySubsystem::Get(this);
		return Inventory && Inventory->HasKey(RequiredKey);
	}
	return true;
}

void AMythDoor::OnInteract(APawn* InteractingPawn, UMythProgressionSubsystem* Progression)
{
	if (IsLocked())
	{
		UMythInventorySubsystem* Inventory = UMythInventorySubsystem::Get(this);
		if (!Inventory || !Inventory->ConsumeKey(RequiredKey))
		{
			return;
		}
		bUnlocked = true;
		if (Progression)
		{
			Progression->MarkInteractableUsed(PersistentId);
			Progression->Toast(FText::Format(LOCTEXT("Unlocked", "{0} отперта"), ObjectName), MythPalette::DivineGold);
		}
		TArray<UStaticMeshComponent*> Meshes;
		GetComponents<UStaticMeshComponent>(Meshes);
		for (UStaticMeshComponent* Mesh : Meshes)
		{
			if (Mesh->ComponentHasTag(TEXT("Padlock")))
			{
				Mesh->SetVisibility(false);
			}
		}
	}
	SetOpen(!bOpen, InteractingPawn ? InteractingPawn->GetActorLocation() : GetActorLocation() + GetActorForwardVector() * 100.f);
}

void AMythDoor::SetSwitchedOn(bool bOn, AActor* Source)
{
	bUnlocked = true;
	const APawn* Hero = GetHeroPawn(this);
	SetOpen(bOn, Hero ? Hero->GetActorLocation() : GetActorLocation() + GetActorForwardVector() * 100.f);
}

void AMythDoor::SetOpen(bool bNewOpen, const FVector& FromLocation)
{
	if (bNewOpen == bOpen)
	{
		return;
	}
	LastToggleTime = GetWorld()->GetTimeSeconds();
	if (bNewOpen)
	{
		// Swing away from whoever opens it.
		OpenSign = GetActorTransform().InverseTransformPosition(FromLocation).X >= 0.f ? 1.f : -1.f;
	}
	bOpen = bNewOpen;
	UAISense_Hearing::ReportNoiseEvent(GetWorld(), GetActorLocation(), 0.4f, GetHeroPawn(this), 1200.f);
}

void AMythDoor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Target = bOpen ? 100.f * OpenSign : 0.f;
	if (!FMath::IsNearlyEqual(Angle, Target, 0.05f))
	{
		Angle = FMath::FInterpTo(Angle, Target, DeltaSeconds, 5.f);
		Hinge->SetRelativeRotation(FRotator(0.f, Angle, 0.f));
	}
}

// ---------------------------------------------------------------------------
// Relay
// ---------------------------------------------------------------------------

AMythSwitchRelay::AMythSwitchRelay()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AMythSwitchRelay::SetSwitchedOn(bool bOn, AActor* Source)
{
	if (bSolved && bLatch)
	{
		return;
	}
	ActiveSources.RemoveAll([](const TWeakObjectPtr<AActor>& Ptr) { return !Ptr.IsValid(); });
	const int32 Before = ActiveSources.Num();
	if (bOn)
	{
		ActiveSources.AddUnique(Source);
	}
	else
	{
		ActiveSources.Remove(Source);
	}
	const int32 Count = ActiveSources.Num();
	if (Count == Before)
	{
		return;
	}
	UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this);
	if (Count >= RequiredInputs && !bSolved)
	{
		bSolved = true;
		MythSwitch::Broadcast(Targets, true, this);
		if (Progression && !SolvedMessage.IsEmpty())
		{
			Progression->Toast(SolvedMessage, MythPalette::DivineGold);
		}
	}
	else if (Count < RequiredInputs && bSolved && !bLatch)
	{
		bSolved = false;
		MythSwitch::Broadcast(Targets, false, this);
	}
	else if (bOn && Count < RequiredInputs && Progression)
	{
		Progression->Toast(FText::Format(LOCTEXT("RelayProgress", "Механизм отзывается: {0} из {1}"), Count, RequiredInputs), FLinearColor(0.9f, 0.75f, 0.45f));
	}
}

// ---------------------------------------------------------------------------
// Weight plate
// ---------------------------------------------------------------------------

AMythWeightPlate::AMythWeightPlate()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	PlateTop = CreateDefaultSubobject<USceneComponent>(TEXT("PlateTop"));
	PlateTop->SetupAttachment(Root);
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Root);
	Light->SetRelativeLocation(FVector(0.f, 0.f, 60.f));
	Light->SetLightColor(MythPalette::Ichor);
	Light->SetAttenuationRadius(350.f);
	Light->SetIntensity(300.f);
	Light->SetCastShadows(false);
}

void AMythWeightPlate::BeginPlay()
{
	Super::BeginPlay();
	const float W = PlateSize.X, D = PlateSize.Y;
	// Sunken frame and the stone that moves.
	MythMechanismParts::Add(this, Root, MythVisuals::Cube(), FVector(0.f, 0.f, 3.f), FVector(W + 40.f, D + 40.f, 6.f), FRotator::ZeroRotator, EMythSurface::Stone, MythPalette::MarbleDark * 0.7f, true);
	MythMechanismParts::Add(this, PlateTop, MythVisuals::Cube(), FVector(0.f, 0.f, 9.f), FVector(W, D, 10.f), FRotator::ZeroRotator, EMythSurface::Paving, MythPalette::MarbleDark * 1.05f, true);
	// A weight glyph: a square of runes that lights up when the plate is held down.
	const float R = FMath::Min(W, D) * 0.32f;
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const FRotator Yaw(0.f, Index * 90.f, 0.f);
		UStaticMeshComponent* Rune = MythMechanismParts::Add(this, PlateTop, MythVisuals::Cube(), Yaw.RotateVector(FVector(R, 0.f, 14.5f)), FVector(6.f, R * 1.6f, 1.f), Yaw, EMythSurface::Glow, MythPalette::Ichor * 0.6f, false);
		Runes.Add(Rune);
	}
}

float AMythWeightPlate::MeasureWeight() const
{
	TArray<FOverlapResult> Overlaps;
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
	Objects.AddObjectTypesToQuery(ECC_Pawn);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	const FVector Center = GetActorLocation() + FVector(0.f, 0.f, 60.f);
	GetWorld()->OverlapMultiByObjectType(Overlaps, Center, GetActorQuat(), Objects, FCollisionShape::MakeBox(FVector(PlateSize.X * 0.5f - 5.f, PlateSize.Y * 0.5f - 5.f, 50.f)));
	TSet<AActor*> Counted;
	float Weight = 0.f;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Actor = Overlap.GetActor();
		if (!Actor || Counted.Contains(Actor))
		{
			continue;
		}
		Counted.Add(Actor);
		if (const AMythPhysicsProp* Prop = Cast<AMythPhysicsProp>(Actor))
		{
			if (!Prop->IsHeld() && !Prop->IsBroken())
			{
				Weight += Prop->GetPlateWeight();
			}
		}
		else if (Cast<APawn>(Actor))
		{
			Weight += 50.f;
		}
	}
	return Weight;
}

void AMythWeightPlate::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	MeasureAccumulator += DeltaSeconds;
	if (MeasureAccumulator >= 0.15f)
	{
		MeasureAccumulator = 0.f;
		CurrentWeight = MeasureWeight();
		const bool bNowPressed = CurrentWeight >= RequiredWeight;
		if (bNowPressed != bPressed)
		{
			bPressed = bNowPressed;
			MythSwitch::Broadcast(Targets, bPressed, this);
			AMythBurst::Spawn(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, 20.f), bPressed ? MythPalette::Ichor : MythPalette::MarbleDark, 60.f, 0.25f, bPressed ? 6000.f : 0.f);
			if (bPressed)
			{
				UAISense_Hearing::ReportNoiseEvent(GetWorld(), GetActorLocation(), 0.4f, nullptr, 1000.f);
			}
			const FLinearColor RuneColor = MythPalette::Ichor * (bPressed ? 4.f : 0.6f);
			for (UStaticMeshComponent* Rune : Runes)
			{
				if (Rune)
				{
					MythVisuals::Paint(Rune, EMythSurface::Glow, RuneColor);
				}
			}
		}
	}
	const float TargetSink = bPressed ? 1.f : (CurrentWeight > 0.f ? 0.4f : 0.f);
	SinkAlpha = FMath::FInterpTo(SinkAlpha, TargetSink, DeltaSeconds, 8.f);
	PlateTop->SetRelativeLocation(FVector(0.f, 0.f, -6.f * SinkAlpha));
	Light->SetIntensity(300.f + 5000.f * SinkAlpha * (bPressed ? 1.f : 0.3f));
}

FText AMythWeightPlate::GetInteractionPrompt_Implementation(APawn* InteractingPawn) const
{
	if (bPressed)
	{
		return LOCTEXT("PlatePressed", "Нажимная плита: механизм работает");
	}
	return FText::Format(LOCTEXT("PlateIdle", "Нажимная плита: груз {0} из {1}. Героиня слишком лёгкая — принесите камень или ящики"),
		FMath::RoundToInt(CurrentWeight), FMath::RoundToInt(RequiredWeight));
}

// ---------------------------------------------------------------------------
// Fire bowl
// ---------------------------------------------------------------------------

AMythFireBowl::AMythFireBowl()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Health = CreateDefaultSubobject<UMythHealthComponent>(TEXT("Health"));
	// Only fire reaches it, and it never "dies": the component makes Forge Heat target it.
	Health->MaxHealth = 1.0e6f;
	Health->RequiredDamageType = UMythDamageType_Fire::StaticClass();
}

void AMythFireBowl::BeginPlay()
{
	Super::BeginPlay();
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const FRotator Yaw(0.f, Index * 120.f, 0.f);
		MythMechanismParts::Add(this, Root, MythVisuals::Cylinder(), Yaw.RotateVector(FVector(22.f, 0.f, 50.f)), FVector(7.f, 7.f, 105.f), Yaw + FRotator(-14.f, 0.f, 0.f), EMythSurface::Bronze, MythPalette::Bronze * 0.9f, true);
	}
	MythMechanismParts::Add(this, Root, MythVisuals::Cylinder(), FVector(0.f, 0.f, 105.f), FVector(90.f, 90.f, 22.f), FRotator::ZeroRotator, EMythSurface::Bronze, MythPalette::Bronze, true);
	MythMechanismParts::Add(this, Root, MythVisuals::Cylinder(), FVector(0.f, 0.f, 117.f), FVector(96.f, 96.f, 5.f), FRotator::ZeroRotator, EMythSurface::Bronze, MythPalette::Patina, false);
	Coals = MythMechanismParts::Add(this, Root, MythVisuals::Sphere(), FVector(0.f, 0.f, 114.f), FVector(76.f, 76.f, 18.f), FRotator::ZeroRotator, EMythSurface::Plain, MythPalette::Soot, false);
}

void AMythFireBowl::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(Flame))
	{
		Flame->Destroy();
	}
	Super::EndPlay(EndPlayReason);
}

float AMythFireBowl::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	const UClass* Type = DamageEvent.DamageTypeClass;
	if (Type && (Type->IsChildOf(UMythDamageType_Fire::StaticClass()) || Type->IsChildOf(UMythDamageType_Explosive::StaticClass())))
	{
		Light(EventInstigator);
	}
	return Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
}

void AMythFireBowl::Light(AController* InInstigator)
{
	if (bLit)
	{
		return;
	}
	bLit = true;
	const FVector Top = GetActorLocation() + FVector(0.f, 0.f, 120.f);
	Flame = AMythFlame::Spawn(GetWorld(), Top, 55.f, true);
	if (Coals)
	{
		MythVisuals::Tint(Coals, MythPalette::Ember * 5.f);
	}
	AMythBurst::Spawn(GetWorld(), Top, MythPalette::Ember, 90.f, 0.35f, 30000.f);
	MythSwitch::Broadcast(Targets, true, this);
}

FText AMythFireBowl::GetInteractionPrompt_Implementation(APawn* InteractingPawn) const
{
	return bLit ? LOCTEXT("BowlLit", "Жаровня горит")
		: LOCTEXT("BowlCold", "Холодная жаровня: зажгите огнём Искры [Q] или горшком греческого огня");
}

// ---------------------------------------------------------------------------
// Small building
// ---------------------------------------------------------------------------

AMythSmallBuilding::AMythSmallBuilding()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	GateRoot = CreateDefaultSubobject<USceneComponent>(TEXT("GateRoot"));
	GateRoot->SetupAttachment(Root);
	DoorName = LOCTEXT("HutDoor", "Дверь хижины");
}

void AMythSmallBuilding::BeginPlay()
{
	Super::BeginPlay();
	Build();
}

void AMythSmallBuilding::Build()
{
	const float D = Size.X, W = Size.Y, H = Size.Z, T = 40.f;
	const float SideWidth = (W - DoorWidth) * 0.5f;
	const FLinearColor Trim = MythPalette::Marble * 0.85f;
	auto Wall = [this](const FVector& Center, const FVector& Extent, EMythSurface Surface, const FLinearColor& Color)
	{
		return MythMechanismParts::Add(this, Root, MythVisuals::Cube(), Center, Extent, FRotator::ZeroRotator, Surface, Color, true);
	};

	Wall(FVector(0.f, 0.f, 4.f), FVector(D, W, 8.f), EMythSurface::Paving, MythPalette::MarbleDark);
	Wall(FVector(-D * 0.5f + T * 0.5f, 0.f, H * 0.5f), FVector(T, W, H), EMythSurface::Stone, WallColor);
	Wall(FVector(0.f, W * 0.5f - T * 0.5f, H * 0.5f), FVector(D, T, H), EMythSurface::Stone, WallColor);
	Wall(FVector(0.f, -W * 0.5f + T * 0.5f, H * 0.5f), FVector(D, T, H), EMythSurface::Stone, WallColor);
	for (const float Side : { 1.f, -1.f })
	{
		Wall(FVector(D * 0.5f - T * 0.5f, Side * (DoorWidth * 0.5f + SideWidth * 0.5f), H * 0.5f), FVector(T, SideWidth, H), EMythSurface::Stone, WallColor);
		// Marble jambs frame the entrance.
		Wall(FVector(D * 0.5f + 4.f, Side * (DoorWidth * 0.5f + 16.f), DoorHeight * 0.5f), FVector(26.f, 30.f, DoorHeight), EMythSurface::Marble, Trim);
	}
	Wall(FVector(D * 0.5f - T * 0.5f, 0.f, DoorHeight + (H - DoorHeight) * 0.5f), FVector(T, DoorWidth, H - DoorHeight), EMythSurface::Stone, WallColor);
	Wall(FVector(D * 0.5f + 4.f, 0.f, DoorHeight + 14.f), FVector(30.f, DoorWidth + 64.f, 28.f), EMythSurface::Marble, Trim);
	// Roof slab on timber beams.
	Wall(FVector(0.f, 0.f, H + 18.f), FVector(D + 70.f, W + 70.f, 36.f), EMythSurface::Stone, WallColor * 0.8f);
	for (int32 Index = -1; Index <= 1; ++Index)
	{
		MythMechanismParts::Add(this, Root, MythVisuals::Cube(), FVector(Index * D * 0.3f, 0.f, H - 12.f), FVector(22.f, W - T * 2.f, 24.f), FRotator::ZeroRotator, EMythSurface::Wood, MythPalette::Wood, false);
	}

	// A lamp inside so the loot reads from the doorway.
	UPointLightComponent* Lamp = NewObject<UPointLightComponent>(this);
	Lamp->SetupAttachment(Root);
	Lamp->SetRelativeLocation(FVector(-D * 0.2f, 0.f, H - 70.f));
	Lamp->SetLightColor(FLinearColor(1.f, 0.7f, 0.4f));
	Lamp->SetIntensity(2500.f);
	Lamp->SetAttenuationRadius(FMath::Max(D, W));
	Lamp->SetCastShadows(false);
	Lamp->RegisterComponent();
	AddInstanceComponent(Lamp);

	const FVector DoorwayLocal(D * 0.5f - T * 0.5f, 0.f, 8.f);
	if (bPortcullis)
	{
		GateRoot->SetRelativeLocation(DoorwayLocal);
		const int32 Bars = FMath::Max(3, FMath::RoundToInt(DoorWidth / 28.f));
		for (int32 Index = 0; Index < Bars; ++Index)
		{
			const float Y = -DoorWidth * 0.5f + 14.f + (DoorWidth - 28.f) * Index / FMath::Max(1, Bars - 1);
			MythMechanismParts::Add(this, GateRoot, MythVisuals::Cylinder(), FVector(0.f, Y, DoorHeight * 0.5f), FVector(9.f, 9.f, DoorHeight), FRotator::ZeroRotator, EMythSurface::Bronze, MythPalette::Bronze, true);
			MythMechanismParts::Add(this, GateRoot, MythVisuals::Cone(), FVector(0.f, Y, -6.f), FVector(10.f, 10.f, 16.f), FRotator(180.f, 0.f, 0.f), EMythSurface::Bronze, MythPalette::Bronze * 1.3f, false);
		}
		for (const float Z : { 0.3f, 0.75f })
		{
			MythMechanismParts::Add(this, GateRoot, MythVisuals::Cube(), FVector(0.f, 0.f, DoorHeight * Z), FVector(10.f, DoorWidth - 6.f, 10.f), FRotator::ZeroRotator, EMythSurface::Bronze, MythPalette::Patina, true);
		}
	}
	else
	{
		const FTransform DoorTransform = FTransform(DoorwayLocal - FVector(0.f, 0.f, 8.f)) * GetActorTransform();
		AMythDoor* NewDoor = GetWorld()->SpawnActorDeferred<AMythDoor>(AMythDoor::StaticClass(), DoorTransform, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (NewDoor)
		{
			NewDoor->DoorSize = FVector2D(DoorWidth - 8.f, DoorHeight - 6.f);
			NewDoor->RequiredKey = DoorKey;
			NewDoor->KeyName = DoorKeyName;
			NewDoor->PersistentId = DoorPersistentId;
			NewDoor->ObjectName = DoorName;
			NewDoor->RequiredKnowledge = DoorKnowledge;
			NewDoor->KnowledgeHint = DoorKnowledgeHint;
			NewDoor->FinishSpawning(DoorTransform);
			Door = NewDoor;
		}
		SetActorTickEnabled(false);
	}
}

void AMythSmallBuilding::SetSwitchedOn(bool bOn, AActor* Source)
{
	if (!bPortcullis)
	{
		if (AMythDoor* TheDoor = Door.Get())
		{
			TheDoor->SetSwitchedOn(bOn, Source);
		}
		return;
	}
	if (bGateOpen != bOn)
	{
		bGateOpen = bOn;
		UAISense_Hearing::ReportNoiseEvent(GetWorld(), GetActorLocation(), 0.7f, nullptr, 2000.f);
		AMythBurst::Spawn(GetWorld(), GateRoot->GetComponentLocation() + FVector(0.f, 0.f, 20.f), MythPalette::Bronze, 70.f, 0.3f, 0.f);
	}
}

void AMythSmallBuilding::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// The portcullis winds up slowly and drops fast: a held plate matters.
	const float Speed = bGateOpen ? 0.9f : 2.2f;
	GateAlpha = FMath::FInterpConstantTo(GateAlpha, bGateOpen ? 1.f : 0.f, DeltaSeconds, Speed);
	const FVector DoorwayLocal(Size.X * 0.5f - 20.f, 0.f, 8.f);
	GateRoot->SetRelativeLocation(DoorwayLocal + FVector(0.f, 0.f, (DoorHeight - 25.f) * GateAlpha));
}

#undef LOCTEXT_NAMESPACE
