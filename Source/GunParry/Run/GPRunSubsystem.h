// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "GPCore/GPAchievements.h"
#include "GPCore/GPPlaytest.h"
#include "GPCore/GPScore.h"
#include "GPRunSubsystem.generated.h"

class AGPCharacter;
class AGPShadow;

/** Counts for the debug overlay, evidence reports and the results screen. */
struct FGPRunStats
{
	int32 Parries = 0;
	int32 Blocks = 0;
	int32 HitsTaken = 0;
	int32 Counters = 0;
	int32 CounterKills = 0;
	int32 Shots = 0;
	int32 ShotHits = 0;
	int32 Kills = 0;
	int32 Deaths = 0;
	int32 Retries = 0;

	void Add(const FGPRunStats& Other)
	{
		Parries += Other.Parries;
		Blocks += Other.Blocks;
		HitsTaken += Other.HitsTaken;
		Counters += Other.Counters;
		CounterKills += Other.CounterKills;
		Shots += Other.Shots;
		ShotHits += Other.ShotHits;
		Kills += Other.Kills;
		Deaths += Other.Deaths;
		Retries += Other.Retries;
	}
};

/** What the results screen shows (section 11). */
struct FGPResults
{
	int64 Score = 0;
	int64 Best = 0;
	bool bNewBest = false;
	bool bAssisted = false;
	int32 Wave = 0;
	int32 Kills = 0;
	int32 Parries = 0;
	double PeakCombo = 1.0;
	double PeakRage = 1.0;
	double Seconds = 0.0;
};

UENUM()
enum class EGPRunPhase : uint8
{
	Idle,       // title screen: nothing spawns
	Onboarding, // first run only, unscored
	Playing,
	Results,
};

/**
 * Run lifecycle, score, combo, Rage accounting and in-place retry (sections 10 and 11), over the
 * pure, tested rules in GPCore/GPScore.h. Retry resets everything in place in well under a second,
 * without reloading the map. The ruleset version is stored with every record.
 */
UCLASS()
class GUNPARRY_API UGPRunSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	void RegisterPlayer(AGPCharacter* Player);
	/**
	 * Starts a run: the onboarding first if it has never been finished, else wave 1. Extras ->
	 * Onboarding plays it again (bForceOnboarding).
	 */
	void BeginRun(bool bAllowOnboarding = true, bool bForceOnboarding = false);
	void Retry() { BeginRun(false); }
	void GoIdle();

	// Events from play.
	/** The kill as the playtest notes see it: health and ammunition as they were, not yet topped up. */
	void BeforeKillReward(const AGPShadow* Shadow, const AActor* Killer);
	void OnShadowKilled(AGPShadow* Shadow, AActor* Killer);
	/** A parry; Attacker is the Shadow and PressTime the Defend press (for Double Tap). */
	void OnParry(bool bRageParry, AActor* Attacker = nullptr, double PressTime = 0.0);
	void OnBlockedHit();
	void OnPlayerDamaged(const AActor* Attacker);
	void OnWaveStarted(int32 Wave, int32 Size);
	void OnWaveCleared(int32 Wave);
	void OnOnboardingFinished();
	void OnPlayerDied(const AActor* Killer);
	/** The player turned PLAYTEST NOTES off: the run in progress is thrown away. */
	void DiscardPlaytestNotes() { Playtest.Cancel(); }
	bool TryActivateRage();

	EGPRunPhase GetPhase() const { return Phase; }
	bool IsPlayerDead() const { return Phase == EGPRunPhase::Results; }
	bool IsScoring() const { return Phase == EGPRunPhase::Playing; }
	const GP::Score::FState& GetScore() const { return Score; }
	bool IsRage() const { return Score.IsRage(); }
	const FGPResults& GetResults() const { return Results; }
	double GetResultsRealTime() const { return ResultsRealTime; }
	double GetRunStartTime() const { return RunStart; }
	FString GetSummary() const;
	static int32 GetRulesetVersion();
	/** The newest achievement unlocked, and when (real time), for the HUD's notice. */
	FString GetLastAchievement() const { return LastAchievement; }
	double GetLastAchievementRealTime() const { return LastAchievementReal; }

	/** This run only: the pause and results screens and the lifetime totals read it. */
	FGPRunStats Stats;

private:
	/** The runs before this one since launch. GetSummary (the evidence reports) adds them back. */
	FGPRunStats EarlierStats;
	void StartStats();
	double Now() const;

	TWeakObjectPtr<AGPCharacter> PlayerRef;
	FTransform Start;
	EGPRunPhase Phase = EGPRunPhase::Idle;
	GP::Score::FState Score;
	FGPResults Results;
	double RunStart = 0.0;
	double ResultsRealTime = -1.0;
	double LastCounterKillTime = -1e9;
	bool bAssistedRun = false;

	/** The playtest notes (GPCore/GPPlaytest.h): watches only, and only with the setting on. */
	GP::Playtest::FTracker Playtest;
	GP::Playtest::FSample PlaytestSample(const AGPShadow* JustKilled = nullptr) const;
	void BeginPlaytestNotes();
	/** Writes the run's summary if one is being recorded; harmless to call again. */
	void EndPlaytestNotes(const char* Ending);

	/** Records newly unlocked achievements: the profile and the HUD notice. */
	void Award(uint32 NewBits);
	GP::Achievements::FTracker Achievements;
	FString LastAchievement;
	double LastAchievementReal = -1.0;
};
