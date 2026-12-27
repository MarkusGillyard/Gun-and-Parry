// Copyright 2026-2027 Cinqic. All rights reserved.

#include "Shadows/GPShadowAnim.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimNodeBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GPCore/GPBlend.h"
#include "GPCore/GPGait.h"
#include "TwoBoneIK.h"

namespace
{
	// A joint keeps at most this much of the speed it had when a new clip takes over, so that a limb
	// flung round carries on a little and not a turn.
	constexpr double AnimMostTurn = 11.0;  // radians a second
	constexpr double AnimMostMove = 160.0; // centimetres a second

	// A pose that is held breathes: slow, small, no two parts together.
	constexpr float AnimBreathIn = 0.5f; // seconds until it shows, and until it is gone

	constexpr float AnimLookMost = 50.f; // degrees the head turns on the neck to face its target
	// The hips come down for a foot that stands far off: at most this many centimetres, less in a stride, where the
	// foot is about to leave anyway; and never all at once.
	constexpr double AnimMostDrop = 14.0;
	constexpr double AnimMostDropRunning = 4.0;
	constexpr double AnimDropSpeed = 9.0; // of the way, per second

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

	/** Turns a bone, and all that hangs on it, by a turn given in the mesh's space. */
	void AnimTurn(FCompactPose& Pose, FCompactPoseBoneIndex Bone, const FQuat& Turn)
	{
		const FQuat Parent = AnimMeshRotation(Pose, Pose.GetParentBoneIndex(Bone));
		Pose[Bone].SetRotation((Parent.Inverse() * Turn * Parent * Pose[Bone].GetRotation()).GetNormalized());
	}

	/** A bone's rotation in the mesh's space, standing at rest. */
	FQuat AnimRestRotation(const FCompactPose& Pose, FCompactPoseBoneIndex Bone)
	{
		FQuat Rotation = FQuat::Identity;
		for (; Bone.IsValid(); Bone = Pose.GetParentBoneIndex(Bone))
		{
			Rotation = Pose.GetRefPose(Bone).GetRotation() * Rotation;
		}
		return Rotation;
	}

	/** The way a bone faces, in the mesh's space: +Y at rest. */
	FVector AnimFacing(const FCompactPose& Pose, FCompactPoseBoneIndex Bone)
	{
		return (AnimMeshRotation(Pose, Bone) * AnimRestRotation(Pose, Bone).Inverse()).RotateVector(FVector::YAxisVector);
	}

	/** A pose that is held still lives: the chest fills, the shoulders follow, the head stays about level. */
	void AnimBreathe(FCompactPose& Pose, double Clock, float Amount)
	{
		const auto Swing = [Clock](double Hertz, double Phase) { return static_cast<float>(FMath::Sin(2.0 * PI * (Hertz * Clock + Phase))); };
		const float In = Swing(0.31, 0.0) * Amount, Sway = Swing(0.13, 0.3) * Amount, Tired = Swing(0.31, -0.12) * Amount;
		const auto Turn = [&Pose](const TCHAR* Name, float Pitch, float Roll, float Yaw)
		{
			const FCompactPoseBoneIndex Bone = AnimBone(Pose.GetBoneContainer(), Name);
			if (Bone.IsValid())
			{
				AnimTurn(Pose, Bone, FRotator(Roll, Yaw, Pitch).Quaternion());
			}
		};
		Turn(TEXT("spine_02"), 0.7f * In, 0.4f * Sway, 0.5f * Sway);
		Turn(TEXT("spine_03"), 0.9f * In, 0.f, 0.3f * Sway);
		Turn(TEXT("clavicle_l"), 0.f, 0.9f * Tired, 0.f);
		Turn(TEXT("clavicle_r"), 0.f, -0.9f * Tired, 0.f);
		Turn(TEXT("neck_01"), -1.0f * In, -0.3f * Sway, 0.f);
	}

	/** The head turns to a direction in the mesh's space, the neck taking a part of it. */
	void AnimLook(FCompactPose& Pose, const FVector& Toward, float Weight)
	{
		const FCompactPoseBoneIndex Neck = AnimBone(Pose.GetBoneContainer(), TEXT("neck_01"));
		const FCompactPoseBoneIndex Head = AnimBone(Pose.GetBoneContainer(), TEXT("head"));
		if (!Neck.IsValid() || !Head.IsValid() || Weight <= 0.001f)
		{
			return;
		}
		FVector Axis;
		double Angle;
		FQuat::FindBetweenNormals(AnimFacing(Pose, Head), Toward).ToAxisAndAngle(Axis, Angle);
		// Never past what a neck can do; and what is behind it is not looked for at all.
		const double Degrees = FMath::RadiansToDegrees(Angle);
		const double Turned = FMath::Min(Degrees * Weight, static_cast<double>(AnimLookMost)) * (1.0 - FMath::SmoothStep(90.0, 150.0, Degrees));
		AnimTurn(Pose, Neck, FQuat(Axis, FMath::DegreesToRadians(Turned * 0.4)));
		AnimTurn(Pose, Head, FQuat(Axis, FMath::DegreesToRadians(Turned * 0.6)));
	}
}

void FGPShadowAnimProxy::Extract(double Time, FPoseContext& Context) const
{
	const double Length = Layer.Sequence->GetPlayLength();
	if (Layer.bLoop && Length > 0.0)
	{
		Time = FMath::Fmod(Time, Length);
		Time += Time < 0.0 ? Length : 0.0;
	}
	else
	{
		Time = FMath::Clamp(Time, 0.0, Length);
	}
	FAnimationPoseData Data(Context);
	Layer.Sequence->GetAnimationPose(Data, FAnimExtractContext(Time, false, {}, Layer.bLoop));
	AnimPosture(Context.Pose, Layer.bTravel ? Layer.HipTurn : 0.f, 0.f);
}

void FGPShadowAnimProxy::TakeOver()
{
	// The new clip as it began and a moment later: where it starts and how fast it is going there.
	constexpr double Moment = 1.0 / 60.0;
	const double Began = Layer.Time - Layer.Elapsed * Layer.Speed;
	FPoseContext Start(this), Next(this);
	Extract(Began, Start);
	Extract(Began + Moment * Layer.Speed, Next);
	Offsets.SetNum(Last.Num());
	for (const FCompactPoseBoneIndex Bone : Start.Pose.ForEachBoneIndex())
	{
		const int32 Index = Bone.GetInt();
		const FTransform& New = Start.Pose[Bone];
		const auto Turned = [](const FQuat& To, const FQuat& From)
		{
			FQuat Q = To * From.Inverse();
			Q.EnforceShortestArcWith(FQuat::Identity);
			return Q.GetNormalized().ToRotationVector();
		};
		FGPJointOffset& Offset = Offsets[Index];
		Offset.Turn = Turned(Last[Index].GetRotation(), New.GetRotation());
		Offset.Move = Last[Index].GetTranslation() - New.GetTranslation();
		Offset.TurnSpeed = -Turned(Next.Pose[Bone].GetRotation(), New.GetRotation()) / Moment;
		Offset.MoveSpeed = (New.GetTranslation() - Next.Pose[Bone].GetTranslation()) / Moment;
		if (LastDt > 0.f && Before.Num() == Last.Num())
		{
			Offset.TurnSpeed += Turned(Last[Index].GetRotation(), Before[Index].GetRotation()) / LastDt;
			Offset.MoveSpeed += (Last[Index].GetTranslation() - Before[Index].GetTranslation()) / LastDt;
		}
		Offset.TurnSpeed *= GP::Blend::Limit(Offset.TurnSpeed.Size(), AnimMostTurn);
		Offset.MoveSpeed *= GP::Blend::Limit(Offset.MoveSpeed.Size(), AnimMostMove);
	}
}

void FGPShadowAnimProxy::Plant(FCompactPose& Pose)
{
	static const FName Legs[2][4] = {{TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), TEXT("ball_l")}, {TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), TEXT("ball_r")}};
	const FCompactPoseBoneIndex Pelvis = AnimBone(Pose.GetBoneContainer(), TEXT("pelvis"));
	FCompactPoseBoneIndex Bones[2][4] = {{Pelvis, Pelvis, Pelvis, Pelvis}, {Pelvis, Pelvis, Pelvis, Pelvis}};
	FTransform Foot[2]; // where the clip has each ankle, in the world, the body standing straight
	GP::Body::FFootHold::FWant Want[2];
	const double Size = FMath::Max(0.01, Standing.GetScale3D().Z);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		for (int32 Joint = 0; Joint < 4; ++Joint)
		{
			Bones[Side][Joint] = AnimBone(Pose.GetBoneContainer(), Legs[Side][Joint]);
			if (!Bones[Side][Joint].IsValid())
			{
				return;
			}
		}
		const FVector Ball = AnimMeshTransform(Pose, Bones[Side][3]).GetLocation();
		Foot[Side] = AnimMeshTransform(Pose, Bones[Side][2]) * Standing;
		const FVector Place = Standing.TransformPosition(Ball);
		const FVector Faces = Standing.TransformVectorNoScale(AnimFacing(Pose, Bones[Side][2]));
		Want[Side] = {Place.X / Size, Place.Y / Size, FMath::RadiansToDegrees(FMath::Atan2(Faces.Y, Faces.X)), Ball.Z};
	}
	Feet.Step(Want, Posture.bPlant, Dt);

	// Each foot turns about its ball, on the spot it is held to.
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const GP::Body::FFootHold::FFoot& Held = Feet.Feet[Side];
		const FVector Ball(Want[Side].X * Size, Want[Side].Y * Size, 0.0);
		const FQuat Turn = FRotator(0.f, static_cast<float>(Held.OffYaw), 0.f).Quaternion();
		const FVector Arm = Foot[Side].GetLocation() - Ball;
		Foot[Side].SetLocation(Ball + Turn.RotateVector(Arm) + FVector(Held.OffX, Held.OffY, Held.Raised) * Size);
		Foot[Side].SetRotation(Turn * Foot[Side].GetRotation());
		Foot[Side] = Foot[Side].GetRelativeTransform(Body);
	}

	// The hips stay a little behind a body that turns, drop as the knees give, and come down for a foot that
	// stands further off than the clip's.
	const float HipTurn = static_cast<float>(Feet.Hips());
	double Drop = 0.0;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		if (Feet.Feet[Side].State != GP::Body::FFootHold::EFoot::Down)
		{
			continue; // a foot in the air is no weight on its leg
		}
		const FVector Hip = AnimMeshTransform(Pose, Bones[Side][0]).GetLocation(), Knee = AnimMeshTransform(Pose, Bones[Side][1]).GetLocation(), Ankle = AnimMeshTransform(Pose, Bones[Side][2]).GetLocation();
		const double Reach = FMath::Max(FVector::Dist(Hip, Ankle), 0.985 * (FVector::Dist(Hip, Knee) + FVector::Dist(Knee, Ankle)));
		const FVector To = Foot[Side].GetLocation() - Hip;
		const double Across = FMath::Min(To.Size2D(), Reach * 0.98);
		Drop = FMath::Max(Drop, -To.Z - FMath::Sqrt(Reach * Reach - Across * Across));
	}
	Drop = FMath::Clamp(Drop, 0.0, Layer.bTravel ? AnimMostDropRunning : AnimMostDrop);
	Dropped += (Drop - Dropped) * (1.0 - FMath::Exp(-AnimDropSpeed * Dt));
	AnimPosture(Pose, HipTurn, 0.f);
	const FTransform Above = AnimMeshTransform(Pose, Pose.GetParentBoneIndex(Pelvis));
	FTransform Hips = Pose[Pelvis] * Above;
	Hips.AddToTranslation(FVector(0.f, 0.f, -FMath::Max(static_cast<double>(Posture.Sink), Dropped)));
	Pose[Pelvis] = Hips.GetRelativeTransform(Above);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		FTransform Thigh = Pose[Bones[Side][0]] * Hips;
		FTransform Calf = Pose[Bones[Side][1]] * Thigh;
		FTransform End = Pose[Bones[Side][2]] * Calf;
		// The knee keeps to the plane it is in, a little ahead of a straight leg's.
		const FVector Middle = (Thigh.GetLocation() + End.GetLocation()) * 0.5;
		const FVector Knee = Calf.GetLocation() + (Calf.GetLocation() - Middle) * 2.0 + FRotator(0.f, (HipTurn + static_cast<float>(Feet.Feet[Side].OffYaw)) * 0.5f, 0.f).RotateVector(FVector(0.f, 12.f, 0.f));
		AnimationCore::SolveTwoBoneIK(Thigh, Calf, End, Knee, Foot[Side].GetLocation(), false, 1.0, 1.0);
		End.SetRotation(Foot[Side].GetRotation());
		Pose[Bones[Side][0]] = Thigh.GetRelativeTransform(Hips);
		Pose[Bones[Side][1]] = Calf.GetRelativeTransform(Thigh);
		Pose[Bones[Side][2]] = End.GetRelativeTransform(Calf);
		for (int32 Joint = 0; Joint < 3; ++Joint)
		{
			Pose[Bones[Side][Joint]].NormalizeRotation();
		}
	}
	Pose[Pelvis].NormalizeRotation();
}

bool FGPShadowAnimProxy::Evaluate(FPoseContext& Output)
{
	if (!Layer.Sequence)
	{
		Output.ResetToRefPose();
		return true;
	}
	Extract(Layer.Time, Output);
	const int32 Num = Output.Pose.GetNumBones();
	if (bForget || Last.Num() != Num)
	{
		// Nothing to take over from.
		Offsets.Reset();
		Last.Reset();
		Before.Reset();
		LastDt = 0.f;
		Feet.Reset();
		Dropped = 0.0;
		Breath = 0.f;
		Serial = Layer.Serial;
		bForget = false;
	}
	if (Serial != Layer.Serial)
	{
		Serial = Layer.Serial;
		TakeOver();
	}
	if (Offsets.Num() == Num && Layer.Elapsed < Layer.BlendTime)
	{
		for (const FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex())
		{
			const FGPJointOffset& Offset = Offsets[Bone.GetInt()];
			const double Hold = GP::Blend::Offset(1.0, 0.0, Layer.Elapsed, Layer.BlendTime), Carry = GP::Blend::Offset(0.0, 1.0, Layer.Elapsed, Layer.BlendTime);
			FTransform& Joint = Output.Pose[Bone];
			Joint.SetRotation((FQuat::MakeFromRotationVector(Offset.Turn * Hold + Offset.TurnSpeed * Carry) * Joint.GetRotation()).GetNormalized());
			Joint.AddToTranslation(Offset.Move * Hold + Offset.MoveSpeed * Carry);
		}
	}
	// Remember it: the next clip takes over from here. A frozen frame (hit-stop) is no new pose.
	if (Dt > 1e-4f || Last.IsEmpty())
	{
		Swap(Last, Before);
		Last.SetNum(Num);
		for (const FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex())
		{
			Last[Bone.GetInt()] = Output.Pose[Bone];
		}
		LastDt = Before.Num() == Num ? Dt : 0.f;
	}

	Clock += Dt;
	Breath = FMath::Clamp(Breath + (Layer.Held > 0.f ? Dt : -Dt) / AnimBreathIn, 0.f, 1.f);
	if (Breath > 0.f)
	{
		AnimBreathe(Output.Pose, Clock, FMath::SmoothStep(0.f, 1.f, Breath));
	}
	AnimPosture(Output.Pose, 0.f, Posture.SpineLean);
	if (Posture.LookWeight > 0.f)
	{
		const FCompactPoseBoneIndex Head = AnimBone(Output.Pose.GetBoneContainer(), TEXT("head"));
		if (Head.IsValid())
		{
			AnimLook(Output.Pose, (Body.InverseTransformPosition(Posture.LookAt) - AnimMeshTransform(Output.Pose, Head).GetLocation()).GetSafeNormal(), Posture.LookWeight);
		}
	}
	if (Posture.bFeet)
	{
		Plant(Output.Pose);
	}
	Dt = 0.f; // spent
	return true;
}

void UGPShadowAnimInstance::PlayClip(const UAnimSequence* Sequence, bool bLoop, float Rate, float BlendTime, float StartPhase)
{
	if (!Sequence)
	{
		return;
	}
	const uint32 Serial = Top.Serial + 1;
	const bool bFirst = !Top.Sequence;
	Top = FGPAnimLayer();
	Top.Serial = Serial;
	Top.Sequence = Sequence;
	Top.bLoop = bLoop;
	Top.Rate = Top.Speed = Rate;
	Top.Time = FMath::Clamp(StartPhase, 0.f, 1.f) * Sequence->GetPlayLength();
	Top.BlendTime = bFirst ? 0.f : FMath::Max(0.f, BlendTime);
	bForget |= bFirst;
}

void UGPShadowAnimInstance::SetHeading(float Heading)
{
	if (Top.Sequence)
	{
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
	if (!Top.bTravel || !Top.Sequence)
	{
		return;
	}
	const double Length = Top.Sequence->GetPlayLength();
	const double Dt = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.0;
	const double At = (Phase - FMath::FloorToDouble(Phase)) * Length;
	if (Top.Rate == 0.f && Dt > 1e-4)
	{
		const double Moved = FMath::Fmod(At - Top.Time + 1.5 * Length, Length) - 0.5 * Length;
		Top.Speed = static_cast<float>(FMath::Clamp(Moved / Dt, 0.0, 4.0));
	}
	Top.Rate = 0.f;
	Top.Time = At;
}

void UGPShadowAnimInstance::SetRate(float Rate)
{
	Top.Rate = Top.Speed = Rate;
}

double UGPShadowAnimInstance::GetTopPhase() const
{
	const double Length = Top.Sequence ? Top.Sequence->GetPlayLength() : 0.0;
	return Length > 0.0 ? Top.Time / Length : -1.0;
}

void UGPShadowAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	// Game time (DeltaSeconds is dilated), so hit-stop and slow motion freeze and slow the body too.
	if (const double Length = Top.Sequence ? Top.Sequence->GetPlayLength() : 0.0; Length > 0.0)
	{
		Top.Time += static_cast<double>(DeltaSeconds) * Top.Rate;
		if (Top.bLoop)
		{
			Top.Time = FMath::Fmod(Top.Time, Length);
			Top.Time += Top.Time < 0.0 ? Length : 0.0;
		}
		else
		{
			Top.Held = Top.Time >= Length ? Top.Held + DeltaSeconds : 0.f;
			Top.Time = FMath::Min(Top.Time, Length);
		}
		if (Top.bTravel)
		{
			Top.HipTurn = FMath::FInterpTo(Top.HipTurn, WantedHipTurn(Top), DeltaSeconds, AnimHipSpeed);
		}
		Top.Elapsed += DeltaSeconds;
	}
	// Hand it to the proxy; it evaluates, possibly on a worker thread, before the next game-thread update.
	FGPShadowAnimProxy& Proxy = GetProxyOnGameThread<FGPShadowAnimProxy>();
	Proxy.Layer = Top;
	Proxy.Posture = Posture;
	Proxy.Dt += DeltaSeconds;
	Proxy.bForget |= bForget;
	bForget = false;
	if (const USkeletalMeshComponent* Mesh = GetSkelMeshComponent())
	{
		Proxy.Body = Mesh->GetComponentTransform();
		const USceneComponent* Parent = Mesh->GetAttachParent();
		Proxy.Standing = FTransform(Posture.Upright, Mesh->GetRelativeLocation(), Mesh->GetRelativeScale3D()) * (Parent ? Parent->GetComponentTransform() : FTransform::Identity);
	}
}

FAnimInstanceProxy* UGPShadowAnimInstance::CreateAnimInstanceProxy()
{
	return new FGPShadowAnimProxy(this);
}

void UGPShadowAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete InProxy;
}
