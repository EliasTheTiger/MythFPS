#include "AI/Enemies/MythEnemy_NavkaWitch.h"
#include "AI/MythEnemyAIController.h"
#include "AI/MythBestiary.h"
#include "Combat/MythHealthComponent.h"
#include "Combat/MythProjectile.h"
#include "Core/MythFx.h"
#include "Core/MythVisuals.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Core/MythAudio.h"

#define LOCTEXT_NAMESPACE "MythEnemy"

namespace
{
	const FLinearColor MarshGreen(0.25f, 0.85f, 0.45f);
	const FLinearColor Bog(0.12f, 0.14f, 0.09f);
	const FLinearColor DrownedSkin(0.42f, 0.46f, 0.44f);
}

AMythEnemy_NavkaWitch::AMythEnemy_NavkaWitch()
{
	EnemyRole = EMythEnemyRole::Summoner;
	VoiceSet = TEXT("Navka");
}

FText AMythEnemy_NavkaWitch::GetDisplayName() const
{
	return LOCTEXT("NavkaWitch", "Навья ворожея");
}

void AMythEnemy_NavkaWitch::ApplyRoleDefaults()
{
	UStaticMesh* Sphere = MythVisuals::Sphere();
	UStaticMesh* Cone = MythVisuals::Cone();

	GetCapsuleComponent()->SetCapsuleSize(36.f, 90.f);
	Health->MaxHealth = 110.f;
	MoveSpeed = 340.f; AttackRange = 2200.f; PreferredDistance = 1900.f; AttackDamage = 12.f; AttackWindup = 0.7f; AttackRecovery = 0.6f; AttackCooldown = 2.0f;
	ProjectileSpeed = 1100.f; SightRadius = 3000.f; HearingRange = 3200.f; WeakPointBonus = 2.5f; ExperienceReward = 60; IchorReward = 30;
	BaseWindup = AttackWindup;

	// Hunched figure in a sodden shroud, long hair, a wreath of pale lights.
	BodyMesh->SetStaticMesh(Cone);
	BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, -18.f));
	BodyMesh->SetRelativeScale3D(FVector(0.75f, 0.75f, 1.45f));
	HeadMesh->SetStaticMesh(Sphere);
	HeadMesh->SetRelativeLocation(FVector(8.f, 0.f, 66.f));
	HeadMesh->SetRelativeScale3D(FVector(0.34f, 0.32f, 0.4f));
	WeakPoint->SetStaticMesh(Sphere);
	WeakPoint->SetRelativeLocation(FVector(0.f, 0.f, 92.f)); // wreath of corpse-lights above the head
	WeakPoint->SetRelativeScale3D(FVector(0.32f, 0.32f, 0.1f));
	WeakPointGlow->SetLightColor(MarshGreen);

	HeadColor = DrownedSkin;
	FinishRoleDefaults(Bog);
	if (GetWorld() && GetWorld()->IsGameWorld())
	{
		MythVisuals::Tint(WeakPoint, MarshGreen * 5.f);
	}
}

void AMythEnemy_NavkaWitch::BuildRoleLook()
{
	UStaticMesh* Cube = MythVisuals::Cube();
	UStaticMesh* Sphere = MythVisuals::Sphere();
	UStaticMesh* Cone = MythVisuals::Cone();

	AttachToBone(BodyMesh, TEXT("spine_02"), FVector(0.f, 0.f, -10.f), FRotator::ZeroRotator, FVector(0.45f, 0.5f, 1.2f));
	AttachToBone(HeadMesh, TEXT("head"), FVector(2.f, 0.f, 6.f), FRotator::ZeroRotator, FVector(0.28f));
	AttachToBone(WeakPoint, TEXT("head"), FVector(0.f, 0.f, 22.f), FRotator::ZeroRotator, FVector(0.26f, 0.26f, 0.08f));

	// Long wet hair down the back, a shroud, river weed and a ring of floating lights.
	AddDecoration(Cube, TEXT("head"), FVector(-10.f, 0.f, -14.f), FRotator(-10.f, 0.f, 0.f), FVector(8.f, 22.f, 48.f), EMythSurface::Leather, Bog * 0.6f);
	AddDecoration(Cone, TEXT("pelvis"), FVector(0.f, 0.f, -30.f), FRotator(180.f, 0.f, 0.f), FVector(56.f, 56.f, 80.f), EMythSurface::Leather, Bog);
	AddDecoration(Cone, TEXT("spine_05"), FVector(-4.f, 0.f, 4.f), FRotator(180.f, 0.f, 0.f), FVector(48.f, 52.f, 50.f), EMythSurface::Leather, Bog * 1.3f);
	for (int32 Index = 0; Index < 5; ++Index)
	{
		const float Angle = Index * 72.f;
		const FVector Offset(FMath::Cos(FMath::DegreesToRadians(Angle)) * 14.f, FMath::Sin(FMath::DegreesToRadians(Angle)) * 14.f, 22.f);
		AddDecoration(Sphere, TEXT("head"), Offset, FRotator::ZeroRotator, FVector(5.f), EMythSurface::Glow, MarshGreen * 4.f);
	}
	ApplySkin(EMythSurface::Flesh, DrownedSkin, MarshGreen * 0.5f);
}

int32 AMythEnemy_NavkaWitch::CountLivingMinions()
{
	Minions.RemoveAll([](const TWeakObjectPtr<AMythEnemy>& Minion) { return !Minion.IsValid() || Minion->IsDead(); });
	return Minions.Num();
}

bool AMythEnemy_NavkaWitch::TickCombat(AMythEnemyAIController& AI, APawn* Target, bool bTargetVisible, float DeltaSeconds)
{
	if (!Target)
	{
		return false;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	const FVector SelfLocation = GetActorLocation();
	const FVector TargetLocation = bTargetVisible ? Target->GetActorLocation() : AI.GetLastKnownTargetLocation();
	const float Distance = FVector::Dist2D(SelfLocation, TargetLocation);

	// Raise the dead whenever the cooldown allows and the host is thin. Needs no line of sight.
	const bool bWantsSummon = Now - LastSummonTime >= SummonCooldown && CountLivingMinions() + MinionsPerSummon <= MaxMinions;
	if (bWantsSummon && CanStartAttack())
	{
		bChannelingSummon = true;
		AttackWindup = SummonChannelTime;
		// Summoning isn't an attack on the heroine: it doesn't take a director token.
		AI.StopMoving();
		BeginAttack(Target);
		return true;
	}
	if (bTargetVisible && Distance <= AttackRange && Distance > 500.f)
	{
		bChannelingSummon = false;
		AttackWindup = BaseWindup;
		if (AI.TryBeginAttack(Target))
		{
			return true;
		}
	}

	// Keep the dead between her and the heroine: back away, drift sideways.
	const FVector ToTarget = (TargetLocation - SelfLocation).GetSafeNormal2D();
	const FVector Side = FVector::CrossProduct(ToTarget, FVector::UpVector);
	if (Distance < PreferredDistance * 0.8f)
	{
		AI.MoveTowardLocation(SelfLocation - ToTarget * 500.f + Side * AI.GetStrafeSign() * 200.f, 50.f);
	}
	else if (!bTargetVisible || Distance > PreferredDistance * 1.3f)
	{
		AI.MoveTowardLocation(TargetLocation, PreferredDistance);
	}
	else
	{
		AI.MoveTowardLocation(SelfLocation + Side * AI.GetStrafeSign() * 200.f, 40.f);
	}
	return true;
}

void AMythEnemy_NavkaWitch::SummonMinions()
{
	LastSummonTime = GetWorld()->GetTimeSeconds();
	const FVector Forward = GetActorForwardVector();
	for (int32 Index = 0; Index < MinionsPerSummon; ++Index)
	{
		// The navki crawl out of the ground in front of her, toward the heroine.
		const float Yaw = (Index - (MinionsPerSummon - 1) * 0.5f) * 50.f;
		const FVector Offset = FRotator(0.f, Yaw, 0.f).RotateVector(Forward) * 260.f;
		FVector Location = GetActorLocation() + Offset;
		FHitResult Ground;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(WitchSummon), false, this);
		if (GetWorld()->LineTraceSingleByChannel(Ground, Location + FVector(0.f, 0.f, 200.f), Location - FVector(0.f, 0.f, 600.f), ECC_Visibility, Params))
		{
			Location = Ground.ImpactPoint + FVector(0.f, 0.f, 100.f);
		}
		AMythBurst::Spawn(GetWorld(), Location - FVector(0.f, 0.f, 60.f), MarshGreen, 130.f, 0.5f, 20000.f);
		if (AMythEnemy* Navka = MythBestiary::SpawnEnemy(GetWorld(), EMythEnemyRole::Chaser, FTransform(GetActorRotation(), Location), true, this))
		{
			// Frail and worthless to farm: the witch is the real prize.
			Navka->GetHealth()->SetMaxHealth(40.f, false);
			Navka->ExperienceReward = 4;
			Navka->IchorReward = 2;
			Navka->bExplodesOnDeath = false; // drowned dead, not ichor-swollen
			Minions.Add(Navka);
		}
	}
}

void AMythEnemy_NavkaWitch::ThrowWisp(AActor* Target)
{
	const FVector Muzzle = GetActorLocation() + FVector(0.f, 0.f, 90.f) + GetActorForwardVector() * 40.f;
	const FVector Direction = (Target->GetActorLocation() + FVector(0.f, 0.f, 20.f) - Muzzle).GetSafeNormal();
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.Instigator = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	UMythAudioSubsystem::PlayAt(this, TEXT("WispCast"), Muzzle);
	if (AMythProjectile* Wisp = GetWorld()->SpawnActor<AMythProjectile>(AMythProjectile::StaticClass(), FTransform(Direction.Rotation(), Muzzle), Params))
	{
		Wisp->Damage = AttackDamage;
		Wisp->WeakPointMultiplier = 1.f;
		Wisp->Impulse = 0.f;
		Wisp->SetVisual(MarshGreen, FVector(0.18f));
		Wisp->Launch(Direction, ProjectileSpeed, 0.f);
	}
}

void AMythEnemy_NavkaWitch::ExecuteAttack()
{
	AActor* Target = AttackTarget.Get();
	if (IsDead())
	{
		FinishAttack();
		return;
	}
	if (bChannelingSummon)
	{
		SummonMinions();
	}
	else if (Target)
	{
		ThrowWisp(Target);
	}
	bChannelingSummon = false;
	AttackWindup = BaseWindup;
	GetWorldTimerManager().SetTimer(AttackTimer, this, &AMythEnemy_NavkaWitch::FinishAttack, AttackRecovery, false);
}

void AMythEnemy_NavkaWitch::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!IsDead() && bChannelingSummon && !bAttacking)
	{
		// The channel was broken (weak point hit): the dead stay in the ground for now.
		bChannelingSummon = false;
		AttackWindup = BaseWindup;
		LastSummonTime = GetWorld()->GetTimeSeconds() - SummonCooldown * 0.5f;
	}
	if (!IsDead() && bChannelingSummon)
	{
		// The wreath blazes during the channel: an obvious target.
		WeakPointGlow->SetIntensity(16000.f + 6000.f * FMath::Sin(GetWorld()->GetTimeSeconds() * 18.f));
	}
}

void AMythEnemy_NavkaWitch::OnDied(AController* Killer)
{
	// The navki are bound to her: they fall when she does.
	for (const TWeakObjectPtr<AMythEnemy>& Minion : Minions)
	{
		if (Minion.IsValid() && !Minion->IsDead())
		{
			AMythBurst::Spawn(GetWorld(), Minion->GetActorLocation(), MarshGreen, 80.f, 0.4f, 8000.f);
			Minion->GetHealth()->Kill(Killer);
		}
	}
	Minions.Reset();
}

#undef LOCTEXT_NAMESPACE
