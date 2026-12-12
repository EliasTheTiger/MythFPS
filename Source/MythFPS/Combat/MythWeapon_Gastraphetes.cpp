#include "Combat/MythWeapon_Gastraphetes.h"
#include "Player/MythCharacter.h"
#include "Combat/MythProjectile.h"
#include "Core/MythVisuals.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Core/MythAudio.h"

#define LOCTEXT_NAMESPACE "MythGastraphetes"

AMythWeapon_Gastraphetes::AMythWeapon_Gastraphetes()
{
	DisplayName = LOCTEXT("Name", "Гастрафет");
	AltFireName = LOCTEXT("Alt", "Ихоровый болт");

	BaseStats.Damage = 75.f;
	BaseStats.ShotsPerSecond = 1.2f;
	BaseStats.MagazineSize = 1;
	BaseStats.MaxReserve = 30;
	BaseStats.ReloadTime = 0.85f;
	BaseStats.BaseSpreadDegrees = 0.f;
	BaseStats.MaxSpreadDegrees = 0.f;
	BaseStats.SpreadPerShot = 0.f;
	BaseStats.bAutomatic = false;
	BaseStats.WeakPointMultiplier = 2.5f;
	BaseStats.RecoilPitch = 2.2f;
	BaseStats.RecoilYaw = 0.4f;
	BaseStats.NoiseRange = 1800.f; // quieter than the sling
	BaseStats.CameraShake = 0.2f;
	BaseStats.ViewPunch = 2.2f;

	AltFireCooldown = 2.5f;
	TracerColor = FLinearColor(1.f, 0.85f, 0.6f);
	BodyColor = MythPalette::Wood;
	ArtName = TEXT("weapon_gastraphetes");
	DetailColor = MythPalette::Bronze;
	FireSound = TEXT("BoltFire");
	AltFireSound = TEXT("BoltAlt");
	ReloadSound = TEXT("ReloadBolt");
	ReloadSoundLength = 0.85f;

	// Long wooden stock with a bronze bow across it.
	BodyMesh->SetRelativeScale3D(FVector(0.7f, 0.07f, 0.08f));
	DetailMesh->SetStaticMesh(nullptr);
	DetailMesh->SetRelativeLocation(FVector(24.f, 0.f, 3.f));
	DetailMesh->SetRelativeRotation(FRotator(0.f, 0.f, 90.f));
	DetailMesh->SetRelativeScale3D(FVector(0.04f, 0.04f, 0.55f));
	Muzzle->SetRelativeLocation(FVector(38.f, 0.f, 4.f));
}

AMythProjectile* AMythWeapon_Gastraphetes::SpawnBolt(bool bExplosive)
{
	FVector Origin, Direction;
	GetAimRay(0.f, Origin, Direction);

	// Aim from the muzzle toward what the crosshair sees.
	FHitResult AimHit;
	const FVector AimEnd = Origin + Direction * 20000.f;
	const FVector Target = TraceWeapon(Origin, AimEnd, AimHit) ? AimHit.ImpactPoint : AimEnd;
	const FVector Start = GetMuzzleLocation();
	const FVector LaunchDirection = (Target - Start).GetSafeNormal();

	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.Instigator = Wielder.IsValid() ? Cast<APawn>(Wielder.Get()) : nullptr;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AMythProjectile* Bolt = GetWorld()->SpawnActor<AMythProjectile>(AMythProjectile::StaticClass(), FTransform(LaunchDirection.Rotation(), Start), Params);
	if (!Bolt)
	{
		return nullptr;
	}

	const FMythWeaponStats Stats = GetStats();
	Bolt->Damage = Stats.Damage;
	Bolt->WeakPointMultiplier = Stats.WeakPointMultiplier;
	Bolt->DamageType = DamageType;
	Bolt->bExplosive = bExplosive;
	if (bExplosive)
	{
		Bolt->ExplosionDamage = ExplosionDamage * (1.f + 0.22f * UpgradeLevel) * FMath::Max(0.1f, 1.f + Bonus.ExplosionDamageMultiplier);
		Bolt->ExplosionRadius = ExplosionRadius;
		Bolt->FuseTime = 2.f;
		Bolt->SetVisual(MythPalette::Ichor, FVector(0.45f, 0.06f, 0.06f));
	}
	else
	{
		Bolt->SetVisual(MythPalette::Bronze, FVector(0.45f, 0.04f, 0.04f));
	}
	Bolt->Launch(LaunchDirection, BoltSpeed, BoltGravity);
	return Bolt;
}

void AMythWeapon_Gastraphetes::FireShot()
{
	ConsumeAmmo(1);
	SpawnBolt(false);
	PlayFireFeedback();
	ReportNoise(0.6f);
}

void AMythWeapon_Gastraphetes::AltFire()
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (!CanFire() || Now - LastAltFireTime < GetAltFireCooldown())
	{
		return;
	}
	LastAltFireTime = Now;
	LastFireTime = Now;
	ConsumeAmmo(1);
	SpawnBolt(true);
	PlayFireFeedback(1.3f, true);
	ReportNoise(0.6f);
	Reload();
}

#undef LOCTEXT_NAMESPACE
