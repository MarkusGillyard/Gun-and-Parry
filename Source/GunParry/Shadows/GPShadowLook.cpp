// Copyright 2026-2027 Cinqic. All rights reserved.

#include "Shadows/GPShadowLook.h"

#include "Shadows/GPShadowAnim.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "AnimationRuntime.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GPCollision.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Save/GPProfile.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// From Tools/blender/build_shadow.py (SourceArt/Shadow/shadow_report.json): feet at the mesh
	// origin, 1.84 m tall, facing the mesh's +Y. The faceless head is an oval centred at Blender
	// (0, -0.0464, 1.7273) m with radii (0.07, 0.088, 0.1127) m: in the mesh's Unreal space (Y
	// flipped, centimetres) that is centre (0, 4.64, 172.73), radii (7, 8.8, 11.27).
	const FVector LookHeadCentre(0.f, 4.64f, 172.73f);
	const FVector LookHeadRadii(7.f, 8.8f, 11.27f);
	constexpr float LookFeet = -92.f; // capsule half-height
	constexpr float LookFootUnder = 0.35f; // in every travelling clip's loop (shadow_clips.py)
	constexpr float LookShadeReach = 700.f; // how far below the hips a floor still darkens
	constexpr float LookShadeCard = 280.f;  // the floor shade's card, for a body of size 1
	constexpr float LookSole = 2.5f;        // the ball joint's height with the foot flat
	const TCHAR* const LookLeftFoot[] = {TEXT("foot_l"), TEXT("ball_l")};
	const TCHAR* const LookRightFoot[] = {TEXT("foot_r"), TEXT("ball_r")};
	constexpr double LookKickHertz = 3.4;   // how fast a body rocks from a hit: a grown one, not a toy
	const FName LookHeadTag(TEXT("Head"));
	const FName LookHeadBone(TEXT("head"));

	const TCHAR* const LookClipNames[] = {
		TEXT("Idle"), TEXT("Run"), TEXT("WindUpRed"), TEXT("LungeRed"), TEXT("WindUpGreen"), TEXT("Shoot"),
		TEXT("WindUpBoss"), TEXT("WindUpBossTwin"), TEXT("Stagger"), TEXT("Defend"), TEXT("Point"),
		TEXT("Reload"), TEXT("Death"), TEXT("Transition"), TEXT("Bounce"), TEXT("StrafeLeft"), TEXT("StrafeRight"), TEXT("RunShoot"),
		TEXT("Parry"), TEXT("Hurt"), TEXT("Backpedal"), TEXT("BackpedalShoot"), TEXT("StrafeLeftShoot"), TEXT("StrafeRightShoot"),
		TEXT("WindUpBossLunge"), TEXT("LungeBoss"), TEXT("WindUpBossHeld"),
		TEXT("WindUpBossSweep"), TEXT("SweepBoss"), TEXT("GuardBoss"),
		TEXT("IdleBoss"), TEXT("Rise"), TEXT("ShootBoss"), TEXT("DeathFold"), TEXT("DeathThrown"), TEXT("Land"),
		TEXT("LongRun"), TEXT("LongBack"), TEXT("LongLeft"), TEXT("LongRight")};
	static_assert(UE_ARRAY_COUNT(LookClipNames) == static_cast<int32>(EGPClip::Count), "one name per clip");

	/**
	 * How long each clip takes to shake off the motion before it. Strikes and reactions do within a few frames
	 * (a lunge has to read as sudden, and the wind-ups are timed to the strike); the calm states take their time,
	 * so the body flows between them. The momentum itself carries over in all of them (GPCore/GPBlend.h).
	 */
	float LookBlendIn(EGPClip Clip)
	{
		switch (Clip)
		{
		case EGPClip::LungeRed: case EGPClip::LungeBoss: case EGPClip::SweepBoss: case EGPClip::Shoot: case EGPClip::Parry: return 0.09f;
		case EGPClip::Hurt: case EGPClip::Stagger: case EGPClip::Death: case EGPClip::DeathFold: case EGPClip::DeathThrown: case EGPClip::Defend: case EGPClip::Land: case EGPClip::GuardBoss: return 0.13f;
		case EGPClip::Point: case EGPClip::ShootBoss: return 0.14f;
		case EGPClip::WindUpRed: case EGPClip::WindUpGreen: case EGPClip::WindUpBoss: case EGPClip::WindUpBossTwin:
		case EGPClip::WindUpBossLunge: case EGPClip::WindUpBossHeld: case EGPClip::WindUpBossSweep:
		case EGPClip::Transition: return 0.2f;
		case EGPClip::Reload: case EGPClip::Bounce: return 0.22f;
		case EGPClip::Run: case EGPClip::StrafeLeft: case EGPClip::StrafeRight: case EGPClip::Backpedal:
		case EGPClip::RunShoot: case EGPClip::StrafeLeftShoot: case EGPClip::StrafeRightShoot: case EGPClip::BackpedalShoot:
		case EGPClip::LongRun: case EGPClip::LongBack: case EGPClip::LongLeft: case EGPClip::LongRight: return 0.28f;
		case EGPClip::Idle: case EGPClip::IdleBoss: return 0.38f;
		default: return 0.2f;
		}
	}

	UStaticMeshComponent* LookPart(AActor* Owner, const FString& Name, UStaticMesh* Mesh, USceneComponent* Parent, FName Socket = NAME_None)
	{
		UStaticMeshComponent* Part = Owner->CreateDefaultSubobject<UStaticMeshComponent>(*Name);
		Part->SetupAttachment(Parent, Socket);
		Part->SetStaticMesh(Mesh);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		return Part;
	}

	FLinearColor LookColor(GP::EPaletteColor Color)
	{
		const GP::FColor8 C = GP::Palette::Get(Color);
		return FLinearColor(FColor(C.R, C.G, C.B, 255));
	}
}

FGPShadowLook FGPShadowLook::Create(AActor* Owner, USceneComponent* Parent, const TCHAR* Prefix, bool bHeadCollider)
{
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> BodyMesh(TEXT("/Game/GunParry/Characters/SK_Shadow.SK_Shadow"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BodyMaterial(TEXT("/Game/GunParry/Look/M_ShadowSkin.M_ShadowSkin"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Unlit(TEXT("/Game/GunParry/Look/M_Swatch_Unlit.M_Swatch_Unlit"));

	FGPShadowLook Look;
	const FString P(Prefix);
	Look.Body = Owner->CreateDefaultSubobject<USkeletalMeshComponent>(*(P + TEXT("Body")));
	Look.Body->SetupAttachment(Parent);
	Look.Body->SetSkeletalMesh(BodyMesh.Object);
	Look.Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Look.Body->SetGenerateOverlapEvents(false);
	// A native anim instance that plays the clips (no Animation Blueprint asset needed).
	Look.Body->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	Look.Body->SetAnimInstanceClass(UGPShadowAnimInstance::StaticClass());
	// Shadows off screen still keep their pose (the head collider follows the head bone).
	Look.Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Look.Body->SetRelativeLocation(FVector(0.f, 0.f, LookFeet));
	Look.Body->SetRelativeRotation(FRotator(0.f, -90.f, 0.f)); // the mesh faces +Y; the actor faces +X
	Look.Body->SetMaterial(0, BodyMaterial.Object);

	// Placed on the head bone in Setup, once the bone's rest transform can be read.
	Look.Head = LookPart(Owner, P + TEXT("Head"), Sphere.Object, Look.Body, LookHeadBone);
	Look.Head->SetHiddenInGame(true);
	if (bHeadCollider)
	{
		Look.Head->ComponentTags.Add(LookHeadTag);
		Look.Head->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Look.Head->SetCollisionResponseToAllChannels(ECR_Ignore);
		Look.Head->SetCollisionResponseToChannel(GPCollision::PlayerShot, ECR_Block);
	}
	Look.Crack = LookPart(Owner, P + TEXT("Crack"), Cube.Object, Look.Body, LookHeadBone);
	Look.Crack->SetMaterial(0, Unlit.Object);
	Look.Crack->SetCastShadow(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> FloorShade(TEXT("/Game/GunParry/Look/M_FloorShade.M_FloorShade"));
	Look.Shade = LookPart(Owner, P + TEXT("Shade"), Plane.Object, Parent);
	Look.Shade->SetMaterial(0, FloorShade.Object);
	Look.Shade->SetCastShadow(false);
	Look.Shade->SetUsingAbsoluteLocation(true);
	Look.Shade->SetUsingAbsoluteRotation(true);
	Look.Shade->SetUsingAbsoluteScale(true);
	Look.Shade->SetVisibility(false);
	return Look;
}

void FGPShadowLook::Setup(GP::EPaletteColor LeftEye, GP::EPaletteColor RightEye, bool bCrack)
{
	// Loaded here rather than in the constructor: a clip loaded while class defaults are built
	// arrives before its skeleton. Config/DefaultGame.ini always cooks /Game/GunParry/Characters.
	Clips.Reset();
	for (const TCHAR* Name : LookClipNames)
	{
		Clips.Add(LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/GunParry/Characters/AN_Shadow_%s.AN_Shadow_%s"), Name, Name)));
	}
	UMaterialInterface* EyeBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/GunParry/Look/M_Eye.M_Eye"));
	const GP::EPaletteColor Eyes[2] = {LeftEye, RightEye};
	for (int32 Index = 0; Index < 2; ++Index)
	{
		if (UMaterialInstanceDynamic* Eye = EyeBase ? UMaterialInstanceDynamic::Create(EyeBase, Body) : nullptr)
		{
			Eye->SetVectorParameterValue(TEXT("Color"), LookColor(Eyes[Index]));
			// Patterned eye cores (section 17): the pattern follows the color, so red and green
			// differ by shape too. The player's azure eyes stay plain.
			const UWorld* World = Body->GetWorld();
			const UGPProfile* Profile = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UGPProfile>() : nullptr;
			const bool bPatterns = Profile && Profile->Settings.bPatternedEyes;
			const float Pattern = !bPatterns ? 0.f : Eyes[Index] == GP::EPaletteColor::Crimson ? 1.f : Eyes[Index] == GP::EPaletteColor::Emerald ? 2.f : 0.f;
			Eye->SetScalarParameterValue(TEXT("Pattern"), Pattern);
			Body->SetMaterial(1 + Index, Eye); // slots: 0 Body, 1 EyeLeft, 2 EyeRight
		}
	}

	// The head parts are authored in the mesh's space; express them relative to the head bone's
	// rest transform so they follow the head through every clip.
	FTransform BoneRest = FTransform::Identity;
	if (const USkeletalMesh* Mesh = Body->GetSkeletalMeshAsset())
	{
		const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
		const int32 Bone = Ref.FindBoneIndex(LookHeadBone);
		if (Bone != INDEX_NONE)
		{
			BoneRest = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Bone);
		}
	}
	const auto Place = [&BoneRest](UStaticMeshComponent* Part, const FVector& Location, const FVector& Scale)
	{
		Part->SetRelativeTransform(FTransform(FQuat::Identity, Location, Scale).GetRelativeTransform(BoneRest));
	};
	// The engine sphere is 100 cm across: scale it to the head oval, a touch generous for headshots.
	Place(Head, LookHeadCentre, LookHeadRadii * 2.f * 1.1f / 100.f);
	// The crack: from the crown down the face between the eyes (on the mesh's +Y, the front).
	Place(Crack, LookHeadCentre + FVector(1.5f, LookHeadRadii.Y - 0.2f, 3.f), FVector(0.006f, 0.006f, 0.17f));

	Crack->SetCustomPrimitiveDataFloat(0, static_cast<float>(GP::EPaletteColor::Chalk));
	Crack->SetCustomPrimitiveDataFloat(1, 4.f);
	bHasCrack = bCrack;
	Crack->SetVisibility(bCrack);
	Restart(EGPClip::Idle, true);
	// The pose goes on last: a planted foot is held against where the body has got to this frame.
	Body->AddTickPrerequisiteActor(Body->GetOwner());
	if (const ACharacter* Character = Cast<ACharacter>(Body->GetOwner()))
	{
		Body->AddTickPrerequisiteComponent(Character->GetCharacterMovement());
	}
}

void FGPShadowLook::Play(EGPClip Clip, bool bLoop, float Rate, float StartPhase)
{
	if (Clip == Current && bLoop == bCurrentLoops)
	{
		if (UGPShadowAnimInstance* Anim = Cast<UGPShadowAnimInstance>(Body->GetAnimInstance()))
		{
			Anim->SetRate(Rate);
		}
		return;
	}
	Restart(Clip, bLoop, Rate, StartPhase);
}

void FGPShadowLook::PlayTravel(const FVector& Velocity, bool bAiming, float Scale)
{
	using GP::Gait::EWay;
	UGPShadowAnimInstance* Anim = Cast<UGPShadowAnimInstance>(Body->GetAnimInstance());
	if (!Anim)
	{
		return;
	}
	const bool bAlready = IsTravel(Current);
	const double Travel = FMath::RadiansToDegrees(FMath::Atan2(Velocity.Y, Velocity.X));
	Way = GP::Gait::Choose(Travel, Way, bAlready);
	const EGPClip Clip = bLongStride ? (Way == EWay::Forward ? EGPClip::LongRun : Way == EWay::Back ? EGPClip::LongBack : Way == EWay::Left ? EGPClip::LongLeft : EGPClip::LongRight)
		: Way == EWay::Forward ? (bAiming ? EGPClip::RunShoot : EGPClip::Run)
		: Way == EWay::Back ? (bAiming ? EGPClip::BackpedalShoot : EGPClip::Backpedal)
		: Way == EWay::Left ? (bAiming ? EGPClip::StrafeLeftShoot : EGPClip::StrafeLeft)
		: (bAiming ? EGPClip::StrafeRightShoot : EGPClip::StrafeRight);
	const float Rate = static_cast<float>(GP::Gait::Rate(Velocity.Size2D(), Way, Scale));
	Anim->SetTravel(static_cast<float>(Travel));
	if (Clip == Current && bCurrentLoops)
	{
		Anim->SetRate(Rate);
		return;
	}
	// Every travelling clip lands the left foot at the same point of its loop, so carrying the phase
	// over keeps the stride going through a change of direction. Setting off, the left foot is down
	// and right under the body, which is where a standing foot already is.
	Restart(Clip, true, Rate, bAlready ? static_cast<float>(FMath::Max(0.0, Anim->GetTopPhase())) : LookFootUnder);
	Anim->SetHeading(static_cast<float>(GP::Gait::Heading(Way)));
}

void FGPShadowLook::Restart(EGPClip Clip, bool bLoop, float Rate, float StartPhase)
{
	const int32 Index = static_cast<int32>(Clip);
	UAnimSequence* Sequence = Clips.IsValidIndex(Index) ? Clips[Index].Get() : nullptr;
	if (!Sequence)
	{
		return;
	}
	UGPShadowAnimInstance* Anim = Cast<UGPShadowAnimInstance>(Body->GetAnimInstance());
	if (!Anim)
	{
		return;
	}
	// The first clip ever snaps in (nothing came before it); a restart of the same clip takes over quickly.
	float Blend = Current == EGPClip::Count ? 0.f : Clip == Current ? 0.1f : LookBlendIn(Clip);
	// Setting off: a standing pose carried along by a moving body slides, so get into the stride fast.
	if (IsTravel(Clip) && !IsTravel(Current) && Current != EGPClip::Count)
	{
		Blend = 0.2f;
	}
	Current = Clip;
	bCurrentLoops = bLoop;
	Anim->PlayClip(Sequence, bLoop, Rate, Blend, StartPhase);
}

double FGPShadowLook::GetPhase() const
{
	const UGPShadowAnimInstance* Anim = Body ? Cast<UGPShadowAnimInstance>(Body->GetAnimInstance()) : nullptr;
	return Anim ? Anim->GetTopPhase() : -1.0;
}

const TCHAR* FGPShadowLook::ClipName(EGPClip Clip)
{
	const int32 Index = static_cast<int32>(Clip);
	return Index >= 0 && Index < static_cast<int32>(EGPClip::Count) ? LookClipNames[Index] : TEXT("none");
}

bool FGPShadowLook::IsTravel(EGPClip Clip)
{
	switch (Clip)
	{
	case EGPClip::Run: case EGPClip::StrafeLeft: case EGPClip::StrafeRight: case EGPClip::Backpedal:
	case EGPClip::RunShoot: case EGPClip::StrafeLeftShoot: case EGPClip::StrafeRightShoot: case EGPClip::BackpedalShoot:
	case EGPClip::LongRun: case EGPClip::LongBack: case EGPClip::LongLeft: case EGPClip::LongRight:
		return true;
	default:
		return false;
	}
}

float FGPShadowLook::GetLength(EGPClip Clip) const
{
	const int32 Index = static_cast<int32>(Clip);
	const UAnimSequence* Sequence = Clips.IsValidIndex(Index) ? Clips[Index].Get() : nullptr;
	return Sequence ? Sequence->GetPlayLength() : 0.f;
}

void FGPShadowLook::SetPose(float InLean, float InTwist, float Lower, float Dt)
{
	if (Dt <= 0.f)
	{
		Lean.Reset(InLean);
		Twist.Reset(InTwist);
	}
	else
	{
		// Posture changes over about a fifth of a second, settling without a bounce.
		Lean.Step(InLean, Dt, 3.0, 1.0);
		Twist.Step(InTwist, Dt, 3.0, 1.0);
	}
	// A hit snaps the body back and lets it swing home, a little past rest: that reads as weight.
	KickLean.Step(0.0, Dt, LookKickHertz, 0.42);
	KickTwist.Step(0.0, Dt, LookKickHertz, 0.42);
	// A posture's lean is in the spine, so the feet stay on the floor. A hit rocks the whole body, and most of
	// all the chest: the hips are heavier and follow.
	const float L = static_cast<float>(KickLean.Value);
	const float T = static_cast<float>(Twist.Value + KickTwist.Value);
	if (UGPShadowAnimInstance* Anim = Cast<UGPShadowAnimInstance>(Body->GetAnimInstance()))
	{
		FGPPosture Posture;
		Posture.SpineLean = static_cast<float>(Lean.Value) + L * 0.7f;
		Posture.BodyTurn = T;
		Posture.Sink = static_cast<float>(Momentum.Drop());
		Posture.bFeet = bFeet;
		Posture.bPlant = bPlanted;
		Posture.Upright = FRotator(0.f, -90.f + T, 0.f).Quaternion();
		Posture.LookAt = LookTarget;
		Posture.LookWeight = static_cast<float>(LookWeight.Value);
		Anim->SetPosture(Posture);
	}
	// It tips about its feet, the way it is thrown or the way it is setting off (the actor faces +X; the mesh +Y).
	const FVector Tip(L * 0.7f + Momentum.Lean[0].Value, Momentum.Lean[1].Value, 0.f);
	const FQuat Tipped = Tip.IsNearlyZero(0.01) ? FQuat::Identity : FQuat(FVector(-Tip.Y, Tip.X, 0.f).GetSafeNormal(), FMath::DegreesToRadians(Tip.Size()));
	Body->SetRelativeLocation(FVector(0.f, 0.f, LookFeet - Lower));
	Body->SetRelativeRotation(Tipped * FRotator(0.f, -90.f + T, 0.f).Quaternion());
}

void FGPShadowLook::Carry(const FVector& Velocity, bool bOnFeet, bool bPlant, float Dt, float Scale)
{
	const double Size = FMath::Max(0.1f, Scale);
	Momentum.Step(Velocity.X / Size, Velocity.Y / Size, bOnFeet ? 1.0 : 0.25, Dt);
	bPlanted = bPlant;
}

void FGPShadowLook::LookAt(const FVector& Target, float Weight, float Dt)
{
	LookTarget = Target;
	LookWeight.Step(Weight, Dt, 2.2, 1.0);
	LookWeight.Value = FMath::Clamp(LookWeight.Value, 0.0, 1.0);
}

void FGPShadowLook::Forget()
{
	Momentum.Reset();
	LookWeight.Reset();
	if (UGPShadowAnimInstance* Anim = Body ? Cast<UGPShadowAnimInstance>(Body->GetAnimInstance()) : nullptr)
	{
		Anim->Forget();
	}
}

void FGPShadowLook::Give(float Centimetres)
{
	Momentum.Give(Centimetres);
}

void FGPShadowLook::Jolt(float LeanDegrees, float TwistDegrees)
{
	// The velocity that peaks near the asked angle on that spring.
	const double Scale = 2.0 * GP::Feel::Pi * LookKickHertz * 1.6;
	KickLean.Kick(-LeanDegrees * Scale);
	KickTwist.Kick(TwistDegrees * Scale);
	Give(LeanDegrees * 0.3f);
}

void FGPShadowLook::SetVisible(bool bVisible)
{
	Body->SetVisibility(bVisible);
	Crack->SetVisibility(bVisible && bHasCrack);
	if (!bVisible)
	{
		Shade->SetVisibility(false);
	}
}

void FGPShadowLook::ShadeFloor(float Strength)
{
	const UWorld* World = Body->GetWorld();
	const FVector Trunk = Body->GetBoneLocation(TEXT("pelvis"));
	FHitResult Ground;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(GPFloorShade), false, Body->GetOwner());
	const bool bFloor = Strength > 0.f && World && World->LineTraceSingleByObjectType(Ground, Trunk, Trunk - FVector(0.f, 0.f, LookShadeReach), FCollisionObjectQueryParams(GPCollision::World), Query);
	Shade->SetVisibility(bFloor);
	if (!bFloor)
	{
		return;
	}
	const float Size = static_cast<float>(Body->GetComponentScale().X);
	const float Floor = static_cast<float>(Ground.ImpactPoint.Z);
	int32 Slot = 0;
	const auto Put = [this, &Slot](double Value) { Shade->SetCustomPrimitiveDataFloat(Slot++, static_cast<float>(Value)); };
	for (const TCHAR* const* Foot : {LookLeftFoot, LookRightFoot})
	{
		// The sole's middle, from the ankle and the ball of the foot; standing, the ball is LookSole up.
		const FVector Ankle = Body->GetBoneLocation(Foot[0]), Ball = Body->GetBoneLocation(Foot[1]);
		Put((Ankle.X + Ball.X) * 0.5);
		Put((Ankle.Y + Ball.Y) * 0.5);
		Put(Ball.Z - LookSole * Size - Floor);
	}
	Put(Trunk.X);
	Put(Trunk.Y);
	Put(Trunk.Z - Floor);
	Put(Floor);
	Put(Size);
	Put(Strength);
	// Just clear of the paving; the carpets lie lower than this.
	Shade->SetWorldLocationAndRotation(FVector(Trunk.X, Trunk.Y, Floor + 2.5f), FRotator::ZeroRotator);
	Shade->SetWorldScale3D(FVector(LookShadeCard * Size / 100.f, LookShadeCard * Size / 100.f, 1.f));
}
