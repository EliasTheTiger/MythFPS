#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "MythInputConfig.generated.h"

class UInputAction;
class UInputMappingContext;

/**
 * Builds the Enhanced Input actions and default key bindings in code, so the
 * vertical slice runs without any .uasset. Designers can later replace this
 * with Input Action / Mapping Context assets without touching gameplay code.
 */
UCLASS()
class MYTHFPS_API UMythInputConfig : public UObject
{
	GENERATED_BODY()

public:
	static UMythInputConfig* CreateDefault(UObject* Outer);

	UPROPERTY() TObjectPtr<UInputMappingContext> Context;

	UPROPERTY() TObjectPtr<UInputAction> Move;
	UPROPERTY() TObjectPtr<UInputAction> Look;
	UPROPERTY() TObjectPtr<UInputAction> LookGamepad;
	UPROPERTY() TObjectPtr<UInputAction> Jump;
	UPROPERTY() TObjectPtr<UInputAction> Sprint;
	UPROPERTY() TObjectPtr<UInputAction> Crouch;
	UPROPERTY() TObjectPtr<UInputAction> Dash;
	UPROPERTY() TObjectPtr<UInputAction> Fire;
	UPROPERTY() TObjectPtr<UInputAction> AltFire;
	UPROPERTY() TObjectPtr<UInputAction> Reload;
	UPROPERTY() TObjectPtr<UInputAction> Interact;
	UPROPERTY() TObjectPtr<UInputAction> Power;
	UPROPERTY() TObjectPtr<UInputAction> NextWeapon;
	UPROPERTY() TObjectPtr<UInputAction> ToggleUpgrades;
	UPROPERTY() TObjectPtr<UInputAction> Slot1;
	UPROPERTY() TObjectPtr<UInputAction> Slot2;
	UPROPERTY() TObjectPtr<UInputAction> Slot3;
	UPROPERTY() TObjectPtr<UInputAction> Slot4;
};
