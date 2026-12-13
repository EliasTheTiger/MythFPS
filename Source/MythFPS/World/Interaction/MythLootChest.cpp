#include "World/Interaction/MythLootChest.h"
#include "World/Interaction/MythMechanisms.h"
#include "Player/MythInventorySubsystem.h"
#include "Core/MythFx.h"
#include "Core/MythVisuals.h"
#include "Progression/MythProgressionSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"

#define LOCTEXT_NAMESPACE "MythLootChest"

AMythLootChest::AMythLootChest()
{
	PrimaryActorTick.bCanEverTick = true;
	ActionText = LOCTEXT("Open", "Открыть");
	ObjectName = LOCTEXT("Coffer", "Глиняный ларец");
	KeyName = LOCTEXT("Key", "ключ");
	GlowIntensity = 2500.f;

	LidHinge = CreateDefaultSubobject<USceneComponent>(TEXT("LidHinge"));
	LidHinge->SetupAttachment(Root);
}

void AMythLootChest::BeginPlay()
{
	FLinearColor BodyColor, TrimColor, SeamColor;
	EMythSurface BodySurface, TrimSurface;
	switch (Tier)
	{
	case EMythLootTier::Rare:
		BoxSize = FVector(80.f, 120.f, 62.f);
		BodySurface = EMythSurface::Wood;  BodyColor = MythPalette::Wood * 1.1f;
		TrimSurface = EMythSurface::Bronze; TrimColor = MythPalette::Bronze;
		SeamColor = MythPalette::Ichor;
		if (ObjectName.EqualTo(LOCTEXT("Coffer", "Глиняный ларец"))) { ObjectName = LOCTEXT("Guild", "Сундук Гильдии"); }
		break;
	case EMythLootTier::Divine:
		BoxSize = FVector(90.f, 140.f, 70.f);
		BodySurface = EMythSurface::Marble; BodyColor = MythPalette::Marble;
		TrimSurface = EMythSurface::Bronze; TrimColor = MythPalette::DivineGold * 0.8f;
		SeamColor = MythPalette::DivineGold;
		if (ObjectName.EqualTo(LOCTEXT("Coffer", "Глиняный ларец"))) { ObjectName = LOCTEXT("Reliquary", "Реликварий павшего бога"); }
		break;
	default:
		BoxSize = FVector(60.f, 85.f, 48.f);
		BodySurface = EMythSurface::Stone; BodyColor = FLinearColor(0.55f, 0.3f, 0.16f);
		TrimSurface = EMythSurface::Leather; TrimColor = FLinearColor(0.3f, 0.18f, 0.09f);
		SeamColor = FLinearColor(1.f, 0.75f, 0.4f);
		break;
	}
	GlowColor = SeamColor;
	GlowIntensity = Tier == EMythLootTier::Divine ? 9000.f : (Tier == EMythLootTier::Rare ? 4000.f : 1500.f);

	const FVector B = BoxSize;
	BaseMesh->SetStaticMesh(MythVisuals::Cube());
	BaseMesh->SetRelativeLocation(FVector(0.f, 0.f, B.Z * 0.5f));
	BaseMesh->SetRelativeScale3D(B / 100.f);
	MythVisuals::Paint(BaseMesh, BodySurface, BodyColor);

	// Bands, feet and a glowing seam that tells the tier from afar.
	for (const float Y : { -0.36f, 0.36f })
	{
		MythMechanismParts::Add(this, Root, MythVisuals::Cube(), FVector(0.f, B.Y * Y, B.Z * 0.5f), FVector(B.X + 4.f, 9.f, B.Z + 2.f), FRotator::ZeroRotator, TrimSurface, TrimColor, false);
	}
	for (const float X : { -0.42f, 0.42f })
	{
		for (const float Y : { -0.44f, 0.44f })
		{
			MythMechanismParts::Add(this, Root, MythVisuals::Cube(), FVector(B.X * X, B.Y * Y, 3.f), FVector(12.f, 12.f, 8.f), FRotator::ZeroRotator, TrimSurface, TrimColor * 0.8f, false);
		}
	}
	MythMechanismParts::Add(this, Root, MythVisuals::Cube(), FVector(0.f, 0.f, B.Z - 1.f), FVector(B.X + 1.f, B.Y + 1.f, 3.f), FRotator::ZeroRotator, EMythSurface::Glow, SeamColor * 3.f, false);
	if (Tier == EMythLootTier::Divine)
	{
		// Gilded horns of the altar on the corners.
		for (const float Y : { -0.5f, 0.5f })
		{
			MythMechanismParts::Add(this, Root, MythVisuals::Cone(), FVector(0.f, B.Y * Y, B.Z + 14.f), FVector(16.f, 16.f, 26.f), FRotator::ZeroRotator, EMythSurface::Bronze, MythPalette::DivineGold, false);
		}
	}

	// Lid hinged at the back edge (-X); the front faces +X.
	LidHinge->SetRelativeLocation(FVector(-B.X * 0.5f, 0.f, B.Z));
	MythMechanismParts::Add(this, LidHinge, MythVisuals::Cube(), FVector(B.X * 0.5f, 0.f, 7.f), FVector(B.X + 4.f, B.Y + 4.f, 14.f), FRotator::ZeroRotator, BodySurface, BodyColor * 0.9f, true);
	MythMechanismParts::Add(this, LidHinge, MythVisuals::Cube(), FVector(B.X * 0.5f, 0.f, 15.f), FVector(B.X * 0.7f, B.Y * 0.8f, 4.f), FRotator::ZeroRotator, TrimSurface, TrimColor, false);
	MythMechanismParts::Add(this, LidHinge, MythVisuals::Cube(), FVector(B.X + 3.f, 0.f, 0.f), FVector(6.f, 18.f, 22.f), FRotator::ZeroRotator, EMythSurface::Bronze, MythPalette::Bronze * 1.4f, false);

	Glow->SetRelativeLocation(FVector(B.X * 0.8f, 0.f, B.Z + 60.f));
	Glow->SetAttenuationRadius(Tier == EMythLootTier::Divine ? 700.f : 400.f);
	Super::BeginPlay();
}

FText AMythLootChest::GetInteractionPrompt_Implementation(APawn* InteractingPawn) const
{
	if (bUsed)
	{
		return Super::GetInteractionPrompt_Implementation(InteractingPawn);
	}
	if (bSealed)
	{
		if (SealRelay)
		{
			return FText::Format(LOCTEXT("SealedProgress", "{0}: {1} ({2} из {3})"), ObjectName, SealedHint, SealRelay->GetActiveInputs(), SealRelay->RequiredInputs);
		}
		return FText::Format(LOCTEXT("Sealed", "{0}: {1}"), ObjectName, SealedHint);
	}
	if (!RequiredKey.IsNone())
	{
		const UMythInventorySubsystem* Inventory = UMythInventorySubsystem::Get(this);
		if (!Inventory || !Inventory->HasKey(RequiredKey))
		{
			return FText::Format(LOCTEXT("NeedKey", "{0}: заперт. Нужен {1}"), ObjectName, KeyName);
		}
		return FText::Format(LOCTEXT("UseKey", "[E] Отпереть ({0}): {1}"), KeyName, ObjectName);
	}
	return Super::GetInteractionPrompt_Implementation(InteractingPawn);
}

bool AMythLootChest::CanInteract_Implementation(APawn* InteractingPawn) const
{
	if (!Super::CanInteract_Implementation(InteractingPawn) || bSealed)
	{
		return false;
	}
	if (!RequiredKey.IsNone())
	{
		const UMythInventorySubsystem* Inventory = UMythInventorySubsystem::Get(this);
		return Inventory && Inventory->HasKey(RequiredKey);
	}
	return true;
}

void AMythLootChest::SetSwitchedOn(bool bOn, AActor* Source)
{
	if (bOn && bSealed && !bUsed)
	{
		bSealed = false;
		AMythBurst::Spawn(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, BoxSize.Z + 20.f), GlowColor, 120.f, 0.5f, 40000.f);
		if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
		{
			Progression->Toast(FText::Format(LOCTEXT("Unsealed", "{0} больше не запечатан"), ObjectName), GlowColor);
		}
	}
}

void AMythLootChest::OnInteract(APawn* InteractingPawn, UMythProgressionSubsystem* Progression)
{
	if (!RequiredKey.IsNone())
	{
		if (UMythInventorySubsystem* Inventory = UMythInventorySubsystem::Get(this))
		{
			Inventory->ConsumeKey(RequiredKey);
		}
	}
	const FVector Mouth = GetActorLocation() + FVector(0.f, 0.f, BoxSize.Z + 25.f);
	MythLoot::SpawnChestLoot(GetWorld(), Mouth, GetActorForwardVector(), Tier);
	if (!ContainedKey.IsNone())
	{
		AMythPickup* KeyPickup = GetWorld()->SpawnActorDeferred<AMythPickup>(AMythPickup::StaticClass(), FTransform(Mouth), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (KeyPickup)
		{
			KeyPickup->Kind = EMythPickupKind::Key;
			KeyPickup->KeyId = ContainedKey;
			KeyPickup->KeyName = ContainedKeyName;
			KeyPickup->FinishSpawning(FTransform(Mouth));
			KeyPickup->Launch(MythLoot::RandomSpill(GetActorForwardVector(), 0.8f));
		}
	}
	if (Progression)
	{
		Progression->AddExperience(Tier == EMythLootTier::Divine ? 60 : (Tier == EMythLootTier::Rare ? 25 : 8));
	}
	AMythBurst::Spawn(GetWorld(), Mouth, GlowColor, Tier == EMythLootTier::Divine ? 160.f : 70.f, 0.4f, 25000.f);
}

void AMythLootChest::OnUsedStateChanged(bool bInstant)
{
	Super::OnUsedStateChanged(bInstant);
	if (bInstant)
	{
		LidAlpha = 1.f;
		LidHinge->SetRelativeRotation(FRotator(105.f, 0.f, 0.f));
	}
	else
	{
		bOpening = true;
	}
}

void AMythLootChest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bOpening)
	{
		LidAlpha = FMath::Min(1.f, LidAlpha + DeltaSeconds * 2.2f);
		// Pitch up around the back hinge: the lid swings back over -X.
		LidHinge->SetRelativeRotation(FRotator(105.f * FMath::InterpEaseOut(0.f, 1.f, LidAlpha, 3.f), 0.f, 0.f));
		bOpening = LidAlpha < 1.f;
	}
	else if (!bUsed)
	{
		// Unopened chests breathe so they catch the eye.
		Pulse += DeltaSeconds;
		Glow->SetIntensity(GlowIntensity * (bSealed ? 0.35f : (0.75f + 0.25f * FMath::Sin(Pulse * 2.5f))));
	}
}

#undef LOCTEXT_NAMESPACE
