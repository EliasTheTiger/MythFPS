#include "World/MythFireSubsystem.h"
#include "World/MythGrassField.h"
#include "World/MythIchorPool.h"
#include "World/MythBreakable.h"
#include "Engine/World.h"
#include "Core/MythAudio.h"
#include "World/Ambient/MythLifeBanner.h"
#include "World/Ambient/MythLifeLights.h"
#include "World/MythEnvironmentDirector.h"
#include "Core/MythFx.h"
#include "EngineUtils.h"
#include "CollisionQueryParams.h"

UMythFireSubsystem* UMythFireSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UMythFireSubsystem>() : nullptr;
}

void UMythFireSubsystem::RegisterField(AMythGrassField* Field)
{
	Fields.AddUnique(Field);
}

void UMythFireSubsystem::UnregisterField(AMythGrassField* Field)
{
	Fields.Remove(Field);
}

void UMythFireSubsystem::RegisterPool(AMythIchorPool* Pool)
{
	Pools.AddUnique(Pool);
}

void UMythFireSubsystem::UnregisterPool(AMythIchorPool* Pool)
{
	Pools.Remove(Pool);
}

void UMythFireSubsystem::RegisterFlammable(AMythBreakable* Prop)
{
	Flammables.AddUnique(Prop);
}

void UMythFireSubsystem::UnregisterFlammable(AMythBreakable* Prop)
{
	Flammables.Remove(Prop);
}

void UMythFireSubsystem::IgniteAt(const FVector& Location, float Radius, AController* Instigator)
{
	// Copy: igniting can destroy pools and cause chain reactions that modify the arrays.
	const int32 BurningBefore = GetBurningCellCount();
	const TArray<TWeakObjectPtr<AMythGrassField>> FieldsCopy = Fields;
	for (const TWeakObjectPtr<AMythGrassField>& Field : FieldsCopy)
	{
		if (Field.IsValid())
		{
			Field->IgniteSphere(Location, Radius, Instigator);
		}
	}
	const TArray<TWeakObjectPtr<AMythIchorPool>> PoolsCopy = Pools;
	for (const TWeakObjectPtr<AMythIchorPool>& Pool : PoolsCopy)
	{
		if (Pool.IsValid() && FVector::Dist2D(Pool->GetActorLocation(), Location) <= Radius + Pool->Radius)
		{
			Pool->Ignite(Instigator);
		}
	}
	// Cloth banners and drapes of the living world catch too.
	if (UMythLifeLightManager* Life = UMythLifeLightManager::Get(this))
	{
		TArray<AMythBanner*> Banners;
		Life->GetBannersNear(Location, Radius + 150.f, Banners);
		for (AMythBanner* Banner : Banners)
		{
			if (Banner)
			{
				Banner->Ignite(Instigator);
			}
		}
	}
	const TArray<TWeakObjectPtr<AMythBreakable>> FlammablesCopy = Flammables;
	for (const TWeakObjectPtr<AMythBreakable>& Prop : FlammablesCopy)
	{
		if (Prop.IsValid() && FVector::Dist2D(Prop->GetActorLocation(), Location) <= Radius + Prop->Width * 0.5f
			&& FMath::Abs(Prop->GetActorLocation().Z - Location.Z) < 400.f)
		{
			Prop->Ignite(Instigator);
		}
	}
	// One whoosh when grass catches (pools have their own).
	if (GetBurningCellCount() > BurningBefore)
	{
		UMythAudioSubsystem::PlayAt(this, TEXT("FireIgnite"), Location);
	}
}

int32 UMythFireSubsystem::GetBurningCellCount() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<AMythGrassField>& Field : Fields)
	{
		if (Field.IsValid())
		{
			Count += Field->GetBurningCellCount();
		}
	}
	return Count;
}

float UMythFireSubsystem::GetRainDouse(const FVector& Location, const AActor* IgnoreActor) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return 0.f;
	}
	if (!CachedDirector.IsValid())
	{
		for (TActorIterator<AMythEnvironmentDirector> It(World); It; ++It)
		{
			CachedDirector = *It;
			break;
		}
	}
	const AMythEnvironmentDirector* Director = CachedDirector.Get();
	const float Rain = Director ? Director->GetRainIntensity() : 0.f;
	if (Rain <= RainDouseThreshold)
	{
		return 0.f;
	}
	// Under a roof, a bridge or an overhang the fire stays dry.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MythFireRainShelter), false, IgnoreActor);
	FHitResult Hit;
	const FVector Start = Location + FVector(0.f, 0.f, 60.f);
	if (World->LineTraceSingleByChannel(Hit, Start, Start + FVector(0.f, 0.f, 3000.f), ECC_Visibility, Params))
	{
		return 0.f;
	}
	// 0.6 (Rain weather) already counts as a full douse; just above the threshold still slows fire.
	return FMath::Clamp((Rain - RainDouseThreshold) / 0.3f, 0.2f, 1.f);
}

void UMythFireSubsystem::NotifyDoused(const FVector& Location, float Size)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	AMythSteamPuff::Spawn(World, Location, FMath::Clamp(Size, 20.f, 120.f));
	const float Now = static_cast<float>(World->GetTimeSeconds());
	if (Now - LastHissTime > 0.35f)
	{
		LastHissTime = Now;
		// The geyser jet is band-passed white noise: quiet and pitched up it reads as a steam hiss.
		UMythAudioSubsystem::PlayAt(this, TEXT("GeyserErupt"), Location, 0.35f, 1.6f);
	}
}
