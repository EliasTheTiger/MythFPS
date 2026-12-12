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
		{ TEXT("Melee"), LOCTEXT("BMelee", "Удар наручем / добивание"), EKeys::V },
		{ TEXT("UseFlask"), LOCTEXT("BFlask", "Выпить нектар"), EKeys::H },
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
	Config->Melee = MakeAction(Config, TEXT("IA_Melee"), EInputActionValueType::Boolean);
	Config->UseFlask = MakeAction(Config, TEXT("IA_UseFlask"), EInputActionValueType::Boolean);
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
	UInputMappingContext* Ctx = NewObject<UInputMappingContext>(this, FName(*FString::Printf(TEXT("IMC_MythDefault_%d"), ContextSerial++)));
	auto Key = [KeyOverrides](const TCHAR* ActionId) { return ResolveKey(FName(ActionId), KeyOverrides); };

	// Movement: WASD (rebindable) -> 2D vector (X = right, Y = forward).
	MapSwizzled(Ctx, this, Move, Key(TEXT("MoveForward")), true, false);
	MapSwizzled(Ctx, this, Move, Key(TEXT("MoveBack")), true, true);
	MapSwizzled(Ctx, this, Move, Key(TEXT("MoveLeft")), false, true);
	MapSwizzled(Ctx, this, Move, Key(TEXT("MoveRight")), false, false);
	MapWithDeadZone(Ctx, this, Move, EKeys::Gamepad_Left2D);

	Ctx->MapKey(Look, EKeys::Mouse2D);
	MapWithDeadZone(Ctx, this, LookGamepad, EKeys::Gamepad_Right2D);

	Ctx->MapKey(Jump, Key(TEXT("Jump")));
	Ctx->MapKey(Jump, EKeys::Gamepad_FaceButton_Bottom);

	Ctx->MapKey(Sprint, Key(TEXT("Sprint")));
	Ctx->MapKey(Sprint, EKeys::Gamepad_LeftThumbstick);

	const FKey CrouchKey = Key(TEXT("Crouch"));
	Ctx->MapKey(Crouch, CrouchKey);
	if (CrouchKey != EKeys::C)
	{
		Ctx->MapKey(Crouch, EKeys::C);  // fixed secondary key
	}
	Ctx->MapKey(Crouch, EKeys::Gamepad_FaceButton_Right);

	Ctx->MapKey(Dash, Key(TEXT("Dash")));
	Ctx->MapKey(Dash, EKeys::Gamepad_RightShoulder);

	Ctx->MapKey(Fire, Key(TEXT("Fire")));
	Ctx->MapKey(Fire, EKeys::Gamepad_RightTrigger);

	Ctx->MapKey(AltFire, Key(TEXT("AltFire")));
	Ctx->MapKey(AltFire, EKeys::Gamepad_LeftTrigger);

	Ctx->MapKey(Reload, Key(TEXT("Reload")));
	Ctx->MapKey(Reload, EKeys::Gamepad_FaceButton_Left);

	Ctx->MapKey(Interact, Key(TEXT("Interact")));
	Ctx->MapKey(Interact, EKeys::Gamepad_FaceButton_Top);

	Ctx->MapKey(Power, Key(TEXT("Power")));
	Ctx->MapKey(Power, EKeys::Gamepad_LeftShoulder);

	Ctx->MapKey(Melee, Key(TEXT("Melee")));
	Ctx->MapKey(Melee, EKeys::Gamepad_RightThumbstick);
	Ctx->MapKey(UseFlask, Key(TEXT("UseFlask")));
	Ctx->MapKey(UseFlask, EKeys::Gamepad_DPad_Up);

	Ctx->MapKey(NextWeapon, EKeys::MouseWheelAxis);
	Ctx->MapKey(NextWeapon, EKeys::Gamepad_DPad_Right);

	// Menus (pause: Esc / P / Menu, progression: Tab / View) are polled by AMythPlayerController,
	// because Enhanced Input actions do not fire while the game is paused.

	Ctx->MapKey(Slot1, EKeys::One);
	Ctx->MapKey(Slot2, EKeys::Two);
	Ctx->MapKey(Slot3, EKeys::Three);
	Ctx->MapKey(Slot4, EKeys::Four);

	return Ctx;
}

#undef LOCTEXT_NAMESPACE
