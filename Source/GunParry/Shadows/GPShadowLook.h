// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GPCore/GPFeel.h"
#include "GPCore/GPPalette.h"
#include "GPShadowLook.generated.h"

class AActor;
class UAnimSequence;
class USceneComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;

/** The Shadow's animation clips (Tools/blender/shadow_anim.py), in the order of their assets. */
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
	Count
};

/**
 * The one Shadow body every character shares (section 14 and Markus's "Shadow eye variants"
 * concept sheet): SK_Shadow (built and keyframed by Tools/blender/build_shadow.py), in M_ShadowBody,
 * ink with a chalk rim, plus slanted almond eyes in their own material slots. It plays one clip at
 * a time, crossfading from the old clip into the new one (UGPShadowAnimInstance): attacks blend in
 * within a few frames so every telegraph keeps its timing, calmer changes over up to a quarter
 * second. Posture (lean, twist) moves on springs, and hits kick it. An invisible head collider for headshots and the Boss's crack ride on the head bone. Only the eyes'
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
	/** Indexed by EGPClip, loaded in Setup; held here so they are never collected. */
	UPROPERTY()
	TArray<TObjectPtr<UAnimSequence>> Clips;

	bool bHasCrack = false;
	EGPClip Current = EGPClip::Count;
	bool bCurrentLoops = false;

	// Posture on springs: the lean and twist a state asks for, and the kick of a hit on top.
	GP::Feel::FSpring Lean;
	GP::Feel::FSpring Twist;
	GP::Feel::FSpring KickLean;
	GP::Feel::FSpring KickTwist;

	/** Creates the parts as default subobjects of Owner under Parent (a capsule of half-height 92). */
	static FGPShadowLook Create(AActor* Owner, USceneComponent* Parent, const TCHAR* Prefix, bool bHeadCollider);

	/** At BeginPlay: the materials, eye colors, and the head parts placed on the head bone. */
	void Setup(GP::EPaletteColor LeftEye, GP::EPaletteColor RightEye, bool bCrack);
	/**
	 * Plays a clip from its start, crossfading from the current one, unless it is already playing;
	 * Rate scales its speed and may change while it plays. Looping clips repeat; the others hold
	 * their last frame.
	 */
	void Play(EGPClip Clip, bool bLoop, float Rate = 1.f);
	/** Restarts the clip even if it is playing (a second shot, a second stagger). */
	void Restart(EGPClip Clip, bool bLoop, float Rate = 1.f);
	/** How far through the clip on top (0..1), or -1. */
	double GetPhase() const;
	/** A clip's asset name ("Run"), for reports. */
	static const TCHAR* ClipName(EGPClip Clip);
	/** A clip's length in seconds at rate 1. */
	float GetLength(EGPClip Clip) const;
	/**
	 * Leans the whole body (posture) and offsets it vertically (rising from ink). Lean and twist
	 * ease toward the values asked for over Dt (game seconds); 0 snaps them.
	 */
	void SetPose(float InLean, float InTwist, float Lower, float Dt = 0.f);
	/** A hit: the body jolts by about LeanDegrees back and TwistDegrees around, and recovers. */
	void Jolt(float LeanDegrees, float TwistDegrees);
	void SetVisible(bool bVisible);
};
