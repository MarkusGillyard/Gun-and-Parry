// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "GPSettings.generated.h"

/** Versioned player settings (section 17), saved through UGPSave. M0 stub: the version only. */
UCLASS()
class GUNPARRY_API UGPSettings : public UObject
{
	GENERATED_BODY()

public:
	static constexpr int32 CurrentVersion = 1;

	UPROPERTY()
	int32 Version = CurrentVersion;
};
