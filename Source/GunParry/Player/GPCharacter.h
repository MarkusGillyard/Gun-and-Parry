// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GPCore/GPFeel.h"
#include "Shadows/GPShadowLook.h"
#include "GPCharacter.generated.h"

class AGPShadow;
class UCameraComponent;
class UGPDefendComponent;
class UGPHealthComponent;
class UGPInput;
class UGPRageComponent;
class UGPTuning;
class UGPWeaponComponent;
class UStaticMeshComponent;
struct FGPShotResult;
struct FInputActionValue;
enum class EGPAttackResult : uint8;

/**
 * The player (sections 5, 6, 7, 10 and 13). A 40 x 92 cm capsule seen in first person only
 * (Markus, 2026-11-30: third person is out of scope and kept as a possible future feature; see
 * Docs/DECISIONS.md). The camera's ray finds the aim point, a trace from the chest decides the hit;
 * the parry arc follows the aim.
 *
 * The bounce: BounceVelocity up; gravity x GravityRising while rising, x GravityTop near the top,
 * x GravityFalling coming down; coyote time and a jump buffer (the "pogo").
 *
 * Shadow Rage (section 10): press Rage with a full meter for 0.25 s of slow motion and
 * invulnerability, then two Hand Cannons (4 shots/s, no ammo) and +25% speed. A Rage parry also
 * shoots every Shadow within 8 m in sight (up to 8) and hops the player 0.4 s out of danger,
 * untouchable for 0.6 s, at most once every 1.5 s.
 *
 * -GPBot=parry|block|idle|play plays unattended for evidence runs: it faces the nearest Shadow and
 * parries (or blocks, or ignores) every lunge and bolt using their exact contact times; "play" also
 * shoots and uses Rage, for whole-run soak tests. Every mode retries from the death screen.
 */
UCLASS()
class GUNPARRY_API AGPCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	/** While a menu shows the Undercroft from elsewhere, the player's body casts no shadow there and its hands are put away. */
	void SetOffstage(bool bInOffstage);
	AGPCharacter();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	/** An attack from Attacker (may be null if it has died) lands at ContactTime for Damage, coming from FromLocation. */
	void ReceiveAttack(AActor* Attacker, double ContactTime, int32 Damage, const FVector& FromLocation);
	/** A Shadow died: its eye light streaks in (Red: health, Green: ammo, Boss: everything). */
	void OnShadowKilled(AGPShadow* Shadow);
	/** The clips the arms perform, without their AN_Shadow_ (for the test that none is missing). */
	static TConstArrayView<const TCHAR*> GetHandClipNames();
	/** In-place retry: back to the start with full health and ammo. */
	void ResetForRetry(const FTransform& Start);
	/** Onboarding's "READY": health and ammo back to their starting values. */
	void RefillForWaveOne();
	/** Re-reads the settings (FOV, look, assists). */
	void ApplySettings();

	bool IsAlive() const;
	UGPDefendComponent* GetDefend() const { return Defend; }
	UGPWeaponComponent* GetWeapon() const { return Weapon; }
	UGPHealthComponent* GetHealth() const { return Health; }
	/** What ended the run and what answers it, for the results page; empty if no Shadow did. */
	const FString& GetDeathLesson() const { return DeathLesson; }
	double GetLastParryRealTime() const { return LastParryRealTime; }
	double GetLastHurtRealTime() const { return LastHurtRealTime; }
	/** The last few blows taken, for the HUD to point at: when (real time) and where they came from. */
	struct FHurt
	{
		double RealTime = -1e9;
		FVector From = FVector::ZeroVector;
	};
	static constexpr int32 HurtsKept = 3;
	const FHurt& GetHurt(int32 Index) const { return Hurts[Index]; }
	const FHurt& GetLastHurt() const { return Hurts[(NextHurt + HurtsKept - 1) % HurtsKept]; }
	/** Real time of the last trigger pull with no ammo at all. */
	double GetLastDryRealTime() const { return LastDryRealTime; }
	/** From the low-health warning until health is well clear of it. */
	bool IsLowOnHealth() const { return bWarnedHealth && IsAlive(); }
	/** The quarter second of slow motion as Rage begins. */
	bool IsRageWaking() const { return RageSlowEndReal > 0.0; }
	bool IsShotBlockedByCover() const { return bAimBlocked; }
	/** The last shot that hit a Shadow, for the HUD's hit marker: real time, and whether it killed. */
	double GetLastHitRealTime() const { return LastHitRealTime; }
	bool WasLastHitKill() const { return bLastHitKill; }
	bool WasLastHitHead() const { return bLastHitHead; }
	/** For the motion check (Debug/GPMotionProbe): the hands, the view, what each hand plays. */
	class USkeletalMeshComponent* GetHandMesh(bool bLeft) const { return bLeft ? LeftForearm : RightHand; }
	UCameraComponent* GetViewCamera() const { return FirstPersonCamera; }
	int32 GetHandClip(bool bLeft) const { return bLeft ? LeftClip : RightClip; }
	static const TCHAR* HandClipName(int32 Clip);
	/** The frame an intended kick (a shot, a hit, a landing) last moved the hands. */
	uint64 GetLastImpulseFrame() const { return LastImpulseFrame; }

	static constexpr float EyeHeight = 64.f;

private:
	void OnMove(const FInputActionValue& Value);
	void OnLookMouse(const FInputActionValue& Value);
	void OnLookStick(const FInputActionValue& Value);
	void OnFire();
	void OnFireHeld();
	void OnParryPressed();
	void OnDefendPressed();
	void OnDefendReleased();
	void OnBouncePressed();
	void OnReload();
	void OnRetryPressed();
	void OnRetryReleased();
	void OnRagePressed();

	void OnAttackResolved(EGPAttackResult Result, AActor* Attacker);
	void OnCounterDue(AActor* Target);
	void OnFingerShot(const FGPShotResult& Result);
	void OnCannonShot(const FGPShotResult& Result);
	void OnRageShot(const FGPShotResult& Result);
	void OnDied(AActor* Killer);
	void OnDryFire();

	void UpdateBounce(double Now);
	void UpdateRage(double Now, double RealNow);
	/**
	 * The first-person feel on top of what the arms perform, all on springs (GP::Feel): shots kick the
	 * hand and the view, the arms lag behind the look and the movement, the view sinks with each step,
	 * dips on landing and rides with the body through starts and stops. Camera motion follows
	 * the Camera Kick setting; the aim itself never moves (shots still go down the crosshair).
	 */
	void UpdateHands(double RealNow, float DeltaTime);
	/** Landing and footsteps: the dip, the step sounds. */
	void UpdateFooting(float DeltaTime);
	/** A hit on a Shadow: the marker, the sound, and on a kill a short pause. */
	void OnShotHit(const FGPShotResult& Result, bool bCannon);
	/** What each arm performs, each flowing into the next: guard, shots, reload, the run, the air. */
	void UpdateHandClips();
	void PlayHandClip(bool bLeft, int32 Clip, bool bLoop, float Rate, float StartPhase, bool bRestart);
	/** One arm performs a clip from its start, unless it is in the middle of something that matters more. */
	void Perform(bool bLeft, int32 Clip);
	/** Where the stride is in the clips' loop (0..1 and on). */
	double StridePhase() const;
	/** The body's clip and weight: it casts the player's shadow, and below the neck it is what you see looking down. */
	void UpdateBody(double Now, float DeltaTime);
	/** Section 15's warnings: low ammo, low health, Rage ready, each once as it happens. */
	void UpdateWarnings();
	/** The muzzle star, the dash of the shot, and ink where it lands (section 14's effects). */
	void ShotEffects(const struct FGPShotResult& Shot, bool bCannon, bool bLeft);
	/** The end of the pointing finger, in the world. */
	FVector Fingertip(bool bLeft) const;
	/** How near a wall the hands are, 0..1, so they draw back instead of reaching into it. */
	double WallAhead() const;
	void UpdateAimCover();
	void UpdateBot(double Now);
	/** Stick aim assist (section 17): slowdown near a Shadow, a pull while moving, airborne magnetism. */
	void UpdateAimAssist(float RealDt);
	/** Controller vibration, when the setting is on. */
	void Rumble(float Intensity, float Duration, bool bLarge, bool bSmall);
	void StartHitStop(float Seconds);
	float BaseDilation() const;
	bool CanAct() const;

	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<UCameraComponent> FirstPersonCamera;
	UPROPERTY(VisibleAnywhere, Category = "Combat")
	TObjectPtr<UGPDefendComponent> Defend;
	UPROPERTY(VisibleAnywhere, Category = "Combat")
	TObjectPtr<UGPWeaponComponent> Weapon;
	UPROPERTY(VisibleAnywhere, Category = "Combat")
	TObjectPtr<UGPRageComponent> Rage;
	UPROPERTY(VisibleAnywhere, Category = "Combat")
	TObjectPtr<UGPHealthComponent> Health;
	/** Generates the Shadows' navigation mesh around the player at runtime. */
	UPROPERTY(VisibleAnywhere, Category = "Navigation")
	TObjectPtr<class UNavigationInvokerComponent> NavInvoker;

	// The player's own Shadow body, never seen by the player but casting the player's shadow.
	UPROPERTY()
	FGPShadowLook PlayerLook;
	double LastShotTime = -1e9;
	double LastParryTime = -1e9;
	bool bEffectsDemo = false;   // -GPEffectsDemo: every effect in a row ahead, for a capture
	double LastEffectsDemo = -1e9;
	bool bNoseToWall = false;    // -GPNoseToWall=<yaw>: starts face to face with the wall that way, for a capture
	bool bOffstage = false;      // a menu's stage is on: the player's own body and hands are away
	bool bHideHands = false;     // -GPHideHands: no first-person hands, for the color proof capture
	double LastHurtTime = -1e9;
	bool bWarnedAmmo = false;
	bool bWarnedHealth = false;
	bool bWarnedRage = false;

	// The player's own arms: the left forearm defends, the right hand is the Finger Gun.
	// Both hang from HandsRoot, which carries the shared sway, bob and the camera's kick.
	UPROPERTY(VisibleAnywhere, Category = "Hands")
	TObjectPtr<USceneComponent> HandsRoot;
	// Skinned arms (SK_Shadow_Arms on the Shadow's own skeleton), one component per side, each
	// hiding the other arm; they perform the FP* clips from the shoulder down (UpdateHandClips).
	UPROPERTY(VisibleAnywhere, Category = "Hands")
	TObjectPtr<class USkeletalMeshComponent> LeftForearm;
	UPROPERTY(VisibleAnywhere, Category = "Hands")
	TObjectPtr<class USkeletalMeshComponent> RightHand;

	UPROPERTY(Transient)
	TObjectPtr<UGPInput> Input;
	/** The hands' clips, indexed by EHandClip in GPCharacter.cpp. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<class UAnimSequence>> HandClips;
	FVector LeftShoulder = FVector::ZeroVector;   // the shoulder joints in the arms mesh, for placing
	FVector RightShoulder = FVector::ZeroVector;  // each arm with its pivot at the shoulder
	int32 LeftClip = -1;
	int32 RightClip = -1;
	/** What an arm is in the middle of, and the game time it is done. */
	struct FHandAct
	{
		int32 Clip = -1;
		double Until = -1.0;
	};
	FHandAct LeftHand;
	FHandAct RightHandAct;
	bool bHandsRun = false; // the arms swing with the stride
	/** The player's own body below the neck, seen looking down; it follows PlayerLook's pose. */
	UPROPERTY(VisibleAnywhere, Category = "Hands")
	TObjectPtr<class USkeletalMeshComponent> Trunk;
	/** How much azure burns in each arm: 1 in Rage, more for a parry or a Rage shot, 0 otherwise. */
	float LeftCharge = 0.f;
	float RightCharge = 0.f;
	UPROPERTY(Transient)
	TObjectPtr<const UGPTuning> Tuning;

	// Settings
	float MouseSensitivity = 0.07f;
	float StickSensitivity = 1.f;
	bool bInvertY = false;
	bool bToggleBlock = false;
	bool bHoldToFire = false;
	bool bVibration = true;
	float AimAssist = 0.5f;
	bool bLookByStick = false;   // the last look input came from a stick (aim assist never helps the mouse)
	float AssistAngle = -1.f;    // degrees from the crosshair to the assisted Shadow, -1 for none
	bool bHitStopOn = true;
	bool bCameraKick = true;
	bool bSlowGame = false;
	float Fov = 95.f;

	// Bounce
	double LastGroundedTime = -1e9;
	double LastBouncePressTime = -1e9;
	double LastBounceTime = -1e9;
	bool bBouncedSinceGround = false;

	// Feel
	double HitStopEndReal = 0.0;
	double LastParryRealTime = -1e9;
	double LastHurtRealTime = -1e9;
	FHurt Hurts[HurtsKept];
	int32 NextHurt = 0;
	double LastDryRealTime = -1e9;
	float RageWiden = 0.f; // degrees the view has opened for Rage
	int32 ParryChain = 0;
	double ForearmFlashUntil = 0.0;
	float FovPunch = 0.f;
	bool bAimBlocked = false;
	double LastHitRealTime = -1e9;
	bool bLastHitKill = false;
	bool bLastHitHead = false;

	// Feel springs (degrees for angles, centimetres for offsets). See UpdateHands.
	GP::Feel::FSpring DefendRaise;                            // 0 at rest, 1 raised
	GP::Feel::FSpring SwayYaw, SwayPitch, SwayRoll;           // the arms lag the look and lean with the move
	GP::Feel::FSpring HandX, HandY, HandZ;                    // the arms' offset: run, air, landing
	GP::Feel::FSpring RecoilPitch, RecoilYaw, RecoilBack;     // the right hand's kick
	GP::Feel::FSpring LeftPitch, LeftYaw, LeftBack;           // the left hand's kick (parry whip, Rage, block)
	GP::Feel::FSpring CamPitch, CamYaw, CamRoll, CamZ;        // the view's kick, bob and landing dip
	GP::Feel::FSpring Tuck;                                   // 0 clear of any wall, 1 with the nose against one
	GP::Feel::FStride Stride;
	GP::Feel::FStreak ShotStreak;
	FRotator LastControlRotation = FRotator::ZeroRotator;
	bool bHaveControlRotation = false;
	float FallSpeed = 0.f;      // fastest downward speed in this fall, cm/s
	bool bWasFalling = false;
	double LastLandTime = -1e9;
	double FeelClock = 0.0;     // real seconds, for the breath
	uint64 LastImpulseFrame = 0;

	// Rage
	bool bRageOn = false;
	double RageSlowEndReal = 0.0;
	double UntouchableUntil = -1.0;
	double LastRageParry = -1e9;

	// Retry
	double RetryHeldSince = -1.0;
	double DeathRealTime = -1.0;
	FString DeathLesson;

	// Bot
	int32 BotMode = 0; // 0 off, 1 parry, 2 block, 3 idle, 4 play, 5 crowd (plays, right up against the Boss), 6 duel (answers the Boss properly),
	                   // 7 average (body shots, misses every third parry), 8 masher (sprays, presses Defend at nothing),
	                   // 9 tour (every move the player has, one after another, for filming; -GPTourPitch= looks down)
	void UpdateTour(double Now);
	double TourStart = -1.0;
	int32 TourStep = -1;
	float TourPitch = 0.f;
	float TourYaw = 0.f;
	int32 BotContacts = 0;
	double BotNextMash = 0.0;
	TSet<uint32> BotHandledProjectiles;
	double BotHandledContact = -1.0;
	double BotReleaseAt = -1.0;
};
