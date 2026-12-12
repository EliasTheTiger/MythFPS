#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "InputCoreTypes.h"
#include "MythInputConfig.generated.h"

class UInputAction;
class UInputMappingContext;

/** A keyboard / mouse binding the player can change in the settings menu. */
struct FMythBindableAction
{
	FName Id;
	FText Label;
	FKey DefaultKey;
};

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
	/** Creates the actions and a mapping context; KeyOverrides replace the primary keyboard keys. */
	static UMythInputConfig* CreateDefault(UObject* Outer, const TMap<FName, FKey>* KeyOverrides = nullptr);

	/** Builds a fresh mapping context for the existing actions (after a rebind in the settings). */
	UInputMappingContext* BuildContext(const TMap<FName, FKey>* KeyOverrides);

	/** Actions shown on the controls screen, in display order. */
	static const TArray<FMythBindableAction>& GetBindableActions();
	static FKey ResolveKey(FName ActionId, const TMap<FName, FKey>* KeyOverrides);

	/** Keys reserved for menus (Escape, Tab, P) cannot be bound to gameplay actions. */
	static bool IsReservedKey(const FKey& Key);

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
	UPROPERTY() TObjectPtr<UInputAction> Melee;
	UPROPERTY() TObjectPtr<UInputAction> UseFlask;
	UPROPERTY() TObjectPtr<UInputAction> NextWeapon;
	UPROPERTY() TObjectPtr<UInputAction> Slot1;
	UPROPERTY() TObjectPtr<UInputAction> Slot2;
	UPROPERTY() TObjectPtr<UInputAction> Slot3;
	UPROPERTY() TObjectPtr<UInputAction> Slot4;
};
