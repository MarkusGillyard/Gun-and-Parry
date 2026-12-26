// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "GPGameInstance.generated.h"

class UDataTable;
class UGPTuning;
class UMaterialInterface;
class UMaterialParameterCollection;
class USubmixEffectDynamicsProcessorPreset;

/**
 * Owns the game's data references (set in Config/DefaultGame.ini) and applies the frame cap.
 * A frame cap always applies, including in automated runs: an uncapped offscreen run grew driver
 * memory to 7-10 GB in an earlier project. The cap comes from the settings (UGPProfile, default 165);
 * -GPMaxFPS=<n> overrides it.
 */
UCLASS(Config = Game)
class GUNPARRY_API UGPGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	virtual void Init() override;
	virtual void OnStart() override;

	const UGPTuning* GetTuning() const;
	const UDataTable* GetWaveTable() const;
	UMaterialParameterCollection* GetPalette() const;
	UMaterialInterface* GetSnapMaterial() const;
	UMaterialInterface* GetGradeMaterial() const;
	/** The bare test maps still show the five colors and nothing else, with ink outlines. */
	bool IsFiveColorMap(const FString& MapName) const;
	UMaterialInterface* GetOutlineMaterial(bool bDepthOnly) const;


	UPROPERTY(Config)
	TSoftObjectPtr<UGPTuning> TuningAsset;
	UPROPERTY(Config)
	TSoftObjectPtr<UDataTable> WaveTable;
	UPROPERTY(Config)
	TSoftObjectPtr<UMaterialParameterCollection> PaletteCollection;
	UPROPERTY(Config)
	TSoftObjectPtr<UMaterialInterface> SnapMaterial;
	UPROPERTY(Config)
	TSoftObjectPtr<UMaterialInterface> GradeMaterial;
	UPROPERTY(Config)
	TArray<FString> FiveColorMaps;
	UPROPERTY(Config)
	TSoftObjectPtr<UMaterialInterface> OutlineMaterial;
	UPROPERTY(Config)
	TSoftObjectPtr<UMaterialInterface> OutlineDepthOnlyMaterial;

private:
	UPROPERTY(Transient)
	mutable TObjectPtr<UGPTuning> CachedTuning;
	UPROPERTY(Transient)
	mutable TObjectPtr<UGPTuning> FallbackTuning;
	/** Holds the whole mix just under full scale, so shots, a Boss and the score together never clip. */
	UPROPERTY(Transient)
	TObjectPtr<USubmixEffectDynamicsProcessorPreset> OutputLimiter;
};
