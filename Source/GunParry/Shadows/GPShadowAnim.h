// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "GPCore/GPBody.h"
#include "GPShadowAnim.generated.h"

class UAnimSequence;

/** The clip playing on a Shadow, and how long it has been taking over from the last. */
struct FGPAnimLayer
{
	const UAnimSequence* Sequence = nullptr;
	double Time = 0.0;
	float Rate = 1.f;
	bool bLoop = false;
	float BlendTime = 0.f; // seconds until nothing of the pose before is left
	float Elapsed = 0.f;   // seconds since it began
	uint32 Serial = 0;     // one more for every clip started
	float Speed = 1.f;     // how fast it is really going: its rate, or the stride's when that sets its time
	float Held = 0.f;      // seconds a clip that has ended has been held

	// A run, sidestep or backpedal: the way it travels (degrees from the body's facing), and how far
	// the hips are turned from it so the legs point along the real path.
	bool bTravel = false;
	float Heading = 0.f;
	float HipTurn = 0.f;
};

/** Posture laid over every clip: the lean of the spine, and how far the whole body is turned. */
struct FGPPosture
{
	float SpineLean = 0.f; // degrees forward, shared by the three spine bones
	float BodyTurn = 0.f;  // degrees the body component is turned; the legs undo it while travelling
	float Sink = 0.f;      // centimetres the hips drop with the feet where they are: the knees give
	bool bFeet = false;    // whether this is a whole body on the floor, whose feet are to be planted
	bool bPlant = false;   // and whether they are now: on the ground, in a clip whose feet mean what they do
	FQuat Upright = FQuat::Identity; // the body's turn in its parent without its tilt: the feet stand by this
	FVector LookAt = FVector::ZeroVector; // a place in the world the head turns to
	float LookWeight = 0.f; // 0..1 of the way
};

/** What is left, in one joint, of the motion a new clip took over from (GPCore/GPBlend.h). */
struct FGPJointOffset
{
	FVector Turn = FVector::ZeroVector;      // a rotation vector, radians
	FVector TurnSpeed = FVector::ZeroVector; // a second
	FVector Move = FVector::ZeroVector;
	FVector MoveSpeed = FVector::ZeroVector;
};

/** Evaluates the clip on the animation thread, with the last one's momentum and the feet's own places laid over it. */
struct FGPShadowAnimProxy : public FAnimInstanceProxy
{
	FGPShadowAnimProxy() = default;
	explicit FGPShadowAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual bool Evaluate(FPoseContext& Output) override;

	// Set by the game thread before each evaluation.
	FGPAnimLayer Layer;
	FGPPosture Posture;
	FTransform Body = FTransform::Identity;    // the mesh in the world
	FTransform Standing = FTransform::Identity; // the same without its tilt
	float Dt = 0.f;                         // game seconds since the last evaluation
	bool bForget = false;                   // the body was put somewhere else: nothing carries over

private:
	void Extract(double Time, FPoseContext& Context) const;
	void TakeOver();
	void Plant(FCompactPose& Pose);

	// Its own memory, from one evaluation to the next.
	uint32 Serial = 0;
	TArray<FGPJointOffset> Offsets;
	TArray<FTransform> Last, Before; // the clip's pose with its offsets, this frame's and the one before's
	float LastDt = 0.f;
	GP::Body::FFootHold Feet;
	double Dropped = 0.0; // centimetres the hips are down for a foot far off
	double Clock = 0.0;
	float Breath = 0.f; // 0..1: how much a held pose breathes
};

/**
 * The Shadow's animation without an Animation Blueprint: plays one clip at a time, and carries the body's
 * momentum from each into the next instead of cutting or mixing them. A crossfade between two poses is what
 * made quick changes look mechanical; here every joint goes on moving as it was and curves into the new clip
 * (GPCore/GPBlend.h). The clip's own time is untouched, so every telegraph keeps its timing.
 *
 * Travelling clips cover four ways to go; between them the hips turn toward the path and the spine
 * turns back, a third at each joint, so the chest and eyes stay on the target. The lean of a
 * posture is in the spine too, so the feet stay on the floor, and a foot that is down stays on its spot
 * whatever the body does (GPCore/GPBody.h).
 */
UCLASS(Transient, NotBlueprintable)
class GUNPARRY_API UGPShadowAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	/** Starts Sequence at StartPhase (0..1 of its length), the motion before dying away over BlendTime seconds. */
	void PlayClip(const UAnimSequence* Sequence, bool bLoop, float Rate, float BlendTime, float StartPhase = 0.f);
	/** The clip on top carries the body along Heading (degrees from the body's facing). */
	void SetHeading(float Heading);
	/** The way the body is really going, degrees from its facing: the hips of travelling clips follow. */
	void SetTravel(float Degrees);
	void SetPosture(const FGPPosture& InPosture);
	/** Puts a travelling clip at this point of its loop (0..1), so the feet land with the player's own steps. */
	void SyncTravel(double Phase);
	/** Changes the rate of the clip on top. */
	void SetRate(float Rate);
	/** How far through its length the clip on top is (0..1), or -1 with nothing playing. */
	double GetTopPhase() const;
	/** The body was put somewhere else (a retry, a rise): no momentum carries over, no foot is held. */
	void Forget() { bForget = true; }

protected:
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;

private:
	/** How far a travelling layer's hips have to turn. */
	float WantedHipTurn(const FGPAnimLayer& Layer) const;

	FGPAnimLayer Top;
	FGPPosture Posture;
	float Travel = 0.f;
	bool bForget = false;
};
