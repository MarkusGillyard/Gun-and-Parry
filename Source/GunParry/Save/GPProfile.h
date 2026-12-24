// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GPProfile.generated.h"

/** Player settings (section 17). Versioned; unknown or bad values fall back to defaults. */
struct FGPSettings
{
	static constexpr int32 Version = 1;
	float Fov = 95.f;
	float MouseSensitivity = 0.07f;
	float StickSensitivity = 1.f;   // multiplies StickTurnRate
	bool bInvertY = false;
	float MasterVolume = 1.f;
	float MusicVolume = 0.8f;
	float EffectsVolume = 1.f;
	bool bPewPew = false;          // "Finger gun sounds: Pew pew" (section 15)
	bool bMuteUnfocused = true;    // mute when the window loses focus
	bool bMono = false;            // no panning: every sound centred (captions give direction)
	bool bCaptions = false;        // captions for important cues ("Red Eye winding up, left")
	bool bPatternedEyes = false;   // eye cores patterned by color: crimson a dot, emerald a ring
	bool bHighContrastCrosshair = false;
	float HudScale = 1.f;          // 0.75 - 1.5
	bool bHitStop = true;
	bool bCameraKick = true;       // view motion: shot kick, step bob, strafe lean, landing dip, FOV punch
	bool bReducedFlashes = false;
	bool bToggleBlock = false;     // Defend toggles block; tap Defend to parry while not blocking
	int32 FrameCap = 165;          // 60, 120, 144, 165, 240 ("uncapped" still caps at 240)
	bool bWideParry = false;       // relaxed assist: 0.35 s window
	bool bSlowGame = false;        // relaxed assist: 80% game speed
	bool bPlaytestNotes = false;   // opt-in: a summary of each run, kept on this computer (GPPlaytestLog.h)
	// Controls (section 17)
	float AimAssist = 0.5f;        // 0-1, sticks only, never the mouse
	bool bHoldToFire = false;      // hold Fire to keep shooting at the fire rate
	bool bVibration = true;        // controller vibration, with its own sharp pulse for a parry
	bool bBumperJumper = false;    // controller preset: Bounce on the left bumper
	int32 PadPrompts = 0;          // GP::Bindings::EPromptChoice: auto (follow the pad), PlayStation, Xbox
	FString Bindings;              // GP::Bindings::Serialize; empty means the preset's defaults
	// Display (section 17)
	int32 WindowMode = 1;          // GP::Display::EWindow: fullscreen, borderless, windowed
	int32 ResX = 0;                // 0 x 0 follows the desktop size
	int32 ResY = 0;
	bool bVSync = false;           // off: the frame cap paces frames
	int32 Quality = 3;             // preset, LOW (0) to EPIC (3)
	float RenderScale = 1.f;       // 0.5 - 1
	float Brightness = 1.f;        // 0.5 - 1.5, an exposure change before the color pass
	bool AssistsOn() const { return bWideParry || bSlowGame; }
};

/** Local records (section 11): best scores per ruleset, kept separately for runs with relaxed assists. */
struct FGPRecords
{
	static constexpr int32 Version = 1;
	int32 Ruleset = 0;
	int64 Best = 0;
	int64 BestAssisted = 0;
	int32 BestWave = 0;
	int32 Runs = 0;
	int64 TotalKills = 0;
	int64 TotalParries = 0;
	bool bSeenContentNote = false;
	bool bOnboardingDone = false;
	/** Unlocked achievements, one bit each (GPCore/GPAchievements.h). */
	uint32 Achievements = 0;
	/** Bests from earlier rulesets, kept as history: "ruleset" -> best. */
	TMap<int32, int64> History;
};

/**
 * Settings and records on disk, written atomically with a backup (UGPSave): a damaged file falls
 * back to the backup, a missing one to defaults, and a file from a newer version is set aside
 * rather than overwritten. Everything works offline. Saved under <Saved>/Profile/.
 */
UCLASS()
class GUNPARRY_API UGPProfile : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	FGPSettings Settings;
	FGPRecords Records;

	void SaveSettings();
	void SaveRecords();
	/** Applies the settings that live outside the player (volume, frame cap, quality, render scale, VSync). */
	void ApplyGlobalSettings();
	/**
	 * Applies the window mode and resolution. A command line that sets them (-windowed, -ResX) wins,
	 * and editor sessions and offscreen runs are left alone. Also stored in Unreal's own user settings
	 * so the next launch opens the window at the right size straight away.
	 */
	void ApplyWindow();
	/** The window mode and size the window has now (for the revert check and the start-up check). */
	static bool GetWindowNow(int32& OutMode, FIntPoint& OutSize);
	static bool CanChangeWindow();

	/** Records a finished run. Returns true if it is a new best (for its assist category). */
	bool RecordRun(int64 Score, int32 Wave, int32 Kills, int32 Parries, bool bAssisted);
	int64 GetBest(bool bAssisted) const { return bAssisted ? Records.BestAssisted : Records.Best; }

	static FString Dir();

	/** Exposed for tests. */
	static FString SettingsToJson(const FGPSettings& In);
	static bool SettingsFromJson(const FString& Json, FGPSettings& Out);
	static FString RecordsToJson(const FGPRecords& In);
	static bool RecordsFromJson(const FString& Json, FGPRecords& Out, bool& bOutNewerVersion);

private:
	void LoadAll();
	bool bSettingsSetAside = false;
};
