// Copyright 2026-2027 Cinqic. All rights reserved.

#include "GPGameMode.h"

#include "Player/GPCharacter.h"
#include "Player/GPPlayerController.h"
#include "UI/GPHUD.h"

AGPGameMode::AGPGameMode()
{
	DefaultPawnClass = AGPCharacter::StaticClass();
	HUDClass = AGPHUD::StaticClass();
	PlayerControllerClass = AGPPlayerController::StaticClass();
}
