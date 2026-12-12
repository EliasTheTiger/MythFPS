#include "World/Interaction/MythPickup.h"
#include "Player/MythCharacter.h"
#include "Player/MythInventorySubsystem.h"
#include "Combat/MythHealthComponent.h"
#include "Combat/MythSparkPowerComponent.h"
#include "Core/MythFx.h"
#include "Core/MythVisuals.h"
#include "Progression/MythProgressionSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"

#define LOCTEXT_NAMESPACE "MythPickup"

namespace
{
	UStaticMeshComponent* AddPart(AActor* Owner, USceneComponent* Parent, UStaticMesh* Mesh, const FVector& Location, const FVector& SizeCm, const FRotator& Rotation, EMythSurface Surface, const FLinearColor& Color)
	{
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(Owner);
		Part->SetStaticMesh(Mesh);
		Part->SetupAttachment(Parent);
		Part->SetRelativeTransform(FTransform(Rotation, Location, SizeCm / 100.f));
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		Part->RegisterComponent();
		Owner->AddInstanceComponent(Part);
		MythVisuals::Paint(Part, Surface, Color);
		return Part;
	}
}

AMythPickup::AMythPickup()
{
	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	Spinner = CreateDefaultSubobject<USceneComponent>(TEXT("Spinner"));
	Spinner->SetupAttachment(Root);

	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Root);
	Light->SetRelativeLocation(FVector(0.f, 0.f, 30.f));
	Light->SetAttenuationRadius(220.f);
	Light->SetIntensity(1800.f);
	Light->SetCastShadows(false);
}

AMythPickup* AMythPickup::Spawn(UWorld* World, EMythPickupKind InKind, float InAmount, const FVector& Location, const FVector& LaunchVelocity)
{
	if (!World)
	{
		return nullptr;
	}
	AMythPickup* Pickup = World->SpawnActorDeferred<AMythPickup>(AMythPickup::StaticClass(), FTransform(Location), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Pickup)
	{
		return nullptr;
	}
	Pickup->Kind = InKind;
	Pickup->Amount = InAmount;
	Pickup->FinishSpawning(FTransform(Location));
	if (!LaunchVelocity.IsNearlyZero())
	{
		Pickup->Launch(LaunchVelocity);
	}
	return Pickup;
}

FLinearColor AMythPickup::GetColor() const
{
	switch (Kind)
	{
	case EMythPickupKind::Ichor:       return MythPalette::Ichor;
	case EMythPickupKind::Bronze:      return FLinearColor(1.f, 0.55f, 0.2f);
	case EMythPickupKind::Health:      return FLinearColor(1.f, 0.15f, 0.12f);
	case EMythPickupKind::Ammo:        return FLinearColor(0.9f, 0.8f, 0.55f);
	case EMythPickupKind::SparkEnergy: return MythPalette::Ember;
	case EMythPickupKind::Flask:       return MythPalette::DivineGold;
	case EMythPickupKind::Key:         return FLinearColor(1.f, 0.85f, 0.45f);
	case EMythPickupKind::Relic:       return FLinearColor(0.85f, 0.5f, 1.f);
	}
	return FLinearColor::White;
}

void AMythPickup::BeginPlay()
{
	Super::BeginPlay();
	Phase = FMath::FRandRange(0.f, 2.f * PI);
	RestZ = GetActorLocation().Z;
	BuildLook();
	Light->SetLightColor(GetColor());
	if (Kind == EMythPickupKind::Relic || Kind == EMythPickupKind::Key || Kind == EMythPickupKind::Flask)
	{
		Light->SetIntensity(4500.f);
		Light->SetAttenuationRadius(380.f);
	}
	SetLifeSpan(Kind == EMythPickupKind::Ichor || Kind == EMythPickupKind::Health || Kind == EMythPickupKind::Ammo ? 120.f : 0.f);
}

void AMythPickup::BuildLook()
{
	const FLinearColor Color = GetColor();
	switch (Kind)
	{
	case EMythPickupKind::Ichor:
		// A crystal of solidified god-blood.
		AddPart(this, Spinner, MythVisuals::Cube(), FVector(0.f, 0.f, 22.f), FVector(11.f, 11.f, 11.f), FRotator(45.f, 0.f, 45.f), EMythSurface::Glow, Color * 4.f);
		AddPart(this, Spinner, MythVisuals::Cone(), FVector(0.f, 0.f, 32.f), FVector(9.f, 9.f, 12.f), FRotator::ZeroRotator, EMythSurface::Glow, Color * 3.f);
		break;
	case EMythPickupKind::Bronze:
		AddPart(this, Spinner, MythVisuals::Cube(), FVector(0.f, 0.f, 20.f), FVector(26.f, 12.f, 8.f), FRotator(0.f, 0.f, 0.f), EMythSurface::Bronze, MythPalette::Bronze * 1.4f);
		AddPart(this, Spinner, MythVisuals::Cube(), FVector(0.f, 0.f, 26.f), FVector(20.f, 8.f, 4.f), FRotator::ZeroRotator, EMythSurface::Glow, Color * 1.5f);
		break;
	case EMythPickupKind::Health:
		// A split pomegranate: the fruit of Persephone, glowing seeds.
		AddPart(this, Spinner, MythVisuals::Sphere(), FVector(0.f, 0.f, 22.f), FVector(20.f, 20.f, 18.f), FRotator::ZeroRotator, EMythSurface::Plain, FLinearColor(0.45f, 0.05f, 0.06f));
		AddPart(this, Spinner, MythVisuals::Sphere(), FVector(6.f, 0.f, 24.f), FVector(12.f, 12.f, 12.f), FRotator::ZeroRotator, EMythSurface::Glow, Color * 3.f);
		AddPart(this, Spinner, MythVisuals::Cone(), FVector(0.f, 0.f, 34.f), FVector(6.f, 6.f, 6.f), FRotator::ZeroRotator, EMythSurface::Plain, FLinearColor(0.3f, 0.04f, 0.04f));
		break;
	case EMythPickupKind::Ammo:
		// Leather quiver with bolts.
		AddPart(this, Spinner, MythVisuals::Cylinder(), FVector(0.f, 0.f, 22.f), FVector(14.f, 14.f, 28.f), FRotator(0.f, 0.f, 15.f), EMythSurface::Leather, FLinearColor(0.35f, 0.2f, 0.1f));
		for (int32 Index = 0; Index < 3; ++Index)
		{
			AddPart(this, Spinner, MythVisuals::Cylinder(), FVector(-3.f + Index * 3.f, 0.f, 40.f), FVector(1.5f, 1.5f, 22.f), FRotator(0.f, 0.f, 15.f), EMythSurface::Wood, MythPalette::Wood);
			AddPart(this, Spinner, MythVisuals::Cone(), FVector(-3.f + Index * 3.f, -3.f, 52.f), FVector(3.f, 3.f, 5.f), FRotator(0.f, 0.f, 15.f), EMythSurface::Bronze, MythPalette::Bronze);
		}
		break;
	case EMythPickupKind::SparkEnergy:
		AddPart(this, Spinner, MythVisuals::Sphere(), FVector(0.f, 0.f, 28.f), FVector(14.f, 14.f, 14.f), FRotator::ZeroRotator, EMythSurface::Glow, Color * 6.f);
		AddPart(this, Spinner, MythVisuals::Sphere(), FVector(0.f, 0.f, 28.f), FVector(24.f, 24.f, 24.f), FRotator::ZeroRotator, EMythSurface::Glow, Color * 0.6f);
		break;
	case EMythPickupKind::Flask:
		// Clay flask of nectar sealed with wax.
		AddPart(this, Spinner, MythVisuals::Sphere(), FVector(0.f, 0.f, 20.f), FVector(20.f, 20.f, 22.f), FRotator::ZeroRotator, EMythSurface::Stone, FLinearColor(0.6f, 0.32f, 0.16f));
		AddPart(this, Spinner, MythVisuals::Cylinder(), FVector(0.f, 0.f, 36.f), FVector(8.f, 8.f, 14.f), FRotator::ZeroRotator, EMythSurface::Stone, FLinearColor(0.55f, 0.3f, 0.15f));
		AddPart(this, Spinner, MythVisuals::Cylinder(), FVector(0.f, 0.f, 20.f), FVector(21.f, 21.f, 4.f), FRotator::ZeroRotator, EMythSurface::Glow, Color * 2.5f);
		AddPart(this, Spinner, MythVisuals::Cylinder(), FVector(0.f, 0.f, 45.f), FVector(9.f, 9.f, 4.f), FRotator::ZeroRotator, EMythSurface::Plain, FLinearColor(0.5f, 0.08f, 0.05f));
		break;
	case EMythPickupKind::Key:
		AddPart(this, Spinner, MythVisuals::Cylinder(), FVector(0.f, 0.f, 30.f), FVector(4.f, 4.f, 34.f), FRotator(0.f, 0.f, 90.f), EMythSurface::Bronze, MythPalette::Bronze * 1.6f);
		AddPart(this, Spinner, MythVisuals::Cylinder(), FVector(0.f, -20.f, 30.f), FVector(14.f, 14.f, 3.f), FRotator(0.f, 0.f, 90.f), EMythSurface::Bronze, MythPalette::Bronze * 1.6f);
		AddPart(this, Spinner, MythVisuals::Cube(), FVector(0.f, 14.f, 24.f), FVector(3.f, 4.f, 9.f), FRotator::ZeroRotator, EMythSurface::Bronze, MythPalette::Bronze * 1.6f);
		AddPart(this, Spinner, MythVisuals::Cube(), FVector(0.f, 8.f, 25.f), FVector(3.f, 3.f, 7.f), FRotator::ZeroRotator, EMythSurface::Bronze, MythPalette::Bronze * 1.6f);
		break;
	case EMythPickupKind::Relic:
		AddPart(this, Spinner, MythVisuals::Cube(), FVector(0.f, 0.f, 32.f), FVector(16.f, 16.f, 16.f), FRotator(45.f, 0.f, 45.f), EMythSurface::Bronze, MythPalette::DivineGold);
		AddPart(this, Spinner, MythVisuals::Sphere(), FVector(0.f, 0.f, 32.f), FVector(10.f, 10.f, 10.f), FRotator::ZeroRotator, EMythSurface::Glow, Color * 5.f);
		AddPart(this, Spinner, MythVisuals::Cylinder(), FVector(0.f, 0.f, 32.f), FVector(34.f, 34.f, 1.f), FRotator(70.f, 0.f, 0.f), EMythSurface::Glow, Color * 2.f);
		break;
	}
}

void AMythPickup::Launch(const FVector& InVelocity)
{
	Velocity = InVelocity;
	bFalling = true;
}

void AMythPickup::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	Phase += DeltaSeconds;

	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const AMythCharacter* Hero = Cast<AMythCharacter>(Player);
	const bool bHeroAlive = Hero && !Hero->IsDead();

	// Magnet: after the spill settles, fly to the heroine when she comes close.
	if (bHeroAlive && Age > 0.6f)
	{
		const FVector Target = Player->GetActorLocation();
		const float Distance = FVector::Dist(Target, GetActorLocation());
		if (!bAttracted && Distance < MagnetRadius && Age > MagnetBlockedUntil)
		{
			bAttracted = true;
		}
		if (bAttracted)
		{
			if (Distance < 75.f)
			{
				if (TryCollect(Player))
				{
					return;
				}
				bAttracted = false; // cannot carry it now: stay put
				MagnetBlockedUntil = Age + 4.f;
				bFalling = true;
				Velocity = (GetActorLocation() - Target).GetSafeNormal2D() * 250.f + FVector(0.f, 0.f, 200.f);
			}
			else
			{
				const float Speed = FMath::Min(2400.f, 500.f + (Age - 0.6f) * 900.f + (MagnetRadius - Distance) * 4.f);
				SetActorLocation(GetActorLocation() + (Target - GetActorLocation()).GetSafeNormal() * FMath::Min(Distance, Speed * DeltaSeconds));
				Spinner->AddLocalRotation(FRotator(0.f, 540.f * DeltaSeconds, 0.f));
				return;
			}
		}
	}

	if (bFalling)
	{
		Velocity.Z -= 1400.f * DeltaSeconds;
		const FVector Start = GetActorLocation();
		const FVector End = Start + Velocity * DeltaSeconds;
		FHitResult Hit;
		FCollisionObjectQueryParams Objects;
		Objects.AddObjectTypesToQuery(ECC_WorldStatic);
		Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(MythPickupFall), false, this);
		if (GetWorld()->LineTraceSingleByObjectType(Hit, Start, End - FVector(0.f, 0.f, 4.f), Objects, Params))
		{
			if (Hit.ImpactNormal.Z > 0.6f)
			{
				SetActorLocation(Hit.ImpactPoint + FVector(0.f, 0.f, 2.f));
				bFalling = false;
				RestZ = GetActorLocation().Z;
				Velocity = FVector::ZeroVector;
			}
			else
			{
				// Bounce off walls.
				Velocity = FMath::GetReflectionVector(Velocity, Hit.ImpactNormal) * 0.4f;
				SetActorLocation(Hit.ImpactPoint + Hit.ImpactNormal * 4.f);
			}
		}
		else
		{
			SetActorLocation(End);
		}
		if (Age > 6.f && bFalling && GetActorLocation().Z < -5000.f)
		{
			Destroy(); // fell off the cliff
			return;
		}
	}

	// Idle: bob and spin.
	Spinner->SetRelativeLocation(FVector(0.f, 0.f, 6.f + 5.f * FMath::Sin(Phase * 2.4f)));
	Spinner->AddLocalRotation(FRotator(0.f, 90.f * DeltaSeconds, 0.f));
	Light->SetIntensity((Kind == EMythPickupKind::Relic || Kind == EMythPickupKind::Key || Kind == EMythPickupKind::Flask ? 4500.f : 1800.f) * (0.8f + 0.2f * FMath::Sin(Phase * 3.f)));
}

bool AMythPickup::TryCollect(APawn* Collector)
{
	AMythCharacter* Hero = Cast<AMythCharacter>(Collector);
	if (!Hero)
	{
		return false;
	}
	UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this);
	UMythInventorySubsystem* Inventory = UMythInventorySubsystem::Get(this);
	const float Now = GetWorld()->GetTimeSeconds();

	switch (Kind)
	{
	case EMythPickupKind::Ichor:
		if (Progression)
		{
			Progression->AddIchor(FMath::RoundToInt(Amount));
			Progression->Toast(FText::Format(LOCTEXT("Ichor", "+{0} ихора"), FMath::RoundToInt(Amount)), MythPalette::Ichor);
		}
		break;
	case EMythPickupKind::Bronze:
		if (Progression)
		{
			Progression->AddBronze(FMath::Max(1, FMath::RoundToInt(Amount)));
			Progression->Toast(LOCTEXT("Bronze", "Найдена небесная бронза"), MythPalette::Bronze);
		}
		break;
	case EMythPickupKind::Health:
		if (Hero->GetHealth()->GetHealthFraction() >= 0.999f)
		{
			return false; // leave it for later
		}
		Hero->GetHealth()->Heal(Amount);
		break;
	case EMythPickupKind::Ammo:
		Hero->GiveAmmoFraction(Amount / 100.f);
		if (Progression)
		{
			Progression->Toast(LOCTEXT("Ammo", "Боезапас пополнен"), FLinearColor(0.9f, 0.8f, 0.55f));
		}
		break;
	case EMythPickupKind::SparkEnergy:
		Hero->GetSparkPower()->AddEnergy(Amount);
		break;
	case EMythPickupKind::Flask:
		if (!Inventory || !Inventory->AddFlask(1))
		{
			if (Progression && Now - LastFullWarningTime > 4.f)
			{
				LastFullWarningTime = Now;
				Progression->Toast(LOCTEXT("FlasksFull", "Больше фляг не унести (3/3). Выпейте одну: [H]"), FLinearColor(0.8f, 0.7f, 0.5f));
			}
			return false;
		}
		if (Progression)
		{
			Progression->Toast(FText::Format(LOCTEXT("Flask", "Фляга нектара ({0}/{1}). [H] — выпить"), Inventory->GetFlasks(), Inventory->GetMaxFlasks()), MythPalette::DivineGold);
		}
		break;
	case EMythPickupKind::Key:
		if (Inventory)
		{
			Inventory->AddKey(KeyId, KeyName);
		}
		if (Progression)
		{
			Progression->Toast(FText::Format(LOCTEXT("Key", "Получено: {0}"), KeyName), FLinearColor(1.f, 0.85f, 0.45f));
		}
		break;
	case EMythPickupKind::Relic:
		if (Progression && !Progression->GrantRandomRelic())
		{
			Progression->AddBronze(2);
			Progression->Toast(LOCTEXT("RelicBronze", "Все реликвии уже собраны: +2 небесной бронзы"), MythPalette::Bronze);
		}
		break;
	}
	AMythBurst::Spawn(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, 25.f), GetColor(), 30.f, 0.2f, 2500.f);
	Destroy();
	return true;
}

// ---------------------------------------------------------------------------
// Loot tables
// ---------------------------------------------------------------------------

FVector MythLoot::RandomSpill(const FVector& Forward, float Strength)
{
	const FVector Flat = Forward.GetSafeNormal2D();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Flat);
	return (Flat * FMath::FRandRange(180.f, 380.f) + Side * FMath::FRandRange(-220.f, 220.f) + FVector(0.f, 0.f, FMath::FRandRange(420.f, 620.f))) * Strength;
}

void MythLoot::SpawnChestLoot(UWorld* World, const FVector& Origin, const FVector& Forward, EMythLootTier Tier)
{
	auto Drop = [&](EMythPickupKind Kind, float Amount)
	{
		AMythPickup::Spawn(World, Kind, Amount, Origin, RandomSpill(Forward));
	};

	switch (Tier)
	{
	case EMythLootTier::Common:
	{
		const int32 Crystals = FMath::RandRange(3, 5);
		for (int32 Index = 0; Index < Crystals; ++Index)
		{
			Drop(EMythPickupKind::Ichor, FMath::RandRange(8, 14));
		}
		if (FMath::FRand() < 0.6f) { Drop(EMythPickupKind::Ammo, 25.f); }
		if (FMath::FRand() < 0.4f) { Drop(EMythPickupKind::Health, 30.f); }
		if (FMath::FRand() < 0.25f) { Drop(EMythPickupKind::Flask, 1.f); }
		break;
	}
	case EMythLootTier::Rare:
	{
		for (int32 Index = 0; Index < 6; ++Index)
		{
			Drop(EMythPickupKind::Ichor, FMath::RandRange(16, 24));
		}
		Drop(EMythPickupKind::Ammo, 50.f);
		Drop(EMythPickupKind::Flask, 1.f);
		Drop(EMythPickupKind::SparkEnergy, 60.f);
		if (FMath::FRand() < 0.5f) { Drop(EMythPickupKind::Bronze, 1.f); }
		break;
	}
	case EMythLootTier::Divine:
	{
		Drop(EMythPickupKind::Relic, 1.f);
		Drop(EMythPickupKind::Bronze, 1.f);
		Drop(EMythPickupKind::Flask, 1.f);
		for (int32 Index = 0; Index < 8; ++Index)
		{
			Drop(EMythPickupKind::Ichor, FMath::RandRange(14, 20));
		}
		Drop(EMythPickupKind::SparkEnergy, 100.f);
		break;
	}
	}
}

void MythLoot::SpawnBreakableLoot(UWorld* World, const FVector& Origin, bool bCrate)
{
	const FVector Up = Origin + FVector(0.f, 0.f, 40.f);
	const float Roll = FMath::FRand();
	if (bCrate)
	{
		if (Roll < 0.45f)
		{
			const int32 Count = FMath::RandRange(1, 2);
			for (int32 Index = 0; Index < Count; ++Index)
			{
				AMythPickup::Spawn(World, EMythPickupKind::Ichor, FMath::RandRange(5, 9), Up, RandomSpill(FMath::VRand(), 0.7f));
			}
		}
		else if (Roll < 0.65f)
		{
			AMythPickup::Spawn(World, EMythPickupKind::Ammo, 15.f, Up, RandomSpill(FMath::VRand(), 0.7f));
		}
		else if (Roll < 0.78f)
		{
			AMythPickup::Spawn(World, EMythPickupKind::Health, 20.f, Up, RandomSpill(FMath::VRand(), 0.7f));
		}
	}
	else if (Roll < 0.35f)
	{
		AMythPickup::Spawn(World, EMythPickupKind::Ichor, FMath::RandRange(4, 8), Up, RandomSpill(FMath::VRand(), 0.6f));
	}
}

#undef LOCTEXT_NAMESPACE
