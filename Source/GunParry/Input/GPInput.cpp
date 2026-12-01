// Copyright 2026-2027 Cinqic. All rights reserved.

#include "Input/GPInput.h"

#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"

namespace
{
	UInputAction* MakeAction(UObject* Outer, const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* Action = NewObject<UInputAction>(Outer, Name);
		Action->ValueType = Type;
		return Action;
	}

	void Negate(UInputMappingContext* Context, FEnhancedActionKeyMapping& Mapping, bool bX, bool bY)
	{
		UInputModifierNegate* Modifier = NewObject<UInputModifierNegate>(Context);
		Modifier->bX = bX;
		Modifier->bY = bY;
		Modifier->bZ = false;
		Mapping.Modifiers.Add(Modifier);
	}

	void Swizzle(UInputMappingContext* Context, FEnhancedActionKeyMapping& Mapping)
	{
		UInputModifierSwizzleAxis* Modifier = NewObject<UInputModifierSwizzleAxis>(Context);
		Modifier->Order = EInputAxisSwizzle::YXZ;
		Mapping.Modifiers.Add(Modifier);
	}

	void DeadZone(UInputMappingContext* Context, FEnhancedActionKeyMapping& Mapping)
	{
		UInputModifierDeadZone* Modifier = NewObject<UInputModifierDeadZone>(Context);
		Modifier->LowerThreshold = 0.15f;
		Mapping.Modifiers.Add(Modifier);
	}
}

UGPInput* UGPInput::Create(UObject* Outer)
{
	UGPInput* In = NewObject<UGPInput>(Outer);
	UInputMappingContext* C = NewObject<UInputMappingContext>(In, TEXT("IMC_GunParry"));
	In->Context = C;

	In->Move = MakeAction(In, TEXT("IA_Move"), EInputActionValueType::Axis2D);
	In->LookMouse = MakeAction(In, TEXT("IA_LookMouse"), EInputActionValueType::Axis2D);
	In->LookStick = MakeAction(In, TEXT("IA_LookStick"), EInputActionValueType::Axis2D);
	In->Fire = MakeAction(In, TEXT("IA_Fire"), EInputActionValueType::Boolean);
	In->Defend = MakeAction(In, TEXT("IA_Defend"), EInputActionValueType::Boolean);
	In->Bounce = MakeAction(In, TEXT("IA_Bounce"), EInputActionValueType::Boolean);
	In->Reload = MakeAction(In, TEXT("IA_Reload"), EInputActionValueType::Boolean);
	In->Retry = MakeAction(In, TEXT("IA_Retry"), EInputActionValueType::Boolean);
	In->Parry = MakeAction(In, TEXT("IA_Parry"), EInputActionValueType::Boolean);
	In->Rage = MakeAction(In, TEXT("IA_Rage"), EInputActionValueType::Boolean);
	In->Pause = MakeAction(In, TEXT("IA_Pause"), EInputActionValueType::Boolean);
	In->ApplyBindings(GP::Bindings::Defaults());

	UInputMappingContext* M = NewObject<UInputMappingContext>(In, TEXT("IMC_GunParryMenu"));
	In->MenuContext = M;
	In->MenuUp = MakeAction(In, TEXT("IA_MenuUp"), EInputActionValueType::Boolean);
	In->MenuDown = MakeAction(In, TEXT("IA_MenuDown"), EInputActionValueType::Boolean);
	In->MenuLeft = MakeAction(In, TEXT("IA_MenuLeft"), EInputActionValueType::Boolean);
	In->MenuRight = MakeAction(In, TEXT("IA_MenuRight"), EInputActionValueType::Boolean);
	In->MenuConfirm = MakeAction(In, TEXT("IA_MenuConfirm"), EInputActionValueType::Boolean);
	In->MenuBack = MakeAction(In, TEXT("IA_MenuBack"), EInputActionValueType::Boolean);
	// Menus and Pause work while the game is paused.
	for (UInputAction* Action : {In->MenuUp.Get(), In->MenuDown.Get(), In->MenuLeft.Get(), In->MenuRight.Get(), In->MenuConfirm.Get(), In->MenuBack.Get(), In->Pause.Get()})
	{
		Action->bTriggerWhenPaused = true;
	}
	for (const FKey& Key : {EKeys::Up, EKeys::W, EKeys::Gamepad_DPad_Up, EKeys::Gamepad_LeftStick_Up}) M->MapKey(In->MenuUp, Key);
	for (const FKey& Key : {EKeys::Down, EKeys::S, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_LeftStick_Down}) M->MapKey(In->MenuDown, Key);
	for (const FKey& Key : {EKeys::Left, EKeys::A, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_LeftStick_Left}) M->MapKey(In->MenuLeft, Key);
	for (const FKey& Key : {EKeys::Right, EKeys::D, EKeys::Gamepad_DPad_Right, EKeys::Gamepad_LeftStick_Right}) M->MapKey(In->MenuRight, Key);
	for (const FKey& Key : {EKeys::Enter, EKeys::SpaceBar, EKeys::LeftMouseButton, EKeys::Gamepad_FaceButton_Bottom}) M->MapKey(In->MenuConfirm, Key);
	for (const FKey& Key : {EKeys::Escape, EKeys::BackSpace, EKeys::Gamepad_FaceButton_Right, EKeys::Gamepad_Special_Right}) M->MapKey(In->MenuBack, Key);
	return In;
}

void UGPInput::ApplyBindings(const GP::Bindings::FTable& Table)
{
	using namespace GP::Bindings;
	UInputMappingContext* C = Context;
	C->UnmapAll();
	auto KeyOf = [](const std::string& Name) { return FKey(FName(UTF8_TO_TCHAR(Name.c_str()))); };
	auto Get = [&Table](EAction Action) -> const FBinding& { return Table[static_cast<int>(Action)]; };

	// Move: X is right, Y is forward. The keyboard's four keys are remappable; the stick is fixed.
	if (!Get(EAction::MoveRight).Keyboard.empty())
	{
		C->MapKey(Move, KeyOf(Get(EAction::MoveRight).Keyboard));
	}
	if (!Get(EAction::MoveLeft).Keyboard.empty())
	{
		Negate(C, C->MapKey(Move, KeyOf(Get(EAction::MoveLeft).Keyboard)), true, false);
	}
	if (!Get(EAction::MoveForward).Keyboard.empty())
	{
		Swizzle(C, C->MapKey(Move, KeyOf(Get(EAction::MoveForward).Keyboard)));
	}
	if (!Get(EAction::MoveBack).Keyboard.empty())
	{
		FEnhancedActionKeyMapping& Back = C->MapKey(Move, KeyOf(Get(EAction::MoveBack).Keyboard));
		Swizzle(C, Back);
		Negate(C, Back, true, true);
	}
	DeadZone(C, C->MapKey(Move, EKeys::Gamepad_Left2D));

	// Look: X turns right, Y (negated) looks up.
	Negate(C, C->MapKey(LookMouse, EKeys::Mouse2D), false, true);
	FEnhancedActionKeyMapping& Stick = C->MapKey(LookStick, EKeys::Gamepad_Right2D);
	DeadZone(C, Stick);
	Negate(C, Stick, false, true);

	const TPair<EAction, UInputAction*> Buttons[] = {
		{EAction::Fire, Fire}, {EAction::Defend, Defend}, {EAction::Parry, Parry}, {EAction::Bounce, Bounce},
		{EAction::Reload, Reload}, {EAction::Rage, Rage}, {EAction::Retry, Retry},
	};
	for (const TPair<EAction, UInputAction*>& Button : Buttons)
	{
		const FBinding& B = Get(Button.Key);
		for (const std::string* Name : {&B.Keyboard, &B.Pad, &B.PadMirror})
		{
			if (!Name->empty())
			{
				C->MapKey(Button.Value, KeyOf(*Name));
			}
		}
	}
	C->MapKey(Pause, EKeys::Escape);
	C->MapKey(Pause, EKeys::Gamepad_Special_Right);
}
