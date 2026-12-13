#pragma once

#include "CoreMinimal.h"

class AHUD;
class UCanvas;
class AMythCharacter;

/**
 * Interaction overlay for the canvas HUD: corner brackets around the object
 * under the crosshair, the prompt with the real bound key in a key cap, a line
 * on what the object is good for, carry controls, the nectar flask counter
 * and the tutorial card.
 */
namespace MythInteractionHUD
{
	MYTHFPS_API void Draw(AHUD* Hud, UCanvas* Canvas, float UIScale, const AMythCharacter* Hero, float DeltaSeconds);
}
