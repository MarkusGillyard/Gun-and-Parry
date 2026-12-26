// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "GPShadowAnim.generated.h"

class UAnimSequence;

/** One clip playing on a Shadow, with how far it has faded in. */
struct FGPAnimLayer
{
	const UAnimSequence* Sequence = nullptr;
	double Time = 0.0;
	float Rate = 1.f;
	bool bLoop = false;
	float BlendTime = 0.f; // seconds to fade in
	float Blend = 1.f;     // 0..1 of BlendTime done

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
	float HipTurn = 0.f;   // degrees the hips stay behind a body that turns on the spot
	float FootTurn[2] = {0.f, 0.f}; // the same for each foot, left and right (GPCore/GPBody.h)
	float FootRaise[2] = {0.f, 0.f}; // centimetres off the ground as it steps round
};

/** Evaluates the layers on the animation thread: each newer clip blended over the older ones. */
struct FGPShadowAnimProxy : public FAnimInstanceProxy
{
	FGPShadowAnimProxy() = default;
	explicit FGPShadowAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual bool Evaluate(FPoseContext& Output) override;

	TArray<FGPAnimLayer, TInlineAllocator<8>> Layers;
	FGPPosture Posture;
};

/**
 * The Shadow's animation without an Animation Blueprint: plays one clip at a time like a single
 * node, but crossfades from the old clip into the new one over a short blend instead of cutting.
 * A hard cut between two poses is what made the Shadows look robotic; a 0.1-0.25 s blend carries
 * the body through the change. Attacks blend in fast so every telegraph keeps its timing (the clip
 * time is untouched; only its weight ramps).
 *
 * Travelling clips cover four ways to go; between them the hips turn toward the path and the spine
 * turns back, a third at each joint, so the chest and eyes stay on the target. The lean of a
 * posture is in the spine too, so the feet stay on the floor.
 */
UCLASS(Transient, NotBlueprintable)
class GUNPARRY_API UGPShadowAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	/** Starts Sequence at StartPhase (0..1 of its length), fading it in over BlendTime seconds. */
	void PlayClip(const UAnimSequence* Sequence, bool bLoop, float Rate, float BlendTime, float StartPhase = 0.f);
	/** The clip on top carries the body along Heading (degrees from the body's facing). */
	void SetHeading(float Heading);
	/** The way the body is really going, degrees from its facing: the hips of travelling clips follow. */
	void SetTravel(float Degrees);
	void SetPosture(const FGPPosture& InPosture);
	/** Puts every travelling clip at this point of its loop (0..1), so the feet land with the player's own steps. */
	void SyncTravel(double Phase);
	/** Changes the rate of the clip on top. */
	void SetRate(float Rate);
	/** How far through its length the clip on top is (0..1), or -1 with nothing playing. */
	double GetTopPhase() const;

protected:
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;

private:
	/** How far a travelling layer's hips have to turn. */
	float WantedHipTurn(const FGPAnimLayer& Layer) const;

	TArray<FGPAnimLayer, TInlineAllocator<8>> Layers;
	FGPPosture Posture;
	float Travel = 0.f;
};
