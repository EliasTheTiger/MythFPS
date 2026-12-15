#include "Player/MythCharacter.h"
#include "Player/MythInputConfig.h"
#include "Player/MythInteractionComponent.h"
#include "Player/MythInventorySubsystem.h"
#include "Combat/MythHealthComponent.h"
#include "Combat/MythCombatFeedback.h"
#include "Combat/MythMeleeComponent.h"
#include "AI/MythCombatDirector.h"
#include "AI/MythEnemy.h"
#include "Combat/MythSparkPowerComponent.h"
#include "Combat/MythWeapon.h"
#include "Combat/MythWeapon_Sling.h"
#include "Combat/MythWeapon_Gastraphetes.h"
#include "Combat/MythWeapon_Blunderbuss.h"
#include "Core/MythTypes.h"
#include "Core/MythVisuals.h"
#include "Core/MythAssetSettings.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimInstance.h"
#include "Progression/MythProgressionSubsystem.h"
#include "Core/MythSettingsSubsystem.h"
#include "InputMappingContext.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputActionValue.h"
#include "Perception/AISense_Hearing.h"
#include "Engine/LocalPlayer.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Core/MythAudio.h"
#include "World/MythGrassField.h"
#include "World/Exploration/MythExplorationSubsystem.h"

#define LOCTEXT_NAMESPACE "MythCharacter"

AMythCharacter::AMythCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(38.f, 92.f);
	GetMesh()->SetVisibility(false);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	BaseEyeHeight = 70.f;
	CrouchedEyeHeight = 40.f;

	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(GetCapsuleComponent());
	FirstPersonCamera->SetRelativeLocation(FVector(0.f, 0.f, BaseEyeHeight));
	FirstPersonCamera->bUsePawnControlRotation = true;
	FirstPersonCamera->SetFieldOfView(95.f);

	WeaponAnchor = CreateDefaultSubobject<USceneComponent>(TEXT("WeaponAnchor"));
	WeaponAnchor->SetupAttachment(FirstPersonCamera);
	WeaponAnchor->SetRelativeLocation(FVector(44.f, 14.f, -12.f));  // high enough for both gauntlets to stay in frame

	Health = CreateDefaultSubobject<UMythHealthComponent>(TEXT("Health"));
	Health->MaxHealth = BaseMaxHealth;
	Health->bRegenerates = true;
	Health->RegenDelay = 4.f;
	Health->RegenPerSecond = 12.f;
	Health->RegenCapFraction = 0.6f;

	SparkPower = CreateDefaultSubobject<UMythSparkPowerComponent>(TEXT("SparkPower"));
	Interaction = CreateDefaultSubobject<UMythInteractionComponent>(TEXT("Interaction"));
	CombatFeedback = CreateDefaultSubobject<UMythCombatFeedbackComponent>(TEXT("CombatFeedback"));
	Melee = CreateDefaultSubobject<UMythMeleeComponent>(TEXT("Melee"));

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = WalkSpeed;
	Move->MaxWalkSpeedCrouched = 330.f;
	Move->MaxAcceleration = 4200.f;
	Move->BrakingDecelerationWalking = 2600.f;
	Move->GroundFriction = 9.f;
	Move->JumpZVelocity = 720.f;
	Move->AirControl = 0.45f;
	Move->GravityScale = 1.6f;
	Move->NavAgentProps.bCanCrouch = true;
	Move->bCanWalkOffLedgesWhenCrouching = true;
	Move->SetCrouchedHalfHeight(56.f);

	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;
	JumpMaxCount = 1;

	StartingWeapons.Add(AMythWeapon_Sling::StaticClass());
	StartingWeapons.Add(AMythWeapon_Gastraphetes::StaticClass());
	StartingWeapons.Add(AMythWeapon_Blunderbuss::StaticClass());
}

void AMythCharacter::BeginPlay()
{
	Super::BeginPlay();
	CombatFeedback->OnCombatEvent.AddUObject(this, &AMythCharacter::HandleCombatEventSound);

	CameraBaseLocation = FirstPersonCamera->GetRelativeLocation();
	WeaponAnchorBaseLocation = WeaponAnchor->GetRelativeLocation();
	DefaultGroundFriction = GetCharacterMovement()->GroundFriction;
	DefaultBrakingDeceleration = GetCharacterMovement()->BrakingDecelerationWalking;

	Health->OnDeath.AddDynamic(this, &AMythCharacter::HandleDeath);

	SpawnWeapons();
	SetupHeroLook();

	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		Progression->OnProgressionChanged.AddDynamic(this, &AMythCharacter::ApplyProgression);
	}
	ApplyProgression();
	RefillAllAmmo();  // magazines sized with the forge mods and skills
	Health->Heal(Health->MaxHealth);
	DashCharges = GetMaxDashCharges();

	if (UMythSettingsSubsystem* Settings = UMythSettingsSubsystem::Get(this))
	{
		Settings->OnSettingsChanged.AddUObject(this, &AMythCharacter::ApplyUserSettings);
	}
	ApplyUserSettings();
}

void AMythCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		Progression->OnProgressionChanged.RemoveDynamic(this, &AMythCharacter::ApplyProgression);
	}
	if (UMythSettingsSubsystem* Settings = UMythSettingsSubsystem::Get(this))
	{
		Settings->OnSettingsChanged.RemoveAll(this);
	}
	for (AMythWeapon* Weapon : Weapons)
	{
		if (IsValid(Weapon))
		{
			Weapon->Destroy();
		}
	}
	Weapons.Reset();
	Super::EndPlay(EndPlayReason);
}

void AMythCharacter::SpawnWeapons()
{
	for (const TSubclassOf<AMythWeapon>& WeaponClass : StartingWeapons)
	{
		if (!WeaponClass)
		{
			continue;
		}
		FActorSpawnParameters Params;
		Params.Owner = this;
		Params.Instigator = this;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AMythWeapon* Weapon = GetWorld()->SpawnActor<AMythWeapon>(WeaponClass, WeaponAnchor->GetComponentTransform(), Params);
		if (Weapon)
		{
			Weapon->SetWielder(this);
			Weapon->AttachToComponent(WeaponAnchor, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
			Weapon->OnUnequipped();
			Weapons.Add(Weapon);
		}
	}
	EquipWeapon(0);
}

void AMythCharacter::ApplyProgression()
{
	UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this);
	if (!Progression)
	{
		return;
	}
	auto ToWeaponBonus = [](const FMythStatBlock& Stats)
	{
		FMythWeaponBonus Bonus;
		Bonus.DamageMultiplier = Stats.WeaponDamageMultiplier;
		Bonus.FireRateMultiplier = Stats.FireRateMultiplier;
		Bonus.MagazineMultiplier = Stats.MagazineMultiplier;
		Bonus.ReserveMultiplier = Stats.ReserveMultiplier;
		Bonus.ReloadSpeedMultiplier = Stats.ReloadSpeedMultiplier;
		Bonus.SpreadMultiplier = Stats.SpreadMultiplier;
		Bonus.WeakPointBonus = Stats.WeakPointBonus;
		Bonus.AltFireCooldownMultiplier = Stats.AltFireCooldownMultiplier;
		Bonus.ExplosionDamageMultiplier = Stats.ExplosionDamageMultiplier;
		return Bonus;
	};
	for (AMythWeapon* Weapon : Weapons)
	{
		if (Cast<AMythWeapon_Sling>(Weapon))
		{
			Weapon->SetUpgradeLevel(Progression->GetUpgradeLevel(EMythUpgrade::SlingForge));
			Weapon->SetBonus(ToWeaponBonus(Progression->GetWeaponStats(EMythWeaponKind::Sling)));
		}
		else if (Cast<AMythWeapon_Gastraphetes>(Weapon))
		{
			Weapon->SetUpgradeLevel(Progression->GetUpgradeLevel(EMythUpgrade::CrossbowForge));
			Weapon->SetBonus(ToWeaponBonus(Progression->GetWeaponStats(EMythWeaponKind::Gastraphetes)));
		}
		else if (Weapon)
		{
			Weapon->SetBonus(ToWeaponBonus(Progression->GetTotalStats()));
		}
	}

	const FMythStatBlock& Stats = Progression->GetTotalStats();
	SparkPower->SetForgeHeatLevel(Progression->GetUpgradeLevel(EMythUpgrade::ForgeHeat));
	FMythSparkBonus SparkBonus;
	SparkBonus.MaxEnergyBonus = Stats.MaxEnergyBonus;
	SparkBonus.EnergyRegenMultiplier = Stats.EnergyRegenMultiplier;
	SparkBonus.DamageMultiplier = Stats.PowerDamageMultiplier;
	SparkBonus.CostMultiplier = Stats.PowerCostMultiplier;
	SparkBonus.RangeMultiplier = Stats.PowerRangeMultiplier;
	SparkBonus.KnockbackMultiplier = Stats.PowerKnockbackMultiplier;
	SparkBonus.BurnMultiplier = Stats.BurnDamageMultiplier;
	SparkPower->SetBonus(SparkBonus);

	const float NewMax = FMath::Max(10.f, BaseMaxHealth + VitalityHealthPerLevel * Progression->GetUpgradeLevel(EMythUpgrade::Vitality) + Stats.MaxHealthBonus);
	if (!FMath::IsNearlyEqual(NewMax, Health->MaxHealth))
	{
		Health->SetMaxHealth(NewMax, true);
	}
	Health->DamageReduction = FMath::Clamp(Stats.DamageReduction, 0.f, 0.6f);
	Health->RegenPerSecond = BaseRegenPerSecond * FMath::Max(0.f, 1.f + Stats.RegenRateMultiplier);
	Health->RegenCapFraction = FMath::Clamp(BaseRegenCapFraction + Stats.RegenCapBonus, 0.f, 1.f);

	MoveSpeedScale = FMath::Max(0.5f, 1.f + Stats.MoveSpeedMultiplier);
	DashCooldownScale = FMath::Max(0.25f, 1.f + Stats.DashCooldownMultiplier);
	const int32 OldMaxCharges = GetMaxDashCharges();
	ExtraDashCharges = FMath::Clamp(Stats.ExtraDashCharges, 0, 3);
	if (GetMaxDashCharges() > OldMaxCharges)
	{
		DashCharges += GetMaxDashCharges() - OldMaxCharges;
	}
	DashCharges = FMath::Min(DashCharges, GetMaxDashCharges());
	HealOnKill = Stats.HealOnKill;
	EnergyOnKill = Stats.EnergyOnKill;
	EnergyOnWeakPoint = Stats.EnergyOnWeakPoint;
}

void AMythCharacter::ApplyUserSettings()
{
	const UMythSettingsSubsystem* SettingsSubsystem = UMythSettingsSubsystem::Get(this);
	if (!SettingsSubsystem)
	{
		return;
	}
	const FMythUserSettings& Settings = SettingsSubsystem->GetSettings();
	FirstPersonCamera->SetFieldOfView(Settings.FieldOfView);
	MouseSensitivity = Settings.MouseSensitivity;
	GamepadLookRate = 70.f * Settings.GamepadSensitivity;
	bInvertLookY = Settings.bInvertY;
	BobScale = Settings.bCameraBob ? 1.f : 0.f;

	// Rebuild the key mapping with the player's bindings (the actions and their handlers stay).
	if (InputConfig)
	{
		UInputMappingContext* OldContext = InputConfig->Context;
		InputConfig->Context = InputConfig->BuildContext(&Settings.KeyOverrides);
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
			{
				if (OldContext)
				{
					Subsystem->RemoveMappingContext(OldContext);
				}
				Subsystem->AddMappingContext(InputConfig->Context, 0);
			}
		}
	}
}

AMythWeapon* AMythCharacter::GetCurrentWeapon() const
{
	return Weapons.IsValidIndex(CurrentWeaponIndex) ? Weapons[CurrentWeaponIndex].Get() : nullptr;
}

void AMythCharacter::EquipWeapon(int32 Index)
{
	if (!Weapons.IsValidIndex(Index) || Index == CurrentWeaponIndex)
	{
		return;
	}
	if (AMythWeapon* Previous = GetCurrentWeapon())
	{
		Previous->OnUnequipped();
	}
	CurrentWeaponIndex = Index;
	LastWeaponSwitchTime = GetWorld()->GetTimeSeconds();
	if (AMythWeapon* Next = GetCurrentWeapon())
	{
		Next->OnEquipped();
		if (bFireHeld)
		{
			Next->StartFire();
		}
	}
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------

UMythInputConfig* AMythCharacter::GetOrCreateInputConfig()
{
	if (!InputConfig)
	{
		const UMythSettingsSubsystem* Settings = UMythSettingsSubsystem::Get(this);
		InputConfig = UMythInputConfig::CreateDefault(this, Settings ? &Settings->GetSettings().KeyOverrides : nullptr);
	}
	return InputConfig;
}

void AMythCharacter::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			Subsystem->AddMappingContext(GetOrCreateInputConfig()->Context, 0);
		}
	}
}

void AMythCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!Input)
	{
		UE_LOG(LogMyth, Error, TEXT("MythCharacter needs EnhancedInputComponent (see Config/DefaultInput.ini)."));
		return;
	}
	const UMythInputConfig* Config = GetOrCreateInputConfig();

	Input->BindAction(Config->Move, ETriggerEvent::Triggered, this, &AMythCharacter::Input_Move);
	Input->BindAction(Config->Move, ETriggerEvent::Completed, this, &AMythCharacter::Input_Move);
	Input->BindAction(Config->Look, ETriggerEvent::Triggered, this, &AMythCharacter::Input_Look);
	Input->BindAction(Config->LookGamepad, ETriggerEvent::Triggered, this, &AMythCharacter::Input_LookGamepad);
	Input->BindAction(Config->Jump, ETriggerEvent::Started, this, &AMythCharacter::Input_JumpStarted);
	Input->BindAction(Config->Jump, ETriggerEvent::Completed, this, &AMythCharacter::Input_JumpCompleted);
	Input->BindAction(Config->Sprint, ETriggerEvent::Started, this, &AMythCharacter::Input_SprintStarted);
	Input->BindAction(Config->Sprint, ETriggerEvent::Completed, this, &AMythCharacter::Input_SprintCompleted);
	Input->BindAction(Config->Crouch, ETriggerEvent::Started, this, &AMythCharacter::Input_CrouchStarted);
	Input->BindAction(Config->Crouch, ETriggerEvent::Completed, this, &AMythCharacter::Input_CrouchCompleted);
	Input->BindAction(Config->Dash, ETriggerEvent::Started, this, &AMythCharacter::Input_Dash);
	Input->BindAction(Config->Fire, ETriggerEvent::Started, this, &AMythCharacter::Input_FireStarted);
	Input->BindAction(Config->Fire, ETriggerEvent::Completed, this, &AMythCharacter::Input_FireCompleted);
	Input->BindAction(Config->AltFire, ETriggerEvent::Started, this, &AMythCharacter::Input_AltFire);
	Input->BindAction(Config->Reload, ETriggerEvent::Started, this, &AMythCharacter::Input_Reload);
	Input->BindAction(Config->Interact, ETriggerEvent::Started, this, &AMythCharacter::Input_Interact);
	Input->BindAction(Config->Power, ETriggerEvent::Started, this, &AMythCharacter::Input_Power);
	Input->BindAction(Config->Melee, ETriggerEvent::Started, this, &AMythCharacter::Input_Melee);
	Input->BindAction(Config->UseFlask, ETriggerEvent::Started, this, &AMythCharacter::Input_UseFlask);
	Input->BindAction(Config->NextWeapon, ETriggerEvent::Triggered, this, &AMythCharacter::Input_NextWeapon);
	Input->BindAction(Config->Slot1, ETriggerEvent::Started, this, &AMythCharacter::Input_Slot1);
	Input->BindAction(Config->Slot2, ETriggerEvent::Started, this, &AMythCharacter::Input_Slot2);
	Input->BindAction(Config->Slot3, ETriggerEvent::Started, this, &AMythCharacter::Input_Slot3);
	Input->BindAction(Config->Slot4, ETriggerEvent::Started, this, &AMythCharacter::Input_Slot4);
}

void AMythCharacter::Input_Move(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	LastMoveInput = Axis;
	if (bIsDead)
	{
		return;
	}
	AddMovementInput(GetActorForwardVector(), Axis.Y);
	AddMovementInput(GetActorRightVector(), Axis.X);
}

void AMythCharacter::Input_Look(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>() * MouseSensitivity;
	AddControllerYawInput(Axis.X);
	AddControllerPitchInput(bInvertLookY ? Axis.Y : -Axis.Y);
}

void AMythCharacter::Input_LookGamepad(const FInputActionValue& Value)
{
	const float Delta = GetWorld()->GetDeltaSeconds();
	const FVector2D Axis = Value.Get<FVector2D>() * GamepadLookRate * Delta;
	AddControllerYawInput(Axis.X);
	AddControllerPitchInput(bInvertLookY ? Axis.Y : -Axis.Y);
}

void AMythCharacter::Input_JumpStarted()
{
	if (!bIsDead)
	{
		if (bIsCrouched)
		{
			UnCrouch();
		}
		if (CanJump())
		{
			UMythAudioSubsystem::Play2D(this, TEXT("Jump"));
			if (FMath::FRand() < 0.25f)
			{
				UMythAudioSubsystem::Play2D(this, TEXT("HeroEffort"));
			}
		}
		Jump();
	}
}

void AMythCharacter::Input_JumpCompleted()
{
	StopJumping();
}

void AMythCharacter::Input_SprintStarted()
{
	bWantsSprint = true;
}

void AMythCharacter::Input_SprintCompleted()
{
	bWantsSprint = false;
}

void AMythCharacter::Input_CrouchStarted()
{
	if (bIsDead)
	{
		return;
	}
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const bool bFastEnough = GetVelocity().Size2D() > WalkSpeed * 0.9f;
	if (bWantsSprint && bFastEnough && Move->IsMovingOnGround() && !bSliding)
	{
		// Slide: a burst of speed with almost no friction.
		bSliding = true;
		Move->GroundFriction = 0.4f;
		Move->BrakingDecelerationWalking = 250.f;
		LaunchCharacter(GetVelocity().GetSafeNormal2D() * SlideBoost, false, false);
		UMythAudioSubsystem::Play2D(this, TEXT("Slide"));
		GetWorldTimerManager().SetTimer(SlideTimer, this, &AMythCharacter::EndSlide, SlideDuration, false);
	}
	Crouch();
}

void AMythCharacter::Input_CrouchCompleted()
{
	UnCrouch();
	EndSlide();
}

void AMythCharacter::EndSlide()
{
	if (!bSliding)
	{
		return;
	}
	bSliding = false;
	GetWorldTimerManager().ClearTimer(SlideTimer);
	GetCharacterMovement()->GroundFriction = DefaultGroundFriction;
	GetCharacterMovement()->BrakingDecelerationWalking = DefaultBrakingDeceleration;
}

int32 AMythCharacter::GetMaxDashCharges() const
{
	return 1 + ExtraDashCharges;
}

float AMythCharacter::GetEffectiveDashCooldown() const
{
	return FMath::Max(0.1f, DashCooldown * DashCooldownScale);
}

void AMythCharacter::UpdateDashCharges()
{
	const float Now = GetWorld()->GetTimeSeconds();
	const float Cooldown = GetEffectiveDashCooldown();
	while (DashCharges < GetMaxDashCharges() && Now - DashRechargeStartTime >= Cooldown)
	{
		DashCharges++;
		DashRechargeStartTime += Cooldown;
	}
	if (DashCharges >= GetMaxDashCharges())
	{
		DashRechargeStartTime = Now;
	}
}

float AMythCharacter::GetDashReadiness() const
{
	if (DashCharges >= GetMaxDashCharges())
	{
		return 1.f;
	}
	const float Partial = FMath::Clamp((GetWorld()->GetTimeSeconds() - DashRechargeStartTime) / GetEffectiveDashCooldown(), 0.f, 1.f);
	return FMath::Clamp((DashCharges + Partial) / GetMaxDashCharges(), 0.f, 1.f);
}

void AMythCharacter::Input_Dash()
{
	const float Now = GetWorld()->GetTimeSeconds();
	UpdateDashCharges();
	// A short lockout keeps two charges from firing on one key bounce.
	if (bIsDead || DashCharges <= 0 || Now - LastDashTime < 0.2f)
	{
		return;
	}
	if (DashCharges >= GetMaxDashCharges())
	{
		DashRechargeStartTime = Now;
	}
	DashCharges--;
	LastDashTime = Now;

	FVector Direction = GetActorForwardVector() * LastMoveInput.Y + GetActorRightVector() * LastMoveInput.X;
	if (Direction.IsNearlyZero())
	{
		Direction = GetActorForwardVector();
	}
	Direction = Direction.GetSafeNormal2D();
	const float Lift = GetCharacterMovement()->IsMovingOnGround() ? 180.f : 60.f;
	LaunchCharacter(Direction * DashStrength + FVector(0.f, 0.f, Lift), true, true);
	UMythAudioSubsystem::Play2D(this, TEXT("Dash"));
	UAISense_Hearing::ReportNoiseEvent(GetWorld(), GetActorLocation(), 0.4f, this, 900.f);

	// The first instant of a dash slips through attacks; dodging one that way is a perfect dodge.
	DashInvulnerableUntil = Now + DashInvulnerability;
	bPerfectDodgeArmed = true;
	CombatFeedback->AddFovKick(4.f);
	CombatFeedback->AddViewPunch(FRotator(0.f, 0.f, -LastMoveInput.X * 3.f));
}

void AMythCharacter::Input_FireStarted()
{
	bFireHeld = true;
	if (bIsDead)
	{
		return;
	}
	bWantsSprint = false;
	if (Interaction->IsHolding())
	{
		Interaction->Throw(); // a carried object is thrown instead of firing
		return;
	}
	if (AMythWeapon* Weapon = GetCurrentWeapon())
	{
		Weapon->StartFire();
	}
}

void AMythCharacter::Input_FireCompleted()
{
	bFireHeld = false;
	if (AMythWeapon* Weapon = GetCurrentWeapon())
	{
		Weapon->StopFire();
	}
}

void AMythCharacter::Input_AltFire()
{
	if (bIsDead)
	{
		return;
	}
	if (Interaction->IsHolding())
	{
		Interaction->Drop();
		return;
	}
	if (AMythWeapon* Weapon = GetCurrentWeapon())
	{
		Weapon->AltFire();
	}
}

void AMythCharacter::Input_Reload()
{
	if (AMythWeapon* Weapon = GetCurrentWeapon())
	{
		Weapon->Reload();
	}
}

void AMythCharacter::Input_Interact()
{
	if (!bIsDead)
	{
		Interaction->TryInteract();
	}
}

void AMythCharacter::Input_UseFlask()
{
	if (!bIsDead)
	{
		if (UMythInventorySubsystem* Inventory = UMythInventorySubsystem::Get(this))
		{
			Inventory->UseFlask(this);
		}
	}
}

void AMythCharacter::Input_Power()
{
	if (!bIsDead)
	{
		SparkPower->TryForgeHeat();
	}
}

void AMythCharacter::Input_Melee()
{
	if (!bIsDead)
	{
		bWantsSprint = false;
		Melee->TryMelee();
	}
}

void AMythCharacter::Input_NextWeapon(const FInputActionValue& Value)
{
	const float Axis = Value.Get<float>();
	const float Now = GetWorld()->GetTimeSeconds();
	if (bIsDead || Weapons.Num() < 2 || FMath::IsNearlyZero(Axis) || Now - LastWeaponSwitchTime < 0.2f)
	{
		return;
	}
	const int32 Step = Axis > 0.f ? 1 : -1;
	EquipWeapon((CurrentWeaponIndex + Step + Weapons.Num()) % Weapons.Num());
}

void AMythCharacter::CancelHeldInputs()
{
	bWantsSprint = false;
	Input_FireCompleted();
}

void AMythCharacter::HandleSlot(int32 SlotIndex)
{
	if (!bIsDead)
	{
		EquipWeapon(SlotIndex);
	}
}

// ---------------------------------------------------------------------------
// Feedback & state
// ---------------------------------------------------------------------------

void AMythCharacter::NotifyDamageDealt(bool bWeakPoint, bool bKilled)
{
	LastHitMarkerTime = GetWorld()->GetTimeSeconds();
	bLastHitWeak = bWeakPoint;
	bLastHitKill = bKilled;
	UMythAudioSubsystem::Play2D(this, bKilled ? TEXT("KillMarker") : TEXT("HitMarker"));

	if (bIsDead)
	{
		return;
	}
	// Skill and relic perks that trigger on hits.
	if (bWeakPoint && EnergyOnWeakPoint > 0.f)
	{
		SparkPower->AddEnergy(EnergyOnWeakPoint);
	}
	if (bKilled)
	{
		if (HealOnKill > 0.f)
		{
			Health->Heal(HealOnKill);
		}
		if (EnergyOnKill > 0.f)
		{
			SparkPower->AddEnergy(EnergyOnKill);
		}
		if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
		{
			Progression->RegisterKill();
		}
	}
}

void AMythCharacter::AddRecoil(float PitchDegrees, float YawDegrees)
{
	// Applied smoothly by the feedback component; part of the climb returns after the burst.
	CombatFeedback->AddRecoil(PitchDegrees, YawDegrees);
}

void AMythCharacter::NotifyWeaponFired()
{
	LastShotTime = GetWorld()->GetTimeSeconds();
}

void AMythCharacter::SetInvulnerableFor(float Seconds)
{
	InvulnerableUntil = FMath::Max(InvulnerableUntil, GetWorld()->GetTimeSeconds() + Seconds);
}

bool AMythCharacter::IsInvulnerable() const
{
	return GetWorld()->GetTimeSeconds() < InvulnerableUntil;
}

void AMythCharacter::PerfectDodge(const FVector& ThreatLocation)
{
	CombatFeedback->ReportPerfectDodge(ThreatLocation);
	SparkPower->AddEnergy(PerfectDodgeEnergy);
	// The dodge refunds itself, so a perfect read can chain into the next move.
	DashCharges = FMath::Min(DashCharges + 1, GetMaxDashCharges());
}

void AMythCharacter::GiveAmmoFraction(float Fraction)
{
	for (AMythWeapon* Weapon : Weapons)
	{
		if (Weapon)
		{
			const int32 Amount = FMath::Max(1, FMath::RoundToInt(Weapon->GetStats().MaxReserve * Fraction));
			Weapon->AddReserveAmmo(Amount);
		}
	}
}

void AMythCharacter::RefillAllAmmo()
{
	for (AMythWeapon* Weapon : Weapons)
	{
		if (Weapon)
		{
			Weapon->RefillAmmo();
		}
	}
}

float AMythCharacter::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (bIsDead)
	{
		return 0.f;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	const bool bFromOthers = EventInstigator != GetController() && (EventInstigator || DamageCauser);
	if (bFromOthers && Now < InvulnerableUntil)
	{
		return 0.f;
	}
	if (bFromOthers && Now < DashInvulnerableUntil)
	{
		// Only a real attack counts as a perfect dodge (not a dash through burning grass).
		const APawn* Attacker = EventInstigator ? static_cast<const APawn*>(EventInstigator->GetPawn()) : (DamageCauser ? static_cast<const APawn*>(DamageCauser->GetInstigator()) : nullptr);
		const bool bFromEnemy = Cast<AMythEnemy>(Attacker) != nullptr || Cast<AMythEnemy>(DamageCauser) != nullptr;
		if (bPerfectDodgeArmed && bFromEnemy)
		{
			bPerfectDodgeArmed = false;
			PerfectDodge(DamageCauser ? DamageCauser->GetActorLocation() : GetActorLocation());
		}
		return 0.f;
	}
	if (const UMythSettingsSubsystem* Settings = UMythSettingsSubsystem::Get(this))
	{
		DamageAmount *= Settings->GetIncomingDamageScale();
	}
	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (Applied > 0.f && !bIsDead)
	{
		UMythAudioSubsystem::Play2D(this, TEXT("HeroHurt"), FMath::Clamp(0.6f + Applied / 40.f, 0.6f, 1.f));
	}
	if (Applied > 0.f && EventInstigator != GetController())
	{
		LastDamageTakenTime = Now;
		if (DamageCauser)
		{
			const APawn* Attacker = EventInstigator ? EventInstigator->GetPawn() : nullptr;
			LastDamageSource = Attacker ? Attacker->GetActorLocation() : DamageCauser->GetActorLocation();
		}
		const float Taken = Applied * (1.f - Health->DamageReduction);
		CombatFeedback->ReportPlayerHurt(Taken, Health->MaxHealth, DamageCauser ? LastDamageSource : GetActorLocation() + GetActorForwardVector() * 100.f);
		if (UMythCombatDirector* Director = UMythCombatDirector::Get(this))
		{
			Director->NotifyPlayerDamaged(Taken / FMath::Max(Health->MaxHealth, 1.f));
		}
	}
	return Applied;
}

void AMythCharacter::HandleDeath(UMythHealthComponent* HealthComponent, AController* Killer)
{
	if (bIsDead)
	{
		return;
	}
	bIsDead = true;
	UMythAudioSubsystem::Play2D(this, TEXT("HeroDeath"));
	Input_FireCompleted();
	EndSlide();
	GetCharacterMovement()->DisableMovement();
	for (AMythWeapon* Weapon : Weapons)
	{
		if (Weapon)
		{
			Weapon->OnUnequipped();
		}
	}
	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		Progression->RegisterDeath();
	}
	GetWorldTimerManager().SetTimer(RestartTimer, this, &AMythCharacter::RestartAfterDeath, 4.f, false);
}

void AMythCharacter::RestartAfterDeath()
{
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->RestartLevel();
	}
}

void AMythCharacter::UpdateMovementSpeed()
{
	const bool bForward = LastMoveInput.Y > 0.3f;
	const bool bCanSprint = bWantsSprint && bForward && !bIsCrouched && !bFireHeld;
	GetCharacterMovement()->MaxWalkSpeed = (bCanSprint ? SprintSpeed : WalkSpeed) * MoveSpeedScale;
}

void AMythCharacter::UpdateViewBob(float DeltaSeconds)
{
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	const float Speed = GetVelocity().Size2D();
	const float SpeedAlpha = FMath::Clamp(Speed / SprintSpeed, 0.f, 1.f);

	if (Move->IsMovingOnGround() && Speed > 50.f && !bSliding)
	{
		const float OldPhase = BobPhase;
		BobPhase += DeltaSeconds * (6.f + 6.f * SpeedAlpha);
		// A footfall at every low point of the bob.
		if (FMath::FloorToInt(BobPhase / PI) != FMath::FloorToInt(OldPhase / PI) && !bIsDead)
		{
			PlayFootstep(SpeedAlpha);
		}
	}
	else
	{
		BobPhase = FMath::FInterpTo(BobPhase, FMath::RoundToFloat(BobPhase / PI) * PI, DeltaSeconds, 6.f);
	}

	const float Amplitude = BobAmplitude * SpeedAlpha * BobScale;
	const FVector Bob(0.f, FMath::Cos(BobPhase * 0.5f) * Amplitude * 0.6f, FMath::Sin(BobPhase) * Amplitude);
	const float DeathDrop = bIsDead ? -BaseEyeHeight * 0.8f : 0.f;
	const float EyeHeight = bIsCrouched ? CrouchedEyeHeight : BaseEyeHeight;
	// CameraBaseLocation holds the smoothed eye position (crouch / death transitions).
	CameraBaseLocation.Z = FMath::FInterpTo(CameraBaseLocation.Z, EyeHeight + DeathDrop, DeltaSeconds, bIsDead ? 2.f : 12.f);
	FirstPersonCamera->SetRelativeLocation(CameraBaseLocation + Bob);

	// Weapon sway lags behind the view.
	const FRotator Control = GetControlRotation();
	const FRotator Delta = (Control - LastControlRotation).GetNormalized();
	LastControlRotation = Control;
	// Driven by turn rate (deg/s), not by the per-frame delta: the same sway at 40 and at 140 FPS.
	const float InvDelta = DeltaSeconds > KINDA_SMALL_NUMBER ? 1.f / DeltaSeconds : 0.f;
	const FRotator TargetSway(FMath::Clamp(-Delta.Pitch * InvDelta * 0.006f, -4.f, 4.f), FMath::Clamp(-Delta.Yaw * InvDelta * 0.006f, -5.f, 5.f), 0.f);
	WeaponSway = FMath::RInterpTo(WeaponSway, TargetSway, DeltaSeconds, 10.f);
	WeaponAnchor->SetRelativeRotation(WeaponSway);
	WeaponAnchor->SetRelativeLocation(WeaponAnchorBaseLocation + Bob * 0.6f + FVector(bSliding ? -4.f : 0.f, 0.f, bSliding ? -3.f : 0.f));
}

void AMythCharacter::PlayFootstep(float SpeedAlpha)
{
	// Grass fields and the grove sound soft; everything else is stone.
	bool bGrass = false;
	const AActor* Floor = GetCharacterMovement()->CurrentFloor.HitResult.GetActor();
	if (Floor && Floor->IsA<AMythGrassField>())
	{
		bGrass = true;
	}
	else if (const UMythExplorationSubsystem* Exploration = UMythExplorationSubsystem::Get(this))
	{
		bGrass = Exploration->GetCurrentRegionId() == FName(TEXT("Grove"));
	}
	const float Volume = (0.45f + 0.55f * SpeedAlpha) * (bIsCrouched ? 0.5f : 1.f);
	UMythAudioSubsystem::Play2D(this, bGrass ? TEXT("StepGrass") : TEXT("StepStone"), Volume);
}

void AMythCharacter::HandleCombatEventSound(EMythCombatEvent Event, const FVector& Location, float Magnitude)
{
	switch (Event)
	{
	case EMythCombatEvent::MeleeHit:     UMythAudioSubsystem::PlayAt(this, TEXT("MeleeHit"), Location); break;
	case EMythCombatEvent::MeleeWhiff:   UMythAudioSubsystem::Play2D(this, TEXT("MeleeWhiff")); break;
	case EMythCombatEvent::Finisher:     UMythAudioSubsystem::Play2D(this, TEXT("Finisher")); break;
	case EMythCombatEvent::PerfectDodge: UMythAudioSubsystem::Play2D(this, TEXT("PerfectDodge")); break;
	case EMythCombatEvent::PoiseBreak:   UMythAudioSubsystem::PlayAt(this, TEXT("PoiseBreak"), Location); break;
	case EMythCombatEvent::StreakUp:     UMythAudioSubsystem::Play2D(this, TEXT("StreakUp")); break;
	default: break;  // shots, hits, hurt and landings have their own sounds
	}
}

void AMythCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	if (FallSpeed > 900.f && !bIsDead)
	{
		CombatFeedback->ReportHeavyLanding(FallSpeed);
	}
	if (FallSpeed > 450.f && !bIsDead)
	{
		UMythAudioSubsystem::Play2D(this, TEXT("Land"), FMath::Clamp(FallSpeed / 1200.f, 0.4f, 1.f));
	}
	else
	{
		PlayFootstep(0.6f);
	}
	FallSpeed = 0.f;
}

void AMythCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (GetCharacterMovement()->IsFalling())
	{
		FallSpeed = FMath::Max(FallSpeed, -GetVelocity().Z);
	}
	if (!bIsDead)
	{
		UpdateMovementSpeed();
		UpdateDashCharges();
	}

	// Speed reads through the lens: wider while sprinting, wider still while sliding.
	float FovOffset = 0.f;
	if (!bIsDead)
	{
		if (bSliding)
		{
			FovOffset = 8.f;
		}
		else if (GetCharacterMovement()->IsMovingOnGround() && GetVelocity().Size2D() > WalkSpeed * MoveSpeedScale * 1.1f)
		{
			FovOffset = 5.f;
		}
	}
	CombatFeedback->SetSustainedFovOffset(FovOffset);
	UpdateViewBob(DeltaSeconds);
	UpdateHeroLook(DeltaSeconds);
}

void AMythCharacter::SetupHeroLook()
{
	const UMythAssetSettings& Assets = UMythAssetSettings::Get();

	// Full body (Quinn skeleton, own materials): invisible to the player's camera but
	// casts her shadow and shows in reflections, so Ksantha is present in the world.
	if (USkeletalMesh* BodyAsset = Assets.HeroBodyMesh.LoadSynchronous())
	{
		USkeletalMeshComponent* Body = GetMesh();
		Body->SetSkeletalMesh(BodyAsset);
		Body->SetRelativeLocation(FVector(0.f, 0.f, -GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()));
		Body->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
		CacheInitialMeshOffset(Body->GetRelativeLocation(), Body->GetRelativeRotation());
		if (UClass* AnimClass = Assets.HeroBodyAnimClass.LoadSynchronous())
		{
			Body->SetAnimationMode(EAnimationMode::AnimationBlueprint);
			Body->SetAnimInstanceClass(AnimClass);
		}
		Body->SetOwnerNoSee(true);
		Body->bCastHiddenShadow = true;
		Body->SetCastShadow(true);
		Body->SetVisibility(true);
		if (MythVisuals::HasCreatureMaster())
		{
			// Bronze-skinned: the Spark slowly turns her into something more than human.
			MythVisuals::Paint(Body, EMythSurface::HeroSkin, FLinearColor(0.52f, 0.36f, 0.26f));
		}
	}

	if (!Assets.bShowHeroHands)
	{
		if (Assets.bProceduralGauntlets)
		{
			BuildGauntlet(true);
			BuildGauntlet(false);
			LastSparkEnergy = SparkPower->GetEnergy();
		}
		return;
	}

	auto MakeHand = [this, &Assets](const TSoftObjectPtr<USkeletalMesh>& Asset, const FTransform& Placement, const TCHAR* Name) -> USkeletalMeshComponent*
	{
		USkeletalMesh* HandAsset = Asset.LoadSynchronous();
		if (!HandAsset)
		{
			return nullptr;
		}
		USkeletalMeshComponent* Hand = NewObject<USkeletalMeshComponent>(this, Name);
		Hand->SetSkeletalMesh(HandAsset);
		Hand->SetupAttachment(WeaponAnchor);
		Hand->SetRelativeTransform(Placement);
		Hand->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Hand->SetCastShadow(false);
		Hand->SetOnlyOwnerSee(true);
		Hand->bSelfShadowOnly = true;
		Hand->RegisterComponent();
		AddInstanceComponent(Hand);
		if (MythVisuals::HasCreatureMaster())
		{
			MythVisuals::Paint(Hand, EMythSurface::HeroSkin, FLinearColor(0.52f, 0.36f, 0.26f));
		}

		// Bronze bracer with glowing Spark lines on the forearm: a diegetic gauge.
		auto AddBracerPart = [this, Hand, &Assets](UStaticMesh* InMesh, const FVector& Offset, const FVector& Scale, EMythSurface Surface, const FLinearColor& Color)
		{
			UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
			Part->SetStaticMesh(InMesh);
			Part->SetupAttachment(Hand);
			Part->SetRelativeTransform(FTransform(Assets.BracerRotation, Assets.BracerOffset + Offset, Scale));
			Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Part->SetCastShadow(false);
			Part->SetOnlyOwnerSee(true);
			Part->RegisterComponent();
			AddInstanceComponent(Part);
			return MythVisuals::Paint(Part, Surface, Color);
		};
		AddBracerPart(MythVisuals::Cylinder(), FVector::ZeroVector, FVector(0.085f, 0.085f, 0.16f), EMythSurface::HeroArmor, MythPalette::Bronze);
		for (int32 Ring = 0; Ring < 3; ++Ring)
		{
			if (UMaterialInstanceDynamic* Glow = AddBracerPart(MythVisuals::Cylinder(), FVector(-5.f + Ring * 5.f, 0.f, 0.f), FVector(0.088f, 0.088f, 0.008f), EMythSurface::Glow, MythPalette::DivineGold * 3.f))
			{
				BracerGlowMaterials.Add(Glow);
			}
		}
		return Hand;
	};

	HandRight = MakeHand(Assets.HeroHandRight, Assets.HeroHandRightTransform, TEXT("HandRight"));
	HandLeft = MakeHand(Assets.HeroHandLeft, Assets.HeroHandLeftTransform, TEXT("HandLeft"));
	LastSparkEnergy = SparkPower->GetEnergy();
}

UStaticMeshComponent* AMythCharacter::AddHandPart(USceneComponent* Parent, UStaticMesh* InMesh, const FVector& Center, const FVector& SizeCm, const FRotator& Rotation, int32 Look)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
	Part->SetStaticMesh(InMesh);
	Part->SetupAttachment(Parent);
	Part->SetRelativeTransform(FTransform(Rotation, Center, SizeCm / 100.f));
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetCastShadow(false);
	Part->SetOnlyOwnerSee(true);
	Part->RegisterComponent();
	AddInstanceComponent(Part);
	switch (Look)
	{
	case 0: // dark oiled leather
		MythVisuals::Paint(Part, EMythSurface::Leather, FLinearColor(0.11f, 0.065f, 0.04f));
		break;
	case 1: // bronze armor with Spark engraving
		MythVisuals::Paint(Part, EMythSurface::HeroArmor, MythPalette::Bronze);
		break;
	case 2: // skin of the forearm
		MythVisuals::Paint(Part, EMythSurface::HeroSkin, FLinearColor(0.52f, 0.36f, 0.26f));
		break;
	default: // glowing Spark ring
		if (UMaterialInstanceDynamic* Glow = MythVisuals::Paint(Part, EMythSurface::Glow, MythPalette::DivineGold * 3.f))
		{
			BracerGlowMaterials.Add(Glow);
		}
		break;
	}
	return Part;
}

void AMythCharacter::BuildGauntlet(bool bRightHand)
{
	// Frame of the weapon anchor: X along the weapon, Y to the right, Z up.
	// Weapon bodies are centred on the anchor, about 9 cm wide and 11 cm tall.
	UStaticMesh* Cube = MythVisuals::Cube();
	UStaticMesh* Cylinder = MythVisuals::Cylinder();
	UStaticMesh* Sphere = MythVisuals::Sphere();
	enum { Leather = 0, Bronze = 1, Skin = 2, Glow = 3 };

	FVector Wrist;
	FVector Forearm;
	if (bRightHand)
	{
		// Right hand around the grip: palm on the left side (the face the camera sees), fingers wrapped under
		// the weapon and up its right side, thumb resting on top.
		const FVector G(-8.f, 0.f, 0.f);
		AddHandPart(WeaponAnchor, Cube, G + FVector(0.f, -6.2f, -1.5f), FVector(9.5f, 3.4f, 9.f), FRotator::ZeroRotator, Leather);
		AddHandPart(WeaponAnchor, Cube, G + FVector(0.5f, -7.6f, 1.f), FVector(8.f, 1.2f, 5.f), FRotator::ZeroRotator, Bronze); // back plate
		for (int32 Finger = 0; Finger < 4; ++Finger)
		{
			const float X = -3.3f + Finger * 2.25f;
			AddHandPart(WeaponAnchor, Cube, G + FVector(X, -1.2f, -7.f), FVector(2.1f, 10.f, 2.6f), FRotator::ZeroRotator, Leather);
			AddHandPart(WeaponAnchor, Cube, G + FVector(X, 5.6f, -3.6f), FVector(2.1f, 2.4f, 5.2f), FRotator(0.f, 0.f, 8.f), Leather);
			AddHandPart(WeaponAnchor, Sphere, G + FVector(X, -6.8f, -6.4f), FVector(2.6f, 2.6f, 2.6f), FRotator::ZeroRotator, Bronze); // knuckle studs
		}
		AddHandPart(WeaponAnchor, Cube, G + FVector(4.5f, 2.f, 6.2f), FVector(7.f, 2.4f, 2.4f), FRotator(0.f, 18.f, 0.f), Leather); // thumb
		Wrist = G + FVector(-4.f, -6.f, -3.f);
		Forearm = FVector(-0.6f, 0.6f, -0.55f).GetSafeNormal();  // out to the lower-right corner
	}
	else
	{
		// Left hand cradling the front from below: palm under the weapon,
		// fingers up the right side, thumb along the left.
		const FVector G(13.f, 0.f, 0.f);
		AddHandPart(WeaponAnchor, Cube, G + FVector(0.f, 0.f, -7.6f), FVector(10.f, 8.5f, 3.2f), FRotator::ZeroRotator, Leather);
		AddHandPart(WeaponAnchor, Cube, G + FVector(0.f, -0.5f, -9.6f), FVector(8.f, 7.f, 1.2f), FRotator::ZeroRotator, Bronze);
		for (int32 Finger = 0; Finger < 4; ++Finger)
		{
			const float X = -3.3f + Finger * 2.25f;
			AddHandPart(WeaponAnchor, Cube, G + FVector(X, 5.7f, -3.f), FVector(2.1f, 2.4f, 7.f), FRotator(0.f, 0.f, 10.f), Leather);
		}
		AddHandPart(WeaponAnchor, Cube, G + FVector(2.f, -5.8f, -3.5f), FVector(7.f, 2.4f, 2.4f), FRotator(0.f, 12.f, 20.f), Leather);
		Wrist = G + FVector(-3.f, -2.f, -9.5f);
		Forearm = FVector(-1.f, -0.45f, -0.35f).GetSafeNormal();  // shallow, so the bracer shows bottom-left
	}

	// Forearm with the bronze bracer: three Spark rings light up as the Spark refills.
	const FRotator Along = FRotationMatrix::MakeFromZ(Forearm).Rotator();
	const float Length = bRightHand ? 38.f : 46.f;
	AddHandPart(WeaponAnchor, Cylinder, Wrist + Forearm * (Length * 0.5f), FVector(8.5f, 8.5f, Length), Along, Skin);
	AddHandPart(WeaponAnchor, Cylinder, Wrist + Forearm * 1.5f, FVector(8.f, 8.f, 4.f), Along, Leather); // cuff
	AddHandPart(WeaponAnchor, Cylinder, Wrist + Forearm * 11.f, FVector(10.f, 10.f, 15.f), Along, Bronze);
	AddHandPart(WeaponAnchor, Cube, Wrist + Forearm * 11.f + FVector(0.f, bRightHand ? 4.6f : -4.6f, 1.f), FVector(9.f, 1.2f, 4.f), Along, Bronze); // ridge
	for (int32 Ring = 0; Ring < 3; ++Ring)
	{
		AddHandPart(WeaponAnchor, Cylinder, Wrist + Forearm * (5.5f + Ring * 5.5f), FVector(10.4f, 10.4f, 0.9f), Along, Glow);
	}
}

void AMythCharacter::UpdateHeroLook(float DeltaSeconds)
{
	if (BracerGlowMaterials.Num() == 0)
	{
		return;
	}
	// A sharp drop in energy means a power was used: flare the bracers.
	const float Energy = SparkPower->GetEnergy();
	if (Energy < LastSparkEnergy - 5.f)
	{
		SparkFlash = 1.f;
	}
	LastSparkEnergy = Energy;
	SparkFlash = FMath::Max(0.f, SparkFlash - DeltaSeconds * 2.5f);

	const float Time = GetWorld()->GetTimeSeconds();
	const float Fraction = SparkPower->GetEnergyFraction();
	const float HealthFraction = Health->GetHealthFraction();
	const float Danger = bIsDead ? 0.f : FMath::Clamp((0.35f - HealthFraction) / 0.35f, 0.f, 1.f);
	const float Pulse = 0.5f + 0.5f * FMath::Sin(Time * (2.f + 8.f * Danger));

	FLinearColor Color = FMath::Lerp(MythPalette::DivineGold, FLinearColor(1.f, 0.08f, 0.03f), Danger * Pulse);
	const float Strength = bIsDead ? 0.f : (0.4f + 3.f * Fraction + 8.f * SparkFlash) * (0.85f + 0.15f * Pulse);
	for (int32 Index = 0; Index < BracerGlowMaterials.Num(); ++Index)
	{
		// Rings light up one by one as the Spark refills (three rings per bracer).
		const float RingThreshold = (Index % 3) / 3.f;
		const float RingOn = FMath::Clamp((Fraction - RingThreshold) * 3.f, 0.15f, 1.f);
		if (UMaterialInstanceDynamic* MID = BracerGlowMaterials[Index])
		{
			MID->SetVectorParameterValue(TEXT("Color"), Color * Strength * RingOn);
		}
	}
}

#undef LOCTEXT_NAMESPACE
