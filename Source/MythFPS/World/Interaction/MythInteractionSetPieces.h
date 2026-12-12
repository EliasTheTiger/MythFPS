#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
 * Places the interactive layer of "Святилище на скале": physics props, chests,
 * levers, doors, plates, braziers, traps and studied documents, linked into
 * small puzzles. Kept apart from the arena geometry so either can change alone.
 */
namespace MythInteractionSetPieces
{
	MYTHFPS_API void BuildSanctuary(UWorld* World);
}
