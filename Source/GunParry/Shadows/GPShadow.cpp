// Copyright 2026-2027 Cinqic. All rights reserved.

#include "Shadows/GPShadow.h"

#include "Effects/GPEffectsSubsystem.h"

#include "AIController.h"
#include "Audio/GPAudio.h"
#include "Combat/GPDefendComponent.h"
#include "Combat/GPHealthComponent.h"
#include "Combat/GPProjectileSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "GunParry.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/GPTuning.h"
#include "Director/GPDirectorSubsystem.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GPCollision.h"
#include "GPCore/GPPalette.h"
#include "GPGameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "Player/GPCharacter.h"
#include "Shadows/GPShadowLook.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float ShadowRiseDepth = 200.f;
	constexpr float ShadowMeltAt = 0.42f;   // seconds after death: it is on the floor by then
	constexpr float ShadowShotHeld = 0.1f;    // seconds of the Boss's shot; if it is on its way after that, its legs walk
	constexpr float ShadowStepSpeed = 330.f; // cm/s: thrown along faster than this, no foot is held
	constexpr float ShadowRiseTime = 1.f;   // section 9: 1 s of rising ink
	constexpr double ShadowStuckSeconds = 2.0; // the stuck watchdog's window, out of sight
	constexpr double ShadowStuckSecondsSeen = 6.0; // on screen: a pop is visible, so it waits longer
	constexpr float ShadowStuckDistance = 30.f; // less than this in the window is stuck
	constexpr double ShadowRepath = 0.4;


}

AGPShadow::AGPShadow()
{
	PrimaryActorTick.bCanEverTick = true;
	AIControllerClass = AAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	UCapsuleComponent* Capsule = GetCapsuleComponent();
	Capsule->InitCapsuleSize(40.f, 92.f);
	Capsule->SetCollisionObjectType(GPCollision::Shadow);
	Capsule->SetCollisionResponseToChannel(GPCollision::PlayerShot, ECR_Block);
	Capsule->SetCollisionResponseToChannel(GPCollision::EnemyProjectile, ECR_Ignore);

	// The shared Shadow body (Tools/blender/build_shadow.py), from Markus's concept sheet.
	Look = FGPShadowLook::Create(this, Capsule, TEXT(""), true);

	Health = CreateDefaultSubobject<UGPHealthComponent>(TEXT("Health"));

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = false;
	bUseControllerRotationYaw = false;
}

void AGPShadow::Init(EGPShadowKind InKind, float InHealthScale, int32 InEarlierBosses, uint32 InAttackSeed)
{
	AttackSeed = InAttackSeed;
	Kind = InKind;
	HealthScale = InHealthScale;
	EarlierBosses = InEarlierBosses;
}

void AGPShadow::BeginPlay()
{
	Super::BeginPlay();

	const UGPGameInstance* GameInstance = Cast<UGPGameInstance>(GetGameInstance());
	Tuning = GameInstance ? GameInstance->GetTuning() : GetDefault<UGPTuning>();

	int32 BaseHealth = Tuning->RedHealth;
	float Speed = Tuning->RedSpeed;
	if (Kind == EGPShadowKind::GreenEye)
	{
		BaseHealth = Tuning->GreenHealth;
		Speed = Tuning->GreenSpeed;
	}
	else if (Kind == EGPShadowKind::Boss)
	{
		BaseHealth = Tuning->BossHealth + Tuning->BossHealthPerEarlierBoss * EarlierBosses;
		Speed = 700.f; // section 8: 700 cm/s in phase 1, 650 in phase 2
		SetActorScale3D(FVector(Tuning->BossScale));
		SetUpBossAttacks();
	}
	Health->Reset(FMath::Max(1, FMath::RoundToInt(BaseHealth * HealthScale)));
	Health->OnDied.AddUObject(this, &AGPShadow::OnDied);
	Health->OnDamaged.AddUObject(this, &AGPShadow::OnDamaged);
	GetCharacterMovement()->MaxWalkSpeed = Speed;
	GetCharacterMovement()->MaxAcceleration = Tuning->Acceleration;
	WindUp = WindUpFor();
	ApplyColors();

	SetState(EGPShadowState::Rising);
	StateEnd = StateStart + ShadowRiseTime;
	Health->SetInvulnerable(true); // cannot be hit, or hit anything, until fully risen
	GetCharacterMovement()->DisableMovement();
	UGPAudio::PlayAt(this, EGPSound::InkBurst, GetActorLocation(), 0.6f);
}

void AGPShadow::ApplyColors()
{
	// The Outline locks one model; only the eyes' color differs (plus posture and behavior).
	const GP::EPaletteColor Left = Kind == EGPShadowKind::GreenEye ? GP::EPaletteColor::Emerald : GP::EPaletteColor::Crimson;
	const GP::EPaletteColor Right = Kind == EGPShadowKind::RedEye ? GP::EPaletteColor::Crimson : GP::EPaletteColor::Emerald;
	Look.Setup(Left, Right, Kind == EGPShadowKind::Boss);
}

void AGPShadow::SetUpBossAttacks()
{
	// In EGPBossAttack's order: range, weight, rest, phases, how many attacks come first, and the
	// attack it leads into (never for the first Boss of a run).
	const double Far = Tuning->GreenRangeMax * 1.3;
	bool bLinks = EarlierBosses > 0;
#if !UE_BUILD_SHIPPING
	bLinks = bLinks || FParse::Param(FCommandLine::Get(), TEXT("GPBossLinks")); // as from the second Boss on
#endif
	const int Then = bLinks ? static_cast<int>(EGPBossAttack::Shot) : -1;
	BossAttacks[static_cast<int32>(EGPBossAttack::Shot)] = {0.0, 1600.0, Tuning->BossShotWeight, 0.0, 1, 1, 0, -1};
	BossAttacks[static_cast<int32>(EGPBossAttack::Twin)] = {0.0, Far, Tuning->BossShotWeight, 0.0, 2, 2, 0, -1};
	BossAttacks[static_cast<int32>(EGPBossAttack::Lunge)] = {0.0, Tuning->BossLungeRange, Tuning->BossLungeWeight, Tuning->BossLungeCooldown, 1, 2, 0, Then};
	BossAttacks[static_cast<int32>(EGPBossAttack::Held)] = {Tuning->BossHeldMinRange, Far, Tuning->BossHeldWeight, Tuning->BossHeldCooldown, 1, 2, 1, -1};
	BossAttacks[static_cast<int32>(EGPBossAttack::Sweep)] = {Tuning->BossSweepMinRange, Tuning->BossSweepMaxRange, Tuning->BossSweepWeight, Tuning->BossSweepCooldown, 2, 2, 0, Then};
	BossChooser.Reset(AttackSeed);
	GP::Guard::FParams Params;
	Params.Hits = Tuning->BossGuardHits;
	Params.Memory = Tuning->BossGuardMemory;
	Params.Raise = Tuning->BossGuardRaise;
	Params.Time = Tuning->BossGuardTime;
	Params.Rest = Tuning->BossGuardRest;
	Guard.SetParams(Params);
	Guard.Reset();
#if !UE_BUILD_SHIPPING
	// -GPBossAttack=lunge|held|sweep (development): only that attack, in both phases, to look at it.
	if (FString Only; FParse::Value(FCommandLine::Get(), TEXT("-GPBossAttack="), Only))
	{
		for (GP::Attacks::FAttack& Attack : BossAttacks)
		{
			Attack.Weight = 0.0;
		}
		GP::Attacks::FAttack& Attack = BossAttacks[static_cast<int32>(Only == TEXT("lunge") ? EGPBossAttack::Lunge : Only == TEXT("sweep") ? EGPBossAttack::Sweep : EGPBossAttack::Held)];
		Attack.Weight = 1.0;
		Attack.Cooldown = 0.0;
		Attack.FirstPhase = 1;
		Attack.After = 0;
	}
#endif
}

bool AGPShadow::IsGuarding() const
{
	return Kind == EGPShadowKind::Boss && State == EGPShadowState::Moving && Guard.IsRaised(GetWorld()->GetTimeSeconds());
}

void AGPShadow::DropGuard()
{
	Guard.Drop(GetWorld()->GetTimeSeconds());
	Health->SetGuarded(false);
	bGuardShown = false;
}

void AGPShadow::UpdateBoss(double Now, const AGPCharacter* Player)
{
	// What it notices: a Defend press that caught nothing leaves the player recovering for a moment.
	// Press at nothing and it takes to holding its shots.
	bPlayerMashed = bPlayerMashed || (Player && Player->GetDefend()->GetState() == EGPDefendState::Recovery);
	const bool bGuarding = IsGuarding();
	Health->SetGuarded(bGuarding && Guard.Stops(Now));
	if (bGuarding && !bGuardShown)
	{
		// It plants itself behind its forearm: a wall, not a chase.
		UGPAudio::PlayAt(this, EGPSound::GuardBoss, GetActorLocation());
		if (AAIController* AI = Cast<AAIController>(GetController()))
		{
			AI->StopMovement();
		}
		++GuardsRaised;
	}
	bGuardShown = bGuarding;
}

FString AGPShadow::GetLesson() const
{
	switch (Kind)
	{
	case EGPShadowKind::RedEye: return TEXT("A RED EYE'S LUNGE. DEFEND AS THE ARM COMES FORWARD, OR STEP OUT OF REACH.");
	case EGPShadowKind::GreenEye: return TEXT("A GREEN EYE'S BOLT. DEFEND JUST BEFORE IT LANDS.");
	default: break;
	}
	switch (BossStrike)
	{
	case EGPBossAttack::Twin: return TEXT("THE BOSS'S TWIN SHOT. PARRY THE FIRST, THEN THE SECOND.");
	case EGPBossAttack::Lunge: return TEXT("THE BOSS'S LUNGE. GIVE IT ROOM, OR PARRY AS IT SPRINGS.");
	case EGPBossAttack::Held: return TEXT("THE BOSS'S HELD SHOT. WAIT FOR THE ARM TO SNAP OUT.");
	case EGPBossAttack::Sweep: return TEXT("THE BOSS'S LOW SWEEP. BOUNCE OVER IT.");
	default: return TEXT("THE BOSS'S SHOT. DEFEND JUST BEFORE IT LANDS.");
	}
}

float AGPShadow::WindUpFor() const
{
	switch (Kind)
	{
	case EGPShadowKind::GreenEye: return Tuning->GreenWindUp;
	case EGPShadowKind::Boss:
		switch (BossAttack)
		{
		case EGPBossAttack::Lunge: return Tuning->BossLungeWindUp;
		case EGPBossAttack::Held: return Tuning->BossHeldWindUp;
		case EGPBossAttack::Sweep: return Tuning->BossSweepWindUp;
		case EGPBossAttack::Twin: return Tuning->BossP2WindUp;
		default: return Tuning->BossP1WindUp;
		}
	default: return Tuning->RedWindUp;
	}
}

float AGPShadow::IntervalFor() const
{
	switch (Kind)
	{
	case EGPShadowKind::GreenEye: return Tuning->GreenInterval;
	case EGPShadowKind::Boss: return bPhaseTwo ? Tuning->BossP2Interval : Tuning->BossP1Interval;
	default: return Tuning->RedCooldown;
	}
}

double AGPShadow::GetPendingContactTime() const
{
	const bool bMelee = Kind == EGPShadowKind::RedEye || (Kind == EGPShadowKind::Boss && BossAttack == EGPBossAttack::Lunge);
	return bMelee && State == EGPShadowState::WindingUp ? WindUpStart + WindUp : -1.0;
}

APawn* AGPShadow::GetPlayer() const
{
	return UGameplayStatics::GetPlayerPawn(this, 0);
}

void AGPShadow::SetState(EGPShadowState NewState)
{
	State = NewState;
	StateStart = GetWorld()->GetTimeSeconds();
}

bool AGPShadow::HasLineOfSight(const APawn* Player) const
{
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(GPShadowSight), false, this);
	Params.AddIgnoredActor(Player);
	return !GetWorld()->LineTraceSingleByChannel(Hit, GetActorLocation() + FVector(0, 0, 60), Player->GetActorLocation() + FVector(0, 0, 50), ECC_Visibility, Params);
}

bool AGPShadow::WantsToAttack(double Now, APawn* Player) const
{
	if (Now < NextAttackTime || Now < FlinchEnd)
	{
		return false;
	}
	const float Distance = FVector::Dist2D(Player->GetActorLocation(), GetActorLocation());
	switch (Kind)
	{
	case EGPShadowKind::RedEye:
		return Distance <= Tuning->RedLungeRange;
	case EGPShadowKind::GreenEye:
		return Distance <= Tuning->GreenRangeMax * 1.3f && HasLineOfSight(Player);
	case EGPShadowKind::Boss:
		return BossChooser.AnyFits(BossAttacks, UE_ARRAY_COUNT(BossAttacks), Distance, bPhaseTwo ? 2 : 1, Now) && HasLineOfSight(Player);
	}
	return false;
}

void AGPShadow::UpdateMovement(double Now, APawn* Player)
{
#if !UE_BUILD_SHIPPING
	// -GPEveryWay (development): walk in a direction that turns slowly all the way round, to check the
	// legs every way a Shadow can go (with -GPMotion=). In play they mostly come and go.
	static const bool bEveryWay = FParse::Param(FCommandLine::Get(), TEXT("GPEveryWay"));
	if (bEveryWay)
	{
		const float Angle = static_cast<float>(FMath::Fmod(Now * 30.0 + (GetUniqueID() % 8) * 45.0, 360.0));
		AddMovementInput(GetActorRotation().RotateVector(FRotator(0.f, Angle, 0.f).Vector()));
		return;
	}
#endif
	const float Distance = FVector::Dist2D(Player->GetActorLocation(), GetActorLocation());
	const bool bKeepsDistance = Kind == EGPShadowKind::GreenEye || (Kind == EGPShadowKind::Boss && bPhaseTwo);
	const float Want = bKeepsDistance ? Tuning->GreenRangeMin : (Kind == EGPShadowKind::Boss ? 700.f : Tuning->RedLungeRange * 0.6f);

	// Every frame while steering directly (a path request failed): straight toward or away.
	if (bSteerDirect)
	{
		const FVector ToPlayer = (Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		if (bKeepsDistance && Distance < Tuning->GreenFleeDistance)
		{
			AddMovementInput(-ToPlayer);
		}
		else if (Distance > Want && (!bKeepsDistance || Distance > Tuning->GreenRangeMax || !HasLineOfSight(Player)))
		{
			AddMovementInput(ToPlayer);
		}
	}

	AAIController* AI = Cast<AAIController>(GetController());

	// The stuck watchdog: a Shadow that wants to move but has gone nowhere for 2 s (wedged against
	// another Shadow or a corner) is set down clear of it on the navigation mesh and re-paths.
	const bool bWantsToMove = !bKeepsDistance ? Distance > Want + 100.f : (bFleeing || Distance > Tuning->GreenRangeMax);
	if (ProgressCheck < 0.0 || !bWantsToMove)
	{
		ProgressCheck = Now;
		ProgressAt = GetActorLocation();
	}
	else if (Now - ProgressCheck >= (WasRecentlyRendered(0.25f) ? ShadowStuckSecondsSeen : ShadowStuckSeconds))
	{
		if (FVector::Dist2D(GetActorLocation(), ProgressAt) < ShadowStuckDistance)
		{
			// A fixed direction per Shadow and attempt, so two wedged together move apart.
			const float Angle = static_cast<float>((GetUniqueID() * 137 + Unsticks * 90) % 360);
			const FVector Nudge = FRotator(0.f, Angle, 0.f).Vector() * 120.f;
			FNavLocation Clear;
			UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
			const FVector Goal = Nav && Nav->ProjectPointToNavigation(GetActorLocation() + Nudge, Clear, FVector(150.f, 150.f, 300.f))
				? Clear.Location + FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()) : GetActorLocation() + Nudge;
			TeleportTo(Goal, GetActorRotation(), false, true);
			++Unsticks;
			NextRepath = 0.0;
			bSteerDirect = false;
			UE_LOG(LogGunParry, Log, TEXT("Shadow %s: stuck for %.0f s%s, moved clear (%d)"), *GetName(), Now - ProgressCheck,
				WasRecentlyRendered(0.25f) ? TEXT(" on screen") : TEXT(""), Unsticks);
		}
		ProgressCheck = Now;
		ProgressAt = GetActorLocation();
	}

	if (!AI || Now < NextRepath)
	{
		return;
	}
	NextRepath = Now + ShadowRepath;
	EPathFollowingRequestResult::Type Request = EPathFollowingRequestResult::AlreadyAtGoal;
	if (!bKeepsDistance)
	{
		// Chase. Red Eyes close to lunge range; the Boss in phase 1 to 6-10 m.
		Request = AI->MoveToActor(Player, Want, true, true, true);
	}
	else
	{
		bFleeing = Distance < Tuning->GreenFleeDistance;
		if (bFleeing)
		{
			// Run away around the arena (slower than the player, so the chase is short).
			const FVector Away = (GetActorLocation() - Player->GetActorLocation()).GetSafeNormal2D();
			FNavLocation Target;
			UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
			Request = Nav && Nav->GetRandomReachablePointInRadius(GetActorLocation() + Away * 800.f, 400.f, Target)
				? AI->MoveToLocation(Target.Location, 50.f, true, true, true) : EPathFollowingRequestResult::Failed;
		}
		else if (Distance > Tuning->GreenRangeMax || !HasLineOfSight(Player))
		{
			// Walk toward the player until in range with a clear line, then hold (the line check
			// above stops it). A large acceptance radius left Green Eyes standing still.
			Request = AI->MoveToActor(Player, 300.f, true, true, true);
		}
		else
		{
			AI->StopMovement(); // in range with a clear line: hold and shoot
		}
	}
	bSteerDirect = Request == EPathFollowingRequestResult::Failed;
}

void AGPShadow::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (bHeld && DeltaTime > 0.001f)
	{
		LastImpulseFrame = GFrameCounter; // out of a hit-stop everything moves off again at once: meant, for the motion check
	}
	bHeld = DeltaTime < 0.0001f;
	if (State == EGPShadowState::Dead)
	{
		UpdateDeath(DeltaTime);
		return;
	}
	if (!Tuning)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	APawn* Player = GetPlayer();
	const AGPCharacter* PlayerCharacter = Cast<AGPCharacter>(Player);
	const bool bPlayerAlive = PlayerCharacter && PlayerCharacter->IsAlive();
	UGPDirectorSubsystem* Director = GetWorld()->GetSubsystem<UGPDirectorSubsystem>();

	if (PendingTwinShot >= 0.0 && Now >= PendingTwinShot)
	{
		FireShot(PendingTwinShot, Tuning->BossP1SlugSpeed, Tuning->BossP1Damage, 0.5f);
		StartAction(EGPClip::ShootBoss, PendingTwinShot);
		PendingTwinShot = -1.0;
	}
	if (bPlayerAlive && State != EGPShadowState::Staggered && State != EGPShadowState::Rising)
	{
		// Turn toward the player at a body's pace rather than snapping every frame; faster while
		// winding up, so an attack never points away from its target. Shots aim from the body's
		// position, not its facing, so this changes only the look.
		const float Wanted = (Player->GetActorLocation() - GetActorLocation()).Rotation().Yaw;
		const float TurnRate = State == EGPShadowState::WindingUp ? 900.f : 540.f;
		SetActorRotation(FRotator(0, FMath::FixedTurn(GetActorRotation().Yaw, Wanted, TurnRate * DeltaTime), 0));
	}

	if (Kind == EGPShadowKind::Boss)
	{
		UpdateBoss(Now, PlayerCharacter);
	}
	switch (State)
	{
	case EGPShadowState::Rising:
	{
		const float Alpha = FMath::Clamp(static_cast<float>((Now - StateStart) / ShadowRiseTime), 0.f, 1.f);
		RiseLower = ShadowRiseDepth * (1.f - Alpha);
		if (Now >= StateEnd)
		{
			RiseLower = 0.f;
			Health->SetInvulnerable(false);
			RisenAt = Now;
			GetCharacterMovement()->SetMovementMode(MOVE_Walking);
			SetState(EGPShadowState::Moving);
			NextAttackTime = Now + (Kind == EGPShadowKind::RedEye ? 0.0 : 0.5);
		}
		break;
	}
	case EGPShadowState::Moving:
	{
		if (!bPlayerAlive)
		{
			if (AAIController* AI = Cast<AAIController>(GetController()))
			{
				AI->StopMovement();
			}
			break;
		}
		if (!bGuardShown)
		{
			UpdateMovement(Now, Player);
		}
		if (WantsToAttack(Now, Player) && (!Director || Director->CanAttack(this)))
		{
			const bool bOwnSlot = Kind == EGPShadowKind::Boss; // the Boss always has its own slot
			if (bOwnSlot || (Director && Director->TryTakeSlot(this, Now)))
			{
				bHasSlot = !bOwnSlot;
				SetState(EGPShadowState::WindingUp);
				WindUpStart = Now;
				EGPSound Cue = Kind == EGPShadowKind::RedEye ? EGPSound::WindUpRed : EGPSound::WindUpGreen;
				if (Kind == EGPShadowKind::Boss)
				{
					const double Distance = FVector::Dist2D(Player->GetActorLocation(), GetActorLocation());
					DropGuard(); // attacking opens it
					GP::Attacks::FAttack& Held = BossAttacks[static_cast<int32>(EGPBossAttack::Held)];
					const double HeldWeight = Held.Weight;
					Held.Weight *= bPlayerMashed ? Tuning->BossHeldMashed : 1.0;
					const int32 Choice = BossChooser.Choose(BossAttacks, UE_ARRAY_COUNT(BossAttacks), Distance, bPhaseTwo ? 2 : 1, Now);
					BossAttack = static_cast<EGPBossAttack>(FMath::Max(0, Choice)); // WantsToAttack saw that one fits
					Held.Weight = HeldWeight;
					bPlayerMashed = false;
					bSprung = false;
					// Each attack has its own cue: a bell, a two-note knock, a drag and a heartbeat, a hum, a slab rolling.
					static constexpr EGPSound Cues[] = {EGPSound::WindUpBoss, EGPSound::KnockBoss, EGPSound::LungeBoss, EGPSound::HeldBoss, EGPSound::SweepBoss};
					static constexpr const TCHAR* Names[] = {TEXT("shot"), TEXT("twin shot"), TEXT("lunge"), TEXT("held shot"), TEXT("sweep")};
					static_assert(UE_ARRAY_COUNT(Cues) == static_cast<int32>(EGPBossAttack::Count) && UE_ARRAY_COUNT(Names) == UE_ARRAY_COUNT(Cues));
					Cue = Cues[static_cast<int32>(BossAttack)];
					UE_LOG(LogGunParry, Log, TEXT("Boss %u: attack %d, %s from %.0f cm"), AttackSeed, BossChooser.GetMade(), Names[static_cast<int32>(BossAttack)], Distance);
				}
				WindUp = WindUpFor();
				UGPAudio::PlayAt(this, Cue, GetActorLocation());
				if (Director)
				{
					Director->OnWindUpStarted(this, Now);
				}
				if (Kind != EGPShadowKind::GreenEye)
				{
					// Red Eyes and the Boss plant themselves; Green Eyes run while shooting.
					if (AAIController* AI = Cast<AAIController>(GetController()))
					{
						AI->StopMovement();
					}
				}
			}
		}
		break;
	}
	case EGPShadowState::WindingUp:
	{
		if (Kind == EGPShadowKind::GreenEye && bPlayerAlive)
		{
			UpdateMovement(Now, Player);
		}
		if (Kind == EGPShadowKind::Boss && BossAttack == EGPBossAttack::Lunge && !bSprung && bPlayerAlive && Now >= WindUpStart + WindUp - Tuning->BossLungeDash)
		{
			SpringAtPlayer(Now);
		}
		if (Now >= WindUpStart + WindUp)
		{
			FinishWindUp(WindUpStart + WindUp);
		}
		break;
	}
	case EGPShadowState::Recovering:
	case EGPShadowState::Staggered:
		if (Now >= StateEnd)
		{
			SetState(EGPShadowState::Moving);
		}
		break;
	case EGPShadowState::Transition:
		if (Now >= StateEnd)
		{
			Health->SetInvulnerable(false);
			SetState(EGPShadowState::Moving);
			NextAttackTime = Now + 0.5;
			// The second half opens with what is new in it, so that every fight asks for a bounce.
			if (const int32 Sweep = static_cast<int32>(EGPBossAttack::Sweep); BossAttacks[Sweep].Weight > 0.0)
			{
				BossChooser.Queue(Sweep, Now + 4.0);
			}
		}
		break;
	case EGPShadowState::Dead:
		break;
	}
	UpdateLook(Now, DeltaTime);
	UpdateFootsteps();
}

void AGPShadow::StartAction(EGPClip Clip, double Time)
{
	ActionClip = Clip;
	ActionUntil = Time + Look.GetLength(Clip);
	// A Green Eye firing on the run keeps its stride (UpdateLook holds the aiming run for the length of
	// the shot): starting the standing shot under it for one frame made the legs start over. If it
	// stops before the shot is over it only holds its aim; the recoil has been and gone.
	if (Kind == EGPShadowKind::GreenEye && FGPShadowLook::IsTravel(Look.Current))
	{
		ActionClip = EGPClip::Point;
		return;
	}
	Look.Restart(Clip, false);
}

void AGPShadow::SpringAtPlayer(double Now)
{
	bSprung = true;
	const APawn* Player = GetPlayer();
	if (!Player)
	{
		return;
	}
	const FVector ToPlayer = Player->GetActorLocation() - GetActorLocation();
	const double Left = WindUpStart + WindUp - Now;
	const double Speed = GP::Attacks::SpringSpeed(ToPlayer.Size2D(), Tuning->BossLungeRange, Left);
	// Off the ground until the strike, so the floor does not brake it: a hop of a few centimetres.
	const float Up = static_cast<float>(-GetCharacterMovement()->GetGravityZ() * FMath::Max(Left, 0.0) * 0.55);
	LaunchCharacter(ToPlayer.GetSafeNormal2D() * Speed + FVector(0.f, 0.f, Up), true, true);
}

void AGPShadow::FinishWindUp(double EndTime)
{
	const bool bBossLunge = Kind == EGPShadowKind::Boss && BossAttack == EGPBossAttack::Lunge;
	// The strike: Red lunges, Green fires, the Boss does either.
	StartAction(Kind == EGPShadowKind::RedEye ? EGPClip::LungeRed : bBossLunge ? EGPClip::LungeBoss
		: Kind == EGPShadowKind::Boss && BossAttack == EGPBossAttack::Sweep ? EGPClip::SweepBoss
		: Kind == EGPShadowKind::Boss ? EGPClip::ShootBoss : EGPClip::Shoot, EndTime);
	if (bHasSlot)
	{
		if (UGPDirectorSubsystem* Director = GetWorld()->GetSubsystem<UGPDirectorSubsystem>())
		{
			Director->ReleaseSlot(this, EndTime);
		}
		bHasSlot = false;
	}
	// The pause after the Boss's attack is the same whichever it was: a longer wind-up does not eat into it.
	const float Usual = Kind == EGPShadowKind::RedEye ? 0.f : Kind == EGPShadowKind::GreenEye ? Tuning->GreenWindUp
		: bPhaseTwo ? Tuning->BossP2WindUp : Tuning->BossP1WindUp;
	NextAttackTime = EndTime + FMath::Max(0.f, IntervalFor() - Usual);
	if (Kind == EGPShadowKind::Boss)
	{
		BossStrike = BossAttack;
		if (const int Then = BossAttacks[static_cast<int32>(BossAttack)].Then; Then >= 0)
		{
			// The second half of a pair comes at once; a parry breaks it (Stagger).
			NextAttackTime = EndTime + Tuning->BossLinkPause;
			BossChooser.Queue(Then, NextAttackTime + 1.5);
		}
	}
	SetState(EGPShadowState::Moving);

	APawn* Player = GetPlayer();
	AGPCharacter* Target = Cast<AGPCharacter>(Player);
	if (!Target || !Target->IsAlive())
	{
		return;
	}
	switch (Kind)
	{
	case EGPShadowKind::RedEye:
	{
		SetState(EGPShadowState::Recovering);
		StateEnd = EndTime + Tuning->RedCooldown;
		const FVector ToPlayer = Player->GetActorLocation() - GetActorLocation();
		LaunchCharacter(ToPlayer.GetSafeNormal2D() * 900.f, true, false);
		if (ToPlayer.Size2D() <= Tuning->RedLungeReach)
		{
			Target->ReceiveAttack(this, EndTime, Tuning->RedDamage, GetActorLocation());
		}
		break; // otherwise the player moved out of reach: the lunge misses
	}
	case EGPShadowKind::GreenEye:
		FireShot(EndTime, Tuning->GreenBoltSpeed, Tuning->GreenDamage, 0.3f);
		break;
	case EGPShadowKind::Boss:
		if (bBossLunge)
		{
			// Open for BossLungeRecovery afterwards, hit or miss. A parry staggers it instead.
			SetState(EGPShadowState::Recovering);
			// Leading into a shot, it gathers itself sooner; the opening is after the pair.
			StateEnd = EndTime + (BossChooser.HasQueued(EndTime) ? FMath::Min(Tuning->BossLinkPause, Tuning->BossLungeRecovery) : Tuning->BossLungeRecovery);
			const FVector ToPlayer = Player->GetActorLocation() - GetActorLocation();
			if (ToPlayer.Size2D() <= Tuning->BossLungeReach && FMath::Abs(ToPlayer.Z) <= Tuning->BossLungeReach)
			{
				Target->ReceiveAttack(this, EndTime, Tuning->BossLungeDamage, GetActorLocation());
			}
			break;
		}
		if (BossAttack == EGPBossAttack::Sweep)
		{
			FireSweep(EndTime);
			break;
		}
		FireShot(EndTime, Tuning->BossP1SlugSpeed, Tuning->BossP1Damage, 0.5f);
		if (BossAttack == EGPBossAttack::Twin)
		{
			PendingTwinShot = EndTime + Tuning->BossP2TwinGap; // a deliberate double-parry moment
		}
		break;
	}
}

void AGPShadow::FireShot(double Time, float Speed, int32 Damage, float Scale)
{
	const APawn* Player = GetPlayer();
	UGPProjectileSubsystem* Projectiles = GetWorld()->GetSubsystem<UGPProjectileSubsystem>();
	if (!Player || !Projectiles)
	{
		return;
	}
	const FVector Start = GetActorLocation() + FVector(0, 0, 60) + GetActorForwardVector() * 60.f;
	const FVector Aim = Player->GetActorLocation() + FVector(0, 0, 30);
	// The look leaves the fingertip, with a burst; the shot itself starts where it always has.
	const FVector Hand = Look.Body ? Look.Body->GetBoneLocation(TEXT("index_03_r")) : Start;
	const FVector From = FVector::DistSquared(Hand, Start) < FMath::Square(120.f) ? Hand : Start;
	Projectiles->Fire(this, Start, (Aim - Start).GetSafeNormal() * Speed, Damage, Scale * 50.f, Scale, Kind == EGPShadowKind::Boss ? EGPShot::Slug : EGPShot::Bolt, From);
	if (UGPEffectsSubsystem* Effects = GetWorld()->GetSubsystem<UGPEffectsSubsystem>())
	{
		Effects->Play(EGPEffect::MuzzleStar, From, GP::EPaletteColor::Crimson, 150.f * Scale + 25.f, 24.f, 3);
	}
	UGPAudio::PlayAt(this, EGPSound::EnemyShot, Start);
}

void AGPShadow::FireSweep(double Time)
{
	const APawn* Player = GetPlayer();
	UGPProjectileSubsystem* Projectiles = GetWorld()->GetSubsystem<UGPProjectileSubsystem>();
	if (!Player || !Projectiles)
	{
		return;
	}
	// Along the floor under the player, even if they have already bounced: jumping early must work too.
	FHitResult Floor;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(GPSweepFloor), false, this);
	Query.AddIgnoredActor(Player);
	const FVector At = Player->GetActorLocation();
	const double Ground = GetWorld()->LineTraceSingleByChannel(Floor, At, At - FVector(0, 0, 700), ECC_WorldStatic, Query)
		? Floor.ImpactPoint.Z : At.Z - 92.0;
	const double OwnFloor = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Start = FVector(GetActorLocation().X, GetActorLocation().Y, OwnFloor + Tuning->BossSweepHeight) + GetActorForwardVector() * 60.f;
	const FVector Aim(At.X, At.Y, Ground + Tuning->BossSweepHeight);
	const FVector Middle = (Aim - Start).GetSafeNormal();
	const uint32 Volley = Projectiles->NewVolley();
	for (int32 Index = 0; Index < Tuning->BossSweepSlugs; ++Index)
	{
		const float Angle = (Index - (Tuning->BossSweepSlugs - 1) * 0.5f) * Tuning->BossSweepSpacing;
		Projectiles->Fire(this, Start, Middle.RotateAngleAxis(Angle, FVector::UpVector) * Tuning->BossSweepSpeed, Tuning->BossSweepDamage, 20.f, 0.4f, EGPShot::Fin, Start, Volley);
	}
	UGPAudio::PlayAt(this, EGPSound::EnemyShot, Start, 0.7f);
}

void AGPShadow::CancelWindUp()
{
	BossChooser.Cancel();
	if (bHasSlot)
	{
		if (UGPDirectorSubsystem* Director = GetWorld()->GetSubsystem<UGPDirectorSubsystem>())
		{
			Director->ReleaseSlot(this, GetWorld()->GetTimeSeconds());
		}
		bHasSlot = false;
	}
	PendingTwinShot = -1.0;
	ActionUntil = -1.0;
}

void AGPShadow::Stagger(float Duration)
{
	if (State == EGPShadowState::Dead || State == EGPShadowState::Rising || State == EGPShadowState::Transition)
	{
		return;
	}
	const bool bLinked = BossChooser.HasQueued(GetWorld()->GetTimeSeconds());
	CancelWindUp();
	DropGuard();
	SetState(EGPShadowState::Staggered);
	StateEnd = StateStart + (Kind == EGPShadowKind::Boss ? Tuning->StaggerBoss : Duration);
	if (bLinked)
	{
		// The parry broke the pair: it does not get to start over any sooner for it.
		NextAttackTime = FMath::Max(NextAttackTime, StateEnd + 0.5);
	}
	Look.Restart(EGPClip::Stagger, false);
	if (AAIController* AI = Cast<AAIController>(GetController()))
	{
		AI->StopMovement();
	}
}

void AGPShadow::Flinch(float Duration)
{
	if (Kind == EGPShadowKind::Boss)
	{
		return; // the thunderclap flinches standard Shadows only
	}
	const double Now = GetWorld()->GetTimeSeconds();
	FlinchEnd = FMath::Max(FlinchEnd, Now + Duration);
	Look.Jolt(6.f, 0.f); // the clap pushes everyone back on their heels
	LastImpulseFrame = GFrameCounter;
	if (State == EGPShadowState::WindingUp)
	{
		// The thunderclap cancels a wind-up that has not fired (section 7).
		CancelWindUp();
		SetState(EGPShadowState::Recovering);
		StateEnd = Now + Duration;
	}
}

void AGPShadow::OnDamaged(int32 Amount, AActor* Instigator)
{
	LastHitAmount = Amount; // the killing hit sets how hard the death reaction throws the body
	// Every hit lands on the body: it jolts back from the shot, twisted toward the side it came
	// from, and swings home. Bigger hits jolt harder; the Boss barely rocks.
	if (!Health->IsDead() && Amount > 0)
	{
		const float Weight = Kind == EGPShadowKind::Boss ? 0.45f : 1.f;
		const float Back = FMath::Clamp(5.f + Amount * 0.12f, 6.f, 16.f) * Weight;
		float Side = FMath::FRandRange(-1.f, 1.f);
		if (Instigator)
		{
			Side = FVector::DotProduct((Instigator->GetActorLocation() - GetActorLocation()).GetSafeNormal2D(), GetActorRightVector()) >= 0.f ? 1.f : -1.f;
		}
		Look.Jolt(Back, Side * Back * 0.6f);
		LastImpulseFrame = GFrameCounter;
	}
	if (Kind == EGPShadowKind::Boss)
	{
		HurtBy[Health->WasLastHitCannon() ? 0 : State == EGPShadowState::WindingUp ? 1 : State == EGPShadowState::Moving ? 3 : 2] += Amount;
		// The Hand Cannon goes through a guard and knocks it down; the Finger Gun, again and again,
		// brings it up, but only while it is free to raise its arm.
		if (Health->WasLastHitCannon())
		{
			DropGuard();
		}
		else
		{
			Guard.OnHit(GetWorld()->GetTimeSeconds(), State == EGPShadowState::Moving);
		}
	}
	if (Kind != EGPShadowKind::Boss || bPhaseTwo || Health->IsDead() || Health->GetCurrent() * 2 > Health->GetMax())
	{
		return;
	}
	// 50%: the Boss shudders, untouchable, pushes the player gently back, cancels its wind-up.
	bPhaseTwo = true;
	CancelWindUp();
	DropGuard();
	SetState(EGPShadowState::Transition);
	StateEnd = StateStart + Tuning->BossTransition;
	Health->SetInvulnerable(true);
	GetCharacterMovement()->MaxWalkSpeed = 650.f;
	// It stands for this. It used to go on along the path it was on, gliding.
	if (AAIController* AI = Cast<AAIController>(GetController()))
	{
		AI->StopMovement();
	}
	UGPAudio::PlayAt(this, EGPSound::WindUpBoss, GetActorLocation(), 0.7f);
	if (ACharacter* Player = Cast<ACharacter>(GetPlayer()))
	{
		const FVector Away = (Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		if (FVector::Dist(Player->GetActorLocation(), GetActorLocation()) < 1200.f)
		{
			Player->LaunchCharacter(Away * 700.f + FVector(0, 0, 200), true, false);
		}
	}
}

void AGPShadow::OnDied(AActor* Killer)
{
	if (Kind == EGPShadowKind::Boss)
	{
		UE_LOG(LogGunParry, Log, TEXT("Boss %u: dead after %.1f s, %d attacks, %d guards; hurt by the Hand Cannon %d, winding up %d, open %d, between attacks %d"), AttackSeed, GetWorld()->GetTimeSeconds() - RisenAt, BossChooser.GetMade(), GuardsRaised, HurtBy[0], HurtBy[1], HurtBy[2], HurtBy[3]);
	}
	CancelWindUp();
	SetState(EGPShadowState::Dead);
	GetCharacterMovement()->DisableMovement();
	SetActorEnableCollision(false);
	UGPAudio::PlayAt(this, EGPSound::InkBurst, GetActorLocation());
	if (UGPDirectorSubsystem* Director = GetWorld()->GetSubsystem<UGPDirectorSubsystem>())
	{
		Director->OnShadowKilled(this, Killer);
	}
	// A burst of ink, and the eyes' light streaks into the player (section 14: the reward is the
	// dead Shadow's light, in its color).
	if (UGPEffectsSubsystem* Effects = GetWorld()->GetSubsystem<UGPEffectsSubsystem>())
	{
		Effects->Play(EGPEffect::InkSplash, GetActorLocation() + FVector(0, 0, 20), GP::EPaletteColor::Ink, Kind == EGPShadowKind::Boss ? 420.f : 260.f);
		const FVector Eyes = Look.Head->GetComponentLocation();
		switch (Kind)
		{
		case EGPShadowKind::RedEye: Effects->Streak(Eyes, GP::EPaletteColor::Crimson, 0.94f); break;
		case EGPShadowKind::GreenEye: Effects->Streak(Eyes, GP::EPaletteColor::Emerald, 1.06f); break;
		case EGPShadowKind::Boss:
			Effects->Streak(Eyes + FVector(0, 8, 0), GP::EPaletteColor::Crimson, 0.8f);
			Effects->Streak(Eyes - FVector(0, 8, 0), GP::EPaletteColor::Emerald, 0.f);
			break;
		}
	}
	// The death reaction (UpdateDeath): the killing shot throws the body back (harder from the Hand
	// Cannon), it buckles and folds as the Death clip plays, then melts into a pool of ink.
	DeathTime = GetWorld()->GetTimeSeconds();
	DeathStart = GetActorLocation();
	const bool bHeavy = LastHitAmount >= 100;
	DeathDirection = Killer ? (GetActorLocation() - Killer->GetActorLocation()).GetSafeNormal2D() : -GetActorForwardVector();
	const float Wanted = bHeavy ? 70.f : 40.f;
	// Never through a wall: stop short of whatever is behind.
	FHitResult Wall;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(GPDeathSlide), false, this);
	DeathSlide = GetWorld()->LineTraceSingleByChannel(Wall, DeathStart, DeathStart + DeathDirection * (Wanted + 45.f), ECC_WorldStatic, Query)
		? FMath::Max(0.f, Wall.Distance - 45.f) : Wanted;
	const float Side = Killer && FVector::DotProduct((Killer->GetActorLocation() - GetActorLocation()).GetSafeNormal2D(), GetActorRightVector()) >= 0.f ? 1.f : -1.f;
	Look.Jolt(bHeavy ? 26.f : 18.f, Side * (bHeavy ? 14.f : 9.f));
	LastImpulseFrame = GFrameCounter;
	bDeathPooled = false;
	// Three ways to fall: thrown off its feet by the Hand Cannon, else over backwards or folding at the knees, in
	// turn (its own attack count, not chance: a run replays the same).
	Look.Restart(bHeavy ? EGPClip::DeathThrown : (AttackSeed + static_cast<uint32>(LastHitAmount)) % 2 == 0 ? EGPClip::Death : EGPClip::DeathFold, false);
	SetLifeSpan(0.8f);
}

void AGPShadow::UpdateDeath(float DeltaTime)
{
	const float Since = static_cast<float>(GetWorld()->GetTimeSeconds() - DeathTime);
	// Thrown back fast, slowing as it goes (the first quarter second).
	const float Out = 1.f - FMath::Square(1.f - FMath::Clamp(Since / 0.25f, 0.f, 1.f));
	SetActorLocation(DeathStart + DeathDirection * (DeathSlide * Out));
	// Down by 0.4 s, it melts: spreads and flattens into ink, sinking so it never floats.
	const float Melt = FMath::Clamp((Since - ShadowMeltAt) / 0.36f, 0.f, 1.f);
	Look.Body->SetRelativeScale3D(FVector(1.f + 0.25f * Melt, 1.f + 0.25f * Melt, 1.f - 0.85f * Melt * Melt));
	// The dead look at nothing and stand on nothing; once it melts the legs are the clip's alone.
	Look.bPlanted = false;
	Look.bFeet = Since < ShadowMeltAt;
	Look.LookAt(Look.LookTarget, 0.f, DeltaTime);
	Look.SetPose(0.f, 0.f, 30.f * Melt, DeltaTime);
	Look.ShadeFloor(1.f - Melt * Melt);
	if (!bDeathPooled && Since >= ShadowMeltAt)
	{
		// A second, smaller splash low down as the body gives way. Effect cards face the camera, so
		// close by it would stand up in front of the player like a wall of ink: skipped within
		// 3.5 m (the motion check's frames showed it).
		bDeathPooled = true;
		const APawn* Player = GetPlayer();
		const bool bClose = Player && FVector::DistSquared(Player->GetActorLocation(), GetActorLocation()) < FMath::Square(350.f);
		if (UGPEffectsSubsystem* Effects = GetWorld()->GetSubsystem<UGPEffectsSubsystem>(); Effects && !bClose)
		{
			Effects->Play(EGPEffect::InkSplash, GetActorLocation() - FVector(0, 0, 80), GP::EPaletteColor::Ink, Kind == EGPShadowKind::Boss ? 240.f : 140.f);
		}
	}
}

void AGPShadow::UpdateFootsteps()
{
	// Every travelling clip lands a foot at a quarter and three quarters of its loop
	// (Tools/blender/shadow_anim.py): a step sound on each, from the Shadow's feet, close by only.
	const bool bStepping = State != EGPShadowState::Rising && FGPShadowLook::IsTravel(Look.Current);
	const double Phase = bStepping ? Look.GetPhase() : -1.0;
	if (Phase >= 0.0 && LastStepPhase >= 0.0)
	{
		const auto Crossed = [this, Phase](double Contact)
		{
			return LastStepPhase <= Phase ? (LastStepPhase < Contact && Phase >= Contact) : (LastStepPhase < Contact || Phase >= Contact);
		};
		const APawn* Player = GetPlayer();
		if ((Crossed(0.25) || Crossed(0.75)) && Player && FVector::DistSquared(Player->GetActorLocation(), GetActorLocation()) < FMath::Square(2200.f))
		{
			// A small, fixed variation per step (no random numbers: the run must replay the same).
			++Steps;
			const float Vary = 0.04f * static_cast<float>(Steps % 3) - 0.04f;
			const float Pitch = (Kind == EGPShadowKind::Boss ? 0.72f : Kind == EGPShadowKind::GreenEye ? 1.08f : 1.f) + Vary;
			UGPAudio::PlayAt(this, EGPSound::Step, GetActorLocation() - FVector(0, 0, 60), Pitch, Kind == EGPShadowKind::Boss ? 0.95f : 0.6f);
		}
	}
	LastStepPhase = Phase;
}

EGPClip AGPShadow::WindUpClip() const
{
	switch (Kind)
	{
	case EGPShadowKind::RedEye: return EGPClip::WindUpRed;
	case EGPShadowKind::GreenEye: return EGPClip::WindUpGreen;
	default: break;
	}
	switch (BossAttack)
	{
	case EGPBossAttack::Twin: return EGPClip::WindUpBossTwin;
	case EGPBossAttack::Lunge: return EGPClip::WindUpBossLunge;
	case EGPBossAttack::Held: return EGPClip::WindUpBossHeld;
	case EGPBossAttack::Sweep: return EGPClip::WindUpBossSweep;
	default: return EGPClip::WindUpBoss;
	}
}

void AGPShadow::UpdateLook(double Now, float DeltaTime)
{
	// One clip at a time, chosen from the state, each flowing into the next (FGPShadowLook, Tools/blender/shadow_anim.py).
	// Posture on top: Red Eyes hunch a little; Green Eyes turn side-on while they aim.
	const bool bAiming = State == EGPShadowState::WindingUp || Now < ActionUntil;
	const float Hunch = Kind == EGPShadowKind::RedEye ? 5.f : 0.f; // in the spine, on top of what it performs
	const float Side = Kind == EGPShadowKind::GreenEye && bAiming ? 25.f : 0.f;
	const float Speed = GetVelocity().Size2D();
	// They always face the player, so the legs go their own way: forward, back or sideways.
	const FVector Velocity = GetActorTransform().InverseTransformVectorNoScale(GetVelocity());
	const float Size = GetActorScale3D().Z;
	if (Kind == EGPShadowKind::GreenEye && bAiming && Speed > 60.f && State != EGPShadowState::Staggered)
	{
		Look.PlayTravel(Velocity, true, Size); // Green Eyes aim and shoot on the run
	}
	else if (State == EGPShadowState::Staggered)
	{
		// The whole of it, however long this one reels.
		Look.Play(EGPClip::Stagger, false, Look.GetLength(EGPClip::Stagger) / FMath::Max(0.1f, static_cast<float>(StateEnd - StateStart)));
	}
	else if (State == EGPShadowState::Rising)
	{
		Look.Play(EGPClip::Rise, false, Look.GetLength(EGPClip::Rise) / static_cast<float>(ShadowRiseTime));
	}
	else if (State == EGPShadowState::Transition)
	{
		Look.Play(EGPClip::Transition, true); // the Boss shudders through its 50% transition
	}
	else if (State == EGPShadowState::WindingUp)
	{
		// The clip is timed to end exactly on the strike, whatever the wind-up's length.
		const EGPClip Clip = WindUpClip();
		Look.Play(Clip, false, Look.GetLength(Clip) / FMath::Max(0.05f, static_cast<float>(WindUp)));
	}
	else if (IsGuarding())
	{
		Look.Play(EGPClip::GuardBoss, false);
	}
	else if (Now < FlinchEnd && Speed <= 60.f)
	{
		Look.Play(EGPClip::Hurt, false);
	}
	else if (ActionClip == EGPClip::ShootBoss && Speed > 60.f && Now < ActionUntil && Now > ActionUntil - Look.GetLength(ActionClip) + ShadowShotHeld)
	{
		Look.PlayTravel(Velocity, true, Size); // already on its way again, the arm still out
	}
	else if (Now < ActionUntil)
	{
		Look.Play(ActionClip, false, 1.f, ActionClip == EGPClip::Point ? 1.f : 0.f);
	}
	else
	{
		if (Speed > 60.f)
		{
			Look.PlayTravel(Velocity, false, Size);
		}
		else
		{
			// Each picks the loop up somewhere else, by where it stands, so that no two sway together.
			const FVector At = GetActorLocation();
			Look.Play(Kind == EGPShadowKind::Boss ? EGPClip::IdleBoss : EGPClip::Idle, true, 1.f, static_cast<float>(FMath::Frac(At.X * 0.0137 + At.Y * 0.0071)));
		}
	}
	const bool bOnFeet = !GetCharacterMovement()->IsFalling() && (Speed <= 60.f || FGPShadowLook::IsTravel(Look.Current)) && State != EGPShadowState::Rising;
	// Its feet stay where they come down in everything it does on the ground, unless it is thrown along faster
	// than anyone could step.
	const bool bPlant = !GetCharacterMovement()->IsFalling() && State != EGPShadowState::Rising && State != EGPShadowState::Dead
		&& (FGPShadowLook::IsTravel(Look.Current) || Speed < ShadowStepSpeed * Size);
	Look.Carry(Velocity, bOnFeet, bPlant, DeltaTime, Size);
	// The eyes stay on the player, but for a body that is reeling: what makes it look alive and not posed.
	if (const APawn* Prey = GetPlayer())
	{
		const float Watch = State == EGPShadowState::Staggered || Now < FlinchEnd ? 0.f : State == EGPShadowState::Transition ? 0.25f : 0.75f;
		Look.LookAt(Prey->GetPawnViewLocation(), Watch, DeltaTime);
	}
	Look.SetPose(Hunch, Side, RiseLower, DeltaTime);
	Look.ShadeFloor(1.f - FMath::Clamp(RiseLower / 120.f, 0.f, 1.f));
}
