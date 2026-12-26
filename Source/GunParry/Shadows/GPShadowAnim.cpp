// Copyright 2026-2027 Cinqic. All rights reserved.

#include "Shadows/GPShadowAnim.h"

#include "Animation/AnimSequence.h"
#include "AnimationRuntime.h"
#include "Animation/AnimNodeBase.h"
#include "GPCore/GPGait.h"
#include "TwoBoneIK.h"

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

	// The hips turn at most this far from their clip (GPGait's sectors reach 60), and swing there
	// quickly but not in one frame.
	constexpr float AnimMaxHipTurn = 75.f;
	constexpr float AnimHipSpeed = 18.f;

	FCompactPoseBoneIndex AnimBone(const FBoneContainer& Bones, const FName& Name)
	{
		const int32 Index = Bones.GetPoseBoneIndexForBoneName(Name);
		return Index == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
	}

	/** A bone's rotation in the mesh's space. */
	FQuat AnimMeshRotation(const FCompactPose& Pose, FCompactPoseBoneIndex Bone)
	{
		FQuat Rotation = FQuat::Identity;
		for (; Bone.IsValid(); Bone = Pose.GetParentBoneIndex(Bone))
		{
			Rotation = Pose[Bone].GetRotation() * Rotation;
		}
		return Rotation;
	}

	/**
	 * Turns the hips by HipTurn and unwinds it up the spine, leaning the spine forward on the way.
	 * Each bone's turn is worked out in the mesh's space (up is Z, the face is +Y), then put back
	 * into the bone's own.
	 */
	void AnimPosture(FCompactPose& Pose, float HipTurn, float SpineLean)
	{
		if (FMath::Abs(HipTurn) < 0.1f && FMath::Abs(SpineLean) < 0.1f)
		{
			return;
		}
		static const FName Names[] = {TEXT("pelvis"), TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03")};
		FCompactPoseBoneIndex Chain[4] = {FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE), FCompactPoseBoneIndex(INDEX_NONE)};
		FQuat ParentRotation[4];
		for (int32 Index = 0; Index < 4; ++Index)
		{
			Chain[Index] = AnimBone(Pose.GetBoneContainer(), Names[Index]);
			if (!Chain[Index].IsValid())
			{
				return;
			}
			ParentRotation[Index] = AnimMeshRotation(Pose, Pose.GetParentBoneIndex(Chain[Index]));
		}
		FQuat Above = FQuat::Identity; // the turn the parent already has
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const float Up = Index / 3.f; // 0 at the hips, 1 at the top of the spine
			const FQuat Turn = FRotator(0.f, 0.f, -SpineLean * Up).Quaternion() * FRotator(0.f, HipTurn * (1.f - Up), 0.f).Quaternion();
			const FQuat Local = ParentRotation[Index].Inverse() * Above.Inverse() * Turn * ParentRotation[Index];
			Pose[Chain[Index]].SetRotation((Local * Pose[Chain[Index]].GetRotation()).GetNormalized());
			Above = Turn;
		}
	}

	/** A bone in the mesh's space. */
	FTransform AnimMeshTransform(const FCompactPose& Pose, FCompactPoseBoneIndex Bone)
	{
		FTransform Whole = FTransform::Identity;
		for (; Bone.IsValid(); Bone = Pose.GetParentBoneIndex(Bone))
		{
			Whole = Whole * Pose[Bone];
		}
		return Whole;
	}

	/**
	 * The hips drop and turn while the feet stay where they are: each leg is bent to reach its foot again.
	 * This is the weight in a landing, a stop, a hit, and in turning on the spot.
	 */
	void AnimStand(FCompactPose& Pose, const FGPPosture& Posture)
	{
		const bool bTurned = FMath::Abs(Posture.FootTurn[0]) + FMath::Abs(Posture.FootTurn[1]) + Posture.FootRaise[0] + Posture.FootRaise[1] > 0.1f;
		if (Posture.Sink < 0.05f && !bTurned)
		{
			return;
		}
		static const FName Legs[2][3] = {{TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l")}, {TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r")}};
		const FCompactPoseBoneIndex Pelvis = AnimBone(Pose.GetBoneContainer(), TEXT("pelvis"));
		FCompactPoseBoneIndex Bones[2][3] = {{Pelvis, Pelvis, Pelvis}, {Pelvis, Pelvis, Pelvis}};
		FTransform Foot[2];
		for (int32 Side = 0; Side < 2; ++Side)
		{
			for (int32 Joint = 0; Joint < 3; ++Joint)
			{
				Bones[Side][Joint] = AnimBone(Pose.GetBoneContainer(), Legs[Side][Joint]);
				if (!Bones[Side][Joint].IsValid())
				{
					return;
				}
			}
			const FQuat Turn = FRotator(0.f, Posture.FootTurn[Side], 0.f).Quaternion();
			Foot[Side] = AnimMeshTransform(Pose, Bones[Side][2]) * FTransform(Turn, FVector(0.f, 0.f, Posture.FootRaise[Side]));
		}
		AnimPosture(Pose, Posture.HipTurn, 0.f);
		const FTransform Above = AnimMeshTransform(Pose, Pose.GetParentBoneIndex(Pelvis));
		FTransform Hips = Pose[Pelvis] * Above;
		Hips.AddToTranslation(FVector(0.f, 0.f, -Posture.Sink));
		Pose[Pelvis] = Hips.GetRelativeTransform(Above);
		for (int32 Side = 0; Side < 2; ++Side)
		{
			FTransform Thigh = Pose[Bones[Side][0]] * Hips;
			FTransform Calf = Pose[Bones[Side][1]] * Thigh;
			FTransform End = Pose[Bones[Side][2]] * Calf;
			// The knee keeps to the plane it is in, a little ahead of a straight leg's.
			const FVector Middle = (Thigh.GetLocation() + End.GetLocation()) * 0.5;
			const FVector Knee = Calf.GetLocation() + (Calf.GetLocation() - Middle) * 2.0 + FRotator(0.f, (Posture.HipTurn + Posture.FootTurn[Side]) * 0.5f, 0.f).RotateVector(FVector(0.f, 12.f, 0.f));
			AnimationCore::SolveTwoBoneIK(Thigh, Calf, End, Knee, Foot[Side].GetLocation(), false, 1.0, 1.0);
			End.SetRotation(Foot[Side].GetRotation());
			Pose[Bones[Side][0]] = Thigh.GetRelativeTransform(Hips);
			Pose[Bones[Side][1]] = Calf.GetRelativeTransform(Thigh);
			Pose[Bones[Side][2]] = End.GetRelativeTransform(Calf);
			for (const FCompactPoseBoneIndex Bone : Bones[Side])
			{
				Pose[Bone].NormalizeRotation();
			}
		}
		Pose[Pelvis].NormalizeRotation();
	}

	void AnimExtract(const FGPAnimLayer& Layer, const FGPPosture& Posture, FPoseContext& Context)
	{
		FAnimationPoseData Data(Context);
		Layer.Sequence->GetAnimationPose(Data, FAnimExtractContext(Layer.Time, false, {}, Layer.bLoop));
		AnimPosture(Context.Pose, Layer.bTravel ? Layer.HipTurn : 0.f, Posture.SpineLean);
	}
}

bool FGPShadowAnimProxy::Evaluate(FPoseContext& Output)
{
	if (Layers.IsEmpty() || !Layers[0].Sequence)
	{
		Output.ResetToRefPose();
		return true;
	}
	AnimExtract(Layers[0], Posture, Output);
	for (int32 Index = 1; Index < Layers.Num(); ++Index)
	{
		if (!Layers[Index].Sequence)
		{
			continue;
		}
		FPoseContext Next(this);
		AnimExtract(Layers[Index], Posture, Next);
		FAnimationPoseData Base(Output);
		FAnimationRuntime::BlendTwoPosesTogetherInPlace(Base, FAnimationPoseData(Next), 1.f - AnimWeight(Layers[Index]));
	}
	AnimStand(Output.Pose, Posture);
	return true;
}

void UGPShadowAnimInstance::PlayClip(const UAnimSequence* Sequence, bool bLoop, float Rate, float BlendTime, float StartPhase)
{
	if (!Sequence)
	{
		return;
	}
	FGPAnimLayer Layer;
	Layer.Sequence = Sequence;
	Layer.bLoop = bLoop;
	Layer.Rate = Rate;
	Layer.Time = FMath::Clamp(StartPhase, 0.f, 1.f) * Sequence->GetPlayLength();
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

void UGPShadowAnimInstance::SetHeading(float Heading)
{
	if (!Layers.IsEmpty())
	{
		FGPAnimLayer& Top = Layers.Last();
		Top.bTravel = true;
		Top.Heading = Heading;
		Top.HipTurn = WantedHipTurn(Top); // a new clip starts out pointing the right way
	}
}

void UGPShadowAnimInstance::SetTravel(float Degrees)
{
	Travel = Degrees;
}

void UGPShadowAnimInstance::SetPosture(const FGPPosture& InPosture)
{
	Posture = InPosture;
}

float UGPShadowAnimInstance::WantedHipTurn(const FGPAnimLayer& Layer) const
{
	return FMath::Clamp(static_cast<float>(GP::Gait::Wrap(Travel - Layer.Heading - Posture.BodyTurn)), -AnimMaxHipTurn, AnimMaxHipTurn);
}

void UGPShadowAnimInstance::SyncTravel(double Phase)
{
	for (FGPAnimLayer& Layer : Layers)
	{
		if (Layer.bTravel && Layer.Sequence)
		{
			Layer.Rate = 0.f;
			Layer.Time = (Phase - FMath::FloorToDouble(Phase)) * Layer.Sequence->GetPlayLength();
		}
	}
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
		if (Layer.bTravel)
		{
			Layer.HipTurn = FMath::FInterpTo(Layer.HipTurn, WantedHipTurn(Layer), DeltaSeconds, AnimHipSpeed);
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
	FGPShadowAnimProxy& Proxy = GetProxyOnGameThread<FGPShadowAnimProxy>();
	Proxy.Layers = Layers;
	Proxy.Posture = Posture;
}

FAnimInstanceProxy* UGPShadowAnimInstance::CreateAnimInstanceProxy()
{
	return new FGPShadowAnimProxy(this);
}

void UGPShadowAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete InProxy;
}
