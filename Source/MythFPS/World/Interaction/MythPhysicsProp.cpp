#include "World/Interaction/MythPhysicsProp.h"
#include "World/Interaction/MythPickup.h"
#include "World/MythIchorPool.h"
#include "World/MythFireSubsystem.h"
#include "Player/MythCharacter.h"
#include "Player/MythInteractionComponent.h"
#include "Combat/MythCombatStatics.h"
#include "Combat/MythDamageTypes.h"
#include "Combat/MythHealthComponent.h"
#include "Core/MythFx.h"
#include "Core/MythVisuals.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "Perception/AISense_Hearing.h"
#include "Engine/DamageEvents.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "MythPhysicsProp"

namespace
{
	struct FPropSpec
	{
		float Mass;
		float Health;
		float PlateWeight;
		float ThrowScale;
		float ImpactDamage;
		float ShatterSpeed; // 0 = never shatters on impact
	};

	FPropSpec GetSpec(EMythPropKind Kind)
	{
		switch (Kind)
		{
		case EMythPropKind::Crate:      return { 30.f, 60.f, 40.f, 0.85f, 45.f, 0.f };
		case EMythPropKind::StoneBlock: return { 90.f, 1.0e6f, 120.f, 0.5f, 80.f, 0.f };
		case EMythPropKind::IchorJar:   return { 14.f, 1.f, 15.f, 1.f, 20.f, 520.f };
		case EMythPropKind::FirePot:    return { 7.f, 1.f, 5.f, 1.1f, 12.f, 420.f };
		case EMythPropKind::Boulder:    return { 900.f, 1.0e6f, 500.f, 0.f, 260.f, 0.f };
		}
		return { 20.f, 1.f, 10.f, 1.f, 20.f, 0.f };
	}

	const FLinearColor ClayColor(0.55f, 0.27f, 0.13f);
	const FLinearColor PotColor(0.12f, 0.08f, 0.06f);
}

AMythPhysicsProp::AMythPhysicsProp()
{
	PrimaryActorTick.bCanEverTick = true;

	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetCollisionProfileName(TEXT("PhysicsActor"));
	Body->SetNotifyRigidBodyCollision(true);
	Body->SetMobility(EComponentMobility::Movable);
	RootComponent = Body;

	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(Body);
	Glow->SetCastShadows(false);
	Glow->SetIntensity(0.f);
	Glow->SetAttenuationRadius(260.f);
}

void AMythPhysicsProp::BeginPlay()
{
	Super::BeginPlay();
	const FPropSpec Spec = GetSpec(Kind);
	Health = Spec.Health;
	BuildLook();

	Body->SetMassOverrideInKg(NAME_None, Spec.Mass, true);
	Body->SetLinearDamping(Kind == EMythPropKind::Boulder ? 0.02f : 0.15f);
	Body->SetAngularDamping(Kind == EMythPropKind::Boulder ? 0.05f : 0.6f);
	Body->OnComponentHit.AddDynamic(this, &AMythPhysicsProp::HandleHit);

	bFrozen = bStartFrozen;
	Body->SetSimulatePhysics(!bFrozen);
}

UStaticMeshComponent* AMythPhysicsProp::AddDetail(UStaticMesh* Mesh, const FVector& Location, const FVector& SizeCm, const FRotator& Rotation, EMythSurface Surface, const FLinearColor& Color)
{
	// Details are children of the simulated body, sized in world centimetres.
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
	Part->SetStaticMesh(Mesh);
	Part->SetupAttachment(Body);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetAbsolute(false, false, true);
	Part->SetRelativeLocation(Location);
	Part->SetRelativeRotation(Rotation);
	Part->SetWorldScale3D(SizeCm / 100.f);
	Part->RegisterComponent();
	AddInstanceComponent(Part);
	MythVisuals::Paint(Part, Surface, Color);
	return Part;
}

void AMythPhysicsProp::BuildLook()
{
	// Body scale = size / 100 (engine shapes are 1 m). Detail offsets are in body-local units,
	// so they are divided by the body scale.
	switch (Kind)
	{
	case EMythPropKind::Crate:
	{
		const float S = 0.7f;
		Body->SetStaticMesh(MythVisuals::Cube());
		Body->SetWorldScale3D(FVector(S));
		MythVisuals::Paint(Body, EMythSurface::Wood, MythPalette::Wood * 1.15f);
		AddDetail(MythVisuals::Cube(), FVector(0.f, 0.f, 0.f), FVector(72.f, 12.f, 72.f), FRotator::ZeroRotator, EMythSurface::Bronze, MythPalette::Bronze);
		AddDetail(MythVisuals::Cube(), FVector(0.f, 0.f, 0.f), FVector(12.f, 72.f, 72.f), FRotator::ZeroRotator, EMythSurface::Bronze, MythPalette::Bronze * 0.8f);
		AddDetail(MythVisuals::Cube(), FVector(0.f, 0.f, 0.f), FVector(72.f, 72.f, 8.f), FRotator::ZeroRotator, EMythSurface::Wood, MythPalette::Wood * 0.8f);
		break;
	}
	case EMythPropKind::StoneBlock:
	{
		const float S = 0.65f;
		Body->SetStaticMesh(MythVisuals::Cube());
		Body->SetWorldScale3D(FVector(S));
		MythVisuals::Paint(Body, EMythSurface::Stone, MythPalette::MarbleDark * 1.1f);
		// A carved ichor rune marks it as a "weight" for plates.
		AddDetail(MythVisuals::Cube(), FVector(0.f, 0.f, 50.5f), FVector(30.f, 6.f, 1.f), FRotator::ZeroRotator, EMythSurface::Glow, MythPalette::Ichor * 3.f);
		AddDetail(MythVisuals::Cube(), FVector(0.f, 0.f, 50.5f), FVector(6.f, 30.f, 1.f), FRotator::ZeroRotator, EMythSurface::Glow, MythPalette::Ichor * 3.f);
		AddDetail(MythVisuals::Cube(), FVector(50.5f, 0.f, 0.f), FVector(1.f, 22.f, 22.f), FRotator(0.f, 0.f, 45.f), EMythSurface::Glow, MythPalette::Ichor * 2.f);
		Glow->SetLightColor(MythPalette::Ichor);
		Glow->SetIntensity(400.f);
		Glow->SetRelativeLocation(FVector(0.f, 0.f, 80.f));
		break;
	}
	case EMythPropKind::IchorJar:
	{
		Body->SetStaticMesh(MythVisuals::Sphere());
		Body->SetWorldScale3D(FVector(0.5f, 0.5f, 0.62f));
		MythVisuals::Paint(Body, EMythSurface::Stone, ClayColor);
		AddDetail(MythVisuals::Cylinder(), FVector(0.f, 0.f, 50.f), FVector(16.f, 16.f, 18.f), FRotator::ZeroRotator, EMythSurface::Stone, ClayColor * 0.9f);
		AddDetail(MythVisuals::Cylinder(), FVector(0.f, 0.f, 0.f), FVector(52.f, 52.f, 7.f), FRotator::ZeroRotator, EMythSurface::Glow, MythPalette::Ichor * 3.f);
		AddDetail(MythVisuals::Cylinder(), FVector(0.f, 0.f, 64.f), FVector(18.f, 18.f, 4.f), FRotator::ZeroRotator, EMythSurface::Glow, MythPalette::Ichor * 4.f);
		Glow->SetLightColor(MythPalette::Ichor);
		Glow->SetIntensity(1500.f);
		break;
	}
	case EMythPropKind::FirePot:
	{
		Body->SetStaticMesh(MythVisuals::Sphere());
		Body->SetWorldScale3D(FVector(0.38f));
		MythVisuals::Paint(Body, EMythSurface::Stone, PotColor);
		AddDetail(MythVisuals::Cylinder(), FVector(0.f, 0.f, 52.f), FVector(12.f, 12.f, 10.f), FRotator::ZeroRotator, EMythSurface::Stone, PotColor);
		AddDetail(MythVisuals::Cone(), FVector(0.f, 0.f, 75.f), FVector(6.f, 6.f, 12.f), FRotator::ZeroRotator, EMythSurface::Glow, MythPalette::Ember * 6.f);
		AddDetail(MythVisuals::Cube(), FVector(0.f, 0.f, 0.f), FVector(39.f, 4.f, 30.f), FRotator(0.f, 0.f, 0.f), EMythSurface::Glow, MythPalette::Ember * 2.f);
		Glow->SetLightColor(MythPalette::Ember);
		Glow->SetIntensity(1200.f);
		Glow->SetRelativeLocation(FVector(0.f, 0.f, 90.f));
		break;
	}
	case EMythPropKind::Boulder:
	{
		Body->SetStaticMesh(MythVisuals::Sphere());
		Body->SetWorldScale3D(FVector(1.8f));
		MythVisuals::Paint(Body, EMythSurface::Rock, FLinearColor(0.32f, 0.29f, 0.26f));
		// Bronze bands of the Guild: it was meant to be a trap from the start.
		AddDetail(MythVisuals::Cylinder(), FVector::ZeroVector, FVector(184.f, 184.f, 14.f), FRotator(90.f, 0.f, 0.f), EMythSurface::Bronze, MythPalette::Bronze);
		AddDetail(MythVisuals::Cylinder(), FVector::ZeroVector, FVector(184.f, 184.f, 14.f), FRotator(0.f, 0.f, 90.f), EMythSurface::Bronze, MythPalette::Bronze * 0.8f);
		break;
	}
	}
}

FText AMythPhysicsProp::GetDisplayName() const
{
	switch (Kind)
	{
	case EMythPropKind::Crate:      return LOCTEXT("Crate", "Ящик Гильдии");
	case EMythPropKind::StoneBlock: return LOCTEXT("Stone", "Тёсаный камень");
	case EMythPropKind::IchorJar:   return LOCTEXT("Jar", "Кувшин с ихором");
	case EMythPropKind::FirePot:    return LOCTEXT("Pot", "Горшок греческого огня");
	case EMythPropKind::Boulder:    return LOCTEXT("Boulder", "Валун в бронзовых обручах");
	}
	return FText::GetEmpty();
}

FText AMythPhysicsProp::GetUsageHint() const
{
	switch (Kind)
	{
	case EMythPropKind::Crate:      return LOCTEXT("CrateHint", "Поставьте ящики друг на друга, чтобы забраться выше. Бросок ранит врага, удар разбивает ящик.");
	case EMythPropKind::StoneBlock: return LOCTEXT("StoneHint", "Тяжёлый: прижимает нажимные плиты. Бросок оглушает врага.");
	case EMythPropKind::IchorJar:   return LOCTEXT("JarHint", "Разбивается о землю в лужу ихора. Подожгите её (Q или ихоровый болт), и она взорвётся.");
	case EMythPropKind::FirePot:    return LOCTEXT("PotHint", "Взрывается пламенем при ударе: поджигает врагов, траву, жаровни и лужи ихора.");
	case EMythPropKind::Boulder:    return LOCTEXT("BoulderHint", "Его держит клин. Выбейте клин, и валун покатится.");
	}
	return FText::GetEmpty();
}

float AMythPhysicsProp::GetPlateWeight() const { return GetSpec(Kind).PlateWeight; }
float AMythPhysicsProp::GetThrowSpeedScale() const { return GetSpec(Kind).ThrowScale; }

bool AMythPhysicsProp::CanBeGrabbed() const
{
	return Kind != EMythPropKind::Boulder && !bShattered && !bFrozen && !bHeld;
}

FText AMythPhysicsProp::GetInteractionPrompt_Implementation(APawn* InteractingPawn) const
{
	if (Kind == EMythPropKind::Boulder)
	{
		return FText::Format(LOCTEXT("TooHeavy", "{0}: слишком тяжёлый"), GetDisplayName());
	}
	return FText::Format(LOCTEXT("Lift", "[E] Поднять: {0}"), GetDisplayName());
}

bool AMythPhysicsProp::CanInteract_Implementation(APawn* InteractingPawn) const
{
	return CanBeGrabbed();
}

void AMythPhysicsProp::Interact_Implementation(APawn* InteractingPawn)
{
	if (AMythCharacter* Hero = Cast<AMythCharacter>(InteractingPawn))
	{
		if (UMythInteractionComponent* Interaction = Hero->GetInteraction())
		{
			Interaction->BeginHold(this);
		}
	}
}

void AMythPhysicsProp::NotifyGrabbed(APawn* Holder)
{
	bHeld = true;
	HeldBy = Holder;
	GetWorldTimerManager().ClearTimer(CollisionTimer);
	// Never let the heroine stand on (or be pushed by) what she carries.
	Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Body->WakeAllRigidBodies();
}

void AMythPhysicsProp::NotifyReleased(APawn* Holder, bool bThrown)
{
	bHeld = false;
	HeldBy = nullptr;
	ReleaseTime = GetWorld()->GetTimeSeconds();
	if (bThrown)
	{
		ThrownBy = Holder;
		ThrowTime = ReleaseTime;
	}
	GetWorldTimerManager().SetTimer(CollisionTimer, this, &AMythPhysicsProp::RestorePawnCollision, bThrown ? 0.25f : 0.6f, false);
}

void AMythPhysicsProp::RestorePawnCollision()
{
	if (!bHeld && Body)
	{
		Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	}
}

void AMythPhysicsProp::Unfreeze(const FVector& VelocityChange, AController* InInstigator)
{
	if (!bFrozen)
	{
		return;
	}
	bFrozen = false;
	TrapInstigator = InInstigator;
	ThrowTime = GetWorld()->GetTimeSeconds();
	Body->SetSimulatePhysics(true);
	Body->AddImpulse(VelocityChange, NAME_None, true);
	if (Kind == EMythPropKind::Boulder)
	{
		// Roll forward: spin around the axis perpendicular to the push.
		const FVector Axis = FVector::CrossProduct(FVector::UpVector, VelocityChange.GetSafeNormal2D());
		Body->SetPhysicsAngularVelocityInDegrees(Axis * FMath::RadiansToDegrees(VelocityChange.Size2D() / 90.f), false);
		SetLifeSpan(30.f);
	}
}

AController* AMythPhysicsProp::GetCreditedController() const
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (ThrownBy.IsValid() && Now - ThrowTime < 6.f)
	{
		return ThrownBy->GetController();
	}
	return TrapInstigator.Get();
}

FVector AMythPhysicsProp::FindGround(const FVector& From) const
{
	FHitResult Ground;
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MythPropGround), false, this);
	if (GetWorld()->LineTraceSingleByObjectType(Ground, From + FVector(0.f, 0.f, 50.f), From - FVector(0.f, 0.f, 600.f), Objects, Params))
	{
		return Ground.ImpactPoint;
	}
	return From;
}

void AMythPhysicsProp::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (Body->IsSimulatingPhysics())
	{
		LastVelocity = Body->GetPhysicsLinearVelocity();
	}
	if (Kind == EMythPropKind::FirePot)
	{
		Glow->SetIntensity(1000.f + 500.f * FMath::Sin(Age * 23.f) * FMath::Sin(Age * 7.f));
	}
	if (GetActorLocation().Z < -4000.f)
	{
		Destroy(); // fell off the cliff
	}
}

void AMythPhysicsProp::HandleHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	if (bShattered || bHeld || Age < 0.3f)
	{
		return;
	}
	const FPropSpec Spec = GetSpec(Kind);
	const float Speed = LastVelocity.Size();
	const float Now = GetWorld()->GetTimeSeconds();

	// Hurt whatever the object slams into.
	const bool bJustReleasedByVictim = OtherActor && OtherActor == ThrownBy.Get() && Now - ThrowTime < 1.f;
	const bool bDamageable = OtherActor && OtherActor != this && (Cast<APawn>(OtherActor) || OtherActor->FindComponentByClass<UMythHealthComponent>());
	if (bDamageable && !bJustReleasedByVictim && Speed > 450.f && !(OtherActor == LastVictim.Get() && Now - LastVictimTime < 0.5f))
	{
		const float Damage = Spec.ImpactDamage * FMath::Clamp((Speed - 350.f) / 1000.f, 0.15f, 2.2f);
		LastVictim = OtherActor;
		LastVictimTime = Now;
		MythCombat::DealPointDamage(this, GetCreditedController(), Hit, LastVelocity.GetSafeNormal(), Damage, 1.5f, UMythDamageType_Physical::StaticClass(), 0.f);
		if (ACharacter* Victim = Cast<ACharacter>(OtherActor))
		{
			const float Push = FMath::Clamp(Spec.Mass * Speed * 0.012f, 250.f, 1400.f);
			Victim->LaunchCharacter(LastVelocity.GetSafeNormal2D() * Push + FVector(0.f, 0.f, 220.f), true, true);
		}
		AMythBurst::Spawn(GetWorld(), Hit.ImpactPoint, MythPalette::DivineGold, 35.f, 0.2f, 4000.f);
	}

	if (Spec.ShatterSpeed > 0.f && Speed > Spec.ShatterSpeed)
	{
		Shatter(GetCreditedController());
	}
	else if (Kind == EMythPropKind::Crate && Speed > 1500.f)
	{
		Shatter(GetCreditedController());
	}
	else if (Speed > 500.f && Now - ReleaseTime > 0.1f)
	{
		UAISense_Hearing::ReportNoiseEvent(GetWorld(), GetActorLocation(), 0.5f, ThrownBy.Get(), 1500.f);
	}
}

float AMythPhysicsProp::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (bShattered || DamageCauser == this)
	{
		return Applied;
	}
	const UClass* Type = DamageEvent.DamageTypeClass;
	const bool bFiery = Type && (Type->IsChildOf(UMythDamageType_Fire::StaticClass()) || Type->IsChildOf(UMythDamageType_Explosive::StaticClass()));
	Health -= DamageAmount;
	if (Kind == EMythPropKind::IchorJar && (bFiery || Health <= 0.f))
	{
		Shatter(EventInstigator, bFiery);
	}
	else if (Kind == EMythPropKind::FirePot && (bFiery || Health <= 0.f))
	{
		Shatter(EventInstigator);
	}
	else if (Kind == EMythPropKind::Crate && (Health <= 0.f || (bFiery && DamageAmount > 40.f)))
	{
		Shatter(EventInstigator);
	}
	return Applied;
}

void AMythPhysicsProp::Shatter(AController* InInstigator, bool bIgnite)
{
	if (bShattered || Kind == EMythPropKind::StoneBlock || Kind == EMythPropKind::Boulder)
	{
		return;
	}
	bShattered = true;
	UWorld* World = GetWorld();
	const FVector Location = GetActorLocation();

	// Drop out of the heroine's hands first.
	if (bHeld && HeldBy.IsValid())
	{
		if (AMythCharacter* Hero = Cast<AMythCharacter>(HeldBy.Get()))
		{
			Hero->GetInteraction()->Drop();
		}
	}

	switch (Kind)
	{
	case EMythPropKind::IchorJar:
	{
		AMythBurst::Spawn(World, Location, MythPalette::Ichor, 90.f, 0.3f, 12000.f);
		const FVector Ground = FindGround(Location);
		AMythIchorPool* Pool = World->SpawnActorDeferred<AMythIchorPool>(AMythIchorPool::StaticClass(), FTransform(Ground + FVector(0.f, 0.f, 2.f)), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Pool)
		{
			Pool->Radius = 150.f;
			Pool->FinishSpawning(FTransform(Ground + FVector(0.f, 0.f, 2.f)));
			if (bIgnite)
			{
				Pool->Ignite(InInstigator);
			}
		}
		break;
	}
	case EMythPropKind::FirePot:
	{
		const FVector Ground = FindGround(Location);
		AMythBurst::Spawn(World, Location, MythPalette::Ember, 260.f, 0.45f, 60000.f);
		UGameplayStatics::ApplyRadialDamage(World, 35.f, Location, 300.f, UMythDamageType_Fire::StaticClass(), TArray<AActor*>{ this }, this, InInstigator, true, ECC_Visibility);

		// Everything caught in the splash keeps burning.
		TArray<FOverlapResult> Overlaps;
		World->OverlapMultiByObjectType(Overlaps, Location, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(300.f));
		TSet<AActor*> Burned;
		for (const FOverlapResult& Overlap : Overlaps)
		{
			AActor* Victim = Overlap.GetActor();
			if (Victim && !Burned.Contains(Victim))
			{
				Burned.Add(Victim);
				if (UMythHealthComponent* VictimHealth = Victim->FindComponentByClass<UMythHealthComponent>())
				{
					VictimHealth->ApplyBurn(12.f, 4.f, InInstigator, this);
				}
			}
		}
		if (UMythFireSubsystem* Fire = UMythFireSubsystem::Get(this))
		{
			Fire->IgniteAt(Ground, 380.f, InInstigator);
		}
		if (AMythFlame* Flame = AMythFlame::Spawn(World, Ground, 90.f))
		{
			Flame->SetLifeSpan(7.f);
			FTimerHandle Unused;
			World->GetTimerManager().SetTimer(Unused, FTimerDelegate::CreateWeakLambda(Flame, [Flame]() { Flame->Extinguish(1.5f); }), 5.f, false);
		}
		UAISense_Hearing::ReportNoiseEvent(World, Location, 1.f, InInstigator ? InInstigator->GetPawn() : nullptr, 3000.f);
		break;
	}
	case EMythPropKind::Crate:
	{
		AMythBurst::Spawn(World, Location, MythPalette::Wood, 70.f, 0.3f, 2000.f);
		for (int32 Index = 0; Index < 4; ++Index)
		{
			AMythBurst::Spawn(World, Location + FMath::VRand() * 35.f, MythPalette::Wood * 0.8f, 25.f, 0.25f, 0.f);
		}
		MythLoot::SpawnBreakableLoot(World, Location - FVector(0.f, 0.f, 30.f), true);
		UAISense_Hearing::ReportNoiseEvent(World, Location, 0.7f, InInstigator ? InInstigator->GetPawn() : nullptr, 2000.f);
		break;
	}
	default:
		break;
	}

	Destroy();
}

#undef LOCTEXT_NAMESPACE
