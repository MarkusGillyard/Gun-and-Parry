// Copyright 2026-2027 Cinqic. All rights reserved.

#include "Audio/GPMusic.h"

#include "Audio/GPAudio.h"
#include "Components/AudioComponent.h"
#include "GPCore/GPFeel.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWave.h"

namespace
{
	// Tools/audio/score.py: the fight is written at 138 BPM, so changes land on the beat.
	constexpr double MusicBeat = 60.0 / 138.0;
	constexpr float MusicFade = 0.6f;     // seconds for a layer to fade fully in or out
	constexpr float MusicOpening = 0.04f; // the base layer comes in at once: a run opens with its first stroke
	constexpr double MusicDuckTime = 0.45; // real seconds the music dips after a wind-up cue
	constexpr float MusicDuck = 0.6f;
	// The mix: wind-ups and the parry first, music last (section 15).
	const float MusicLayerGain[FGPMusic::LayerCount] = {0.70f, 0.44f, 0.40f, 0.45f}; // menu, base, Boss, Rage
	const TCHAR* const MusicAssets[FGPMusic::LayerCount] = {TEXT("S_Music_Menu"), TEXT("S_Music_Base"), TEXT("S_Music_Boss"), TEXT("S_Music_Rage")};

	bool MusicIsRun(EGPMusicMood Mood) { return Mood != EGPMusicMood::Menu; }
}

void FGPMusic::Start(UObject* Owner)
{
	bStarted = true;
	Layers.Reset();
	for (int32 Index = 0; Index < LayerCount; ++Index)
	{
		const FString Path = FString::Printf(TEXT("/Game/GunParry/Audio/%s.%s"), MusicAssets[Index], MusicAssets[Index]);
		USoundWave* Wave = LoadObject<USoundWave>(nullptr, *Path, nullptr, LOAD_NoWarn);
		UAudioComponent* Component = Wave ? UGameplayStatics::CreateSound2D(Owner, Wave, 0.f, 1.f, 0.f, nullptr, false, false) : nullptr;
		if (Component)
		{
			Component->bIsUISound = true; // keeps playing while the game is paused
			Component->SetLowPassFilterEnabled(true);
			Component->SetLowPassFilterFrequency(20000.f);
		}
		Layers.Add(Component);
	}
	if (Layers[Menu])
	{
		Layers[Menu]->Play();
	}
}

void FGPMusic::RestartRun(double RealNow)
{
	// The three game layers start together from the top, so they stay in sync.
	for (int32 Index = Base; Index < LayerCount; ++Index)
	{
		if (Layers[Index])
		{
			Layers[Index]->Play(0.f);
		}
		Gain[Index] = 0.f;
	}
	RunStartReal = RealNow;
	bRunPlaying = true;
}

void FGPMusic::Tick(UObject* Owner, EGPMusicMood Mood, bool bBoss, bool bPaused, bool bSlowMotion, bool bLowHealth, float Volume, double RealNow, float RealDelta)
{
	if (!bStarted)
	{
		Start(Owner);
	}
	if (Layers.Num() != LayerCount)
	{
		return;
	}
	// A run starting (from the menus) begins the score at once; every other change waits for the
	// next beat of the running score.
	if (MusicIsRun(Mood) && !bRunPlaying)
	{
		RestartRun(RealNow);
		Applied = Pending = Mood;
		bAppliedBoss = bPendingBoss = bBoss;
		PendingAt = -1.0;
	}
	else if (Mood != Pending || bBoss != bPendingBoss)
	{
		Pending = Mood;
		bPendingBoss = bBoss;
		const double Beats = FMath::CeilToDouble((RealNow - RunStartReal) / MusicBeat);
		PendingAt = bRunPlaying ? RunStartReal + Beats * MusicBeat : RealNow;
	}
	if (PendingAt >= 0.0 && RealNow >= PendingAt)
	{
		Applied = Pending;
		bAppliedBoss = bPendingBoss;
		PendingAt = -1.0;
		if (Applied == EGPMusicMood::Menu)
		{
			bRunPlaying = false; // the next run starts the score from the top
		}
	}

	float Target[LayerCount] = {0.f, 0.f, 0.f, 0.f};
	if (Applied == EGPMusicMood::Menu)
	{
		Target[Menu] = 1.f;
	}
	else
	{
		Target[Base] = 1.f;
		Target[Boss] = bAppliedBoss ? 1.f : 0.f;
		Target[Rage] = Applied == EGPMusicMood::Rage ? 1.f : 0.f;
	}
	for (int32 Index = 0; Index < LayerCount; ++Index)
	{
		const float Step = RealDelta / (Index == Base && Target[Base] > 0.f ? MusicOpening : MusicFade);
		Gain[Index] = FMath::Clamp(Gain[Index] + FMath::Clamp(Target[Index] - Gain[Index], -Step, Step), 0.f, 1.f);
	}
	const float WantDuck = RealNow - UGPAudio::GetLastDangerTime() < MusicDuckTime ? MusicDuck : 1.f;
	Duck = FMath::FInterpTo(Duck, WantDuck, RealDelta, 12.f);
	const float WantCutoff = static_cast<float>(GP::Feel::MusicCutoff(Applied == EGPMusicMood::Dead, bPaused, bSlowMotion, bLowHealth));
	Cutoff = FMath::Exp(FMath::FInterpTo(FMath::Loge(Cutoff), FMath::Loge(WantCutoff), RealDelta, bSlowMotion ? 16.f : 4.f));

	for (int32 Index = 0; Index < LayerCount; ++Index)
	{
		if (UAudioComponent* Layer = Layers[Index])
		{
			Layer->SetVolumeMultiplier(FMath::Max(0.0001f, Gain[Index] * MusicLayerGain[Index] * Duck * Volume));
			Layer->SetLowPassFilterFrequency(Index == Menu ? 20000.f : Cutoff);
			if (Index == Menu && Gain[Menu] > 0.f && !Layer->IsPlaying())
			{
				Layer->Play();
			}
		}
	}
}

FString FGPMusic::Describe() const
{
	static const TCHAR* const Names[] = {TEXT("menu"), TEXT("run"), TEXT("rage"), TEXT("dead")};
	return FString::Printf(TEXT("mood=%s menu=%.2f base=%.2f boss=%.2f rage=%.2f duck=%.2f cutoff=%.0f"),
		Names[static_cast<int32>(Applied)], Gain[Menu], Gain[Base], Gain[Boss], Gain[Rage], Duck, Cutoff);
}
