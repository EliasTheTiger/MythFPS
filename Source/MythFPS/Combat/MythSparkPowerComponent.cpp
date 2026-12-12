#include "Combat/MythSparkPowerComponent.h"
#include "Combat/MythHealthComponent.h"
#include "Combat/MythDamageTypes.h"
#include "Core/MythFx.h"
#include "Core/MythVisuals.h"
#include "World/MythFireSubsystem.h"
#include "Progression/MythProgressionSubsystem.h"
#include "Player/MythCharacter.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "Perception/AISense_Hearing.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"

UMythSparkPowerComponent::UMythSparkPowerComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UMythSparkPowerComponent::BeginPlay()
{
	Super::BeginPlay();
	Energy = MaxEnergy;
}

float UMythSparkPowerComponent::GetForgeHeatCost() const
{
	return FMath::Max(10.f, BaseCost - 3.f * ForgeHeatLevel);
}

bool UMythSparkPowerComponent::CanUseForgeHeat() const
{
	return Energy >= GetForgeHeatCost() && GetWorld()->GetTimeSeconds() - LastUseTime >= Cooldown;
}

void UMythSparkPowerComponent::AddEnergy(float Amount)
{
	Energy = FMath::Clamp(Energy + Amount, 0.f, MaxEnergy);
}

void UMythSparkPowerComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (GetWorld()->GetTimeSeconds() - LastUseTime >= RegenDelay)
	{
		AddEnergy(EnergyRegenPerSecond * DeltaTime);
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

	const float Damage = BaseDamage + 15.f * ForgeHeatLevel;
	const float BurnDps = BaseBurnPerSecond + 4.f * ForgeHeatLevel;
	const float CosCone = FMath::Cos(FMath::DegreesToRadians(ConeHalfAngleDegrees));

	const UCameraComponent* Camera = Hero->GetFirstPersonCamera();
	const FVector Eye = Camera->GetComponentLocation();
	const FVector Forward = Camera->GetForwardVector();
	AController* HeroController = Hero->GetController();

	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MythForgeHeat), false, Hero);
	World->OverlapMultiByObjectType(Overlaps, Eye + Forward * Range * 0.5f, FQuat::Identity,
		FCollisionObjectQueryParams(FCollisionObjectQueryParams::InitType::AllObjects), FCollisionShape::MakeSphere(Range * 0.6f), Params);

	TSet<AActor*> Processed;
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
		if (Distance > Range + 60.f || FVector::DotProduct(ToTarget.GetSafeNormal(), Forward) < CosCone)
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
		UGameplayStatics::ApplyDamage(Target, Damage, HeroController, Hero, UMythDamageType_Fire::StaticClass());
		TargetHealth->ApplyBurn(BurnDps, BurnDuration, HeroController, Hero);
		if (ACharacter* Victim = Cast<ACharacter>(Target))
		{
			Victim->LaunchCharacter(ToTarget.GetSafeNormal2D() * Knockback + FVector(0.f, 0.f, 250.f), true, true);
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
			const FVector Point = Eye + Forward * (Range * Index / 3.f);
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
	return true;
}
