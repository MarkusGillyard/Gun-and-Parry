// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GPCore/GPBindings.h"
#include "UObject/Object.h"
#include "GPInput.generated.h"

class UInputAction;
class UInputMappingContext;

/**
 * The game's input actions and default bindings (First Direction section 5), built in code so the
 * bindings are reviewable text rather than binary assets. Keyboard & mouse and controller share one
 * set of actions. Every button can be remapped (section 17): the bindings live in a
 * GP::Bindings::FTable and ApplyBindings rebuilds the context from it. Look, the left stick and
 * Pause stay fixed.
 *
 *   Move        WASD                 left stick
 *   LookMouse   mouse
 *   LookStick                        right stick
 *   Fire        left mouse           right trigger
 *   Defend      right mouse          left trigger (left bumper mirrors it)
 *   Parry       (unbound)            (unbound): a parry-only press, for toggle block
 *   Bounce      Space                A / Cross
 *   Reload      R                    X / Square
 *   Retry       Backspace (hold 1 s) View / Share (hold 1 s); any Fire on the death screen
 *   Rage        Q                    right bumper
 *   Pause       Esc                  Start / Options
 *
 * Menus use their own context (MenuContext): arrows / WASD / d-pad / left stick to move, Enter /
 * Space / A to confirm, Esc / Backspace / B to go back.
 */
UCLASS()
class GUNPARRY_API UGPInput : public UObject
{
	GENERATED_BODY()

public:
	/** Creates the actions and the mapping context, owned by Outer. */
	static UGPInput* Create(UObject* Outer);

	/** Rebuilds the gameplay context from a bindings table (the caller asks Enhanced Input to rebuild). */
	void ApplyBindings(const GP::Bindings::FTable& Table);

	UPROPERTY() TObjectPtr<UInputMappingContext> Context;
	UPROPERTY() TObjectPtr<UInputAction> Move;
	UPROPERTY() TObjectPtr<UInputAction> LookMouse;
	UPROPERTY() TObjectPtr<UInputAction> LookStick;
	UPROPERTY() TObjectPtr<UInputAction> Fire;
	UPROPERTY() TObjectPtr<UInputAction> Defend;
	UPROPERTY() TObjectPtr<UInputAction> Parry;
	UPROPERTY() TObjectPtr<UInputAction> Bounce;
	UPROPERTY() TObjectPtr<UInputAction> Reload;
	UPROPERTY() TObjectPtr<UInputAction> Retry;
	UPROPERTY() TObjectPtr<UInputAction> Rage;
	UPROPERTY() TObjectPtr<UInputAction> Pause;

	UPROPERTY() TObjectPtr<UInputMappingContext> MenuContext;
	UPROPERTY() TObjectPtr<UInputAction> MenuUp;
	UPROPERTY() TObjectPtr<UInputAction> MenuDown;
	UPROPERTY() TObjectPtr<UInputAction> MenuLeft;
	UPROPERTY() TObjectPtr<UInputAction> MenuRight;
	UPROPERTY() TObjectPtr<UInputAction> MenuConfirm;
	UPROPERTY() TObjectPtr<UInputAction> MenuBack;
};
