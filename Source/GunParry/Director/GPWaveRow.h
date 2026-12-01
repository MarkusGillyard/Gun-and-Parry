// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GPWaveRow.generated.h"

/** One row of Data/Waves.csv, imported into DT_Waves by Tools/editor/import_waves.py. The row name is the wave number. */
USTRUCT(BlueprintType)
struct GUNPARRY_API FGPWaveRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave", meta = (ClampMin = "0", ClampMax = "4"))
	int32 Bosses = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave", meta = (ClampMin = "0", ClampMax = "64"))
	int32 Red = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave", meta = (ClampMin = "0", ClampMax = "64"))
	int32 Green = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave", meta = (ClampMin = "1", ClampMax = "16"))
	int32 MaxAlive = 4;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave", meta = (ClampMin = "1", ClampMax = "8"))
	int32 AttackSlots = 2;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Wave")
	FString Notes;
};
