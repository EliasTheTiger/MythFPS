#include "AI/Enemies/MythEnemy_Draugr.h"
#include "AI/MythEnemyAIController.h"
#include "Combat/MythHealthComponent.h"
#include "Combat/MythDamageTypes.h"
#include "Core/MythFx.h"
#include "Core/MythVisuals.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Core/MythAudio.h"

#define LOCTEXT_NAMESPACE "MythEnemy"

namespace
{
	const FLinearColor FrostBlue(0.35f, 0.7f, 1.0f);
	const FLinearColor BarrowSkin(0.3f, 0.33f, 0.36f);
	const FLinearColor ShieldWood(0.2f, 0.14f, 0.09f);
	const FLinearColor Iron(0.16f, 0.16f, 0.17f);
}

AMythEnemy_Draugr::AMythEnemy_Draugr()
{
	EnemyRole = EMythEnemyRole::Shieldbearer;
	VoiceSet = TEXT("Draugr");

	// The shield is a hitbox of its own in front of the body: it blocks shots and bolts.
	Shield = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Shield"));
	Shield->SetupAttachment(GetCapsuleComponent());
	Shield->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Shield->SetCollisionObjectType(ECC_WorldDynamic);
	Shield->SetCollisionResponseToAllChannels(ECR_Ignore);
	Shield->SetCollisionResponseToChannel(ECC_MythWeapon, ECR_Block);
	Shield->SetCollisionResponseToChannel(ECC_MythProjectile, ECR_Block);
	Shield->SetGenerateOverlapEvents(false);
	Shield->CanCharacterStepUpOn = ECB_No;

	ShieldBoss = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ShieldBoss"));
	ShieldBoss->SetupAttachment(Shield);
	ShieldBoss->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ShieldBoss->SetCastShadow(false);

	// Turns slowly: circle around it to reach the rune on its back.
	GetCharacterMovement()->RotationRate = FRotator(0.f, 110.f, 0.f);
}

FText AMythEnemy_Draugr::GetDisplayName() const
{
	return LOCTEXT("Draugr", "Драугр-щитоносец");
}

void AMythEnemy_Draugr::ApplyRoleDefaults()
{
	UStaticMesh* Cube = MythVisuals::Cube();
	UStaticMesh* Sphere = MythVisuals::Sphere();
	UStaticMesh* Cylinder = MythVisuals::Cylinder();

	GetCapsuleComponent()->SetCapsuleSize(48.f, 100.f);
	Health->MaxHealth = 170.f;
	Health->DamageReduction = 0.2f;
	MoveSpeed = 330.f; AttackRange = 210.f; AttackDamage = 24.f; AttackWindup = 0.75f; AttackRecovery = 0.8f; AttackCooldown = 1.6f;
	Knockback = 1100.f; SightRadius = 2400.f; HearingRange = 2800.f; WeakPointBonus = 2.5f; ExperienceReward = 70; IchorReward = 35;
	ShieldHealth = ShieldMaxHealth;

	BodyMesh->SetStaticMesh(Cylinder);
	BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, -5.f));
	BodyMesh->SetRelativeScale3D(FVector(0.8f, 0.85f, 1.6f));
	HeadMesh->SetStaticMesh(Sphere);
	HeadMesh->SetRelativeLocation(FVector(4.f, 0.f, 88.f));
	HeadMesh->SetRelativeScale3D(FVector(0.38f));
	WeakPoint->SetStaticMesh(Sphere);
	WeakPoint->SetRelativeLocation(FVector(-44.f, 0.f, 45.f)); // frost rune between the shoulder blades
	WeakPoint->SetRelativeScale3D(FVector(0.26f));
	WeakPointGlow->SetLightColor(FrostBlue);

	// Tall round-topped tower shield held in front, covering head to knees.
	Shield->SetStaticMesh(Cube);
	Shield->SetRelativeLocation(FVector(62.f, 0.f, 10.f));
	Shield->SetRelativeScale3D(FVector(0.12f, 1.05f, 1.75f));
	ShieldBoss->SetStaticMesh(Sphere);
	ShieldBoss->SetRelativeLocation(FVector(60.f, 0.f, 0.f)); // relative to the scaled shield
	ShieldBoss->SetRelativeScale3D(FVector(2.f, 0.25f, 0.15f));

	HeadColor = BarrowSkin;
	FinishRoleDefaults(Iron);
	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		MythVisuals::Paint(Shield, EMythSurface::Wood, ShieldWood);
		MythVisuals::Tint(ShieldBoss, FrostBlue * 3.f);
		MythVisuals::Tint(WeakPoint, FrostBlue * 5.f);
	}
}

void AMythEnemy_Draugr::BuildRoleLook()
{
	UStaticMesh* Cube = MythVisuals::Cube();
	UStaticMesh* Sphere = MythVisuals::Sphere();
	UStaticMesh* Cylinder = MythVisuals::Cylinder();
	UStaticMesh* Cone = MythVisuals::Cone();

	AttachToBone(BodyMesh, TEXT("spine_02"), FVector(0.f, 0.f, -12.f), FRotator::ZeroRotator, FVector(0.6f, 0.65f, 1.35f));
	AttachToBone(HeadMesh, TEXT("head"), FVector(2.f, 0.f, 6.f), FRotator::ZeroRotator, FVector(0.32f));
	AttachToBone(WeakPoint, TEXT("spine_04"), FVector(-22.f, 0.f, 0.f), FRotator::ZeroRotator, FVector(0.2f));

	// Spangenhelm with a nasal guard, a mail coat, a frosted beard and iron arm rings.
	AddDecoration(Sphere, TEXT("head"), FVector(1.f, 0.f, 10.f), FRotator::ZeroRotator, FVector(27.f, 25.f, 24.f), EMythSurface::Bronze, Iron * 2.f);
	AddDecoration(Cone, TEXT("head"), FVector(1.f, 0.f, 22.f), FRotator::ZeroRotator, FVector(14.f, 14.f, 12.f), EMythSurface::Bronze, Iron * 2.f);
	AddDecoration(Cube, TEXT("head"), FVector(13.f, 0.f, 3.f), FRotator::ZeroRotator, FVector(3.f, 3.f, 14.f), EMythSurface::Bronze, Iron * 2.f);
	AddDecoration(Cube, TEXT("head"), FVector(12.f, 4.f, 5.f), FRotator::ZeroRotator, FVector(2.f, 4.f, 2.f), EMythSurface::Glow, FrostBlue * 4.f);
	AddDecoration(Cube, TEXT("head"), FVector(12.f, -4.f, 5.f), FRotator::ZeroRotator, FVector(2.f, 4.f, 2.f), EMythSurface::Glow, FrostBlue * 4.f);
	AddDecoration(Cone, TEXT("head"), FVector(10.f, 0.f, -12.f), FRotator(180.f, 0.f, 0.f), FVector(14.f, 16.f, 22.f), EMythSurface::Plain, FLinearColor(0.7f, 0.75f, 0.8f));
	AddDecoration(Cylinder, TEXT("spine_03"), FVector(0.f, 0.f, -8.f), FRotator::ZeroRotator, FVector(42.f, 46.f, 60.f), EMythSurface::Bronze, Iron * 1.5f);
	AddDecoration(Cylinder, TEXT("lowerarm_r"), FVector::ZeroVector, FRotator::ZeroRotator, FVector(13.f, 13.f, 8.f), EMythSurface::Bronze, Iron * 2.f);
	AddDecoration(Cylinder, TEXT("lowerarm_l"), FVector::ZeroVector, FRotator::ZeroRotator, FVector(13.f, 13.f, 8.f), EMythSurface::Bronze, Iron * 2.f);
	AddDecoration(Cube, TEXT("hand_r"), FVector(0.f, 0.f, 30.f), FRotator::ZeroRotator, FVector(4.f, 9.f, 60.f), EMythSurface::Bronze, Iron * 2.5f); // seax
	ApplySkin(EMythSurface::Chthonian, BarrowSkin, FrostBlue * 0.4f);
}

void AMythEnemy_Draugr::BuildCreatureLook()
{
	Super::BuildCreatureLook();
	if (!HasShield())
	{
		return;
	}
	// A round Norse shield strapped to the left forearm instead of the tower slab:
	// lime-wood boards, frost-glowing iron boss. Still a hitbox that blocks shots.
	Shield->SetStaticMesh(MythVisuals::Cylinder());
	Shield->SetVisibility(true);
	Shield->SetCastShadow(true);
	Shield->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	AttachToBone(Shield, TEXT("lowerarm_l"), FVector(12.f, 0.f, 0.f), FRotator(-90.f, 0.f, 0.f), FVector(0.85f, 0.85f, 0.06f) * BodyScale);
	ShieldBoss->SetVisibility(true);
	ShieldBoss->SetRelativeLocation(FVector(0.f, 0.f, 60.f)); // relative to the scaled disc: on its outer face
	ShieldBoss->SetRelativeRotation(FRotator::ZeroRotator);
	ShieldBoss->SetRelativeScale3D(FVector(0.24f, 0.24f, 2.2f));
	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		MythVisuals::Paint(Shield, EMythSurface::Wood, ShieldWood * 1.3f);
		MythVisuals::Tint(ShieldBoss, FrostBlue * 2.f);
	}
}

float AMythEnemy_Draugr::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (!IsDead() && HasShield() && DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& PointEvent = static_cast<const FPointDamageEvent&>(DamageEvent);
		if (PointEvent.HitInfo.GetComponent() == Shield)
		{
			// Blocked: the shield soaks the hit and splinters a little.
			ShieldHealth -= DamageAmount;
			AMythBurst::Spawn(GetWorld(), PointEvent.HitInfo.ImpactPoint, FrostBlue, 22.f, 0.12f, 3000.f);
			if (ShieldHealth <= 0.f)
			{
				BreakShield(EventInstigator);
			}
			if (AMythEnemyAIController* AI = Cast<AMythEnemyAIController>(GetController()))
			{
				AI->NotifyDamaged(EventInstigator ? EventInstigator->GetPawn() : nullptr);
			}
			return 0.f;
		}
	}
	return Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
}

void AMythEnemy_Draugr::BreakShield(AController* Breaker)
{
	ShieldHealth = 0.f;
	AMythBurst::Spawn(GetWorld(), Shield->GetComponentLocation(), FrostBlue, 150.f, 0.35f, 20000.f);
	UMythAudioSubsystem::PlayAt(this, TEXT("ShieldBreak"), Shield->GetComponentLocation());
	// The shield halves fall away as physics debris.
	Shield->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	Shield->SetCollisionProfileName(TEXT("PhysicsActor"));
	Shield->SetCollisionResponseToChannel(ECC_MythWeapon, ECR_Ignore);
	Shield->SetCollisionResponseToChannel(ECC_MythProjectile, ECR_Ignore);
	Shield->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Shield->SetSimulatePhysics(true);
	Shield->AddImpulse(GetActorForwardVector() * 300.f + FVector(0.f, 0.f, 200.f), NAME_None, true);
	ShieldBoss->SetVisibility(false);

	// Berserk: faster, quicker blows, turns faster.
	MoveSpeed *= 1.45f;
	AttackWindup *= 0.7f;
	AttackCooldown *= 0.6f;
	GetCharacterMovement()->MaxWalkSpeed = MoveSpeed;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 360.f, 0.f);
	Stagger(0.8f);
}

bool AMythEnemy_Draugr::TickCombat(AMythEnemyAIController& AI, APawn* Target, bool bTargetVisible, float DeltaSeconds)
{
	if (bCharging)
	{
		return true;
	}
	if (!Target || !bTargetVisible)
	{
		return false; // generic search/approach
	}
	const float Distance = FVector::Dist2D(GetActorLocation(), Target->GetActorLocation());
	// Shield charge from mid range (only with the shield up: it leads with it).
	if (HasShield() && Distance >= ChargeMinDistance && Distance <= ChargeMaxDistance && CanStartAttack())
	{
		bNextAttackIsCharge = true;
		if (AI.TryBeginAttack(Target))
		{
			return true;
		}
		bNextAttackIsCharge = false;
	}
	if (Distance <= AttackRange && AI.TryBeginAttack(Target))
	{
		bNextAttackIsCharge = false;
		return true;
	}
	// Advance steadily, shield first, no circling: it is a wall that walks.
	AI.MoveTowardLocation(Target->GetActorLocation(), AttackRange * 0.6f);
	return true;
}

void AMythEnemy_Draugr::ExecuteAttack()
{
	AActor* Target = AttackTarget.Get();
	if (IsDead() || !Target)
	{
		FinishAttack();
		return;
	}
	const FVector ToTarget = Target->GetActorLocation() - GetActorLocation();
	if (bNextAttackIsCharge)
	{
		bNextAttackIsCharge = false;
		bCharging = true;
		bChargeHit = false;
		ChargeDirection = ToTarget.GetSafeNormal2D();
		ChargeEndTime = GetWorld()->GetTimeSeconds() + FMath::Min(ToTarget.Size2D() / ChargeSpeed + 0.25f, 1.1f);
		GetCharacterMovement()->MaxWalkSpeed = ChargeSpeed;
		GetCharacterMovement()->MaxAcceleration = 8000.f;
		return; // Tick drives the charge and schedules recovery
	}

	// Shield bash: short range, big knockback.
	const float Facing = FVector::DotProduct(GetActorForwardVector(), ToTarget.GetSafeNormal2D());
	if (ToTarget.Size2D() <= AttackRange + 60.f && Facing > 0.3f)
	{
		UGameplayStatics::ApplyDamage(Target, AttackDamage, GetController(), this, UMythDamageType_Physical::StaticClass());
		if (ACharacter* Victim = Cast<ACharacter>(Target))
		{
			Victim->LaunchCharacter(ToTarget.GetSafeNormal2D() * Knockback + FVector(0.f, 0.f, 300.f), true, true);
		}
		AMythBurst::Spawn(GetWorld(), GetActorLocation() + ToTarget.GetSafeNormal() * 90.f, FrostBlue, 40.f, 0.15f, 4000.f);
	}
	GetWorldTimerManager().SetTimer(AttackTimer, this, &AMythEnemy_Draugr::FinishAttack, AttackRecovery, false);
}

void AMythEnemy_Draugr::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bCharging)
	{
		return;
	}
	const bool bInterrupted = IsDead() || !bAttacking;
	if (!bInterrupted)
	{
		AddMovementInput(ChargeDirection, 1.f);
		AActor* Target = AttackTarget.Get();
		if (Target && !bChargeHit && FVector::Dist2D(GetActorLocation(), Target->GetActorLocation()) < 150.f)
		{
			bChargeHit = true;
			UGameplayStatics::ApplyDamage(Target, AttackDamage * 1.25f, GetController(), this, UMythDamageType_Physical::StaticClass());
			if (ACharacter* Victim = Cast<ACharacter>(Target))
			{
				Victim->LaunchCharacter(ChargeDirection * Knockback * 1.2f + FVector(0.f, 0.f, 380.f), true, true);
			}
			AMythBurst::Spawn(GetWorld(), Target->GetActorLocation(), FrostBlue, 60.f, 0.2f, 6000.f);
		}
	}
	if (bInterrupted || bChargeHit || GetWorld()->GetTimeSeconds() >= ChargeEndTime)
	{
		bCharging = false;
		GetCharacterMovement()->MaxWalkSpeed = MoveSpeed;
		GetCharacterMovement()->MaxAcceleration = 2400.f;
		if (!bInterrupted)
		{
			// Winded after the charge: a window to get behind it.
			GetWorldTimerManager().SetTimer(AttackTimer, this, &AMythEnemy_Draugr::FinishAttack, AttackRecovery * 1.5f, false);
		}
	}
}

void AMythEnemy_Draugr::OnDied(AController* Killer)
{
	bCharging = false;
	if (HasShield())
	{
		// Drop the shield with the body.
		Shield->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		Shield->SetCollisionProfileName(TEXT("PhysicsActor"));
		Shield->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		Shield->SetSimulatePhysics(true);
	}
}

#undef LOCTEXT_NAMESPACE
