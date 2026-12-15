#include "AI/MythEncounter.h"
#include "Core/MythTypes.h"
#include "AI/MythEnemy.h"
#include "AI/MythEnemyAIController.h"
#include "AI/MythBestiary.h"
#include "Kismet/GameplayStatics.h"
#include "Core/MythFx.h"
#include "Core/MythVisuals.h"
#include "Components/BoxComponent.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "TimerManager.h"

AMythEncounter::AMythEncounter()
{
	Trigger = CreateDefaultSubobject<UBoxComponent>(TEXT("Trigger"));
	Trigger->SetBoxExtent(FVector(400.f, 400.f, 200.f));
	Trigger->SetCollisionProfileName(TEXT("Trigger"));
	// The engine Trigger profile leaves custom channels at their default (Block): without this,
	// the invisible volume stops shots and bolts (it hid a Necropolis rune stone).
	Trigger->SetCollisionResponseToChannel(ECC_MythWeapon, ECR_Ignore);
	Trigger->SetCollisionResponseToChannel(ECC_MythProjectile, ECR_Ignore);
	RootComponent = Trigger;
}

void AMythEncounter::BeginPlay()
{
	Super::BeginPlay();
	Trigger->OnComponentBeginOverlap.AddDynamic(this, &AMythEncounter::HandleOverlap);
}

void AMythEncounter::HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	const APawn* PawnActor = Cast<APawn>(OtherActor);
	if (bActivateOnOverlap && PawnActor && PawnActor->IsPlayerControlled())
	{
		Activate();
	}
}

void AMythEncounter::Activate()
{
	if (bActivated)
	{
		return;
	}
	bActivated = true;
	NextSpawnIndex = 0;
	SpawnNext();
}

void AMythEncounter::SpawnNext()
{
	if (!Spawns.IsValidIndex(NextSpawnIndex))
	{
		return;
	}
	const FMythEncounterSpawn& Spawn = Spawns[NextSpawnIndex++];
	const FTransform WorldTransform = Spawn.Transform * GetActorTransform();

	AMythBurst::Spawn(GetWorld(), WorldTransform.GetLocation() - FVector(0.f, 0.f, 60.f), MythPalette::Ichor, 140.f, 0.5f, 30000.f);

	// Any archetype from the bestiary; ambushers know exactly where the heroine is.
	MythBestiary::SpawnEnemy(GetWorld(), Spawn.Role, WorldTransform, true);

	if (Spawns.IsValidIndex(NextSpawnIndex))
	{
		GetWorldTimerManager().SetTimer(SpawnTimer, this, &AMythEncounter::SpawnNext, SpawnInterval, false);
	}
}
