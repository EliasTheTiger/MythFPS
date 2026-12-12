#pragma once

#include "CoreMinimal.h"

class AHUD;
class UCanvas;

/**
 * Exploration overlay for the canvas HUD, kept apart from AMythHUD so the
 * exploration layer can evolve on its own: a compass strip with landmark,
 * gate and lore markers, the region title banner, a region completion panel
 * and the Spark's resonance hint near hidden caches and shards.
 */
namespace MythExplorationHUD
{
	MYTHFPS_API void Draw(AHUD* Hud, UCanvas* Canvas, float UIScale);
}
