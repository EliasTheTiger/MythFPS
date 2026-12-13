#include "Combat/MythSparkPowerComponent.h"
#include "Combat/MythHealthComponent.h"
#include "Combat/MythDamageTypes.h"
#include "Core/MythFx.h"
#include "Core/MythVisuals.h"
#include "World/MythFireSubsystem.h"
#include "Progression/MythProgressionSubsystem.h"
#include "Player/MythCharacter.h"
#include "Combat/MythCombatFeedback.h"
#include "AI/MythEnemy.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "Perception/AISense_Hearing.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Core/MythAudio.h"

UMythSparkPowerComponent::UMythSparkPowerComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UMythSparkPowerComponent::BeginPlay()
{
	Super::BeginPlay();
	Energy = GetMaxEnergy();
}

void UMythSparkPowerComponent::SetBonus(const FMythSparkBonus& NewBonus)
{
	const float OldMax = GetMaxEnergy();
	Bonus = NewBonus;
	// A bigger pool arrives filled by the difference, like max health.
	Energy = FMath::Clamp(Energy + FMath::Max(0.f, GetMaxEnergy() - OldMax), 0.f, GetMaxEnergy());
}

float UMythSparkPowerComponent::GetForgeHeatCost() const
{
	return FMath::Max(8.f, (BaseCost - 3.f * ForgeHeatLevel) * FMath::Max(0.3f, 1.f + Bonus.CostMultiplier));
}

bool UMythSparkPowerComponent::CanUseForgeHeat() const
{
	return Energy >= GetForgeHeatCost() && GetWorld()->GetTimeSeconds() - LastUseTime >= Cooldown;
}

void UMythSparkPowerComponent::AddEnergy(float Amount)
{
	Energy = FMath::Clamp(Energy + Amount, 0.f, GetMaxEnergy());
}

void UMythSparkPowerComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (GetWorld()->GetTimeSeconds() - LastUseTime >= RegenDelay)
	{
		AddEnergy(EnergyRegenPerSecond * FMath::Max(0.f, 1.f + Bonus.EnergyRegenMultiplier) * DeltaTime);
	}
}

bool UMythSparkPowerComponent::TryForgeHeat()
{
	AMythCharacter* Hero = Cast<AMythCharacter>(GetOwner());
	if (!Hero || Hero->IsDead() || !CanUseForgeHeat())
	{
		return false;
	}

	UWorld* World = GetWorld();
	LastUseTime = World->GetTimeSeconds();
	Energy -= GetForgeHeatCost();
	UMythAudioSubsystem::Play2D(this, TEXT("ForgeHeat"));

	const float Damage = (BaseDamage + 15.f * ForgeHeatLevel) * FMath::Max(0.1f, 1.f + Bonus.DamageMultiplier);
	const float BurnDps = (BaseBurnPerSecond + 4.f * ForgeHeatLevel) * FMath::Max(0.1f, 1.f + Bonus.BurnMultiplier);
	const float EffectiveRange = Range * FMath::Max(0.3f, 1.f + Bonus.RangeMultiplier);
	const float EffectiveKnockback = Knockback * FMath::Max(0.f, 1.f + Bonus.KnockbackMultiplier);
	const float CosCone = FMath::Cos(FMath::DegreesToRadians(ConeHalfAngleDegrees));

	const UCameraComponent* Camera = Hero->GetFirstPersonCamera();
	const FVector Eye = Camera->GetComponentLocation();
	const FVector Forward = Camera->GetForwardVector();
	AController* HeroController = Hero->GetController();

	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MythForgeHeat), false, Hero);
	World->OverlapMultiByObjectType(Overlaps, Eye + Forward * EffectiveRange * 0.5f, FQuat::Identity,
		FCollisionObjectQueryParams(FCollisionObjectQueryParams::InitType::AllObjects), FCollisionShape::MakeSphere(EffectiveRange * 0.6f), Params);

	TSet<AActor*> Processed;
	bool bQuenched = false;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Target = Overlap.GetActor();
		if (!Target || Target == Hero || Processed.Contains(Target))
		{
			continue;
		}
		UMythHealthComponent* TargetHealth = Target->FindComponentByClass<UMythHealthComponent>();
		if (!TargetHealth || TargetHealth->IsDead())
		{
			continue;
		}

		const FVector TargetPoint = Overlap.GetComponent() ? Overlap.GetComponent()->Bounds.Origin : Target->GetActorLocation();
		const FVector ToTarget = TargetPoint - Eye;
		const float Distance = ToTarget.Size();
		if (Distance > EffectiveRange + 60.f || FVector::DotProduct(ToTarget.GetSafeNormal(), Forward) < CosCone)
		{
			continue;
		}

		// Line of sight: the fire does not pass through walls.
		FHitResult Block;
		FCollisionQueryParams LosParams(SCENE_QUERY_STAT(MythForgeHeatLos), false, Hero);
		if (World->LineTraceSingleByChannel(Block, Eye, TargetPoint, ECC_Visibility, LosParams) && Block.GetActor() != Target)
		{
			continue;
		}

		Processed.Add(Target);
		// "Перекал": fire on a stunned enemy sears far deeper.
		const AMythEnemy* Enemy = Cast<AMythEnemy>(Target);
		const bool bQuench = Enemy && Enemy->IsStunned();
		bQuenched |= bQuench;
		UGameplayStatics::ApplyDamage(Target, bQuench ? Damage * 1.6f : Damage, HeroController, Hero, UMythDamageType_Fire::StaticClass());
		TargetHealth->ApplyBurn(BurnDps, BurnDuration, HeroController, Hero);
		if (ACharacter* Victim = Cast<ACharacter>(Target))
		{
			Victim->LaunchCharacter(ToTarget.GetSafeNormal2D() * EffectiveKnockback + FVector(0.f, 0.f, 250.f), true, true);
		}
		AMythBurst::Spawn(World, TargetPoint, MythPalette::Ember, 45.f, 0.35f, 8000.f);
	}

	// Visual: a fan of fire bursts in front of the heroine.
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const FVector Point = Eye + Forward * (90.f + Index * 95.f) + FVector(0.f, 0.f, -25.f);
		AMythBurst::Spawn(World, Point, MythPalette::Ember, 35.f + Index * 22.f, 0.25f + Index * 0.05f, 15000.f);
	}

	// The fire reaches the world: dry grass and ichor pools along the cone catch fire.
	if (UMythFireSubsystem* Fire = UMythFireSubsystem::Get(this))
	{
		for (int32 Index = 1; Index <= 3; ++Index)
		{
			FHitResult Ground;
			const FVector Point = Eye + Forward * (EffectiveRange * Index / 3.f);
			FCollisionQueryParams GroundParams(SCENE_QUERY_STAT(MythForgeHeatGround), false, Hero);
			const FVector FirePoint = World->LineTraceSingleByChannel(Ground, Point, Point - FVector(0.f, 0.f, 400.f), ECC_Visibility, GroundParams) ? Ground.ImpactPoint : Point;
			Fire->IgniteAt(FirePoint, 90.f + 40.f * Index, HeroController);
		}
	}

	UAISense_Hearing::ReportNoiseEvent(World, Eye, 1.f, Hero, 2500.f);
	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		Progression->AddDivinity(DivinityPerUse);
	}
	Hero->AddRecoil(1.2f, 0.f);
	if (UMythCombatFeedbackComponent* Feedback = Hero->GetCombatFeedback())
	{
		Feedback->AddTrauma(0.22f);
		Feedback->AddFovKick(3.f);
		Feedback->AddViewPunch(FRotator(1.5f, 0.f, 0.f));
		if (bQuenched)
		{
			Feedback->ReportStyle(NSLOCTEXT("MythSpark", "Quench", "Перекал"), 10, MythPalette::Ember);
		}
	}
	return true;
}
