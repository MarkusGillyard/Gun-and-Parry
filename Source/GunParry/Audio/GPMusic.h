// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GPMusic.generated.h"

class UAudioComponent;
class UObject;

/** What the music is playing for. */
enum class EGPMusicMood : uint8
{
	Menu, // title, settings, content note, opening
	Run,  // the base layer, plus the Boss layer while a Boss lives
	Rage, // the run's layers plus the Rage layer
	Dead, // the run's layers, filtered down (section 15: "filtered down on death")
};

/**
 * The adaptive score (section 15; Tools/audio/score.py). Three game layers of one length
 * start together and keep playing in sync, silent or not (the sound waves are set to play when
 * silent; Tools/editor/import_audio.py); the mood only fades them in and out, and every change
 * waits for the next beat. A separate menu theme. Music ducks briefly when a wind-up sounds, is
 * filtered down on death and in the pause menu, and keeps playing while the game is paused.
 * Owned by the player controller (its components belong to its world).
 */
USTRUCT()
struct FGPMusic
{
	GENERATED_BODY()

	enum ELayer : uint8 { Menu, Base, Boss, Rage, LayerCount };

	UPROPERTY()
	TArray<TObjectPtr<UAudioComponent>> Layers;

	/**
	 * Once a frame, in real time. Volume is the music volume setting (0-1). Slow motion (Rage waking)
	 * plunges the fight's music under water, and it surfaces with the world; low health dulls it.
	 */
	void Tick(UObject* Owner, EGPMusicMood Mood, bool bBoss, bool bPaused, bool bSlowMotion, bool bLowHealth, float Volume, double RealNow, float RealDelta);

	/** Logging for evidence runs: the mood and each layer's current gain. */
	FString Describe() const;

private:
	void Start(UObject* Owner);
	void RestartRun(double RealNow);

	bool bStarted = false;
	bool bRunPlaying = false;
	double RunStartReal = 0.0;
	EGPMusicMood Applied = EGPMusicMood::Menu;
	EGPMusicMood Pending = EGPMusicMood::Menu;
	bool bAppliedBoss = false;
	bool bPendingBoss = false;
	double PendingAt = -1.0;
	float Gain[LayerCount] = {0.f, 0.f, 0.f, 0.f};
	float Duck = 1.f;
	float Cutoff = 20000.f;
};
