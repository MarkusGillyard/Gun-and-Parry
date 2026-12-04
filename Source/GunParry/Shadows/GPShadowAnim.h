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
};

/** Evaluates the layers on the animation thread: each newer clip blended over the older ones. */
struct FGPShadowAnimProxy : public FAnimInstanceProxy
{
	FGPShadowAnimProxy() = default;
	explicit FGPShadowAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual bool Evaluate(FPoseContext& Output) override;

	TArray<FGPAnimLayer, TInlineAllocator<8>> Layers;
};

/**
 * The Shadow's animation without an Animation Blueprint: plays one clip at a time like a single
 * node, but crossfades from the old clip into the new one over a short blend instead of cutting.
 * A hard cut between two poses is what made the Shadows look robotic; a 0.1-0.25 s blend carries
 * the body through the change. Attacks blend in fast so every telegraph keeps its timing (the clip
 * time is untouched; only its weight ramps).
 */
UCLASS(Transient, NotBlueprintable)
class GUNPARRY_API UGPShadowAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	/** Starts Sequence from its start, fading it in over BlendTime seconds. */
	void PlayClip(const UAnimSequence* Sequence, bool bLoop, float Rate, float BlendTime);
	/** Changes the rate of the clip on top. */
	void SetRate(float Rate);
	/** How far through its length the clip on top is (0..1), or -1 with nothing playing. */
	double GetTopPhase() const;

protected:
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;

private:
	TArray<FGPAnimLayer, TInlineAllocator<8>> Layers;
};
