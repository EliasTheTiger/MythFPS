#include "AI/Bosses/MythBoss.h"
#include "AI/MythEnemyAIController.h"
#include "Combat/MythHealthComponent.h"
#include "Core/MythFx.h"
#include "Core/MythVisuals.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "TimerManager.h"

AMythBoss::AMythBoss()
{
	EnemyRole = EMythEnemyRole::Boss;
	PhaseThresholds = { 0.66f, 0.33f };
	GetCharacterMovement()->bUseRVOAvoidance = false;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 240.f, 0.f);
}

void AMythBoss::BeginPlay()
{
	Super::BeginPlay();
	if (ArenaRadius <= 0.f)
	{
		ArenaCenter = GetActorLocation();
	}
}

float AMythBoss::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (bTransitioning)
	{
		return 0.f; // roaring between phases: untouchable
	}
	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (Applied > 0.f && !IsDead())
	{
		// Thresholds are descending: count how many are already crossed.
		const float Fraction = Health->GetHealthFraction();
		int32 TargetPhase = 1;
		for (const float Threshold : PhaseThresholds)
		{
			if (Fraction <= Threshold)
			{
				++TargetPhase;
			}
		}
		if (TargetPhase > Phase)
		{
			BeginPhaseTransition(TargetPhase);
		}
	}
	return Applied;
}

void AMythBoss::BeginPhaseTransition(int32 NewPhase)
{
	bTransitioning = true;
	PendingPhase = NewPhase;
	BossPoise = 0.f;
	InterruptAttack();
	GetCharacterMovement()->StopMovementImmediately();

	// Roar: a shove that clears space around the boss.
	AMythBurst::Spawn(GetWorld(), GetActorLocation(), MythPalette::DivineGold, 420.f, 0.6f, 60000.f);
	if (ACharacter* Player = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		const FVector ToPlayer = Player->GetActorLocation() - GetActorLocation();
		if (ToPlayer.Size2D() < 700.f)
		{
			Player->LaunchCharacter(ToPlayer.GetSafeNormal2D() * 1100.f + FVector(0.f, 0.f, 350.f), true, true);
		}
	}
	OnPhaseTransitionBegin(NewPhase);
	GetWorldTimerManager().SetTimer(PhaseTimer, this, &AMythBoss::EndPhaseTransition, PhaseTransitionTime, false);
}

void AMythBoss::EndPhaseTransition()
{
	if (IsDead())
	{
		return;
	}
	bTransitioning = false;
	Phase = PendingPhase;
	OnPhaseStarted(Phase);
	OnPhaseChanged.Broadcast(this, Phase);
}

void AMythBoss::Stagger(float Duration)
{
	if (bTransitioning)
	{
		return;
	}
	// Bosses shrug off single hits: weak point hits (longer stagger requests) build more poise.
	BossPoise += Duration >= 0.5f ? 25.f : 10.f;
	LastPoiseHitTime = GetWorld()->GetTimeSeconds();
	if (BossPoise >= BossMaxPoise)
	{
		BossPoise = 0.f;
		AMythBurst::Spawn(GetWorld(), GetHeadLocation(), MythPalette::DivineGold, 160.f, 0.4f, 20000.f);
		Super::Stagger(PoiseStaggerTime);
	}
}

void AMythBoss::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (IsDead())
	{
		return;
	}
	// BossPoise recovers if the heroine stops hitting the weak point.
	if (GetWorld()->GetTimeSeconds() - LastPoiseHitTime > 3.f)
	{
		BossPoise = FMath::Max(0.f, BossPoise - 12.f * DeltaSeconds);
	}
	if (bTransitioning)
	{
		// Shudder in place while roaring.
		WeakPointGlow->SetIntensity(30000.f + 15000.f * FMath::Sin(GetWorld()->GetTimeSeconds() * 25.f));
	}
}

FVector AMythBoss::ProjectToFloor(const FVector& Location) const
{
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BossFloor), false, this);
	if (GetWorld()->LineTraceSingleByObjectType(Hit, Location + FVector(0.f, 0.f, 600.f), Location - FVector(0.f, 0.f, 2000.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		return Hit.ImpactPoint;
	}
	return FVector(Location.X, Location.Y, GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
}

FVector AMythBoss::RandomFloorPoint(float MinDistanceFromCenter) const
{
	const float Radius = ArenaRadius > 0.f ? ArenaRadius * 0.85f : 1500.f;
	const float Distance = FMath::FRandRange(FMath::Min(MinDistanceFromCenter, Radius), Radius);
	const float Angle = FMath::FRandRange(0.f, 2.f * PI);
	return ProjectToFloor(ArenaCenter + FVector(FMath::Cos(Angle) * Distance, FMath::Sin(Angle) * Distance, 0.f));
}
