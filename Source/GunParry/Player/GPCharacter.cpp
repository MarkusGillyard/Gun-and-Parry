// Copyright 2026-2027 Cinqic. All rights reserved.

#include "Player/GPCharacter.h"

#include "Effects/GPEffectsSubsystem.h"

#include "Audio/GPAudio.h"
#include "Camera/CameraComponent.h"
#include "Combat/GPDefendComponent.h"
#include "Combat/GPHealthComponent.h"
#include "Combat/GPProjectileSubsystem.h"
#include "Combat/GPRageComponent.h"
#include "Combat/GPWeaponComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/GPTuning.h"
#include "Director/GPDirectorSubsystem.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "GPCollision.h"
#include "GPCore/GPBindings.h"
#include "GPCore/GPPalette.h"
#include "GPGameInstance.h"
#include "GunParry.h"
#include "Input/GPInput.h"
#include "InputActionValue.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "NavigationInvokerComponent.h"
#include "Misc/Parse.h"
#include "Player/GPPlayerController.h"
#include "Run/GPRunSubsystem.h"
#include "Save/GPProfile.h"
#include "Shadows/GPShadow.h"
#include "Shadows/GPShadowAnim.h"
#include "Animation/AnimSequence.h"
#include "AnimationRuntime.h"
#include "Engine/SkeletalMesh.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr double PlayerRetryHold = 1.0;        // hold Retry 1 s during a run
	constexpr double PlayerRetryAfterDeath = 0.6;  // the results appear; the first fire press after this retries
	constexpr double PlayerParryChainWindow = 3.0; // the ring rises a semitone per parry within 3 s
	constexpr float PlayerFovPunchDegrees = 5.f;
	constexpr float PlayerRageWidenDegrees = 4.f; // Rage runs a quarter faster: the view opens with it
	constexpr double PlayerTuckBack = 9.0;         // cm the hands draw back with the nose against a wall,
	constexpr double PlayerTuckDown = 5.0;         // cm they sink ...
	constexpr double PlayerTuckPitch = -2.0;       // ... and degrees they tip
	constexpr double PlayerRageSlowMo = 0.25;      // real seconds of slow motion on Rage activation

	/**
	 * This frame's real seconds (not slowed by hit-stop or slow motion), capped at 0.1. Taken from
	 * the engine's frame time, not the game delta divided by the time dilation: hit-stop changes
	 * the dilation mid-frame, so that division made the hands leap 0.1 s as a pause began and
	 * stall a frame as it ended (found by the motion check, 2026-12-04).
	 */
	float PlayerRealDelta()
	{
		return FMath::Min(0.1f, static_cast<float>(FApp::GetDeltaTime()));
	}

	UGPRunSubsystem* PlayerRun(const AActor* Actor)
	{
		return Actor->GetWorld() ? Actor->GetWorld()->GetSubsystem<UGPRunSubsystem>() : nullptr;
	}

	// What the player's own arms perform (Tools/blender/shadow_hands.py). Every clip has both arms.
	enum EHandClip : int32
	{
		HandIdle, HandRun, HandShoot, HandCannon, HandRageShot, HandDry, HandReload, HandDefend, HandParry, HandHurt, HandLeap, HandAir,
		HandLand, HandRage, HandRageRun, HandRageOn, HandDraw, HandDeath, HandClipCount
	};
	const TCHAR* const HandClipNames[] = {
		TEXT("FPIdle"), TEXT("FPRun"), TEXT("FPShoot"), TEXT("FPCannon"), TEXT("FPRageShot"), TEXT("FPDry"), TEXT("FPReload"), TEXT("FPDefend"),
		TEXT("FPParry"), TEXT("FPHurt"), TEXT("FPLeap"), TEXT("FPAir"), TEXT("FPLand"), TEXT("FPRage"), TEXT("FPRageRun"), TEXT("FPRageOn"),
		TEXT("FPDraw"), TEXT("FPDeath")};
	static_assert(UE_ARRAY_COUNT(HandClipNames) == HandClipCount, "one name per hand clip");

	// The arms stand under the eye as a body's do: where the shoulder joints are (ahead, to the side, up of the
	// camera, cm) and their size. shadow_hands.py makes the clips for exactly these.
	const FVector PlayerShoulder(-7.f, 17.7f, -25.f);
	constexpr float PlayerArmSize = 0.85f;
	constexpr double PlayerHandsRun = 0.45;  // of the top speed: from here the arms swing with the stride

	// The body you see looking down: the Shadow's own, below the neck, standing a little behind the eye.
	constexpr float PlayerTrunkSize = 0.92f;
	constexpr float PlayerTrunkBack = 14.f; // cm its neck is kept behind the eye
	constexpr double PlayerDeathFall = 0.75; // seconds the view takes to sink when the player dies

	/** What one arm does until its clip ends, unless something that matters more comes along. */
	int32 HandRank(int32 Clip)
	{
		switch (Clip)
		{
		case HandDeath: return 9;
		case HandRageOn: return 5;
		case HandShoot: case HandCannon: case HandRageShot: case HandParry: return 4;
		case HandReload: case HandDry: return 3;
		case HandHurt: return 2;
		default: return 1; // leaping, landing, drawing
		}
	}

	/** Seconds each clip takes to blend in: a shot at once, the calm ones slowly. */
	float HandBlend(int32 Clip)
	{
		switch (Clip)
		{
		case HandShoot: case HandCannon: case HandRageShot: case HandDry: case HandParry: case HandDefend: return 0.03f;
		case HandHurt: case HandLand: case HandLeap: return 0.05f;
		case HandReload: case HandRageOn: case HandDeath: return 0.08f;
		default: return 0.16f;
		}
	}

	USkeletalMeshComponent* MakePlayerArm(AActor* Owner, const TCHAR* Name, USkeletalMesh* Mesh, UMaterialInterface* Material, USceneComponent* Parent)
	{
		USkeletalMeshComponent* Arm = Owner->CreateDefaultSubobject<USkeletalMeshComponent>(Name);
		Arm->SetupAttachment(Parent);
		Arm->SetSkeletalMesh(Mesh);
		Arm->SetMaterial(0, Material);
		Arm->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Arm->SetGenerateOverlapEvents(false);
		Arm->SetCastShadow(false);
		Arm->SetAnimationMode(EAnimationMode::AnimationBlueprint);
		Arm->SetAnimInstanceClass(UGPShadowAnimInstance::StaticClass());
		// Right next to the eye: never let the bounds cull it.
		Arm->SetBoundsScale(4.f);
		return Arm;
	}

	UGPDirectorSubsystem* PlayerDirector(const AActor* Actor)
	{
		return Actor->GetWorld() ? Actor->GetWorld()->GetSubsystem<UGPDirectorSubsystem>() : nullptr;
	}
}

AGPCharacter::AGPCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(40.f, 92.f);
	GetCapsuleComponent()->SetCollisionObjectType(GPCollision::Player);
	GetCapsuleComponent()->SetCollisionResponseToChannel(GPCollision::PlayerShot, ECR_Ignore);

	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(GetCapsuleComponent());
	FirstPersonCamera->SetRelativeLocation(FVector(0.f, 0.f, EyeHeight));
	FirstPersonCamera->bUsePawnControlRotation = true;
	FirstPersonCamera->SetFieldOfView(GP::Defaults::FirstPersonFov);

	Defend = CreateDefaultSubobject<UGPDefendComponent>(TEXT("Defend"));
	Weapon = CreateDefaultSubobject<UGPWeaponComponent>(TEXT("Weapon"));
	Rage = CreateDefaultSubobject<UGPRageComponent>(TEXT("Rage"));
	Health = CreateDefaultSubobject<UGPHealthComponent>(TEXT("Health"));
	NavInvoker = CreateDefaultSubobject<UNavigationInvokerComponent>(TEXT("NavInvoker"));
	NavInvoker->SetGenerationRadii(4500.f, 5500.f);


	// The player's own Shadow: the shared body, azure eyes; never drawn, but it casts the player's
	// shadow (section 13).
	PlayerLook = FGPShadowLook::Create(this, GetCapsuleComponent(), TEXT("Player"), false);
	PlayerLook.Body->bCastHiddenShadow = true;

	// First-person arms: the Shadow's own arms, skinned, reaching forward from just below the
	// camera. Only the owner sees them.
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> ArmMesh(TEXT("/Game/GunParry/Characters/SK_Shadow_Arms.SK_Shadow_Arms"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ArmBodyMaterial(TEXT("/Game/GunParry/Look/M_ShadowSkin.M_ShadowSkin"));
	HandsRoot = CreateDefaultSubobject<USceneComponent>(TEXT("HandsRoot"));
	HandsRoot->SetupAttachment(FirstPersonCamera);
	LeftForearm = MakePlayerArm(this, TEXT("LeftForearm"), ArmMesh.Object, ArmBodyMaterial.Object, HandsRoot);
	RightHand = MakePlayerArm(this, TEXT("RightHand"), ArmMesh.Object, ArmBodyMaterial.Object, HandsRoot);

	// The body itself, for looking down: the hidden body's own pose, without its head and arms (those are the
	// first-person ones). Only the owner sees it.
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> TrunkMesh(TEXT("/Game/GunParry/Characters/SK_Shadow_Trunk.SK_Shadow_Trunk"));
	Trunk = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Trunk"));
	Trunk->SetupAttachment(PlayerLook.Body);
	Trunk->SetSkeletalMesh(TrunkMesh.Object);
	Trunk->SetMaterial(0, ArmBodyMaterial.Object);
	Trunk->SetLeaderPoseComponent(PlayerLook.Body);
	Trunk->SetRelativeScale3D(FVector(PlayerTrunkSize));
	Trunk->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Trunk->SetGenerateOverlapEvents(false);
	Trunk->SetCastShadow(false); // the whole body casts it
	Trunk->SetOnlyOwnerSee(true);
	Trunk->SetBoundsScale(3.f);
	PlayerLook.bLongStride = true;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = false;
	bUseControllerRotationYaw = true;
}

void AGPCharacter::BeginPlay()
{
	bEffectsDemo = FParse::Param(FCommandLine::Get(), TEXT("GPEffectsDemo"));
	bHideHands = FParse::Param(FCommandLine::Get(), TEXT("GPHideHands"));
	bNoseToWall = FCString::Stristr(FCommandLine::Get(), TEXT("-GPNoseToWall=")) != nullptr;
	Super::BeginPlay();

	const UGPGameInstance* GameInstance = Cast<UGPGameInstance>(GetGameInstance());
	Tuning = GameInstance ? GameInstance->GetTuning() : GetDefault<UGPTuning>();
	UGPAudio::Preload(this);
	UGPAudio::StartAmbience(this);

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = Tuning->RunSpeed;
	Move->MaxAcceleration = Tuning->Acceleration;
	Move->BrakingDecelerationWalking = Tuning->Braking;
	Move->BrakingDecelerationFalling = 0.f;
	Move->AirControl = Tuning->AirControl;
	Move->GroundFriction = 8.f;

	Health->Reset(Tuning->PlayerHealth, Tuning->MercyTime);
	Health->OnDied.AddUObject(this, &AGPCharacter::OnDied);
	Weapon->Setup(Tuning, FirstPersonCamera);
	Weapon->ResetAmmo(Tuning->StartMagazine, Tuning->StartReserve);
	Weapon->OnFingerShot.AddUObject(this, &AGPCharacter::OnFingerShot);
	Weapon->OnCannonShot.AddUObject(this, &AGPCharacter::OnCannonShot);
	Weapon->OnRageShot.AddUObject(this, &AGPCharacter::OnRageShot);
	Weapon->OnReloadStarted.AddLambda([this]()
	{
		UGPAudio::Play2D(this, EGPSound::Reload, 1.f, 0.6f);
		HandZ.Kick(-20.0);
	});
	Weapon->OnDryFire.AddUObject(this, &AGPCharacter::OnDryFire);
	Defend->Setup(Tuning);
	Defend->OnAttackResolved.AddUObject(this, &AGPCharacter::OnAttackResolved);
	Defend->OnCounterDue.AddUObject(this, &AGPCharacter::OnCounterDue);

	PlayerLook.Setup(GP::EPaletteColor::Azure, GP::EPaletteColor::Azure, false);
	PlayerLook.SetVisible(false);
	// The hands: each component shows one arm; both pivot at their shoulder joint.
	HandClips.Reset();
	for (const TCHAR* Name : HandClipNames)
	{
		HandClips.Add(LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/GunParry/Characters/AN_Shadow_%s.AN_Shadow_%s"), Name, Name)));
	}
	if (const USkeletalMesh* Arms = RightHand->GetSkeletalMeshAsset())
	{
		const FReferenceSkeleton& Ref = Arms->GetRefSkeleton();
		const auto Joint = [&Ref](const TCHAR* Bone)
		{
			const int32 Index = Ref.FindBoneIndex(Bone);
			return Index == INDEX_NONE ? FVector::ZeroVector : FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Index).GetLocation();
		};
		LeftShoulder = Joint(TEXT("upperarm_l"));
		RightShoulder = Joint(TEXT("upperarm_r"));
	}
	RightHand->HideBoneByName(TEXT("upperarm_l"), PBO_None);
	LeftForearm->HideBoneByName(TEXT("upperarm_r"), PBO_None);
	LeftHand = RightHandAct = FHandAct();
	Perform(true, HandDraw);
	Perform(false, HandDraw);
	ApplySettings();
	if (UGPRunSubsystem* Run = PlayerRun(this))
	{
		Run->RegisterPlayer(this);
	}
	FString Bot;
	if (FParse::Value(FCommandLine::Get(), TEXT("-GPBot="), Bot))
	{
		BotMode = Bot == TEXT("parry") ? 1 : Bot == TEXT("block") ? 2 : Bot == TEXT("idle") ? 3 : Bot == TEXT("play") ? 4 : Bot == TEXT("crowd") ? 5 : Bot == TEXT("duel") ? 6 : Bot == TEXT("average") ? 7 : Bot == TEXT("masher") ? 8 : Bot == TEXT("tour") ? 9 : 0;
		FParse::Value(FCommandLine::Get(), TEXT("-GPTourPitch="), TourPitch);
	}
}

void AGPCharacter::ApplySettings()
{
	const UGPProfile* Profile = GetGameInstance() ? GetGameInstance()->GetSubsystem<UGPProfile>() : nullptr;
	if (!Profile || !Tuning)
	{
		return;
	}
	const FGPSettings& S = Profile->Settings;
	Fov = FMath::Clamp(S.Fov, Tuning->FovMin, Tuning->FovMax);
	MouseSensitivity = S.MouseSensitivity;
	StickSensitivity = S.StickSensitivity;
	bInvertY = S.bInvertY;
	bToggleBlock = S.bToggleBlock;
	bHoldToFire = S.bHoldToFire;
	bVibration = S.bVibration;
	AimAssist = S.AimAssist;
	bHitStopOn = S.bHitStop;
	bCameraKick = S.bCameraKick;
	bSlowGame = S.bSlowGame;
	Defend->SetWideWindow(S.bWideParry);
	if (HitStopEndReal <= 0.0 && RageSlowEndReal <= 0.0)
	{
		UGameplayStatics::SetGlobalTimeDilation(this, BaseDilation());
	}
}

float AGPCharacter::BaseDilation() const
{
	return bSlowGame && Tuning ? Tuning->AssistGameSpeed : 1.f;
}

void AGPCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	AGPPlayerController* PlayerController = Cast<AGPPlayerController>(GetController());
	Input = PlayerController ? PlayerController->GetInput() : UGPInput::Create(this);
	UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!EIC)
	{
		return;
	}
	EIC->BindAction(Input->Move, ETriggerEvent::Triggered, this, &AGPCharacter::OnMove);
	EIC->BindAction(Input->LookMouse, ETriggerEvent::Triggered, this, &AGPCharacter::OnLookMouse);
	EIC->BindAction(Input->LookStick, ETriggerEvent::Triggered, this, &AGPCharacter::OnLookStick);
	EIC->BindAction(Input->Fire, ETriggerEvent::Started, this, &AGPCharacter::OnFire);
	EIC->BindAction(Input->Fire, ETriggerEvent::Triggered, this, &AGPCharacter::OnFireHeld);
	EIC->BindAction(Input->Parry, ETriggerEvent::Started, this, &AGPCharacter::OnParryPressed);
	EIC->BindAction(Input->Defend, ETriggerEvent::Started, this, &AGPCharacter::OnDefendPressed);
	EIC->BindAction(Input->Defend, ETriggerEvent::Completed, this, &AGPCharacter::OnDefendReleased);
	EIC->BindAction(Input->Bounce, ETriggerEvent::Started, this, &AGPCharacter::OnBouncePressed);
	EIC->BindAction(Input->Reload, ETriggerEvent::Started, this, &AGPCharacter::OnReload);
	EIC->BindAction(Input->Retry, ETriggerEvent::Started, this, &AGPCharacter::OnRetryPressed);
	EIC->BindAction(Input->Retry, ETriggerEvent::Completed, this, &AGPCharacter::OnRetryReleased);
	EIC->BindAction(Input->Rage, ETriggerEvent::Started, this, &AGPCharacter::OnRagePressed);
}

bool AGPCharacter::IsAlive() const
{
	return Health && !Health->IsDead();
}

bool AGPCharacter::CanAct() const
{
	const UGPRunSubsystem* Run = PlayerRun(this);
	return IsAlive() && Run && (Run->GetPhase() == EGPRunPhase::Playing || Run->GetPhase() == EGPRunPhase::Onboarding);
}

// ---- Input ----

void AGPCharacter::OnMove(const FInputActionValue& Value)
{
	if (!CanAct())
	{
		return;
	}
	const FVector2D Axis = Value.Get<FVector2D>();
	const FRotator Yaw(0.f, GetControlRotation().Yaw, 0.f);
	AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::X), Axis.Y);
	AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y), Axis.X);
	if (!Axis.IsNearlyZero())
	{
		if (UGPDirectorSubsystem* Director = PlayerDirector(this))
		{
			Director->NotePlayerMoved();
		}
	}
}

void AGPCharacter::OnLookMouse(const FInputActionValue& Value)
{
	if (!CanAct())
	{
		return;
	}
	bLookByStick = false;
	const FVector2D Axis = Value.Get<FVector2D>() * MouseSensitivity;
	AddControllerYawInput(Axis.X);
	AddControllerPitchInput(bInvertY ? -Axis.Y : Axis.Y);
	if (UGPDirectorSubsystem* Director = PlayerDirector(this))
	{
		Director->NotePlayerLooked();
	}
}

void AGPCharacter::OnLookStick(const FInputActionValue& Value)
{
	if (!CanAct())
	{
		return;
	}
	// Turn rate in real time, so slow motion and hit-stop never slow the camera.
	const float Dt = PlayerRealDelta();
	bLookByStick = true;
	// Aim assist's slowdown: the stick turns slower with a Shadow near the crosshair.
	const float Slow = AssistAngle >= 0.f ? static_cast<float>(GP::AimAssist::Slowdown(AssistAngle, AimAssist)) : 1.f;
	const FVector2D Axis = Value.Get<FVector2D>() * Tuning->StickTurnRate * StickSensitivity * Slow * FMath::Min(Dt, 0.1f);
	AddControllerYawInput(Axis.X);
	AddControllerPitchInput(bInvertY ? -Axis.Y : Axis.Y);
	if (UGPDirectorSubsystem* Director = PlayerDirector(this))
	{
		Director->NotePlayerLooked();
	}
}

void AGPCharacter::OnFire()
{
	if (!IsAlive())
	{
		// On the results screen, the first fire press starts the next run (section 11).
		if (DeathRealTime >= 0.0 && FPlatformTime::Seconds() - DeathRealTime >= PlayerRetryAfterDeath)
		{
			if (UGPRunSubsystem* Run = PlayerRun(this))
			{
				Run->Retry();
			}
		}
		return;
	}
	if (CanAct())
	{
		Weapon->PullTrigger();
	}
}

void AGPCharacter::OnFireHeld()
{
	// Hold to fire (section 17): keeps shooting at the fire rate while held. Pulls only when a shot
	// is due, so letting go never leaves a buffered shot behind.
	if (bHoldToFire && CanAct() && Weapon->IsReadyToFire())
	{
		Weapon->PullTrigger();
	}
}

void AGPCharacter::OnParryPressed()
{
	// The separate parry input (section 17): a tap of Defend that never becomes a block, for players
	// who block with toggle block. From a block it drops the block and opens the window.
	if (!CanAct())
	{
		return;
	}
	if (Defend->IsBlocking())
	{
		Defend->Release();
	}
	Defend->Press();
	Defend->Release();
}

void AGPCharacter::OnDefendPressed()
{
	if (!CanAct())
	{
		return;
	}
	// Toggle block (section 7): a press while blocking ends the block; any other press opens the
	// parry window, which becomes a block that stays on until the next press.
	if (bToggleBlock && Defend->IsBlocking())
	{
		Defend->Release();
		return;
	}
	Defend->Press();
}

void AGPCharacter::OnDefendReleased()
{
	if (!bToggleBlock)
	{
		Defend->Release();
	}
}

void AGPCharacter::OnBouncePressed()
{
	if (CanAct())
	{
		LastBouncePressTime = GetWorld()->GetTimeSeconds();
	}
}

void AGPCharacter::OnReload()
{
	if (CanAct())
	{
		Weapon->StartReload();
	}
}

void AGPCharacter::OnRetryPressed()
{
	RetryHeldSince = FPlatformTime::Seconds();
}

void AGPCharacter::OnRetryReleased()
{
	RetryHeldSince = -1.0;
}

void AGPCharacter::OnRagePressed()
{
	if (!CanAct() || bRageOn)
	{
		return;
	}
	UGPRunSubsystem* Run = PlayerRun(this);
	if (!Run || !Run->TryActivateRage())
	{
		return;
	}
	// 0.25 s of slow motion and invulnerability, then two Hand Cannons and +25% speed.
	bRageOn = true;
	Weapon->SetRage(true);
	UGPAudio::Play2D(this, EGPSound::RageOn);
	RageSlowEndReal = FPlatformTime::Seconds() + PlayerRageSlowMo;
	UntouchableUntil = GetWorld()->GetTimeSeconds() + PlayerRageSlowMo;
	UGameplayStatics::SetGlobalTimeDilation(this, 0.3f * BaseDilation());
	// Both fists drawn in, then thrown open into Hand Cannons. It starts now and never holds up a shot.
	Perform(true, HandRageOn);
	Perform(false, HandRageOn);
	LastImpulseFrame = GFrameCounter;
}

// ---- Combat ----

void AGPCharacter::ReceiveAttack(AActor* Attacker, double ContactTime, int32 Damage, const FVector& FromLocation)
{
	if (!IsAlive())
	{
		return;
	}
	if (ContactTime < UntouchableUntil)
	{
		return; // Rage activation or the Rage parry hop: untouchable
	}
	const EGPAttackResult Result = Defend->ResolveAttack(Attacker, ContactTime, FromLocation);
	if (Result == EGPAttackResult::Hit)
	{
		if (Health->ApplyDamage(Damage, Attacker) > 0)
		{
			LastHurtRealTime = FPlatformTime::Seconds();
			Hurts[NextHurt] = {LastHurtRealTime, FromLocation};
			NextHurt = (NextHurt + 1) % HurtsKept;
			UGPAudio::Play2D(this, EGPSound::Hurt);
			// The blow knocks the view and the arms: a jolt from the side it came from.
			const float Side = FVector::DotProduct((FromLocation - GetActorLocation()).GetSafeNormal2D(), GetActorRightVector()) >= 0.f ? -1.f : 1.f;
			if (bCameraKick)
			{
				CamRoll.Kick(Side * 160.0);
				CamPitch.Kick(-90.0);
			}
			HandZ.Kick(-70.0);
			LastImpulseFrame = GFrameCounter;
			SwayRoll.Kick(Side * 120.0);
			Rumble(0.8f, 0.25f, true, false);
			LastHurtTime = GetWorld()->GetTimeSeconds();
			Perform(true, HandHurt);
			Perform(false, HandHurt);
			PlayerLook.Jolt(9.f, Side * 6.f);
			if (UGPRunSubsystem* Run = PlayerRun(this))
			{
				Run->OnPlayerDamaged(Attacker);
			}
		}
	}
	else if (Result == EGPAttackResult::Blocked)
	{
		Health->ApplyDamage(FMath::RoundToInt(Damage * Tuning->BlockDamageTaken), Attacker);
		// A blocked Boss shot pushes the player back with a short pause (section 7).
		if (const AGPShadow* Shadow = Cast<AGPShadow>(Attacker); Shadow && Shadow->GetKind() == EGPShadowKind::Boss)
		{
			LaunchCharacter((GetActorLocation() - FromLocation).GetSafeNormal2D() * 600.f, true, false);
			StartHitStop(Tuning->BossBlockPushback * 0.3f);
		}
	}
}

void AGPCharacter::OnAttackResolved(EGPAttackResult Result, AActor* Attacker)
{
	UGPRunSubsystem* Run = PlayerRun(this);
	if (Result == EGPAttackResult::Blocked)
	{
		UGPAudio::Play2D(this, EGPSound::Block);
		Rumble(0.5f, 0.12f, true, false);
		// The blow lands on the raised forearm and shoves it back toward the face.
		LeftBack.Kick(-140.0);
		LastImpulseFrame = GFrameCounter;
		LeftPitch.Kick(-160.0);
		PlayerLook.Give(4.f);
		if (bCameraKick)
		{
			CamPitch.Kick(-45.0);
		}
		if (Run)
		{
			Run->OnBlockedHit();
		}
		return;
	}
	if (Result != EGPAttackResult::Parried)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bRageParry = bRageOn && Now - LastRageParry >= Tuning->RageParryCooldown;
	if (Run)
	{
		Run->OnParry(bRageParry, Attacker, Defend->GetLastPressTime());
	}
	const double RealNow = FPlatformTime::Seconds();
	ParryChain = RealNow - LastParryRealTime <= PlayerParryChainWindow ? FMath::Min(ParryChain + 1, 12) : 0;
	LastParryRealTime = RealNow;
	UGPAudio::Play2D(this, EGPSound::ParryRing, FMath::Pow(2.f, ParryChain / 12.f));
	Rumble(1.f, 0.07f, false, true); // the parry's own pulse: short, sharp, small motors only
	LastParryTime = GetWorld()->GetTimeSeconds();
	// The parry ring: azure, where the forearm meets the blow.
	if (UGPEffectsSubsystem* Effects = GetWorld()->GetSubsystem<UGPEffectsSubsystem>())
	{
		const FVector Ahead = FirstPersonCamera->GetComponentLocation() + FirstPersonCamera->GetForwardVector() * 90.f - FirstPersonCamera->GetUpVector() * 10.f - FirstPersonCamera->GetRightVector() * 12.f;
		Effects->Play(EGPEffect::ParryRing, Ahead, GP::EPaletteColor::Azure, 48.f, 18.f);
	}
	ForearmFlashUntil = RealNow + 0.15;
	// The parry: the forearm bats the blow aside (the clip), starting with a jolt that is there even while the
	// world holds its breath, and the whole frame flinches with it.
	Perform(true, HandParry);
	LeftYaw.Kick(-420.0);
	LastImpulseFrame = GFrameCounter;
	LeftPitch.Kick(120.0);
	if (bCameraKick)
	{
		CamYaw.Kick(-40.0);
	}
	FovPunch = bCameraKick ? PlayerFovPunchDegrees : 0.f;
	StartHitStop(Tuning->HitStop);

	// Stagger the attacker now so it cannot attack before the counter lands; every standard Shadow
	// within 8 m flinches (the thunderclap cancels wind-ups that have not fired).
	if (AGPShadow* Shadow = Cast<AGPShadow>(Attacker))
	{
		Shadow->Stagger(Tuning->StaggerTarget);
	}
	TArray<AGPShadow*> Near;
	for (TActorIterator<AGPShadow> It(GetWorld()); It; ++It)
	{
		if (It->IsAlive() && FVector::Dist(It->GetActorLocation(), GetActorLocation()) <= Tuning->StaggerPulseRadius)
		{
			if (*It != Attacker)
			{
				It->Flinch(Tuning->StaggerPulseDuration);
			}
			Near.Add(*It);
		}
	}
	if (bRageParry)
	{
		// The Rage parry: a Hand Cannon shot at every Shadow within 8 m in sight (up to 8), on top
		// of the normal counter, and a hop out of danger, untouchable (section 10).
		LastRageParry = Now;
		int32 Shots = 0;
		for (AGPShadow* Shadow : Near)
		{
			if (Shots >= Tuning->RageParryTargets || Shadow == Attacker)
			{
				continue;
			}
			FHitResult Hit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(GPRageParry), false, this);
			Params.AddIgnoredActor(Shadow);
			if (!GetWorld()->LineTraceSingleByChannel(Hit, Weapon->GetChestPoint(), Shadow->GetActorLocation(), ECC_Visibility, Params))
			{
				Weapon->FireCannonAt(Shadow);
				++Shots;
			}
		}
		FVector Direction = GetLastMovementInputVector().GetSafeNormal2D();
		const float Up = Direction.IsNearlyZero() ? 900.f : 520.f; // no input: straight up
		LaunchCharacter(Direction * 900.f + FVector(0, 0, Up), true, true);
		UntouchableUntil = Now + Tuning->RageUntouchable;
	}
}

void AGPCharacter::OnCounterDue(AActor* Target)
{
	Weapon->FireCannonAt(Target);
}

void AGPCharacter::OnCannonShot(const FGPShotResult& Result)
{
	LastShotTime = GetWorld()->GetTimeSeconds();
	UGPAudio::Play2D(this, EGPSound::Cannon);
	// The Hand Cannon is the big one: the whole arm is thrown up and back (the clip), it rocks the body behind
	// it, and the view kicks hard. The springs make no two the same.
	Perform(false, HandCannon);
	RecoilPitch.Kick(500.0);
	LastImpulseFrame = GFrameCounter;
	RecoilBack.Kick(-160.0);
	RecoilYaw.Kick(FMath::FRandRange(-200.0, 200.0));
	HandZ.Kick(45.0);
	PlayerLook.Jolt(7.f, 4.f);
	if (bCameraKick)
	{
		CamPitch.Kick(280.0);
		CamYaw.Kick(FMath::FRandRange(-30.0, 30.0));
	}
	Rumble(0.7f, 0.12f, true, true);
	ShotEffects(Result, true, false);
	OnShotHit(Result, true);
	if (UGPRunSubsystem* Run = PlayerRun(this))
	{
		Run->Stats.Counters++;
		Run->Stats.CounterKills += Result.bKilled ? 1 : 0;
	}
}

void AGPCharacter::OnRageShot(const FGPShotResult& Result)
{
	LastShotTime = GetWorld()->GetTimeSeconds();
	UGPAudio::Play2D(this, EGPSound::Cannon, 1.1f, 0.7f);
	// Two Hand Cannons, alternating: each hand kicks in turn.
	Perform(Weapon->LastShotLeft(), HandRageShot);
	PlayerLook.Jolt(4.f, Weapon->LastShotLeft() ? -3.f : 3.f);
	LastImpulseFrame = GFrameCounter;
	if (Weapon->LastShotLeft())
	{
		LeftPitch.Kick(350.0);
		LeftBack.Kick(-120.0);
		LeftYaw.Kick(FMath::FRandRange(-150.0, 150.0));
		LeftCharge = 2.f;
	}
	else
	{
		RecoilPitch.Kick(350.0);
		RecoilBack.Kick(-120.0);
		RecoilYaw.Kick(FMath::FRandRange(-150.0, 150.0));
		RightCharge = 2.f;
	}
	if (bCameraKick)
	{
		CamPitch.Kick(125.0);
		CamYaw.Kick(Weapon->LastShotLeft() ? -25.0 : 25.0);
	}
	Rumble(0.5f, 0.08f, true, false);
	ShotEffects(Result, true, Weapon->LastShotLeft());
	OnShotHit(Result, true);
}

void AGPCharacter::OnFingerShot(const FGPShotResult& Result)
{
	LastShotTime = GetWorld()->GetTimeSeconds();
	UGPAudio::Play2D(this, EGPSound::FingerShot, FMath::FRandRange(0.94f, 1.06f), 0.8f);
	Perform(false, HandShoot);
	// The Finger Gun's kick: the clip drives the forearm back and up; on top of it a little of each shot is
	// its own, with a sideways flick, so no two look the same, and the view nudges up half a degree.
	// Shot after shot it climbs a little harder, until the trigger rests.
	const double Climb = ShotStreak.Shot(GetWorld()->GetTimeSeconds());
	RecoilPitch.Kick(260.0 * Climb * FMath::FRandRange(0.9f, 1.1f));
	RecoilBack.Kick(-80.0 * Climb);
	LastImpulseFrame = GFrameCounter;
	RecoilYaw.Kick(FMath::FRandRange(-150.0, 150.0));
	if (bCameraKick)
	{
		CamPitch.Kick(57.0 * Climb);
		CamYaw.Kick(FMath::FRandRange(-12.0, 12.0));
	}
	Rumble(0.25f, 0.05f, true, false); // the large motors, so the parry pulse (small motors) feels different
	ShotEffects(Result, false, false);
	OnShotHit(Result, false);
	if (UGPRunSubsystem* Run = PlayerRun(this))
	{
		Run->Stats.Shots++;
		Run->Stats.ShotHits += Result.bHit ? 1 : 0;
	}
	if (Result.bHit)
	{
		if (UGPDirectorSubsystem* Director = PlayerDirector(this))
		{
			Director->NoteFingerHit();
		}
	}
}

void AGPCharacter::OnDryFire()
{
	// The thumb falls on nothing: a click, a small twitch and no kick, so an empty gun never feels like a
	// lost press. The HUD says why (AGPHUD::DrawGameHud).
	LastDryRealTime = FPlatformTime::Seconds();
	UGPAudio::Play2D(this, EGPSound::DryFire, FMath::FRandRange(0.95f, 1.05f));
	Perform(false, HandDry);
	LastImpulseFrame = GFrameCounter;
}

FVector AGPCharacter::Fingertip(bool bLeft) const
{
	// The end of the index finger as it is posed now: the last joint, and as far again past it as the
	// fingertip reaches. (A fixed point in front of the camera before; it was below the real hand.)
	const USkeletalMeshComponent* Hand = bLeft ? LeftForearm : RightHand;
	const FVector Joint = Hand->GetBoneLocation(bLeft ? TEXT("index_03_l") : TEXT("index_03_r"));
	const FVector Before = Hand->GetBoneLocation(bLeft ? TEXT("index_02_l") : TEXT("index_02_r"));
	return Joint + (Joint - Before).GetSafeNormal() * 4.5f;
}

TConstArrayView<const TCHAR*> AGPCharacter::GetHandClipNames()
{
	return HandClipNames;
}

void AGPCharacter::SetOffstage(bool bInOffstage)
{
	bOffstage = bInOffstage;
	PlayerLook.ShadeFloor(bOffstage ? 0.f : 1.f);
	PlayerLook.Body->SetCastHiddenShadow(!bOffstage);
	// The first-person arms belong to the first-person view alone.
	LeftForearm->SetHiddenInGame(bOffstage);
	RightHand->SetHiddenInGame(bOffstage);
	Trunk->SetHiddenInGame(bOffstage);
}

void AGPCharacter::ShotEffects(const FGPShotResult& Shot, bool bCannon, bool bLeft)
{
	// What the shot did was decided against the plain blocks everything collides with; what it marks is
	// the stone you see: the back of a niche, a rib overhead, the moulding in front of the wall.
	FGPShotResult Result = Shot;
	if (!Result.bHit && !Result.bGuarded)
	{
		const FVector From = Weapon->GetChestPoint();
		FHitResult Seen;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(GPShotMark), true, this);
		if (GetWorld()->LineTraceSingleByChannel(Seen, From, Result.End + (Result.End - From).GetSafeNormal() * 160.f, GPCollision::Stone, Query))
		{
			Result.End = Seen.ImpactPoint;
			Result.Normal = Seen.ImpactNormal;
			Result.bSurface = true;
		}
	}
	UGPEffectsSubsystem* Effects = GetWorld()->GetSubsystem<UGPEffectsSubsystem>();
	if (!Effects)
	{
		return;
	}
	const UGPProfile* Profile = GetGameInstance() ? GetGameInstance()->GetSubsystem<UGPProfile>() : nullptr;
	const float Flash = Profile && Profile->Settings.bReducedFlashes ? 0.6f : 1.f;
	// A muzzle star at the fingertip: chalk, three or four quick frames.
	const FVector Muzzle = Fingertip(bLeft);
	// The cards sit half a metre from the eye, so they are drawn small.
	const float Star = bCannon ? 13.f : 8.f;
	Effects->PlayOn(EGPEffect::MuzzleStar, bLeft ? LeftForearm : RightHand, bLeft ? TEXT("index_03_l") : TEXT("index_03_r"), Muzzle,
		GP::EPaletteColor::Chalk, Star * Flash, 40.f, bCannon ? 4 : 3);
	// The shot itself: a dash of chalk from the fingertip to wherever it landed.
	Effects->Tracer(Muzzle, Result.End, bCannon ? 1.6f : 0.7f);
	// A miss marks the wall: a blot that stays a while, a chip flying off it and a dry tick, so every
	// shot does something to the room.
	if (Result.bSurface)
	{
		Effects->Mark(Result.End, Result.Normal, bCannon ? 46.f : 22.f);
		Effects->Play(EGPEffect::InkSplash, Result.End + Result.Normal * 6.f, GP::EPaletteColor::Ink, bCannon ? 60.f : 26.f, 40.f);
		UGPAudio::PlayAt(this, EGPSound::Chip, Result.End, bCannon ? 0.75f : FMath::FRandRange(0.9f, 1.1f), bCannon ? 0.7f : 0.5f);
	}
	// It died on the Boss's guard: a chalk spark and a dead clack where it struck, and no hit marker.
	if (Result.bGuarded)
	{
		Effects->Play(EGPEffect::Spark, Result.End + Result.Normal * 8.f, GP::EPaletteColor::Chalk, 46.f * Flash, 30.f);
		UGPAudio::PlayAt(this, EGPSound::Guarded, Result.End);
	}
	// Ink where the shot lands on a Shadow.
	if (Result.bHit)
	{
		Effects->Play(EGPEffect::InkSplash, Result.End, GP::EPaletteColor::Ink, bCannon ? 120.f : 55.f, 24.f);
	}
}

void AGPCharacter::OnShotHit(const FGPShotResult& Result, bool bCannon)
{
	if (!Result.bHit)
	{
		return;
	}
	// The confirmation: a marker on the crosshair and a meaty thwack, a deeper crunch on a kill.
	LastHitRealTime = FPlatformTime::Seconds();
	bLastHitKill = Result.bKilled;
	bLastHitHead = Result.bHeadshot;
	if (Result.bKilled)
	{
		UGPAudio::Play2D(this, EGPSound::Kill, FMath::FRandRange(0.95f, 1.05f), 0.9f);
		// A kill with the Finger Gun freezes the world for a heartbeat (the Hand Cannon has its own
		// pause from the parry).
		if (!bCannon)
		{
			StartHitStop(0.035f);
		}
	}
	else
	{
		UGPAudio::Play2D(this, EGPSound::Hit, Result.bHeadshot ? 1.25f : FMath::FRandRange(0.95f, 1.05f), 0.8f);
	}
}

void AGPCharacter::OnShadowKilled(AGPShadow* Shadow)
{
	if (!Shadow || !IsAlive())
	{
		return;
	}
	// Low on health: hunt the Red Eyes. Low on ammo: chase the Green Eyes. Low on both: the Boss.
	switch (Shadow->GetKind())
	{
	case EGPShadowKind::RedEye:
		Health->Heal(Tuning->RedHealthReward);
		break;
	case EGPShadowKind::GreenEye:
		Weapon->AddAmmo(Tuning->GreenAmmoReward);
		break;
	case EGPShadowKind::Boss:
		Health->Heal(Health->GetMax());
		Weapon->AddAmmo(Tuning->Magazine + Tuning->ReserveMax);
		break;
	}
}

void AGPCharacter::OnDied(AActor* Killer)
{
	DeathRealTime = FPlatformTime::Seconds();
	Defend->ResetDefend();
	const AGPShadow* By = Cast<AGPShadow>(Killer);
	DeathLesson = By ? By->GetLesson() : TEXT("");
	GetCharacterMovement()->StopMovementImmediately();
	if (bRageOn)
	{
		bRageOn = false;
		Weapon->SetRage(false);
	}
	UGameplayStatics::SetGlobalTimeDilation(this, BaseDilation());
	if (UGPRunSubsystem* Run = PlayerRun(this))
	{
		Run->OnPlayerDied(Killer);
	}
}

void AGPCharacter::ResetForRetry(const FTransform& Start)
{
	SetActorLocationAndRotation(Start.GetLocation(), Start.GetRotation(), false, nullptr, ETeleportType::ResetPhysics);
	if (AController* PlayerController = GetController())
	{
		PlayerController->SetControlRotation(Start.Rotator());
	}
	GetCharacterMovement()->StopMovementImmediately();
	Health->Reset(Tuning->PlayerHealth, Tuning->MercyTime);
	Weapon->ResetAmmo(Tuning->StartMagazine, Tuning->StartReserve);
	Weapon->SetRage(false);
	Defend->ResetDefend();
	bRageOn = false;
	DeathRealTime = -1.0;
	RetryHeldSince = -1.0;
	LeftHand = RightHandAct = FHandAct();
	Perform(true, HandDraw);
	Perform(false, HandDraw);
	PlayerLook.Momentum.Reset();
	PlayerLook.Feet = GP::Body::FFootPlant();
	for (FHurt& Hurt : Hurts)
	{
		Hurt = FHurt();
	}
	LastDryRealTime = -1e9;
	RageWiden = 0.f;
	ParryChain = 0;
	UntouchableUntil = -1.0;
	BotHandledContact = -1.0;
	BotHandledProjectiles.Reset();
	HitStopEndReal = 0.0;
	RageSlowEndReal = 0.0;
	LastImpulseFrame = GFrameCounter; // a cut, for the motion check
	DeathLesson.Reset();
	UGameplayStatics::SetGlobalTimeDilation(this, BaseDilation());
}

void AGPCharacter::RefillForWaveOne()
{
	Health->Reset(Tuning->PlayerHealth, Tuning->MercyTime);
	Weapon->ResetAmmo(Tuning->StartMagazine, Tuning->StartReserve);
}

void AGPCharacter::StartHitStop(float Seconds)
{
	if (!bHitStopOn || Seconds <= 0.f)
	{
		return;
	}
	// Hit-stop freezes game time for real seconds; everything timed in game time waits too.
	HitStopEndReal = FMath::Max(HitStopEndReal, FPlatformTime::Seconds() + Seconds);
	UGameplayStatics::SetGlobalTimeDilation(this, 0.0001f);
}

// ---- Per frame ----

void AGPCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const double Now = GetWorld()->GetTimeSeconds();
	const double RealNow = FPlatformTime::Seconds();

	if (HitStopEndReal > 0.0 && RealNow >= HitStopEndReal)
	{
		HitStopEndReal = 0.0;
		LastImpulseFrame = GFrameCounter; // everything frozen moves off again at once: meant, for the motion check
		UGameplayStatics::SetGlobalTimeDilation(this, RageSlowEndReal > RealNow ? 0.3f * BaseDilation() : BaseDilation());
	}
	if (RetryHeldSince >= 0.0 && RealNow - RetryHeldSince >= PlayerRetryHold)
	{
		RetryHeldSince = -1.0;
		if (UGPRunSubsystem* Run = PlayerRun(this); Run && Run->GetPhase() != EGPRunPhase::Idle)
		{
			Run->Retry();
		}
	}
	if (const UGPDirectorSubsystem* Director = PlayerDirector(this))
	{
		Health->SetFloor(Director->IsOnboarding() ? 1 : 0); // no dying while learning
	}

	UpdateRage(Now, RealNow);
	UpdateWarnings();
	if (bEffectsDemo && Now - LastEffectsDemo > 0.8)
	{
		LastEffectsDemo = Now;
		if (UGPEffectsSubsystem* Effects = GetWorld()->GetSubsystem<UGPEffectsSubsystem>())
		{
			const FVector Eye = FirstPersonCamera->GetComponentLocation();
			const FVector Ahead = Eye + FirstPersonCamera->GetForwardVector() * 400.f;
			const FVector Right = FirstPersonCamera->GetRightVector();
			Effects->Play(EGPEffect::InkSplash, Ahead - Right * 240.f, GP::EPaletteColor::Ink, 140.f);
			Effects->Play(EGPEffect::MuzzleStar, Ahead - Right * 80.f, GP::EPaletteColor::Chalk, 140.f);
			Effects->Play(EGPEffect::ParryRing, Ahead + Right * 80.f, GP::EPaletteColor::Azure, 140.f);
			Effects->Streak(Ahead + Right * 240.f + FVector(0, 0, 80), GP::EPaletteColor::Emerald, 0.f);
		}
	}
	if (bNoseToWall && Now > 0.5)
	{
		bNoseToWall = false;
		float Yaw = 0.f;
		FParse::Value(FCommandLine::Get(), TEXT("-GPNoseToWall="), Yaw);
		const FVector From = GetActorLocation(), Way = FRotator(0.f, Yaw, 0.f).Vector();
		FHitResult Wall;
		if (GetWorld()->LineTraceSingleByObjectType(Wall, From, From + Way * 10000.f, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(GPNoseToWall), false, this)))
		{
			SetActorLocation(Wall.ImpactPoint + Wall.ImpactNormal * 41.f);
			if (AController* Turned = GetController())
			{
				Turned->SetControlRotation((-Wall.ImpactNormal).Rotation());
			}
		}
	}
	const bool bBlocking = Defend->IsBlocking();
	Weapon->SetBlocked(bBlocking);
	const float Speed = bRageOn ? Tuning->RageSpeed : Tuning->RunSpeed;
	GetCharacterMovement()->MaxWalkSpeed = Speed * (bBlocking ? Tuning->BlockSpeed : 1.f);

	if (IsAlive())
	{
		UpdateBounce(Now);
		if (BotMode != 0)
		{
			UpdateBot(Now);
		}
	}
	else if (BotMode != 0 && DeathRealTime >= 0.0 && RealNow - DeathRealTime >= 1.5 && !FParse::Param(FCommandLine::Get(), TEXT("GPNoRetry")))
	{
		OnFire(); // the bot retries from the results screen with a fire press, as a player would
	}
	UpdateAimAssist(PlayerRealDelta());
	UpdateAimCover();
	UpdateFooting(DeltaTime);
	UpdateHands(RealNow, DeltaTime);
	UpdateBody(Now, DeltaTime);
}

void AGPCharacter::UpdateBody(double Now, float DeltaTime)
{
	// The body under the eyes, and the shadow it casts. On the move its legs carry it whatever the arms are at.
	// Standing, most urgent first: a hit, the parry snap, Defend, the reload, a shot.
	const FVector Velocity = GetVelocity();
	const float Speed = Velocity.Size2D();
	const bool bGrounded = GetCharacterMovement()->IsMovingOnGround();
	const FVector Local = GetActorTransform().InverseTransformVectorNoScale(Velocity);
	if (!IsAlive())
	{
		PlayerLook.Play(EGPClip::DeathFold, false);
	}
	else if (!bGrounded)
	{
		PlayerLook.Play(EGPClip::Bounce, false);
	}
	else if (Speed > 60.f)
	{
		PlayerLook.PlayTravel(Local, false, PlayerTrunkSize);
		if (UGPShadowAnimInstance* Anim = Cast<UGPShadowAnimInstance>(PlayerLook.Body->GetAnimInstance()))
		{
			Anim->SyncTravel(StridePhase()); // the feet land with the step you hear
		}
	}
	else if (Now - LastHurtTime < 0.3)
	{
		PlayerLook.Play(EGPClip::Hurt, false);
	}
	else if (Now - LastParryTime < 0.3)
	{
		PlayerLook.Play(EGPClip::Parry, false);
	}
	else if (Defend->GetState() != EGPDefendState::Idle)
	{
		PlayerLook.Play(EGPClip::Defend, false);
	}
	else if (Weapon->IsReloading())
	{
		PlayerLook.Play(EGPClip::Reload, false, PlayerLook.GetLength(EGPClip::Reload) / FMath::Max(0.1f, Tuning->ReloadTime));
	}
	else if (Now - LastShotTime < 0.35)
	{
		PlayerLook.Play(EGPClip::Point, false);
	}
	else if (Now - LastLandTime < 0.35)
	{
		PlayerLook.Play(EGPClip::Land, false);
	}
	else
	{
		PlayerLook.Play(EGPClip::Idle, true);
	}
	PlayerLook.Carry(Local, static_cast<float>(GetActorRotation().Yaw), bGrounded && IsAlive(), DeltaTime, 1.f);
	PlayerLook.SetPose(0.f, 0.f, 0.f, DeltaTime);
	PlayerLook.ShadeFloor(bOffstage ? 0.f : 1.f);
	// The eyes carry the body, not the feet: whichever way it leans, its neck stays under the head and the legs
	// swing out behind, or the chest would fall into view at every start.
	const FTransform Stands = PlayerLook.Body->GetRelativeTransform();
	const FVector Neck = Stands.TransformPosition(PlayerLook.Body->GetSocketTransform(TEXT("neck_01"), RTS_Component).GetLocation() * PlayerTrunkSize);
	Trunk->SetRelativeLocation(Stands.InverseTransformVector(FVector(-PlayerTrunkBack - Neck.X, -Neck.Y, 0.0)));
	Trunk->SetVisibility(IsAlive() && !bHideHands);
	Trunk->SetCustomPrimitiveDataFloat(0, bRageOn ? 0.5f : 0.f); // M_ShadowSkin: Charge
}

double AGPCharacter::StridePhase() const
{
	// A step lands every half turn of the stride; in the clips the left foot lands at a quarter of the loop.
	return Stride.Phase / (2.0 * PI) + 0.25;
}

void AGPCharacter::UpdateRage(double Now, double RealNow)
{
	if (RageSlowEndReal > 0.0 && RealNow >= RageSlowEndReal)
	{
		RageSlowEndReal = 0.0;
		if (HitStopEndReal <= 0.0)
		{
			UGameplayStatics::SetGlobalTimeDilation(this, BaseDilation());
		}
	}
	const UGPRunSubsystem* Run = PlayerRun(this);
	if (bRageOn && (!Run || !Run->IsRage()))
	{
		bRageOn = false;
		Weapon->SetRage(false);
		UGPAudio::Play2D(this, EGPSound::RageOff);
	}
}

void AGPCharacter::UpdateWarnings()
{
	// Each warning sounds once as its condition starts, and re-arms with some margin so it never
	// chatters at the edge.
	const int32 Ammo = Weapon->GetMagazine() + Weapon->GetReserve();
	if (!bWarnedAmmo && Ammo <= 6)
	{
		bWarnedAmmo = true;
		UGPAudio::Play2D(this, EGPSound::LowAmmo, 1.f, 0.8f);
	}
	bWarnedAmmo &= Ammo <= 10;
	const float HealthFraction = Health->GetMax() > 0 ? static_cast<float>(Health->GetCurrent()) / Health->GetMax() : 1.f;
	if (!bWarnedHealth && IsAlive() && HealthFraction <= 0.3f)
	{
		bWarnedHealth = true;
		UGPAudio::Play2D(this, EGPSound::LowHealth, 1.f, 0.9f);
	}
	bWarnedHealth &= HealthFraction <= 0.45f;
	const UGPRunSubsystem* Run = PlayerRun(this);
	const bool bRageReady = Run && !Run->IsRage() && Run->GetScore().GetMeterFraction() >= 1.0;
	if (bRageReady && !bWarnedRage)
	{
		UGPAudio::Play2D(this, EGPSound::RageReady, 1.f, 0.8f);
	}
	bWarnedRage = bRageReady;
}

void AGPCharacter::UpdateBounce(double Now)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const bool bGrounded = Move->IsMovingOnGround();
	if (bGrounded && Now - LastBounceTime > 0.1)
	{
		LastGroundedTime = Now;
		bBouncedSinceGround = false;
	}
	const bool bBuffered = Now - LastBouncePressTime <= Tuning->JumpBuffer;
	const bool bCanBounce = !bBouncedSinceGround && (bGrounded || Now - LastGroundedTime <= Tuning->CoyoteTime);
	if (bBuffered && bCanBounce)
	{
		LaunchCharacter(FVector(0.f, 0.f, Tuning->BounceVelocity), false, true);
		LastBouncePressTime = -1e9;
		LastBounceTime = Now;
		bBouncedSinceGround = true;
		UGPAudio::Play2D(this, EGPSound::Bounce, 1.f, 0.6f);
		// The push off the ground: the arms drop and come back as the body rises.
		HandZ.Kick(-45.0);
		Perform(true, HandLeap);
		Perform(false, HandLeap);
		LastImpulseFrame = GFrameCounter;
		if (bCameraKick)
		{
			CamZ.Kick(-25.0);
		}
	}
	if (Move->IsFalling())
	{
		const float Vz = GetVelocity().Z;
		Move->GravityScale = Vz > Tuning->BounceTopBand ? Tuning->GravityRising
			: Vz < -Tuning->BounceTopBand ? Tuning->GravityFalling : Tuning->GravityTop;
	}
	else
	{
		Move->GravityScale = Tuning->GravityFalling;
	}
}

double AGPCharacter::WallAhead() const
{
	// Walls only: a Shadow in your face is exactly when the gun must stay up.
	FHitResult Hit;
	const FVector Eye = GetActorLocation() + FVector(0.f, 0.f, EyeHeight);
	const FVector Reach = GetControlRotation().Vector() * 100.f;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(GPWallAhead), false, this);
	return GetWorld()->LineTraceSingleByObjectType(Hit, Eye, Eye + Reach, FCollisionObjectQueryParams(ECC_WorldStatic), Params)
		? GP::Feel::WallTuck(Hit.Distance) : 0.0;
}

void AGPCharacter::UpdateAimCover()
{
	// The crosshair shows when a shot would hit cover (section 13): the camera's aim point is not
	// reachable from the chest.
	const UCameraComponent* Camera = FirstPersonCamera.Get();
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(GPAimCover), false, this);
	const FVector Start = Camera->GetComponentLocation();
	const FVector End = Start + Camera->GetForwardVector() * 10000.f;
	const FVector Aim = GetWorld()->LineTraceSingleByChannel(Hit, Start, End, GPCollision::PlayerShot, Params) ? Hit.ImpactPoint : End;
	FHitResult Block;
	bAimBlocked = GetWorld()->LineTraceSingleByChannel(Block, Weapon->GetChestPoint(), Aim, GPCollision::PlayerShot, Params)
		&& FVector::DistSquared(Block.ImpactPoint, Aim) > FMath::Square(30.f);
}

void AGPCharacter::UpdateFooting(float DeltaTime)
{
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	const bool bFalling = Move->IsFalling();
	if (bFalling)
	{
		FallSpeed = FMath::Max(FallSpeed, static_cast<float>(-GetVelocity().Z));
	}
	else if (bWasFalling && IsAlive())
	{
		// Touchdown: the harder the fall, the deeper the arms and the view dip, and the louder the
		// feet. A step off a ledge barely shows; a full bounce sinks about 3 cm and recovers.
		const double Weight = GP::Feel::LandingWeight(FallSpeed);
		if (Weight > 0.0)
		{
			HandZ.Kick(-60.0 * Weight);
			if (Weight > 0.35)
			{
				Perform(true, HandLand);
				Perform(false, HandLand);
			}
			LastLandTime = GetWorld()->GetTimeSeconds();
			PlayerLook.Give(static_cast<float>(14.0 * Weight));
			LastImpulseFrame = GFrameCounter;
			SwayPitch.Kick(-60.0 * Weight);
			if (bCameraKick)
			{
				CamZ.Kick(-95.0 * Weight);
				CamPitch.Kick(-40.0 * Weight);
			}
			UGPAudio::Play2D(this, EGPSound::Land, FMath::FRandRange(0.92f, 1.05f), FMath::Clamp(0.35f + 0.4f * static_cast<float>(Weight), 0.f, 0.9f));
		}
	}
	if (!bFalling)
	{
		FallSpeed = 0.f;
	}
	bWasFalling = bFalling;

	// Footsteps in game time, so they stop with the world in hit-stop. About 3 steps a second at
	// full speed, a little longer stride in Rage.
	const float Speed = GetVelocity().Size2D();
	const double StepLength = bRageOn ? 340.0 : 300.0;
	if (Stride.Step(Speed, Move->IsMovingOnGround() && IsAlive(), DeltaTime, StepLength, Tuning ? Tuning->RunSpeed : 950.0))
	{
		UGPAudio::Play2D(this, EGPSound::Step, FMath::FRandRange(0.88f, 1.1f), 0.22f + 0.18f * static_cast<float>(Stride.Amount));
	}
}

void AGPCharacter::UpdateHands(double RealNow, float DeltaTime)
{
	// Real seconds: the arms keep reacting through hit-stop and slow motion, which is what makes a
	// frozen frame feel like an impact rather than a stall.
	const float RealDt = PlayerRealDelta();
	FeelClock += RealDt;
	const EGPDefendState State = Defend->GetState();
	const bool bRaised = State == EGPDefendState::ParryWindow || State == EGPDefendState::Block;

	// ---- What the body is doing ----
	// The look: how fast the view turns, degrees a second.
	const FRotator Control = GetControlRotation();
	FRotator LookRate = FRotator::ZeroRotator;
	if (bHaveControlRotation && RealDt > 0.f)
	{
		LookRate = (Control - LastControlRotation).GetNormalized() * (1.f / RealDt);
	}
	LastControlRotation = Control;
	bHaveControlRotation = true;
	// The move, in the body's frame, as a fraction of the run speed.
	const float Top = Tuning ? Tuning->RunSpeed : 950.f;
	const FVector Velocity = GetVelocity();
	const float Forward = FVector::DotProduct(Velocity, GetActorForwardVector()) / Top;
	const float Right = FVector::DotProduct(Velocity, GetActorRightVector()) / Top;
	const bool bGrounded = GetCharacterMovement()->IsMovingOnGround();
	const float Rest = 1.f - static_cast<float>(Stride.Amount); // standing still: the breath shows

	// ---- Springs toward their targets ----
	// Sway: the arms trail the look a little and catch up, and lean into a strafe.
	const double Lag = 0.008;
	SwayYaw.Step(FMath::Clamp(-LookRate.Yaw * Lag, -5.0, 5.0), RealDt, 5.0, 0.55);
	// In the air the hands tip with the body: down on the way up, up on the way down.
	const double AirTip = bGrounded ? 0.0 : FMath::Clamp(-Velocity.Z * 0.004, -3.0, 3.0);
	SwayPitch.Step(FMath::Clamp(-LookRate.Pitch * Lag, -4.0, 4.0) + AirTip, RealDt, 5.0, 0.55);
	SwayRoll.Step(Right * 5.0, RealDt, 4.0, 0.7);
	// Offsets: pulled back running forward, trailing a strafe, lagging the bounce in the air.
	const double AirLag = bGrounded ? 0.0 : FMath::Clamp(-Velocity.Z * 0.004, -3.0, 2.5);
	// Setting off leaves the hands behind; a stop throws them forward.
	HandX.Step(-1.0 * Forward - 0.35 * PlayerLook.Momentum.Lean[0].Value, RealDt, 5.0, 0.5);
	HandY.Step(-0.9 * Right + FMath::Clamp(-LookRate.Yaw * 0.004, -1.5, 1.5), RealDt, 6.0, 0.6);
	HandZ.Step(AirLag, RealDt, 6.0, 0.5);
	// Defend: the forearm rises in about 60 ms with a hint of overshoot, so a parry still reads
	// instantly but the arm has weight.
	DefendRaise.Step(bRaised ? 1.0 : 0.0, RealDt, 9.0, 0.7);
	Tuck.Step(WallAhead(), RealDt, 4.0, 1.0);
	// Kicks settle back to rest: quick and springy for the hands, quicker for the view.
	RecoilPitch.Step(0.0, RealDt, 9.0, 0.45);
	RecoilYaw.Step(0.0, RealDt, 9.0, 0.5);
	RecoilBack.Step(0.0, RealDt, 10.0, 0.5);
	LeftPitch.Step(0.0, RealDt, 9.0, 0.45);
	LeftYaw.Step(0.0, RealDt, 8.0, 0.5);
	LeftBack.Step(0.0, RealDt, 10.0, 0.5);
	CamPitch.Step(0.0, RealDt, 10.0, 0.6);
	CamYaw.Step(0.0, RealDt, 10.0, 0.6);
	// The head rides on the body: it sinks as each foot lands and as the knees give, dips into a start and
	// rides back against a stop.
	const GP::Body::FMomentum& Momentum = PlayerLook.Momentum;
	const double CamBob = bCameraKick ? 1.5 * Stride.Dip() - 0.3 * Momentum.Drop() : 0.0;
	const double CamLean = bCameraKick ? Right * 0.9 + 0.4 * Stride.Sway() + 0.06 * Momentum.Lean[1].Value : 0.0;
	CamZ.Step(CamBob, RealDt, 6.0, 0.55);
	CamRoll.Step(CamLean, RealDt, 5.0, 0.7);
	// Dead: the knees go and the view sinks to the floor and tips over.
	const double Fallen = !IsAlive() && bCameraKick && DeathRealTime >= 0.0 ? FMath::Clamp((RealNow - DeathRealTime) / PlayerDeathFall, 0.0, 1.0) : 0.0;
	const double Down = Fallen * Fallen * (3.0 - 2.0 * Fallen);

	// ---- The view ----
	// Visual only: the aim (the camera component's own rotation) is untouched, so every shot
	// still goes where the crosshair was. The arms ride with the kicked view.
	const FTransform CamOffset(FRotator(CamPitch.Value - (bCameraKick ? 0.09 * Momentum.Lean[0].Value : 0.0) - 6.0 * Down, CamYaw.Value, CamRoll.Value + 16.0 * Down), FVector(0.0, 0.7 * (bCameraKick ? Stride.Sway() : 0.0), CamZ.Value - 95.0 * Down));
	FirstPersonCamera->ClearAdditiveOffset();
	if (bCameraKick)
	{
		FirstPersonCamera->AddAdditiveOffset(CamOffset, 0.f);
	}

	// ---- The arms ----
	// Shared motion for both arms: sway, offsets, the step bob (a figure eight), the breath.
	const double Breath = FMath::Sin(FeelClock * 2.0 * PI / 3.4);
	const FVector Shared(HandX.Value,
		HandY.Value + 0.5 * Stride.Sway(),
		HandZ.Value + 0.6 * Stride.Dip() + 0.2 * Breath * Rest);
	const FRotator SharedTurn(SwayPitch.Value + 0.4 * Stride.Dip() + 0.2 * Breath * Rest, SwayYaw.Value, SwayRoll.Value);
	const FTransform Hands(SharedTurn, Shared);
	HandsRoot->SetRelativeTransform(bCameraKick ? Hands * CamOffset : Hands);

	// The arms stand under the camera as a body does, and the clips move them from the shoulder down
	// (Tools/blender/shadow_hands.py). Here they only take what cannot be known beforehand: the kick that differs
	// from shot to shot, and the wall in front of the nose, where both hands draw back and sink rather than reach
	// into the stone. Defend goes up all the same.
	const float Raise = FMath::Clamp(static_cast<float>(DefendRaise.Value), 0.f, 1.f);
	const double Back = FMath::Clamp(Tuck.Value, 0.0, 1.0);
	const auto Place = [](USkeletalMeshComponent* Arm, const FVector& Joint, double Side, double Pitch, double Yaw, double Pull, double Tucked)
	{
		// Each arm turns about its shoulder joint. The mesh faces +Y, the camera +X.
		const FQuat Turn = FRotator(Pitch + PlayerTuckPitch * Tucked, Yaw, 0.0).Quaternion() * FRotator(0.f, -90.f, 0.f).Quaternion();
		const FVector At(PlayerShoulder.X + Pull - PlayerTuckBack * Tucked, PlayerShoulder.Y * Side, PlayerShoulder.Z - PlayerTuckDown * Tucked);
		Arm->SetRelativeTransform(FTransform(-Joint) * FTransform(Turn, At, FVector(PlayerArmSize)));
	};
	Place(LeftForearm, LeftShoulder, -1.0, LeftPitch.Value, LeftYaw.Value, LeftBack.Value, Back * (1.0 - Raise));
	Place(RightHand, RightShoulder, 1.0, RecoilPitch.Value, RecoilYaw.Value, RecoilBack.Value, Back);
	UpdateHandClips();

	// The parry lights the forearm from inside, azure; in Rage both arms burn, brighter for a moment with
	// each shot. It comes at once and dies away over about a tenth of a second.
	const bool bFlash = RealNow < ForearmFlashUntil;
	const auto Burn = [RealDt](USkeletalMeshComponent* Arm, float& Charge, float Wanted)
	{
		Charge = Charge < Wanted ? Wanted : FMath::FInterpTo(Charge, Wanted, RealDt, 14.f);
		Arm->SetCustomPrimitiveDataFloat(0, Charge < 0.01f ? 0.f : Charge); // M_ShadowSkin: Charge
	};
	Burn(LeftForearm, LeftCharge, bFlash ? 1.4f : bRageOn ? 1.f : 0.f);
	Burn(RightHand, RightCharge, bRageOn ? 1.f : 0.f);
	const bool bShowHands = (IsAlive() || (DeathRealTime >= 0.0 && RealNow - DeathRealTime < PlayerDeathFall)) && !bHideHands;
	LeftForearm->SetVisibility(bShowHands);
	RightHand->SetVisibility(bShowHands);

	FovPunch = FMath::Max(0.f, FovPunch - RealDt * PlayerFovPunchDegrees / 0.2f);
	RageWiden = FMath::FInterpTo(RageWiden, bRageOn && bCameraKick ? PlayerRageWidenDegrees : 0.f, RealDt, 5.f);
	// Hor+ (section 13): the setting is the FOV at 16:9; ultrawide screens see more at the sides.
	float Aspect = 16.f / 9.f;
	if (const UGameViewportClient* ViewportClient = GetWorld()->GetGameViewport())
	{
		FVector2D Size;
		ViewportClient->GetViewportSize(Size);
		Aspect = Size.Y > 0.f ? Size.X / Size.Y : Aspect;
	}
	const float ViewFov = static_cast<float>(GP::View::HorizontalFov(Fov + RageWiden + FovPunch, Aspect));
	FirstPersonCamera->SetFieldOfView(ViewFov);
}

const TCHAR* AGPCharacter::HandClipName(int32 Clip)
{
	return Clip >= 0 && Clip < HandClipCount ? HandClipNames[Clip] : TEXT("none");
}

void AGPCharacter::PlayHandClip(bool bLeft, int32 Clip, bool bLoop, float Rate, float StartPhase, bool bRestart)
{
	USkeletalMeshComponent* Arm = bLeft ? LeftForearm.Get() : RightHand.Get();
	int32& Current = bLeft ? LeftClip : RightClip;
	UGPShadowAnimInstance* Anim = Arm ? Cast<UGPShadowAnimInstance>(Arm->GetAnimInstance()) : nullptr;
	if (!Anim || !HandClips.IsValidIndex(Clip) || !HandClips[Clip])
	{
		return;
	}
	const bool bRun = Clip == HandRun || Clip == HandRageRun;
	if (Clip != Current || bRestart)
	{
		Anim->PlayClip(HandClips[Clip], bLoop, Rate, Current < 0 ? 0.f : HandBlend(Clip), StartPhase);
		if (bRun)
		{
			Anim->SetHeading(0.f); // a clip in step with the stride
		}
		Current = Clip;
	}
	if (bRun)
	{
		Anim->SyncTravel(StridePhase());
	}
}

void AGPCharacter::Perform(bool bLeft, int32 Clip)
{
	if (!GetWorld() || !HandClips.IsValidIndex(Clip) || !HandClips[Clip])
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	FHandAct& Act = bLeft ? LeftHand : RightHandAct;
	// A guard or a reload is not dropped for a jolt; the springs carry that.
	const bool bBusy = Defend->IsBlocking() || Defend->GetState() == EGPDefendState::ParryWindow || (!bLeft && Weapon->IsReloading());
	if ((Now < Act.Until && HandRank(Clip) < HandRank(Act.Clip)) || (bBusy && HandRank(Clip) <= HandRank(HandHurt)))
	{
		return;
	}
	Act.Clip = Clip;
	Act.Until = Now + HandClips[Clip]->GetPlayLength();
	PlayHandClip(bLeft, Clip, false, 1.f, 0.f, true);
}

void AGPCharacter::UpdateHandClips()
{
	if (!GetWorld())
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	const EGPDefendState State = Defend ? Defend->GetState() : EGPDefendState::Idle;
	const bool bRaised = State == EGPDefendState::ParryWindow || State == EGPDefendState::Block;
	const bool bAir = GetCharacterMovement()->IsFalling() && Now - LastGroundedTime > 0.12;
	// Swinging with the stride from a fair pace; a little slower to let go of it, so a pace between does not flicker.
	bHandsRun = Stride.Amount > (bHandsRun ? PlayerHandsRun - 0.12 : PlayerHandsRun) && !bAir;
	for (const bool bLeft : {true, false})
	{
		const FHandAct& Act = bLeft ? LeftHand : RightHandAct;
		if (!IsAlive())
		{
			PlayHandClip(bLeft, HandDeath, false, 1.f, 0.f, false);
		}
		else if (Now < Act.Until && (!bRaised || HandRank(Act.Clip) >= HandRank(HandShoot)))
		{
			continue; // in the middle of something
		}
		else if (bRaised)
		{
			// The left forearm goes up; the gun is drawn in (in Rage too: the body closes up).
			PlayHandClip(bLeft, HandDefend, false, 1.f, 0.f, false);
		}
		else if (!bLeft && Weapon->IsReloading())
		{
			// Timed to end with the reload; after a guard it goes on from where the reload is.
			PlayHandClip(false, HandReload, false, HandClips[HandReload] ? HandClips[HandReload]->GetPlayLength() / FMath::Max(0.1f, Tuning->ReloadTime) : 1.f, static_cast<float>(Weapon->GetReloadFraction()), false);
		}
		else if (bAir)
		{
			PlayHandClip(bLeft, HandAir, true, 1.f, 0.f, false);
		}
		else if (bHandsRun)
		{
			PlayHandClip(bLeft, bRageOn ? HandRageRun : HandRun, true, 1.f, 0.f, false);
		}
		else
		{
			PlayHandClip(bLeft, bRageOn ? HandRage : HandIdle, true, 1.f, 0.f, false);
		}
	}
}

void AGPCharacter::UpdateAimAssist(float RealDt)
{
	AssistAngle = -1.f;
	Weapon->ClearMagnet();
	APlayerController* PlayerController = Cast<APlayerController>(GetController());
	if (AimAssist <= 0.f || !bLookByStick || BotMode != 0 || !PlayerController || !CanAct())
	{
		return;
	}
	const GP::AimAssist::FParams Params;
	const UCameraComponent* Camera = FirstPersonCamera.Get();
	const FVector Eye = Camera->GetComponentLocation();
	const FVector Forward = Camera->GetForwardVector();
	float Best = static_cast<float>(FMath::Max(Params.SlowdownCone, Params.PullCone));
	FVector Point = FVector::ZeroVector;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(GPAimAssist), false, this);
	for (TActorIterator<AGPShadow> It(GetWorld()); It; ++It)
	{
		if (!It->IsAlive() || !It->IsRisen())
		{
			continue;
		}
		const FVector Target = It->GetActorLocation();
		const FVector To = Target - Eye;
		const float Distance = To.Size();
		if (Distance < 1.f || Distance > 4000.f)
		{
			continue;
		}
		const float Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Forward, To / Distance), -1.f, 1.f)));
		if (Angle >= Best)
		{
			continue;
		}
		// Only Shadows the player can see: no help through walls.
		FHitResult Hit;
		Query.ClearIgnoredSourceObjects();
		Query.AddIgnoredActor(this);
		Query.AddIgnoredActor(*It);
		if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, Target, ECC_Visibility, Query))
		{
			continue;
		}
		Best = Angle;
		Point = Target;
	}
	if (Point.IsZero())
	{
		return;
	}
	AssistAngle = Best;
	// A gentle pull toward the Shadow while moving, never while standing still.
	const float Move = GetVelocity().Size2D() / FMath::Max(1.f, GetCharacterMovement()->MaxWalkSpeed);
	const double Step = GP::AimAssist::Pull(Best, Move, AimAssist, RealDt, Params);
	if (Step > 0.0 && Best > 0.f)
	{
		const FQuat Current = PlayerController->GetControlRotation().Quaternion();
		const FQuat Wanted = (Point - Eye).Rotation().Quaternion();
		PlayerController->SetControlRotation(FQuat::Slerp(Current, Wanted, static_cast<float>(Step / Best)).Rotator());
	}
	// Airborne magnetism: a shot from the air bends to a Shadow inside the small cone.
	if (GP::AimAssist::Magnetize(Best, GetCharacterMovement()->IsFalling(), AimAssist, Params))
	{
		Weapon->SetMagnet(Point);
	}
}

void AGPCharacter::Rumble(float Intensity, float Duration, bool bLarge, bool bSmall)
{
	if (APlayerController* PlayerController = Cast<APlayerController>(GetController()); PlayerController && bVibration && BotMode == 0)
	{
		PlayerController->PlayDynamicForceFeedback(Intensity, Duration, bLarge, bSmall, bLarge, bSmall);
	}
}

void AGPCharacter::UpdateTour(double Now)
{
	// Every move, one after another: seconds, then ahead, right, turn (degrees a second), and what is pressed.
	enum EPress : int32 { Nothing, Bounce, Guard, Shoot, Reload, Hurt, Burn };
	struct FMove { double Seconds; float Ahead; float Right; float Turn; EPress Then; };
	static const FMove Moves[] = {
		{0.8, 0, 0, 0, Nothing}, {1.1, 1, 0, 0, Nothing}, {0.7, 0, 0, 0, Nothing},   // stand, run, stop
		{0.8, 0, 1, 0, Nothing}, {0.8, 0, -1, 0, Nothing}, {0.9, -1, 0, 0, Nothing}, // right, left, back
		{0.5, 0, 0, 0, Nothing}, {0.9, 0, 0, 0, Bounce}, {0.4, 0, 0, 0, Nothing},    // jump on the spot
		{1.0, 0, 0, 180, Nothing}, {0.4, 0, 0, 0, Nothing},                          // turn round
		{0.35, 1, 0, 0, Nothing}, {0.8, 1, 0, 0, Bounce}, {0.5, 0, 0, 0, Nothing},    // run and jump
		{0.6, 0, 0, 0, Guard}, {0.4, 0, 0, 0, Nothing}, {0.8, 0, 0, 0, Shoot}, {1.2, 0, 0, 0, Reload},
		{0.7, 0, 0, 0, Hurt}, {1.4, 0, 0, 0, Burn}, {0.8, 0, 0, 0, Shoot}, {0.8, 1, 0, 0, Nothing}};
	if (TourStart < 0.0)
	{
		TourStart = Now;
		TourYaw = static_cast<float>(GetControlRotation().Yaw) + 180.f;
		if (const APlayerController* Mine = Cast<APlayerController>(GetController()); Mine && Mine->GetHUD() && FParse::Param(FCommandLine::Get(), TEXT("GPNoHud")))
		{
			Mine->GetHUD()->bShowHUD = false;
		}
	}
	// Alone in the hall: whatever rises stands still, unseen.
	Health->SetInvulnerable(true);
	for (TActorIterator<AGPShadow> It(GetWorld()); It; ++It)
	{
		It->SetActorTickEnabled(false);
		It->SetActorHiddenInGame(true);
		It->SetActorEnableCollision(false);
	}
	double At = Now - TourStart;
	int32 Step = 0;
	for (; Step < UE_ARRAY_COUNT(Moves) && At >= Moves[Step].Seconds; ++Step)
	{
		At -= Moves[Step].Seconds;
	}
	const FMove Move = Step < UE_ARRAY_COUNT(Moves) ? Moves[Step] : FMove{0.0, 0.f, 0.f, 0.f, Nothing};
	if (Step != TourStep)
	{
		UE_LOG(LogGunParry, Log, TEXT("tour: move %d at %.2f"), Step, Now);
		TourStep = Step;
		Defend->Release();
		switch (Move.Then)
		{
		case Bounce: OnBouncePressed(); break;
		case Guard: Defend->Press(); break;
		case Reload: Weapon->StartReload(); break;
		case Hurt: Health->SetInvulnerable(false); ReceiveAttack(nullptr, Now, 5, GetActorLocation() + GetActorForwardVector() * 200.f); break;
		case Burn:
			OnRagePressed(); // with -GPRageAlways
			break;
		default: break;
		}
	}
	if (Move.Then == Shoot)
	{
		Weapon->PullTrigger();
	}
	const FRotator Facing(0.f, GetControlRotation().Yaw, 0.f);
	AddMovementInput(Facing.RotateVector(FVector(Move.Ahead, Move.Right, 0.f)), 1.f);
	if (AController* Turned = GetController())
	{
		TourYaw += Move.Turn * GetWorld()->GetDeltaSeconds();
		Turned->SetControlRotation(FRotator(TourPitch, TourYaw, 0.f));
	}
}

void AGPCharacter::UpdateBot(double Now)
{
	if (BotMode == 9)
	{
		UpdateTour(Now);
		return;
	}
	AGPShadow* Nearest = nullptr;
	float NearestDistance = TNumericLimits<float>::Max();
	for (TActorIterator<AGPShadow> It(GetWorld()); It; ++It)
	{
		const float Distance = FVector::Dist(It->GetActorLocation(), GetActorLocation());
		if (It->IsAlive() && It->IsRisen() && Distance < NearestDistance)
		{
			Nearest = *It;
			NearestDistance = Distance;
		}
	}
	if (BotReleaseAt >= 0.0 && Now >= BotReleaseAt)
	{
		Defend->Release();
		BotReleaseAt = -1.0;
	}
	if (Nearest)
	{
		if (AController* PlayerController = GetController())
		{
			const FVector Target = Nearest->GetActorLocation() + FVector(0, 0, BotMode >= 4 && BotMode <= 6 ? 70.f : 0.f);
			PlayerController->SetControlRotation((Target - FirstPersonCamera->GetComponentLocation()).Rotation());
		}
	}
	if (BotMode == 3)
	{
		return; // idle: takes every hit
	}
	// The next thing that will land: a Red Eye's lunge, or a projectile on course.
	double Contact = -1.0;
	uint32 ProjectileId = 0;
	bool bSweep = false;
	if (Nearest && Nearest->GetPendingContactTime() >= 0.0 && Nearest->GetPendingContactTime() != BotHandledContact)
	{
		Contact = Nearest->GetPendingContactTime();
	}
	if (const UGPProjectileSubsystem* Projectiles = GetWorld()->GetSubsystem<UGPProjectileSubsystem>())
	{
		for (const FGPProjectile& P : Projectiles->GetProjectiles())
		{
			if (!P.bActive || P.bHarmless || BotHandledProjectiles.Contains(P.Id))
			{
				continue;
			}
			const FVector Rel = GetActorLocation() - P.Position;
			const double Speed2 = P.Velocity.SizeSquared();
			const double T = Speed2 > 0.0 ? FVector::DotProduct(Rel, P.Velocity) / Speed2 : -1.0;
			const double Miss = (Rel - P.Velocity * T).Size();
			if (T > 0.0 && Miss < 100.0 && (Contact < 0.0 || Now + T < Contact))
			{
				// The time it first comes within reach (capsule radius plus the projectile's).
				const double Reach = (40.0 + P.Radius) / FMath::Sqrt(Speed2);
				Contact = Now + FMath::Max(0.0, T - Reach);
				ProjectileId = P.Id;
				bSweep = P.Volley != 0;
			}
		}
	}
	// "duel" answers each move as a good player would: over the sweep, never into the guard, no Rage.
	const bool bBounceIt = (BotMode == 6 || BotMode == 7) && bSweep;
	const double Lead = BotMode == 2 ? 0.4 : bBounceIt ? 0.3 : 0.1;
	if (Contact >= 0.0 && Contact - Now <= Lead)
	{
		if (ProjectileId != 0)
		{
			BotHandledProjectiles.Add(ProjectileId);
		}
		else
		{
			BotHandledContact = Contact;
		}
		++BotContacts;
		if (BotMode == 8 || (BotMode == 7 && BotContacts % 3 == 0))
		{
			// missed it
		}
		else if (bBounceIt)
		{
			OnBouncePressed();
		}
		else if (Defend->GetState() == EGPDefendState::Idle)
		{
			Defend->Press();
			BotReleaseAt = BotMode == 2 ? Contact + 0.2 : Now + 0.05;
		}
	}
	if (BotMode == 8 && Now >= BotNextMash && Defend->GetState() == EGPDefendState::Idle)
	{
		BotNextMash = Now + 0.7; // Defend again and again, whatever is coming
		Defend->Press();
		BotReleaseAt = Now + 0.05;
	}
	if (BotMode == 5 && Nearest && Nearest->GetKind() == EGPShadowKind::Boss && NearestDistance > 300.f)
	{
		// "crowd": plays, and walks right up to the Boss, to draw its lunge.
		AddMovementInput((Nearest->GetActorLocation() - GetActorLocation()).GetSafeNormal2D(), 0.7f);
	}
	if (BotMode >= 4 && Nearest)
	{
		if (BotMode < 6)
		{
			OnRagePressed();
		}
		const bool bHold = (BotMode == 6 || BotMode == 7) && Nearest->IsGuarding();
		if (!bHold && !Defend->IsBlocking() && Defend->GetState() != EGPDefendState::ParryWindow)
		{
			Weapon->PullTrigger();
		}
	}
}
