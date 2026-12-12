#include "World/Interaction/MythTraps.h"
#include "World/Interaction/MythMechanisms.h"
#include "World/Interaction/MythPhysicsProp.h"
#include "World/MythFireSubsystem.h"
#include "Combat/MythHealthComponent.h"
#include "Combat/MythDamageTypes.h"
#include "Core/MythFx.h"
#include "Core/MythVisuals.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Perception/AISense_Hearing.h"
#include "Engine/DamageEvents.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "MythTraps"

namespace
{
	AController* HeroController(const UObject* Context)
	{
		return UGameplayStatics::GetPlayerController(Context, 0);
	}

	TArray<AActor*> PawnsInBox(UWorld* World, const FVector& Center, const FQuat& Rotation, const FVector& HalfExtent)
	{
		TArray<FOverlapResult> Overlaps;
		World->OverlapMultiByObjectType(Overlaps, Center, Rotation, FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeBox(HalfExtent));
		TArray<AActor*> Result;
		for (const FOverlapResult& Overlap : Overlaps)
		{
			AActor* Actor = Overlap.GetActor();
			if (Actor && Cast<APawn>(Actor))
			{
				Result.AddUnique(Actor);
			}
		}
		return Result;
	}
}

// ---------------------------------------------------------------------------
// Spike trap
// ---------------------------------------------------------------------------

AMythSpikeTrap::AMythSpikeTrap()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	SpikeRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SpikeRoot"));
	SpikeRoot->SetupAttachment(Root);
	SpikeRoot->SetRelativeLocation(FVector(0.f, 0.f, -62.f));
	WarningLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("WarningLight"));
	WarningLight->SetupAttachment(Root);
	WarningLight->SetRelativeLocation(FVector(0.f, 0.f, 50.f));
	WarningLight->SetLightColor(FLinearColor(1.f, 0.25f, 0.1f));
	WarningLight->SetAttenuationRadius(320.f);
	WarningLight->SetIntensity(0.f);
	WarningLight->SetCastShadows(false);
}

void AMythSpikeTrap::BeginPlay()
{
	Super::BeginPlay();
	const float S = PlateSize;
	MythMechanismParts::Add(this, Root, MythVisuals::Cube(), FVector(0.f, 0.f, 4.f), FVector(S, S, 8.f), FRotator::ZeroRotator, EMythSurface::Bronze, MythPalette::Bronze * 0.45f, true);
	MythMechanismParts::Add(this, Root, MythVisuals::Cube(), FVector(0.f, 0.f, 8.5f), FVector(S - 30.f, S - 30.f, 1.f), FRotator::ZeroRotator, EMythSurface::Plain, MythPalette::Soot, false);
	// Rust-red rim: readable as "danger" once the player has met one.
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const FRotator Yaw(0.f, Index * 90.f, 0.f);
		MythMechanismParts::Add(this, Root, MythVisuals::Cube(), Yaw.RotateVector(FVector(S * 0.5f - 6.f, 0.f, 9.f)), FVector(12.f, S, 3.f), Yaw, EMythSurface::Bronze, MythPalette::Rust, false);
	}
	const int32 Grid = 4;
	for (int32 X = 0; X < Grid; ++X)
	{
		for (int32 Y = 0; Y < Grid; ++Y)
		{
			const FVector Local((X - (Grid - 1) * 0.5f) * (S - 50.f) / (Grid - 1), (Y - (Grid - 1) * 0.5f) * (S - 50.f) / (Grid - 1), 30.f);
			MythMechanismParts::Add(this, SpikeRoot, MythVisuals::Cone(), Local, FVector(14.f, 14.f, 60.f), FRotator::ZeroRotator, EMythSurface::Bronze, MythPalette::Bronze * 1.3f, false);
		}
	}
}

void AMythSpikeTrap::SetSwitchedOn(bool bOn, AActor* Source)
{
	if (bOn)
	{
		Trigger(0.12f, HeroController(this));
	}
}

void AMythSpikeTrap::Trigger(float Delay, AController* InInstigator)
{
	if (State == EMythSpikeState::Extended || State == EMythSpikeState::Warning)
	{
		return;
	}
	PendingInstigator = InInstigator;
	State = EMythSpikeState::Warning;
	StateTime = 0.f;
	StateDuration = Delay;
}

void AMythSpikeTrap::Strike()
{
	UWorld* World = GetWorld();
	State = EMythSpikeState::Extended;
	StateTime = 0.f;
	StateDuration = 1.f;
	AController* Credit = PendingInstigator.IsValid() ? PendingInstigator.Get() : HeroController(this);
	for (AActor* Victim : PawnsInBox(World, GetActorLocation() + FVector(0.f, 0.f, 60.f), GetActorQuat(), FVector(PlateSize * 0.5f, PlateSize * 0.5f, 70.f)))
	{
		const bool bHero = Credit && Victim == Credit->GetPawn();
		UGameplayStatics::ApplyDamage(Victim, bHero ? Damage * 0.5f : Damage, bHero ? nullptr : Credit, this, UMythDamageType_Physical::StaticClass());
		if (ACharacter* Character = Cast<ACharacter>(Victim))
		{
			Character->LaunchCharacter(FVector(0.f, 0.f, 520.f), false, true);
		}
	}
	AMythBurst::Spawn(World, GetActorLocation() + FVector(0.f, 0.f, 30.f), MythPalette::Bronze, PlateSize * 0.45f, 0.2f, 0.f);
	UAISense_Hearing::ReportNoiseEvent(World, GetActorLocation(), 0.7f, nullptr, 1800.f);
}

void AMythSpikeTrap::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	StateTime += DeltaSeconds;
	float TargetZ = -62.f;
	switch (State)
	{
	case EMythSpikeState::Idle:
		CheckAccumulator += DeltaSeconds;
		if (bPressureTriggered && CheckAccumulator >= 0.1f)
		{
			CheckAccumulator = 0.f;
			if (PawnsInBox(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, 50.f), GetActorQuat(), FVector(PlateSize * 0.5f - 15.f, PlateSize * 0.5f - 15.f, 50.f)).Num() > 0)
			{
				Trigger(WarningTime, HeroController(this));
			}
		}
		break;
	case EMythSpikeState::Warning:
		TargetZ = -50.f;
		WarningLight->SetIntensity(6000.f * (0.5f + 0.5f * FMath::Sin(StateTime * 40.f)));
		if (StateTime >= StateDuration)
		{
			Strike();
		}
		break;
	case EMythSpikeState::Extended:
		TargetZ = 0.f;
		WarningLight->SetIntensity(0.f);
		if (StateTime >= StateDuration)
		{
			State = EMythSpikeState::Cooldown;
			StateTime = 0.f;
			StateDuration = 1.6f;
		}
		break;
	case EMythSpikeState::Cooldown:
		if (StateTime >= StateDuration)
		{
			State = EMythSpikeState::Idle;
		}
		break;
	}
	const float Speed = State == EMythSpikeState::Extended ? 1400.f : 160.f;
	const FVector Current = SpikeRoot->GetRelativeLocation();
	SpikeRoot->SetRelativeLocation(FVector(0.f, 0.f, FMath::FInterpConstantTo(Current.Z, TargetZ, DeltaSeconds, Speed)));
}

FText AMythSpikeTrap::GetInteractionPrompt_Implementation(APawn* InteractingPawn) const
{
	return LOCTEXT("SpikePrompt", "Шипы Гильдии: срабатывают под любым, кто наступит. Заманите врагов");
}

// ---------------------------------------------------------------------------
// Hanging brazier
// ---------------------------------------------------------------------------

AMythHangingBrazier::AMythHangingBrazier()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Health = CreateDefaultSubobject<UMythHealthComponent>(TEXT("Health"));
	Health->MaxHealth = 1.f;

	Chain = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Chain"));
	Chain->SetupAttachment(Root);
	Chain->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Chain->SetCastShadow(true);

	Bowl = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Bowl"));
	Bowl->SetupAttachment(Root);
	Bowl->SetCollisionProfileName(TEXT("BlockAllDynamic"));

	FireLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("FireLight"));
	FireLight->SetupAttachment(Bowl);
	FireLight->SetLightColor(MythPalette::Ember);
	FireLight->SetIntensity(9000.f);
	FireLight->SetAttenuationRadius(900.f);
	FireLight->SetCastShadows(true);
}

void AMythHangingBrazier::BeginPlay()
{
	Super::BeginPlay();
	const float H = HangHeight;
	const float BeamZ = H + 140.f;
	// Gallows: two timber posts and a crossbeam, out of the way of the fall.
	for (const float Y : { -170.f, 170.f })
	{
		MythMechanismParts::Add(this, Root, MythVisuals::Cube(), FVector(0.f, Y, BeamZ * 0.5f), FVector(26.f, 26.f, BeamZ), FRotator::ZeroRotator, EMythSurface::Wood, MythPalette::Wood, true);
		MythMechanismParts::Add(this, Root, MythVisuals::Cube(), FVector(0.f, Y, 10.f), FVector(60.f, 60.f, 20.f), FRotator::ZeroRotator, EMythSurface::Stone, MythPalette::MarbleDark, true);
	}
	MythMechanismParts::Add(this, Root, MythVisuals::Cube(), FVector(0.f, 0.f, BeamZ + 12.f), FVector(30.f, 400.f, 26.f), FRotator::ZeroRotator, EMythSurface::Wood, MythPalette::Wood * 0.9f, true);

	Chain->SetStaticMesh(MythVisuals::Cylinder());
	Chain->SetRelativeLocation(FVector(0.f, 0.f, (BeamZ + H + 30.f) * 0.5f));
	Chain->SetRelativeScale3D(FVector(0.07f, 0.07f, (BeamZ - H - 30.f) / 100.f));
	MythVisuals::Paint(Chain, EMythSurface::Bronze, MythPalette::Bronze * 0.7f);

	Bowl->SetStaticMesh(MythVisuals::Cylinder());
	Bowl->SetRelativeLocation(FVector(0.f, 0.f, H));
	Bowl->SetRelativeScale3D(FVector(1.1f, 1.1f, 0.45f));
	MythVisuals::Paint(Bowl, EMythSurface::Bronze, MythPalette::Bronze);
	FireLight->SetRelativeLocation(FVector(0.f, 0.f, 120.f));

	// Burning coals on top (glow parts follow the bowl when it falls).
	UStaticMeshComponent* Coals = NewObject<UStaticMeshComponent>(this);
	Coals->SetStaticMesh(MythVisuals::Sphere());
	Coals->SetupAttachment(Bowl);
	Coals->SetRelativeLocation(FVector(0.f, 0.f, 50.f));
	Coals->SetRelativeScale3D(FVector(0.85f, 0.85f, 0.5f));
	Coals->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Coals->SetCastShadow(false);
	Coals->RegisterComponent();
	AddInstanceComponent(Coals);
	MythVisuals::Paint(Coals, EMythSurface::Glow, MythPalette::Ember * 5.f);
	for (int32 Index = 0; Index < 3; ++Index)
	{
		UStaticMeshComponent* Tongue = NewObject<UStaticMeshComponent>(this);
		Tongue->SetStaticMesh(MythVisuals::Cone());
		Tongue->SetupAttachment(Bowl);
		const FRotator Yaw(0.f, Index * 120.f, 0.f);
		Tongue->SetRelativeLocation(Yaw.RotateVector(FVector(14.f, 0.f, 140.f)));
		Tongue->SetRelativeScale3D(FVector(0.3f, 0.3f, 1.4f - Index * 0.25f));
		Tongue->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Tongue->SetCastShadow(false);
		Tongue->RegisterComponent();
		AddInstanceComponent(Tongue);
		MythVisuals::Paint(Tongue, EMythSurface::Glow, FMath::Lerp(MythPalette::Ember, MythPalette::DivineGold, Index * 0.4f) * 6.f);
	}

	Health->OnDeath.AddDynamic(this, &AMythHangingBrazier::HandleChainBroken);
	Bowl->OnComponentHit.AddDynamic(this, &AMythHangingBrazier::HandleBowlHit);
}

float AMythHangingBrazier::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (bFallen)
	{
		return 0.f;
	}
	// Only the chain and the bowl react; shooting the posts does nothing.
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const UPrimitiveComponent* HitComponent = static_cast<const FPointDamageEvent&>(DamageEvent).HitInfo.GetComponent();
		if (HitComponent && HitComponent != Chain && HitComponent != Bowl)
		{
			return 0.f;
		}
	}
	return Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
}

void AMythHangingBrazier::HandleChainBroken(UMythHealthComponent* HealthComponent, AController* Killer)
{
	if (bFallen)
	{
		return;
	}
	bFallen = true;
	FallTime = Age;
	Breaker = Killer ? Killer : HeroController(this);
	Chain->SetVisibility(false);
	Chain->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Bowl->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	Bowl->SetCollisionProfileName(TEXT("PhysicsActor"));
	Bowl->SetNotifyRigidBodyCollision(true);
	Bowl->SetSimulatePhysics(true);
	Bowl->SetMassOverrideInKg(NAME_None, 60.f, true);
	Bowl->AddAngularImpulseInDegrees(FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), 0.f) * 4000.f, NAME_None, true);
	GetWorldTimerManager().SetTimer(EruptTimer, this, &AMythHangingBrazier::Erupt, 2.5f, false);
	AMythBurst::Spawn(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, HangHeight + 80.f), MythPalette::Bronze, 30.f, 0.2f, 0.f);
}

void AMythHangingBrazier::HandleBowlHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	if (bFallen && !bErupted && Age - FallTime > 0.12f)
	{
		Erupt();
	}
}

void AMythHangingBrazier::Erupt()
{
	if (bErupted)
	{
		return;
	}
	bErupted = true;
	GetWorldTimerManager().ClearTimer(EruptTimer);
	UWorld* World = GetWorld();
	const FVector Location = Bowl->GetComponentLocation();
	AController* Credit = Breaker.Get();

	UGameplayStatics::ApplyRadialDamageWithFalloff(World, FireDamage, FireDamage * 0.3f, Location, FireRadius * 0.4f, FireRadius, 1.f,
		UMythDamageType_Fire::StaticClass(), TArray<AActor*>{ this }, this, Credit, ECC_Visibility);
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps, Location, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(FireRadius));
	TSet<AActor*> Burned;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Victim = Overlap.GetActor();
		if (Victim && !Burned.Contains(Victim))
		{
			Burned.Add(Victim);
			if (UMythHealthComponent* VictimHealth = Victim->FindComponentByClass<UMythHealthComponent>())
			{
				VictimHealth->ApplyBurn(15.f, 5.f, Credit, this);
			}
		}
	}
	if (UMythFireSubsystem* Fire = UMythFireSubsystem::Get(this))
	{
		Fire->IgniteAt(Location, FireRadius * 1.3f, Credit);
	}
	AMythBurst::Spawn(World, Location + FVector(0.f, 0.f, 40.f), MythPalette::Ember, FireRadius * 0.7f, 0.55f, 90000.f);
	if (AMythFlame* Flame = AMythFlame::Spawn(World, Location, 130.f))
	{
		Flame->SetLifeSpan(10.f);
		FTimerHandle Unused;
		World->GetTimerManager().SetTimer(Unused, FTimerDelegate::CreateWeakLambda(Flame, [Flame]() { Flame->Extinguish(2.f); }), 7.5f, false);
	}
	UAISense_Hearing::ReportNoiseEvent(World, Location, 1.f, Credit ? Credit->GetPawn() : nullptr, 4000.f);
	FireLight->SetIntensity(0.f);
}

void AMythHangingBrazier::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (!bFallen)
	{
		// Slow swing on the chain and a living flame.
		const float Swing = 3.f * FMath::Sin(Age * 1.3f);
		Chain->SetRelativeRotation(FRotator(0.f, 0.f, Swing * 0.5f));
		Bowl->SetRelativeRotation(FRotator(0.f, Age * 6.f, Swing * 0.3f));
		FireLight->SetIntensity(9000.f * (0.85f + 0.15f * FMath::Sin(Age * 17.f) * FMath::Sin(Age * 5.3f)));
	}
	else if (bErupted)
	{
		SetActorTickEnabled(false);
	}
}

FText AMythHangingBrazier::GetInteractionPrompt_Implementation(APawn* InteractingPawn) const
{
	return bFallen ? FText::GetEmpty()
		: LOCTEXT("BrazierPrompt", "Подвесная жаровня: выстрелите в цепь, когда под ней враги");
}

// ---------------------------------------------------------------------------
// Boulder trap
// ---------------------------------------------------------------------------

AMythBoulderTrap::AMythBoulderTrap()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Wedge = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Wedge"));
	Wedge->SetupAttachment(Root);
	Wedge->SetCollisionProfileName(TEXT("BlockAllDynamic"));
}

void AMythBoulderTrap::BeginPlay()
{
	Super::BeginPlay();
	// The wedge sits in front of the boulder (forward = roll direction).
	Wedge->SetStaticMesh(MythVisuals::Cube());
	Wedge->SetRelativeLocation(FVector(100.f, 0.f, 22.f));
	Wedge->SetRelativeRotation(FRotator(-25.f, 0.f, 0.f));
	Wedge->SetRelativeScale3D(FVector(0.6f, 0.9f, 0.3f));
	MythVisuals::Paint(Wedge, EMythSurface::Wood, MythPalette::Wood * 1.3f);
	MythMechanismParts::Add(this, Root, MythVisuals::Cube(), FVector(-60.f, 0.f, 6.f), FVector(260.f, 220.f, 12.f), FRotator::ZeroRotator, EMythSurface::Wood, MythPalette::Wood * 0.8f, true);

	const FVector BoulderLocation = GetActorTransform().TransformPosition(FVector(0.f, 0.f, 102.f));
	AMythPhysicsProp* Rock = GetWorld()->SpawnActorDeferred<AMythPhysicsProp>(AMythPhysicsProp::StaticClass(), FTransform(GetActorRotation(), BoulderLocation), this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Rock)
	{
		Rock->Kind = EMythPropKind::Boulder;
		Rock->bStartFrozen = true;
		Rock->FinishSpawning(FTransform(GetActorRotation(), BoulderLocation));
		Boulder = Rock;
	}
}

float AMythBoulderTrap::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (DamageAmount > 0.f)
	{
		Release(EventInstigator);
	}
	return Applied;
}

FText AMythBoulderTrap::GetInteractionPrompt_Implementation(APawn* InteractingPawn) const
{
	return bReleased ? FText::GetEmpty() : LOCTEXT("WedgePrompt", "[E] Выбить клин: валун покатится вперёд (или выстрелите в клин)");
}

void AMythBoulderTrap::Interact_Implementation(APawn* InteractingPawn)
{
	Release(InteractingPawn ? InteractingPawn->GetController() : nullptr);
}

void AMythBoulderTrap::SetSwitchedOn(bool bOn, AActor* Source)
{
	if (bOn)
	{
		Release(HeroController(this));
	}
}

void AMythBoulderTrap::Release(AController* InInstigator)
{
	if (bReleased)
	{
		return;
	}
	bReleased = true;
	Wedge->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Wedge->SetVisibility(false);
	AMythBurst::Spawn(GetWorld(), Wedge->GetComponentLocation(), MythPalette::Wood, 50.f, 0.25f, 0.f);
	if (AMythPhysicsProp* Rock = Boulder.Get())
	{
		Rock->Unfreeze(GetActorForwardVector() * RollSpeed, InInstigator ? InInstigator : HeroController(this));
	}
	UAISense_Hearing::ReportNoiseEvent(GetWorld(), GetActorLocation(), 1.f, nullptr, 3000.f);
}

#undef LOCTEXT_NAMESPACE
