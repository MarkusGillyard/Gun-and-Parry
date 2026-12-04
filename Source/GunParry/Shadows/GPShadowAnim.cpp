// Copyright 2026-2027 Cinqic. All rights reserved.

#include "Shadows/GPShadowAnim.h"

#include "Animation/AnimSequence.h"
#include "AnimationRuntime.h"
#include "Animation/AnimNodeBase.h"

namespace
{
	// Rapid fire restarts a short clip six times a second, so several blends overlap. Dropping a
	// layer that still shows makes the one above jump to full strength (the motion check found
	// these as pops), so keep enough room that it never happens in play.
	constexpr int32 AnimMaxLayers = 8;

	float AnimWeight(const FGPAnimLayer& Layer)
	{
		// Smoothstep, so the blend eases in and out rather than starting and stopping abruptly.
		const float X = FMath::Clamp(Layer.Blend, 0.f, 1.f);
		return X * X * (3.f - 2.f * X);
	}

	void AnimExtract(const FGPAnimLayer& Layer, FPoseContext& Context)
	{
		FAnimationPoseData Data(Context);
		Layer.Sequence->GetAnimationPose(Data, FAnimExtractContext(Layer.Time, false, {}, Layer.bLoop));
	}
}

bool FGPShadowAnimProxy::Evaluate(FPoseContext& Output)
{
	if (Layers.IsEmpty() || !Layers[0].Sequence)
	{
		Output.ResetToRefPose();
		return true;
	}
	AnimExtract(Layers[0], Output);
	for (int32 Index = 1; Index < Layers.Num(); ++Index)
	{
		if (!Layers[Index].Sequence)
		{
			continue;
		}
		FPoseContext Next(this);
		AnimExtract(Layers[Index], Next);
		FAnimationPoseData Base(Output);
		FAnimationRuntime::BlendTwoPosesTogetherInPlace(Base, FAnimationPoseData(Next), 1.f - AnimWeight(Layers[Index]));
	}
	return true;
}

void UGPShadowAnimInstance::PlayClip(const UAnimSequence* Sequence, bool bLoop, float Rate, float BlendTime)
{
	if (!Sequence)
	{
		return;
	}
	FGPAnimLayer Layer;
	Layer.Sequence = Sequence;
	Layer.bLoop = bLoop;
	Layer.Rate = Rate;
	Layer.BlendTime = FMath::Max(0.f, BlendTime);
	Layer.Blend = Layer.BlendTime > 0.f && !Layers.IsEmpty() ? 0.f : 1.f;
	if (Layers.Num() >= AnimMaxLayers)
	{
		// Eight blends at once should never happen in play; if it does, cut to the new clip.
		Layers.Reset();
		Layer.Blend = 1.f;
	}
	Layers.Add(Layer);
}

void UGPShadowAnimInstance::SetRate(float Rate)
{
	if (!Layers.IsEmpty())
	{
		Layers.Last().Rate = Rate;
	}
}

double UGPShadowAnimInstance::GetTopPhase() const
{
	if (Layers.IsEmpty() || !Layers.Last().Sequence)
	{
		return -1.0;
	}
	const double Length = Layers.Last().Sequence->GetPlayLength();
	return Length > 0.0 ? Layers.Last().Time / Length : -1.0;
}

void UGPShadowAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	// Game time (DeltaSeconds is dilated), so hit-stop and slow motion freeze and slow the body too.
	for (FGPAnimLayer& Layer : Layers)
	{
		const double Length = Layer.Sequence ? Layer.Sequence->GetPlayLength() : 0.0;
		Layer.Time += static_cast<double>(DeltaSeconds) * Layer.Rate;
		if (Length > 0.0)
		{
			Layer.Time = Layer.bLoop ? FMath::Fmod(Layer.Time, Length) : FMath::Min(Layer.Time, Length);
			if (Layer.Time < 0.0)
			{
				Layer.Time += Length;
			}
		}
		if (Layer.Blend < 1.f)
		{
			Layer.Blend = Layer.BlendTime > 0.f ? FMath::Min(1.f, Layer.Blend + DeltaSeconds / Layer.BlendTime) : 1.f;
		}
	}
	// Once the top clip is fully in, everything under it is hidden: drop it.
	for (int32 Index = Layers.Num() - 1; Index > 0; --Index)
	{
		if (Layers[Index].Blend >= 1.f)
		{
			Layers.RemoveAt(0, Index);
			break;
		}
	}
	// Hand the layers to the proxy; it evaluates them, possibly on a worker thread, before the
	// next game-thread update.
	GetProxyOnGameThread<FGPShadowAnimProxy>().Layers = Layers;
}

FAnimInstanceProxy* UGPShadowAnimInstance::CreateAnimInstanceProxy()
{
	return new FGPShadowAnimProxy(this);
}

void UGPShadowAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete InProxy;
}
