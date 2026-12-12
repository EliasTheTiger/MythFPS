#include "Combat/MythWeapon.h"
#include "Combat/MythCombatStatics.h"
#include "Combat/MythDamageTypes.h"
#include "Core/MythFx.h"
#include "Core/MythTypes.h"
#include "Core/MythVisuals.h"
#include "Player/MythCharacter.h"
#include "Combat/MythCombatFeedback.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Perception/AISense_Hearing.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Core/MythAudio.h"

AMythWeapon::AMythWeapon()
{
	PrimaryActorTick.bCanEverTick = true;
	SetActorEnableCollision(false);

	Pivot = CreateDefaultSubobject<USceneComponent>(TEXT("Pivot"));
	RootComponent = Pivot;

	KickRoot = CreateDefaultSubobject<USceneComponent>(TEXT("KickRoot"));
	KickRoot->SetupAttachment(Pivot);

	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BodyMesh"));
	BodyMesh->SetupAttachment(KickRoot);
	BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BodyMesh->SetCastShadow(false);

	DetailMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DetailMesh"));
	DetailMesh->SetupAttachment(KickRoot);
	DetailMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DetailMesh->SetCastShadow(false);

	Muzzle = CreateDefaultSubobject<USceneComponent>(TEXT("Muzzle"));
	Muzzle->SetupAttachment(KickRoot);
	Muzzle->SetRelativeLocation(FVector(45.f, 0.f, 0.f));

	MuzzleFlash = CreateDefaultSubobject<UPointLightComponent>(TEXT("MuzzleFlash"));
	MuzzleFlash->SetupAttachment(Muzzle);
	MuzzleFlash->SetIntensity(0.f);
	MuzzleFlash->SetAttenuationRadius(450.f);
	MuzzleFlash->SetCastShadows(false);

	DamageType = UMythDamageType_Physical::StaticClass();
}

void AMythWeapon::BeginPlay()
{
	Super::BeginPlay();
	BodyMesh->SetStaticMesh(MythVisuals::Cube());
	DetailMesh->SetStaticMesh(MythVisuals::Cylinder());
	MythVisuals::Tint(BodyMesh, BodyColor);
	MythVisuals::Tint(DetailMesh, DetailColor * 2.f);

	// Generated model (split by material) replaces the primitive body when installed.
	if (!ArtName.IsEmpty())
	{
		struct FPart { const TCHAR* Suffix; EMythSurface Surface; FLinearColor Color; };
		const FPart Parts[] = {
			{ TEXT("_metal"), EMythSurface::Bronze, MythPalette::Bronze },
			{ TEXT("_wood"), EMythSurface::Wood, MythPalette::Wood },
			{ TEXT("_glow"), EMythSurface::Glow, DetailColor * 3.f },
			{ TEXT(""), EMythSurface::Bronze, BodyColor },
		};
		for (const FPart& Part : Parts)
		{
			const FString Name = ArtName + Part.Suffix;
			if (UStaticMesh* Mesh = MythVisuals::ArtMesh(*Name))
			{
				UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(this);
				Piece->SetStaticMesh(Mesh);
				Piece->SetupAttachment(KickRoot);
				Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Piece->SetCastShadow(false);
				Piece->RegisterComponent();
				AddInstanceComponent(Piece);
				MythVisuals::Paint(Piece, Part.Surface, Part.Color);
				bHasArtModel = true;
			}
		}
		if (bHasArtModel)
		{
			BodyMesh->SetVisibility(false);
			DetailMesh->SetVisibility(false);
		}
	}
	MuzzleFlash->SetLightColor(TracerColor);

	const FMythWeaponStats Stats = GetStats();
	AmmoInMagazine = Stats.MagazineSize;
	ReserveAmmo = Stats.MaxReserve / 2;
}

void AMythWeapon::SetWielder(AMythCharacter* NewWielder)
{
	Wielder = NewWielder;
	SetOwner(NewWielder);
	SetInstigator(NewWielder);
}

void AMythWeapon::OnEquipped()
{
	bEquipped = true;
	SetActorHiddenInGame(false);
	ReloadTilt = 1.f; // raise animation
	if (HasActorBegunPlay())
	{
		UMythAudioSubsystem::Play2D(this, TEXT("WeaponEquip"));
	}
	if (AmmoInMagazine <= 0)
	{
		Reload();
	}
}

void AMythWeapon::OnUnequipped()
{
	bEquipped = false;
	bTriggerHeld = false;
	bReloading = false;
	GetWorldTimerManager().ClearTimer(ReloadTimer);
	SetActorHiddenInGame(true);
}

FMythWeaponStats AMythWeapon::GetStats() const
{
	FMythWeaponStats Stats = BaseStats;
	const float Level = static_cast<float>(UpgradeLevel);
	Stats.Damage *= 1.f + 0.22f * Level;
	Stats.MagazineSize = FMath::RoundToInt(Stats.MagazineSize * (1.f + 0.2f * Level));
	Stats.MaxReserve = FMath::RoundToInt(Stats.MaxReserve * (1.f + 0.2f * Level));
	Stats.ReloadTime *= 1.f - 0.1f * Level;
	Stats.MaxSpreadDegrees *= 1.f - 0.1f * Level;

	// Skills, relics and forge mods.
	Stats.Damage *= FMath::Max(0.1f, 1.f + Bonus.DamageMultiplier);
	Stats.ShotsPerSecond *= FMath::Max(0.1f, 1.f + Bonus.FireRateMultiplier);
	Stats.MagazineSize = FMath::Max(1, FMath::RoundToInt(Stats.MagazineSize * FMath::Max(0.1f, 1.f + Bonus.MagazineMultiplier)));
	Stats.MaxReserve = FMath::Max(0, FMath::RoundToInt(Stats.MaxReserve * FMath::Max(0.1f, 1.f + Bonus.ReserveMultiplier)));
	Stats.ReloadTime /= FMath::Max(0.1f, 1.f + Bonus.ReloadSpeedMultiplier);
	const float SpreadScale = FMath::Max(0.f, 1.f + Bonus.SpreadMultiplier);
	Stats.BaseSpreadDegrees *= SpreadScale;
	Stats.MaxSpreadDegrees *= SpreadScale;
	Stats.WeakPointMultiplier += Bonus.WeakPointBonus;
	return Stats;
}

void AMythWeapon::SetBonus(const FMythWeaponBonus& NewBonus)
{
	Bonus = NewBonus;
	const FMythWeaponStats Stats = GetStats();
	AmmoInMagazine = FMath::Min(AmmoInMagazine, Stats.MagazineSize);
	ReserveAmmo = FMath::Min(ReserveAmmo, Stats.MaxReserve);
}

float AMythWeapon::GetAltFireCooldown() const
{
	return AltFireCooldown * FMath::Max(0.2f, 1.f + Bonus.AltFireCooldownMultiplier);
}

void AMythWeapon::SetUpgradeLevel(int32 NewLevel)
{
	UpgradeLevel = FMath::Clamp(NewLevel, 0, 3);
	const FMythWeaponStats Stats = GetStats();
	AmmoInMagazine = FMath::Min(AmmoInMagazine, Stats.MagazineSize);
	ReserveAmmo = FMath::Min(ReserveAmmo, Stats.MaxReserve);
}

void AMythWeapon::AddReserveAmmo(int32 Amount)
{
	ReserveAmmo = FMath::Clamp(ReserveAmmo + Amount, 0, GetStats().MaxReserve);
}

void AMythWeapon::RefillAmmo()
{
	const FMythWeaponStats Stats = GetStats();
	AmmoInMagazine = Stats.MagazineSize;
	ReserveAmmo = Stats.MaxReserve;
}

void AMythWeapon::StartFire()
{
	bTriggerHeld = true;
	if (AmmoInMagazine <= 0)
	{
		Reload();
	}
}

void AMythWeapon::StopFire()
{
	bTriggerHeld = false;
}

bool AMythWeapon::CanFire() const
{
	return bEquipped && !bReloading && AmmoInMagazine > 0 && Wielder.IsValid() && !Wielder->IsDead() && !IsMeleeSwinging();
}

void AMythWeapon::Reload()
{
	const FMythWeaponStats Stats = GetStats();
	if (bReloading || AmmoInMagazine >= Stats.MagazineSize || ReserveAmmo <= 0 || !bEquipped)
	{
		return;
	}
	bReloading = true;
	GetWorldTimerManager().SetTimer(ReloadTimer, this, &AMythWeapon::FinishReload, Stats.ReloadTime, false);
	if (!ReloadSound.IsNone())
	{
		// Speed the sound up a little when upgrades shorten the reload.
		UMythAudioSubsystem::Play2D(this, ReloadSound, 1.f, FMath::Clamp(ReloadSoundLength / FMath::Max(Stats.ReloadTime, 0.1f), 0.8f, 1.4f));
	}
}

void AMythWeapon::FinishReload()
{
	const int32 Needed = GetStats().MagazineSize - AmmoInMagazine;
	const int32 Taken = FMath::Min(Needed, ReserveAmmo);
	AmmoInMagazine += Taken;
	ReserveAmmo -= Taken;
	bReloading = false;
}

void AMythWeapon::ConsumeAmmo(int32 Amount)
{
	AmmoInMagazine = FMath::Max(0, AmmoInMagazine - Amount);
}

float AMythWeapon::GetAltFireReadiness() const
{
	const float Elapsed = GetWorld()->GetTimeSeconds() - LastAltFireTime;
	return FMath::Clamp(Elapsed / FMath::Max(GetAltFireCooldown(), KINDA_SMALL_NUMBER), 0.f, 1.f);
}

void AMythWeapon::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const FMythWeaponStats Stats = GetStats();
	const float Now = GetWorld()->GetTimeSeconds();

	if (bTriggerHeld && CanFire() && Now - LastFireTime >= 1.f / FMath::Max(Stats.ShotsPerSecond, 0.01f))
	{
		LastFireTime = Now;
		FireShot();
		if (!Stats.bAutomatic)
		{
			bTriggerHeld = false;
		}
		if (AmmoInMagazine <= 0)
		{
			Reload();
		}
	}

	CurrentSpread = FMath::FInterpConstantTo(CurrentSpread, 0.f, DeltaSeconds, Stats.SpreadRecoveryPerSecond);

	// Procedural "animation": kick back on shots, tilt down while reloading or raising.
	KickBack = FMath::FInterpTo(KickBack, 0.f, DeltaSeconds, 14.f);
	const float TiltTarget = bReloading ? 1.f : 0.f;
	ReloadTilt = FMath::FInterpTo(ReloadTilt, TiltTarget, DeltaSeconds, 10.f);
	// Bracer swing: the weapon dips and sweeps aside, then snaps back.
	FVector SwingOffset = FVector::ZeroVector;
	FRotator SwingRotation = FRotator::ZeroRotator;
	const float SwingPhase = (Now - MeleeSwingStart) / FMath::Max(MeleeSwingDuration, 0.01f);
	if (SwingPhase >= 0.f && SwingPhase < 1.f)
	{
		const float Arc = FMath::Sin(SwingPhase * PI);
		const float Heavy = bMeleeSwingHeavy ? 1.5f : 1.f;
		SwingOffset = FVector(Arc * 10.f * Heavy, -Arc * 14.f * Heavy, -Arc * 9.f);
		SwingRotation = FRotator(-Arc * 12.f, -Arc * 28.f * Heavy, -Arc * 40.f * Heavy);
	}
	KickRoot->SetRelativeLocation(FVector(-KickBack * 6.f, 0.f, -ReloadTilt * 10.f) + SwingOffset);
	KickRoot->SetRelativeRotation(FRotator(KickBack * 4.f - ReloadTilt * 35.f, 0.f, ReloadTilt * 20.f) + SwingRotation);

	if (FlashTimeLeft > 0.f)
	{
		FlashTimeLeft -= DeltaSeconds;
		MuzzleFlash->SetIntensity(FlashTimeLeft > 0.f ? 6000.f : 0.f);
	}
}

AController* AMythWeapon::GetWielderController() const
{
	return Wielder.IsValid() ? Wielder->GetController() : nullptr;
}

void AMythWeapon::GetAimRay(float SpreadDegrees, FVector& OutOrigin, FVector& OutDirection) const
{
	if (Wielder.IsValid() && Wielder->GetFirstPersonCamera())
	{
		const UCameraComponent* Camera = Wielder->GetFirstPersonCamera();
		OutOrigin = Camera->GetComponentLocation();
		OutDirection = Camera->GetForwardVector();
	}
	else
	{
		OutOrigin = Muzzle->GetComponentLocation();
		OutDirection = Muzzle->GetForwardVector();
	}
	if (SpreadDegrees > 0.f)
	{
		OutDirection = FMath::VRandCone(OutDirection, FMath::DegreesToRadians(SpreadDegrees * 0.5f));
	}
}

bool AMythWeapon::TraceWeapon(const FVector& Start, const FVector& End, FHitResult& OutHit) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MythWeaponTrace), false, this);
	if (Wielder.IsValid())
	{
		Params.AddIgnoredActor(Wielder.Get());
	}
	return GetWorld()->LineTraceSingleByChannel(OutHit, Start, End, ECC_MythWeapon, Params);
}

FVector AMythWeapon::GetMuzzleLocation() const
{
	return Muzzle->GetComponentLocation();
}

void AMythWeapon::FireShot()
{
	const FMythWeaponStats Stats = GetStats();
	ConsumeAmmo(1);

	for (int32 Pellet = 0; Pellet < FMath::Max(1, Stats.Pellets); ++Pellet)
	{
		FVector Origin, Direction;
		GetAimRay(Stats.BaseSpreadDegrees + CurrentSpread, Origin, Direction);
		const FVector End = Origin + Direction * Stats.Range;

		FHitResult Hit;
		const bool bHit = TraceWeapon(Origin, End, Hit);
		const FVector ImpactPoint = bHit ? Hit.ImpactPoint : End;
		AMythTracer::Spawn(GetWorld(), GetMuzzleLocation(), ImpactPoint, TracerColor);

		if (bHit)
		{
			const FMythHitOutcome Outcome = MythCombat::DealPointDamage(this, GetWielderController(), Hit, Direction, Stats.Damage, Stats.WeakPointMultiplier, DamageType, Stats.ImpactImpulse);
			AMythBurst::Spawn(GetWorld(), Hit.ImpactPoint, Outcome.bWeakPoint ? MythPalette::Ichor : TracerColor, Outcome.bWeakPoint ? 22.f : 10.f, 0.12f, 3000.f);
			UMythAudioSubsystem::PlayImpact(this, Hit, Outcome.bWeakPoint);
		}
	}

	CurrentSpread = FMath::Min(CurrentSpread + Stats.SpreadPerShot, Stats.MaxSpreadDegrees);
	PlayFireFeedback();
	ReportNoise(1.f);
}

void AMythWeapon::PlayFireFeedback(float RecoilScale, bool bAltFire)
{
	const FMythWeaponStats Stats = GetStats();
	const FName Sound = bAltFire && !AltFireSound.IsNone() ? AltFireSound : FireSound;
	if (!Sound.IsNone())
	{
		UMythAudioSubsystem::Play2D(this, Sound);
	}
	FlashTimeLeft = 0.04f;
	KickBack = FMath::Min(KickBack + 0.6f * RecoilScale, 1.5f);
	if (Wielder.IsValid())
	{
		Wielder->AddRecoil(Stats.RecoilPitch * RecoilScale, FMath::FRandRange(-Stats.RecoilYaw, Stats.RecoilYaw) * RecoilScale);
		Wielder->NotifyWeaponFired();
		if (UMythCombatFeedbackComponent* Feedback = Wielder->GetCombatFeedback())
		{
			Feedback->ReportWeaponFired(Stats.CameraShake * RecoilScale, Stats.ViewPunch * RecoilScale);
		}
	}
}

void AMythWeapon::ReportNoise(float Loudness) const
{
	if (Wielder.IsValid())
	{
		UAISense_Hearing::ReportNoiseEvent(GetWorld(), GetMuzzleLocation(), Loudness, Wielder.Get(), GetStats().NoiseRange);
	}
}

void AMythWeapon::PlayMeleeSwing(bool bHeavy)
{
	MeleeSwingStart = GetWorld()->GetTimeSeconds();
	bMeleeSwingHeavy = bHeavy;
	MeleeSwingDuration = bHeavy ? 0.4f : 0.32f;
}

bool AMythWeapon::IsMeleeSwinging() const
{
	return GetWorld()->GetTimeSeconds() - MeleeSwingStart < MeleeSwingDuration * 0.8f;
}
