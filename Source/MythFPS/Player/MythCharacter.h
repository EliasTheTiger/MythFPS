#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "MythCharacter.generated.h"

enum class EMythCombatEvent : uint8;

class UCameraComponent;
class UMythHealthComponent;
class UMythSparkPowerComponent;
class UMythInteractionComponent;
class UMythCombatFeedbackComponent;
class UMythMeleeComponent;
class UMythInputConfig;
class USkeletalMeshComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class UStaticMesh;
class AMythWeapon;
struct FInputActionValue;

/**
 * The heroine. Fast FPS movement (sprint, slide, dash), two weapons,
 * the Spark power, interaction and hooks for the HUD.
 */
UCLASS()
class MYTHFPS_API AMythCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	/** Console/capture helper: equip weapon slot Index (0 sling, 1 gastraphetes). */
	void DebugEquipWeapon(int32 Index) { EquipWeapon(Index); }
	/** Console/capture helpers: the same actions as the fire, interact and Spark power keys. */
	void DebugFire(bool bPressed) { if (bPressed) { Input_FireStarted(); } else { Input_FireCompleted(); } }
	void DebugInteract() { Input_Interact(); }
	void DebugPower() { Input_Power(); }
	void DebugMelee() { Input_Melee(); }

	AMythCharacter();

	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	virtual void NotifyControllerChanged() override;
	virtual void Landed(const FHitResult& Hit) override;

	// --- Accessors for weapons, powers and HUD ---
	UCameraComponent* GetFirstPersonCamera() const { return FirstPersonCamera; }
	UMythHealthComponent* GetHealth() const { return Health; }
	UMythSparkPowerComponent* GetSparkPower() const { return SparkPower; }
	UMythInteractionComponent* GetInteraction() const { return Interaction; }
	UMythCombatFeedbackComponent* GetCombatFeedback() const { return CombatFeedback; }
	UMythMeleeComponent* GetMelee() const { return Melee; }
	AMythWeapon* GetCurrentWeapon() const;
	const TArray<TObjectPtr<AMythWeapon>>& GetWeapons() const { return Weapons; }
	bool IsDead() const { return bIsDead; }
	/** 0..1 progress of the next dash charge (1 = all charges ready). */
	float GetDashReadiness() const;
	int32 GetDashCharges() const { return DashCharges; }
	int32 GetMaxDashCharges() const;

	/** Time of the last dash (melee turns into a ram right after one). */
	float GetLastDashTime() const { return LastDashTime; }
	bool IsSliding() const { return bSliding; }
	/** Brief invulnerability (finishers). */
	void SetInvulnerableFor(float Seconds);
	bool IsInvulnerable() const;
	/** Weapons call this on every shot (enemies dodge when she fires at them). */
	void NotifyWeaponFired();
	float GetLastShotTime() const { return LastShotTime; }

	/** Releases fire / sprint when a menu opens or closes (the release is lost while paused). */
	void CancelHeldInputs();

	/** Hit marker feedback. */
	void NotifyDamageDealt(bool bWeakPoint, bool bKilled);
	float GetLastHitMarkerTime() const { return LastHitMarkerTime; }
	bool WasLastHitWeakPoint() const { return bLastHitWeak; }
	bool WasLastHitKill() const { return bLastHitKill; }

	/** Damage direction indicator. */
	float GetLastDamageTakenTime() const { return LastDamageTakenTime; }
	FVector GetLastDamageSourceLocation() const { return LastDamageSource; }

	/** Kicks the view up; called by weapons and powers. */
	void AddRecoil(float PitchDegrees, float YawDegrees);

	/** Ammo from fallen enemies, ichor springs. */
	void GiveAmmoFraction(float Fraction);
	void RefillAllAmmo();

	/** Re-reads upgrade levels, skills, mods and relics from the progression subsystem. */
	UFUNCTION()
	void ApplyProgression();

	/** Re-reads FOV, sensitivity, camera bob and key bindings from the settings. */
	void ApplyUserSettings();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	UMythInputConfig* GetOrCreateInputConfig();

	// Input handlers
	void Input_Move(const FInputActionValue& Value);
	void Input_Look(const FInputActionValue& Value);
	void Input_LookGamepad(const FInputActionValue& Value);
	void Input_JumpStarted();
	void Input_JumpCompleted();
	void Input_SprintStarted();
	void Input_SprintCompleted();
	void Input_CrouchStarted();
	void Input_CrouchCompleted();
	void Input_Dash();
	void Input_FireStarted();
	void Input_FireCompleted();
	void Input_AltFire();
	void Input_Reload();
	void Input_Interact();
	void Input_Power();
	void Input_Melee();
	void Input_UseFlask();
	void Input_NextWeapon(const FInputActionValue& Value);
	void Input_Slot1() { HandleSlot(0); }
	void Input_Slot2() { HandleSlot(1); }
	void Input_Slot3() { HandleSlot(2); }
	void Input_Slot4() { HandleSlot(3); }
	void HandleSlot(int32 SlotIndex);

	void EquipWeapon(int32 Index);
	void SpawnWeapons();
	void EndSlide();
	void UpdateMovementSpeed();
	void UpdateViewBob(float DeltaSeconds);

	UFUNCTION()
	void HandleDeath(UMythHealthComponent* HealthComponent, AController* Killer);

	void RestartAfterDeath();

	// --- Components ---
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UCameraComponent> FirstPersonCamera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USceneComponent> WeaponAnchor;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UMythHealthComponent> Health;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UMythSparkPowerComponent> SparkPower;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UMythInteractionComponent> Interaction;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UMythCombatFeedbackComponent> CombatFeedback;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UMythMeleeComponent> Melee;

	// --- Tuning ---
	UPROPERTY(EditAnywhere, Category = "Movement") float WalkSpeed = 620.f;
	UPROPERTY(EditAnywhere, Category = "Movement") float SprintSpeed = 960.f;
	UPROPERTY(EditAnywhere, Category = "Movement") float DashStrength = 1700.f;
	UPROPERTY(EditAnywhere, Category = "Movement") float DashCooldown = 1.1f;
	UPROPERTY(EditAnywhere, Category = "Movement") float SlideBoost = 750.f;
	UPROPERTY(EditAnywhere, Category = "Movement") float SlideDuration = 0.7f;
	/** Invulnerability at the start of a dash; a hit dodged in this window is a perfect dodge. */
	UPROPERTY(EditAnywhere, Category = "Movement") float DashInvulnerability = 0.22f;
	UPROPERTY(EditAnywhere, Category = "Movement") float PerfectDodgeEnergy = 20.f;

	UPROPERTY(EditAnywhere, Category = "Camera") float MouseSensitivity = 1.f;
	UPROPERTY(EditAnywhere, Category = "Camera") float GamepadLookRate = 70.f;
	UPROPERTY(EditAnywhere, Category = "Camera") bool bInvertLookY = false;
	UPROPERTY(EditAnywhere, Category = "Camera") float BobAmplitude = 1.6f;

	UPROPERTY(EditAnywhere, Category = "Weapons")
	TArray<TSubclassOf<AMythWeapon>> StartingWeapons;

	UPROPERTY(EditAnywhere, Category = "Health") float VitalityHealthPerLevel = 20.f;
	UPROPERTY(EditAnywhere, Category = "Health") float BaseMaxHealth = 100.f;
	UPROPERTY(EditAnywhere, Category = "Health") float BaseRegenPerSecond = 12.f;
	UPROPERTY(EditAnywhere, Category = "Health") float BaseRegenCapFraction = 0.6f;

private:
	UPROPERTY(Transient)
	TObjectPtr<UMythInputConfig> InputConfig;

	// --- Heroine look: hands with bronze Spark bracers, full-body shadow ---
	void SetupHeroLook();
	void UpdateHeroLook(float DeltaSeconds);
	/** Ksantha's leather-and-bronze gauntlets, modelled around the weapon grip. */
	void BuildGauntlet(bool bRightHand);
	UStaticMeshComponent* AddHandPart(USceneComponent* Parent, UStaticMesh* InMesh, const FVector& Center, const FVector& SizeCm, const FRotator& Rotation, int32 Look);

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> HandLeft;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> HandRight;

	/** Spark lines on the bracers: brightness = Spark energy, red pulse when wounded. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> BracerGlowMaterials;

	float LastSparkEnergy = 0.f;
	float SparkFlash = 0.f;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AMythWeapon>> Weapons;

	int32 CurrentWeaponIndex = INDEX_NONE;

	bool bIsDead = false;
	bool bWantsSprint = false;
	bool bSliding = false;
	bool bFireHeld = false;
	float LastDashTime = -1000.f;
	/** Dash charges ready now; one recharges every DashCooldown (scaled by skills). */
	int32 DashCharges = 1;
	float DashRechargeStartTime = -1000.f;
	void UpdateDashCharges();
	float GetEffectiveDashCooldown() const;

	/** Bonuses from progression, cached by ApplyProgression. */
	float MoveSpeedScale = 1.f;
	float DashCooldownScale = 1.f;
	int32 ExtraDashCharges = 0;
	float HealOnKill = 0.f;
	float EnergyOnKill = 0.f;
	float EnergyOnWeakPoint = 0.f;
	float BobScale = 1.f;
	float LastWeaponSwitchTime = -1000.f;
	FVector2D LastMoveInput = FVector2D::ZeroVector;

	float LastHitMarkerTime = -1000.f;
	bool bLastHitWeak = false;
	bool bLastHitKill = false;

	float LastDamageTakenTime = -1000.f;
	FVector LastDamageSource = FVector::ZeroVector;

	float InvulnerableUntil = -1000.f;
	float DashInvulnerableUntil = -1000.f;
	bool bPerfectDodgeArmed = false;
	float LastShotTime = -1000.f;
	void PerfectDodge(const FVector& ThreatLocation);

	float BobPhase = 0.f;
	void PlayFootstep(float SpeedAlpha);
	/** Sounds for melee, finishers, dodges, poise breaks and streaks (CombatFeedback events). */
	void HandleCombatEventSound(EMythCombatEvent Event, const FVector& Location, float Magnitude);
	/** Fastest downward speed of the current fall (landing sound). */
	float FallSpeed = 0.f;
	FVector CameraBaseLocation = FVector::ZeroVector;
	FVector WeaponAnchorBaseLocation = FVector::ZeroVector;
	FRotator LastControlRotation = FRotator::ZeroRotator;
	FRotator WeaponSway = FRotator::ZeroRotator;

	float DefaultGroundFriction = 8.f;
	float DefaultBrakingDeceleration = 2048.f;
	FTimerHandle SlideTimer;
	FTimerHandle RestartTimer;
};
