// Copyright 2026-2027 Cinqic. All rights reserved.
// Pure C++ (no engine headers): built by the engine and by Tests/Core/run.sh.
//
// Starting values from First Direction Appendix A, in Unreal units (cm, seconds, cm/s). UGPTuning
// takes its defaults from here, so the pure-rule tests and the game start from the same numbers.
// Markus tunes the DA_Tuning asset; these are only its defaults. The per-wave values (mix, alive at
// once, attack slots) are in Data/Waves.csv, the other half of Appendix A.
#pragma once

namespace GP::Defaults
{
	// Player
	inline constexpr float RunSpeed = 950.f;
	inline constexpr float RageSpeed = 1190.f;
	inline constexpr float Acceleration = 6000.f;
	inline constexpr float Braking = 4000.f;
	inline constexpr float AirControl = 0.75f;
	inline constexpr float BounceVelocity = 760.f;
	inline constexpr float GravityRising = 1.6f;
	inline constexpr float GravityTop = 0.6f;
	inline constexpr float GravityFalling = 2.2f;
	inline constexpr float CoyoteTime = 0.1f;
	inline constexpr float JumpBuffer = 0.15f;
	inline constexpr int PlayerHealth = 100;
	inline constexpr float MercyTime = 0.25f;
	// Added in M1 (not in Appendix A): below this vertical speed (cm/s) the bounce counts as "near the
	// top" and uses GravityTop.
	inline constexpr float BounceTopBand = 150.f;

	// Finger Gun
	inline constexpr int BodyDamage = 25;
	inline constexpr int HeadDamage = 50;
	inline constexpr float FireRate = 6.f;
	inline constexpr float HoldFireRate = 5.f;
	inline constexpr int Magazine = 17;
	inline constexpr int ReserveMax = 51;
	inline constexpr int StartMagazine = 17;
	inline constexpr int StartReserve = 34;
	inline constexpr float ReloadTime = 0.9f;

	// Hand Cannon
	inline constexpr int CannonDamage = 150;
	inline constexpr float RageFireRate = 4.f;

	// Defend
	inline constexpr float ParryWindow = 0.25f;
	inline constexpr float ParryExtension = 0.1f;
	inline constexpr float Recovery = 0.2f;
	inline constexpr float ParryArcDegrees = 220.f;
	inline constexpr float BlockDamageTaken = 0.f; // fraction of the hit
	inline constexpr float BlockSpeed = 0.7f;      // fraction of run speed
	inline constexpr float BossBlockPushback = 0.35f;
	inline constexpr float HitStop = 0.05f;
	inline constexpr float CounterSpacing = 0.08f;
	inline constexpr int CounterCap = 5;
	inline constexpr float ParryGrace = 0.1f;

	// Stagger
	inline constexpr float StaggerTarget = 0.8f;
	inline constexpr float StaggerBoss = 1.2f;
	inline constexpr float StaggerPulseRadius = 800.f;
	inline constexpr float StaggerPulseDuration = 0.4f;

	// Red Eye
	inline constexpr int RedHealth = 100;
	inline constexpr float RedSpeed = 800.f;
	inline constexpr float RedLungeRange = 250.f;
	inline constexpr float RedWindUp = 0.5f;
	inline constexpr int RedDamage = 20;
	inline constexpr float RedCooldown = 1.5f;
	inline constexpr int RedHealthReward = 20;
	// Added in M1: the lunge hits if the player is still within this distance when it lands
	// ("moving out of reach makes it miss").
	inline constexpr float RedLungeReach = 300.f;

	// Green Eye
	inline constexpr int GreenHealth = 80;
	inline constexpr float GreenSpeed = 650.f;
	inline constexpr float GreenRangeMin = 1200.f;
	inline constexpr float GreenRangeMax = 2000.f;
	inline constexpr float GreenFleeDistance = 800.f;
	inline constexpr float GreenWindUp = 0.6f;
	inline constexpr float GreenBoltSpeed = 2000.f;
	inline constexpr int GreenDamage = 15;
	inline constexpr float GreenInterval = 1.4f;
	inline constexpr int GreenAmmoReward = 17;

	// Boss
	// Long enough for its questions to be asked: a parry and its opening are worth about 300. (800, and
	// 100 more per earlier Boss, before 0.15.0: three exchanges, whatever it did. Later Bosses link their
	// attacks instead of growing.)
	inline constexpr int BossHealth = 1300;
	inline constexpr int BossHealthPerEarlierBoss = 0;
	inline constexpr float BossScale = 1.15f;
	inline constexpr float BossP1WindUp = 0.75f;
	inline constexpr float BossP1SlugSpeed = 1800.f;
	inline constexpr int BossP1Damage = 30;
	inline constexpr float BossP1Interval = 2.4f;
	inline constexpr float BossP2WindUp = 0.65f;
	inline constexpr float BossP2TwinGap = 0.35f;
	inline constexpr float BossP2Interval = 2.0f;
	inline constexpr float BossTransition = 1.2f;
	// The Boss's other attacks (GPAttacks.h chooses; the plain and the twin shot above have weight 3).
	inline constexpr float BossShotWeight = 3.f;
	// The lunge: for a player who crowds it. It coils, springs over the last BossLungeDash seconds and
	// strikes exactly as the wind-up ends. Backing out of reach makes it miss.
	inline constexpr float BossLungeWeight = 5.f;
	inline constexpr float BossLungeCooldown = 6.f;
	inline constexpr float BossLungeRange = 450.f;
	inline constexpr float BossLungeWindUp = 0.7f;
	inline constexpr float BossLungeDash = 0.2f;
	inline constexpr float BossLungeReach = 280.f;
	inline constexpr int BossLungeDamage = 30;
	inline constexpr float BossLungeRecovery = 0.9f;
	// The held shot: drawn in and held well past the plain shot's time, so a parry pressed by habit is
	// over before the slug comes. It looks and sounds different from the start.
	inline constexpr float BossHeldWeight = 2.f;
	inline constexpr float BossHeldCooldown = 6.f;
	inline constexpr float BossHeldMinRange = 400.f;
	inline constexpr float BossHeldWindUp = 1.25f;
	// How much more it favors the held shot while the player presses Defend at nothing.
	inline constexpr float BossHeldMashed = 3.f;
	// The low sweep (phase two): a fan of slugs along the floor. Bounce over it, or parry it.
	inline constexpr float BossSweepWeight = 2.5f;
	inline constexpr float BossSweepCooldown = 7.f;
	inline constexpr float BossSweepMinRange = 500.f;
	inline constexpr float BossSweepMaxRange = 1800.f;
	inline constexpr float BossSweepWindUp = 0.9f;
	inline constexpr float BossSweepSpeed = 1300.f;
	inline constexpr int BossSweepDamage = 20;
	inline constexpr int BossSweepSlugs = 11;
	inline constexpr float BossSweepSpacing = 7.f; // degrees
	inline constexpr float BossSweepHeight = 40.f; // above the player's floor
	// The guard (GPGuard.h): shot this often between attacks, it raises its forearm.
	inline constexpr int BossGuardHits = 2;
	inline constexpr float BossGuardMemory = 1.f;
	inline constexpr float BossGuardRaise = 0.15f;
	inline constexpr float BossGuardTime = 2.f;
	inline constexpr float BossGuardRest = 0.4f;
	// From the second Boss of a run on, a lunge or a sweep that is not parried leads into a shot after
	// this pause.
	inline constexpr float BossLinkPause = 0.3f;

	// Rage
	inline constexpr int RageCharge = 1500; // base points, before multipliers
	inline constexpr float RageLockoutAfter = 1.f;
	inline constexpr float RageDuration = 10.f;
	inline constexpr float RagePerRageParry = 1.5f;
	inline constexpr float RageMaxDuration = 15.f;
	inline constexpr float RageMultiplierStart = 2.f;
	inline constexpr int RageKillsPerStep = 2;
	inline constexpr float RageMultiplierPerStep = 1.f;
	inline constexpr float RageMultiplierPerRageParry = 1.f;
	inline constexpr float RageMultiplierCap = 5.f;
	inline constexpr float RageParryRadius = 800.f;
	inline constexpr int RageParryTargets = 8;
	inline constexpr float RageHop = 0.4f;
	inline constexpr float RageUntouchable = 0.6f;
	inline constexpr float RageParryCooldown = 1.5f;

	// Score
	inline constexpr int ScoreRed = 100;
	inline constexpr int ScoreGreen = 150;
	inline constexpr int ScoreBoss = 1000;
	inline constexpr int ScoreBossPerEarlier = 250;
	inline constexpr int ScoreParry = 50;
	inline constexpr int ScoreHeadshotKill = 50;
	inline constexpr int ScoreExtraParryKill = 100;
	inline constexpr int ScoreAirborneKill = 50;
	inline constexpr int ScoreWaveClearPerWave = 100;

	// Combo
	inline constexpr int ComboKillSteps = 1;
	inline constexpr int ComboParrySteps = 2;
	inline constexpr float ComboPerStep = 0.1f;
	inline constexpr float ComboCap = 2.f;
	inline constexpr float ComboTimer = 5.f;
	inline constexpr int ComboBlockLoss = 5;    // steps; Appendix A lists it under Defend and Combo
	inline constexpr float ComboDamageKeep = 0.5f; // taking damage halves the combo

	// Director (the per-wave values are in Data/Waves.csv)
	inline constexpr float WindUpSpacing = 0.35f;
	inline constexpr int OffscreenWindUps = 1;
	inline constexpr int SurgeAlive = 2;
	inline constexpr float SurgeDelay = 2.f;
	inline constexpr float BossBreather = 4.f;
	inline constexpr float SpawnDistanceMin = 1000.f;
	inline constexpr float SpawnDistanceMax = 2200.f;
	inline constexpr float SpawnRise = 1.f;
	inline constexpr float SpawnFallback = 3.f;
	inline constexpr float ZeroAmmoDelay = 5.f;
	inline constexpr float TypeFloor = 0.3f;
	inline constexpr float HealthScalePerWave = 0.04f;
	inline constexpr int HealthScaleAfterWave = 10;
	inline constexpr float HealthScaleMax = 1.f; // +100%
	// Waves after the last row of Data/Waves.csv (section 9, "20+")
	inline constexpr int EndlessStandardCredits = 14;
	inline constexpr int EndlessBossEvery = 5;
	inline constexpr int EndlessBossesPerBossWave = 2;
	inline constexpr int EndlessMaxAlive = 12;
	inline constexpr int EndlessAttackSlots = 4;

	// Camera
	inline constexpr float FirstPersonFov = 95.f;
	inline constexpr float FovMin = 80.f;
	inline constexpr float FovMax = 110.f;
	// Added in M1: look speed. Mouse in degrees per count, stick in degrees per second at full tilt.
	inline constexpr float MouseSensitivity = 0.07f;
	inline constexpr float StickTurnRate = 220.f;

	// Assists
	inline constexpr float AssistParryWindow = 0.35f;
	inline constexpr float AssistGameSpeed = 0.8f;
}
