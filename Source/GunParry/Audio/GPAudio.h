// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "GPAudio.generated.h"

class USoundBase;

/** A caption for an important cue (section 15/17): what it was and, if it has a place, where. */
struct FGPCaption
{
	const TCHAR* Text = TEXT("");
	FVector Location = FVector::ZeroVector;
	bool bPositional = false;
	bool bThreat = false;
	double RealTime = 0.0;
};

/** The game's sounds (section 15's priority list), synthesized by Tools/audio/make_sounds.py. */
enum class EGPSound : uint8
{
	WindUpRed,   // 1: the dry scrape before a Red Eye lunge
	WindUpGreen, // 1: a rising whistle before a Green Eye bolt
	WindUpBoss,  // 1: a deep bell before a Boss slug
	EnemyShot,   //    a bolt or slug leaves the hand
	ParryRing,   // 2: bright ring, a semitone higher per parry within 3 s
	Cannon,      // 2: the Hand Cannon boom, 40 ms after the ring
	FingerShot,  // 3: snap + slide crack
	Block,       // 4: muffled slap
	InkBurst,    // 5: a Shadow dies
	Bounce,      // 6: "bwoip"
	Hurt,        //    the player takes a hit
	Reload,
	RageOn,      // 7: knuckle-crack and bass surge
	RageOff,     // 7: a falling tone
	KnockBoss,   // 1: the Boss's two-note knock before a twin shot (phase two)
	Reward,      // 5: a glassy chime as a dead Shadow's light reaches the player
	LowAmmo,     // 8: warnings
	LowHealth,
	RageReady,
	PewShot,     // "Finger gun sounds: Pew pew" replaces FingerShot ...
	PewCannon,   // ... and Cannon
	Hit,         // a shot lands on a Shadow: a short thwack into ink
	Kill,        // a shot kills: a deeper crunch with a glassy tick on top
	Step,        // a footstep on stone, quiet
	Land,        // touching down from a bounce or a fall
	Chip,        // a missed shot chips the stone: a dry tick
	MenuMove,    // menus: the choice moves or a setting steps ...
	MenuConfirm, // ... a choice is made ...
	MenuBack,    // ... or left
	WaveBell,    // a new wave: the cracked bell, far off
	LungeBoss,   // 1: the Boss coils to lunge: a stone drag and two heartbeats, rising
	HeldBoss,    // 1: the Boss draws a shot in and holds it: a hum that climbs until it lets go
	SweepBoss,   // 1: the Boss winds up the low sweep: a slab rolling faster along the floor
	GuardBoss,   //    the Boss raises its guard ...
	Guarded,     //    ... and a shot dies on it: a dry clack
	DryFire,     // the trigger with nothing left: a knuckle's dry click
	Ambience,    // the Undercroft's air, looping quietly under everything
	Count
};

/**
 * Plays the sounds. Every sound is loaded when the game starts, never mid-fight (an earlier project found
 * sounds loading during fights). Missing sounds are skipped silently. The effects volume and the
 * "Pew pew" option apply here; the music has its own volume (FGPMusic).
 */
UCLASS()
class GUNPARRY_API UGPAudio : public UObject
{
	GENERATED_BODY()

public:
	static void Preload(UObject* WorldContext);
	static void Play2D(const UObject* WorldContext, EGPSound Sound, float Pitch = 1.f, float Volume = 1.f);
	static void PlayAt(const UObject* WorldContext, EGPSound Sound, const FVector& Location, float Pitch = 1.f, float Volume = 1.f);

	/** Starts the Undercroft's air (once a world); the effects volume applies to it. */
	static void StartAmbience(const UObject* WorldContext);

	static const TCHAR* AssetName(EGPSound Sound);
	/** True for a sound that stone between it and the player muffles. Never a warning: those must be heard. */
	static bool IsMuffledByStone(EGPSound Sound);
	/** How many Shadow footsteps have played (for the motion check's report). */
	static int32 GetStepsPlayed();

	/** From the settings: the effects volume (0-1), the finger gun sound style, and mono (no panning). */
	static void SetOptions(float EffectsVolume, bool bPewPew, bool bMono);
	/** The captions of the last few important cues, newest last; the HUD shows those under 2 s old. */
	static const TArray<FGPCaption>& GetCaptions();
	/** Real time of the last wind-up cue: the music ducks briefly when danger appears. */
	static double GetLastDangerTime();

private:
	static USoundBase* Get(EGPSound Sound);
};
