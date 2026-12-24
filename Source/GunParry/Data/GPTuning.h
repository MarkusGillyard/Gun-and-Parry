// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GPCore/GPTuningDefaults.h"
#include "GPCore/GPWaveTable.h"
#include "GPTuning.generated.h"

/**
 * Every number in First Direction Appendix A (units: cm, seconds, cm/s), except the per-wave
 * values, which are in Data/Waves.csv. Defaults come from GPCore/GPTuningDefaults.h. Markus tunes
 * the DA_Tuning asset in the editor; every value has a ClampMin and ClampMax, which the editor
 * enforces and Validate() checks, together with the rules that tie values to each other.
 */
UCLASS(BlueprintType)
class GUNPARRY_API UGPTuning : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// ---- Player ----
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player", meta = (ClampMin = "100", ClampMax = "3000"))
	float RunSpeed = GP::Defaults::RunSpeed;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player", meta = (ClampMin = "100", ClampMax = "4000"))
	float RageSpeed = GP::Defaults::RageSpeed;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player", meta = (ClampMin = "100", ClampMax = "50000"))
	float Acceleration = GP::Defaults::Acceleration;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player", meta = (ClampMin = "100", ClampMax = "50000"))
	float Braking = GP::Defaults::Braking;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player", meta = (ClampMin = "0", ClampMax = "1"))
	float AirControl = GP::Defaults::AirControl;
	/** Upward speed of the bounce (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player", meta = (ClampMin = "100", ClampMax = "3000"))
	float BounceVelocity = GP::Defaults::BounceVelocity;
	/** Gravity multipliers while rising, near the top, and falling. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player", meta = (ClampMin = "0.1", ClampMax = "5"))
	float GravityRising = GP::Defaults::GravityRising;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player", meta = (ClampMin = "0.1", ClampMax = "5"))
	float GravityTop = GP::Defaults::GravityTop;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player", meta = (ClampMin = "0.1", ClampMax = "5"))
	float GravityFalling = GP::Defaults::GravityFalling;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player", meta = (ClampMin = "0", ClampMax = "0.5"))
	float CoyoteTime = GP::Defaults::CoyoteTime;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player", meta = (ClampMin = "0", ClampMax = "0.5"))
	float JumpBuffer = GP::Defaults::JumpBuffer;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player", meta = (ClampMin = "1", ClampMax = "1000"))
	int32 PlayerHealth = GP::Defaults::PlayerHealth;
	/** After any hit, further hits are ignored for this long. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player", meta = (ClampMin = "0", ClampMax = "2"))
	float MercyTime = GP::Defaults::MercyTime;
	/** Added in M1: below this vertical speed (cm/s) the bounce is "near the top" and uses GravityTop. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player", meta = (ClampMin = "0", ClampMax = "1000"))
	float BounceTopBand = GP::Defaults::BounceTopBand;

	// ---- Finger Gun ----
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Finger Gun", meta = (ClampMin = "1", ClampMax = "1000"))
	int32 BodyDamage = GP::Defaults::BodyDamage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Finger Gun", meta = (ClampMin = "1", ClampMax = "1000"))
	int32 HeadDamage = GP::Defaults::HeadDamage;
	/** Shots per second, semi-automatic. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Finger Gun", meta = (ClampMin = "0.5", ClampMax = "30"))
	float FireRate = GP::Defaults::FireRate;
	/** Shots per second with the hold-to-fire option. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Finger Gun", meta = (ClampMin = "0.5", ClampMax = "30"))
	float HoldFireRate = GP::Defaults::HoldFireRate;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Finger Gun", meta = (ClampMin = "1", ClampMax = "200"))
	int32 Magazine = GP::Defaults::Magazine;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Finger Gun", meta = (ClampMin = "0", ClampMax = "999"))
	int32 ReserveMax = GP::Defaults::ReserveMax;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Finger Gun", meta = (ClampMin = "0", ClampMax = "200"))
	int32 StartMagazine = GP::Defaults::StartMagazine;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Finger Gun", meta = (ClampMin = "0", ClampMax = "999"))
	int32 StartReserve = GP::Defaults::StartReserve;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Finger Gun", meta = (ClampMin = "0.1", ClampMax = "5"))
	float ReloadTime = GP::Defaults::ReloadTime;

	// ---- Hand Cannon ----
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hand Cannon", meta = (ClampMin = "1", ClampMax = "5000"))
	int32 CannonDamage = GP::Defaults::CannonDamage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hand Cannon", meta = (ClampMin = "0.5", ClampMax = "30"))
	float RageFireRate = GP::Defaults::RageFireRate;

	// ---- Defend ----
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Defend", meta = (ClampMin = "0.05", ClampMax = "1"))
	float ParryWindow = GP::Defaults::ParryWindow;
	/** After a catch, the window stays open this much longer. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Defend", meta = (ClampMin = "0", ClampMax = "0.5"))
	float ParryExtension = GP::Defaults::ParryExtension;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Defend", meta = (ClampMin = "0", ClampMax = "1"))
	float Recovery = GP::Defaults::Recovery;
	/** Parry arc in degrees, centred on the aim direction. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Defend", meta = (ClampMin = "30", ClampMax = "360"))
	float ParryArcDegrees = GP::Defaults::ParryArcDegrees;
	/** Fraction of a hit's damage taken while blocking. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Defend", meta = (ClampMin = "0", ClampMax = "1"))
	float BlockDamageTaken = GP::Defaults::BlockDamageTaken;
	/** Fraction of run speed while blocking. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Defend", meta = (ClampMin = "0.1", ClampMax = "1"))
	float BlockSpeed = GP::Defaults::BlockSpeed;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Defend", meta = (ClampMin = "0", ClampMax = "2"))
	float BossBlockPushback = GP::Defaults::BossBlockPushback;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Defend", meta = (ClampMin = "0", ClampMax = "0.3"))
	float HitStop = GP::Defaults::HitStop;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Defend", meta = (ClampMin = "0", ClampMax = "0.5"))
	float CounterSpacing = GP::Defaults::CounterSpacing;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Defend", meta = (ClampMin = "1", ClampMax = "16"))
	int32 CounterCap = GP::Defaults::CounterCap;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Defend", meta = (ClampMin = "0", ClampMax = "0.5"))
	float ParryGrace = GP::Defaults::ParryGrace;

	// ---- Stagger ----
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stagger", meta = (ClampMin = "0", ClampMax = "5"))
	float StaggerTarget = GP::Defaults::StaggerTarget;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stagger", meta = (ClampMin = "0", ClampMax = "5"))
	float StaggerBoss = GP::Defaults::StaggerBoss;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stagger", meta = (ClampMin = "0", ClampMax = "3000"))
	float StaggerPulseRadius = GP::Defaults::StaggerPulseRadius;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stagger", meta = (ClampMin = "0", ClampMax = "3"))
	float StaggerPulseDuration = GP::Defaults::StaggerPulseDuration;

	// ---- Red Eye ----
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Red Eye", meta = (ClampMin = "1", ClampMax = "10000"))
	int32 RedHealth = GP::Defaults::RedHealth;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Red Eye", meta = (ClampMin = "50", ClampMax = "3000"))
	float RedSpeed = GP::Defaults::RedSpeed;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Red Eye", meta = (ClampMin = "50", ClampMax = "1000"))
	float RedLungeRange = GP::Defaults::RedLungeRange;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Red Eye", meta = (ClampMin = "0.1", ClampMax = "3"))
	float RedWindUp = GP::Defaults::RedWindUp;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Red Eye", meta = (ClampMin = "0", ClampMax = "1000"))
	int32 RedDamage = GP::Defaults::RedDamage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Red Eye", meta = (ClampMin = "0", ClampMax = "10"))
	float RedCooldown = GP::Defaults::RedCooldown;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Red Eye", meta = (ClampMin = "0", ClampMax = "1000"))
	int32 RedHealthReward = GP::Defaults::RedHealthReward;
	/** Added in M1: the lunge hits only if the player is still this close when it lands. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Red Eye", meta = (ClampMin = "50", ClampMax = "1000"))
	float RedLungeReach = GP::Defaults::RedLungeReach;

	// ---- Green Eye ----
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Green Eye", meta = (ClampMin = "1", ClampMax = "10000"))
	int32 GreenHealth = GP::Defaults::GreenHealth;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Green Eye", meta = (ClampMin = "50", ClampMax = "3000"))
	float GreenSpeed = GP::Defaults::GreenSpeed;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Green Eye", meta = (ClampMin = "100", ClampMax = "5000"))
	float GreenRangeMin = GP::Defaults::GreenRangeMin;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Green Eye", meta = (ClampMin = "100", ClampMax = "5000"))
	float GreenRangeMax = GP::Defaults::GreenRangeMax;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Green Eye", meta = (ClampMin = "0", ClampMax = "5000"))
	float GreenFleeDistance = GP::Defaults::GreenFleeDistance;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Green Eye", meta = (ClampMin = "0.1", ClampMax = "3"))
	float GreenWindUp = GP::Defaults::GreenWindUp;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Green Eye", meta = (ClampMin = "100", ClampMax = "20000"))
	float GreenBoltSpeed = GP::Defaults::GreenBoltSpeed;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Green Eye", meta = (ClampMin = "0", ClampMax = "1000"))
	int32 GreenDamage = GP::Defaults::GreenDamage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Green Eye", meta = (ClampMin = "0.2", ClampMax = "10"))
	float GreenInterval = GP::Defaults::GreenInterval;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Green Eye", meta = (ClampMin = "0", ClampMax = "999"))
	int32 GreenAmmoReward = GP::Defaults::GreenAmmoReward;

	// ---- Boss ----
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss", meta = (ClampMin = "1", ClampMax = "100000"))
	int32 BossHealth = GP::Defaults::BossHealth;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss", meta = (ClampMin = "0", ClampMax = "10000"))
	int32 BossHealthPerEarlierBoss = GP::Defaults::BossHealthPerEarlierBoss;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss", meta = (ClampMin = "0.5", ClampMax = "3"))
	float BossScale = GP::Defaults::BossScale;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss", meta = (ClampMin = "0.1", ClampMax = "3"))
	float BossP1WindUp = GP::Defaults::BossP1WindUp;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss", meta = (ClampMin = "100", ClampMax = "20000"))
	float BossP1SlugSpeed = GP::Defaults::BossP1SlugSpeed;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss", meta = (ClampMin = "0", ClampMax = "1000"))
	int32 BossP1Damage = GP::Defaults::BossP1Damage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss", meta = (ClampMin = "0.2", ClampMax = "10"))
	float BossP1Interval = GP::Defaults::BossP1Interval;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss", meta = (ClampMin = "0.1", ClampMax = "3"))
	float BossP2WindUp = GP::Defaults::BossP2WindUp;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss", meta = (ClampMin = "0", ClampMax = "2"))
	float BossP2TwinGap = GP::Defaults::BossP2TwinGap;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss", meta = (ClampMin = "0.2", ClampMax = "10"))
	float BossP2Interval = GP::Defaults::BossP2Interval;
	/** The phase-change shudder at 50% health. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss", meta = (ClampMin = "0", ClampMax = "5"))
	float BossTransition = GP::Defaults::BossTransition;
	/** How much the Boss favors the plain shot (the twin shot in phase two) over the others that fit */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "0", ClampMax = "100"))
	float BossShotWeight = GP::Defaults::BossShotWeight;
	/** The lunge, for a player within BossLungeRange: it springs over the last BossLungeDash seconds and strikes as the wind-up ends */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "0", ClampMax = "100"))
	float BossLungeWeight = GP::Defaults::BossLungeWeight;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "0", ClampMax = "60"))
	float BossLungeCooldown = GP::Defaults::BossLungeCooldown;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "0", ClampMax = "2000"))
	float BossLungeRange = GP::Defaults::BossLungeRange;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "0.1", ClampMax = "3"))
	float BossLungeWindUp = GP::Defaults::BossLungeWindUp;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "0.05", ClampMax = "1"))
	float BossLungeDash = GP::Defaults::BossLungeDash;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "0", ClampMax = "1000"))
	float BossLungeReach = GP::Defaults::BossLungeReach;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "0", ClampMax = "1000"))
	int32 BossLungeDamage = GP::Defaults::BossLungeDamage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "0", ClampMax = "5"))
	float BossLungeRecovery = GP::Defaults::BossLungeRecovery;
	/** The held shot, from BossHeldMinRange out: held past the plain shot's time, to catch a parry pressed by habit */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "0", ClampMax = "100"))
	float BossHeldWeight = GP::Defaults::BossHeldWeight;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "0", ClampMax = "60"))
	float BossHeldCooldown = GP::Defaults::BossHeldCooldown;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "0", ClampMax = "5000"))
	float BossHeldMinRange = GP::Defaults::BossHeldMinRange;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "0.1", ClampMax = "5"))
	float BossHeldWindUp = GP::Defaults::BossHeldWindUp;
	/** How much more it favors the held shot while the player presses Defend at nothing */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "1", ClampMax = "10"))
	float BossHeldMashed = GP::Defaults::BossHeldMashed;
	/** The low sweep (phase two): a fan of slugs along the floor, to bounce over or parry */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "0", ClampMax = "100"))
	float BossSweepWeight = GP::Defaults::BossSweepWeight;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "0", ClampMax = "60"))
	float BossSweepCooldown = GP::Defaults::BossSweepCooldown;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "0", ClampMax = "5000"))
	float BossSweepMinRange = GP::Defaults::BossSweepMinRange;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "0", ClampMax = "10000"))
	float BossSweepMaxRange = GP::Defaults::BossSweepMaxRange;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "0.1", ClampMax = "3"))
	float BossSweepWindUp = GP::Defaults::BossSweepWindUp;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "100", ClampMax = "20000"))
	float BossSweepSpeed = GP::Defaults::BossSweepSpeed;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "0", ClampMax = "1000"))
	int32 BossSweepDamage = GP::Defaults::BossSweepDamage;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "1", ClampMax = "15"))
	int32 BossSweepSlugs = GP::Defaults::BossSweepSlugs;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "1", ClampMax = "30"))
	float BossSweepSpacing = GP::Defaults::BossSweepSpacing;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "0", ClampMax = "200"))
	float BossSweepHeight = GP::Defaults::BossSweepHeight;
	/** The guard: shot this often between attacks, no more than BossGuardMemory seconds apart, it raises its forearm and stops the Finger Gun */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "1", ClampMax = "100"))
	int32 BossGuardHits = GP::Defaults::BossGuardHits;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "0.1", ClampMax = "10"))
	float BossGuardMemory = GP::Defaults::BossGuardMemory;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "0", ClampMax = "2"))
	float BossGuardRaise = GP::Defaults::BossGuardRaise;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "0", ClampMax = "10"))
	float BossGuardTime = GP::Defaults::BossGuardTime;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "0", ClampMax = "30"))
	float BossGuardRest = GP::Defaults::BossGuardRest;
	/** From the second Boss of a run on, a lunge or a sweep that is not parried leads into a shot after this pause */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Boss|Attacks", meta = (ClampMin = "0", ClampMax = "5"))
	float BossLinkPause = GP::Defaults::BossLinkPause;

	// ---- Rage ----
	/** Base points (before multipliers) earned outside Rage that fill the meter. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rage", meta = (ClampMin = "1", ClampMax = "100000"))
	int32 RageCharge = GP::Defaults::RageCharge;
	/** The meter does not fill for this long after Rage ends. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rage", meta = (ClampMin = "0", ClampMax = "10"))
	float RageLockoutAfter = GP::Defaults::RageLockoutAfter;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rage", meta = (ClampMin = "1", ClampMax = "60"))
	float RageDuration = GP::Defaults::RageDuration;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rage", meta = (ClampMin = "0", ClampMax = "10"))
	float RagePerRageParry = GP::Defaults::RagePerRageParry;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rage", meta = (ClampMin = "1", ClampMax = "60"))
	float RageMaxDuration = GP::Defaults::RageMaxDuration;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rage", meta = (ClampMin = "1", ClampMax = "10"))
	float RageMultiplierStart = GP::Defaults::RageMultiplierStart;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rage", meta = (ClampMin = "1", ClampMax = "20"))
	int32 RageKillsPerStep = GP::Defaults::RageKillsPerStep;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rage", meta = (ClampMin = "0", ClampMax = "5"))
	float RageMultiplierPerStep = GP::Defaults::RageMultiplierPerStep;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rage", meta = (ClampMin = "0", ClampMax = "5"))
	float RageMultiplierPerRageParry = GP::Defaults::RageMultiplierPerRageParry;
	/** Locked by the Outline at 5x; kept here so tests can read it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rage", meta = (ClampMin = "1", ClampMax = "5"))
	float RageMultiplierCap = GP::Defaults::RageMultiplierCap;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rage", meta = (ClampMin = "0", ClampMax = "3000"))
	float RageParryRadius = GP::Defaults::RageParryRadius;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rage", meta = (ClampMin = "0", ClampMax = "16"))
	int32 RageParryTargets = GP::Defaults::RageParryTargets;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rage", meta = (ClampMin = "0", ClampMax = "2"))
	float RageHop = GP::Defaults::RageHop;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rage", meta = (ClampMin = "0", ClampMax = "2"))
	float RageUntouchable = GP::Defaults::RageUntouchable;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rage", meta = (ClampMin = "0", ClampMax = "10"))
	float RageParryCooldown = GP::Defaults::RageParryCooldown;

	// ---- Score ----
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Score", meta = (ClampMin = "0", ClampMax = "100000"))
	int32 ScoreRed = GP::Defaults::ScoreRed;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Score", meta = (ClampMin = "0", ClampMax = "100000"))
	int32 ScoreGreen = GP::Defaults::ScoreGreen;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Score", meta = (ClampMin = "0", ClampMax = "100000"))
	int32 ScoreBoss = GP::Defaults::ScoreBoss;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Score", meta = (ClampMin = "0", ClampMax = "100000"))
	int32 ScoreBossPerEarlier = GP::Defaults::ScoreBossPerEarlier;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Score", meta = (ClampMin = "0", ClampMax = "100000"))
	int32 ScoreParry = GP::Defaults::ScoreParry;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Score", meta = (ClampMin = "0", ClampMax = "100000"))
	int32 ScoreHeadshotKill = GP::Defaults::ScoreHeadshotKill;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Score", meta = (ClampMin = "0", ClampMax = "100000"))
	int32 ScoreExtraParryKill = GP::Defaults::ScoreExtraParryKill;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Score", meta = (ClampMin = "0", ClampMax = "100000"))
	int32 ScoreAirborneKill = GP::Defaults::ScoreAirborneKill;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Score", meta = (ClampMin = "0", ClampMax = "100000"))
	int32 ScoreWaveClearPerWave = GP::Defaults::ScoreWaveClearPerWave;

	// ---- Combo ----
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo", meta = (ClampMin = "0", ClampMax = "20"))
	int32 ComboKillSteps = GP::Defaults::ComboKillSteps;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo", meta = (ClampMin = "0", ClampMax = "20"))
	int32 ComboParrySteps = GP::Defaults::ComboParrySteps;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo", meta = (ClampMin = "0", ClampMax = "1"))
	float ComboPerStep = GP::Defaults::ComboPerStep;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo", meta = (ClampMin = "1", ClampMax = "10"))
	float ComboCap = GP::Defaults::ComboCap;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo", meta = (ClampMin = "0.5", ClampMax = "30"))
	float ComboTimer = GP::Defaults::ComboTimer;
	/** Steps removed by a blocked hit (Appendix A lists it under Defend and Combo; it is one value). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo", meta = (ClampMin = "0", ClampMax = "100"))
	int32 ComboBlockLoss = GP::Defaults::ComboBlockLoss;
	/** Fraction of the combo kept after taking damage (0.5: it halves). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combo", meta = (ClampMin = "0", ClampMax = "1"))
	float ComboDamageKeep = GP::Defaults::ComboDamageKeep;

	// ---- Director (per-wave values are in Data/Waves.csv) ----
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Director", meta = (ClampMin = "0", ClampMax = "3"))
	float WindUpSpacing = GP::Defaults::WindUpSpacing;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Director", meta = (ClampMin = "0", ClampMax = "8"))
	int32 OffscreenWindUps = GP::Defaults::OffscreenWindUps;
	/** The next wave starts rising when this many Shadows or fewer remain. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Director", meta = (ClampMin = "0", ClampMax = "16"))
	int32 SurgeAlive = GP::Defaults::SurgeAlive;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Director", meta = (ClampMin = "0", ClampMax = "30"))
	float SurgeDelay = GP::Defaults::SurgeDelay;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Director", meta = (ClampMin = "0", ClampMax = "30"))
	float BossBreather = GP::Defaults::BossBreather;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Director", meta = (ClampMin = "0", ClampMax = "10000"))
	float SpawnDistanceMin = GP::Defaults::SpawnDistanceMin;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Director", meta = (ClampMin = "0", ClampMax = "10000"))
	float SpawnDistanceMax = GP::Defaults::SpawnDistanceMax;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Director", meta = (ClampMin = "0", ClampMax = "5"))
	float SpawnRise = GP::Defaults::SpawnRise;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Director", meta = (ClampMin = "0", ClampMax = "30"))
	float SpawnFallback = GP::Defaults::SpawnFallback;
	/** With zero ammo this long and no Green Eye alive, the next spawn is a Green Eye. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Director", meta = (ClampMin = "0", ClampMax = "60"))
	float ZeroAmmoDelay = GP::Defaults::ZeroAmmoDelay;
	/** Every wave has at least this share of each standard type. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Director", meta = (ClampMin = "0", ClampMax = "0.5"))
	float TypeFloor = GP::Defaults::TypeFloor;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Director", meta = (ClampMin = "0", ClampMax = "1"))
	float HealthScalePerWave = GP::Defaults::HealthScalePerWave;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Director", meta = (ClampMin = "0", ClampMax = "1000"))
	int32 HealthScaleAfterWave = GP::Defaults::HealthScaleAfterWave;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Director", meta = (ClampMin = "0", ClampMax = "10"))
	float HealthScaleMax = GP::Defaults::HealthScaleMax;
	/** Waves after the last row of Data/Waves.csv: standard credits, Boss interval, Bosses on those waves, alive at once, attack slots. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Director|Endless", meta = (ClampMin = "1", ClampMax = "64"))
	int32 EndlessStandardCredits = GP::Defaults::EndlessStandardCredits;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Director|Endless", meta = (ClampMin = "0", ClampMax = "100"))
	int32 EndlessBossEvery = GP::Defaults::EndlessBossEvery;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Director|Endless", meta = (ClampMin = "0", ClampMax = "4"))
	int32 EndlessBossesPerBossWave = GP::Defaults::EndlessBossesPerBossWave;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Director|Endless", meta = (ClampMin = "1", ClampMax = "16"))
	int32 EndlessMaxAlive = GP::Defaults::EndlessMaxAlive;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Director|Endless", meta = (ClampMin = "1", ClampMax = "8"))
	int32 EndlessAttackSlots = GP::Defaults::EndlessAttackSlots;

	// ---- Camera ----
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "60", ClampMax = "120"))
	float FirstPersonFov = GP::Defaults::FirstPersonFov;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "60", ClampMax = "120"))
	float FovMin = GP::Defaults::FovMin;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "60", ClampMax = "120"))
	float FovMax = GP::Defaults::FovMax;
	/** Added in M1: mouse look, degrees per count. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "0.005", ClampMax = "1"))
	float MouseSensitivity = GP::Defaults::MouseSensitivity;
	/** Added in M1: stick look, degrees per second at full tilt. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "30", ClampMax = "720"))
	float StickTurnRate = GP::Defaults::StickTurnRate;

	// ---- Assists ----
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Assists", meta = (ClampMin = "0.05", ClampMax = "1"))
	float AssistParryWindow = GP::Defaults::AssistParryWindow;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Assists", meta = (ClampMin = "0.25", ClampMax = "1"))
	float AssistGameSpeed = GP::Defaults::AssistGameSpeed;

	/**
	 * Checks every value against its ClampMin/ClampMax (in builds that keep property metadata:
	 * the editor and its tests) and the rules that tie values together (in every build).
	 * Returns true when there are no problems; each problem is added to OutErrors.
	 */
	bool Validate(TArray<FString>& OutErrors) const;

	/** Number of float and int properties that carry both ClampMin and ClampMax (editor builds). */
	int32 CountRangedProperties(TArray<FString>* OutMissing = nullptr) const;

	/** The endless-wave rule as the pure core uses it. */
	GP::Waves::FEndlessRule GetEndlessRule() const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
