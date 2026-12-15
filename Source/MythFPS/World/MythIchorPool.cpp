#include "World/MythIchorPool.h"
#include "World/MythFireSubsystem.h"
#include "Combat/MythDamageTypes.h"
#include "Core/MythFx.h"
#include "Core/MythVisuals.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/GameplayStatics.h"
#include "Perception/AISense_Hearing.h"
#include "Engine/DamageEvents.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Core/MythAudio.h"

AMythIchorPool::AMythIchorPool()
{
	PrimaryActorTick.bCanEverTick = true;

	Surface = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Surface"));
	Surface->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Surface->SetCollisionObjectType(ECC_WorldDynamic);
	Surface->SetCollisionResponseToAllChannels(ECR_Ignore);
	// Shots and bolts can hit the pool (explosive bolts ignite it).
	Surface->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Block);
	Surface->SetCollisionResponseToChannel(ECC_GameTraceChannel2, ECR_Block);
	Surface->SetCastShadow(false);
	RootComponent = Surface;

	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(Surface);
	Glow->SetCastShadows(false);
	Glow->SetLightColor(MythPalette::Ichor);
}

void AMythIchorPool::BeginPlay()
{
	Super::BeginPlay();
	Surface->SetStaticMesh(MythVisuals::Cylinder());
	Surface->SetWorldScale3D(FVector(Radius / 50.f, Radius / 50.f, 0.04f));
	SurfaceMaterial = MythVisuals::Paint(Surface, EMythSurface::Glow, MythPalette::Ichor * 2.5f);
	Glow->SetAttenuationRadius(Radius * 4.f);
	Glow->SetRelativeLocation(FVector(0.f, 0.f, 600.f)); // relative to the flattened cylinder
	if (UMythFireSubsystem* Fire = UMythFireSubsystem::Get(this))
	{
		Fire->RegisterPool(this);
	}
}

void AMythIchorPool::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UMythFireSubsystem* Fire = UMythFireSubsystem::Get(this))
	{
		Fire->UnregisterPool(this);
	}
	Super::EndPlay(EndPlayReason);
}

float AMythIchorPool::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	const UClass* Type = DamageEvent.DamageTypeClass;
	if (Type && (Type->IsChildOf(UMythDamageType_Fire::StaticClass()) || Type->IsChildOf(UMythDamageType_Explosive::StaticClass())))
	{
		Ignite(EventInstigator);
	}
	return Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
}

void AMythIchorPool::Ignite(AController* InInstigator)
{
	if (bIgnited)
	{
		return;
	}
	bIgnited = true;
	IgnitedBy = InInstigator;
	IgniteTime = Age;
	UMythAudioSubsystem::PlayAt(this, TEXT("FireIgnite"), GetActorLocation());
	GetWorldTimerManager().SetTimer(FuseTimer, this, &AMythIchorPool::Explode, FuseTime, false);
}

void AMythIchorPool::Explode()
{
	if (bExploded)
	{
		return;
	}
	bExploded = true;
	UWorld* World = GetWorld();
	const FVector Origin = GetActorLocation() + FVector(0.f, 0.f, 40.f);

	UGameplayStatics::ApplyRadialDamageWithFalloff(World, ExplosionDamage, ExplosionDamage * 0.15f, Origin, ExplosionRadius * 0.3f, ExplosionRadius, 1.f,
		UMythDamageType_Explosive::StaticClass(), { this }, this, IgnitedBy.Get(), ECC_Visibility);
	AMythBurst::Spawn(World, Origin, MythPalette::Ichor, ExplosionRadius * 0.55f, 0.6f, 90000.f);
	UMythAudioSubsystem::PlayAt(this, TEXT("Explosion"), Origin);
	// Rain does not stop the blast, but the burning slick after it dies in a hiss of steam.
	UMythFireSubsystem* FireSystem = UMythFireSubsystem::Get(this);
	const float Douse = FireSystem ? FireSystem->GetRainDouse(GetActorLocation(), this) : 0.f;
	if (AMythFlame* Flame = AMythFlame::Spawn(World, GetActorLocation(), Radius * 0.8f))
	{
		const float BurnTime = Douse > 0.f ? FMath::Lerp(2.f, 1.f, Douse) : 4.f;
		const float SteamSize = Radius * 0.5f;
		Flame->SetLifeSpan(BurnTime + 2.f);
		FTimerHandle Unused;
		World->GetTimerManager().SetTimer(Unused, FTimerDelegate::CreateWeakLambda(Flame, [Flame, Douse, SteamSize]()
		{
			if (Douse > 0.f)
			{
				if (UMythFireSubsystem* Fire = UMythFireSubsystem::Get(Flame))
				{
					Fire->NotifyDoused(Flame->GetActorLocation(), SteamSize);
				}
			}
			Flame->Extinguish(Douse > 0.f ? 0.5f : 1.5f);
		}), BurnTime, false);
	}
	UAISense_Hearing::ReportNoiseEvent(World, Origin, 1.f, IgnitedBy.IsValid() ? IgnitedBy->GetPawn() : nullptr, 6000.f);

	// Chain reaction: neighbouring grass and pools.
	Surface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetActorHiddenInGame(true);
	if (UMythFireSubsystem* Fire = UMythFireSubsystem::Get(this))
	{
		Fire->UnregisterPool(this);
		Fire->IgniteAt(GetActorLocation(), ExplosionRadius, IgnitedBy.Get());
	}
	SetLifeSpan(0.1f);
}

void AMythIchorPool::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bExploded)
	{
		return;
	}
	Age += DeltaSeconds;

	// Slow breathing glow; violent flicker once ignited.
	const float Pulse = bIgnited ? (0.6f + 0.4f * FMath::Sin(Age * 60.f)) * (1.f + 3.f * (Age - IgniteTime) / FuseTime)
		: 0.75f + 0.25f * FMath::Sin(Age * 1.7f);
	Glow->SetIntensity(3500.f * Pulse);
	if (SurfaceMaterial)
	{
		const FLinearColor Color = (bIgnited ? FMath::Lerp(MythPalette::Ichor, MythPalette::DivineGold, 0.6f) : MythPalette::Ichor) * (2.f + Pulse);
		SurfaceMaterial->SetVectorParameterValue(TEXT("Color"), Color);
		SurfaceMaterial->SetVectorParameterValue(TEXT("EmissiveColor"), Color);
	}

	// Toxic fumes.
	ToxicAccumulator += DeltaSeconds;
	if (ToxicAccumulator >= 0.5f)
	{
		const float Damage = ToxicDamagePerSecond * ToxicAccumulator;
		ToxicAccumulator = 0.f;
		TArray<FOverlapResult> Overlaps;
		GetWorld()->OverlapMultiByObjectType(Overlaps, GetActorLocation() + FVector(0.f, 0.f, 50.f), FQuat::Identity,
			FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeCapsule(Radius, 60.f));
		TSet<AActor*> Victims;
		for (const FOverlapResult& Overlap : Overlaps)
		{
			if (AActor* Victim = Overlap.GetActor())
			{
				Victims.Add(Victim);
			}
		}
		for (AActor* Victim : Victims)
		{
			UGameplayStatics::ApplyDamage(Victim, Damage, nullptr, this, UMythDamageType_Physical::StaticClass());
		}
	}
}
