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

#define LOCTEXT_NAMESPACE "MythInput"

const TArray<FMythBindableAction>& UMythInputConfig::GetBindableActions()
{
	static const TArray<FMythBindableAction> Actions = {
		{ TEXT("MoveForward"), LOCTEXT("BForward", "Вперёд"), EKeys::W },
		{ TEXT("MoveBack"), LOCTEXT("BBack", "Назад"), EKeys::S },
		{ TEXT("MoveLeft"), LOCTEXT("BLeft", "Влево"), EKeys::A },
		{ TEXT("MoveRight"), LOCTEXT("BRight", "Вправо"), EKeys::D },
		{ TEXT("Jump"), LOCTEXT("BJump", "Прыжок"), EKeys::SpaceBar },
		{ TEXT("Sprint"), LOCTEXT("BSprint", "Бег"), EKeys::LeftShift },
		{ TEXT("Crouch"), LOCTEXT("BCrouch", "Присесть / подкат"), EKeys::LeftControl },
		{ TEXT("Dash"), LOCTEXT("BDash", "Рывок"), EKeys::F },
		{ TEXT("Fire"), LOCTEXT("BFire", "Стрельба"), EKeys::LeftMouseButton },
		{ TEXT("AltFire"), LOCTEXT("BAltFire", "Альтернативный режим"), EKeys::RightMouseButton },
		{ TEXT("Reload"), LOCTEXT("BReload", "Перезарядка"), EKeys::R },
		{ TEXT("Interact"), LOCTEXT("BInteract", "Взаимодействие"), EKeys::E },
		{ TEXT("Power"), LOCTEXT("BPower", "Сила Искры"), EKeys::Q },
	};
	return Actions;
}

FKey UMythInputConfig::ResolveKey(FName ActionId, const TMap<FName, FKey>* KeyOverrides)
{
	if (KeyOverrides)
	{
		if (const FKey* Override = KeyOverrides->Find(ActionId))
		{
			if (Override->IsValid())
			{
				return *Override;
			}
		}
	}
	for (const FMythBindableAction& Action : GetBindableActions())
	{
		if (Action.Id == ActionId)
		{
			return Action.DefaultKey;
		}
	}
	return EKeys::Invalid;
}

bool UMythInputConfig::IsReservedKey(const FKey& Key)
{
	return Key == EKeys::Escape || Key == EKeys::Tab || Key == EKeys::P || Key == EKeys::Enter;
}

UMythInputConfig* UMythInputConfig::CreateDefault(UObject* Outer, const TMap<FName, FKey>* KeyOverrides)
{
	UMythInputConfig* Config = NewObject<UMythInputConfig>(Outer);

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
	Config->Slot1 = MakeAction(Config, TEXT("IA_Slot1"), EInputActionValueType::Boolean);
	Config->Slot2 = MakeAction(Config, TEXT("IA_Slot2"), EInputActionValueType::Boolean);
	Config->Slot3 = MakeAction(Config, TEXT("IA_Slot3"), EInputActionValueType::Boolean);
	Config->Slot4 = MakeAction(Config, TEXT("IA_Slot4"), EInputActionValueType::Boolean);

	Config->Context = Config->BuildContext(KeyOverrides);
	return Config;
}

UInputMappingContext* UMythInputConfig::BuildContext(const TMap<FName, FKey>* KeyOverrides)
{
	static int32 ContextSerial = 0;
	UInputMappingContext* Context = NewObject<UInputMappingContext>(this, FName(*FString::Printf(TEXT("IMC_MythDefault_%d"), ContextSerial++)));
	auto Key = [KeyOverrides](const TCHAR* ActionId) { return ResolveKey(FName(ActionId), KeyOverrides); };

	// Movement: WASD (rebindable) -> 2D vector (X = right, Y = forward).
	MapSwizzled(Context, this, Move, Key(TEXT("MoveForward")), true, false);
	MapSwizzled(Context, this, Move, Key(TEXT("MoveBack")), true, true);
	MapSwizzled(Context, this, Move, Key(TEXT("MoveLeft")), false, true);
	MapSwizzled(Context, this, Move, Key(TEXT("MoveRight")), false, false);
	MapWithDeadZone(Context, this, Move, EKeys::Gamepad_Left2D);

	Context->MapKey(Look, EKeys::Mouse2D);
	MapWithDeadZone(Context, this, LookGamepad, EKeys::Gamepad_Right2D);

	Context->MapKey(Jump, Key(TEXT("Jump")));
	Context->MapKey(Jump, EKeys::Gamepad_FaceButton_Bottom);

	Context->MapKey(Sprint, Key(TEXT("Sprint")));
	Context->MapKey(Sprint, EKeys::Gamepad_LeftThumbstick);

	const FKey CrouchKey = Key(TEXT("Crouch"));
	Context->MapKey(Crouch, CrouchKey);
	if (CrouchKey != EKeys::C)
	{
		Context->MapKey(Crouch, EKeys::C);  // fixed secondary key
	}
	Context->MapKey(Crouch, EKeys::Gamepad_FaceButton_Right);

	Context->MapKey(Dash, Key(TEXT("Dash")));
	Context->MapKey(Dash, EKeys::Gamepad_RightShoulder);

	Context->MapKey(Fire, Key(TEXT("Fire")));
	Context->MapKey(Fire, EKeys::Gamepad_RightTrigger);

	Context->MapKey(AltFire, Key(TEXT("AltFire")));
	Context->MapKey(AltFire, EKeys::Gamepad_LeftTrigger);

	Context->MapKey(Reload, Key(TEXT("Reload")));
	Context->MapKey(Reload, EKeys::Gamepad_FaceButton_Left);

	Context->MapKey(Interact, Key(TEXT("Interact")));
	Context->MapKey(Interact, EKeys::Gamepad_FaceButton_Top);

	Context->MapKey(Power, Key(TEXT("Power")));
	Context->MapKey(Power, EKeys::Gamepad_LeftShoulder);

	Context->MapKey(NextWeapon, EKeys::MouseWheelAxis);
	Context->MapKey(NextWeapon, EKeys::Gamepad_DPad_Right);

	// Menus (pause: Esc / P / Menu, progression: Tab / View) are polled by AMythPlayerController,
	// because Enhanced Input actions do not fire while the game is paused.

	Context->MapKey(Slot1, EKeys::One);
	Context->MapKey(Slot2, EKeys::Two);
	Context->MapKey(Slot3, EKeys::Three);
	Context->MapKey(Slot4, EKeys::Four);

	return Context;
}

#undef LOCTEXT_NAMESPACE
