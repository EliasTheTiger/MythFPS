#include "Combat/MythWeapon_Sling.h"
#include "Combat/MythCombatStatics.h"
#include "Combat/MythHealthComponent.h"
#include "Core/MythFx.h"
#include "Core/MythVisuals.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Core/MythAudio.h"

#define LOCTEXT_NAMESPACE "MythSling"

AMythWeapon_Sling::AMythWeapon_Sling()
{
	DisplayName = LOCTEXT("Name", "Пращница Гильдии");
	AltFireName = LOCTEXT("Alt", "Рикошет");

	BaseStats.Damage = 11.f;
	BaseStats.ShotsPerSecond = 9.f;
	BaseStats.MagazineSize = 32;
	BaseStats.MaxReserve = 192;
	BaseStats.ReloadTime = 1.5f;
	BaseStats.BaseSpreadDegrees = 0.9f;
	BaseStats.MaxSpreadDegrees = 5.f;
	BaseStats.SpreadPerShot = 0.35f;
	BaseStats.bAutomatic = true;
	BaseStats.WeakPointMultiplier = 2.f;
	BaseStats.RecoilPitch = 0.35f;
	BaseStats.RecoilYaw = 0.18f;
	BaseStats.CameraShake = 0.045f;
	BaseStats.ViewPunch = 0.45f;

	AltFireCooldown = 0.7f;
	TracerColor = FLinearColor(1.f, 0.75f, 0.45f);
	BodyColor = MythPalette::Bronze;
	ArtName = TEXT("weapon_sling");
	DetailColor = MythPalette::Ichor;
	FireSound = TEXT("SlingFire");
	AltFireSound = TEXT("SlingRicochet");
	ReloadSound = TEXT("ReloadSling");

	// Bronze box receiver with a glowing ichor drum.
	BodyMesh->SetRelativeScale3D(FVector(0.55f, 0.09f, 0.11f));
	DetailMesh->SetRelativeLocation(FVector(4.f, 0.f, 2.f));
	DetailMesh->SetRelativeRotation(FRotator(0.f, 0.f, 90.f));
	DetailMesh->SetRelativeScale3D(FVector(0.1f, 0.1f, 0.13f));
	Muzzle->SetRelativeLocation(FVector(30.f, 0.f, 0.f));
}

void AMythWeapon_Sling::AltFire()
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (!CanFire() || Now - LastAltFireTime < GetAltFireCooldown() || AmmoInMagazine < RicochetAmmoCost)
	{
		return;
	}
	LastAltFireTime = Now;
	LastFireTime = Now;
	ConsumeAmmo(RicochetAmmoCost);

	const FMythWeaponStats Stats = GetStats();
	FVector Origin, Direction;
	GetAimRay(Stats.BaseSpreadDegrees * 0.5f, Origin, Direction);

	FVector SegmentStart = Origin;
	FVector VisualStart = GetMuzzleLocation();
	float Damage = Stats.Damage * RicochetDamageScale;

	for (int32 Bounce = 0; Bounce <= MaxBounces; ++Bounce)
	{
		const FVector End = SegmentStart + Direction * Stats.Range;
		FHitResult Hit;
		if (!TraceWeapon(SegmentStart, End, Hit))
		{
			AMythTracer::Spawn(GetWorld(), VisualStart, End, MythPalette::Ichor, 2.5f, 0.12f);
			break;
		}
		AMythTracer::Spawn(GetWorld(), VisualStart, Hit.ImpactPoint, MythPalette::Ichor, 2.5f, 0.12f);

		AActor* HitActor = Hit.GetActor();
		const bool bDamageable = HitActor && HitActor->FindComponentByClass<UMythHealthComponent>() != nullptr;
		if (bDamageable)
		{
			const FMythHitOutcome Outcome = MythCombat::DealPointDamage(this, GetWielderController(), Hit, Direction, Damage, Stats.WeakPointMultiplier, DamageType, Stats.ImpactImpulse * 2.f);
			UMythAudioSubsystem::PlayImpact(this, Hit, Outcome.bWeakPoint);
			AMythBurst::Spawn(GetWorld(), Hit.ImpactPoint, MythPalette::Ichor, 26.f, 0.15f, 6000.f);
			break;
		}

		// Bounce off the surface and keep going, a little weaker.
		AMythBurst::Spawn(GetWorld(), Hit.ImpactPoint, MythPalette::Ichor, 12.f, 0.1f, 3000.f);
		UMythAudioSubsystem::PlayAt(this, TEXT("ImpactStone"), Hit.ImpactPoint, 0.8f, 1.15f);
		Direction = FMath::GetReflectionVector(Direction, Hit.ImpactNormal);
		SegmentStart = Hit.ImpactPoint + Hit.ImpactNormal * 2.f;
		VisualStart = SegmentStart;
		Damage *= 0.85f;
	}

	PlayFireFeedback(2.5f, true);
	ReportNoise(1.f);
	if (AmmoInMagazine <= 0)
	{
		Reload();
	}
}

#undef LOCTEXT_NAMESPACE
