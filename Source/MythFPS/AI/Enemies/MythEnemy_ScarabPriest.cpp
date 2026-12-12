#include "AI/Enemies/MythEnemy_ScarabPriest.h"
#include "AI/MythEnemyAIController.h"
#include "Combat/MythHealthComponent.h"
#include "Combat/MythProjectile.h"
#include "Core/MythFx.h"
#include "Core/MythVisuals.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Core/MythAudio.h"

#define LOCTEXT_NAMESPACE "MythEnemy"

namespace
{
	const FLinearColor ScarabSunGold(1.0f, 0.62f, 0.12f);
	const FLinearColor ScarabLinen(0.62f, 0.55f, 0.42f);
	const FLinearColor ScarabLapis(0.06f, 0.12f, 0.45f);
}

AMythEnemy_ScarabPriest::AMythEnemy_ScarabPriest()
{
	EnemyRole = EMythEnemyRole::Caster;
	VoiceSet = TEXT("Scarab");
}

FText AMythEnemy_ScarabPriest::GetDisplayName() const
{
	return LOCTEXT("ScarabPriest", "Жрец скарабеев");
}

void AMythEnemy_ScarabPriest::ApplyRoleDefaults()
{
	UStaticMesh* Sphere = MythVisuals::Sphere();
	UStaticMesh* Cylinder = MythVisuals::Cylinder();
	UStaticMesh* Cone = MythVisuals::Cone();

	GetCapsuleComponent()->SetCapsuleSize(36.f, 94.f);
	Health->MaxHealth = 75.f;
	MoveSpeed = 360.f; AttackRange = 2600.f; PreferredDistance = 1600.f; AttackDamage = 20.f; AttackWindup = 0.9f; AttackRecovery = 0.5f; AttackCooldown = 2.4f;
	ProjectileSpeed = 1500.f; SightRadius = 3400.f; HearingRange = 2600.f; WeakPointBonus = 2.f; ExperienceReward = 40; IchorReward = 20;

	// Tall robed figure (a cone of linen), a narrow wrapped head, a scarab on the brow.
	BodyMesh->SetStaticMesh(Cone);
	BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, -20.f));
	BodyMesh->SetRelativeScale3D(FVector(0.7f, 0.7f, 1.5f));
	HeadMesh->SetStaticMesh(Cylinder);
	HeadMesh->SetRelativeLocation(FVector(0.f, 0.f, 72.f));
	HeadMesh->SetRelativeScale3D(FVector(0.3f, 0.3f, 0.42f));
	WeakPoint->SetStaticMesh(Sphere);
	WeakPoint->SetRelativeLocation(FVector(16.f, 0.f, 80.f));
	WeakPoint->SetRelativeScale3D(FVector(0.15f, 0.2f, 0.12f));
	WeakPointGlow->SetLightColor(ScarabSunGold);

	HeadColor = ScarabLinen * 0.8f;
	FinishRoleDefaults(ScarabLinen);
	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		MythVisuals::Tint(WeakPoint, ScarabSunGold * 5.f);
	}
}

void AMythEnemy_ScarabPriest::BuildRoleLook()
{
	UStaticMesh* Cube = MythVisuals::Cube();
	UStaticMesh* Sphere = MythVisuals::Sphere();
	UStaticMesh* Cylinder = MythVisuals::Cylinder();
	UStaticMesh* Cone = MythVisuals::Cone();

	AttachToBone(BodyMesh, TEXT("spine_02"), FVector(0.f, 0.f, -10.f), FRotator::ZeroRotator, FVector(0.45f, 0.5f, 1.25f));
	AttachToBone(HeadMesh, TEXT("head"), FVector(2.f, 0.f, 6.f), FRotator::ZeroRotator, FVector(0.28f));
	AttachToBone(WeakPoint, TEXT("head"), FVector(13.f, 0.f, 12.f), FRotator::ZeroRotator, FVector(0.1f, 0.14f, 0.08f));

	// Striped headdress falling to the shoulders, a broad lapis collar, linen kilt and a staff.
	AddDecoration(Cylinder, TEXT("head"), FVector(-2.f, 0.f, 8.f), FRotator::ZeroRotator, FVector(26.f, 30.f, 20.f), EMythSurface::Plain, ScarabSunGold * 0.6f);
	AddDecoration(Cube, TEXT("head"), FVector(-4.f, 13.f, -10.f), FRotator(0.f, 0.f, 8.f), FVector(10.f, 4.f, 30.f), EMythSurface::Plain, ScarabLapis);
	AddDecoration(Cube, TEXT("head"), FVector(-4.f, -13.f, -10.f), FRotator(0.f, 0.f, -8.f), FVector(10.f, 4.f, 30.f), EMythSurface::Plain, ScarabLapis);
	AddDecoration(Cylinder, TEXT("spine_05"), FVector(2.f, 0.f, 6.f), FRotator::ZeroRotator, FVector(42.f, 46.f, 6.f), EMythSurface::Bronze, ScarabSunGold * 0.7f);
	AddDecoration(Cylinder, TEXT("spine_05"), FVector(2.f, 0.f, 3.f), FRotator::ZeroRotator, FVector(44.f, 48.f, 3.f), EMythSurface::Plain, ScarabLapis);
	AddDecoration(Cone, TEXT("pelvis"), FVector(0.f, 0.f, -24.f), FRotator(180.f, 0.f, 0.f), FVector(44.f, 44.f, 60.f), EMythSurface::Leather, ScarabLinen);
	AddDecoration(Cylinder, TEXT("hand_r"), FVector(0.f, 0.f, 0.f), FRotator::ZeroRotator, FVector(4.f, 4.f, 170.f), EMythSurface::Wood, MythPalette::Wood);
	AddDecoration(Sphere, TEXT("hand_r"), FVector(0.f, 0.f, 90.f), FRotator::ZeroRotator, FVector(14.f), EMythSurface::Glow, ScarabSunGold * 4.f); // sun disc on the staff
	ApplySkin(EMythSurface::Flesh, ScarabLinen * 0.7f, ScarabSunGold * 0.4f);
}

bool AMythEnemy_ScarabPriest::TrySandStep(const FVector& AwayFrom)
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - LastBlinkTime < BlinkCooldown)
	{
		return false;
	}
	const FVector Start = GetActorLocation();
	const FVector Away = (Start - AwayFrom).GetSafeNormal2D();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PriestBlink), false, this);
	// Try a few directions roughly away from the heroine, pick the first with clear ground.
	for (int32 Attempt = 0; Attempt < 6; ++Attempt)
	{
		const float Yaw = FMath::FRandRange(-70.f, 70.f);
		const FVector Dir = FRotator(0.f, Yaw, 0.f).RotateVector(Away);
		const FVector Candidate = Start + Dir * FMath::FRandRange(900.f, 1300.f);
		FHitResult Wall;
		if (GetWorld()->LineTraceSingleByChannel(Wall, Start, Candidate, ECC_Visibility, Params))
		{
			continue;
		}
		FHitResult Ground;
		if (!GetWorld()->LineTraceSingleByChannel(Ground, Candidate + FVector(0.f, 0.f, 300.f), Candidate - FVector(0.f, 0.f, 800.f), ECC_Visibility, Params))
		{
			continue;
		}
		const FVector Destination = Ground.ImpactPoint + FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 5.f);
		if (TeleportTo(Destination, GetActorRotation()))
		{
			AMythBurst::Spawn(GetWorld(), Start, ScarabLinen, 120.f, 0.4f, 6000.f);
			AMythBurst::Spawn(GetWorld(), Destination, ScarabLinen, 120.f, 0.4f, 6000.f);
			LastBlinkTime = Now;
			return true;
		}
	}
	return false;
}

bool AMythEnemy_ScarabPriest::TickCombat(AMythEnemyAIController& AI, APawn* Target, bool bTargetVisible, float DeltaSeconds)
{
	if (!Target)
	{
		return false;
	}
	const FVector SelfLocation = GetActorLocation();
	const FVector TargetLocation = bTargetVisible ? Target->GetActorLocation() : AI.GetLastKnownTargetLocation();
	const float Distance = FVector::Dist2D(SelfLocation, TargetLocation);

	// Too close: vanish in sand.
	if (Distance < BlinkTriggerDistance && TrySandStep(TargetLocation))
	{
		AI.StopMoving();
		return true;
	}

	if (bTargetVisible && Distance <= AttackRange && AI.TryBeginAttack(Target))
	{
		return true;
	}

	const FVector ToTarget = (TargetLocation - SelfLocation).GetSafeNormal2D();
	const FVector Side = FVector::CrossProduct(ToTarget, FVector::UpVector);
	if (!bTargetVisible)
	{
		AI.MoveTowardLocation(TargetLocation, 300.f); // find a firing line
	}
	else if (Distance < PreferredDistance * 0.75f)
	{
		AI.MoveTowardLocation(SelfLocation - ToTarget * 500.f + Side * AI.GetStrafeSign() * 150.f, 50.f);
	}
	else if (Distance > PreferredDistance * 1.3f)
	{
		AI.MoveTowardLocation(TargetLocation, PreferredDistance);
	}
	else
	{
		AI.MoveTowardLocation(SelfLocation + Side * AI.GetStrafeSign() * 250.f, 40.f);
	}
	return true;
}

void AMythEnemy_ScarabPriest::LaunchOrb(const FVector& Muzzle, const FVector& TargetPoint)
{
	FVector Velocity;
	if (!UGameplayStatics::SuggestProjectileVelocity_CustomArc(this, Velocity, Muzzle, TargetPoint, 0.f, 0.35f))
	{
		Velocity = (TargetPoint - Muzzle).GetSafeNormal() * ProjectileSpeed + FVector(0.f, 0.f, 400.f);
	}
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.Instigator = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	UMythAudioSubsystem::PlayAt(this, TEXT("OrbCast"), Muzzle);
	if (AMythProjectile* Orb = GetWorld()->SpawnActor<AMythProjectile>(AMythProjectile::StaticClass(), FTransform(Velocity.Rotation(), Muzzle), Params))
	{
		// An "explosive" projectile with an instant fuse: bursts where it lands.
		Orb->Damage = 0.f;
		Orb->Impulse = 0.f;
		Orb->bExplosive = true;
		Orb->FuseTime = 0.05f;
		Orb->ExplosionRadius = OrbBlastRadius;
		Orb->ExplosionDamage = AttackDamage;
		Orb->SelfDamageScale = 0.f;
		Orb->SetVisual(ScarabSunGold, FVector(0.22f));
		Orb->Launch(Velocity.GetSafeNormal(), Velocity.Size(), 1.f);
	}
}

void AMythEnemy_ScarabPriest::ExecuteAttack()
{
	AActor* Target = AttackTarget.Get();
	if (IsDead() || !Target)
	{
		FinishAttack();
		return;
	}
	const FVector Muzzle = GetActorLocation() + FVector(0.f, 0.f, 120.f) + GetActorForwardVector() * 40.f;
	const FVector Ground = Target->GetActorLocation() - FVector(0.f, 0.f, 60.f);
	// Lead: aim at where she will be when the orb lands.
	const float Flight = FVector::Dist(Muzzle, Ground) / ProjectileSpeed;
	const FVector Predicted = Ground + Target->GetVelocity() * Flight * 0.6f;

	++CastCount;
	LaunchOrb(Muzzle, Predicted);
	if (CastCount % 3 == 0)
	{
		// Fan of three: don't strafe in a straight line.
		const FVector Side = FVector::CrossProduct((Predicted - Muzzle).GetSafeNormal2D(), FVector::UpVector);
		LaunchOrb(Muzzle, Predicted + Side * 380.f);
		LaunchOrb(Muzzle, Predicted - Side * 380.f);
	}
	AMythBurst::Spawn(GetWorld(), Muzzle, ScarabSunGold, 40.f, 0.2f, 6000.f);
	GetWorldTimerManager().SetTimer(AttackTimer, this, &AMythEnemy_ScarabPriest::FinishAttack, AttackRecovery, false);
}

#undef LOCTEXT_NAMESPACE
