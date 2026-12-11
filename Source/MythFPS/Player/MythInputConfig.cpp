#include "Player/MythInputConfig.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "InputCoreTypes.h"

namespace
{
	UInputAction* MakeAction(UObject* Outer, const TCHAR* Name, EInputActionValueType ValueType)
	{
		UInputAction* Action = NewObject<UInputAction>(Outer, FName(Name));
		Action->ValueType = ValueType;
		return Action;
	}

	void MapSwizzled(UInputMappingContext* Context, UObject* Outer, const UInputAction* Action, const FKey& Key, bool bSwizzle, bool bNegate)
	{
		FEnhancedActionKeyMapping& Mapping = Context->MapKey(Action, Key);
		if (bSwizzle)
		{
			UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(Outer);
			Swizzle->Order = EInputAxisSwizzle::YXZ;
			Mapping.Modifiers.Add(Swizzle);
		}
		if (bNegate)
		{
			Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(Outer));
		}
	}

	void MapWithDeadZone(UInputMappingContext* Context, UObject* Outer, const UInputAction* Action, const FKey& Key)
	{
		FEnhancedActionKeyMapping& Mapping = Context->MapKey(Action, Key);
		Mapping.Modifiers.Add(NewObject<UInputModifierDeadZone>(Outer));
	}
}

UMythInputConfig* UMythInputConfig::CreateDefault(UObject* Outer)
{
	UMythInputConfig* Config = NewObject<UMythInputConfig>(Outer);
	UInputMappingContext* Context = NewObject<UInputMappingContext>(Config, TEXT("IMC_MythDefault"));
	Config->Context = Context;

	Config->Move = MakeAction(Config, TEXT("IA_Move"), EInputActionValueType::Axis2D);
	Config->Look = MakeAction(Config, TEXT("IA_Look"), EInputActionValueType::Axis2D);
	Config->LookGamepad = MakeAction(Config, TEXT("IA_LookGamepad"), EInputActionValueType::Axis2D);
	Config->Jump = MakeAction(Config, TEXT("IA_Jump"), EInputActionValueType::Boolean);
	Config->Sprint = MakeAction(Config, TEXT("IA_Sprint"), EInputActionValueType::Boolean);
	Config->Crouch = MakeAction(Config, TEXT("IA_Crouch"), EInputActionValueType::Boolean);
	Config->Dash = MakeAction(Config, TEXT("IA_Dash"), EInputActionValueType::Boolean);
	Config->Fire = MakeAction(Config, TEXT("IA_Fire"), EInputActionValueType::Boolean);
	Config->AltFire = MakeAction(Config, TEXT("IA_AltFire"), EInputActionValueType::Boolean);
	Config->Reload = MakeAction(Config, TEXT("IA_Reload"), EInputActionValueType::Boolean);
	Config->Interact = MakeAction(Config, TEXT("IA_Interact"), EInputActionValueType::Boolean);
	Config->Power = MakeAction(Config, TEXT("IA_Power"), EInputActionValueType::Boolean);
	Config->NextWeapon = MakeAction(Config, TEXT("IA_NextWeapon"), EInputActionValueType::Axis1D);
	Config->ToggleUpgrades = MakeAction(Config, TEXT("IA_ToggleUpgrades"), EInputActionValueType::Boolean);
	Config->Slot1 = MakeAction(Config, TEXT("IA_Slot1"), EInputActionValueType::Boolean);
	Config->Slot2 = MakeAction(Config, TEXT("IA_Slot2"), EInputActionValueType::Boolean);
	Config->Slot3 = MakeAction(Config, TEXT("IA_Slot3"), EInputActionValueType::Boolean);
	Config->Slot4 = MakeAction(Config, TEXT("IA_Slot4"), EInputActionValueType::Boolean);

	// Movement: WASD -> 2D vector (X = right, Y = forward).
	MapSwizzled(Context, Config, Config->Move, EKeys::W, true, false);
	MapSwizzled(Context, Config, Config->Move, EKeys::S, true, true);
	MapSwizzled(Context, Config, Config->Move, EKeys::A, false, true);
	MapSwizzled(Context, Config, Config->Move, EKeys::D, false, false);
	MapWithDeadZone(Context, Config, Config->Move, EKeys::Gamepad_Left2D);

	Context->MapKey(Config->Look, EKeys::Mouse2D);
	MapWithDeadZone(Context, Config, Config->LookGamepad, EKeys::Gamepad_Right2D);

	Context->MapKey(Config->Jump, EKeys::SpaceBar);
	Context->MapKey(Config->Jump, EKeys::Gamepad_FaceButton_Bottom);

	Context->MapKey(Config->Sprint, EKeys::LeftShift);
	Context->MapKey(Config->Sprint, EKeys::Gamepad_LeftThumbstick);

	Context->MapKey(Config->Crouch, EKeys::LeftControl);
	Context->MapKey(Config->Crouch, EKeys::C);
	Context->MapKey(Config->Crouch, EKeys::Gamepad_FaceButton_Right);

	Context->MapKey(Config->Dash, EKeys::F);
	Context->MapKey(Config->Dash, EKeys::Gamepad_RightShoulder);

	Context->MapKey(Config->Fire, EKeys::LeftMouseButton);
	Context->MapKey(Config->Fire, EKeys::Gamepad_RightTrigger);

	Context->MapKey(Config->AltFire, EKeys::RightMouseButton);
	Context->MapKey(Config->AltFire, EKeys::Gamepad_LeftTrigger);

	Context->MapKey(Config->Reload, EKeys::R);
	Context->MapKey(Config->Reload, EKeys::Gamepad_FaceButton_Left);

	Context->MapKey(Config->Interact, EKeys::E);
	Context->MapKey(Config->Interact, EKeys::Gamepad_FaceButton_Top);

	Context->MapKey(Config->Power, EKeys::Q);
	Context->MapKey(Config->Power, EKeys::Gamepad_LeftShoulder);

	Context->MapKey(Config->NextWeapon, EKeys::MouseWheelAxis);
	Context->MapKey(Config->NextWeapon, EKeys::Gamepad_DPad_Right);

	Context->MapKey(Config->ToggleUpgrades, EKeys::Tab);
	Context->MapKey(Config->ToggleUpgrades, EKeys::Gamepad_Special_Right);

	Context->MapKey(Config->Slot1, EKeys::One);
	Context->MapKey(Config->Slot2, EKeys::Two);
	Context->MapKey(Config->Slot3, EKeys::Three);
	Context->MapKey(Config->Slot4, EKeys::Four);

	return Config;
}
