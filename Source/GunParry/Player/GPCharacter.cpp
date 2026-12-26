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
#include "GameFramework/PlayerController.h"
#include "GPCollision.h"
#include "GPCore/GPBindings.h"
#include "GPCore/GPPalette.h"
#include "GPGameInstance.h"
#include "Input/GPInput.h"
#include "InputActionValue.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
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

	void SetPlayerPartColor(UPrimitiveComponent* Part, GP::EPaletteColor Color, float Brightness = 1.f)
	{
		Part->SetCustomPrimitiveDataFloat(0, static_cast<float>(Color));
		Part->SetCustomPrimitiveDataFloat(1, Brightness);
	}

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

	// The first-person hands' clips (Tools/blender/shadow_anim.py, FP*).
	enum EHandClip : int32 { HandIdle, HandShootR, HandShootL, HandRage, HandDefend, HandClipCount };
	const TCHAR* const HandClipNames[] = {TEXT("FPIdle"), TEXT("FPShootR"), TEXT("FPShootL"), TEXT("FPRage"), TEXT("FPDefend")};
	static_assert(UE_ARRAY_COUNT(HandClipNames) == HandClipCount, "one name per hand clip");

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
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ArmBodyMaterial(TEXT("/Game/GunParry/Look/M_ShadowBody.M_ShadowBody"));
	HandsRoot = CreateDefaultSubobject<USceneComponent>(TEXT("HandsRoot"));
	HandsRoot->SetupAttachment(FirstPersonCamera);
	LeftForearm = MakePlayerArm(this, TEXT("LeftForearm"), ArmMesh.Object, ArmBodyMaterial.Object, HandsRoot);
	RightHand = MakePlayerArm(this, TEXT("RightHand"), ArmMesh.Object, ArmBodyMaterial.Object, HandsRoot);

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
	Weapon->OnReloadStarted.AddLambda([this]() { UGPAudio::Play2D(this, EGPSound::Reload, 1.f, 0.6f); });
	Weapon->OnDryFire.AddUObject(this, &AGPCharacter::OnDryFire);
	Defend->Setup(Tuning);
	Defend->OnAttackResolved.AddUObject(this, &AGPCharacter::OnAttackResolved);
	Defend->OnCounterDue.AddUObject(this, &AGPCharacter::OnCounterDue);

	PlayerLook.Setup(GP::EPaletteColor::Azure, GP::EPaletteColor::Azure, false);
	SetPlayerPartColor(LeftForearm, GP::EPaletteColor::Ink);
	SetPlayerPartColor(RightHand, GP::EPaletteColor::Ink);
	ArmMaterial = RightHand->GetMaterial(0);
	if (UMaterialInterface* Eye = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/GunParry/Look/M_Eye.M_Eye")))
	{
		AzureArm = UMaterialInstanceDynamic::Create(Eye, this);
		AzureArm->SetVectorParameterValue(TEXT("Color"), FLinearColor(FColor(0x00, 0x88, 0xFF)));
	}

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
	LeftClip = RightClip = -1;
	UpdateHandClips();
	ApplySettings();
	if (UGPRunSubsystem* Run = PlayerRun(this))
	{
		Run->RegisterPlayer(this);
	}
	FString Bot;
	if (FParse::Value(FCommandLine::Get(), TEXT("-GPBot="), Bot))
	{
		BotMode = Bot == TEXT("parry") ? 1 : Bot == TEXT("block") ? 2 : Bot == TEXT("idle") ? 3 : Bot == TEXT("play") ? 4 : Bot == TEXT("crowd") ? 5 : Bot == TEXT("duel") ? 6 : Bot == TEXT("average") ? 7 : Bot == TEXT("masher") ? 8 : 0;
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
	// The parry snap: the forearm whips outward and the whole frame flinches with it.
	LeftYaw.Kick(-900.0);
	LastImpulseFrame = GFrameCounter;
	LeftPitch.Kick(250.0);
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
	// The Hand Cannon is the big one: the hand flies up and back and the view kicks hard.
	HandShot(false);
	RecoilPitch.Kick(2200.0);
	LastImpulseFrame = GFrameCounter;
	RecoilBack.Kick(-700.0);
	RecoilYaw.Kick(FMath::FRandRange(-200.0, 200.0));
	HandZ.Kick(45.0);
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
	HandShot(Weapon->LastShotLeft());
	LastImpulseFrame = GFrameCounter;
	if (Weapon->LastShotLeft())
	{
		LeftPitch.Kick(1500.0);
		LeftBack.Kick(-500.0);
	}
	else
	{
		RecoilPitch.Kick(1500.0);
		RecoilBack.Kick(-500.0);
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
	HandShot(false);
	// The Finger Gun's kick: the hand snaps up about 8 degrees and back 2.5 cm, with a little
	// random sideways flick so no two shots look the same, and the view nudges up half a degree.
	// Shot after shot it climbs a little harder, until the trigger rests.
	const double Climb = ShotStreak.Shot(GetWorld()->GetTimeSeconds());
	RecoilPitch.Kick(790.0 * Climb * FMath::FRandRange(0.9f, 1.1f));
	RecoilBack.Kick(-250.0 * Climb);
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
	HandShot(false);
	RecoilPitch.Kick(-110.0);
	LastImpulseFrame = GFrameCounter;
}

FVector AGPCharacter::Fingertip(bool bLeft) const
{
	// The end of the index finger as it is posed now: the last joint, and as far again past it as the
	// fingertip reaches. (A fixed point in front of the camera before; it was below the real hand.)
	const USkeletalMeshComponent* Hand = bLeft ? LeftForearm : RightHand;
	const FVector Joint = Hand->GetBoneLocation(bLeft ? TEXT("index_03_l") : TEXT("index_03_r"));
	const FVector Before = Hand->GetBoneLocation(bLeft ? TEXT("index_02_l") : TEXT("index_02_r"));
	return Joint + (Joint - Before).GetSafeNormal() * 3.f;
}

void AGPCharacter::SetOffstage(bool bOffstage)
{
	PlayerLook.Body->SetCastHiddenShadow(!bOffstage);
	// The first-person arms belong to the first-person view alone.
	LeftForearm->SetHiddenInGame(bOffstage);
	RightHand->SetHiddenInGame(bOffstage);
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
	Effects->Play(EGPEffect::MuzzleStar, Muzzle, GP::EPaletteColor::Chalk, Star * Flash, 40.f, bCannon ? 4 : 3);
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
	UpdateBody(Now);
}

void AGPCharacter::UpdateBody(double Now)
{
	if (!IsAlive())
	{
		return;
	}
	// Most urgent first: a hit, the parry snap, Defend, the reload, a shot, the air, then the feet.
	const FVector Velocity = GetVelocity();
	const float Speed = Velocity.Size2D();
	const bool bGrounded = GetCharacterMovement()->IsMovingOnGround();
	const FVector Local = GetActorTransform().InverseTransformVectorNoScale(Velocity);
	if (Now - LastHurtTime < 0.3)
	{
		PlayerLook.Play(EGPClip::Hurt, false);
	}
	else if (Now - LastParryTime < 0.2)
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
		if (bGrounded && Speed > 60.f)
		{
			PlayerLook.PlayTravel(Local, true, 1.f);
		}
		else
		{
			PlayerLook.Play(EGPClip::Point, false);
		}
	}
	else if (!bGrounded)
	{
		PlayerLook.Play(EGPClip::Bounce, false);
	}
	else if (Speed > 60.f)
	{
		PlayerLook.PlayTravel(Local, false, 1.f);
	}
	else
	{
		PlayerLook.Play(EGPClip::Idle, true);
	}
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
		HandZ.Kick(-80.0);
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
			HandZ.Kick(-110.0 * Weight);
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
	HandX.Step(-1.4 * Forward, RealDt, 6.0, 0.6);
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
	const double CamBob = bCameraKick ? 0.9 * Stride.Dip() : 0.0;
	const double CamLean = bCameraKick ? Right * 0.8 + 0.3 * Stride.Sway() : 0.0;
	CamZ.Step(CamBob, RealDt, 6.0, 0.55);
	CamRoll.Step(CamLean, RealDt, 5.0, 0.7);

	// ---- The view ----
	// Visual only: the aim (the camera component's own rotation) is untouched, so every shot
	// still goes where the crosshair was. The arms ride with the kicked view.
	const FTransform CamOffset(FRotator(CamPitch.Value, CamYaw.Value, CamRoll.Value), FVector(0.f, 0.f, CamZ.Value));
	FirstPersonCamera->ClearAdditiveOffset();
	if (bCameraKick)
	{
		FirstPersonCamera->AddAdditiveOffset(CamOffset, 0.f);
	}

	// ---- The arms ----
	// Shared motion for both arms: sway, offsets, the step bob (a figure eight), the breath.
	const double Breath = FMath::Sin(FeelClock * 2.0 * PI / 3.4);
	const FVector Shared(HandX.Value,
		HandY.Value + 0.9 * Stride.Sway(),
		HandZ.Value + 1.2 * Stride.Dip() + 0.3 * Breath * Rest);
	const FRotator SharedTurn(SwayPitch.Value + 0.8 * Stride.Dip() + 0.35 * Breath * Rest, SwayYaw.Value, SwayRoll.Value);
	const FTransform Hands(SharedTurn, Shared);
	HandsRoot->SetRelativeTransform(bCameraKick ? Hands * CamOffset : Hands);

	// The arm mesh hangs down its -Z with the body facing its +Y; this turns it to reach forward
	// along the camera's +X with the back of the hand up.
	static const FQuat Reach = FMatrix(FVector(0, -1, 0), FVector(0, 0, 1), FVector(-1, 0, 0), FVector::ZeroVector).ToQuat();
	// Rest: both arms reach forward low in the frame. Defend: the left forearm stands up with the
	// fist at the top, left of the crosshair, without hiding what it is defending against. (Until
	// 0.15.1 it lay flat across the view, and the fist looked broken at the wrist.) The raise may
	// overshoot a touch past the pose; the lerp follows it.
	const float Raise = FMath::Clamp(static_cast<float>(DefendRaise.Value), -0.1f, 1.15f);
	const FRotator LeftRest(10.f, 9.f, 0.f), LeftUp(55.f, 20.f, 0.f);
	const FVector LeftRestAt(-14, -22, -24), LeftUpAt(8, -18, -46.5);
	// Against a wall both hands draw back and sink, rather than reach into the stone. Defend goes
	// up all the same.
	const double Back = FMath::Clamp(Tuck.Value, 0.0, 1.0);
	const double LeftBackOff = Back * FMath::Clamp(1.0 - Raise, 0.0, 1.0);
	const FRotator LeftPose = FMath::Lerp(LeftRest, LeftUp, Raise) + FRotator(LeftPitch.Value + PlayerTuckPitch * LeftBackOff, LeftYaw.Value, 0.f);
	// Each arm pivots at its shoulder joint: shift the mesh so the joint sits at the origin, then
	// place and turn it.
	const FVector ArmScale(0.85f);
	const FTransform LeftPlace(LeftPose.Quaternion() * Reach, FMath::Lerp(LeftRestAt, LeftUpAt, Raise) + FVector(LeftBack.Value - PlayerTuckBack * LeftBackOff, 0.f, -PlayerTuckDown * LeftBackOff), ArmScale);
	LeftForearm->SetRelativeTransform(FTransform(-LeftShoulder) * LeftPlace);

	// The right hand: the Finger Gun's recoil, and the reload (raised to the face to blow on the
	// fingertip, then back down in time).
	const double ReloadT = Weapon->GetReloadFraction();
	const double Lift = GP::Feel::ReloadLift(ReloadT);
	const double Blow = GP::Feel::ReloadBlow(ReloadT);
	const FRotator RightPose(10.f + RecoilPitch.Value + PlayerTuckPitch * Back * (1.0 - Lift) + 55.0 * Lift + 3.0 * Blow, -9.f + RecoilYaw.Value - 22.0 * Lift, 0.f);
	const FTransform RightPlace(RightPose.Quaternion() * Reach, FVector(-14.0 + RecoilBack.Value - PlayerTuckBack * Back - 2.0 * Lift, 22.0 - 10.0 * Lift, -24.0 + 10.0 * Lift - PlayerTuckDown * Back), ArmScale);
	RightHand->SetRelativeTransform(FTransform(-RightShoulder) * RightPlace);
	UpdateHandClips();

	// The parry flashes the forearm azure; in Rage both arms burn azure.
	const bool bFlash = RealNow < ForearmFlashUntil;
	if (AzureArm)
	{
		LeftForearm->SetMaterial(0, bFlash || bRageOn ? static_cast<UMaterialInterface*>(AzureArm) : ArmMaterial.Get());
		RightHand->SetMaterial(0, bRageOn ? static_cast<UMaterialInterface*>(AzureArm) : ArmMaterial.Get());
	}
	const bool bShowHands = IsAlive() && !bHideHands;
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

void AGPCharacter::PlayHandClip(USkeletalMeshComponent* Hand, int32 Clip, bool bLoop, float Blend, int32& Current, bool bRestart)
{
	if ((Clip == Current && !bRestart) || !Hand || !HandClips.IsValidIndex(Clip) || !HandClips[Clip])
	{
		return;
	}
	if (UGPShadowAnimInstance* Anim = Cast<UGPShadowAnimInstance>(Hand->GetAnimInstance()))
	{
		Anim->PlayClip(HandClips[Clip], bLoop, 1.f, Current < 0 ? 0.f : Blend);
		Current = Clip;
	}
}

void AGPCharacter::HandShot(bool bLeft)
{
	const double Now = GetWorld()->GetTimeSeconds();
	USkeletalMeshComponent* Hand = bLeft ? LeftForearm.Get() : RightHand.Get();
	const int32 Clip = bLeft ? HandShootL : HandShootR;
	PlayHandClip(Hand, Clip, false, 0.03f, bLeft ? LeftClip : RightClip, true);
	const double Length = HandClips.IsValidIndex(Clip) && HandClips[Clip] ? HandClips[Clip]->GetPlayLength() : 0.0;
	(bLeft ? LeftShotUntil : RightShotUntil) = Now + Length;
}

void AGPCharacter::UpdateHandClips()
{
	if (!GetWorld())
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	// Right: the Finger Gun held ready (both guns in Rage), or its shot until the shot ends.
	if (Now >= RightShotUntil)
	{
		PlayHandClip(RightHand, bRageOn ? HandRage : HandIdle, true, 0.12f, RightClip, false);
	}
	// Left: loose, a fist while defending, a gun in Rage.
	if (Now >= LeftShotUntil)
	{
		const EGPDefendState State = Defend ? Defend->GetState() : EGPDefendState::Idle;
		const bool bRaised = State == EGPDefendState::ParryWindow || State == EGPDefendState::Block;
		const int32 Want = bRaised ? HandDefend : bRageOn ? HandRage : HandIdle;
		PlayHandClip(LeftForearm, Want, Want != HandDefend, Want == HandDefend ? 0.03f : 0.15f, LeftClip, false);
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

void AGPCharacter::UpdateBot(double Now)
{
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
