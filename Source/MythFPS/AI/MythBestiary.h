#pragma once

#include "CoreMinimal.h"
#include "Core/MythTypes.h"

class AMythEnemy;
class UWorld;

/**
 * The roster of the Woven Lands. Maps a squad role to the class that implements it,
 * so encounters, the arena builder and summoners can spawn any archetype by role:
 *
 *  Chaser       "Изъеденный рабочий"     (ichor mutant)        AMythEnemy
 *  Shooter      "Часовой Гильдии"        (bronze automaton)    AMythEnemy
 *  Tank         "Слепой страж"           (chthonian)           AMythEnemy
 *  Flyer        "Пепельная гарпия"       (Greek)               AMythEnemy_Harpy
 *  Caster       "Жрец скарабеев"         (Egyptian)            AMythEnemy_ScarabPriest
 *  Summoner     "Навья ворожея"          (Slavic)              AMythEnemy_NavkaWitch
 *  Shieldbearer "Драугр-щитоносец"       (Norse)               AMythEnemy_Draugr
 *  Boss         "Ушумгаль, Страж кедровых врат" (Mesopotamian) AMythBoss_Ushumgal
 */
namespace MythBestiary
{
	MYTHFPS_API TSubclassOf<AMythEnemy> ClassForRole(EMythEnemyRole Role);

	/**
	 * Spawns an enemy of the given role (deferred, so the role is set before stats are read).
	 * bAlerted: the enemy knows where the player is right away (ambushes, summons).
	 */
	MYTHFPS_API AMythEnemy* SpawnEnemy(UWorld* World, EMythEnemyRole Role, const FTransform& Transform, bool bAlerted, AActor* Owner = nullptr);
}
