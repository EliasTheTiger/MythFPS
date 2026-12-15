#include "AI/Enemies/MythEnemy_Harpy.h"
#include "AI/MythEnemyAIController.h"
#include "AI/MythCombatDirector.h"
#include "Combat/MythHealthComponent.h"
#include "Combat/MythDamageTypes.h"
#include "Core/MythFx.h"
#include "Core/MythVisuals.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "MythEnemy"

namespace
{
	void SetupWing(UStaticMeshComponent* Wing)
	{
		// Wings are part of the body: shots hit them (normal damage), nothing else does.
		Wing->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Wing->SetCollisionObjectType(ECC_WorldDynamic);
		Wing->SetCollisionResponseToAllChannels(ECR_Ignore);
		Wing->SetCollisionResponseToChannel(ECC_MythWeapon, ECR_Block);
		Wing->SetCollisionResponseToChannel(ECC_MythProjectile, ECR_Block);
		Wing->SetGenerateOverlapEvents(false);
		Wing->CanCharacterStepUpOn = ECB_No;
	}
}

AMythEnemy_Harpy::AMythEnemy_Harpy()
{
	EnemyRole = EMythEnemyRole::Flyer;
	VoiceSet = TEXT("Harpy");

	WingLeft = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WingLeft"));
	WingLeft->SetupAttachment(GetCapsuleComponent());
	SetupWing(WingLeft);

	WingRight = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WingRight"));
	WingRight->SetupAttachment(GetCapsuleComponent());
	SetupWing(WingRight);

	Tail = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Tail"));
	Tail->SetupAttachment(GetCapsuleComponent());
	Tail->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->DefaultLandMovementMode = MOVE_Flying;
	Move->GravityScale = 0.f;
	Move->BrakingDecelerationFlying = 1400.f;
	Move->bUseRVOAvoidance = false;
}

void AMythEnemy_Harpy::ApplyRoleDefaults()
{
	UStaticMesh* Sphere = MythVisuals::Sphere();
	UStaticMesh* Cube = MythVisuals::Cube();
	UStaticMesh* Cone = MythVisuals::Cone();

	GetCapsuleComponent()->SetCapsuleSize(42.f, 60.f);
	Health->MaxHealth = 60.f;
	MoveSpeed = 620.f; AttackRange = 1600.f; AttackDamage = 16.f; AttackWindup = 0.55f; AttackRecovery = 0.9f; AttackCooldown = 2.2f;
	Knockback = 450.f; SightRadius = 3400.f; HearingRange = 3000.f; WeakPointBonus = 2.f; ExperienceReward = 40; IchorReward = 16;

	// Lean bird-woman torso, a beaked bronze mask, and wide ash-grey wings.
	BodyMesh->SetStaticMesh(Sphere);
	BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, 0.f));
	BodyMesh->SetRelativeScale3D(FVector(0.55f, 0.45f, 0.9f));
	HeadMesh->SetStaticMesh(Cone);
	HeadMesh->SetRelativeLocation(FVector(22.f, 0.f, 48.f));
	HeadMesh->SetRelativeRotation(FRotator(-70.f, 0.f, 0.f)); // beak forward
	HeadMesh->SetRelativeScale3D(FVector(0.3f, 0.3f, 0.45f));
	WeakPoint->SetStaticMesh(Sphere);
	WeakPoint->SetRelativeLocation(FVector(26.f, 0.f, 10.f)); // ember heart
	WeakPoint->SetRelativeScale3D(FVector(0.2f));
	WeakPointGlow->SetLightColor(MythPalette::Ember);

	WingLeft->SetStaticMesh(Cube);
	WingLeft->SetRelativeLocation(FVector(-5.f, -85.f, 20.f));
	WingLeft->SetRelativeScale3D(FVector(0.55f, 1.4f, 0.05f));
	WingRight->SetStaticMesh(Cube);
	WingRight->SetRelativeLocation(FVector(-5.f, 85.f, 20.f));
	WingRight->SetRelativeScale3D(FVector(0.55f, 1.4f, 0.05f));
	Tail->SetStaticMesh(Cone);
	Tail->SetRelativeLocation(FVector(-55.f, 0.f, -25.f));
	Tail->SetRelativeRotation(FRotator(110.f, 0.f, 0.f));
	Tail->SetRelativeScale3D(FVector(0.35f, 0.12f, 0.6f));

	HeadColor = MythPalette::Bronze;
	FinishRoleDefaults(MythPalette::MarbleDark * 0.6f);
	GetCharacterMovement()->MaxFlySpeed = MoveSpeed;
	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		MythVisuals::Paint(WingLeft, EMythSurface::Leather, MythPalette::Soot * 3.f);
		MythVisuals::Paint(WingRight, EMythSurface::Leather, MythPalette::Soot * 3.f);
		MythVisuals::Paint(Tail, EMythSurface::Leather, MythPalette::Soot * 3.f);
		MythVisuals::Tint(WeakPoint, MythPalette::Ember * 5.f);
	}
}

void AMythEnemy_Harpy::BeginPlay()
{
	Super::BeginPlay();
	GetCharacterMovement()->SetMovementMode(MOVE_Flying);
	// Rise to hover height from wherever it was placed.
	SetActorLocation(GetActorLocation() + FVector(0.f, 0.f, FMath::Max(0.f, HoverHeight * 0.5f - (GetActorLocation().Z - GroundHeightBelow(GetActorLocation())))));
	CircleAngle = FMath::FRandRange(0.f, 2.f * PI);
	FlapPhase = FMath::FRandRange(0.f, 2.f * PI);
}

FText AMythEnemy_Harpy::GetDisplayName() const
{
	return LOCTEXT("Harpy", "Пепельная гарпия");
}

float AMythEnemy_Harpy::GroundHeightBelow(const FVector& Location) const
{
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(HarpyGround), false, this);
	if (GetWorld()->LineTraceSingleByObjectType(Hit, Location, Location - FVector(0.f, 0.f, 5000.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		return Hit.ImpactPoint.Z;
	}
	return Location.Z - HoverHeight;
}

bool AMythEnemy_Harpy::TickCombat(AMythEnemyAIController& AI, APawn* Target, bool bTargetVisible, float DeltaSeconds)
{
	if (bDiving || !Target)
	{
		return true;
	}
	const FVector TargetLocation = bTargetVisible ? Target->GetActorLocation() : AI.GetLastKnownTargetLocation();
	const float Distance = FVector::Dist(GetActorLocation(), TargetLocation);

	// Dive when lined up: close enough, a clear line, and the director allows it.
	if (bTargetVisible && Distance <= AttackRange && Distance > 350.f && AI.TryBeginAttack(Target))
	{
		return true;
	}

	// Circle around the target high above, drifting in and out.
	CircleAngle += DeltaSeconds * 0.9f * AI.GetStrafeSign();
	const float Radius = CircleRadius * (0.8f + 0.25f * FMath::Sin(GetWorld()->GetTimeSeconds() * 0.7f));
	FVector Goal = TargetLocation + FVector(FMath::Cos(CircleAngle) * Radius, FMath::Sin(CircleAngle) * Radius, 0.f);
	Goal.Z = FMath::Max(TargetLocation.Z, GroundHeightBelow(Goal)) + HoverHeight;
	AI.MoveTowardLocation(Goal, 80.f);
	return true;
}

void AMythEnemy_Harpy::ExecuteAttack()
{
	AActor* Target = AttackTarget.Get();
	if (IsDead() || !Target)
	{
		FinishAttack();
		return;
	}
	// Commit to a straight line through where the heroine is now (plus a bit of lead):
	// sidestep or dash at the last moment.
	const FVector Aim = Target->GetActorLocation() + Target->GetVelocity() * 0.15f;
	DiveDirection = (Aim - GetActorLocation()).GetSafeNormal();
	bDiving = true;
	bDiveHit = false;
	DiveEndTime = GetWorld()->GetTimeSeconds() + DiveDuration;
	GetCharacterMovement()->MaxFlySpeed = DiveSpeed;
	GetCharacterMovement()->MaxAcceleration = 12000.f;
	GetCharacterMovement()->Velocity = DiveDirection * DiveSpeed;
	AMythBurst::Spawn(GetWorld(), GetActorLocation(), MythPalette::Ember, 60.f, 0.2f, 6000.f);
}

void AMythEnemy_Harpy::TickDive(float DeltaSeconds)
{
	AddMovementInput(DiveDirection, 1.f);
	const FVector Location = GetActorLocation();

	if (AActor* Target = AttackTarget.Get())
	{
		if (!bDiveHit && FVector::Dist(Location, Target->GetActorLocation()) < 150.f)
		{
			bDiveHit = true;
			UGameplayStatics::ApplyDamage(Target, AttackDamage, GetController(), this, UMythDamageType_Physical::StaticClass());
			if (ACharacter* Victim = Cast<ACharacter>(Target))
			{
				Victim->LaunchCharacter(DiveDirection.GetSafeNormal2D() * Knockback + FVector(0.f, 0.f, 200.f), true, true);
			}
			AMythBurst::Spawn(GetWorld(), Target->GetActorLocation(), MythPalette::Rust, 40.f, 0.15f, 3000.f);
		}
	}

	// Pull up before hitting the ground, or when the dive is over.
	const bool bNearGround = Location.Z - GroundHeightBelow(Location) < 90.f && DiveDirection.Z < 0.f;
	if (GetWorld()->GetTimeSeconds() >= DiveEndTime || bNearGround)
	{
		EndDive();
	}
}

void AMythEnemy_Harpy::EndDive()
{
	bDiving = false;
	GetCharacterMovement()->MaxFlySpeed = MoveSpeed * 0.6f; // climbs back slowly: punish it now
	GetCharacterMovement()->MaxAcceleration = 2400.f;
	GetCharacterMovement()->Velocity = FVector(DiveDirection.X, DiveDirection.Y, 0.f) * 400.f + FVector(0.f, 0.f, 250.f);
	GetWorldTimerManager().SetTimer(AttackTimer, this, &AMythEnemy_Harpy::FinishAttack, AttackRecovery, false);
}

void AMythEnemy_Harpy::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (IsDead())
	{
		return;
	}
	if (bDiving)
	{
		if (!bAttacking)
		{
			// Interrupted (weak point hit) mid-dive.
			bDiving = false;
			GetCharacterMovement()->MaxAcceleration = 2400.f;
		}
		else
		{
			TickDive(DeltaSeconds);
		}
	}
	if (!bDiving)
	{
		// The controller sets walk speed per state; mirror it for flight.
		GetCharacterMovement()->MaxFlySpeed = FMath::FInterpTo(GetCharacterMovement()->MaxFlySpeed, GetCharacterMovement()->MaxWalkSpeed, DeltaSeconds, 1.5f);
		// Never sink into the ground when idle.
		const FVector Location = GetActorLocation();
		if (Location.Z - GroundHeightBelow(Location) < HoverHeight * 0.4f)
		{
			AddMovementInput(FVector::UpVector, 0.6f);
		}
	}

	// Wing flap: fast during the windup shriek and the dive, lazy while gliding.
	const float Rate = bAttacking ? 22.f : 9.f;
	FlapPhase += DeltaSeconds * Rate;
	const float Flap = FMath::Sin(FlapPhase) * (bDiving ? 8.f : 32.f);
	WingLeft->SetRelativeRotation(FRotator(0.f, 0.f, -Flap));
	WingRight->SetRelativeRotation(FRotator(0.f, 0.f, Flap));
	// Bob slightly while hovering.
	BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, FMath::Sin(FlapPhase) * 4.f));
}

void AMythEnemy_Harpy::OnDied(AController* Killer)
{
	bDiving = false;
	// Falls out of the sky. The creature model has its own wings and death clip.
	for (UStaticMeshComponent* Wing : { WingLeft.Get(), WingRight.Get(), Tail.Get() })
	{
		if (HasCreatureBody())
		{
			break;
		}
		Wing->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Wing->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		Wing->SetCollisionProfileName(TEXT("PhysicsActor"));
		Wing->SetSimulatePhysics(true);
		Wing->AddImpulse(FVector(FMath::FRandRange(-150.f, 150.f), FMath::FRandRange(-150.f, 150.f), 100.f), NAME_None, true);
	}
	AMythBurst::Spawn(GetWorld(), GetActorLocation(), MythPalette::Ember, 90.f, 0.3f, 8000.f);
}

#undef LOCTEXT_NAMESPACE
