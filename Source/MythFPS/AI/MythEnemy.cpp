#include "AI/MythEnemy.h"
#include "AI/MythEnemyAIController.h"
#include "AI/MythCombatDirector.h"
#include "Combat/MythHealthComponent.h"
#include "Combat/MythCombatStatics.h"
#include "Combat/MythDamageTypes.h"
#include "Combat/MythProjectile.h"
#include "Core/MythFx.h"
#include "Core/MythGameMode.h"
#include "Core/MythVisuals.h"
#include "Player/MythCharacter.h"
#include "Progression/MythProgressionSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "MythEnemy"

namespace
{
	void SetupHitboxMesh(UStaticMeshComponent* Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Mesh->SetCollisionObjectType(ECC_WorldDynamic);
		Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
		Mesh->SetCollisionResponseToChannel(ECC_MythWeapon, ECR_Block);
		Mesh->SetCollisionResponseToChannel(ECC_MythProjectile, ECR_Block);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->CanCharacterStepUpOn = ECB_No;
	}
}

AMythEnemy::AMythEnemy()
{
	PrimaryActorTick.bCanEverTick = true;

	UCapsuleComponent* Capsule = GetCapsuleComponent();
	Capsule->InitCapsuleSize(40.f, 92.f);
	// Shots and bolts hit the body meshes (and weak points), not the capsule.
	Capsule->SetCollisionResponseToChannel(ECC_MythWeapon, ECR_Ignore);
	Capsule->SetCollisionResponseToChannel(ECC_MythProjectile, ECR_Ignore);

	GetMesh()->SetVisibility(false);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BodyMesh"));
	BodyMesh->SetupAttachment(Capsule);
	SetupHitboxMesh(BodyMesh);

	HeadMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeadMesh"));
	HeadMesh->SetupAttachment(Capsule);
	SetupHitboxMesh(HeadMesh);

	WeakPoint = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WeakPoint"));
	WeakPoint->SetupAttachment(Capsule);
	SetupHitboxMesh(WeakPoint);
	WeakPoint->ComponentTags.Add(MythTags::WeakPoint);
	WeakPoint->SetCastShadow(false);

	WeakPointGlow = CreateDefaultSubobject<UPointLightComponent>(TEXT("WeakPointGlow"));
	WeakPointGlow->SetupAttachment(WeakPoint);
	WeakPointGlow->SetIntensity(2500.f);
	WeakPointGlow->SetAttenuationRadius(220.f);
	WeakPointGlow->SetCastShadows(false);
	WeakPointGlow->SetLightColor(MythPalette::Ichor);

	Health = CreateDefaultSubobject<UMythHealthComponent>(TEXT("Health"));

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = true;
	Move->bUseControllerDesiredRotation = false;
	Move->RotationRate = FRotator(0.f, 540.f, 0.f);
	Move->bUseRVOAvoidance = true;
	Move->AvoidanceConsiderationRadius = 350.f;
	Move->MaxAcceleration = 2400.f;
	bUseControllerRotationYaw = false;

	AIControllerClass = AMythEnemyAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
}

void AMythEnemy::PostInitializeComponents()
{
	// Stats must be ready before the AI controller possesses us (it reads senses).
	ApplyRoleDefaults();
	Super::PostInitializeComponents();
}

void AMythEnemy::BeginPlay()
{
	Super::BeginPlay();
	Health->OnDeath.AddDynamic(this, &AMythEnemy::HandleDeath);

	if (AMythGameMode* GameMode = GetWorld()->GetAuthGameMode<AMythGameMode>())
	{
		GameMode->RegisterEnemy(this);
	}
}

void AMythEnemy::ApplyRoleDefaults()
{
	UStaticMesh* Cube = MythVisuals::Cube();
	UStaticMesh* Sphere = MythVisuals::Sphere();
	UStaticMesh* Cylinder = MythVisuals::Cylinder();
	UStaticMesh* Cone = MythVisuals::Cone();

	FLinearColor BodyColor = MythPalette::Flesh;
	switch (EnemyRole)
	{
	case EMythEnemyRole::Chaser:
		GetCapsuleComponent()->SetCapsuleSize(38.f, 88.f);
		Health->MaxHealth = 70.f;
		MoveSpeed = 560.f; AttackRange = 170.f; AttackDamage = 14.f; AttackWindup = 0.45f; AttackRecovery = 0.5f; AttackCooldown = 1.0f;
		SightRadius = 2600.f; HearingRange = 3000.f; bExplodesOnDeath = true; ExperienceReward = 25; IchorReward = 10;
		BodyMesh->SetStaticMesh(Cylinder);
		BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, -10.f));
		BodyMesh->SetRelativeRotation(FRotator(-12.f, 0.f, 0.f)); // hunched
		BodyMesh->SetRelativeScale3D(FVector(0.6f, 0.6f, 1.45f));
		HeadMesh->SetStaticMesh(Sphere);
		HeadMesh->SetRelativeLocation(FVector(18.f, 0.f, 70.f));
		HeadMesh->SetRelativeScale3D(FVector(0.42f));
		WeakPoint->SetStaticMesh(Sphere);
		WeakPoint->SetRelativeLocation(FVector(30.f, 0.f, 20.f)); // ichor node in the chest
		WeakPoint->SetRelativeScale3D(FVector(0.26f));
		BodyColor = MythPalette::Flesh;
		HeadColor = MythPalette::Rust;
		break;

	case EMythEnemyRole::Shooter:
		GetCapsuleComponent()->SetCapsuleSize(42.f, 96.f);
		Health->MaxHealth = 95.f;
		Health->DamageReduction = 0.15f;
		MoveSpeed = 380.f; AttackRange = 2400.f; PreferredDistance = 1300.f; AttackDamage = 11.f; AttackWindup = 0.65f; AttackRecovery = 0.4f; AttackCooldown = 1.6f;
		ProjectileSpeed = 2700.f; SightRadius = 3200.f; HearingRange = 2500.f; ExperienceReward = 35; IchorReward = 18;
		BodyMesh->SetStaticMesh(Cube);
		BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, -5.f));
		BodyMesh->SetRelativeScale3D(FVector(0.6f, 0.75f, 1.55f));
		HeadMesh->SetStaticMesh(Cylinder);
		HeadMesh->SetRelativeLocation(FVector(0.f, 0.f, 88.f));
		HeadMesh->SetRelativeScale3D(FVector(0.45f, 0.45f, 0.35f));
		WeakPoint->SetStaticMesh(Sphere);
		WeakPoint->SetRelativeLocation(FVector(22.f, 0.f, 90.f)); // glowing lens
		WeakPoint->SetRelativeScale3D(FVector(0.2f));
		BodyColor = MythPalette::Bronze;
		HeadColor = MythPalette::Bronze * 0.7f;
		break;

	case EMythEnemyRole::Tank:
		GetCapsuleComponent()->SetCapsuleSize(60.f, 115.f);
		Health->MaxHealth = 340.f;
		Health->DamageReduction = 0.4f;
		MoveSpeed = 300.f; AttackRange = 230.f; AttackDamage = 32.f; AttackWindup = 0.9f; AttackRecovery = 0.9f; AttackCooldown = 1.8f;
		Knockback = 950.f; SightRadius = 700.f; HearingRange = 4500.f; WeakPointBonus = 2.f; ExperienceReward = 90; IchorReward = 45;
		BodyMesh->SetStaticMesh(Cube);
		BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, 0.f));
		BodyMesh->SetRelativeScale3D(FVector(1.0f, 1.15f, 2.0f));
		HeadMesh->SetStaticMesh(Cone);
		HeadMesh->SetRelativeLocation(FVector(20.f, 0.f, 110.f)); // eyeless horned crown
		HeadMesh->SetRelativeScale3D(FVector(0.7f, 0.7f, 0.6f));
		WeakPoint->SetStaticMesh(Sphere);
		WeakPoint->SetRelativeLocation(FVector(-58.f, 0.f, 40.f)); // on its back: flank it
		WeakPoint->SetRelativeScale3D(FVector(0.32f));
		BodyColor = MythPalette::Basalt;
		HeadColor = MythPalette::Basalt * 1.5f;
		break;
	}

	GetCharacterMovement()->MaxWalkSpeed = MoveSpeed;
	if (!GetWorld() || !GetWorld()->IsGameWorld())
	{
		return;
	}
	MythVisuals::Tint(BodyMesh, BodyColor);
	HeadMaterial = MythVisuals::Tint(HeadMesh, HeadColor);
	MythVisuals::Tint(WeakPoint, MythPalette::Ichor * 5.f);
}

FText AMythEnemy::GetDisplayName() const
{
	switch (EnemyRole)
	{
	case EMythEnemyRole::Shooter: return LOCTEXT("Shooter", "Часовой Гильдии");
	case EMythEnemyRole::Tank: return LOCTEXT("Tank", "Слепой страж");
	default: return LOCTEXT("Chaser", "Изъеденный рабочий");
	}
}

bool AMythEnemy::IsDead() const
{
	return Health && Health->IsDead();
}

bool AMythEnemy::IsStaggered() const
{
	return GetWorld()->GetTimeSeconds() < StaggerUntil;
}

bool AMythEnemy::CanStartAttack() const
{
	return !IsDead() && !bAttacking && !IsStaggered() && GetWorld()->GetTimeSeconds() - LastAttackEndTime >= AttackCooldown;
}

FVector AMythEnemy::GetHeadLocation() const
{
	return HeadMesh->GetComponentLocation();
}

void AMythEnemy::BeginAttack(AActor* Target)
{
	if (!CanStartAttack() || !Target)
	{
		return;
	}
	bAttacking = true;
	AttackTarget = Target;
	AttackStartTime = GetWorld()->GetTimeSeconds();
	GetCharacterMovement()->StopMovementImmediately();
	GetWorldTimerManager().SetTimer(AttackTimer, this, &AMythEnemy::ExecuteAttack, AttackWindup, false);
}

void AMythEnemy::ExecuteAttack()
{
	AActor* Target = AttackTarget.Get();
	if (IsDead() || !Target)
	{
		FinishAttack();
		return;
	}

	AController* MyController = GetController();
	const FVector ToTarget = Target->GetActorLocation() - GetActorLocation();

	if (EnemyRole == EMythEnemyRole::Shooter)
	{
		// Lead the target a little.
		const FVector Muzzle = WeakPoint->GetComponentLocation() + GetActorForwardVector() * 30.f;
		const float Time = FVector::Dist(Muzzle, Target->GetActorLocation()) / ProjectileSpeed;
		const FVector Aim = Target->GetActorLocation() + Target->GetVelocity() * Time * 0.5f + FVector(0.f, 0.f, 20.f);
		const FVector Direction = (Aim - Muzzle).GetSafeNormal();

		FActorSpawnParameters Params;
		Params.Owner = this;
		Params.Instigator = this;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AMythProjectile* Shot = GetWorld()->SpawnActor<AMythProjectile>(AMythProjectile::StaticClass(), FTransform(Direction.Rotation(), Muzzle), Params))
		{
			Shot->Damage = AttackDamage;
			Shot->WeakPointMultiplier = 1.f;
			Shot->Impulse = 0.f;
			Shot->SetVisual(MythPalette::Ember, FVector(0.25f, 0.12f, 0.12f));
			Shot->Launch(Direction, ProjectileSpeed, 0.f);
		}
		AMythBurst::Spawn(GetWorld(), Muzzle, MythPalette::Ember, 14.f, 0.1f, 4000.f);
	}
	else
	{
		if (EnemyRole == EMythEnemyRole::Chaser)
		{
			LaunchCharacter(ToTarget.GetSafeNormal2D() * 650.f, true, false);
		}
		// Melee swing: hit the target if it is still close and in front.
		const float Distance = ToTarget.Size2D();
		const float Facing = FVector::DotProduct(GetActorForwardVector(), ToTarget.GetSafeNormal2D());
		if (Distance <= AttackRange + 60.f && Facing > 0.2f)
		{
			UGameplayStatics::ApplyDamage(Target, AttackDamage, MyController, this, UMythDamageType_Physical::StaticClass());
			if (Knockback > 0.f)
			{
				if (ACharacter* Victim = Cast<ACharacter>(Target))
				{
					Victim->LaunchCharacter(ToTarget.GetSafeNormal2D() * Knockback + FVector(0.f, 0.f, 350.f), true, true);
				}
			}
			AMythBurst::Spawn(GetWorld(), GetActorLocation() + ToTarget.GetSafeNormal() * AttackRange * 0.6f, MythPalette::Rust, 30.f, 0.15f, 3000.f);
		}
	}

	GetWorldTimerManager().SetTimer(AttackTimer, this, &AMythEnemy::FinishAttack, AttackRecovery, false);
}

void AMythEnemy::FinishAttack()
{
	const bool bWasAttacking = bAttacking;
	bAttacking = false;
	AttackTarget = nullptr;
	LastAttackEndTime = GetWorld()->GetTimeSeconds();
	GetWorldTimerManager().ClearTimer(AttackTimer);
	if (bWasAttacking)
	{
		if (UMythCombatDirector* Director = UMythCombatDirector::Get(this))
		{
			Director->ReleaseAttackToken(this);
		}
	}
}

void AMythEnemy::InterruptAttack()
{
	if (bAttacking)
	{
		FinishAttack();
	}
}

void AMythEnemy::Stagger(float Duration)
{
	StaggerUntil = GetWorld()->GetTimeSeconds() + Duration;
	InterruptAttack();
	GetCharacterMovement()->StopMovementImmediately();
}

float AMythEnemy::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (IsDead())
	{
		return 0.f;
	}
	// Enemies don't hurt each other with direct hits (explosions still do).
	if (EventInstigator && EventInstigator->GetPawn() != this && Cast<AMythEnemy>(EventInstigator->GetPawn())
		&& !(DamageEvent.DamageTypeClass && DamageEvent.DamageTypeClass->IsChildOf(UMythDamageType_Explosive::StaticClass())))
	{
		return 0.f;
	}

	bool bWeakPointHit = false;
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& PointEvent = static_cast<const FPointDamageEvent&>(DamageEvent);
		bWeakPointHit = PointEvent.HitInfo.GetComponent() == WeakPoint;
	}
	const float Scaled = DamageAmount * (bWeakPointHit ? WeakPointBonus : 1.f);
	const float Applied = Super::TakeDamage(Scaled, DamageEvent, EventInstigator, DamageCauser);

	if (Applied > 0.f && !IsDead())
	{
		// Weak point hits and heavy blows stagger and cancel the telegraphed attack.
		if (bWeakPointHit || Applied >= Health->MaxHealth * 0.3f)
		{
			Stagger(bWeakPointHit ? 0.5f : 0.35f);
		}
		if (AMythEnemyAIController* AI = Cast<AMythEnemyAIController>(GetController()))
		{
			AI->NotifyDamaged(EventInstigator ? EventInstigator->GetPawn() : nullptr);
		}
	}
	return Applied;
}

void AMythEnemy::HandleDeath(UMythHealthComponent* HealthComponent, AController* Killer)
{
	InterruptAttack();

	if (AMythEnemyAIController* AI = Cast<AMythEnemyAIController>(GetController()))
	{
		AI->HandlePawnDeath();
	}
	DetachFromControllerPendingDestroy();

	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetCharacterMovement()->DisableMovement();
	GetCharacterMovement()->StopMovementImmediately();
	WeakPointGlow->SetIntensity(0.f);
	WeakPoint->SetVisibility(false);
	WeakPoint->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// Simple ragdoll: the body parts fall as physics objects.
	const FVector Impulse = (GetActorLocation() - (Killer && Killer->GetPawn() ? Killer->GetPawn()->GetActorLocation() : GetActorLocation() - GetActorForwardVector())).GetSafeNormal() * 300.f;
	for (UStaticMeshComponent* Part : { BodyMesh.Get(), HeadMesh.Get() })
	{
		Part->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		Part->SetCollisionProfileName(TEXT("PhysicsActor"));
		Part->SetSimulatePhysics(true);
		Part->AddImpulse(Impulse + FVector(0.f, 0.f, 200.f), NAME_None, true);
	}

	if (bExplodesOnDeath)
	{
		// Ichor mutants burst shortly after death: don't stand next to them.
		FTimerHandle ExplosionTimer;
		GetWorldTimerManager().SetTimer(ExplosionTimer, this, &AMythEnemy::DeathExplosion, 0.35f, false);
	}

	// Rewards go to the player who landed the killing blow.
	if (APlayerController* PC = Cast<APlayerController>(Killer))
	{
		if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
		{
			Progression->AddExperience(ExperienceReward);
			Progression->AddIchor(IchorReward);
		}
		if (AMythCharacter* Hero = Cast<AMythCharacter>(PC->GetPawn()))
		{
			Hero->GiveAmmoFraction(0.06f);
		}
	}

	if (AMythGameMode* GameMode = GetWorld()->GetAuthGameMode<AMythGameMode>())
	{
		GameMode->NotifyEnemyKilled(this);
	}
	SetLifeSpan(10.f);
}

void AMythEnemy::DeathExplosion()
{
	const FVector Origin = BodyMesh->GetComponentLocation();
	AMythBurst::Spawn(GetWorld(), Origin, MythPalette::Ichor, 160.f, 0.35f, 40000.f);
	UGameplayStatics::ApplyRadialDamageWithFalloff(GetWorld(), 22.f, 5.f, Origin, 120.f, 300.f, 1.f,
		UMythDamageType_Explosive::StaticClass(), { this }, this, nullptr, ECC_Visibility);
}

void AMythEnemy::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (IsDead())
	{
		return;
	}

	// Telegraph: the head heats up and the weak point flares during the windup.
	float Heat = 0.f;
	if (bAttacking && GetWorldTimerManager().IsTimerActive(AttackTimer))
	{
		const float Elapsed = GetWorld()->GetTimeSeconds() - AttackStartTime;
		Heat = FMath::Clamp(Elapsed / FMath::Max(AttackWindup, 0.01f), 0.f, 1.f);
	}
	if (HeadMaterial)
	{
		HeadMaterial->SetVectorParameterValue(TEXT("Color"), FMath::Lerp(HeadColor, MythPalette::Ember * 3.f, Heat));
	}
	const float Pulse = 0.75f + 0.25f * FMath::Sin(GetWorld()->GetTimeSeconds() * 4.f);
	WeakPointGlow->SetIntensity((2000.f + 10000.f * Heat) * Pulse);

	// Face the target while winding up.
	if (bAttacking && AttackTarget.IsValid())
	{
		const FVector ToTarget = (AttackTarget->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		const FRotator Desired = ToTarget.Rotation();
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), Desired, DeltaSeconds, 8.f));
	}
}

#undef LOCTEXT_NAMESPACE
