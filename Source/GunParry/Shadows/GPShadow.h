// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Shadows/GPShadowLook.h"
#include "GPShadow.generated.h"

class UGPHealthComponent;
class UGPShadowProfile;
class UGPTuning;
class UStaticMeshComponent;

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

/**
 * One Shadow class for every enemy (section 8); only the eyes, posture and behavior differ.
 *
 * Red Eye: hunts on the navigation mesh, closes to 2.5 m, winds up 0.5 s (arm drawn back) and
 * lunges; moving out of reach makes it miss. Restores 20 health.
 * Green Eye: finds a spot 12-20 m away, flees within 8 m, and fires a slow bolt (0.6 s wind-up,
 * finger pointed) every 1.4 s, while running if it has to. Restores 17 ammo.
 * Boss: 15% larger, one red eye and one green. Above 50% health it closes to 6-10 m and fires one
 * heavy slug (0.75 s wind-up, arm raised); at 50% it shudders 1.2 s (untouchable, pushes the player
 * back, cancels its wind-up); below, it keeps 12-20 m and fires twin slugs 0.35 s apart. It has its
 * own attack slot. Restores everything.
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

	/** Set before FinishSpawning. HealthScale: wave scaling; EarlierBosses: Bosses already killed this run. */
	void Init(EGPShadowKind InKind, float HealthScale, int32 EarlierBosses);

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
	/** Game time the pending melee contact lands (Red Eye wind-up), or a negative value. */
	double GetPendingContactTime() const;
	/** Game time the current wind-up ends (any kind), or a negative value. */
	double GetWindUpEnd() const { return State == EGPShadowState::WindingUp ? WindUpStart + WindUp : -1.0; }
	bool IsBossPhaseTwo() const { return bPhaseTwo; }

	UGPHealthComponent* GetHealth() const { return Health; }

	UPROPERTY(EditAnywhere, Category = "Shadow")
	TObjectPtr<UGPShadowProfile> Profile;

private:
	void SetState(EGPShadowState NewState);
	void CancelWindUp();
	void FinishWindUp(double EndTime);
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
