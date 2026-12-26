// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GPCore/GPAttacks.h"
#include "GPCore/GPGuard.h"
#include "Shadows/GPShadowLook.h"
#include "GPShadow.generated.h"

class UGPHealthComponent;
class UGPShadowProfile;
class UGPTuning;
class UStaticMeshComponent;
class AGPCharacter;

UENUM(BlueprintType)
enum class EGPShadowKind : uint8
{
	RedEye,
	GreenEye,
	Boss,
};

/** The AI state of the Shadow's small C++ state machine (section 18: no StateTree or Behavior Tree). */
UENUM(BlueprintType)
enum class EGPShadowState : uint8
{
	Rising,
	Moving,
	WindingUp,
	Recovering,
	Staggered,
	Transition,
	Dead,
};

/** The Boss's attacks, in the order of its list (AGPShadow::BeginPlay). */
enum class EGPBossAttack : uint8
{
	Shot,  // phase one: one heavy slug, the arm raised high
	Twin,  // phase two: two slugs 0.35 s apart
	Lunge, // up close: it coils, springs and strikes
	Held,  // one slug, held well past the plain shot's time
	Sweep, // phase two: a fan of slugs along the floor
	Count
};

/**
 * One Shadow class for every enemy (section 8); only the eyes, posture and behavior differ.
 *
 * Red Eye: hunts on the navigation mesh, closes to 2.5 m, winds up 0.5 s (arm drawn back) and
 * lunges; moving out of reach makes it miss. Restores 20 health.
 * Green Eye: finds a spot 12-20 m away, flees within 8 m, and fires a slow bolt (0.6 s wind-up,
 * finger pointed) every 1.4 s, while running if it has to. Restores 17 ammo.
 * Boss: 15% larger, one red eye and one green. Above 50% health it closes to 6-10 m and fires one
 * heavy slug (0.75 s wind-up, arm raised); at 50% it shudders 1.2 s (untouchable, pushes the player
 * back, cancels its wind-up); below, it keeps 12-20 m and fires twin slugs 0.35 s apart. In both
 * phases it lunges at a player who crowds it and sometimes holds a shot past its time; phase two adds
 * a low sweep. Which attack comes next follows from its seed and from what the player does
 * (GPCore/GPAttacks.h), never from chance. It has its own attack slot. Restores everything.
 *
 * The Boss is a skill check: each of its moves asks for something the game has already taught.
 *   the shots: parry in time        the held shot: wait, do not mash     the lunge: mind your distance
 *   the sweep: bounce               the guard (GPCore/GPGuard.h): do not spray; make it attack, parry
 * From the second Boss of a run on, a lunge or a sweep leads into a shot unless it is parried.
 *
 * A wind-up needs an attack slot from the Director; wind-up times never change. Every Shadow rises
 * for 1 s from an ink pool first, untouchable and harmless.
 */
UCLASS()
class GUNPARRY_API AGPShadow : public ACharacter
{
	GENERATED_BODY()

public:
	AGPShadow();

	/**
	 * Set before FinishSpawning. HealthScale: wave scaling; EarlierBosses: Bosses already killed this
	 * run; AttackSeed: decides the order of a Boss's attacks, the same for the same Boss of every run.
	 */
	void Init(EGPShadowKind InKind, float HealthScale, int32 EarlierBosses, uint32 AttackSeed = 0);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	void Stagger(float Duration);
	void Flinch(float Duration);

	EGPShadowKind GetKind() const { return Kind; }
	EGPShadowState GetState() const { return State; }
	/** The body, for the motion check (Debug/GPMotionProbe). */
	const FGPShadowLook& GetLook() const { return Look; }
	/** The frame a hit last jolted the body (an intended jump, for the motion check). */
	uint64 GetLastImpulseFrame() const { return LastImpulseFrame; }
	bool IsAlive() const { return State != EGPShadowState::Dead; }
	bool IsRisen() const { return State != EGPShadowState::Rising; }
	int32 GetEarlierBosses() const { return EarlierBosses; }
	/** Game time the pending melee contact lands (a Red Eye's lunge or the Boss's), or a negative value. */
	double GetPendingContactTime() const;
	/** Game time the current wind-up ends (any kind), or a negative value. */
	double GetWindUpEnd() const { return State == EGPShadowState::WindingUp ? WindUpStart + WindUp : -1.0; }
	bool IsBossPhaseTwo() const { return bPhaseTwo; }
	/** The Boss's attack in progress, or its last one. */
	EGPBossAttack GetBossAttack() const { return BossAttack; }
	/** The Boss's attack that last struck or fired: what a shot in the air came from. */
	EGPBossAttack GetBossStrike() const { return BossStrike; }
	/** The Boss's forearm is up, or on its way up. */
	bool IsGuarding() const;
	/** One line for the results page: what this Shadow's last attack was, and what answers it. */
	FString GetLesson() const;

	UGPHealthComponent* GetHealth() const { return Health; }

	UPROPERTY(EditAnywhere, Category = "Shadow")
	TObjectPtr<UGPShadowProfile> Profile;

private:
	void SetState(EGPShadowState NewState);
	void CancelWindUp();
	void FinishWindUp(double EndTime);
	/** The Boss's lunge: leaves the ground toward the player, to arrive as the wind-up ends. */
	void SpringAtPlayer(double Now);
	EGPClip WindUpClip() const;
	/** The low sweep: a fan of slugs along the player's floor. */
	void FireSweep(double Time);
	void SetUpBossAttacks();
	/** The Boss's guard and what it notices of the player, every frame. */
	void UpdateBoss(double Now, const AGPCharacter* Player);
	void DropGuard();
	/** A one-shot clip after a strike (the lunge, a shot), played from Time for its length. */
	void StartAction(EGPClip Clip, double Time);
	void FireShot(double Time, float Speed, int32 Damage, float Scale);
	void OnDied(AActor* Killer);
	void OnDamaged(int32 Amount, AActor* Instigator);
	void UpdateMovement(double Now, APawn* Player);
	bool WantsToAttack(double Now, APawn* Player) const;
	bool HasLineOfSight(const APawn* Player) const;
	void UpdateLook(double Now, float DeltaTime);
	void ApplyColors();
	/** Footsteps: a step sound as each foot lands in the run and strafe clips. */
	void UpdateFootsteps();
	/** The death reaction: the killing shot knocks the body back, then it melts. */
	void UpdateDeath(float DeltaTime);
	APawn* GetPlayer() const;

	float WindUpFor() const;
	float IntervalFor() const;

	/** The shared body: skinned mesh and its clips, head collider, the Boss crack. */
	UPROPERTY()
	FGPShadowLook Look;
	uint64 LastImpulseFrame = 0;
	bool bHeld = false; // the world stood still last frame (hit-stop)
	EGPClip ActionClip = EGPClip::Idle;
	double DeathTime = 0.0;
	FVector DeathStart = FVector::ZeroVector;
	FVector DeathDirection = FVector::ZeroVector;
	float DeathSlide = 0.f;      // cm the killing shot carries the body back
	bool bDeathPooled = false;   // the second ink splash, as the body starts to melt
	int32 LastHitAmount = 0;
	double LastStepPhase = -1.0; // where the run or strafe clip was last frame (0..1)
	int32 Steps = 0;
	double ActionUntil = -1.0;
	float RiseLower = 0.f;

	UPROPERTY(VisibleAnywhere, Category = "Combat")
	TObjectPtr<UGPHealthComponent> Health;
	UPROPERTY()
	TObjectPtr<const UGPTuning> Tuning;

	EGPShadowKind Kind = EGPShadowKind::RedEye;
	float HealthScale = 1.f;
	int32 EarlierBosses = 0;
	uint32 AttackSeed = 0;
	GP::Attacks::FAttack BossAttacks[static_cast<int32>(EGPBossAttack::Count)];
	GP::Attacks::FChooser BossChooser;
	EGPBossAttack BossAttack = EGPBossAttack::Shot;
	EGPBossAttack BossStrike = EGPBossAttack::Shot;
	GP::Guard::FGuard Guard;
	bool bGuardShown = false;
	int32 GuardsRaised = 0;
	int32 HurtBy[4] = {}; // damage taken: Hand Cannon, winding up, open (staggered or recovering), between attacks
	double RisenAt = 0.0;
	bool bPlayerMashed = false; // Defend was pressed at nothing since its last attack
	bool bSprung = false; // the lunge has left the ground

	EGPShadowState State = EGPShadowState::Rising;
	double StateStart = 0.0;
	double StateEnd = 0.0;
	double WindUpStart = 0.0;
	double WindUp = 0.5;
	double NextAttackTime = 0.0;
	double FlinchEnd = 0.0;
	double NextRepath = 0.0;
	double PendingTwinShot = -1.0;
	bool bHasSlot = false;
	bool bPhaseTwo = false;
	bool bFleeing = false;
	/** Set when a path request fails: steer straight at SteerGoal instead (no navigation mesh). */
	bool bSteerDirect = false;
	FVector SteerGoal = FVector::ZeroVector;
	bool bSteerAway = false;
	/** The stuck watchdog: where the Shadow was at the last check, and when. */
	FVector ProgressAt = FVector::ZeroVector;
	double ProgressCheck = -1.0;
	int32 Unsticks = 0;
};
