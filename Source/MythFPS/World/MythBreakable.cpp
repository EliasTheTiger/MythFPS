#include "World/MythBreakable.h"
#include "World/MythIchorPool.h"
#include "World/Interaction/MythPickup.h"
#include "Combat/MythHealthComponent.h"
#include "Combat/MythDamageTypes.h"
#include "Core/MythFx.h"
#include "Core/MythVisuals.h"
#include "Components/StaticMeshComponent.h"
#include "Perception/AISense_Hearing.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "Core/MythAudio.h"

AMythBreakable::AMythBreakable()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Health = CreateDefaultSubobject<UMythHealthComponent>(TEXT("Health"));
}

void AMythBreakable::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	switch (Kind)
	{
	case EMythBreakableKind::Column:
		Health->MaxHealth = 220.f;
		Health->RequiredDamageType = UMythDamageType_Explosive::StaticClass();
		break;
	case EMythBreakableKind::Amphora:
		Health->MaxHealth = 8.f;
		Health->RequiredDamageType = nullptr;
		break;
	case EMythBreakableKind::Crate:
		Health->MaxHealth = 45.f;
		Health->RequiredDamageType = nullptr;
		break;
	}
}

void AMythBreakable::BeginPlay()
{
	Super::BeginPlay();
	BuildPieces();
	Health->OnDeath.AddDynamic(this, &AMythBreakable::HandleBroken);
}

UStaticMeshComponent* AMythBreakable::AddPiece(UStaticMesh* Mesh, const FVector& Location, const FVector& Scale, const FRotator& Rotation)
{
	UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(this);
	Piece->SetStaticMesh(Mesh);
	Piece->SetupAttachment(Root);
	Piece->SetRelativeTransform(FTransform(Rotation, Location, Scale));
	Piece->SetCollisionProfileName(TEXT("BlockAll"));
	// Dynamic object type so radial damage (explosions) finds the intact prop.
	Piece->SetCollisionObjectType(ECC_WorldDynamic);
	Piece->RegisterComponent();
	AddInstanceComponent(Piece);
	Pieces.Add(Piece);
	return Piece;
}

void AMythBreakable::BuildPieces()
{
	if (bBuilt)
	{
		return;
	}
	bBuilt = true;

	switch (Kind)
	{
	case EMythBreakableKind::Column:
	{
		// Plinth, drums and a capital: each drum falls separately.
		const float Diameter = Radius * 2.f;
		if (UStaticMesh* DrumMesh = MythVisuals::ArtMesh(TEXT("SM_ColumnShaft")))
		{
			const float S = Radius / 50.f;
			UStaticMeshComponent* Base = AddPiece(MythVisuals::ArtMesh(TEXT("SM_ColumnBase")), FVector::ZeroVector, FVector(S));
			MythVisuals::Paint(Base, EMythSurface::Marble, MythPalette::Marble * 0.85f);
			const int32 Drums = FMath::Max(2, FMath::RoundToInt(Height / 110.f));
			const float DrumHeight = Height / Drums;
			for (int32 Index = 0; Index < Drums; ++Index)
			{
				UStaticMeshComponent* Drum = AddPiece(DrumMesh, FVector(0.f, 0.f, 26.f * S + DrumHeight * Index), FVector(S, S, (DrumHeight - 1.5f) / 100.f), FRotator(0.f, Index * 17.f, 0.f));
				MythVisuals::Paint(Drum, EMythSurface::Marble, MythPalette::Marble * (0.94f + 0.03f * (Index % 3)));
			}
			const float Top = 26.f * S + Height;
			UStaticMeshComponent* Echinus = AddPiece(MythVisuals::ArtMesh(TEXT("SM_CapitalEchinus")), FVector(0.f, 0.f, Top), FVector(S));
			MythVisuals::Paint(Echinus, EMythSurface::Marble, MythPalette::Marble * 0.95f);
			UStaticMeshComponent* Abacus = AddPiece(MythVisuals::ArtMesh(TEXT("SM_CapitalAbacus")), FVector(0.f, 0.f, Top + 41.f * S), FVector(S));
			MythVisuals::Paint(Abacus, EMythSurface::Marble, MythPalette::Marble * 0.9f);
			break;
		}
		UStaticMeshComponent* Plinth = AddPiece(MythVisuals::Cube(), FVector(0.f, 0.f, 15.f), FVector(Diameter * 1.3f / 100.f, Diameter * 1.3f / 100.f, 0.3f));
		MythVisuals::Paint(Plinth, EMythSurface::Marble, MythPalette::Marble * 0.85f);
		const int32 Drums = FMath::Max(2, FMath::RoundToInt(Height / 110.f));
		const float DrumHeight = Height / Drums;
		for (int32 Index = 0; Index < Drums; ++Index)
		{
			const FRotator Twist(0.f, Index * 17.f, 0.f);
			UStaticMeshComponent* Drum = AddPiece(MythVisuals::Cylinder(), FVector(0.f, 0.f, 30.f + DrumHeight * (Index + 0.5f)), FVector(Diameter / 100.f, Diameter / 100.f, (DrumHeight - 3.f) / 100.f), Twist);
			MythVisuals::Paint(Drum, EMythSurface::Marble, MythPalette::Marble);
		}
		UStaticMeshComponent* Capital = AddPiece(MythVisuals::Cube(), FVector(0.f, 0.f, 30.f + Height + 15.f), FVector(Diameter * 1.4f / 100.f, Diameter * 1.4f / 100.f, 0.3f));
		MythVisuals::Paint(Capital, EMythSurface::Marble, MythPalette::Marble * 0.9f);
		break;
	}
	case EMythBreakableKind::Amphora:
	{
		if (UStaticMesh* AmphoraMesh = MythVisuals::ArtMesh(TEXT("SM_Amphora")))
		{
			UStaticMeshComponent* Jar = AddPiece(AmphoraMesh, FVector::ZeroVector, FVector(1.f), FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f));
			MythVisuals::Paint(Jar, EMythSurface::Stone, FLinearColor(0.55f, 0.25f, 0.12f));
			break;
		}
		UStaticMeshComponent* Body = AddPiece(MythVisuals::Sphere(), FVector(0.f, 0.f, 45.f), FVector(0.6f, 0.6f, 0.85f));
		MythVisuals::Paint(Body, EMythSurface::Stone, FLinearColor(0.55f, 0.25f, 0.12f));
		UStaticMeshComponent* Neck = AddPiece(MythVisuals::Cylinder(), FVector(0.f, 0.f, 92.f), FVector(0.22f, 0.22f, 0.25f));
		MythVisuals::Paint(Neck, EMythSurface::Stone, FLinearColor(0.5f, 0.22f, 0.1f));
		UStaticMeshComponent* Band = AddPiece(MythVisuals::Cylinder(), FVector(0.f, 0.f, 50.f), FVector(0.62f, 0.62f, 0.06f));
		MythVisuals::Paint(Band, EMythSurface::Plain, MythPalette::Soot);
		break;
	}
	case EMythBreakableKind::Crate:
	{
		for (int32 Index = 0; Index < 4; ++Index)
		{
			UStaticMeshComponent* Plank = AddPiece(MythVisuals::Cube(), FVector(0.f, 0.f, 12.f + Index * 25.f), FVector(1.f, 1.f, 0.23f), FRotator(0.f, Index % 2 ? 0.f : 90.f, 0.f));
			MythVisuals::Paint(Plank, EMythSurface::Wood, MythPalette::Wood);
		}
		UStaticMeshComponent* Strap = AddPiece(MythVisuals::Cube(), FVector(0.f, 0.f, 50.f), FVector(1.02f, 0.12f, 1.02f));
		MythVisuals::Paint(Strap, EMythSurface::Bronze, MythPalette::Bronze);
		break;
	}
	}
}

float AMythBreakable::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (bBroken)
	{
		return 0.f;
	}
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		LastHitLocation = static_cast<const FPointDamageEvent&>(DamageEvent).HitInfo.ImpactPoint;
		LastHitStrength = 0.6f;
	}
	else if (DamageEvent.IsOfType(FRadialDamageEvent::ClassID))
	{
		LastHitLocation = static_cast<const FRadialDamageEvent&>(DamageEvent).Origin;
		LastHitStrength = 1.5f;
	}
	else if (DamageCauser)
	{
		LastHitLocation = DamageCauser->GetActorLocation();
		LastHitStrength = 1.f;
	}
	return Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
}

void AMythBreakable::HandleBroken(UMythHealthComponent* HealthComponent, AController* Killer)
{
	if (bBroken)
	{
		return;
	}
	bBroken = true;
	Shatter(LastHitLocation.IsZero() ? GetActorLocation() - GetActorForwardVector() * 100.f : LastHitLocation, LastHitStrength);

	UAISense_Hearing::ReportNoiseEvent(GetWorld(), GetActorLocation(), 0.8f, Killer ? Killer->GetPawn() : nullptr, 2500.f);

	if (Kind != EMythBreakableKind::Column && !bContainsIchor)
	{
		MythLoot::SpawnBreakableLoot(GetWorld(), GetActorLocation(), Kind == EMythBreakableKind::Crate);
	}
	if (bContainsIchor)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		GetWorld()->SpawnActor<AMythIchorPool>(AMythIchorPool::StaticClass(), FTransform(GetActorLocation() + FVector(0.f, 0.f, 2.f)), Params);
	}
}

void AMythBreakable::Shatter(const FVector& FromLocation, float Strength)
{
	const FName BreakSound = Kind == EMythBreakableKind::Column ? FName(TEXT("BreakStone")) : (Kind == EMythBreakableKind::Crate ? FName(TEXT("BreakWood")) : FName(TEXT("BreakPottery")));
	UMythAudioSubsystem::PlayAt(this, BreakSound, GetActorLocation() + FVector(0.f, 0.f, 50.f));
	const FLinearColor DustColor = Kind == EMythBreakableKind::Column ? MythPalette::Marble : (Kind == EMythBreakableKind::Crate ? MythPalette::Wood : FLinearColor(0.5f, 0.25f, 0.12f));
	AMythBurst::Spawn(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, Kind == EMythBreakableKind::Column ? Height * 0.4f : 40.f), DustColor, Kind == EMythBreakableKind::Column ? 160.f : 50.f, 0.35f, 2000.f);

	TArray<UStaticMeshComponent*> ToSimulate;
	for (UStaticMeshComponent* Piece : Pieces)
	{
		ToSimulate.Add(Piece);
	}

	// Small things break into extra shards.
	if (Kind != EMythBreakableKind::Column)
	{
		const int32 Shards = Kind == EMythBreakableKind::Amphora ? 9 : 6;
		for (int32 Index = 0; Index < Shards; ++Index)
		{
			const FVector Local(FMath::FRandRange(-30.f, 30.f), FMath::FRandRange(-30.f, 30.f), FMath::FRandRange(10.f, 90.f));
			UStaticMeshComponent* Shard = AddPiece(MythVisuals::Cube(), Local, FVector(FMath::FRandRange(0.08f, 0.22f), FMath::FRandRange(0.08f, 0.22f), FMath::FRandRange(0.04f, 0.1f)),
				FRotator(FMath::FRandRange(0.f, 360.f), FMath::FRandRange(0.f, 360.f), 0.f));
			MythVisuals::Paint(Shard, Kind == EMythBreakableKind::Crate ? EMythSurface::Wood : EMythSurface::Stone, DustColor);
			ToSimulate.Add(Shard);
		}
	}

	for (UStaticMeshComponent* Piece : ToSimulate)
	{
		Piece->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		Piece->SetMobility(EComponentMobility::Movable);
		Piece->SetCollisionProfileName(TEXT("PhysicsActor"));
		Piece->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore); // debris must not trap the player
		Piece->SetSimulatePhysics(true);
		const FVector Away = (Piece->GetComponentLocation() - FromLocation).GetSafeNormal();
		const float Mass = FMath::Max(Piece->GetMass(), 1.f);
		const float Speed = (Kind == EMythBreakableKind::Column ? 350.f : 500.f) * Strength;
		Piece->AddImpulse((Away + FVector(0.f, 0.f, 0.4f)).GetSafeNormal() * Speed * Mass);
		Piece->AddAngularImpulseInDegrees(FMath::VRand() * 200.f * Mass);
	}
	SetLifeSpan(25.f);
}
