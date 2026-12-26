// Copyright 2026-2027 Cinqic. All rights reserved.

#include "Look/GPLookSubsystem.h"

#include "Engine/PostProcessVolume.h"
#include "GPCore/GPDisplay.h"
#include "Save/GPProfile.h"
#include "Engine/World.h"
#include "GPGameInstance.h"
#include "GunParry.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

bool UGPLookSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

bool UGPLookSubsystem::IsForwardShading()
{
	static const IConsoleVariable* Forward = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ForwardShading"));
	return Forward && Forward->GetInt() != 0;
}

void UGPLookSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	const UGPGameInstance* GameInstance = Cast<UGPGameInstance>(InWorld.GetGameInstance());
	if (!GameInstance)
	{
		return;
	}
	bColorPass = !FParse::Param(FCommandLine::Get(), TEXT("GPRawTonemap"));
	// The hall is painted in natural color and graded; the bare test maps keep the old five-color picture.
	bFiveColor = FParse::Param(FCommandLine::Get(), TEXT("GPFiveColor"))
		|| (GameInstance->IsFiveColorMap(UWorld::RemovePIEPrefix(InWorld.GetMapName())) && !FParse::Param(FCommandLine::Get(), TEXT("GPNatural")));
	bOutline = bFiveColor && !FParse::Param(FCommandLine::Get(), TEXT("GPNoOutline"));
	bDepthOnly = IsForwardShading();

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Volume = InWorld.SpawnActor<APostProcessVolume>(Params);
	if (!Volume)
	{
		return;
	}
	Volume->bUnbound = true;
	Volume->Priority = 1000.f;
	FPostProcessSettings& S = Volume->Settings;
	S.bOverride_AutoExposureMethod = true;
	S.AutoExposureMethod = AEM_Manual;
	S.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	S.AutoExposureApplyPhysicalCameraExposure = false;
	S.bOverride_AutoExposureBias = true;
	S.AutoExposureBias = 0.f; // brightness, below
	S.bOverride_BloomIntensity = true;
	S.BloomIntensity = 0.f;
	S.bOverride_VignetteIntensity = true;
	S.VignetteIntensity = 0.f;
	S.bOverride_FilmGrainIntensity = true;
	S.FilmGrainIntensity = 0.f;
	S.bOverride_SceneFringeIntensity = true;
	S.SceneFringeIntensity = 0.f;
	S.bOverride_MotionBlurAmount = true;
	S.MotionBlurAmount = 0.f;

	if (bOutline)
	{
		if (UMaterialInterface* Outline = GameInstance->GetOutlineMaterial(bDepthOnly))
		{
			S.WeightedBlendables.Array.Add(FWeightedBlendable(1.f, Outline));
		}
		else
		{
			UE_LOG(LogGunParry, Error, TEXT("Look: outline material missing"));
		}
	}
	if (UMaterialInterface* Snap = bFiveColor ? GameInstance->GetSnapMaterial() : GameInstance->GetGradeMaterial())
	{
		S.WeightedBlendables.Array.Add(FWeightedBlendable(1.f, Snap));
	}
	else
	{
		UE_LOG(LogGunParry, Error, TEXT("Look: color pass material missing; the signal colors are NOT guaranteed"));
	}
	if (UMaterialParameterCollection* Palette = GameInstance->GetPalette())
	{
		UKismetMaterialLibrary::SetScalarParameterValue(&InWorld, Palette, TEXT("ColorPassOn"), bColorPass ? 1.f : 0.f);
	}
	if (const UGPProfile* Profile = GameInstance->GetSubsystem<UGPProfile>())
	{
		SetBrightness(Profile->Settings.Brightness);
	}
	UE_LOG(LogGunParry, Log, TEXT("Look: %s, color pass %s, outline %s%s, forward shading %d"),
		bFiveColor ? TEXT("five colors") : TEXT("natural color"), bColorPass ? TEXT("on") : TEXT("off"), bOutline ? TEXT("on") : TEXT("off"),
		bDepthOnly ? TEXT(" (depth only)") : TEXT(""), bDepthOnly ? 1 : 0);
}

void UGPLookSubsystem::SetBrightness(float Brightness)
{
	if (Volume)
	{
		Volume->Settings.AutoExposureBias = GP::Display::BrightnessToStops(Brightness);
	}
}
