#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MythWeapon.generated.h"

class AMythCharacter;
class UStaticMeshComponent;
class UPointLightComponent;
class UDamageType;

USTRUCT(BlueprintType)
struct FMythWeaponStats
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float Damage = 12.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float ShotsPerSecond = 8.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") int32 MagazineSize = 30;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") int32 MaxReserve = 180;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float ReloadTime = 1.6f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float BaseSpreadDegrees = 0.8f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float MaxSpreadDegrees = 5.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float SpreadPerShot = 0.45f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float SpreadRecoveryPerSecond = 7.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float Range = 9000.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") int32 Pellets = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") bool bAutomatic = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float WeakPointMultiplier = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float RecoilPitch = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float RecoilYaw = 0.2f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float ImpactImpulse = 6000.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon") float NoiseRange = 3500.f;
	/** Camera trauma per shot (0..1, felt as trauma squared). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Feel") float CameraShake = 0.05f;
	/** Visual view kick per shot in degrees (springs back, does not move the aim). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon|Feel") float ViewPunch = 0.5f;
};

/** Bonuses from skills, relics and forge mods (additive deltas, 0.1 = +10%). */
struct FMythWeaponBonus
{
	float DamageMultiplier = 0.f;
	float FireRateMultiplier = 0.f;
	float MagazineMultiplier = 0.f;
	float ReserveMultiplier = 0.f;
	float ReloadSpeedMultiplier = 0.f;
	float SpreadMultiplier = 0.f;
	float WeakPointBonus = 0.f;
	float AltFireCooldownMultiplier = 0.f;
	float ExplosionDamageMultiplier = 0.f;
};

/**
 * Base first-person weapon. Primary fire is hitscan by default; subclasses
 * override FireShot / AltFire for projectiles and alternate modes.
 * Upgrade level (0..3, bought at the forge) scales the stats.
 */
UCLASS(Abstract)
class MYTHFPS_API AMythWeapon : public AActor
{
	GENERATED_BODY()

public:
	AMythWeapon();

	virtual void Tick(float DeltaSeconds) override;

	void SetWielder(AMythCharacter* NewWielder);
	void OnEquipped();
	void OnUnequipped();

	void StartFire();
	void StopFire();
	virtual void AltFire() {}
	void Reload();

	void SetUpgradeLevel(int32 NewLevel);
	int32 GetUpgradeLevel() const { return UpgradeLevel; }

	/** Progression bonuses on top of the forge level. */
	void SetBonus(const FMythWeaponBonus& NewBonus);
	const FMythWeaponBonus& GetBonus() const { return Bonus; }

	/** Alternate mode cooldown after bonuses. */
	float GetAltFireCooldown() const;

	void AddReserveAmmo(int32 Amount);
	void RefillAmmo();

	UFUNCTION(BlueprintPure, Category = "Weapon") int32 GetAmmoInMagazine() const { return AmmoInMagazine; }
	UFUNCTION(BlueprintPure, Category = "Weapon") int32 GetReserveAmmo() const { return ReserveAmmo; }
	UFUNCTION(BlueprintPure, Category = "Weapon") bool IsReloading() const { return bReloading; }
	UFUNCTION(BlueprintPure, Category = "Weapon") float GetCurrentSpread() const { return CurrentSpread; }

	/** Stats after forge upgrades. */
	FMythWeaponStats GetStats() const;

	const FText& GetDisplayName() const { return DisplayName; }
	const FText& GetAltFireName() const { return AltFireName; }

	/** Normalized 0..1 cooldown of the alternate mode, for the HUD. */
	float GetAltFireReadiness() const;

	/** Procedural bracer swing: the weapon sweeps aside while the off hand strikes. */
	void PlayMeleeSwing(bool bHeavy);
	bool IsMeleeSwinging() const;

protected:
	virtual void BeginPlay() override;

	/** One trigger pull. Default: hitscan with Stats.Pellets traces. */
	virtual void FireShot();

	bool CanFire() const;
	void ConsumeAmmo(int32 Amount);
	void FinishReload();

	/** Camera ray with random spread applied. */
	void GetAimRay(float SpreadDegrees, FVector& OutOrigin, FVector& OutDirection) const;
	bool TraceWeapon(const FVector& Start, const FVector& End, FHitResult& OutHit) const;
	FVector GetMuzzleLocation() const;
	/** Flash, kick, recoil and the shot's sound (alt-fire sound when bAltFire). */
	void PlayFireFeedback(float RecoilScale = 1.f, bool bAltFire = false);
	void ReportNoise(float Loudness) const;
	AController* GetWielderController() const;

	UPROPERTY(VisibleAnywhere, Category = "Weapon")
	TObjectPtr<USceneComponent> Pivot;

	/** Animated procedurally (kick, reload tilt); meshes hang under it. */
	UPROPERTY(VisibleAnywhere, Category = "Weapon")
	TObjectPtr<USceneComponent> KickRoot;

	UPROPERTY(VisibleAnywhere, Category = "Weapon")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY(VisibleAnywhere, Category = "Weapon")
	TObjectPtr<UStaticMeshComponent> DetailMesh;

	UPROPERTY(VisibleAnywhere, Category = "Weapon")
	TObjectPtr<USceneComponent> Muzzle;

	UPROPERTY(VisibleAnywhere, Category = "Weapon")
	TObjectPtr<UPointLightComponent> MuzzleFlash;

	UPROPERTY(EditDefaultsOnly, Category = "Weapon")
	FMythWeaponStats BaseStats;

	UPROPERTY(EditDefaultsOnly, Category = "Weapon")
	TSubclassOf<UDamageType> DamageType;

	UPROPERTY(EditDefaultsOnly, Category = "Weapon")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, Category = "Weapon")
	FText AltFireName;

	/** Sound cues (see UMythAudioSubsystem). */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Sound") FName FireSound;
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Sound") FName AltFireSound;
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Sound") FName ReloadSound;
	/** Base reload time the reload sound was authored for; playback pitch follows upgrades. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Sound") float ReloadSoundLength = 1.5f;

	UPROPERTY(EditDefaultsOnly, Category = "Weapon")
	FLinearColor TracerColor = FLinearColor(1.f, 0.8f, 0.5f);

	UPROPERTY(EditDefaultsOnly, Category = "Weapon")
	FLinearColor BodyColor = FLinearColor(0.5f, 0.3f, 0.1f);

	UPROPERTY(EditDefaultsOnly, Category = "Weapon")
	FLinearColor DetailColor = FLinearColor(0.1f, 0.9f, 0.8f);

	/** Base name of the generated weapon model (<ArtName>_metal/_wood/_glow); empty = primitives. */
	FString ArtName;

	/** True once the generated model replaced the primitive body. */
	bool bHasArtModel = false;

	UPROPERTY(EditDefaultsOnly, Category = "Weapon")
	float AltFireCooldown = 0.8f;

	TWeakObjectPtr<AMythCharacter> Wielder;

	int32 AmmoInMagazine = 0;
	int32 ReserveAmmo = 0;
	int32 UpgradeLevel = 0;
	FMythWeaponBonus Bonus;
	bool bTriggerHeld = false;
	bool bReloading = false;
	bool bEquipped = false;
	float LastFireTime = -1000.f;
	float LastAltFireTime = -1000.f;
	float CurrentSpread = 0.f;
	float FlashTimeLeft = 0.f;
	float KickBack = 0.f;
	float ReloadTilt = 0.f;
	float MeleeSwingStart = -1000.f;
	float MeleeSwingDuration = 0.32f;
	bool bMeleeSwingHeavy = false;
	FTimerHandle ReloadTimer;
};
