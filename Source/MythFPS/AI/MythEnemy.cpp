#include "AI/MythEnemy.h"
#include "AI/MythEnemyAIController.h"
#include "AI/MythCombatDirector.h"
#include "Combat/MythHealthComponent.h"
#include "Combat/MythCombatStatics.h"
#include "Combat/MythDamageTypes.h"
#include "Combat/MythProjectile.h"
#include "Core/MythFx.h"
#include "Core/MythGameMode.h"
#include "Core/MythVisuals.h"
#include "World/MythFireSubsystem.h"
#include "Player/MythCharacter.h"
#include "Progression/MythProgressionSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/MythAssetSettings.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimMontage.h"
#include "AnimationRuntime.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Core/MythAudio.h"

#define LOCTEXT_NAMESPACE "MythEnemy"

namespace
{
	void SetupHitboxMesh(UStaticMeshComponent* Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Mesh->SetCollisionObjectType(ECC_WorldDynamic);
		Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
		Mesh->SetCollisionResponseToChannel(ECC_MythWeapon, ECR_Block);
		Mesh->SetCollisionResponseToChannel(ECC_MythProjectile, ECR_Block);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->CanCharacterStepUpOn = ECB_No;
	}
}

AMythEnemy::AMythEnemy()
{
	PrimaryActorTick.bCanEverTick = true;

	UCapsuleComponent* Capsule = GetCapsuleComponent();
	Capsule->InitCapsuleSize(40.f, 92.f);
	// Shots and bolts hit the body meshes (and weak points), not the capsule.
	Capsule->SetCollisionResponseToChannel(ECC_MythWeapon, ECR_Ignore);
	Capsule->SetCollisionResponseToChannel(ECC_MythProjectile, ECR_Ignore);

	GetMesh()->SetVisibility(false);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BodyMesh"));
	BodyMesh->SetupAttachment(Capsule);
	SetupHitboxMesh(BodyMesh);

	HeadMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeadMesh"));
	HeadMesh->SetupAttachment(Capsule);
	SetupHitboxMesh(HeadMesh);

	WeakPoint = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WeakPoint"));
	WeakPoint->SetupAttachment(Capsule);
	SetupHitboxMesh(WeakPoint);
	WeakPoint->ComponentTags.Add(MythTags::WeakPoint);
	WeakPoint->SetCastShadow(false);

	WeakPointGlow = CreateDefaultSubobject<UPointLightComponent>(TEXT("WeakPointGlow"));
	WeakPointGlow->SetupAttachment(WeakPoint);
	WeakPointGlow->SetIntensity(2500.f);
	WeakPointGlow->SetAttenuationRadius(220.f);
	WeakPointGlow->SetCastShadows(false);
	WeakPointGlow->SetLightColor(MythPalette::Ichor);

	Health = CreateDefaultSubobject<UMythHealthComponent>(TEXT("Health"));

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = true;
	Move->bUseControllerDesiredRotation = false;
	Move->RotationRate = FRotator(0.f, 540.f, 0.f);
	Move->bUseRVOAvoidance = true;
	Move->AvoidanceConsiderationRadius = 350.f;
	Move->MaxAcceleration = 2400.f;
	bUseControllerRotationYaw = false;

	AIControllerClass = AMythEnemyAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
}

void AMythEnemy::PostInitializeComponents()
{
	// Stats must be ready before the AI controller possesses us (it reads senses).
	ApplyRoleDefaults();
	Super::PostInitializeComponents();
}

void AMythEnemy::BeginPlay()
{
	Super::BeginPlay();
	Health->OnDeath.AddDynamic(this, &AMythEnemy::HandleDeath);

	bSkeletal = SetupSkeletalBody();
	if (bSkeletal)
	{
		BuildRoleLook();
	}

	if (AMythGameMode* GameMode = GetWorld()->GetAuthGameMode<AMythGameMode>())
	{
		GameMode->RegisterEnemy(this);
	}
}

void AMythEnemy::ApplyRoleDefaults()
{
	UStaticMesh* Cube = MythVisuals::Cube();
	UStaticMesh* Sphere = MythVisuals::Sphere();
	UStaticMesh* Cylinder = MythVisuals::Cylinder();
	UStaticMesh* Cone = MythVisuals::Cone();

	FLinearColor BodyColor = MythPalette::Flesh;
	switch (EnemyRole)
	{
	default: // other archetypes are subclasses with their own ApplyRoleDefaults
	case EMythEnemyRole::Chaser:
		GetCapsuleComponent()->SetCapsuleSize(38.f, 88.f);
		Health->MaxHealth = 70.f;
		MoveSpeed = 560.f; AttackRange = 170.f; AttackDamage = 14.f; AttackWindup = 0.45f; AttackRecovery = 0.5f; AttackCooldown = 1.0f;
		SightRadius = 2600.f; HearingRange = 3000.f; bExplodesOnDeath = true; ExperienceReward = 25; IchorReward = 10;
		BodyMesh->SetStaticMesh(Cylinder);
		BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, -10.f));
		BodyMesh->SetRelativeRotation(FRotator(-12.f, 0.f, 0.f)); // hunched
		BodyMesh->SetRelativeScale3D(FVector(0.6f, 0.6f, 1.45f));
		HeadMesh->SetStaticMesh(Sphere);
		HeadMesh->SetRelativeLocation(FVector(18.f, 0.f, 70.f));
		HeadMesh->SetRelativeScale3D(FVector(0.42f));
		WeakPoint->SetStaticMesh(Sphere);
		WeakPoint->SetRelativeLocation(FVector(30.f, 0.f, 20.f)); // ichor node in the chest
		WeakPoint->SetRelativeScale3D(FVector(0.26f));
		BodyColor = MythPalette::Flesh;
		HeadColor = MythPalette::Rust;
		break;

	case EMythEnemyRole::Shooter:
		GetCapsuleComponent()->SetCapsuleSize(42.f, 96.f);
		Health->MaxHealth = 95.f;
		Health->DamageReduction = 0.15f;
		MoveSpeed = 380.f; AttackRange = 2400.f; PreferredDistance = 1300.f; AttackDamage = 11.f; AttackWindup = 0.65f; AttackRecovery = 0.4f; AttackCooldown = 1.6f;
		ProjectileSpeed = 2700.f; SightRadius = 3200.f; HearingRange = 2500.f; ExperienceReward = 35; IchorReward = 18;
		BodyMesh->SetStaticMesh(Cube);
		BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, -5.f));
		BodyMesh->SetRelativeScale3D(FVector(0.6f, 0.75f, 1.55f));
		HeadMesh->SetStaticMesh(Cylinder);
		HeadMesh->SetRelativeLocation(FVector(0.f, 0.f, 88.f));
		HeadMesh->SetRelativeScale3D(FVector(0.45f, 0.45f, 0.35f));
		WeakPoint->SetStaticMesh(Sphere);
		WeakPoint->SetRelativeLocation(FVector(22.f, 0.f, 90.f)); // glowing lens
		WeakPoint->SetRelativeScale3D(FVector(0.2f));
		BodyColor = MythPalette::Bronze;
		HeadColor = MythPalette::Bronze * 0.7f;
		break;

	case EMythEnemyRole::Tank:
		GetCapsuleComponent()->SetCapsuleSize(60.f, 115.f);
		Health->MaxHealth = 340.f;
		Health->DamageReduction = 0.4f;
		MoveSpeed = 300.f; AttackRange = 230.f; AttackDamage = 32.f; AttackWindup = 0.9f; AttackRecovery = 0.9f; AttackCooldown = 1.8f;
		Knockback = 950.f; SightRadius = 700.f; HearingRange = 4500.f; WeakPointBonus = 2.f; ExperienceReward = 90; IchorReward = 45;
		BodyMesh->SetStaticMesh(Cube);
		BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, 0.f));
		BodyMesh->SetRelativeScale3D(FVector(1.0f, 1.15f, 2.0f));
		HeadMesh->SetStaticMesh(Cone);
		HeadMesh->SetRelativeLocation(FVector(20.f, 0.f, 110.f)); // eyeless horned crown
		HeadMesh->SetRelativeScale3D(FVector(0.7f, 0.7f, 0.6f));
		WeakPoint->SetStaticMesh(Sphere);
		WeakPoint->SetRelativeLocation(FVector(-58.f, 0.f, 40.f)); // on its back: flank it
		WeakPoint->SetRelativeScale3D(FVector(0.32f));
		BodyColor = MythPalette::Basalt;
		HeadColor = MythPalette::Basalt * 1.5f;
		break;
	}

	FinishRoleDefaults(BodyColor);
}

void AMythEnemy::FinishRoleDefaults(const FLinearColor& BodyColor)
{
	GetCharacterMovement()->MaxWalkSpeed = MoveSpeed;
	if (!GetWorld() || !GetWorld()->IsGameWorld())
	{
		return;
	}
	MythVisuals::Tint(BodyMesh, BodyColor);
	HeadMaterial = MythVisuals::Tint(HeadMesh, HeadColor);
	MythVisuals::Tint(WeakPoint, MythPalette::Ichor * 5.f);
}

void AMythEnemy::ApplySkin(EMythSurface Skin, const FLinearColor& SkinColor, const FLinearColor& InRimColor)
{
	RimColor = InRimColor;
	if (bSkeletal && MythVisuals::HasCreatureMaster())
	{
		SkinMaterial = MythVisuals::Paint(GetMesh(), Skin, SkinColor);
		if (SkinMaterial)
		{
			SkinMaterial->SetVectorParameterValue(TEXT("RimColor"), RimColor);
			SkinMaterial->SetScalarParameterValue(TEXT("Dissolve"), 0.f);
		}
	}
}

FText AMythEnemy::GetDisplayName() const
{
	switch (EnemyRole)
	{
	case EMythEnemyRole::Shooter: return LOCTEXT("Shooter", "Часовой Гильдии");
	case EMythEnemyRole::Tank: return LOCTEXT("Tank", "Слепой страж");
	default: return LOCTEXT("Chaser", "Изъеденный рабочий");
	}
}

bool AMythEnemy::IsDead() const
{
	return Health && Health->IsDead();
}

bool AMythEnemy::IsStaggered() const
{
	return GetWorld()->GetTimeSeconds() < StaggerUntil;
}

bool AMythEnemy::CanStartAttack() const
{
	return !IsDead() && !bAttacking && !IsStaggered() && GetWorld()->GetTimeSeconds() - LastAttackEndTime >= AttackCooldown;
}

FVector AMythEnemy::GetHeadLocation() const
{
	return HeadMesh->GetComponentLocation();
}

void AMythEnemy::BeginAttack(AActor* Target)
{
	if (!CanStartAttack() || !Target)
	{
		return;
	}
	bAttacking = true;
	AttackTarget = Target;
	AttackStartTime = GetWorld()->GetTimeSeconds();
	GetCharacterMovement()->StopMovementImmediately();
	GetWorldTimerManager().SetTimer(AttackTimer, this, &AMythEnemy::ExecuteAttack, AttackWindup, false);
	PlayVoice(TEXT("Attack"), IsBoss() ? 1.f : 0.6f);

	if (bSkeletal)
	{
		const UMythAssetSettings& Assets = UMythAssetSettings::Get();
		UAnimSequence* Anim = nullptr;
		if (MythRoles::IsRanged(EnemyRole))
		{
			Anim = Assets.RangedAttackAnim.LoadSynchronous();
		}
		else if (Assets.MeleeAttackAnims.Num() > 0)
		{
			Anim = Assets.MeleeAttackAnims[FMath::RandRange(0, Assets.MeleeAttackAnims.Num() - 1)].LoadSynchronous();
		}
		PlayBodyAnim(Anim, AttackWindup + AttackRecovery);
	}
}

void AMythEnemy::ExecuteAttack()
{
	AActor* Target = AttackTarget.Get();
	if (IsDead() || !Target)
	{
		FinishAttack();
		return;
	}

	AController* MyController = GetController();
	const FVector ToTarget = Target->GetActorLocation() - GetActorLocation();

	if (EnemyRole == EMythEnemyRole::Shooter)
	{
		// Lead the target a little.
		const FVector Muzzle = WeakPoint->GetComponentLocation() + GetActorForwardVector() * 30.f;
		const float Time = FVector::Dist(Muzzle, Target->GetActorLocation()) / ProjectileSpeed;
		const FVector Aim = Target->GetActorLocation() + Target->GetVelocity() * Time * 0.5f + FVector(0.f, 0.f, 20.f);
		const FVector Direction = (Aim - Muzzle).GetSafeNormal();
		UMythAudioSubsystem::PlayAt(this, TEXT("OrbCast"), Muzzle, 0.8f, 1.2f);

		FActorSpawnParameters Params;
		Params.Owner = this;
		Params.Instigator = this;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AMythProjectile* Shot = GetWorld()->SpawnActor<AMythProjectile>(AMythProjectile::StaticClass(), FTransform(Direction.Rotation(), Muzzle), Params))
		{
			Shot->Damage = AttackDamage;
			Shot->WeakPointMultiplier = 1.f;
			Shot->Impulse = 0.f;
			Shot->SetVisual(MythPalette::Ember, FVector(0.25f, 0.12f, 0.12f));
			Shot->Launch(Direction, ProjectileSpeed, 0.f);
		}
		AMythBurst::Spawn(GetWorld(), Muzzle, MythPalette::Ember, 14.f, 0.1f, 4000.f);
	}
	else
	{
		if (EnemyRole == EMythEnemyRole::Chaser)
		{
			LaunchCharacter(ToTarget.GetSafeNormal2D() * 650.f, true, false);
		}
		// Melee swing: hit the target if it is still close and in front.
		const float Distance = ToTarget.Size2D();
		const float Facing = FVector::DotProduct(GetActorForwardVector(), ToTarget.GetSafeNormal2D());
		if (Distance <= AttackRange + 60.f && Facing > 0.2f)
		{
			UGameplayStatics::ApplyDamage(Target, AttackDamage, MyController, this, UMythDamageType_Physical::StaticClass());
			if (Knockback > 0.f)
			{
				if (ACharacter* Victim = Cast<ACharacter>(Target))
				{
					Victim->LaunchCharacter(ToTarget.GetSafeNormal2D() * Knockback + FVector(0.f, 0.f, 350.f), true, true);
				}
			}
			AMythBurst::Spawn(GetWorld(), GetActorLocation() + ToTarget.GetSafeNormal() * AttackRange * 0.6f, MythPalette::Rust, 30.f, 0.15f, 3000.f);
		}
	}

	GetWorldTimerManager().SetTimer(AttackTimer, this, &AMythEnemy::FinishAttack, AttackRecovery, false);
}

void AMythEnemy::FinishAttack()
{
	const bool bWasAttacking = bAttacking;
	bAttacking = false;
	AttackTarget = nullptr;
	LastAttackEndTime = GetWorld()->GetTimeSeconds();
	GetWorldTimerManager().ClearTimer(AttackTimer);
	if (bWasAttacking)
	{
		if (UMythCombatDirector* Director = UMythCombatDirector::Get(this))
		{
			Director->ReleaseAttackToken(this);
		}
	}
}

void AMythEnemy::InterruptAttack()
{
	if (bAttacking)
	{
		FinishAttack();
	}
}

void AMythEnemy::Stagger(float Duration)
{
	StaggerUntil = GetWorld()->GetTimeSeconds() + Duration;
	InterruptAttack();
	GetCharacterMovement()->StopMovementImmediately();
	if (bSkeletal)
	{
		const TArray<TSoftObjectPtr<UAnimSequence>>& Reacts = UMythAssetSettings::Get().HitReactAnims;
		if (Reacts.Num() > 0)
		{
			PlayBodyAnim(Reacts[FMath::RandRange(0, Reacts.Num() - 1)].LoadSynchronous(), FMath::Max(Duration * 1.6f, 0.5f));
		}
		else if (UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance())
		{
			AnimInstance->StopSlotAnimation(0.1f, UMythAssetSettings::Get().MontageSlot);
		}
	}
}

float AMythEnemy::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (IsDead())
	{
		return 0.f;
	}
	// Enemies don't hurt each other with direct hits (explosions still do).
	if (EventInstigator && EventInstigator->GetPawn() != this && Cast<AMythEnemy>(EventInstigator->GetPawn())
		&& !(DamageEvent.DamageTypeClass && DamageEvent.DamageTypeClass->IsChildOf(UMythDamageType_Explosive::StaticClass())))
	{
		return 0.f;
	}

	bool bWeakPointHit = false;
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& PointEvent = static_cast<const FPointDamageEvent&>(DamageEvent);
		bWeakPointHit = PointEvent.HitInfo.GetComponent() == WeakPoint;
	}
	const float Scaled = DamageAmount * (bWeakPointHit ? WeakPointBonus : 1.f);
	const float Applied = Super::TakeDamage(Scaled, DamageEvent, EventInstigator, DamageCauser);

	if (Applied > 0.f && !IsDead())
	{
		PlayVoice(TEXT("Pain"), IsBoss() ? 0.35f : 0.6f);
		// Weak point hits and heavy blows stagger and cancel the telegraphed attack.
		if (bWeakPointHit || Applied >= Health->MaxHealth * 0.3f)
		{
			Stagger(bWeakPointHit ? 0.5f : 0.35f);
		}
		if (AMythEnemyAIController* AI = Cast<AMythEnemyAIController>(GetController()))
		{
			AI->NotifyDamaged(EventInstigator ? EventInstigator->GetPawn() : nullptr);
		}
	}
	return Applied;
}

void AMythEnemy::HandleDeath(UMythHealthComponent* HealthComponent, AController* Killer)
{
	InterruptAttack();
	PlayVoice(TEXT("Death"));

	if (AMythEnemyAIController* AI = Cast<AMythEnemyAIController>(GetController()))
	{
		AI->HandlePawnDeath();
	}
	DetachFromControllerPendingDestroy();

	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetCharacterMovement()->DisableMovement();
	GetCharacterMovement()->StopMovementImmediately();
	WeakPointGlow->SetIntensity(0.f);
	WeakPoint->SetVisibility(false);
	WeakPoint->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	const FVector Impulse = (GetActorLocation() - (Killer && Killer->GetPawn() ? Killer->GetPawn()->GetActorLocation() : GetActorLocation() - GetActorForwardVector())).GetSafeNormal() * 300.f;
	DeathTime = GetWorld()->GetTimeSeconds();
	if (bSkeletal)
	{
		// Full ragdoll on the mannequin physics asset; the armor stays bolted to the bones.
		for (UStaticMeshComponent* Part : { BodyMesh.Get(), HeadMesh.Get() })
		{
			Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		USkeletalMeshComponent* Body = GetMesh();
		if (UAnimInstance* AnimInstance = Body->GetAnimInstance())
		{
			AnimInstance->StopAllMontages(0.f);
		}
		Body->SetCollisionProfileName(TEXT("Ragdoll"));
		Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		Body->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		Body->SetCollisionResponseToChannel(ECC_MythWeapon, ECR_Ignore);
		Body->SetCollisionResponseToChannel(ECC_MythProjectile, ECR_Ignore);
		Body->SetAllBodiesSimulatePhysics(true);
		Body->SetSimulatePhysics(true);
		Body->WakeAllRigidBodies();
		Body->bBlendPhysics = true;
		Body->AddImpulseToAllBodiesBelow(Impulse * 1.4f + FVector(0.f, 0.f, 150.f), NAME_None, true, true);
	}
	else
	{
		// Simple ragdoll: the body parts fall as physics objects.
		for (UStaticMeshComponent* Part : { BodyMesh.Get(), HeadMesh.Get() })
		{
			Part->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
			Part->SetCollisionProfileName(TEXT("PhysicsActor"));
			Part->SetSimulatePhysics(true);
			Part->AddImpulse(Impulse + FVector(0.f, 0.f, 200.f), NAME_None, true);
		}
	}

	OnDied(Killer);
	OnEnemyDied.Broadcast(this);

	if (bExplodesOnDeath)
	{
		// Ichor mutants burst shortly after death: don't stand next to them.
		FTimerHandle ExplosionTimer;
		GetWorldTimerManager().SetTimer(ExplosionTimer, this, &AMythEnemy::DeathExplosion, 0.35f, false);
	}

	// Rewards go to the player who landed the killing blow.
	if (APlayerController* PC = Cast<APlayerController>(Killer))
	{
		if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
		{
			Progression->AddExperience(ExperienceReward);
			Progression->AddIchor(IchorReward);
		}
		if (AMythCharacter* Hero = Cast<AMythCharacter>(PC->GetPawn()))
		{
			Hero->GiveAmmoFraction(0.06f);
		}
	}

	if (AMythGameMode* GameMode = GetWorld()->GetAuthGameMode<AMythGameMode>())
	{
		GameMode->NotifyEnemyKilled(this);
	}
	SetLifeSpan(10.f);
}

void AMythEnemy::DeathExplosion()
{
	const FVector Origin = BodyMesh->GetComponentLocation();
	AMythBurst::Spawn(GetWorld(), Origin, MythPalette::Ichor, 160.f, 0.35f, 40000.f);
	UMythAudioSubsystem::PlayAt(this, TEXT("Explosion"), Origin, 0.7f, 1.15f);
	UGameplayStatics::ApplyRadialDamageWithFalloff(GetWorld(), 22.f, 5.f, Origin, 120.f, 300.f, 1.f,
		UMythDamageType_Explosive::StaticClass(), { this }, this, nullptr, ECC_Visibility);
	if (UMythFireSubsystem* Fire = UMythFireSubsystem::Get(this))
	{
		Fire->IgniteAt(Origin, 220.f, nullptr);
	}
}

void AMythEnemy::PlayVoice(const TCHAR* Kind, float Chance)
{
	if (VoiceSet.IsNone() || FMath::FRand() > Chance)
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	const bool bDeath = FCString::Strcmp(Kind, TEXT("Death")) == 0;
	if (!bDeath && Now - LastVoiceTime < 0.8f)
	{
		return;
	}
	LastVoiceTime = Now;
	// Bigger bodies (brutes) sound deeper.
	const float Pitch = FMath::Clamp(FMath::Pow(FMath::Max(BodyScale, 0.1f), -0.35f), 0.75f, 1.25f);
	UMythAudioSubsystem::PlayAt(this, FName(*FString::Printf(TEXT("%s%s"), *VoiceSet.ToString(), Kind)), GetHeadLocation(), 1.f, Pitch);
}

void AMythEnemy::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (IsDead())
	{
		UpdateDeathDissolve();
		return;
	}

	// Telegraph: the head heats up and the weak point flares during the windup.
	float Heat = 0.f;
	if (bAttacking && GetWorldTimerManager().IsTimerActive(AttackTimer))
	{
		const float Elapsed = GetWorld()->GetTimeSeconds() - AttackStartTime;
		Heat = FMath::Clamp(Elapsed / FMath::Max(AttackWindup, 0.01f), 0.f, 1.f);
	}
	if (HeadMaterial)
	{
		HeadMaterial->SetVectorParameterValue(TEXT("Color"), FMath::Lerp(HeadColor, MythPalette::Ember * 3.f, Heat));
	}
	if (SkinMaterial)
	{
		// The whole creature flares from within before the blow lands.
		SkinMaterial->SetVectorParameterValue(TEXT("RimColor"), FMath::Lerp(RimColor, MythPalette::Ember * 4.f, Heat));
		SkinMaterial->SetScalarParameterValue(TEXT("HeatGlow"), Heat);
	}
	const float Pulse = 0.75f + 0.25f * FMath::Sin(GetWorld()->GetTimeSeconds() * 4.f);
	WeakPointGlow->SetIntensity((2000.f + 10000.f * Heat) * Pulse);

	// Face the target while winding up.
	if (bAttacking && AttackTarget.IsValid())
	{
		const FVector ToTarget = (AttackTarget->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		const FRotator Desired = ToTarget.Rotation();
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), Desired, DeltaSeconds, 8.f));
	}
}

// ---------------------------------------------------------------------------
// Skeletal body and role looks
// ---------------------------------------------------------------------------

bool AMythEnemy::SetupSkeletalBody()
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return false;
	}
	const UMythAssetSettings& Assets = UMythAssetSettings::Get();
	USkeletalMesh* SkinMesh = (EnemyRole == EMythEnemyRole::Shooter && !Assets.EnemyMeshAlt.IsNull())
		? Assets.EnemyMeshAlt.LoadSynchronous() : Assets.EnemyMesh.LoadSynchronous();
	if (!SkinMesh)
	{
		SkinMesh = Assets.EnemyMesh.LoadSynchronous();
	}
	UClass* AnimClass = Assets.EnemyAnimClass.LoadSynchronous();
	if (!SkinMesh)
	{
		return false; // primitive look stays
	}

	const float HalfHeight = GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	BodyScale = HalfHeight / 90.f;

	USkeletalMeshComponent* Body = GetMesh();
	Body->SetSkeletalMesh(SkinMesh);
	Body->SetRelativeLocation(FVector(0.f, 0.f, -HalfHeight));
	Body->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
	Body->SetRelativeScale3D(FVector(BodyScale));
	CacheInitialMeshOffset(Body->GetRelativeLocation(), Body->GetRelativeRotation());
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetCollisionObjectType(ECC_PhysicsBody);
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Body->SetVisibility(true);
	Body->SetCastShadow(true);
	if (AnimClass)
	{
		Body->SetAnimationMode(EAnimationMode::AnimationBlueprint);
		Body->SetAnimInstanceClass(AnimClass);
	}

	// The primitive parts become invisible hitboxes that ride on the bones.
	BodyMesh->SetVisibility(false);
	HeadMesh->SetVisibility(false);
	BodyMesh->SetCastShadow(false);
	HeadMesh->SetCastShadow(false);
	return true;
}

void AMythEnemy::AttachToBone(USceneComponent* Component, FName Bone, const FVector& Offset, const FRotator& Rotation, const FVector& Scale)
{
	USkeletalMeshComponent* Body = GetMesh();
	const USkeletalMesh* SkinMesh = Body ? Cast<USkeletalMesh>(Body->GetSkinnedAsset()) : nullptr;
	if (!Component || !SkinMesh)
	{
		return;
	}
	const FReferenceSkeleton& RefSkeleton = SkinMesh->GetRefSkeleton();
	const int32 BoneIndex = RefSkeleton.FindBoneIndex(Bone);
	if (BoneIndex == INDEX_NONE)
	{
		UE_LOG(LogTemp, Warning, TEXT("MythEnemy: bone %s not found on %s"), *Bone.ToString(), *SkinMesh->GetName());
		return;
	}

	// Bone placement in character space (X forward, Y right, Z up, origin at the capsule center),
	// taken from the reference pose so it doesn't matter how the bone axes are oriented.
	const FTransform BoneInMesh = FAnimationRuntime::GetComponentSpaceTransformRefPose(RefSkeleton, BoneIndex);
	const FTransform BoneInCharacter = BoneInMesh * Body->GetRelativeTransform();
	const FTransform Desired(Rotation, BoneInCharacter.GetLocation() + Offset * BodyScale, Scale);
	Component->AttachToComponent(Body, FAttachmentTransformRules::KeepRelativeTransform, Bone);
	Component->SetRelativeTransform(Desired.GetRelativeTransform(BoneInCharacter));
}

UStaticMeshComponent* AMythEnemy::AddDecoration(UStaticMesh* InMesh, FName Bone, const FVector& Offset, const FRotator& Rotation, const FVector& SizeCm, EMythSurface Surface, const FLinearColor& Color)
{
	UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(this);
	Piece->SetStaticMesh(InMesh);
	Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Piece->SetGenerateOverlapEvents(false);
	Piece->SetupAttachment(GetMesh());
	Piece->RegisterComponent();
	AddInstanceComponent(Piece);
	AttachToBone(Piece, Bone, Offset, Rotation, SizeCm * BodyScale / 100.f);
	MythVisuals::Paint(Piece, Surface, Color);
	if (Surface == EMythSurface::Glow)
	{
		Piece->SetCastShadow(false);
	}
	Decorations.Add(Piece);
	return Piece;
}

UStaticMeshComponent* AMythEnemy::AddArtPart(const TCHAR* ArtName, FName Bone, const FVector& Offset, const FRotator& Rotation, float Scale, EMythSurface Surface, const FLinearColor& Color)
{
	UStaticMesh* ArtAsset = MythVisuals::ArtMesh(ArtName);
	if (!ArtAsset)
	{
		return nullptr;
	}
	// AddDecoration expects a size relative to a 100 cm primitive: pass the scale through it.
	return AddDecoration(ArtAsset, Bone, Offset, Rotation, FVector(Scale * 100.f), Surface, Color);
}

void AMythEnemy::BuildRoleLook()
{
	UStaticMesh* Cube = MythVisuals::Cube();
	UStaticMesh* Sphere = MythVisuals::Sphere();
	UStaticMesh* Cylinder = MythVisuals::Cylinder();
	UStaticMesh* Cone = MythVisuals::Cone();
	const FLinearColor IchorGlow = MythPalette::Ichor * 4.f;

	// Hitboxes follow the animated skeleton.
	auto KeepScale = [](const UStaticMeshComponent* C) { return C->GetRelativeScale3D(); };

	EMythSurface Skin = EMythSurface::Flesh;
	FLinearColor SkinColor = MythPalette::Flesh;

	switch (EnemyRole)
	{
	default: // other archetypes are subclasses with their own BuildRoleLook
	case EMythEnemyRole::Chaser:
	{
		// "Изъеденный рабочий": a Guild digger rotting from ichor. Rusted face guard,
		// ichor crystals bursting out of the back and shoulder, glowing node in the chest.
		Skin = EMythSurface::Flesh; SkinColor = MythPalette::Flesh; RimColor = MythPalette::Ichor * 0.6f;
		AttachToBone(BodyMesh, TEXT("spine_02"), FVector(0.f, 0.f, -12.f), FRotator::ZeroRotator, FVector(0.5f, 0.5f, 1.2f));
		AttachToBone(HeadMesh, TEXT("head"), FVector(2.f, 0.f, 6.f), FRotator::ZeroRotator, FVector(0.3f));
		AttachToBone(WeakPoint, TEXT("spine_03"), FVector(16.f, 0.f, 0.f), FRotator::ZeroRotator, KeepScale(WeakPoint) * 0.8f);
		if (!AddArtPart(TEXT("mask_worker"), TEXT("head"), FVector(6.f, 0.f, 6.f), FRotator::ZeroRotator, 1.f, EMythSurface::Bronze, MythPalette::Rust))
		{
			AddDecoration(Cylinder, TEXT("head"), FVector(11.f, 0.f, 6.f), FRotator(90.f, 0.f, 0.f), FVector(24.f, 24.f, 6.f), EMythSurface::Bronze, MythPalette::Rust);
		}
		AddDecoration(Cube, TEXT("head"), FVector(14.5f, 0.f, 9.f), FRotator::ZeroRotator, FVector(2.f, 15.f, 2.5f), EMythSurface::Glow, IchorGlow);
		if (AddArtPart(TEXT("crystal_cluster"), TEXT("spine_04"), FVector(-14.f, 0.f, 4.f), FRotator(55.f, 0.f, 0.f), 1.1f, EMythSurface::Glow, MythPalette::Ichor * 2.5f))
		{
			AddArtPart(TEXT("crystal_cluster"), TEXT("clavicle_l"), FVector(0.f, -2.f, 8.f), FRotator(0.f, 40.f, -30.f), 0.6f, EMythSurface::Glow, MythPalette::Ichor * 2.5f);
			AddArtPart(TEXT("crystal_cluster"), TEXT("spine_02"), FVector(-14.f, 4.f, -2.f), FRotator(70.f, 110.f, 0.f), 0.5f, EMythSurface::Glow, MythPalette::Ichor * 2.5f);
		}
		else
		{
			AddDecoration(Cone, TEXT("spine_04"), FVector(-14.f, 7.f, 8.f), FRotator(40.f, 0.f, 20.f), FVector(10.f, 10.f, 34.f), EMythSurface::Glow, MythPalette::Ichor * 2.5f);
			AddDecoration(Cone, TEXT("spine_04"), FVector(-15.f, -6.f, 2.f), FRotator(55.f, 0.f, -15.f), FVector(8.f, 8.f, 26.f), EMythSurface::Glow, MythPalette::Ichor * 2.5f);
			AddDecoration(Cone, TEXT("spine_02"), FVector(-15.f, 3.f, -2.f), FRotator(65.f, 0.f, 5.f), FVector(7.f, 7.f, 18.f), EMythSurface::Glow, MythPalette::Ichor * 2.5f);
			AddDecoration(Cone, TEXT("clavicle_l"), FVector(0.f, 0.f, 10.f), FRotator(0.f, 0.f, -25.f), FVector(8.f, 8.f, 24.f), EMythSurface::Glow, MythPalette::Ichor * 2.5f);
		}
		AddDecoration(Sphere, TEXT("upperarm_r"), FVector(0.f, 4.f, 4.f), FRotator::ZeroRotator, FVector(15.f, 13.f, 13.f), EMythSurface::Flesh, MythPalette::Rust);
		AddDecoration(Cube, TEXT("spine_01"), FVector(0.f, 0.f, 0.f), FRotator::ZeroRotator, FVector(30.f, 38.f, 9.f), EMythSurface::Wood, MythPalette::Wood); // tool belt
		break;
	}
	case EMythEnemyRole::Shooter:
	{
		// "Часовой Гильдии": a bronze automaton. Tall helm with a single glowing lens
		// (the weak point), pauldrons, an ichor boiler on the back and an arm crossbow.
		Skin = EMythSurface::Automaton; SkinColor = MythPalette::Bronze; RimColor = MythPalette::Ember * 0.4f;
		AttachToBone(BodyMesh, TEXT("spine_02"), FVector(0.f, 0.f, -10.f), FRotator::ZeroRotator, FVector(0.5f, 0.55f, 1.3f));
		AttachToBone(HeadMesh, TEXT("head"), FVector(0.f, 0.f, 8.f), FRotator::ZeroRotator, FVector(0.32f, 0.32f, 0.36f));
		if (AddArtPart(TEXT("helm_sentinel"), TEXT("head"), FVector(0.f, 0.f, -6.f), FRotator::ZeroRotator, 1.f, EMythSurface::Bronze, MythPalette::Bronze))
		{
			// The lens sits in the helm's socket.
			AttachToBone(WeakPoint, TEXT("head"), FVector(15.f, 0.f, 2.f), FRotator::ZeroRotator, KeepScale(WeakPoint) * 0.6f);
		}
		else
		{
			AttachToBone(WeakPoint, TEXT("head"), FVector(15.f, 0.f, 8.f), FRotator::ZeroRotator, KeepScale(WeakPoint) * 0.75f);
			AddDecoration(Cylinder, TEXT("head"), FVector(0.f, 0.f, 9.f), FRotator::ZeroRotator, FVector(28.f, 28.f, 32.f), EMythSurface::Bronze, MythPalette::Bronze);
			AddDecoration(Cone, TEXT("head"), FVector(0.f, 0.f, 30.f), FRotator::ZeroRotator, FVector(29.f, 29.f, 12.f), EMythSurface::Bronze, MythPalette::Bronze * 0.8f);
			AddDecoration(Cube, TEXT("head"), FVector(0.f, 0.f, 37.f), FRotator::ZeroRotator, FVector(4.f, 30.f, 10.f), EMythSurface::Bronze, MythPalette::Rust); // crest
		}
		if (!AddArtPart(TEXT("pauldron"), TEXT("clavicle_r"), FVector(0.f, 4.f, 4.f), FRotator::ZeroRotator, 1.f, EMythSurface::Bronze, MythPalette::Bronze))
		{
			AddDecoration(Sphere, TEXT("clavicle_r"), FVector(0.f, 0.f, 9.f), FRotator::ZeroRotator, FVector(26.f, 24.f, 16.f), EMythSurface::Bronze, MythPalette::Bronze);
			AddDecoration(Sphere, TEXT("clavicle_l"), FVector(0.f, 0.f, 9.f), FRotator::ZeroRotator, FVector(26.f, 24.f, 16.f), EMythSurface::Bronze, MythPalette::Bronze);
		}
		else
		{
			AddArtPart(TEXT("pauldron"), TEXT("clavicle_l"), FVector(0.f, -4.f, 4.f), FRotator(0.f, 180.f, 0.f), 1.f, EMythSurface::Bronze, MythPalette::Bronze);
		}
		if (!AddArtPart(TEXT("boiler_tank"), TEXT("spine_04"), FVector(-24.f, 0.f, -2.f), FRotator::ZeroRotator, 1.f, EMythSurface::Bronze, MythPalette::Bronze * 0.8f))
		{
			AddDecoration(Cylinder, TEXT("spine_04"), FVector(-22.f, 0.f, -2.f), FRotator::ZeroRotator, FVector(22.f, 22.f, 42.f), EMythSurface::Bronze, MythPalette::Bronze * 0.7f);
		}
		AddDecoration(Cylinder, TEXT("spine_04"), FVector(-24.f, 0.f, -2.f), FRotator::ZeroRotator, FVector(23.f, 23.f, 4.f), EMythSurface::Glow, IchorGlow);
		if (!AddArtPart(TEXT("arm_crossbow"), TEXT("lowerarm_r"), FVector(4.f, 0.f, 0.f), FRotator::ZeroRotator, 1.f, EMythSurface::Bronze, MythPalette::Bronze))
		{
			AddDecoration(Cube, TEXT("lowerarm_r"), FVector(6.f, 0.f, 0.f), FRotator::ZeroRotator, FVector(42.f, 7.f, 7.f), EMythSurface::Wood, MythPalette::Wood);
			AddDecoration(Cube, TEXT("lowerarm_r"), FVector(18.f, 0.f, 0.f), FRotator::ZeroRotator, FVector(5.f, 34.f, 4.f), EMythSurface::Bronze, MythPalette::Bronze);
		}
		AddDecoration(Cube, TEXT("spine_03"), FVector(10.f, 0.f, 0.f), FRotator::ZeroRotator, FVector(10.f, 34.f, 38.f), EMythSurface::Bronze, MythPalette::Bronze * 0.9f); // breastplate
		break;
	}
	case EMythEnemyRole::Tank:
	{
		// "Слепой страж": an eyeless chthonian of living basalt with a crown of horns,
		// spines down the back and a pulsing core on the back (its weak point).
		Skin = EMythSurface::Chthonian; SkinColor = MythPalette::Basalt; RimColor = MythPalette::Ichor * 0.3f;
		AttachToBone(BodyMesh, TEXT("spine_02"), FVector(0.f, 0.f, -14.f), FRotator::ZeroRotator, FVector(0.75f, 0.9f, 1.6f));
		AttachToBone(HeadMesh, TEXT("head"), FVector(2.f, 0.f, 8.f), FRotator::ZeroRotator, FVector(0.38f));
		AttachToBone(WeakPoint, TEXT("spine_03"), FVector(-24.f, 0.f, 0.f), FRotator::ZeroRotator, KeepScale(WeakPoint) * 0.8f);
		if (!AddArtPart(TEXT("chthonian_face"), TEXT("head"), FVector(0.f, 0.f, -4.f), FRotator::ZeroRotator, 1.f, EMythSurface::Basalt, MythPalette::Basalt))
		{
			AddDecoration(Sphere, TEXT("head"), FVector(5.f, 0.f, 4.f), FRotator::ZeroRotator, FVector(25.f, 23.f, 28.f), EMythSurface::Chthonian, MythPalette::Basalt);
		}
		if (AddArtPart(TEXT("horn_curved_R"), TEXT("head"), FVector(-2.f, 9.f, 16.f), FRotator::ZeroRotator, 1.15f, EMythSurface::Basalt, MythPalette::Basalt))
		{
			AddArtPart(TEXT("horn_curved_L"), TEXT("head"), FVector(-2.f, -9.f, 16.f), FRotator::ZeroRotator, 1.15f, EMythSurface::Basalt, MythPalette::Basalt);
		}
		else
		{
			AddDecoration(Cone, TEXT("head"), FVector(0.f, 10.f, 16.f), FRotator(0.f, 0.f, 38.f), FVector(10.f, 10.f, 38.f), EMythSurface::Chthonian, MythPalette::Basalt);
			AddDecoration(Cone, TEXT("head"), FVector(0.f, -10.f, 16.f), FRotator(0.f, 0.f, -38.f), FVector(10.f, 10.f, 38.f), EMythSurface::Chthonian, MythPalette::Basalt);
		}
		AddDecoration(Cone, TEXT("head"), FVector(-5.f, 0.f, 20.f), FRotator(25.f, 0.f, 0.f), FVector(8.f, 8.f, 30.f), EMythSurface::Chthonian, MythPalette::Basalt);
		AddDecoration(Cone, TEXT("head"), FVector(-4.f, 14.f, 6.f), FRotator(0.f, 0.f, 75.f), FVector(7.f, 7.f, 24.f), EMythSurface::Chthonian, MythPalette::Basalt);
		AddDecoration(Cone, TEXT("head"), FVector(-4.f, -14.f, 6.f), FRotator(0.f, 0.f, -75.f), FVector(7.f, 7.f, 24.f), EMythSurface::Chthonian, MythPalette::Basalt);
		const bool bArtSpines = AddArtPart(TEXT("spine_plate"), TEXT("spine_03"), FVector(-16.f, 0.f, 0.f), FRotator::ZeroRotator, 1.1f, EMythSurface::Basalt, MythPalette::Basalt) != nullptr;
		if (bArtSpines)
		{
			AddArtPart(TEXT("spine_plate"), TEXT("spine_05"), FVector(-15.f, 0.f, 2.f), FRotator(-10.f, 0.f, 0.f), 1.f, EMythSurface::Basalt, MythPalette::Basalt);
			AddArtPart(TEXT("spine_plate"), TEXT("spine_01"), FVector(-15.f, 0.f, 0.f), FRotator(10.f, 0.f, 0.f), 0.9f, EMythSurface::Basalt, MythPalette::Basalt);
		}
		for (const TCHAR* SpineBone : { TEXT("spine_02"), TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05") })
		{
			if (bArtSpines)
			{
				break;
			}
			AddDecoration(Cone, SpineBone, FVector(-17.f, 9.f, 2.f), FRotator(60.f, 0.f, 15.f), FVector(12.f, 12.f, 28.f), EMythSurface::Chthonian, MythPalette::Basalt);
			AddDecoration(Cone, SpineBone, FVector(-17.f, -9.f, 2.f), FRotator(60.f, 0.f, -15.f), FVector(12.f, 12.f, 28.f), EMythSurface::Chthonian, MythPalette::Basalt);
		}
		if (AddArtPart(TEXT("basalt_shoulder"), TEXT("clavicle_l"), FVector(0.f, -2.f, 4.f), FRotator(0.f, 20.f, 0.f), 1.f, EMythSurface::Basalt, MythPalette::Basalt))
		{
			AddArtPart(TEXT("basalt_shoulder"), TEXT("clavicle_r"), FVector(0.f, 2.f, 4.f), FRotator(0.f, 160.f, 0.f), 1.f, EMythSurface::Basalt, MythPalette::Basalt);
			AddArtPart(TEXT("horn_spike"), TEXT("clavicle_l"), FVector(0.f, -6.f, 18.f), FRotator(0.f, 0.f, -20.f), 1.f, EMythSurface::Basalt, MythPalette::Basalt);
			AddArtPart(TEXT("horn_spike"), TEXT("clavicle_r"), FVector(0.f, 6.f, 18.f), FRotator(0.f, 0.f, 20.f), 1.f, EMythSurface::Basalt, MythPalette::Basalt);
		}
		else
		{
			AddDecoration(Sphere, TEXT("clavicle_l"), FVector(0.f, 0.f, 10.f), FRotator(0.f, 20.f, 0.f), FVector(36.f, 32.f, 26.f), EMythSurface::Basalt, MythPalette::Basalt);
			AddDecoration(Sphere, TEXT("clavicle_r"), FVector(0.f, 0.f, 10.f), FRotator(0.f, -20.f, 0.f), FVector(36.f, 32.f, 26.f), EMythSurface::Basalt, MythPalette::Basalt);
		}
		AddDecoration(Cylinder, TEXT("lowerarm_l"), FVector::ZeroVector, FRotator::ZeroRotator, FVector(20.f, 20.f, 30.f), EMythSurface::Basalt, MythPalette::Basalt);
		AddDecoration(Cylinder, TEXT("lowerarm_r"), FVector::ZeroVector, FRotator::ZeroRotator, FVector(20.f, 20.f, 30.f), EMythSurface::Basalt, MythPalette::Basalt);
		break;
	}
	}

	// Skin: the procedural creature material (veins, rim light, dissolve). Without the
	// installed master the mannequin keeps its own materials (they support skinning).
	if (MythVisuals::HasCreatureMaster())
	{
		SkinMaterial = MythVisuals::Paint(GetMesh(), Skin, SkinColor);
		if (SkinMaterial)
		{
			SkinMaterial->SetVectorParameterValue(TEXT("RimColor"), RimColor);
			SkinMaterial->SetScalarParameterValue(TEXT("Dissolve"), 0.f);
		}
	}
}

void AMythEnemy::PlayBodyAnim(UAnimSequence* Sequence, float DesiredDuration)
{
	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (!Sequence || !AnimInstance)
	{
		return;
	}
	const float Length = Sequence->GetPlayLength();
	const float Rate = DesiredDuration > 0.f ? FMath::Clamp(Length / DesiredDuration, 0.6f, 2.2f) : 1.f;
	AnimInstance->PlaySlotAnimationAsDynamicMontage(Sequence, UMythAssetSettings::Get().MontageSlot, 0.12f, 0.2f, Rate);
}

void AMythEnemy::UpdateDeathDissolve()
{
	if (DeathTime < 0.f)
	{
		return;
	}
	const float Since = GetWorld()->GetTimeSeconds() - DeathTime;
	const float Dissolve = FMath::Clamp((Since - 6.f) / 3.f, 0.f, 1.f);
	if (SkinMaterial)
	{
		SkinMaterial->SetScalarParameterValue(TEXT("Dissolve"), Dissolve);
	}
	// Armor crumbles away with the body.
	if (Dissolve > 0.f)
	{
		const float Shrink = 1.f - Dissolve;
		for (UStaticMeshComponent* Piece : Decorations)
		{
			if (Piece)
			{
				if (Shrink < 0.35f)
				{
					Piece->SetVisibility(false);
				}
			}
		}
		if (!SkinMaterial && Since > 8.5f && bSkeletal)
		{
			GetMesh()->SetVisibility(false);
		}
	}
}

#undef LOCTEXT_NAMESPACE
