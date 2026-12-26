// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "GPLookSubsystem.generated.h"

class APostProcessVolume;

/**
 * Applies the five-color look to every game world (section 14). It adds one unbound post-process
 * volume carrying the outline pass and the color pass, both placed after tonemapping, so the five
 * colors come out exactly whatever the filmic tonemapper does to them. Exposure is fixed; bloom,
 * vignette and grain are off. Maps need nothing of their own.
 *
 * The outline uses depth and normals, or depth alone under forward shading (no normal buffer).
 * Command-line switches for the M0 proof: -GPRawTonemap turns the color pass off (to measure the
 * tonemapper's drift), -GPNoOutline turns the outline off.
 */
UCLASS()
class GUNPARRY_API UGPLookSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	bool IsColorPassOn() const { return bColorPass; }
	bool IsOutlineOn() const { return bOutline; }
	bool IsOutlineDepthOnly() const { return bDepthOnly; }

	static bool IsForwardShading();

	/** Brightness (section 17): an exposure change before the color pass, so the five colors stay exact. */
	void SetBrightness(float Brightness);

private:
	UPROPERTY(Transient)
	TObjectPtr<APostProcessVolume> Volume;

	bool bColorPass = true;
	bool bFiveColor = false;
	bool bOutline = true;
	bool bDepthOnly = false;
};
