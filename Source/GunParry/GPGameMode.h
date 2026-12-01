// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GPGameMode.generated.h"

/** The one game mode: High Score Mode. M0 wires the player character and the HUD. */
UCLASS()
class GUNPARRY_API AGPGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AGPGameMode();
};
