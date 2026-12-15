#include "Combat/MythWeapon_Blunderbuss.h"
#include "Combat/MythCombatFeedback.h"
#include "Combat/MythCombatStatics.h"
#include "Combat/MythDamageTypes.h"
#include "Combat/MythHealthComponent.h"
#include "Combat/MythProjectile.h"
#include "AI/MythEnemy.h"
#include "Core/MythFx.h"
#include "Core/MythTypes.h"
#include "Core/MythVisuals.h"
#include "Player/MythCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"

#define LOCTEXT_NAMESPACE "MythBlunderbuss"

AMythWeapon_Blunderbuss::AMythWeapon_Blunderbuss()
{
	DisplayName = LOCTEXT("Name", "Громовой раструб");
	AltFireName = LOCTEXT("Alt", "Громовой выдох");

	BaseStats.Damage = 9.f;
	BaseStats.Pellets = 10;
	BaseStats.ShotsPerSecond = 1.3f;
	BaseStats.MagazineSize = 6;
	BaseStats.MaxReserve = 42;
	BaseStats.ReloadTime = 2.1f;
	BaseStats.BaseSpreadDegrees = 8.f;
	BaseStats.MaxSpreadDegrees = 8.f;
	BaseStats.SpreadPerShot = 0.f;
	BaseStats.Range = 3000.f;
	BaseStats.bAutomatic = false;
	BaseStats.WeakPointMultiplier = 1.6f;
	BaseStats.RecoilPitch = 3.4f;
	BaseStats.RecoilYaw = 0.9f;
	BaseStats.ImpactImpulse = 9000.f;
	BaseStats.NoiseRange = 4200.f;
	BaseStats.CameraShake = 0.32f;
	BaseStats.ViewPunch = 3.5f;

	AltFireCooldown = 5.f;
	FireSound = TEXT("BlunderbussFire");
	AltFireSound = TEXT("Shockwave");
	ReloadSound = TEXT("ReloadBlunderbuss");
	ReloadSoundLength = 1.9f;
	TracerColor = FLinearColor(1.f, 0.7f, 0.35f);
	BodyColor = MythPalette::Bronze;
	DetailColor = MythPalette::Ember;
	ArtName = TEXT("weapon_blunderbuss");

	// Short bronze body with a flared mouth (a cone, wide end forward).
	BodyMesh->SetRelativeScale3D(FVector(0.42f, 0.1f, 0.1f));
	DetailMesh->SetRelativeLocation(FVector(26.f, 0.f, 1.f));
	DetailMesh->SetRelativeRotation(FRotator(90.f, 0.f, 0.f));
	DetailMesh->SetRelativeScale3D(FVector(0.13f, 0.13f, 0.2f));
	// Bell mouth of the generated model (weapon_blunderbuss_*) is at X 36, barrel axis Z 2.2.
	Muzzle->SetRelativeLocation(FVector(36.5f, 0.f, 2.2f));
}

void AMythWeapon_Blunderbuss::BeginPlay()
{
	Super::BeginPlay();
	if (!bHasArtModel)
	{
		DetailMesh->SetStaticMesh(MythVisuals::Cone());
		MythVisuals::Tint(DetailMesh, MythPalette::Bronze * 1.2f);
	}
}

void AMythWeapon_Blunderbuss::FireShot()
{
	const FMythWeaponStats Stats = GetStats();
	ConsumeAmmo(1);

	struct FLoad
	{
		int32 Pellets = 0;
		float Distance = 0.f;
		FVector Direction = FVector::ZeroVector;
	};
	TMap<TWeakObjectPtr<AMythEnemy>, FLoad> Loads;

	const int32 PelletCount = FMath::Max(1, Stats.Pellets);
	for (int32 Pellet = 0; Pellet < PelletCount; ++Pellet)
	{
		FVector Origin, Direction;
		GetAimRay(Stats.BaseSpreadDegrees, Origin, Direction);
		const FVector End = Origin + Direction * Stats.Range;

		FHitResult Hit;
		const bool bHit = TraceWeapon(Origin, End, Hit);
		const FVector ImpactPoint = bHit ? Hit.ImpactPoint : End;
		if (Pellet % 2 == 0)
		{
			AMythTracer::Spawn(GetWorld(), GetMuzzleLocation(), ImpactPoint, TracerColor, 0.8f, 0.05f);
		}
		if (!bHit)
		{
			continue;
		}

		const float FalloffAlpha = FMath::Clamp((Hit.Distance - FalloffStart) / FMath::Max(FalloffEnd - FalloffStart, 1.f), 0.f, 1.f);
		const float Falloff = FMath::Lerp(1.f, FalloffMinScale, FalloffAlpha);
		const FMythHitOutcome Outcome = MythCombat::DealPointDamage(this, GetWielderController(), Hit, Direction, Stats.Damage * Falloff, Stats.WeakPointMultiplier, DamageType, Stats.ImpactImpulse);
		AMythBurst::Spawn(GetWorld(), Hit.ImpactPoint, Outcome.bWeakPoint ? MythPalette::Ichor : TracerColor, 8.f, 0.1f, 1500.f);

		if (AMythEnemy* Enemy = Cast<AMythEnemy>(Hit.GetActor()))
		{
			FLoad& Load = Loads.FindOrAdd(TWeakObjectPtr<AMythEnemy>(Enemy));
			Load.Pellets++;
			Load.Distance = Hit.Distance;
			Load.Direction = Direction;
		}
	}

	// A full load at point blank knocks the target back.
	for (const TPair<TWeakObjectPtr<AMythEnemy>, FLoad>& Pair : Loads)
	{
		AMythEnemy* Enemy = Pair.Key.Get();
		const FLoad& Load = Pair.Value;
		if (Enemy && !Enemy->IsDead() && Load.Distance < PointBlankRange && Load.Pellets * 2 >= PelletCount)
		{
			const float Share = static_cast<float>(Load.Pellets) / PelletCount;
			Enemy->ApplyKnockback(Load.Direction.GetSafeNormal2D() * PointBlankShove * Share + FVector(0.f, 0.f, 160.f));
		}
	}

	AMythBurst::Spawn(GetWorld(), GetMuzzleLocation(), MythPalette::Ember, 26.f, 0.08f, 12000.f);
	PlayFireFeedback();
	ReportNoise(1.2f);
}

void AMythWeapon_Blunderbuss::AltFire()
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (!CanFire() || Now - LastAltFireTime < GetAltFireCooldown() || AmmoInMagazine < ThunderclapAmmoCost)
	{
		return;
	}
	LastAltFireTime = Now;
	LastFireTime = Now;
	ConsumeAmmo(ThunderclapAmmoCost);

	UWorld* World = GetWorld();
	FVector Eye, Forward;
	GetAimRay(0.f, Eye, Forward);
	const float CosCone = FMath::Cos(FMath::DegreesToRadians(ThunderclapHalfAngleDegrees));
	AController* WielderController = GetWielderController();
	const float DamageScale = FMath::Max(0.1f, 1.f + Bonus.DamageMultiplier) * (1.f + 0.22f * UpgradeLevel);

	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MythThunderclap), false, this);
	if (Wielder.IsValid())
	{
		Params.AddIgnoredActor(Wielder.Get());
	}
	World->OverlapMultiByObjectType(Overlaps, Eye + Forward * ThunderclapRange * 0.5f, FQuat::Identity,
		FCollisionObjectQueryParams(FCollisionObjectQueryParams::InitType::AllObjects), FCollisionShape::MakeSphere(ThunderclapRange * 0.6f), Params);

	TSet<AActor*> Processed;
	int32 Swatted = 0;
	int32 Thrown = 0;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Target = Overlap.GetActor();
		UPrimitiveComponent* Component = Overlap.GetComponent();
		if (!Target || Processed.Contains(Target))
		{
			continue;
		}
		const FVector Point = Component ? Component->Bounds.Origin : Target->GetActorLocation();
		const FVector ToTarget = Point - Eye;
		const float Distance = ToTarget.Size();
		if (Distance > ThunderclapRange || (FVector::DotProduct(ToTarget.GetSafeNormal(), Forward) < CosCone && Distance > 100.f))
		{
			continue;
		}

		// Enemy shots in the blast are swatted out of the air.
		if (AMythProjectile* Projectile = Cast<AMythProjectile>(Target))
		{
			if (Cast<AMythEnemy>(Projectile->GetInstigator()))
			{
				Processed.Add(Target);
				AMythBurst::Spawn(World, Projectile->GetActorLocation(), MythPalette::DivineGold, 30.f, 0.15f, 5000.f);
				Projectile->Destroy();
				++Swatted;
			}
			continue;
		}

		FHitResult Block;
		FCollisionQueryParams LosParams(SCENE_QUERY_STAT(MythThunderclapLos), false, this);
		LosParams.AddIgnoredActor(Target);
		if (Wielder.IsValid())
		{
			LosParams.AddIgnoredActor(Wielder.Get());
		}
		if (World->LineTraceSingleByChannel(Block, Eye, Point, ECC_Visibility, LosParams))
		{
			continue;
		}

		const float Closeness = 1.f - 0.5f * FMath::Clamp(Distance / ThunderclapRange, 0.f, 1.f);
		const FVector Push = ToTarget.GetSafeNormal2D();
		if (AMythEnemy* Enemy = Cast<AMythEnemy>(Target))
		{
			Processed.Add(Target);
			if (Enemy->IsDead())
			{
				continue;
			}
			UGameplayStatics::ApplyDamage(Enemy, ThunderclapDamage * DamageScale * Closeness, WielderController, this, UMythDamageType_Physical::StaticClass());
			if (!Enemy->IsDead())
			{
				Enemy->AddPoiseDamage(ThunderclapPoise * Closeness);
				Enemy->ApplyKnockback(Push * ThunderclapPush * Closeness + FVector(0.f, 0.f, 420.f));
			}
			++Thrown;
		}
		else if (Component && Component->IsSimulatingPhysics())
		{
			// Crates, urns and debris fly too: the room reacts.
			Component->AddImpulse((Push + FVector(0.f, 0.f, 0.3f)).GetSafeNormal() * 1400.f * Closeness, NAME_None, true);
		}
		else if (Target->FindComponentByClass<UMythHealthComponent>())
		{
			Processed.Add(Target);
			UGameplayStatics::ApplyDamage(Target, ThunderclapDamage * DamageScale * Closeness, WielderController, this, UMythDamageType_Physical::StaticClass());
		}
	}

	// A fan of thunder in front of the barrel.
	for (int32 Index = 0; Index < 3; ++Index)
	{
		AMythBurst::Spawn(World, Eye + Forward * (110.f + Index * 150.f) + FVector(0.f, 0.f, -20.f), FLinearColor(0.75f, 0.85f, 1.f), 50.f + Index * 40.f, 0.2f + Index * 0.05f, 14000.f);
	}

	PlayFireFeedback(1.6f, true);
	ReportNoise(1.5f);
	if (Wielder.IsValid())
	{
		if (UMythCombatFeedbackComponent* Feedback = Wielder->GetCombatFeedback())
		{
			Feedback->AddTrauma(0.2f);
			Feedback->AddFovKick(-4.f);
			if (Swatted > 0)
			{
				Feedback->ReportStyle(LOCTEXT("Swat", "Снаряд отбит"), 10, MythPalette::DivineGold);
			}
			if (Thrown >= 3)
			{
				Feedback->ReportStyle(LOCTEXT("Scatter", "Раскидал толпу"), 10, MythPalette::DivineGold);
			}
		}
	}
	if (AmmoInMagazine <= 0)
	{
		Reload();
	}
}

#undef LOCTEXT_NAMESPACE
