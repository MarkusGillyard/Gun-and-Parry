// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GPCore/GPBody.h"
#include "GPCore/GPFeel.h"
#include "GPCore/GPGait.h"
#include "GPCore/GPPalette.h"
#include "GPShadowLook.generated.h"

class AActor;
class UAnimSequence;
class USceneComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;

/** The Shadow's animation clips (Tools/blender/shadow_clips.py), in the order of their assets. */
enum class EGPClip : uint8
{
	Idle,
	Run,
	WindUpRed,
	LungeRed,
	WindUpGreen,
	Shoot,
	WindUpBoss,
	WindUpBossTwin,
	Stagger,
	Defend,
	Point,
	Reload,
	Death,
	Transition,
	Bounce,
	StrafeLeft,
	StrafeRight,
	RunShoot,
	Parry,
	Hurt,
	Backpedal,
	BackpedalShoot,
	StrafeLeftShoot,
	StrafeRightShoot,
	WindUpBossLunge,
	LungeBoss,
	WindUpBossHeld,
	WindUpBossSweep,
	SweepBoss,
	GuardBoss,
	IdleBoss,
	Rise,
	ShootBoss,
	DeathFold,
	DeathThrown,
	Land,
	LongRun,
	LongBack,
	LongLeft,
	LongRight,
	Count
};

/**
 * The one Shadow body every character shares (section 14 and Markus's "Shadow eye variants"
 * concept sheet): SK_Shadow (built and keyframed by Tools/blender/build_shadow.py), in M_ShadowSkin
 * (Tools/editor/build_skin.py): ink that takes the hall's light, with a pale edge, plus slanted almond eyes in their own material slots. It plays one clip at
 * a time, each taking over the momentum of the last (UGPShadowAnimInstance): attacks within a few
 * frames so every telegraph keeps its timing, calmer changes over up to a third of a second. Posture (lean, twist) moves on springs, and hits kick it. Travelling, the legs follow the
 * way the body really goes (PlayTravel), whichever way it faces. An invisible head collider for headshots and the Boss's crack ride on the head bone. Only the eyes'
 * colors differ between the player, Red Eyes, Green Eyes and the Boss.
 */
USTRUCT()
struct FGPShadowLook
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> Body = nullptr;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Head = nullptr;  // invisible; collision for headshots, tagged "Head"
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Crack = nullptr; // the Boss's crack, hidden on everyone else
	/** The dark on the floor under the feet: a flat card (M_FloorShade), placed by ShadeFloor. */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Shade = nullptr;
	/** Indexed by EGPClip, loaded in Setup; held here so they are never collected. */
	UPROPERTY()
	TArray<TObjectPtr<UAnimSequence>> Clips;

	bool bHasCrack = false;
	EGPClip Current = EGPClip::Count;
	bool bCurrentLoops = false;
	GP::Gait::EWay Way = GP::Gait::EWay::Forward; // the way the travelling clip goes

	// Posture on springs: the lean and twist a state asks for, and the kick of a hit on top.
	GP::Feel::FSpring Lean;
	GP::Feel::FSpring Twist;
	GP::Feel::FSpring KickLean;
	GP::Feel::FSpring KickTwist;
	// Weight: leaning into starts and stops, knees that give, feet that stay planted (GPCore/GPBody.h).
	GP::Body::FMomentum Momentum;
	bool bPlanted = false;                    // whether its feet are to stay where they come down
	bool bFeet = true;                        // or whether the legs are solved at all
	FVector LookTarget = FVector::ZeroVector; // what the head turns to, in the world
	GP::Feel::FSpring LookWeight;             // and how much of the way
	bool bLongStride = false; // the player's legs: the Long clips

	/** Creates the parts as default subobjects of Owner under Parent (a capsule of half-height 92). */
	static FGPShadowLook Create(AActor* Owner, USceneComponent* Parent, const TCHAR* Prefix, bool bHeadCollider);

	/** At BeginPlay: the materials, eye colors, and the head parts placed on the head bone. */
	void Setup(GP::EPaletteColor LeftEye, GP::EPaletteColor RightEye, bool bCrack);
	/**
	 * Plays a clip from its start, taking over from the current one, unless it is already playing;
	 * Rate scales its speed and may change while it plays. Looping clips repeat; the others hold
	 * their last frame. StartPhase (0..1) starts part-way: 1 goes straight to a clip's held end.
	 */
	void Play(EGPClip Clip, bool bLoop, float Rate = 1.f, float StartPhase = 0.f);
	/**
	 * Carries the body along: a run, sidestep or backpedal for the way it moves (Velocity in the
	 * actor's own space, cm/s), its hips turned to the path and its planted feet still on the floor.
	 * bAiming holds the Finger Gun out; Scale is the actor's size. Crossing from one way to another
	 * keeps the stride.
	 */
	void PlayTravel(const FVector& Velocity, bool bAiming, float Scale);
	/**
	 * The body's weight, once a frame before SetPose: Velocity in the actor's own space (cm/s). bOnFeet: on the
	 * ground in a clip that stands or runs; a clip that throws itself forward (a lunge) has its own lean.
	 * bPlant: the feet stay where they come down. Scale is the actor's size.
	 */
	void Carry(const FVector& Velocity, bool bOnFeet, bool bPlant, float Dt, float Scale);
	/** Turns the head to a place in the world, by Weight (0..1), easing from what it was at. */
	void LookAt(const FVector& Target, float Weight, float Dt);
	/** The body was put somewhere else: no momentum carries over and no foot is held. */
	void Forget();
	/** The knees give by about this much (cm): a landing, a heavy hit. */
	void Give(float Centimetres);
	/** Restarts the clip even if it is playing (a second shot, a second stagger). */
	void Restart(EGPClip Clip, bool bLoop, float Rate = 1.f, float StartPhase = 0.f);
	/** How far through the clip on top (0..1), or -1. */
	double GetPhase() const;
	/** A clip's asset name ("Run"), for reports. */
	static const TCHAR* ClipName(EGPClip Clip);
	/** Whether a clip carries the body along (a run, a sidestep, a backpedal, aiming or not). */
	static bool IsTravel(EGPClip Clip);
	/** A clip's length in seconds at rate 1. */
	float GetLength(EGPClip Clip) const;
	/**
	 * Posture: leans the spine, turns the whole body, and offsets it vertically (rising from ink).
	 * Lean and twist ease toward the values asked for over Dt (game seconds); 0 snaps them.
	 */
	void SetPose(float InLean, float InTwist, float Lower, float Dt = 0.f);
	/** A hit: the body jolts by about LeanDegrees back and TwistDegrees around, and recovers. */
	void Jolt(float LeanDegrees, float TwistDegrees);
	void SetVisible(bool bVisible);
	/**
	 * Darkens the floor under the body: tight under a planted foot, wider and fainter as it lifts, so
	 * nobody seems to float. Once a frame, after the pose. Strength 0 takes it away.
	 */
	void ShadeFloor(float Strength = 1.f);
};
