#include "Combat/MythHealthComponent.h"
#include "Combat/MythDamageTypes.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Controller.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"

UMythHealthComponent::UMythHealthComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.f;
}

void UMythHealthComponent::BeginPlay()
{
	Super::BeginPlay();
	Health = MaxHealth;
	if (AActor* OwningActor = GetOwner())
	{
		OwningActor->OnTakeAnyDamage.AddDynamic(this, &UMythHealthComponent::HandleTakeAnyDamage);
	}
}

void UMythHealthComponent::HandleTakeAnyDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser)
{
	if (bDead || Damage <= 0.f)
	{
		return;
	}
	if (RequiredDamageType && (!DamageType || !DamageType->IsA(RequiredDamageType)))
	{
		return;
	}

	const float Mitigated = Damage * (1.f - DamageReduction);
	LastDamageTime = GetWorld()->GetTimeSeconds();
	ApplyHealthDelta(-Mitigated, InstigatedBy, DamageCauser);
}

void UMythHealthComponent::ApplyHealthDelta(float Delta, AController* InstigatedBy, AActor* DamageCauser)
{
	if (bDead)
	{
		return;
	}
	const float OldHealth = Health;
	Health = FMath::Clamp(Health + Delta, 0.f, MaxHealth);
	const float Applied = Health - OldHealth;
	if (!FMath::IsNearlyZero(Applied))
	{
		OnHealthChanged.Broadcast(this, Health, Applied, DamageCauser);
	}
	if (Health <= 0.f)
	{
		bDead = true;
		BurnTimeLeft = 0.f;
		OnDeath.Broadcast(this, InstigatedBy);
	}
}

void UMythHealthComponent::Heal(float Amount)
{
	if (Amount > 0.f)
	{
		ApplyHealthDelta(Amount, nullptr, nullptr);
	}
}

void UMythHealthComponent::SetMaxHealth(float NewMaxHealth, bool bHealByDifference)
{
	const float Difference = NewMaxHealth - MaxHealth;
	MaxHealth = FMath::Max(1.f, NewMaxHealth);
	if (bHealByDifference && Difference > 0.f)
	{
		Heal(Difference);
	}
	else
	{
		Health = FMath::Min(Health, MaxHealth);
		OnHealthChanged.Broadcast(this, Health, 0.f, nullptr);
	}
}

void UMythHealthComponent::ApplyBurn(float DamagePerSecond, float Duration, AController* InstigatedBy, AActor* DamageCauser)
{
	if (bDead || Duration <= 0.f)
	{
		return;
	}
	if (RequiredDamageType && !UMythDamageType_Fire::StaticClass()->IsChildOf(RequiredDamageType))
	{
		return;
	}
	BurnDamagePerSecond = FMath::Max(BurnDamagePerSecond, DamagePerSecond);
	BurnTimeLeft = FMath::Max(BurnTimeLeft, Duration);
	BurnInstigator = InstigatedBy;
	BurnCauser = DamageCauser;
}

void UMythHealthComponent::Kill(AController* Killer)
{
	if (!bDead)
	{
		ApplyHealthDelta(-Health - 1.f, Killer, nullptr);
	}
}

void UMythHealthComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (bDead)
	{
		return;
	}

	// Burning is applied as real damage in small packets so it flows through TakeDamage
	// (rewards, AI reactions and the HUD all see it).
	if (BurnTimeLeft > 0.f)
	{
		BurnTimeLeft -= DeltaTime;
		BurnAccumulator += BurnDamagePerSecond * DeltaTime;
		if (BurnAccumulator >= 2.f || BurnTimeLeft <= 0.f)
		{
			const float Packet = BurnAccumulator;
			BurnAccumulator = 0.f;
			UGameplayStatics::ApplyDamage(GetOwner(), Packet, BurnInstigator.Get(), BurnCauser.Get(), UMythDamageType_Burn::StaticClass());
		}
		if (BurnTimeLeft <= 0.f)
		{
			BurnDamagePerSecond = 0.f;
		}
	}

	if (bRegenerates && !bDead)
	{
		const float Now = GetWorld()->GetTimeSeconds();
		const float Cap = MaxHealth * RegenCapFraction;
		if (Now - LastDamageTime >= RegenDelay && Health < Cap)
		{
			const float Amount = FMath::Min(RegenPerSecond * DeltaTime, Cap - Health);
			ApplyHealthDelta(Amount, nullptr, nullptr);
		}
	}
}
