#include "AI/Bosses/MythBossArena.h"
#include "Core/MythTypes.h"
#include "AI/Bosses/MythBoss.h"
#include "AI/Bosses/MythBoss_Ushumgal.h"
#include "AI/MythEnemyAIController.h"
#include "Combat/MythHealthComponent.h"
#include "Core/MythFx.h"
#include "Core/MythGameMode.h"
#include "Core/MythVisuals.h"
#include "World/Dressing/MythDressing.h"
#include "World/Ambient/MythLifeDressing.h"
#include "Progression/MythProgressionSubsystem.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "EngineUtils.h"

#define LOCTEXT_NAMESPACE "MythBossArena"

const FName AMythBossArena::EventBossDefeated(TEXT("BossDefeated"));

namespace
{
	constexpr int32 PortalStones = 14;
	const FLinearColor CedarGold(1.0f, 0.7f, 0.3f);
}

// ---------------------------------------------------------------------------
// Portal
// ---------------------------------------------------------------------------

AMythBossPortal::AMythBossPortal()
{
	PrimaryActorTick.bCanEverTick = true;

	Trigger = CreateDefaultSubobject<UBoxComponent>(TEXT("Trigger"));
	Trigger->SetBoxExtent(FVector(60.f, 160.f, 200.f));
	Trigger->SetCollisionProfileName(TEXT("Trigger"));
	// The engine Trigger profile leaves custom channels at their default (Block): without this,
	// the invisible volume stops shots and bolts (it hid a Necropolis rune stone).
	Trigger->SetCollisionResponseToChannel(ECC_MythWeapon, ECR_Ignore);
	Trigger->SetCollisionResponseToChannel(ECC_MythProjectile, ECR_Ignore);
	RootComponent = Trigger;

	// An upright ring of stones around a shimmering veil.
	for (int32 Index = 0; Index < PortalStones; ++Index)
	{
		UStaticMeshComponent* Stone = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Stone%d"), Index));
		Stone->SetupAttachment(Trigger);
		Stone->SetStaticMesh(MythVisuals::Cube());
		const float Angle = 2.f * PI * Index / PortalStones;
		Stone->SetRelativeLocation(FVector(0.f, FMath::Cos(Angle) * 180.f, FMath::Sin(Angle) * 200.f + 20.f));
		Stone->SetRelativeRotation(FRotator(0.f, 0.f, -FMath::RadiansToDegrees(Angle)));
		Stone->SetRelativeScale3D(FVector(0.5f, 0.4f, 0.7f));
		Stone->SetCollisionEnabled(ECollisionEnabled::NoCollision); // walk-through: the trigger does the work
		Stones.Add(Stone);
	}
	Veil = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Veil"));
	Veil->SetupAttachment(Trigger);
	Veil->SetStaticMesh(MythVisuals::Cylinder());
	Veil->SetRelativeLocation(FVector(0.f, 0.f, 20.f));
	Veil->SetRelativeRotation(FRotator(90.f, 0.f, 0.f)); // disk facing the portal's forward axis
	Veil->SetRelativeScale3D(FVector(3.8f, 3.4f, 0.04f));
	Veil->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Veil->SetCastShadow(false);
	Veil->SetVisibility(false);

	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Trigger);
	Light->SetRelativeLocation(FVector(80.f, 0.f, 20.f));
	Light->SetIntensity(0.f);
	Light->SetAttenuationRadius(900.f);
	Light->SetLightColor(CedarGold);
	Light->SetCastShadows(false);
}

void AMythBossPortal::BeginPlay()
{
	Super::BeginPlay();
	Trigger->OnComponentBeginOverlap.AddDynamic(this, &AMythBossPortal::HandleOverlap);
	for (UStaticMeshComponent* Stone : Stones)
	{
		MythVisuals::Paint(Stone, EMythSurface::Basalt, MythPalette::Basalt * 2.f);
	}
	MythVisuals::Tint(Veil, CedarGold * 3.f);
}

void AMythBossPortal::SetActive(bool bInActive)
{
	bActive = bInActive;
	Veil->SetVisibility(bActive);
	Light->SetIntensity(bActive ? 20000.f : 0.f);
	if (bActive)
	{
		AMythBurst::Spawn(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, 20.f), CedarGold, 260.f, 0.6f, 40000.f);
	}
}

void AMythBossPortal::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bActive)
	{
		const float Time = GetWorld()->GetTimeSeconds();
		Light->SetIntensity(16000.f + 6000.f * FMath::Sin(Time * 3.f));
		Veil->AddLocalRotation(FRotator(0.f, DeltaSeconds * 40.f, 0.f));
	}
}

void AMythBossPortal::HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	APawn* PlayerPawn = Cast<APawn>(OtherActor);
	const float Now = GetWorld()->GetTimeSeconds();
	if (!bActive || !PlayerPawn || !PlayerPawn->IsPlayerControlled() || Now - LastUseTime < 1.5f)
	{
		return;
	}
	LastUseTime = Now;
	AMythBurst::Spawn(GetWorld(), PlayerPawn->GetActorLocation(), CedarGold, 200.f, 0.4f, 30000.f);
	PlayerPawn->TeleportTo(Destination, DestinationRotation);
	if (AController* Controller = PlayerPawn->GetController())
	{
		Controller->SetControlRotation(DestinationRotation);
	}
	AMythBurst::Spawn(GetWorld(), Destination, CedarGold, 200.f, 0.4f, 30000.f);
	OnUsed.Broadcast(PlayerPawn);
}

// ---------------------------------------------------------------------------
// Arena
// ---------------------------------------------------------------------------

AMythBossArena::AMythBossArena()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static); // the arena geometry is static
	RootComponent = Root;
	BossClass = AMythBoss_Ushumgal::StaticClass();
}

void AMythBossArena::BeginPlay()
{
	Super::BeginPlay();
	Build();

	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector Center = GetActorLocation();
	const FVector Arrival = Center + FVector(-ArenaRadius * 0.75f, 0.f, 120.f);

	// The way in: in the level, carrying the heroine to the west edge of the arena.
	EntryPortal = GetWorld()->SpawnActor<AMythBossPortal>(AMythBossPortal::StaticClass(), FTransform(FRotator(0.f, EntryPortalYaw, 0.f), EntryPortalLocation + FVector(0.f, 0.f, 200.f)), Params);
	if (EntryPortal)
	{
		EntryPortal->SetDestination(Arrival, FRotator::ZeroRotator);
		EntryPortal->OnUsed.AddUObject(this, &AMythBossArena::HandleEntered);
	}
	// The way back: in the middle of the arena, lit after victory.
	ExitPortal = GetWorld()->SpawnActor<AMythBossPortal>(AMythBossPortal::StaticClass(), FTransform(FRotator::ZeroRotator, Center + FVector(ArenaRadius * 0.6f, 0.f, 200.f)), Params);
	if (ExitPortal)
	{
		const FVector Back = ReturnLocation.IsNearlyZero() ? EntryPortalLocation + FRotator(0.f, EntryPortalYaw, 0.f).RotateVector(FVector(300.f, 0.f, 120.f)) : ReturnLocation;
		ExitPortal->SetDestination(Back, FRotator(0.f, EntryPortalYaw + 180.f, 0.f));
	}
	SetState(EMythBossArenaState::Dormant);
}

UStaticMeshComponent* AMythBossArena::AddPart(UStaticMesh* Mesh, const FVector& LocalCenter, const FVector& SizeCm, const FRotator& Rotation, EMythSurface Surface, const FLinearColor& Color, bool bCollision)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
	Part->SetMobility(EComponentMobility::Static);
	Part->SetStaticMesh(Mesh);
	Part->SetupAttachment(Root);
	Part->SetRelativeTransform(FTransform(Rotation, LocalCenter, SizeCm / 100.f));
	Part->SetCollisionProfileName(bCollision ? TEXT("BlockAll") : TEXT("NoCollision"));
	Part->RegisterComponent();
	AddInstanceComponent(Part);
	if (Surface == EMythSurface::Glow)
	{
		MythVisuals::Tint(Part, Color);
		Part->SetCastShadow(false);
	}
	else
	{
		MythVisuals::Paint(Part, Surface, Color);
	}
	Parts.Add(Part);
	return Part;
}

void AMythBossArena::Build()
{
	UStaticMesh* Cube = MythVisuals::Cube();
	UStaticMesh* Cylinder = MythVisuals::Cylinder();
	UStaticMesh* Cone = MythVisuals::Cone();
	const float R = ArenaRadius;

	// "Кедровые врата": a sunken court of the cedar forest, paved in baked brick,
	// ringed by a brick wall with glazed lapis bands, cedar trunks as cover.
	// Light baked-brick court: cobbles under the walls, warm sandstone flags in the fighting ring
	// (the old dark brown read almost black in the shadow of the 10 m walls).
	AddPart(Cylinder, FVector(0.f, 0.f, -50.f), FVector(R * 2.f + 600.f, R * 2.f + 600.f, 100.f), FRotator::ZeroRotator, EMythSurface::Cobble, FLinearColor(0.86f, 0.72f, 0.54f));
	UStaticMeshComponent* Ring = AddPart(Cylinder, FVector(0.f, 0.f, 0.f), FVector(R * 1.6f, R * 1.6f, 2.f), FRotator::ZeroRotator, EMythSurface::Paving, FLinearColor(0.95f, 0.82f, 0.62f), false);
	Ring->SetCastShadow(false);
	AddPart(Cylinder, FVector(0.f, 0.f, 1.f), FVector(900.f, 900.f, 4.f), FRotator::ZeroRotator, EMythSurface::Plain, FLinearColor(0.08f, 0.12f, 0.4f), false); // lapis seal in the middle
	AddPart(Cylinder, FVector(0.f, 0.f, 2.f), FVector(700.f, 700.f, 4.f), FRotator::ZeroRotator, EMythSurface::Glow, CedarGold * 1.5f, false);
	AddPart(Cylinder, FVector(0.f, 0.f, 3.f), FVector(660.f, 660.f, 4.f), FRotator::ZeroRotator, EMythSurface::Plain, FLinearColor(0.08f, 0.12f, 0.4f), false);

	const int32 WallSegments = 28;
	const float WallRadius = R + 150.f;
	const float SegmentLength = 2.f * PI * WallRadius / WallSegments + 40.f;
	for (int32 Index = 0; Index < WallSegments; ++Index)
	{
		const float Angle = 2.f * PI * Index / WallSegments;
		const FVector Dir(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
		const FRotator Facing(0.f, FMath::RadiansToDegrees(Angle) + 90.f, 0.f);
		AddPart(Cube, Dir * WallRadius + FVector(0.f, 0.f, WallHeight * 0.5f), FVector(SegmentLength, 220.f, WallHeight), Facing, EMythSurface::Stone, FLinearColor(0.5f, 0.36f, 0.24f));
		AddPart(Cube, Dir * (WallRadius - 112.f) + FVector(0.f, 0.f, WallHeight * 0.55f), FVector(SegmentLength, 8.f, 60.f), Facing, EMythSurface::Plain, FLinearColor(0.06f, 0.12f, 0.5f), false);
		AddPart(Cube, Dir * (WallRadius - 112.f) + FVector(0.f, 0.f, WallHeight * 0.55f + 45.f), FVector(SegmentLength, 6.f, 10.f), Facing, EMythSurface::Glow, CedarGold * 2.f, false);
		// Stepped crenellations on top.
		if (Index % 2 == 0)
		{
			AddPart(Cube, Dir * WallRadius + FVector(0.f, 0.f, WallHeight + 60.f), FVector(SegmentLength * 0.6f, 220.f, 120.f), Facing, EMythSurface::Stone, FLinearColor(0.5f, 0.36f, 0.24f));
		}
	}

	// Cedar trunks: cover from volleys, and something to make the charge ram into.
	const int32 Trunks = 8;
	for (int32 Index = 0; Index < Trunks; ++Index)
	{
		const float Angle = 2.f * PI * (Index + 0.5f) / Trunks;
		const float Distance = (Index % 2 == 0) ? R * 0.62f : R * 0.45f;
		const FVector Base(FMath::Cos(Angle) * Distance, FMath::Sin(Angle) * Distance, 0.f);
		AddPart(Cylinder, Base + FVector(0.f, 0.f, 450.f), FVector(150.f, 150.f, 900.f), FRotator(0.f, 0.f, 0.f), EMythSurface::Wood, FLinearColor(0.2f, 0.12f, 0.07f));
		AddPart(Cone, Base + FVector(0.f, 0.f, 1150.f), FVector(700.f, 700.f, 600.f), FRotator::ZeroRotator, EMythSurface::Plain, FLinearColor(0.06f, 0.14f, 0.07f), false);
		AddPart(Cone, Base + FVector(0.f, 0.f, 1450.f), FVector(500.f, 500.f, 500.f), FRotator::ZeroRotator, EMythSurface::Plain, FLinearColor(0.07f, 0.16f, 0.08f), false);
	}

	// Braziers between the trunks: they flare up with each phase of the fight.
	for (int32 Index = 0; Index < 6; ++Index)
	{
		const float Angle = 2.f * PI * Index / 6.f;
		const FVector Base(FMath::Cos(Angle) * (R - 120.f), FMath::Sin(Angle) * (R - 120.f), 0.f);
		AddPart(Cylinder, Base + FVector(0.f, 0.f, 60.f), FVector(70.f, 70.f, 120.f), FRotator::ZeroRotator, EMythSurface::Bronze, MythPalette::Bronze);
		AddPart(Cylinder, Base + FVector(0.f, 0.f, 128.f), FVector(110.f, 110.f, 16.f), FRotator::ZeroRotator, EMythSurface::Bronze, MythPalette::Bronze);
		// Bed of glowing coals in the bowl and a small fire that always burns (phases make it roar).
		AddPart(MythVisuals::Sphere(), Base + FVector(0.f, 0.f, 137.f), FVector(86.f, 86.f, 22.f), FRotator::ZeroRotator, EMythSurface::Glow, MythPalette::Ember * 5.f, false);
		BrazierLocations.Add(GetActorLocation() + Base + FVector(0.f, 0.f, 140.f));
		if (AMythFlame* Idle = AMythFlame::Spawn(GetWorld(), GetActorLocation() + Base + FVector(0.f, 0.f, 140.f), 38.f, false))
		{
			Idle->SetActorTickInterval(0.05f);
			IdleFlames.Add(Idle);
		}
		UPointLightComponent* Light = NewObject<UPointLightComponent>(this);
		Light->SetupAttachment(Root);
		Light->SetRelativeLocation(Base + FVector(0.f, 0.f, 220.f));
		Light->SetIntensity(6000.f);
		Light->SetAttenuationRadius(1600.f);
		Light->SetLightColor(MythPalette::Ember);
		Light->SetCastShadows(false);
		Light->RegisterComponent();
		AddInstanceComponent(Light);
		BrazierLights.Add(Light);
	}

	// Dressing: dust and cracks on the flags, soot under the braziers, rubble at the foot of the wall
	// (no collision, outside the fighting ring: the charge and the dodges stay free).
	UWorld* World = GetWorld();
	const FVector Center = GetActorLocation();
	FRandomStream Random(4096);
	MythDressing::SprinkleDecals(World, EMythDecal::Cracks, FBox2D(FVector2D(Center.X - R * 0.8f, Center.Y - R * 0.8f), FVector2D(Center.X + R * 0.8f, Center.Y + R * 0.8f)), Center.Z, 18, FVector2D(150.f, 320.f), Random);
	MythDressing::DecalsOnRing(World, EMythDecal::Dirt, Center, R - 60.f, 22, FVector2D(220.f, 420.f), Random);
	for (const FVector& Location : BrazierLocations)
	{
		MythDressing::DecalsAround(World, EMythDecal::Scorch, FVector(Location.X, Location.Y, Center.Z), 90.f, 2, FVector2D(120.f, 190.f), Random);
	}
	if (AMythDressingActor* Rubble = MythDressing::SpawnArea(World, Center))
	{
		for (int32 Index = 0; Index < 6; ++Index)
		{
			// Between the braziers (which stand at 0, 60, 120... degrees).
			const float Angle = 2.f * PI * (Index + 0.5f) / 6.f;
			const FVector At = Center + FVector(FMath::Cos(Angle) * (R + 20.f), FMath::Sin(Angle) * (R + 20.f), 0.f);
			MythDressing::AddRubblePile(Rubble, At, 140.f, 8, Random, EMythSurface::Stone, FLinearColor(0.5f, 0.36f, 0.24f), false);
		}
	}
	// Living world (World/Ambient): torches and cedar-gold banners on the wall between the braziers, birds over the court.
	if (UWorld* AmbientWorld = GetWorld())
	{
		const FTransform& ArenaTransform = GetActorTransform();
		for (int32 Index = 0; Index < 6; ++Index)
		{
			const float Angle = 2.f * PI * (Index + 0.5f) / 6.f;
			const FVector Dir(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
			const float Yaw = ArenaTransform.Rotator().Yaw + FMath::RadiansToDegrees(Angle) + 180.f;
			MythLife::SpawnWallTorch(AmbientWorld, ArenaTransform.TransformPosition(Dir * (R + 40.f) + FVector(0.f, 0.f, 300.f)), FRotator(0.f, Yaw, 0.f));
			MythLife::SpawnBanner(AmbientWorld, ArenaTransform.TransformPosition(Dir * (R + 30.f) + FVector(0.f, 0.f, WallHeight - 40.f)), FRotator(0.f, Yaw, 0.f), 140.f, 260.f, 1);
		}
		MythLife::SpawnBirdFlock(AmbientWorld, ArenaTransform.TransformPosition(FVector(0.f, 0.f, 2200.f)), 12);
	}
}

void AMythBossArena::Toast(const FText& Message, const FLinearColor& Color)
{
	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		Progression->Toast(Message, Color);
	}
}

bool AMythBossArena::IsUnlocked() const
{
	const AMythGameMode* GameMode = GetWorld()->GetAuthGameMode<AMythGameMode>();
	if (!GameMode)
	{
		return true;
	}
	if (!ActivationEvent.IsNone() && !GameMode->HasObjectiveEvent(ActivationEvent))
	{
		return false;
	}
	return !bRequireAreaCleared || GameMode->GetAliveEnemyCount() == 0;
}

bool AMythBossArena::IsPlayerInside() const
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Player)
	{
		return false;
	}
	const UMythHealthComponent* Health = Player->FindComponentByClass<UMythHealthComponent>();
	if (Health && Health->IsDead())
	{
		return false;
	}
	const FVector Local = Player->GetActorLocation() - GetActorLocation();
	return Local.Size2D() < ArenaRadius + 400.f && Local.Z > -500.f && Local.Z < WallHeight + 1500.f;
}

void AMythBossArena::SetState(EMythBossArenaState NewState)
{
	State = NewState;
	StateTime = 0.f;
	if (EntryPortal)
	{
		EntryPortal->SetActive(State == EMythBossArenaState::Open || State == EMythBossArenaState::Victory);
	}
	if (ExitPortal)
	{
		ExitPortal->SetActive(State == EMythBossArenaState::Victory);
	}
}

void AMythBossArena::HandleEntered(APawn* Player)
{
	if (State == EMythBossArenaState::Open)
	{
		SetState(EMythBossArenaState::Intro);
		Toast(LOCTEXT("Intro", "Кедровые врата. Земля дрожит: страж пробуждается"), CedarGold);
	}
}

void AMythBossArena::SpawnBoss()
{
	UClass* Class = BossClass ? BossClass.Get() : AMythBoss_Ushumgal::StaticClass();
	const FVector Center = GetActorLocation();
	const float HalfHeight = 240.f;
	const FTransform Transform(FRotator(0.f, 180.f, 0.f), Center + FVector(ArenaRadius * 0.15f, 0.f, HalfHeight + 20.f));

	Boss = GetWorld()->SpawnActorDeferred<AMythBoss>(Class, Transform, this, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (!Boss)
	{
		return;
	}
	Boss->ArenaCenter = Center;
	Boss->ArenaRadius = ArenaRadius;
	Boss->FinishSpawning(Transform);
	Boss->OnPhaseChanged.AddUObject(this, &AMythBossArena::HandleBossPhase);
	Boss->OnEnemyDied.AddUObject(this, &AMythBossArena::HandleBossDied);
	if (AMythEnemyAIController* AI = Cast<AMythEnemyAIController>(Boss->GetController()))
	{
		AI->NotifyDamaged(UGameplayStatics::GetPlayerPawn(this, 0));
	}
	AMythBurst::Spawn(GetWorld(), Center, CedarGold, 700.f, 0.8f, 80000.f);
	Toast(FText::Format(LOCTEXT("BossRises", "{0}, {1}"), Boss->GetDisplayName(), Boss->GetBossTitle()), MythPalette::Ember);
}

void AMythBossArena::HandleBossPhase(AMythBoss* InBoss, int32 NewPhase)
{
	// The braziers answer the guardian's rage.
	for (UPointLightComponent* Light : BrazierLights)
	{
		Light->SetIntensity(NewPhase >= 3 ? 30000.f : 14000.f);
		Light->SetLightColor(NewPhase >= 3 ? MythPalette::Ember : CedarGold);
	}
	if (NewPhase == 2)
	{
		for (const FVector& Location : BrazierLocations)
		{
			BrazierFlames.Add(AMythFlame::Spawn(GetWorld(), Location, 70.f, false));
		}
		Toast(LOCTEXT("Phase2", "Страж зовёт лес на помощь. Бейте в лазуритовое ядро на спине"), CedarGold);
	}
	else if (NewPhase >= 3)
	{
		for (const TWeakObjectPtr<AMythFlame>& Flame : BrazierFlames)
		{
			if (Flame.IsValid())
			{
				Flame->SetSize(140.f);
			}
		}
		Toast(LOCTEXT("Phase3", "Ушумгаль в ярости! Сердце обнажено: бейте в грудь"), MythPalette::Ember);
	}
}

void AMythBossArena::HandleBossDied(AMythEnemy* Enemy)
{
	SetState(EMythBossArenaState::Victory);
	if (AMythGameMode* GameMode = GetWorld()->GetAuthGameMode<AMythGameMode>())
	{
		GameMode->NotifyObjectiveEvent(EventBossDefeated);
	}
	if (UMythProgressionSubsystem* Progression = UMythProgressionSubsystem::Get(this))
	{
		Progression->AddSparkPoints(SparkPointReward);
	}
	Toast(LOCTEXT("Victory", "Страж кедровых врат повержен. Портал в центре арены ведёт назад"), MythPalette::DivineGold);
}

void AMythBossArena::ResetFight()
{
	if (Boss && !Boss->IsDead())
	{
		Boss->OnPhaseChanged.RemoveAll(this);
		Boss->OnEnemyDied.RemoveAll(this);
		// Its summons go back into the earth with it.
		for (TActorIterator<AMythEnemy> It(GetWorld()); It; ++It)
		{
			if (It->GetOwner() == Boss && !It->IsDead())
			{
				It->Destroy();
			}
		}
		Boss->Destroy();
	}
	Boss = nullptr;
	for (const TWeakObjectPtr<AMythFlame>& Flame : BrazierFlames)
	{
		if (Flame.IsValid())
		{
			Flame->Extinguish();
		}
	}
	BrazierFlames.Reset();
	for (UPointLightComponent* Light : BrazierLights)
	{
		Light->SetIntensity(6000.f);
		Light->SetLightColor(MythPalette::Ember);
	}
	SetState(EMythBossArenaState::Open);
}

void AMythBossArena::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	StateTime += DeltaSeconds;

	switch (State)
	{
	case EMythBossArenaState::Dormant:
		if (IsUnlocked())
		{
			SetState(EMythBossArenaState::Open);
			Toast(LOCTEXT("Open", "Где-то открылись Кедровые врата: в храме загорелся портал"), CedarGold);
		}
		break;

	case EMythBossArenaState::Intro:
		if (StateTime >= 2.5f)
		{
			SpawnBoss();
			SetState(EMythBossArenaState::Fight);
		}
		break;

	case EMythBossArenaState::Fight:
		// Death or leaving the arena resets the fight; the portal stays open for a retry.
		OutsideTime = IsPlayerInside() ? 0.f : OutsideTime + DeltaSeconds;
		if (OutsideTime > 3.f || !Boss)
		{
			OutsideTime = 0.f;
			ResetFight();
		}
		break;

	default:
		break;
	}
}

#undef LOCTEXT_NAMESPACE
