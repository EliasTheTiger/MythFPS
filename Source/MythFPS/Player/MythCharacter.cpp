#include "Player/MythCharacter.h"
#include "Player/MythInputConfig.h"
#include "Player/MythInteractionComponent.h"
#include "Combat/MythHealthComponent.h"
#include "Combat/MythSparkPowerComponent.h"
#include "Combat/MythWeapon.h"
#include "Combat/MythWeapon_Sling.h"
#include "Combat/MythWeapon_Gastraphetes.h"
#include "Core/MythTypes.h"
#include "Core/MythVisuals.h"
#include "Progression/MythProgressionSubsystem.h"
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
	WeaponAnchor->SetRelativeLocation(FVector(32.f, 15.f, -16.f));

	Health = CreateDefaultSubobject<UMythHealthComponent>(TEXT("Health"));
	Health->MaxHealth = BaseMaxHealth;
	Health->bRegenerates = true;
	Health->RegenDelay = 4.f;
	Health->RegenPerSecond = 12.f;
	Health->RegenCapFraction = 0.6f;

	SparkPower = CreateDefaultSubobject<UMythSparkPowerComponent>(TEXT("SparkPower"));
	Interaction = CreateDefaultSubobject<UMythInteractionComponent>(TEXT("Interaction"));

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
}

void AMythCharacter::BeginPlay()
{
	Super::BeginPlay();

	CameraBaseLocation = FirstPersonCamera->GetRelativeLocation();
	WeaponAnchorBaseLocation = WeaponAnchor->GetRelativeLocation();
	DefaultGroundFriction = GetCharacterMovement()->GroundFriction;
	DefaultBrakingDeceleration = GetCharacterMovement()->BrakingDecelerationWalking;

	Health->OnDeath.AddDynamic(this, &AMythCharacter::HandleDeath);

	SpawnWeapons();

	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		Progression->OnProgressionChanged.AddDynamic(this, &AMythCharacter::ApplyProgression);
	}
	ApplyProgression();
	Health->Heal(Health->MaxHealth);
}

void AMythCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		Progression->OnProgressionChanged.RemoveDynamic(this, &AMythCharacter::ApplyProgression);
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
	for (AMythWeapon* Weapon : Weapons)
	{
		if (Cast<AMythWeapon_Sling>(Weapon))
		{
			Weapon->SetUpgradeLevel(Progression->GetUpgradeLevel(EMythUpgrade::SlingForge));
		}
		else if (Cast<AMythWeapon_Gastraphetes>(Weapon))
		{
			Weapon->SetUpgradeLevel(Progression->GetUpgradeLevel(EMythUpgrade::CrossbowForge));
		}
	}
	SparkPower->SetForgeHeatLevel(Progression->GetUpgradeLevel(EMythUpgrade::ForgeHeat));

	const float NewMax = BaseMaxHealth + VitalityHealthPerLevel * Progression->GetUpgradeLevel(EMythUpgrade::Vitality);
	if (!FMath::IsNearlyEqual(NewMax, Health->MaxHealth))
	{
		Health->SetMaxHealth(NewMax, true);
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
		InputConfig = UMythInputConfig::CreateDefault(this);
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
	Input->BindAction(Config->NextWeapon, ETriggerEvent::Triggered, this, &AMythCharacter::Input_NextWeapon);
	Input->BindAction(Config->ToggleUpgrades, ETriggerEvent::Started, this, &AMythCharacter::Input_ToggleUpgrades);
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

float AMythCharacter::GetDashReadiness() const
{
	return FMath::Clamp((GetWorld()->GetTimeSeconds() - LastDashTime) / DashCooldown, 0.f, 1.f);
}

void AMythCharacter::Input_Dash()
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (bIsDead || Now - LastDashTime < DashCooldown)
	{
		return;
	}
	LastDashTime = Now;

	FVector Direction = GetActorForwardVector() * LastMoveInput.Y + GetActorRightVector() * LastMoveInput.X;
	if (Direction.IsNearlyZero())
	{
		Direction = GetActorForwardVector();
	}
	Direction = Direction.GetSafeNormal2D();
	const float Lift = GetCharacterMovement()->IsMovingOnGround() ? 180.f : 60.f;
	LaunchCharacter(Direction * DashStrength + FVector(0.f, 0.f, Lift), true, true);
	UAISense_Hearing::ReportNoiseEvent(GetWorld(), GetActorLocation(), 0.4f, this, 900.f);
}

void AMythCharacter::Input_FireStarted()
{
	bFireHeld = true;
	if (bIsDead || bUpgradeMenuOpen)
	{
		return;
	}
	bWantsSprint = false;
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
	if (bIsDead || bUpgradeMenuOpen)
	{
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
	if (!bIsDead && !bUpgradeMenuOpen)
	{
		Interaction->TryInteract();
	}
}

void AMythCharacter::Input_Power()
{
	if (!bIsDead && !bUpgradeMenuOpen)
	{
		SparkPower->TryForgeHeat();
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

void AMythCharacter::Input_ToggleUpgrades()
{
	if (bIsDead)
	{
		return;
	}
	bUpgradeMenuOpen = !bUpgradeMenuOpen;
	if (bUpgradeMenuOpen)
	{
		Input_FireCompleted();
	}
}

void AMythCharacter::HandleSlot(int32 SlotIndex)
{
	if (bIsDead)
	{
		return;
	}
	if (bUpgradeMenuOpen)
	{
		if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
		{
			if (SlotIndex >= 0 && SlotIndex < static_cast<int32>(EMythUpgrade::Count))
			{
				Progression->TryPurchase(static_cast<EMythUpgrade>(SlotIndex));
			}
		}
		return;
	}
	EquipWeapon(SlotIndex);
}

// ---------------------------------------------------------------------------
// Feedback & state
// ---------------------------------------------------------------------------

void AMythCharacter::NotifyDamageDealt(bool bWeakPoint, bool bKilled)
{
	LastHitMarkerTime = GetWorld()->GetTimeSeconds();
	bLastHitWeak = bWeakPoint;
	bLastHitKill = bKilled;
}

void AMythCharacter::AddRecoil(float PitchDegrees, float YawDegrees)
{
	if (AController* PC = GetController())
	{
		FRotator Rotation = PC->GetControlRotation();
		Rotation.Pitch += PitchDegrees;
		Rotation.Yaw += YawDegrees;
		PC->SetControlRotation(Rotation);
	}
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
	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (Applied > 0.f && EventInstigator != GetController())
	{
		LastDamageTakenTime = GetWorld()->GetTimeSeconds();
		if (DamageCauser)
		{
			const APawn* Attacker = EventInstigator ? EventInstigator->GetPawn() : nullptr;
			LastDamageSource = Attacker ? Attacker->GetActorLocation() : DamageCauser->GetActorLocation();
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
	bUpgradeMenuOpen = false;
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
		Progression->SaveToDisk();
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
	GetCharacterMovement()->MaxWalkSpeed = bCanSprint ? SprintSpeed : WalkSpeed;
}

void AMythCharacter::UpdateViewBob(float DeltaSeconds)
{
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	const float Speed = GetVelocity().Size2D();
	const float SpeedAlpha = FMath::Clamp(Speed / SprintSpeed, 0.f, 1.f);

	if (Move->IsMovingOnGround() && Speed > 50.f && !bSliding)
	{
		BobPhase += DeltaSeconds * (6.f + 6.f * SpeedAlpha);
	}
	else
	{
		BobPhase = FMath::FInterpTo(BobPhase, FMath::RoundToFloat(BobPhase / PI) * PI, DeltaSeconds, 6.f);
	}

	const float Amplitude = BobAmplitude * SpeedAlpha;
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
	const FRotator TargetSway(FMath::Clamp(-Delta.Pitch * 0.6f, -4.f, 4.f), FMath::Clamp(-Delta.Yaw * 0.6f, -5.f, 5.f), 0.f);
	WeaponSway = FMath::RInterpTo(WeaponSway, TargetSway, DeltaSeconds, 10.f);
	WeaponAnchor->SetRelativeRotation(WeaponSway);
	WeaponAnchor->SetRelativeLocation(WeaponAnchorBaseLocation + Bob * 0.6f + FVector(bSliding ? -4.f : 0.f, 0.f, bSliding ? -3.f : 0.f));
}

void AMythCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bIsDead)
	{
		UpdateMovementSpeed();
	}
	UpdateViewBob(DeltaSeconds);
}

#undef LOCTEXT_NAMESPACE
