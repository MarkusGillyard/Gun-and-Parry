// Copyright 2026-2027 Cinqic. All rights reserved.

#include "GPGameInstance.h"

#include "AudioMixerBlueprintLibrary.h"
#include "Data/GPTuning.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "GunParry.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Save/GPProfile.h"
#include "SubmixEffects/AudioMixerSubmixEffectDynamicsProcessor.h"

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

void UGPGameInstance::OnStart()
{
	Super::OnStart();
	if (OutputLimiter)
	{
		return;
	}
	OutputLimiter = NewObject<USubmixEffectDynamicsProcessorPreset>(this);
	FSubmixEffectDynamicsProcessorSettings Limiter;
	Limiter.DynamicsProcessorType = ESubmixEffectDynamicsProcessorType::Limiter;
	Limiter.PeakMode = ESubmixEffectDynamicsPeakMode::Peak;
	Limiter.LinkMode = ESubmixEffectDynamicsChannelLinkMode::Peak; // both ears together: the picture stays put
	Limiter.ThresholdDb = -1.f;
	Limiter.KneeBandwidthDb = 0.f;
	Limiter.LookAheadMsec = 4.f; // turns down before a peak arrives, so its attack is not cut
	Limiter.AttackTimeMsec = 0.f; // at once: with any attack time the engine follows an average, and peaks slip by
	Limiter.ReleaseTimeMsec = 90.f;
	OutputLimiter->Settings = Limiter; // not SetSettings(): attaching reads this, and would undo that
	UAudioMixerBlueprintLibrary::AddMasterSubmixEffect(this, OutputLimiter);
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

UMaterialInterface* UGPGameInstance::GetGradeMaterial() const { return GradeMaterial.LoadSynchronous(); }

bool UGPGameInstance::IsFiveColorMap(const FString& MapName) const { return FiveColorMaps.Contains(MapName); }

UMaterialInterface* UGPGameInstance::GetOutlineMaterial(bool bDepthOnly) const
{
	return bDepthOnly ? OutlineDepthOnlyMaterial.LoadSynchronous() : OutlineMaterial.LoadSynchronous();
}
