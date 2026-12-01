// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Shadows/GPShadow.h"
#include "GPShadowProfile.generated.h"


/** Configures the one Shadow class as a Red Eye, Green Eye or Boss (section 8). Numbers live in UGPTuning. */
UCLASS(BlueprintType)
class GUNPARRY_API UGPShadowProfile : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shadow")
	EGPShadowKind Kind = EGPShadowKind::RedEye;
};
