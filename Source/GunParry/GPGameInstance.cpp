// Copyright 2026-2027 Cinqic. All rights reserved.

#include "GPGameInstance.h"

#include "Data/GPTuning.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "GunParry.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Save/GPProfile.h"

void UGPGameInstance::Init()
{
	Super::Init();

	// The frame cap comes from the player's settings (UGPProfile, default 165), or -GPMaxFPS=<n>.
	if (UGPProfile* Profile = GetSubsystem<UGPProfile>())
	{
		Profile->ApplyGlobalSettings();
	}
	UE_LOG(LogGunParry, Log, TEXT("Frame cap %.0f FPS"), GEngine ? GEngine->GetMaxFPS() : 0.f);

	TArray<FString> Errors;
	if (const UGPTuning* Tuning = GetTuning(); Tuning && !Tuning->Validate(Errors))
	{
		for (const FString& Error : Errors)
		{
			UE_LOG(LogGunParry, Error, TEXT("Tuning: %s"), *Error);
		}
	}
}

const UGPTuning* UGPGameInstance::GetTuning() const
{
	if (!CachedTuning)
	{
		CachedTuning = TuningAsset.LoadSynchronous();
		if (!CachedTuning)
		{
			// The game still runs on the defaults if the asset is missing; say so once.
			UE_LOG(LogGunParry, Warning, TEXT("Tuning asset %s not found; using the built-in defaults"), *TuningAsset.ToString());
			if (!FallbackTuning)
			{
				FallbackTuning = NewObject<UGPTuning>(const_cast<UGPGameInstance*>(this));
			}
			CachedTuning = FallbackTuning;
		}
	}
	return CachedTuning;
}

const UDataTable* UGPGameInstance::GetWaveTable() const { return WaveTable.LoadSynchronous(); }
UMaterialParameterCollection* UGPGameInstance::GetPalette() const { return PaletteCollection.LoadSynchronous(); }
UMaterialInterface* UGPGameInstance::GetSnapMaterial() const { return SnapMaterial.LoadSynchronous(); }

UMaterialInterface* UGPGameInstance::GetOutlineMaterial(bool bDepthOnly) const
{
	return bDepthOnly ? OutlineDepthOnlyMaterial.LoadSynchronous() : OutlineMaterial.LoadSynchronous();
}
