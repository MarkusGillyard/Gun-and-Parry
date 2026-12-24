// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "GPCore/GPWaveTable.h"
#include "Shadows/GPShadow.h"
#include "GPDirectorSubsystem.generated.h"

class UGPTuning;

/**
 * Waves, spawning, attack slots, the zero-ammo rule and the first-run onboarding (sections 4 and 9).
 *
 * Waves come from Data/Waves.csv (and the endless rule after it) and flow into each other: the next
 * wave starts rising once SurgeAlive (2) or fewer Shadows remain, after a SurgeDelay (2 s) beat; a
 * full BossBreather (4 s) follows only a Boss wave. Shadows rise from ink pools (TargetPoints tagged
 * "InkPool") 10-22 m from the player and out of sight; if none qualifies for SpawnFallback (3 s),
 * the farthest pool is used. A run is seeded, so Retry replays the same wave script.
 *
 * Attack slots: a Shadow needs one to start a wind-up (the Boss has its own). New wind-ups start at
 * least WindUpSpacing apart, and only OffscreenWindUps may start off-screen at once.
 *
 * Onboarding (first run only, unscored): a Red Eye that waits until the player has moved and
 * looked around; its first wind-up plays in slow motion with "Press Defend just before it hits";
 * the player cannot die; after the parry (or three tries) a Green Eye, then a second Red Eye; then
 * "READY" and wave 1.
 */
UCLASS()
class GUNPARRY_API UGPDirectorSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	static bool ReadWaveTable(const class UDataTable& Table, std::vector<GP::Waves::FWave>& OutRows, FString& OutError);
	GP::Waves::FWave GetWave(int32 Wave) const;

	/** Starts a run (or the onboarding first). Clears every Shadow and projectile. */
	void StartRun(bool bWithOnboarding);
	/** Stops everything (title screen, death). */
	/** Sends every Shadow and shot away: before a run, and when the title comes back. */
	void ClearArena();
	void SetPaused(bool bInPaused) { bPaused = bInPaused; }

	bool TryTakeSlot(AGPShadow* Shadow, double Now);
	void ReleaseSlot(AGPShadow* Shadow, double Now);
	bool CanAttack(const AGPShadow* Shadow) const;
	void OnWindUpStarted(AGPShadow* Shadow, double Now);
	void OnShadowKilled(AGPShadow* Shadow, AActor* Killer);
	/** The player moved or looked (onboarding waits for both before the first attack). */
	void NotePlayerMoved() { bPlayerMoved = true; }
	void NotePlayerLooked() { bPlayerLooked = true; }
	void NoteFingerHit() { bFingerHit = true; }

	bool IsOnboarding() const { return Stage != EStage::Waves && Stage != EStage::Idle; }
	FString GetPrompt() const;
	int32 GetCurrentWave() const { return Wave; }
	/**
	 * Seeded replay (section 22, "a seeded retry replays identically"): every wave's spawn order is
	 * hashed; the first run to reach a wave records it, and every later run in this world must give
	 * the same hash for it.
	 */
	int32 GetReplayWavesCompared() const { return ReplayCompared; }
	int32 GetReplayMismatches() const { return ReplayMismatches; }
	int32 GetAttackSlotsInUse() const { return SlotHolders.Num(); }
	int32 GetAttackSlotsTotal() const { return GetWave(FMath::Max(1, Wave)).AttackSlots; }
	bool HasWaveTable() const { return !Rows.empty(); }
	int32 GetKills() const { return Kills; }
	int32 GetBossesKilled() const { return BossesKilled; }
	int32 GetAliveCount() const;
	const TArray<TWeakObjectPtr<AGPShadow>>& GetShadows() const { return Shadows; }
	AGPShadow* GetLivingBoss() const;

private:
	TArray<uint32> ReplayReference;
	int32 ReplayCompared = 0;
	int32 ReplayMismatches = 0;

	enum class EStage : uint8 { Idle, LearnShoot, LearnParry, LearnGreen, LearnRed, Ready, Waves };

	void StartWave(int32 Number);
	AGPShadow* Spawn(EGPShadowKind Kind, bool bAnywhere);
	const AActor* PickPool(bool bAnywhere) const;
	bool IsOnScreen(const AActor* Actor) const;
	void TickWaves(double Now);
	void TickOnboarding(double Now);
	void SetStage(EStage NewStage, double Now);

	std::vector<GP::Waves::FWave> Rows;
	GP::Waves::FEndlessRule Endless;
	UPROPERTY()
	TObjectPtr<const UGPTuning> Tuning;
	TArray<TWeakObjectPtr<AActor>> Pools;
	TArray<TWeakObjectPtr<AGPShadow>> Shadows;
	TArray<TWeakObjectPtr<AGPShadow>> SlotHolders;
	TMap<TWeakObjectPtr<AGPShadow>, int32> ShadowWave;
	TArray<EGPShadowKind> Queue;
	TMap<int32, int32> WaveRemaining;
	FRandomStream Rng;

	EStage Stage = EStage::Idle;
	double StageStart = 0.0;
	int32 Wave = 0;
	bool bWaveHasBoss = false;
	double NextWaveTime = -1.0;
	double NextSpawnTime = 0.0;
	double WaitingForPoolSince = -1.0;
	double LastWindUpStart = -1e9;
	double ZeroAmmoSince = -1.0;
	int32 Kills = 0;
	int32 BossesKilled = 0;
	int32 BossesSpawned = 0; // with the wave, a Boss's seed for its attacks: the same in every run
	int32 ParryTries = 0;
	bool bPaused = true;
	bool bBegun = false;
	bool bPlayerMoved = false;
	bool bPlayerLooked = false;
	bool bFingerHit = false;
	bool bSlowMoShown = false;
	bool bNavReported = false;
};
