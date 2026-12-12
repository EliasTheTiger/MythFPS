#include "AI/MythEncounter.h"
#include "AI/MythEnemy.h"
#include "AI/MythEnemyAIController.h"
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

	AMythEnemy* Enemy = GetWorld()->SpawnActorDeferred<AMythEnemy>(AMythEnemy::StaticClass(), WorldTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (Enemy)
	{
		Enemy->EnemyRole = Spawn.Role;
		Enemy->FinishSpawning(WorldTransform);
		// Ambushers know exactly where the heroine is.
		if (AMythEnemyAIController* AI = Cast<AMythEnemyAIController>(Enemy->GetController()))
		{
			AI->NotifyDamaged(UGameplayStatics::GetPlayerPawn(this, 0));
		}
	}

	if (Spawns.IsValidIndex(NextSpawnIndex))
	{
		GetWorldTimerManager().SetTimer(SpawnTimer, this, &AMythEncounter::SpawnNext, SpawnInterval, false);
	}
}
