// Copyright 2026-2027 Cinqic. All rights reserved.
// Collision channels from First Direction section 18, defined in Config/DefaultEngine.ini.
#pragma once

#include "Engine/EngineTypes.h"

namespace GPCollision
{
	inline constexpr ECollisionChannel Player = ECC_GameTraceChannel1;
	inline constexpr ECollisionChannel Shadow = ECC_GameTraceChannel2;
	inline constexpr ECollisionChannel EnemyProjectile = ECC_GameTraceChannel3; // ignores Shadows
	inline constexpr ECollisionChannel PlayerShot = ECC_GameTraceChannel4;      // trace channel
	inline constexpr ECollisionChannel Stone = ECC_GameTraceChannel5;           // trace channel: the stonework, looks only
	inline constexpr ECollisionChannel World = ECC_WorldStatic;
}
