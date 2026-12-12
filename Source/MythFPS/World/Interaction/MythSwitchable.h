#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "MythSwitchable.generated.h"

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UMythSwitchable : public UInterface
{
	GENERATED_BODY()
};

/**
 * Anything a lever, a weighted plate, a lit brazier or a relay can drive:
 * gates, doors, traps, locked chests. Source is the actor that sent the signal
 * (a relay counts distinct sources).
 */
class MYTHFPS_API IMythSwitchable
{
	GENERATED_BODY()

public:
	virtual void SetSwitchedOn(bool bOn, AActor* Source) = 0;
};

namespace MythSwitch
{
	/** Sends the signal to every target that is switchable (secret doors open on "on"). */
	MYTHFPS_API void Broadcast(const TArray<TObjectPtr<AActor>>& Targets, bool bOn, AActor* Source);
}
