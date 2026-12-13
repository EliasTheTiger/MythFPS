#include "AI/MythBestiary.h"
#include "AI/MythEnemy.h"
#include "AI/MythEnemyAIController.h"
#include "AI/Enemies/MythEnemy_Harpy.h"
#include "AI/Enemies/MythEnemy_ScarabPriest.h"
#include "AI/Enemies/MythEnemy_NavkaWitch.h"
#include "AI/Enemies/MythEnemy_Draugr.h"
#include "AI/Bosses/MythBoss_Ushumgal.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"

TSubclassOf<AMythEnemy> MythBestiary::ClassForRole(EMythEnemyRole Role)
{
	switch (Role)
	{
	case EMythEnemyRole::Flyer: return AMythEnemy_Harpy::StaticClass();
	case EMythEnemyRole::Caster: return AMythEnemy_ScarabPriest::StaticClass();
	case EMythEnemyRole::Summoner: return AMythEnemy_NavkaWitch::StaticClass();
	case EMythEnemyRole::Shieldbearer: return AMythEnemy_Draugr::StaticClass();
	case EMythEnemyRole::Boss: return AMythBoss_Ushumgal::StaticClass();
	default: return AMythEnemy::StaticClass();
	}
}

AMythEnemy* MythBestiary::SpawnEnemy(UWorld* World, EMythEnemyRole Role, const FTransform& Transform, bool bAlerted, AActor* Owner)
{
	if (!World)
	{
		return nullptr;
	}
	AMythEnemy* Enemy = World->SpawnActorDeferred<AMythEnemy>(ClassForRole(Role), Transform, Owner, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (!Enemy)
	{
		return nullptr;
	}
	Enemy->EnemyRole = Role;
	Enemy->FinishSpawning(Transform);
	if (bAlerted)
	{
		if (AMythEnemyAIController* AI = Cast<AMythEnemyAIController>(Enemy->GetController()))
		{
			AI->NotifyDamaged(UGameplayStatics::GetPlayerPawn(World, 0));
		}
	}
	return Enemy;
}
