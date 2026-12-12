#include "Combat/MythProjectile.h"
#include "Combat/MythCombatStatics.h"
#include "Combat/MythDamageTypes.h"
#include "Core/MythFx.h"
#include "Core/MythTypes.h"
#include "Core/MythVisuals.h"
#include "World/MythFireSubsystem.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Perception/AISense_Hearing.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Core/MythAudio.h"
#include "Player/MythCharacter.h"

AMythProjectile::AMythProjectile()
{
	PrimaryActorTick.bCanEverTick = true;

	Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
	Collision->InitSphereRadius(6.f);
	Collision->SetCollisionObjectType(ECC_MythProjectile);
	Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Collision->SetCollisionResponseToAllChannels(ECR_Block);
	Collision->SetCollisionResponseToChannel(ECC_MythProjectile, ECR_Ignore);
	Collision->SetCollisionResponseToChannel(ECC_MythWeapon, ECR_Ignore);
	Collision->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	Collision->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Collision->SetNotifyRigidBodyCollision(true);
	Collision->CanCharacterStepUpOn = ECB_No;
	RootComponent = Collision;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Collision);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);
	Mesh->SetRelativeScale3D(FVector(0.5f, 0.05f, 0.05f));

	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(Collision);
	Glow->SetIntensity(1500.f);
	Glow->SetAttenuationRadius(250.f);
	Glow->SetCastShadows(false);

	Movement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Movement"));
	Movement->SetUpdatedComponent(Collision);
	Movement->InitialSpeed = 0.f;
	Movement->MaxSpeed = 20000.f;
	Movement->bRotationFollowsVelocity = true;
	Movement->bShouldBounce = false;
	Movement->ProjectileGravityScale = 0.2f;

	DamageType = UMythDamageType_Physical::StaticClass();
	InitialLifeSpan = 8.f;
}

void AMythProjectile::BeginPlay()
{
	Super::BeginPlay();
	Collision->OnComponentHit.AddDynamic(this, &AMythProjectile::OnProjectileHit);
	if (AActor* Shooter = GetInstigator())
	{
		Collision->IgnoreActorWhenMoving(Shooter, true);
	}
	if (!Mesh->GetStaticMesh())
	{
		SetVisual(VisualColor, Mesh->GetRelativeScale3D());
	}
}

void AMythProjectile::SetVisual(const FLinearColor& Color, const FVector& MeshScale)
{
	VisualColor = Color;
	Mesh->SetStaticMesh(MythVisuals::Cube());
	Mesh->SetRelativeScale3D(MeshScale);
	MythVisuals::Tint(Mesh, Color * 3.f);
	Glow->SetLightColor(Color);
}

void AMythProjectile::Launch(const FVector& Direction, float Speed, float GravityScale)
{
	Movement->ProjectileGravityScale = GravityScale;
	Movement->Velocity = Direction.GetSafeNormal() * Speed;
	SetActorRotation(Direction.Rotation());
}

void AMythProjectile::OnProjectileHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	if (bHasHit)
	{
		return;
	}
	bHasHit = true;

	APawn* Shooter = GetInstigator();
	AController* ShooterController = Shooter ? Shooter->GetController() : nullptr;
	const FVector Direction = Movement->Velocity.GetSafeNormal();

	if (bExplosive)
	{
		// Stick into the target, glow brighter and wait for the fuse.
		Movement->StopMovementImmediately();
		Movement->SetComponentTickEnabled(false);
		Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (OtherComp)
		{
			AttachToComponent(OtherComp, FAttachmentTransformRules::KeepWorldTransform);
		}
		bArmed = true;
		ArmedTime = 0.f;
		if (Cast<AMythCharacter>(Shooter))
		{
			UMythAudioSubsystem::PlayAt(this, TEXT("ImpactBolt"), Hit.ImpactPoint, 0.9f, 0.9f);
		}
		GetWorldTimerManager().SetTimer(FuseTimer, this, &AMythProjectile::Explode, FuseTime, false);
		SetLifeSpan(FuseTime + 1.f);
		return;
	}

	const FMythHitOutcome Outcome = MythCombat::DealPointDamage(this, ShooterController, Hit, Direction, Damage, WeakPointMultiplier, DamageType, Impulse);
	AMythBurst::Spawn(GetWorld(), Hit.ImpactPoint, VisualColor, 18.f, 0.15f, 4000.f);
	if (!Cast<AMythCharacter>(Shooter))
	{
		// Creature magic (sun orbs, wisps) fizzles out.
		UMythAudioSubsystem::PlayAt(this, TEXT("OrbImpact"), Hit.ImpactPoint);
	}
	else
	{
		UMythAudioSubsystem::PlayImpact(this, Hit, Outcome.bWeakPoint, TEXT("ImpactBolt"));
	}
	Destroy();
}

void AMythProjectile::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bArmed)
	{
		// Pulse faster as the fuse runs out.
		ArmedTime += DeltaSeconds;
		const float Progress = FMath::Clamp(ArmedTime / FMath::Max(FuseTime, 0.01f), 0.f, 1.f);
		const float Pulse = 0.5f + 0.5f * FMath::Sin(ArmedTime * (8.f + 30.f * Progress));
		Glow->SetIntensity(2000.f + 12000.f * Pulse * Progress);
	}
}

void AMythProjectile::Explode()
{
	UWorld* World = GetWorld();
	const FVector Origin = GetActorLocation();
	APawn* Shooter = GetInstigator();
	AController* ShooterController = Shooter ? Shooter->GetController() : nullptr;

	TArray<AActor*> Ignore;
	if (Shooter && SelfDamageScale < 1.f)
	{
		Ignore.Add(Shooter);
		// Apply the reduced self-damage separately.
		const float Distance = FVector::Dist(Shooter->GetActorLocation(), Origin);
		if (Distance < ExplosionRadius)
		{
			const float Falloff = 1.f - Distance / ExplosionRadius;
			UGameplayStatics::ApplyDamage(Shooter, ExplosionDamage * SelfDamageScale * Falloff, ShooterController, this, UMythDamageType_Explosive::StaticClass());
		}
	}

	UGameplayStatics::ApplyRadialDamageWithFalloff(World, ExplosionDamage, ExplosionDamage * 0.2f, Origin, ExplosionRadius * 0.3f, ExplosionRadius, 1.f,
		UMythDamageType_Explosive::StaticClass(), Ignore, this, ShooterController, ECC_Visibility);

	if (UMythFireSubsystem* Fire = UMythFireSubsystem::Get(this))
	{
		Fire->IgniteAt(Origin, ExplosionRadius * 0.6f, ShooterController);
	}
	AMythBurst::Spawn(World, Origin, MythPalette::Ichor, ExplosionRadius * 0.6f, 0.45f, 60000.f);
	// The heroine's ichor bolts blow up; a scarab's sun orb bursts with a magic fizz.
	UMythAudioSubsystem::PlayAt(this, Cast<AMythCharacter>(Shooter) ? TEXT("Explosion") : TEXT("OrbImpact"), Origin);
	UAISense_Hearing::ReportNoiseEvent(World, Origin, 1.f, Shooter, 5000.f);
	Destroy();
}
