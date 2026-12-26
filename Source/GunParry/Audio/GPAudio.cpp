// Copyright 2026-2027 Cinqic. All rights reserved.

#include "Audio/GPAudio.h"

#include "Components/AudioComponent.h"
#include "GPCollision.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	TStrongObjectPtr<USoundBase> GLoaded[static_cast<int32>(EGPSound::Count)];
	TStrongObjectPtr<USoundAttenuation> GAttenuation;
	TStrongObjectPtr<USoundAttenuation> GStoneAttenuation; // as far, but muffled by stone in the way
	TStrongObjectPtr<USoundAttenuation> GNearAttenuation; // footsteps: heard close by only
	double GLastStep = -1e9;
	int32 GStepsPlayed = 0;
	bool GPreloaded = false;
	float GEffectsVolume = 1.f;
	bool GPewPew = false;
	double GLastDanger = -1e9;
	bool GMono = false;
	TArray<FGPCaption> GCaptions;
	TWeakObjectPtr<UAudioComponent> GAmbience;

	const TCHAR* AudioCaption(EGPSound Sound, bool& bOutThreat)
	{
		bOutThreat = true;
		switch (Sound)
		{
		case EGPSound::WindUpRed: return TEXT("RED EYE WINDING UP");
		case EGPSound::WindUpGreen: return TEXT("GREEN EYE AIMING");
		case EGPSound::WindUpBoss: return TEXT("BOSS WINDING UP");
		case EGPSound::KnockBoss: return TEXT("BOSS: TWIN SHOT");
		case EGPSound::LungeBoss: return TEXT("BOSS: LUNGE");
		case EGPSound::HeldBoss: return TEXT("BOSS: HELD SHOT");
		case EGPSound::SweepBoss: return TEXT("BOSS: LOW SWEEP");
		default: break;
		}
		bOutThreat = false;
		switch (Sound)
		{
		case EGPSound::GuardBoss: return TEXT("BOSS GUARDING");
		case EGPSound::LowAmmo: return TEXT("LOW AMMO");
		case EGPSound::LowHealth: return TEXT("LOW HEALTH");
		case EGPSound::RageReady: return TEXT("RAGE READY");
		default: return nullptr;
		}
	}

	void AudioAddCaption(EGPSound Sound, const FVector& Location, bool bPositional)
	{
		bool bThreat = false;
		if (const TCHAR* Text = AudioCaption(Sound, bThreat))
		{
			if (GCaptions.Num() >= 4)
			{
				GCaptions.RemoveAt(0);
			}
			GCaptions.Add({Text, Location, bPositional, bThreat, FPlatformTime::Seconds()});
		}
	}

	EGPSound AudioSwap(EGPSound Sound)
	{
		if (GPewPew)
		{
			if (Sound == EGPSound::FingerShot) return EGPSound::PewShot;
			if (Sound == EGPSound::Cannon) return EGPSound::PewCannon;
		}
		return Sound;
	}

	void AudioMuffle(FSoundAttenuationSettings& Settings)
	{
		// The Stone trace meets the stonework alone, so neither the player nor a Shadow muffles anything.
		Settings.bEnableOcclusion = true;
		Settings.OcclusionTraceChannel = GPCollision::Stone;
		Settings.OcclusionLowPassFilterFrequency = 1100.f;
		Settings.OcclusionVolumeAttenuation = 0.75f;
		Settings.OcclusionInterpolationTime = 0.1f;
	}

	bool AudioIsDanger(EGPSound Sound)
	{
		return Sound == EGPSound::WindUpRed || Sound == EGPSound::WindUpGreen || Sound == EGPSound::WindUpBoss || Sound == EGPSound::KnockBoss
			|| Sound == EGPSound::LungeBoss || Sound == EGPSound::HeldBoss || Sound == EGPSound::SweepBoss;
	}
}

const TCHAR* UGPAudio::AssetName(EGPSound Sound)
{
	switch (Sound)
	{
	case EGPSound::WindUpRed: return TEXT("S_WindUpRed");
	case EGPSound::WindUpGreen: return TEXT("S_WindUpGreen");
	case EGPSound::WindUpBoss: return TEXT("S_WindUpBoss");
	case EGPSound::EnemyShot: return TEXT("S_EnemyShot");
	case EGPSound::RageOn: return TEXT("S_RageOn");
	case EGPSound::RageOff: return TEXT("S_RageOff");
	case EGPSound::ParryRing: return TEXT("S_ParryRing");
	case EGPSound::Cannon: return TEXT("S_Cannon");
	case EGPSound::FingerShot: return TEXT("S_FingerShot");
	case EGPSound::Block: return TEXT("S_Block");
	case EGPSound::InkBurst: return TEXT("S_InkBurst");
	case EGPSound::Bounce: return TEXT("S_Bounce");
	case EGPSound::Hurt: return TEXT("S_Hurt");
	case EGPSound::Reload: return TEXT("S_Reload");
	case EGPSound::KnockBoss: return TEXT("S_KnockBoss");
	case EGPSound::LungeBoss: return TEXT("S_LungeBoss");
	case EGPSound::HeldBoss: return TEXT("S_HeldBoss");
	case EGPSound::SweepBoss: return TEXT("S_SweepBoss");
	case EGPSound::GuardBoss: return TEXT("S_GuardBoss");
	case EGPSound::Guarded: return TEXT("S_Guarded");
	case EGPSound::Reward: return TEXT("S_Reward");
	case EGPSound::LowAmmo: return TEXT("S_LowAmmo");
	case EGPSound::LowHealth: return TEXT("S_LowHealth");
	case EGPSound::RageReady: return TEXT("S_RageReady");
	case EGPSound::PewShot: return TEXT("S_PewShot");
	case EGPSound::PewCannon: return TEXT("S_PewCannon");
	case EGPSound::Hit: return TEXT("S_Hit");
	case EGPSound::Kill: return TEXT("S_Kill");
	case EGPSound::Step: return TEXT("S_Step");
	case EGPSound::Land: return TEXT("S_Land");
	case EGPSound::Chip: return TEXT("S_Chip");
	case EGPSound::MenuMove: return TEXT("S_MenuMove");
	case EGPSound::MenuConfirm: return TEXT("S_MenuConfirm");
	case EGPSound::MenuBack: return TEXT("S_MenuBack");
	case EGPSound::WaveBell: return TEXT("S_WaveBell");
	case EGPSound::DryFire: return TEXT("S_DryFire");
	case EGPSound::Ambience: return TEXT("S_Ambience");
	default: return TEXT("");
	}
}

bool UGPAudio::IsMuffledByStone(EGPSound Sound)
{
	// Where a Shadow is, told by ear: a step or a shot from behind a pillar sounds like it.
	return Sound == EGPSound::Step || Sound == EGPSound::EnemyShot || Sound == EGPSound::InkBurst;
}

void UGPAudio::Preload(UObject* WorldContext)
{
	if (GPreloaded)
	{
		return;
	}
	GPreloaded = true;
	// Spatialized so a wind-up behind the player is heard behind (section 15: wind-ups spatialized).
	GAttenuation.Reset(NewObject<USoundAttenuation>());
	GAttenuation->Attenuation.bAttenuate = true;
	GAttenuation->Attenuation.bSpatialize = !GMono;
	GAttenuation->Attenuation.FalloffDistance = 5000.f;
	GNearAttenuation.Reset(NewObject<USoundAttenuation>());
	GNearAttenuation->Attenuation.bAttenuate = true;
	GNearAttenuation->Attenuation.bSpatialize = !GMono;
	GNearAttenuation->Attenuation.FalloffDistance = 1800.f;
	AudioMuffle(GNearAttenuation->Attenuation);
	GStoneAttenuation.Reset(NewObject<USoundAttenuation>());
	GStoneAttenuation->Attenuation = GAttenuation->Attenuation;
	AudioMuffle(GStoneAttenuation->Attenuation);
	for (int32 Index = 0; Index < static_cast<int32>(EGPSound::Count); ++Index)
	{
		const FString Name = AssetName(static_cast<EGPSound>(Index));
		const FString Path = FString::Printf(TEXT("/Game/GunParry/Audio/%s.%s"), *Name, *Name);
		GLoaded[Index].Reset(LoadObject<USoundBase>(nullptr, *Path, nullptr, LOAD_NoWarn));
	}
}

USoundBase* UGPAudio::Get(EGPSound Sound)
{
	const int32 Index = static_cast<int32>(Sound);
	return Index >= 0 && Index < static_cast<int32>(EGPSound::Count) ? GLoaded[Index].Get() : nullptr;
}

int32 UGPAudio::GetStepsPlayed()
{
	return GStepsPlayed;
}

void UGPAudio::SetOptions(float EffectsVolume, bool bPewPew, bool bMono)
{
	GEffectsVolume = FMath::Clamp(EffectsVolume, 0.f, 1.f);
	GPewPew = bPewPew;
	GMono = bMono;
	if (GAmbience.IsValid())
	{
		GAmbience->SetVolumeMultiplier(FMath::Max(0.001f, GEffectsVolume)); // never 0: that would stop it
	}
	if (GAttenuation)
	{
		GAttenuation->Attenuation.bSpatialize = !GMono;
	}
	if (GStoneAttenuation)
	{
		GStoneAttenuation->Attenuation.bSpatialize = !GMono;
	}
	if (GNearAttenuation)
	{
		GNearAttenuation->Attenuation.bSpatialize = !GMono;
	}
}

void UGPAudio::StartAmbience(const UObject* WorldContext)
{
	if (GAmbience.IsValid() && GAmbience->IsPlaying())
	{
		return;
	}
	if (USoundBase* Asset = Get(EGPSound::Ambience))
	{
		// As a UI sound, so it goes on under Pause.
		GAmbience = UGameplayStatics::CreateSound2D(WorldContext, Asset, FMath::Max(0.001f, GEffectsVolume), 1.f, 0.f, nullptr, false, false);
		if (GAmbience.IsValid())
		{
			GAmbience->bIsUISound = true;
			GAmbience->FadeIn(2.f, 1.f);
		}
	}
}

const TArray<FGPCaption>& UGPAudio::GetCaptions()
{
	return GCaptions;
}

double UGPAudio::GetLastDangerTime()
{
	return GLastDanger;
}

void UGPAudio::Play2D(const UObject* WorldContext, EGPSound Sound, float Pitch, float Volume)
{
	AudioAddCaption(Sound, FVector::ZeroVector, false);
	if (USoundBase* Asset = Get(AudioSwap(Sound)); Asset && GEffectsVolume > 0.f)
	{
		UGameplayStatics::PlaySound2D(WorldContext, Asset, Volume * GEffectsVolume, Pitch);
	}
}

void UGPAudio::PlayAt(const UObject* WorldContext, EGPSound Sound, const FVector& Location, float Pitch, float Volume)
{
	if (AudioIsDanger(Sound))
	{
		GLastDanger = FPlatformTime::Seconds();
	}
	AudioAddCaption(Sound, Location, true);
	const bool bStep = Sound == EGPSound::Step;
	if (bStep)
	{
		// A dozen Shadows running is a lot of feet: at most one step every 40 ms, so they texture
		// the mix rather than drown the wind-ups.
		const double Now = FPlatformTime::Seconds();
		if (Now - GLastStep < 0.04)
		{
			return;
		}
		GLastStep = Now;
		++GStepsPlayed;
	}
	if (USoundBase* Asset = Get(AudioSwap(Sound)); Asset && GEffectsVolume > 0.f)
	{
		USoundAttenuation* Attenuation = bStep ? GNearAttenuation.Get() : IsMuffledByStone(Sound) ? GStoneAttenuation.Get() : GAttenuation.Get();
		UGameplayStatics::PlaySoundAtLocation(WorldContext, Asset, Location, GEffectsVolume * Volume, Pitch, 0.f, Attenuation);
	}
}
