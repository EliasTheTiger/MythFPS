#include "AI/MythEnemy.h"
#include "AI/MythEnemyAIController.h"
#include "AI/MythCombatDirector.h"
#include "Combat/MythHealthComponent.h"
#include "Combat/MythCombatStatics.h"
#include "Combat/MythCombatFeedback.h"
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
#include "AI/MythCreatureAnimInstance.h"
#include "AI/MythCreatureProfiles.h"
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
	HeadMesh->ComponentTags.Add(MythTags::Head);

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

	// Poise scales with toughness unless the archetype sets its own.
	if (MaxPoise <= 0.f)
	{
		MaxPoise = FMath::Clamp(Health->MaxHealth * 0.5f, 30.f, 220.f);
	}
	Poise = MaxPoise;
	NextEvadeTime = GetWorld()->GetTimeSeconds() + FMath::FRandRange(1.f, 3.f);

	bSkeletal = SetupSkeletalBody();
	if (bSkeletal)
	{
		if (bCreatureBody)
		{
			BuildCreatureLook();
		}
		else
		{
			BuildRoleLook();
		}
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
		MaxPoise = 35.f; StunDuration = 1.6f; bCanEvade = true; EvadeStrength = 950.f; EvadeCooldown = 3.f;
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
		MaxPoise = 55.f; StunDuration = 1.8f; bCanEvade = true; EvadeStrength = 800.f; EvadeCooldown = 4.f; KnockbackResistance = 0.8f;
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
		MaxPoise = 170.f; StunDuration = 2.4f; KnockbackResistance = 0.25f; HeadshotMultiplier = 1.f; // the horned crown is armor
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
	BodyTint = BodyColor;
	BodyMaterial = MythVisuals::Tint(BodyMesh, BodyColor);
	HeadMaterial = MythVisuals::Tint(HeadMesh, HeadColor);
	MythVisuals::Tint(WeakPoint, MythPalette::Ichor * 5.f);
}

void AMythEnemy::ApplySkin(EMythSurface Skin, const FLinearColor& SkinColor, const FLinearColor& InRimColor)
{
	RimColor = InRimColor;
	if (bSkeletal && !bCreatureBody && MythVisuals::HasCreatureMaster())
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

	if (bCreatureBody)
	{
		const float AttackTime = AttackWindup + AttackRecovery;
		if (MythRoles::IsRanged(EnemyRole))
		{
			PlayCreatureClip({ TEXT("Ranged"), TEXT("Cast"), TEXT("Attack1") }, AttackTime);
		}
		else
		{
			PlayCreatureClip({ TEXT("Attack1"), TEXT("Attack2"), TEXT("Attack3") }, AttackTime, true);
		}
	}
	else if (bSkeletal)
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
	if (bCreatureBody)
	{
		if (Duration >= 1.f)
		{
			PlayCreatureClip({ TEXT("Stunned"), TEXT("Hit2"), TEXT("Hit1") }, Duration);
		}
		else
		{
			PlayCreatureClip({ TEXT("Hit1"), TEXT("Hit2") }, FMath::Max(Duration * 1.6f, 0.5f), true);
		}
	}
	else if (bSkeletal)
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

	// --- Where and how the blow landed ---
	bool bWeakPointHit = false;
	bool bHeadHit = false;
	FVector HitLocation = GetActorLocation() + FVector(0.f, 0.f, 40.f);
	FVector HitDirection = FVector::ZeroVector;
	FName HitBone = NAME_None;
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& PointEvent = static_cast<const FPointDamageEvent&>(DamageEvent);
		const UPrimitiveComponent* HitComponent = PointEvent.HitInfo.GetComponent();
		bWeakPointHit = HitComponent == WeakPoint;
		bHeadHit = !bWeakPointHit && HitComponent && HitComponent->ComponentHasTag(MythTags::Head);
		HitLocation = PointEvent.HitInfo.ImpactPoint;
		HitDirection = PointEvent.ShotDirection.GetSafeNormal();
		HitBone = HitComponent ? HitComponent->GetAttachSocketName() : NAME_None;
	}
	else if (DamageEvent.IsOfType(FRadialDamageEvent::ClassID))
	{
		const FRadialDamageEvent& RadialEvent = static_cast<const FRadialDamageEvent&>(DamageEvent);
		HitDirection = (GetActorLocation() - RadialEvent.Origin).GetSafeNormal();
	}
	else if (DamageCauser)
	{
		HitDirection = (GetActorLocation() - DamageCauser->GetActorLocation()).GetSafeNormal();
	}

	const UClass* DamageClass = DamageEvent.DamageTypeClass.Get();
	const bool bMelee = DamageClass && DamageClass->IsChildOf(UMythDamageType_Melee::StaticClass());
	const bool bBurnTick = DamageClass && DamageClass->IsChildOf(UMythDamageType_Burn::StaticClass());
	const bool bFire = DamageClass && DamageClass->IsChildOf(UMythDamageType_Fire::StaticClass());
	const bool bExplosive = DamageClass && DamageClass->IsChildOf(UMythDamageType_Explosive::StaticClass());

	float Scaled = DamageAmount * (bWeakPointHit ? WeakPointBonus : 1.f) * (bHeadHit ? HeadshotMultiplier : 1.f);
	// Molten armor: a burning enemy takes more from blades and shot. Stunned ones take more from everything.
	if (Health->IsBurning() && !bFire && !bExplosive)
	{
		Scaled *= 1.2f;
	}
	if (IsStunned())
	{
		Scaled *= 1.25f;
	}

	// Remember the blow before applying it: a killing hit launches the ragdoll this way.
	if (!HitDirection.IsNearlyZero())
	{
		LastHitDirection = HitDirection;
		LastHitBone = HitBone;
		LastHitImpulse = bExplosive ? 900.f : (bMelee ? 750.f : FMath::Clamp(250.f + Scaled * 6.f, 300.f, 800.f));
	}

	const float Applied = Super::TakeDamage(Scaled, DamageEvent, EventInstigator, DamageCauser);
	const bool bKilled = IsDead();
	bool bPoiseBroken = false;

	if (Applied > 0.f && !bKilled)
	{
		PlayVoice(TEXT("Pain"), IsBoss() ? 0.35f : 0.6f);
		if (UsesPoise())
		{
			// Poise: weak points, heads, the bracer and blasts wear it down fastest.
			float PoiseScale = bWeakPointHit ? 2.5f : (bHeadHit ? 1.6f : 1.f);
			PoiseScale *= bMelee ? 3.f : (bExplosive ? 2.f : (bBurnTick ? 0.3f : (bFire ? 1.5f : 1.f)));
			bPoiseBroken = AddPoiseDamage(Applied * PoiseScale);
			if (!bPoiseBroken && !IsStunned())
			{
				if (bWeakPointHit)
				{
					// Weak point hits still interrupt the telegraphed attack.
					Stagger(0.45f);
				}
				else if (!bBurnTick && (bMelee || Applied >= Health->MaxHealth * 0.06f))
				{
					Flinch(HitDirection, FMath::Clamp(Applied / 25.f, 0.3f, 1.5f));
				}
			}
		}
		else if (bWeakPointHit || Applied >= Health->MaxHealth * 0.3f)
		{
			// Bosses: weak point hits and heavy blows feed their own poise via Stagger.
			Stagger(bWeakPointHit ? 0.5f : 0.35f);
		}

		if (!bBurnTick)
		{
			HitFlashUntil = GetWorld()->GetTimeSeconds() + 0.08f;
		}
		if (bExplosive && !HitDirection.IsNearlyZero())
		{
			// Blasts throw bodies around (radial damage alone doesn't move characters).
			ApplyKnockback(HitDirection.GetSafeNormal2D() * 650.f + FVector(0.f, 0.f, 380.f));
		}
		else if (!bMelee && !bFire && Applied >= 45.f && !HitDirection.IsNearlyZero())
		{
			// Heavy bolts and point-blank buckshot shove the target back.
			ApplyKnockback(HitDirection.GetSafeNormal2D() * FMath::Min(Applied * 6.f, 650.f));
		}

		if (AMythEnemyAIController* AI = Cast<AMythEnemyAIController>(GetController()))
		{
			AI->NotifyDamaged(EventInstigator ? EventInstigator->GetPawn() : nullptr);
		}
	}

	// Tell the heroine what her blow did (numbers, hit markers, hitstop, style, kill perks).
	if (Applied > 0.f && EventInstigator)
	{
		if (AMythCharacter* Hero = Cast<AMythCharacter>(EventInstigator->GetPawn()))
		{
			if (UMythCombatFeedbackComponent* Feedback = Hero->GetCombatFeedback())
			{
				FMythHitReport Report;
				Report.Victim = this;
				Report.Location = HitLocation;
				Report.Damage = Applied * (1.f - Health->DamageReduction);
				Report.bWeakPoint = bWeakPointHit;
				Report.bHeadshot = bHeadHit;
				Report.bKilled = bKilled;
				Report.bPoiseBroken = bPoiseBroken;
				Report.bDamageOverTime = bBurnTick;
				Report.bMelee = bMelee;
				Report.bFire = bFire;
				Report.bExplosive = bExplosive;
				Feedback->ReportHit(Report);
			}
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

	// The ragdoll flies the way the killing blow pushed it, harder for heavy blows.
	const FVector FromKiller = (GetActorLocation() - (Killer && Killer->GetPawn() ? Killer->GetPawn()->GetActorLocation() : GetActorLocation() - GetActorForwardVector())).GetSafeNormal();
	const FVector Impulse = (LastHitDirection.IsNearlyZero() ? FromKiller : LastHitDirection.GetSafeNormal()) * LastHitImpulse;
	bBeingFinished = false;
	StunUntil = -1000.f;
	DeathTime = GetWorld()->GetTimeSeconds();
	if (bCreatureBody && PlayCreatureClip({ TEXT("Death1"), TEXT("Death2") }, 0.f, true, true) > 0.f)
	{
		// The creature plays its own death and stays where it fell (no ragdoll asset needed).
		for (UStaticMeshComponent* Part : { BodyMesh.Get(), HeadMesh.Get() })
		{
			Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
	else if (bSkeletal)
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
		if (LastHitBone != NAME_None && Body->GetBoneIndex(LastHitBone) != INDEX_NONE)
		{
			// The struck limb snaps back first: head shots whip the head, leg hits sweep the legs.
			Body->AddImpulse(Impulse * 1.2f, LastHitBone, true);
		}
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

	const float Now = GetWorld()->GetTimeSeconds();

	// Telegraph: the head heats up and the weak point flares during the windup.
	float Heat = 0.f;
	if (bAttacking && GetWorldTimerManager().IsTimerActive(AttackTimer))
	{
		const float Elapsed = Now - AttackStartTime;
		Heat = FMath::Clamp(Elapsed / FMath::Max(AttackWindup, 0.01f), 0.f, 1.f);
	}
	// Hit flash (a white blink on every hit) and the golden pulse of a stunned, finishable enemy.
	const float Flash = Now < HitFlashUntil ? 1.f : 0.f;
	const bool bStunned = IsStunned() || bBeingFinished;
	const float StunPulse = bStunned ? 0.5f + 0.5f * FMath::Sin(Now * 14.f) : 0.f;

	if (HeadMaterial)
	{
		FLinearColor Color = FMath::Lerp(HeadColor, MythPalette::Ember * 3.f, Heat);
		Color = FMath::Lerp(Color, MythPalette::DivineGold * 3.f, StunPulse);
		HeadMaterial->SetVectorParameterValue(TEXT("Color"), FMath::Lerp(Color, FLinearColor::White * 4.f, Flash));
	}
	if (BodyMaterial && !bSkeletal && (Flash > 0.f || bStunned || bBodyFlashShown))
	{
		BodyMaterial->SetVectorParameterValue(TEXT("Color"), FMath::Lerp(FMath::Lerp(BodyTint, MythPalette::DivineGold, StunPulse * 0.5f), FLinearColor::White * 3.f, Flash));
		bBodyFlashShown = Flash > 0.f || bStunned;
	}
	if (SkinMaterial)
	{
		// The whole creature flares from within before the blow lands.
		FLinearColor Rim = FMath::Lerp(RimColor, MythPalette::Ember * 4.f, Heat);
		Rim = FMath::Lerp(Rim, MythPalette::DivineGold * 5.f, StunPulse);
		SkinMaterial->SetVectorParameterValue(TEXT("RimColor"), FMath::Lerp(Rim, FLinearColor::White * 8.f, Flash));
		SkinMaterial->SetScalarParameterValue(TEXT("HeatGlow"), FMath::Max(Heat, Flash * 0.6f));
	}
	// Only the nearest enemies keep a real light (UMythEnemySignificance); the glowing mesh stays on all.
	if (bGlowLightAllowed)
	{
		const float Pulse = 0.75f + 0.25f * FMath::Sin(Now * 4.f);
		if (bStunned != bStunGlowShown)
		{
			WeakPointGlow->SetLightColor(bStunned ? MythPalette::DivineGold : MythPalette::Ichor);
			bStunGlowShown = bStunned;
		}
		WeakPointGlow->SetIntensity(bStunned ? 9000.f + 14000.f * StunPulse : (2000.f + 10000.f * Heat) * Pulse);
	}

	// Poise comes back once the heroine lets up.
	if (UsesPoise() && !bStunned && Now - LastPoiseDamageTime > 2.5f && Poise < MaxPoise)
	{
		Poise = FMath::Min(MaxPoise, Poise + MaxPoise * 0.35f * DeltaSeconds);
	}

	// Face the target while winding up.
	if (bAttacking && AttackTarget.IsValid())
	{
		const FVector ToTarget = (AttackTarget->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		const FRotator Desired = ToTarget.Rotation();
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), Desired, DeltaSeconds, 8.f));
	}
}

// ---------------------------------------------------------------------------
// Hit reactions: poise, stun, flinch, knockback, finishers, evasion
// ---------------------------------------------------------------------------

bool AMythEnemy::IsStunned() const
{
	return GetWorld()->GetTimeSeconds() < StunUntil;
}

bool AMythEnemy::IsFinisherReady() const
{
	if (IsDead() || IsBoss() || bBeingFinished)
	{
		return false;
	}
	return IsStunned() || Health->GetHealthFraction() <= FinisherHealthFraction;
}

bool AMythEnemy::AddPoiseDamage(float Amount)
{
	if (!UsesPoise() || IsDead() || IsStunned() || Amount <= 0.f)
	{
		return false;
	}
	Poise -= Amount;
	LastPoiseDamageTime = GetWorld()->GetTimeSeconds();
	if (Poise <= 0.f)
	{
		BreakPoise();
		return true;
	}
	return false;
}

void AMythEnemy::BreakPoise()
{
	const float Now = GetWorld()->GetTimeSeconds();
	StunUntil = Now + StunDuration;
	Poise = MaxPoise; // full again once the stun wears off
	Stagger(StunDuration);
	AMythBurst::Spawn(GetWorld(), GetHeadLocation(), MythPalette::DivineGold, 70.f, 0.3f, 12000.f);
}

void AMythEnemy::Flinch(const FVector& Direction, float Strength)
{
	const float Now = GetWorld()->GetTimeSeconds();
	// A small jolt along the shot: the body visibly takes the hit.
	if (!Direction.IsNearlyZero() && GetCharacterMovement()->IsMovingOnGround())
	{
		LaunchCharacter(Direction.GetSafeNormal2D() * 140.f * Strength * KnockbackResistance, false, false);
	}
	// Short hit-react while not mid-attack (attacks are only cancelled by weak points and poise).
	if (bSkeletal && !bAttacking && Now - LastFlinchTime > 0.45f)
	{
		LastFlinchTime = Now;
		const TArray<TSoftObjectPtr<UAnimSequence>>& Reacts = UMythAssetSettings::Get().HitReactAnims;
		if (bCreatureBody)
		{
			PlayCreatureClip({ TEXT("Hit1"), TEXT("Hit2") }, 0.45f, true);
		}
		else if (Reacts.Num() > 0)
		{
			PlayBodyAnim(Reacts[FMath::RandRange(0, Reacts.Num() - 1)].LoadSynchronous(), 0.4f);
		}
	}
}

void AMythEnemy::ApplyKnockback(const FVector& Velocity)
{
	if (IsBoss() || IsDead() || KnockbackResistance <= 0.f)
	{
		return;
	}
	LaunchCharacter(Velocity * KnockbackResistance, true, Velocity.Z > 0.f);
}

void AMythEnemy::SetDeathImpulse(const FVector& Direction, float Strength)
{
	LastHitDirection = Direction.GetSafeNormal();
	LastHitImpulse = Strength;
}

void AMythEnemy::BeginFinisher(AActor* Executioner)
{
	if (!IsFinisherReady())
	{
		return;
	}
	bBeingFinished = true;
	InterruptAttack();
	// Held in place until the blow lands (the AI stands still while staggered).
	StaggerUntil = GetWorld()->GetTimeSeconds() + 1.f;
	StunUntil = FMath::Max(StunUntil, StaggerUntil);
	GetCharacterMovement()->StopMovementImmediately();
	if (Executioner)
	{
		const FVector ToExecutioner = (Executioner->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		if (!ToExecutioner.IsNearlyZero())
		{
			SetActorRotation(ToExecutioner.Rotation());
		}
	}
}

bool AMythEnemy::CanEvade() const
{
	return bCanEvade && !IsDead() && !bAttacking && !IsStaggered() && !IsStunned()
		&& GetCharacterMovement()->IsMovingOnGround() && GetWorld()->GetTimeSeconds() >= NextEvadeTime;
}

bool AMythEnemy::TryEvade(const FVector& Direction)
{
	if (!CanEvade() || Direction.IsNearlyZero())
	{
		return false;
	}
	NextEvadeTime = GetWorld()->GetTimeSeconds() + EvadeCooldown * FMath::FRandRange(0.8f, 1.3f);
	LaunchCharacter(Direction.GetSafeNormal2D() * EvadeStrength + FVector(0.f, 0.f, 160.f), true, false);
	if (bSkeletal)
	{
		// A quick crouch-and-spring read from the hit-react set.
		const TArray<TSoftObjectPtr<UAnimSequence>>& Reacts = UMythAssetSettings::Get().HitReactAnims;
		if (bCreatureBody)
		{
			PlayCreatureClip({ TEXT("Jump"), TEXT("Hit2"), TEXT("Hit1") }, 0.45f);
		}
		else if (Reacts.Num() > 0)
		{
			PlayBodyAnim(Reacts[0].LoadSynchronous(), 0.35f);
		}
	}
	return true;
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
	if (SetupCreatureBody())
	{
		return true;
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
	// Distant bodies animate at a lower rate (interpolated): a crowd no longer costs a full update each.
	Body->bEnableUpdateRateOptimizations = true;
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
	Bone = ResolveBone(Bone);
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
	// Small moving parts cost virtual shadow map invalidations every frame and add nothing visible.
	const bool bSmallPart = Piece->Bounds.SphereRadius * 2.f < 28.f;
	if (Surface == EMythSurface::Glow || bSmallPart)
	{
		Piece->SetCastShadow(false);
	}
	Piece->SetCullDistance(bSmallPart ? 5000.f : 12000.f);
	Piece->SetAffectDistanceFieldLighting(false);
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
	if (UMythCreatureAnimInstance* Creature = Cast<UMythCreatureAnimInstance>(AnimInstance))
	{
		// Creature skeletons only play their own clips (mannequin anims don't fit them).
		const USkeletalMesh* SkelMesh = Cast<USkeletalMesh>(GetMesh()->GetSkinnedAsset());
		if (SkelMesh && Sequence->GetSkeleton() == SkelMesh->GetSkeleton())
		{
			Creature->PlayAction(Sequence, DesiredDuration);
		}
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
	if (bCreatureBody)
	{
		// Imported materials have no dissolve: the body sinks into the ground instead.
		const float Sink = FMath::Clamp((Since - 6.f) / 2.5f, 0.f, 1.f);
		if (Sink > 0.f)
		{
			USkeletalMeshComponent* Body = GetMesh();
			if (Body && Body->IsVisible())
			{
				Body->SetSimulatePhysics(false);
				const FVector Base = Body->GetRelativeLocation();
				Body->SetRelativeLocation(FVector(Base.X, Base.Y, CreatureRestZ - 140.f * BodyScale * Sink * Sink));
				if (Sink >= 1.f)
				{
					Body->SetVisibility(false, true);
				}
			}
		}
		return;
	}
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

// ---------------------------------------------------------------------------
// Imported creature bodies (Content/Myth/Creatures/<Id>)
// ---------------------------------------------------------------------------

FName AMythEnemy::GetCreatureId() const
{
	switch (EnemyRole)
	{
	case EMythEnemyRole::Shooter: return TEXT("Sentinel");
	case EMythEnemyRole::Tank: return TEXT("Chthonian");
	case EMythEnemyRole::Flyer: return TEXT("Harpy");
	case EMythEnemyRole::Caster: return TEXT("ScarabPriest");
	case EMythEnemyRole::Summoner: return TEXT("Navka");
	case EMythEnemyRole::Shieldbearer: return TEXT("Draugr");
	case EMythEnemyRole::Boss: return TEXT("Ushumgal");
	default: return TEXT("Worker");
	}
}

bool AMythEnemy::SetupCreatureBody()
{
	const FName Id = GetCreatureId();
	const FMythCreatureProfile* Profile = MythCreatures::Find(Id);
	FMythCreatureAssets Assets;
	if (!Profile || !MythCreatures::LoadAssets(Id, Assets))
	{
		return false;
	}

	const float HalfHeight = GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	const float Height = Profile->TargetHeight > 0.f ? Profile->TargetHeight : HalfHeight * 2.f * 0.98f;
	const FBox Bounds = Assets.Mesh->GetImportedBounds().GetBox();
	const float MeshHeight = FMath::Max(Bounds.Max.Z - Bounds.Min.Z, 1.f);
	const float MeshScale = Height / MeshHeight;
	// Offsets in the look code are authored for a 180 cm body.
	BodyScale = Height / 180.f;

	USkeletalMeshComponent* Body = GetMesh();
	Body->SetSkeletalMesh(Assets.Mesh);
	Body->SetRelativeScale3D(FVector(MeshScale));
	Body->SetRelativeRotation(FRotator(0.f, Profile->MeshYaw, 0.f));
	// Feet on the bottom of the capsule.
	CreatureRestZ = -HalfHeight - Bounds.Min.Z * MeshScale + Profile->MeshOffset.Z;
	Body->SetRelativeLocation(FVector(Profile->MeshOffset.X, Profile->MeshOffset.Y, CreatureRestZ));
	CacheInitialMeshOffset(Body->GetRelativeLocation(), Body->GetRelativeRotation());
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetCollisionObjectType(ECC_PhysicsBody);
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	// Distant bodies animate at a lower rate (interpolated): a crowd no longer costs a full update each.
	Body->bEnableUpdateRateOptimizations = true;
	Body->SetVisibility(true);
	Body->SetCastShadow(true);
	Body->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	Body->SetAnimInstanceClass(UMythCreatureAnimInstance::StaticClass());
	if (UMythCreatureAnimInstance* Anim = Cast<UMythCreatureAnimInstance>(Body->GetAnimInstance()))
	{
		Anim->InitCreature(*Profile, Assets.Clips);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("MythEnemy: creature anim instance missing on %s"), *Id.ToString());
	}

	BodyMesh->SetVisibility(false);
	HeadMesh->SetVisibility(false);
	BodyMesh->SetCastShadow(false);
	HeadMesh->SetCastShadow(false);
	bCreatureBody = true;
	return true;
}

void AMythEnemy::BuildCreatureLook()
{
	const FMythCreatureProfile* Profile = MythCreatures::Find(GetCreatureId());
	const USkeletalMesh* SkelMesh = GetMesh() ? Cast<USkeletalMesh>(GetMesh()->GetSkinnedAsset()) : nullptr;
	if (!Profile || !SkelMesh)
	{
		return;
	}
	const FReferenceSkeleton& RefSkeleton = SkelMesh->GetRefSkeleton();
	const FName HeadBone = MythCreatures::FindFirstBone(RefSkeleton, Profile->HeadBones);
	const FName ChestBone = MythCreatures::FindFirstBone(RefSkeleton, Profile->ChestBones);
	const FName WeakBone = MythCreatures::FindFirstBone(RefSkeleton, Profile->WeakPointBones);

	// Invisible hitboxes ride the chest and the head; the weak point glows where the profile says.
	if (!ChestBone.IsNone())
	{
		AttachToBone(BodyMesh, ChestBone, FVector(0.f, 0.f, -14.f), FRotator::ZeroRotator, FVector(0.55f, 0.6f, 1.15f) * BodyScale);
	}
	if (!HeadBone.IsNone())
	{
		AttachToBone(HeadMesh, HeadBone, FVector(2.f, 0.f, 6.f), FRotator::ZeroRotator, FVector(0.32f) * BodyScale);
	}
	if (!WeakBone.IsNone())
	{
		AttachToBone(WeakPoint, WeakBone, Profile->WeakPointOffset, FRotator::ZeroRotator, WeakPoint->GetRelativeScale3D() * Profile->WeakPointScale);
	}

	// Everything else of the primitive look (wings, skirts, hats, armor) stays hidden:
	// the model brings its own. Subclasses re-enable the pieces gameplay needs.
	TArray<UStaticMeshComponent*> Parts;
	GetComponents<UStaticMeshComponent>(Parts);
	for (UStaticMeshComponent* Part : Parts)
	{
		if (Part && Part != BodyMesh && Part != HeadMesh && Part != WeakPoint)
		{
			Part->SetVisibility(false);
			Part->SetCastShadow(false);
			Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
}

float AMythEnemy::PlayCreatureClip(const TArray<FName>& Candidates, float DesiredDuration, bool bRandom, bool bHold)
{
	UMythCreatureAnimInstance* Anim = (bCreatureBody && GetMesh()) ? Cast<UMythCreatureAnimInstance>(GetMesh()->GetAnimInstance()) : nullptr;
	if (!Anim)
	{
		return 0.f;
	}
	TArray<UAnimSequence*, TInlineAllocator<4>> Found;
	for (const FName& Name : Candidates)
	{
		if (UAnimSequence* Clip = Anim->GetClip(Name))
		{
			Found.Add(Clip);
			if (!bRandom)
			{
				break;
			}
		}
	}
	if (Found.Num() == 0)
	{
		return 0.f;
	}
	UAnimSequence* Clip = Found[FMath::RandRange(0, Found.Num() - 1)];
	return Anim->PlayAction(Clip, DesiredDuration, 0.12f, bHold ? 0.f : 0.2f, bHold);
}

FName AMythEnemy::ResolveBone(FName Bone) const
{
	if (!bCreatureBody)
	{
		return Bone;
	}
	const USkeletalMesh* SkelMesh = GetMesh() ? Cast<USkeletalMesh>(GetMesh()->GetSkinnedAsset()) : nullptr;
	if (!SkelMesh)
	{
		return Bone;
	}
	const FReferenceSkeleton& RefSkeleton = SkelMesh->GetRefSkeleton();
	if (RefSkeleton.FindBoneIndex(Bone) != INDEX_NONE)
	{
		return Bone;
	}

	// Mannequin names used by the look code -> Mixamo rig names.
	static const TCHAR* const MannequinToMixamo[][2] = {
		{ TEXT("pelvis"), TEXT("Hips") },
		{ TEXT("spine_01"), TEXT("Spine") },
		{ TEXT("spine_02"), TEXT("Spine1") },
		{ TEXT("spine_03"), TEXT("Spine2") },
		{ TEXT("spine_04"), TEXT("Spine2") },
		{ TEXT("spine_05"), TEXT("Spine2") },
		{ TEXT("neck_01"), TEXT("Neck") },
		{ TEXT("head"), TEXT("Head") },
		{ TEXT("clavicle_l"), TEXT("LeftShoulder") },
		{ TEXT("clavicle_r"), TEXT("RightShoulder") },
		{ TEXT("upperarm_l"), TEXT("LeftArm") },
		{ TEXT("upperarm_r"), TEXT("RightArm") },
		{ TEXT("lowerarm_l"), TEXT("LeftForeArm") },
		{ TEXT("lowerarm_r"), TEXT("RightForeArm") },
		{ TEXT("hand_l"), TEXT("LeftHand") },
		{ TEXT("hand_r"), TEXT("RightHand") },
		{ TEXT("thigh_l"), TEXT("LeftUpLeg") },
		{ TEXT("thigh_r"), TEXT("RightUpLeg") },
		{ TEXT("calf_l"), TEXT("LeftLeg") },
		{ TEXT("calf_r"), TEXT("RightLeg") },
		{ TEXT("foot_l"), TEXT("LeftFoot") },
		{ TEXT("foot_r"), TEXT("RightFoot") },
	};
	for (const auto& Pair : MannequinToMixamo)
	{
		if (Bone == FName(Pair[0]))
		{
			const FName Found = MythCreatures::FindBone(RefSkeleton, FName(Pair[1]));
			if (!Found.IsNone())
			{
				return Found;
			}
			break;
		}
	}
	const FName Loose = MythCreatures::FindBone(RefSkeleton, Bone);
	if (!Loose.IsNone())
	{
		return Loose;
	}
	const FName Hips = MythCreatures::FindHipsBone(RefSkeleton);
	return Hips.IsNone() ? Bone : Hips;
}

// ---------------------------------------------------------------------------
// Significance (cost control for crowds)
// ---------------------------------------------------------------------------

void AMythEnemy::ApplySignificance(int32 Tier, bool bAllowGlowLight)
{
	if (bAllowGlowLight != bGlowLightAllowed)
	{
		bGlowLightAllowed = bAllowGlowLight;
		if (WeakPointGlow)
		{
			WeakPointGlow->SetVisibility(bAllowGlowLight);
		}
	}

	Tier = FMath::Clamp(Tier, 0, 2);
	if (Tier == SignificanceTier)
	{
		return;
	}
	SignificanceTier = Tier;

	// Off screen and far away the pose keeps ticking (timings, notifies) but bones are not refreshed.
	if (bSkeletal)
	{
		if (USkeletalMeshComponent* Body = GetMesh())
		{
			Body->VisibilityBasedAnimTickOption = Tier >= 2
				? EVisibilityBasedAnimTickOption::AlwaysTickPose
				: EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		}
	}

	if (Tier >= 2)
	{
		for (UStaticMeshComponent* Piece : Decorations)
		{
			if (Piece && Piece->CastShadow)
			{
				Piece->SetCastShadow(false);
				ShadowsSuspended.Add(Piece);
			}
		}
	}
	else if (ShadowsSuspended.Num() > 0)
	{
		for (const TWeakObjectPtr<UStaticMeshComponent>& Piece : ShadowsSuspended)
		{
			if (UStaticMeshComponent* Restored = Piece.Get())
			{
				Restored->SetCastShadow(true);
			}
		}
		ShadowsSuspended.Reset();
	}
}

#undef LOCTEXT_NAMESPACE
