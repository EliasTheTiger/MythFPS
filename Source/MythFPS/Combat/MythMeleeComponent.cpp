#include "Combat/MythMeleeComponent.h"
#include "Combat/MythCombatFeedback.h"
#include "Combat/MythCombatStatics.h"
#include "Combat/MythDamageTypes.h"
#include "Combat/MythHealthComponent.h"
#include "Combat/MythSparkPowerComponent.h"
#include "Combat/MythWeapon.h"
#include "AI/MythEnemy.h"
#include "Core/MythFx.h"
#include "Core/MythTypes.h"
#include "Core/MythVisuals.h"
#include "Player/MythCharacter.h"
#include "World/MythFireSubsystem.h"
#include "Camera/CameraComponent.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "Perception/AISense_Hearing.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "MythMelee"

UMythMeleeComponent::UMythMeleeComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

AMythCharacter* UMythMeleeComponent::GetHero() const
{
	return Cast<AMythCharacter>(GetOwner());
}

float UMythMeleeComponent::GetReadiness() const
{
	return FMath::Clamp((GetWorld()->GetTimeSeconds() - LastMeleeTime) / FMath::Max(Cooldown, 0.01f), 0.f, 1.f);
}

void UMythMeleeComponent::TryMelee()
{
	AMythCharacter* Hero = GetHero();
	const float Now = GetWorld()->GetTimeSeconds();
	if (!Hero || Hero->IsDead() || bExecuting || Now - LastMeleeTime < Cooldown)
	{
		return;
	}
	LastMeleeTime = Now;
	if (AMythEnemy* Target = FindFinisherTarget())
	{
		BeginFinisher(Target);
		return;
	}
	Bash();
}

AMythEnemy* UMythMeleeComponent::FindFinisherTarget() const
{
	const AMythCharacter* Hero = GetHero();
	const UCameraComponent* Camera = Hero ? Hero->GetFirstPersonCamera() : nullptr;
	if (!Camera || Hero->IsDead())
	{
		return nullptr;
	}
	const FVector Eye = Camera->GetComponentLocation();
	const FVector Forward = Camera->GetForwardVector();
	const float CosCone = FMath::Cos(FMath::DegreesToRadians(FinisherConeHalfAngleDegrees));

	AMythEnemy* Best = nullptr;
	float BestScore = TNumericLimits<float>::Max();
	for (TActorIterator<AMythEnemy> It(GetWorld()); It; ++It)
	{
		AMythEnemy* Enemy = *It;
		if (!Enemy->IsFinisherReady())
		{
			continue;
		}
		const FVector Target = Enemy->GetActorLocation();
		const FVector ToTarget = Target - Eye;
		const float Distance = ToTarget.Size();
		if (Distance > FinisherRange + 60.f || FMath::Abs(Target.Z - Hero->GetActorLocation().Z) > 220.f)
		{
			continue;
		}
		const float Facing = FVector::DotProduct(ToTarget.GetSafeNormal(), Forward);
		if (Facing < CosCone && Distance > 120.f)
		{
			continue;
		}
		FHitResult Block;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(MythFinisherLos), false, Hero);
		Params.AddIgnoredActor(Enemy);
		if (GetWorld()->LineTraceSingleByChannel(Block, Eye, Target, ECC_Visibility, Params))
		{
			continue;
		}
		// Prefer what the crosshair is on, then what is closest.
		const float Score = Distance * (2.f - Facing);
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = Enemy;
		}
	}
	return Best;
}

void UMythMeleeComponent::Bash()
{
	AMythCharacter* Hero = GetHero();
	UCameraComponent* Camera = Hero->GetFirstPersonCamera();
	UWorld* World = GetWorld();
	const float Now = World->GetTimeSeconds();
	const FVector Eye = Camera->GetComponentLocation();
	const FVector Forward = Camera->GetForwardVector();
	const FVector Forward2D = Forward.GetSafeNormal2D();
	AController* HeroController = Hero->GetController();

	const bool bRam = Now - Hero->GetLastDashTime() < DashWindow;
	const bool bSweep = Hero->IsSliding();
	const float DamageScale = bRam ? 1.6f : (bSweep ? 1.2f : 1.f);
	const float KnockScale = bRam ? 1.6f : 1.f;
	const float CosCone = FMath::Cos(FMath::DegreesToRadians(ConeHalfAngleDegrees));

	if (AMythWeapon* Weapon = Hero->GetCurrentWeapon())
	{
		Weapon->PlayMeleeSwing(false);
	}

	// Everything the swing could touch: enemy hitboxes, breakables, loose physics objects.
	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MythMelee), false, Hero);
	World->OverlapMultiByChannel(Overlaps, Eye + Forward * Range * 0.5f, FQuat::Identity, ECC_MythWeapon, FCollisionShape::MakeSphere(Range * 0.6f), Params);

	struct FCandidate
	{
		AActor* Actor = nullptr;
		UPrimitiveComponent* Component = nullptr;
		FVector Point = FVector::ZeroVector;
		float Distance = 0.f;
	};
	TMap<AActor*, FCandidate> Damageables;
	TArray<FCandidate> Props;

	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Actor = Overlap.GetActor();
		UPrimitiveComponent* Component = Overlap.GetComponent();
		if (!Actor || !Component || Actor == Hero || Actor->GetOwner() == Hero)
		{
			continue;
		}
		const FVector Point = Component->Bounds.Origin;
		const FVector ToPoint = Point - Eye;
		const float Distance = ToPoint.Size();
		const bool bInFront = FVector::DotProduct(ToPoint.GetSafeNormal(), Forward) >= CosCone || Distance < 90.f;
		if (!bInFront || Distance > Range + 50.f)
		{
			continue;
		}

		const UMythHealthComponent* Health = Actor->FindComponentByClass<UMythHealthComponent>();
		if (Health && !Health->IsDead())
		{
			FCandidate& Entry = Damageables.FindOrAdd(Actor);
			if (!Entry.Actor || Distance < Entry.Distance)
			{
				Entry = { Actor, Component, Point, Distance };
			}
		}
		else if (Component->IsSimulatingPhysics())
		{
			Props.Add({ Actor, Component, Point, Distance });
		}
	}

	TArray<FCandidate> Targets;
	Damageables.GenerateValueArray(Targets);
	Targets.Sort([](const FCandidate& A, const FCandidate& B) { return A.Distance < B.Distance; });

	int32 Hits = 0;
	bool bEmberBurst = false;
	for (const FCandidate& Target : Targets)
	{
		if (Hits >= MaxTargets)
		{
			break;
		}
		// Walls stop the bracer.
		FHitResult Block;
		FCollisionQueryParams LosParams(SCENE_QUERY_STAT(MythMeleeLos), false, Hero);
		LosParams.AddIgnoredActor(Target.Actor);
		if (World->LineTraceSingleByChannel(Block, Eye, Target.Point, ECC_Visibility, LosParams))
		{
			continue;
		}
		++Hits;

		const FVector Direction = (Target.Point - Eye).GetSafeNormal();
		FHitResult Hit(Target.Actor, Target.Component, Target.Point, -Direction);
		Hit.ImpactPoint = Target.Point;
		Hit.TraceStart = Eye;
		Hit.TraceEnd = Target.Point;

		AMythEnemy* Enemy = Cast<AMythEnemy>(Target.Actor);
		const UMythHealthComponent* Health = Target.Actor->FindComponentByClass<UMythHealthComponent>();
		const bool bWasBurning = Health && Health->IsBurning();

		MythCombat::DealPointDamage(Hero, HeroController, Hit, Direction, Damage * DamageScale, 1.5f, UMythDamageType_Melee::StaticClass(), 60000.f);
		AMythBurst::Spawn(World, Target.Point, MythPalette::DivineGold, 34.f, 0.14f, 6000.f);

		if (Enemy && !Enemy->IsDead())
		{
			const float Lift = bSweep ? 650.f : 220.f;
			Enemy->ApplyKnockback(Forward2D * Knockback * KnockScale + FVector(0.f, 0.f, Lift));
			if (bSweep)
			{
				// The sweep takes the legs out: half the poise in one go.
				Enemy->AddPoiseDamage(Enemy->MaxPoise * 0.5f);
			}
		}

		if (bWasBurning && !bEmberBurst)
		{
			// Hitting a burning enemy bursts its flames over everyone around it.
			bEmberBurst = true;
			UGameplayStatics::ApplyRadialDamage(World, 22.f, Target.Point, 280.f, UMythDamageType_Fire::StaticClass(), { Hero }, Hero, HeroController, true, ECC_Visibility);
			AMythBurst::Spawn(World, Target.Point, MythPalette::Ember, 140.f, 0.3f, 25000.f);
			if (UMythFireSubsystem* Fire = UMythFireSubsystem::Get(this))
			{
				Fire->IgniteAt(Target.Point, 180.f, HeroController);
			}
		}
	}

	for (const FCandidate& Prop : Props)
	{
		Prop.Component->AddImpulse((Forward + FVector(0.f, 0.f, 0.25f)).GetSafeNormal() * 900.f * KnockScale, NAME_None, true);
	}

	UMythCombatFeedbackComponent* Feedback = Hero->GetCombatFeedback();
	if (Feedback)
	{
		Feedback->ReportMeleeSwing(Hits > 0 || Props.Num() > 0);
		if (Hits > 0)
		{
			if (bRam)
			{
				Feedback->ReportStyle(LOCTEXT("Ram", "Таран"), 5, MythPalette::DivineGold);
			}
			else if (bSweep)
			{
				Feedback->ReportStyle(LOCTEXT("Sweep", "Подсечка"), 5, MythPalette::DivineGold);
			}
			if (bEmberBurst)
			{
				Feedback->ReportStyle(LOCTEXT("Embers", "Раскалённый удар"), 10, MythPalette::Ember);
			}
		}
	}
	UAISense_Hearing::ReportNoiseEvent(World, Hero->GetActorLocation(), 0.5f, Hero, 1200.f);
}

void UMythMeleeComponent::BeginFinisher(AMythEnemy* Target)
{
	AMythCharacter* Hero = GetHero();
	bExecuting = true;
	FinisherTarget = Target;
	Target->BeginFinisher(Hero);
	Hero->SetInvulnerableFor(FinisherDelay + 0.45f);

	// Lunge to arm's length and turn to face the victim.
	const FVector ToTarget = Target->GetActorLocation() - Hero->GetActorLocation();
	const float Gap = FMath::Max(0.f, ToTarget.Size2D() - 110.f);
	if (Gap > 20.f)
	{
		Hero->LaunchCharacter(ToTarget.GetSafeNormal2D() * FMath::Min(Gap / FMath::Max(FinisherDelay, 0.05f), 2600.f), true, false);
	}
	if (AController* Controller = Hero->GetController())
	{
		FRotator View = Controller->GetControlRotation();
		View.Yaw = ToTarget.Rotation().Yaw;
		Controller->SetControlRotation(View);
	}
	if (AMythWeapon* Weapon = Hero->GetCurrentWeapon())
	{
		Weapon->PlayMeleeSwing(true);
	}
	if (UMythCombatFeedbackComponent* Feedback = Hero->GetCombatFeedback())
	{
		Feedback->AddFovKick(-5.f);
		Feedback->AddViewPunch(FRotator(-3.f, 0.f, 5.f));
		Feedback->AddTrauma(0.1f);
	}
	GetWorld()->GetTimerManager().SetTimer(FinisherTimer, this, &UMythMeleeComponent::CompleteFinisher, FinisherDelay, false);
}

void UMythMeleeComponent::CompleteFinisher()
{
	bExecuting = false;
	AMythCharacter* Hero = GetHero();
	AMythEnemy* Target = FinisherTarget.Get();
	FinisherTarget = nullptr;
	if (!Target || Target->IsDead())
	{
		return;
	}
	if (!Hero || Hero->IsDead())
	{
		Target->CancelFinisher();
		return;
	}

	Hero->GetCharacterMovement()->StopMovementImmediately();
	const FVector Direction = (Target->GetActorLocation() - Hero->GetActorLocation()).GetSafeNormal2D();
	Target->SetDeathImpulse(Direction + FVector(0.f, 0.f, 0.35f), 1150.f);

	FMythHitReport Report;
	Report.Victim = Target;
	Report.Location = Target->GetHeadLocation();
	Report.Damage = Target->GetHealth()->GetHealth();
	Report.bKilled = true;
	Report.bFinisher = true;
	Report.bMelee = true;
	Target->GetHealth()->Kill(Hero->GetController());

	AMythBurst::Spawn(GetWorld(), Report.Location, MythPalette::DivineGold, 130.f, 0.35f, 30000.f);
	AMythBurst::Spawn(GetWorld(), Target->GetActorLocation(), MythPalette::Ichor, 90.f, 0.3f, 8000.f);

	// The payout that makes finishers worth the risk.
	UMythHealthComponent* Health = Hero->GetHealth();
	Health->Heal(FinisherHeal + Health->MaxHealth * FinisherHealFraction);
	Hero->GetSparkPower()->AddEnergy(FinisherEnergy);
	Hero->GiveAmmoFraction(FinisherAmmoFraction);

	if (UMythCombatFeedbackComponent* Feedback = Hero->GetCombatFeedback())
	{
		Feedback->ReportHit(Report);
	}
	UAISense_Hearing::ReportNoiseEvent(GetWorld(), Hero->GetActorLocation(), 0.7f, Hero, 1500.f);
}

#undef LOCTEXT_NAMESPACE
