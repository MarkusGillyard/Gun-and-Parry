// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GPRageComponent.generated.h"

/** The Rage meter, activation, multiplier and Rage parry (section 10). M0 stub. */
UCLASS(ClassGroup = (GunParry), meta = (BlueprintSpawnableComponent))
class GUNPARRY_API UGPRageComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** Base points banked toward the next Rage. */
	int32 GetMeter() const { return Meter; }
	bool IsActive() const { return bActive; }

private:
	int32 Meter = 0;
	bool bActive = false;
};
