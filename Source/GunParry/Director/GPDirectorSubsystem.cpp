// Copyright 2026-2027 Cinqic. All rights reserved.

#include "Director/GPDirectorSubsystem.h"

#include "Combat/GPHealthComponent.h"
#include "Combat/GPProjectileSubsystem.h"
#include "Combat/GPWeaponComponent.h"
#include "Data/GPTuning.h"
#include "Director/GPWaveRow.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GPCore/GPRules.h"
#include "GPGameInstance.h"
#include "GunParry.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "NavMesh/RecastNavMesh.h"
#include "NavigationPath.h"
#include "Player/GPCharacter.h"
#include "Run/GPRunSubsystem.h"

#include <algorithm>

namespace
{
	const FName DirectorPoolTag(TEXT("InkPool"));
	constexpr int32 DirectorSeed = 1129;           // the same wave script every run (section 9)
	constexpr double DirectorSpawnGap = 0.35;     // between two Shadows rising in one wave
	constexpr float DirectorPoolClearance = 200.f; // a pool is free once no living Shadow stands within 2 m of it
	constexpr int32 DirectorParryTries = 3;       // onboarding lets the player continue after three tries
}

bool UGPDirectorSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

TStatId UGPDirectorSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGPDirectorSubsystem, STATGROUP_Tickables);
}

void UGPDirectorSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	const UGPGameInstance* GameInstance = Cast<UGPGameInstance>(InWorld.GetGameInstance());
	if (!GameInstance)
	{
		return;
	}
	Tuning = GameInstance->GetTuning();
	if (Tuning)
	{
		Endless = Tuning->GetEndlessRule();
	}
	if (const UDataTable* Table = GameInstance->GetWaveTable())
	{
		FString Error;
		if (!ReadWaveTable(*Table, Rows, Error))
		{
			UE_LOG(LogGunParry, Error, TEXT("Wave table: %s"), *Error);
			Rows.clear();
		}
	}
	for (TActorIterator<AActor> It(&InWorld); It; ++It)
	{
		if (It->ActorHasTag(DirectorPoolTag))
		{
			Pools.Add(*It);
		}
	}
	bBegun = true;
	// The navigation mesh is generated at runtime; make sure it exists and is built.
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&InWorld);
	ANavigationData* NavData = Nav ? Nav->GetDefaultNavDataInstance(FNavigationSystem::ECreateIfMissing::Create) : nullptr;
	if (Nav && NavData)
	{
		Nav->Build();
	}
	UE_LOG(LogGunParry, Log, TEXT("Director: navigation system %s, nav data %s"), Nav ? TEXT("present") : TEXT("missing"), NavData ? *NavData->GetName() : TEXT("missing"));
	UE_LOG(LogGunParry, Log, TEXT("Director: %d ink pools, %d waves in the table"), Pools.Num(), static_cast<int32>(Rows.size()));
}

bool UGPDirectorSubsystem::ReadWaveTable(const UDataTable& Table, std::vector<GP::Waves::FWave>& OutRows, FString& OutError)
{
	OutRows.clear();
	for (const TPair<FName, uint8*>& Pair : Table.GetRowMap())
	{
		const FString Name = Pair.Key.ToString();
		if (!Name.IsNumeric())
		{
			OutError = FString::Printf(TEXT("row '%s' is not a wave number"), *Name);
			return false;
		}
		const FGPWaveRow* Row = reinterpret_cast<const FGPWaveRow*>(Pair.Value);
		GP::Waves::FWave W;
		W.Wave = FCString::Atoi(*Name);
		W.Bosses = Row->Bosses;
		W.Red = Row->Red;
		W.Green = Row->Green;
		W.MaxAlive = Row->MaxAlive;
		W.AttackSlots = Row->AttackSlots;
		OutRows.push_back(W);
	}
	std::sort(OutRows.begin(), OutRows.end(), [](const GP::Waves::FWave& A, const GP::Waves::FWave& B) { return A.Wave < B.Wave; });
	return true;
}

GP::Waves::FWave UGPDirectorSubsystem::GetWave(int32 Number) const
{
	return GP::Waves::WaveFor(Number, Rows, Endless);
}

int32 UGPDirectorSubsystem::GetAliveCount() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<AGPShadow>& Shadow : Shadows)
	{
		Count += Shadow.IsValid() && Shadow->IsAlive() ? 1 : 0;
	}
	return Count;
}

AGPShadow* UGPDirectorSubsystem::GetLivingBoss() const
{
	for (const TWeakObjectPtr<AGPShadow>& Shadow : Shadows)
	{
		if (Shadow.IsValid() && Shadow->IsAlive() && Shadow->GetKind() == EGPShadowKind::Boss)
		{
			return Shadow.Get();
		}
	}
	return nullptr;
}

void UGPDirectorSubsystem::ClearArena()
{
	for (const TWeakObjectPtr<AGPShadow>& Shadow : Shadows)
	{
		if (Shadow.IsValid())
		{
			Shadow->Destroy();
		}
	}
	if (UGPProjectileSubsystem* Projectiles = GetWorld()->GetSubsystem<UGPProjectileSubsystem>())
	{
		Projectiles->Clear();
	}
	Shadows.Reset();
	SlotHolders.Reset();
	ShadowWave.Reset();
	WaveRemaining.Reset();
	Queue.Reset();
}

void UGPDirectorSubsystem::StartRun(bool bWithOnboarding)
{
	ClearArena();
	Rng.Initialize(DirectorSeed);
	Wave = 0;
	Kills = 0;
	BossesKilled = 0;
	BossesSpawned = 0;
	bWaveHasBoss = false;
	LastWindUpStart = -1e9;
	ZeroAmmoSince = -1.0;
	WaitingForPoolSince = -1.0;
	ParryTries = 0;
	bPlayerMoved = bPlayerLooked = bFingerHit = bSlowMoShown = false;
	bPaused = false;
	const double Now = GetWorld()->GetTimeSeconds();
	NextSpawnTime = Now;
	if (bWithOnboarding)
	{
		SetStage(EStage::LearnShoot, Now);
		Spawn(EGPShadowKind::RedEye, true);
	}
	else
	{
		SetStage(EStage::Waves, Now);
		NextWaveTime = Now + 1.0;
		// Stress tests (Appendix C): -GPStartWave=20 starts every run at that wave.
		int32 StartAt = 1;
		if (FParse::Value(FCommandLine::Get(), TEXT("-GPStartWave="), StartAt) && StartAt > 1)
		{
			Wave = StartAt - 1;
		}
	}
}

void UGPDirectorSubsystem::SetStage(EStage NewStage, double Now)
{
	Stage = NewStage;
	StageStart = Now;
}

void UGPDirectorSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	if (!bBegun || bPaused || !World || !Tuning)
	{
		return;
	}
	Shadows.RemoveAll([](const TWeakObjectPtr<AGPShadow>& S) { return !S.IsValid(); });
	SlotHolders.RemoveAll([](const TWeakObjectPtr<AGPShadow>& S) { return !S.IsValid() || !S->IsAlive(); });
	const double Now = World->GetTimeSeconds();
	if (!bNavReported && Now > 5.0)
	{
		bNavReported = true;
		UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
		const ARecastNavMesh* Recast = Nav ? Cast<ARecastNavMesh>(Nav->GetDefaultNavDataInstance()) : nullptr;
		const UNavigationPath* Path = Nav ? UNavigationSystemV1::FindPathToLocationSynchronously(World, FVector(0, -500, 100), FVector(-1650, 1150, 100)) : nullptr;
		UE_LOG(LogGunParry, Log, TEXT("Director: navmesh %d tiles; test path across the arena %s (%d points)"), Recast ? Recast->GetNavMeshTilesCount() : -1,
			Path && Path->IsValid() ? TEXT("found") : TEXT("not found"), Path ? Path->PathPoints.Num() : 0);
	}
	if (Stage == EStage::Waves)
	{
		TickWaves(Now);
	}
	else if (IsOnboarding())
	{
		TickOnboarding(Now);
	}
}

void UGPDirectorSubsystem::StartWave(int32 Number)
{
	Wave = Number;
	const GP::Waves::FWave W = GetWave(Number);
	bWaveHasBoss = W.Bosses > 0;
	// The Boss rises first; then the Red and Green Eyes in a seeded order.
	TArray<EGPShadowKind> Standard;
	for (int32 Index = 0; Index < W.Red; ++Index) Standard.Add(EGPShadowKind::RedEye);
	for (int32 Index = 0; Index < W.Green; ++Index) Standard.Add(EGPShadowKind::GreenEye);
	for (int32 Index = Standard.Num() - 1; Index > 0; --Index)
	{
		Standard.Swap(Index, Rng.RandRange(0, Index));
	}
	for (int32 Index = 0; Index < W.Bosses; ++Index) Queue.Add(EGPShadowKind::Boss);
	Queue.Append(Standard);
	WaveRemaining.Add(Number, W.Bosses + W.Red + W.Green);
	{
		uint32 Hash = GetTypeHash(Number);
		for (int32 Index = Queue.Num() - (W.Bosses + Standard.Num()); Index < Queue.Num(); ++Index)
		{
			Hash = HashCombine(Hash, GetTypeHash(static_cast<uint8>(Queue[Index])));
		}
		if (ReplayReference.IsValidIndex(Number - 1))
		{
			++ReplayCompared;
			if (ReplayReference[Number - 1] != Hash)
			{
				++ReplayMismatches;
				UE_LOG(LogGunParry, Error, TEXT("Director: wave %d spawn order differs from the first run"), Number);
			}
		}
		else if (ReplayReference.Num() == Number - 1)
		{
			ReplayReference.Add(Hash);
		}
	}
	UE_LOG(LogGunParry, Log, TEXT("Director: wave %d (%d Boss, %d Red, %d Green, %d alive at once, %d slots)"), Number, W.Bosses, W.Red, W.Green, W.MaxAlive, W.AttackSlots);
	if (UGPRunSubsystem* Run = GetWorld()->GetSubsystem<UGPRunSubsystem>())
	{
		Run->OnWaveStarted(Number, W.Bosses + W.Red + W.Green);
	}
}

void UGPDirectorSubsystem::TickWaves(double Now)
{
	const int32 Alive = GetAliveCount();
	// The next wave rises when two or fewer remain (after a 2 s beat), or 4 s after a Boss wave ends.
	if (Queue.IsEmpty() && NextWaveTime < 0.0)
	{
		if (bWaveHasBoss ? Alive == 0 : Alive <= Tuning->SurgeAlive)
		{
			NextWaveTime = Now + (bWaveHasBoss ? Tuning->BossBreather : Tuning->SurgeDelay);
		}
	}
	if (NextWaveTime >= 0.0 && Now >= NextWaveTime)
	{
		NextWaveTime = -1.0;
		StartWave(Wave + 1);
	}

	// The zero-ammo rule: empty for 5 s with no Green Eye alive -> the next spawn is a Green Eye.
	const AGPCharacter* Player = Cast<AGPCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const bool bEmpty = Player && Player->GetWeapon()->GetMagazine() == 0 && Player->GetWeapon()->GetReserve() == 0;
	ZeroAmmoSince = bEmpty ? (ZeroAmmoSince < 0.0 ? Now : ZeroAmmoSince) : -1.0;
	bool bGreenAlive = false;
	for (const TWeakObjectPtr<AGPShadow>& Shadow : Shadows)
	{
		bGreenAlive |= Shadow.IsValid() && Shadow->IsAlive() && Shadow->GetKind() == EGPShadowKind::GreenEye;
	}
	const bool bNeedGreen = ZeroAmmoSince >= 0.0 && Now - ZeroAmmoSince >= Tuning->ZeroAmmoDelay && !bGreenAlive;

	const int32 MaxAlive = GetWave(FMath::Max(1, Wave)).MaxAlive;
	if ((Queue.IsEmpty() && !bNeedGreen) || Alive >= MaxAlive || Now < NextSpawnTime)
	{
		return;
	}
	EGPShadowKind Kind = Queue.IsEmpty() ? EGPShadowKind::GreenEye : Queue[0];
	if (bNeedGreen && Kind != EGPShadowKind::GreenEye)
	{
		const int32 GreenIndex = Queue.IndexOfByKey(EGPShadowKind::GreenEye);
		if (GreenIndex != INDEX_NONE)
		{
			Queue.RemoveAt(GreenIndex);
			Queue.Insert(Kind, 0);
		}
		Kind = EGPShadowKind::GreenEye;
	}
	// A pool out of sight; after SpawnFallback seconds of none, any pool (section 9).
	if (WaitingForPoolSince < 0.0)
	{
		WaitingForPoolSince = Now;
	}
	const bool bAnywhere = Now - WaitingForPoolSince >= Tuning->SpawnFallback;
	if (!PickPool(bAnywhere))
	{
		return;
	}
	if (Spawn(Kind, bAnywhere))
	{
		WaitingForPoolSince = -1.0;
		NextSpawnTime = Now + DirectorSpawnGap;
		if (!Queue.IsEmpty())
		{
			Queue.RemoveAt(0);
		}
		else
		{
			WaveRemaining.FindOrAdd(Wave) += 1; // an extra Green Eye from the zero-ammo rule
		}
		ZeroAmmoSince = -1.0;
	}
}

const AActor* UGPDirectorSubsystem::PickPool(bool bAnywhere) const
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Player)
	{
		return nullptr;
	}
	const AActor* Best = nullptr;
	float BestDistance = -1.f;
	for (const TWeakObjectPtr<AActor>& Pool : Pools)
	{
		if (!Pool.IsValid())
		{
			continue;
		}
		const float Distance = FVector::Dist(Pool->GetActorLocation(), Player->GetActorLocation());
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(GPSpawnSight), false, Player);
		const bool bHidden = GetWorld()->LineTraceSingleByChannel(Hit, Player->GetActorLocation() + FVector(0, 0, 64),
			Pool->GetActorLocation() + FVector(0, 0, 100), ECC_Visibility, Params);
		const bool bInBand = Distance >= Tuning->SpawnDistanceMin && Distance <= Tuning->SpawnDistanceMax;
		if (!bAnywhere && !(bInBand && bHidden))
		{
			continue;
		}
		if (bAnywhere && Distance < Tuning->SpawnDistanceMin * 0.6f)
		{
			continue; // never right next to the player
		}
		// Never onto a Shadow still standing in the pool (one rising, or one that has not walked off
		// yet): two capsules spawned on the same point cannot push apart and both stay stuck.
		bool bOccupied = false;
		for (const TWeakObjectPtr<AGPShadow>& Shadow : Shadows)
		{
			bOccupied |= Shadow.IsValid() && Shadow->IsAlive() && FVector::Dist2D(Shadow->GetActorLocation(), Pool->GetActorLocation()) < DirectorPoolClearance;
		}
		if (bOccupied)
		{
			continue;
		}
		// Among the qualifying pools, a seeded pick weighted toward farther ones keeps directions varied.
		const float Score = Distance * (0.75f + 0.5f * FMath::Frac(FMath::Sin(Distance + Wave * 12.9898f) * 43758.5453f));
		if (Score > BestDistance)
		{
			Best = Pool.Get();
			BestDistance = Score;
		}
	}
	return Best;
}

AGPShadow* UGPDirectorSubsystem::Spawn(EGPShadowKind Kind, bool bAnywhere)
{
	UWorld* World = GetWorld();
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const AActor* Pool = PickPool(bAnywhere);
	if (!Player || !Pool)
	{
		Pool = Pools.IsEmpty() ? nullptr : Pools[0].Get();
		if (!Player || !Pool)
		{
			return nullptr;
		}
	}
	const FVector Location = Pool->GetActorLocation() + FVector(0, 0, 100);
	const FTransform Transform(FRotator(0, (Player->GetActorLocation() - Location).Rotation().Yaw, 0), Location);
	AGPShadow* Shadow = World->SpawnActorDeferred<AGPShadow>(AGPShadow::StaticClass(), Transform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (!Shadow)
	{
		return nullptr;
	}
	const float Scale = Stage == EStage::Waves
		? GP::Rules::ShadowHealthMultiplier(Wave, Tuning->HealthScalePerWave, Tuning->HealthScaleAfterWave, Tuning->HealthScaleMax) : 1.f;
	Shadow->Init(Kind, Scale, BossesKilled, Kind == EGPShadowKind::Boss ? static_cast<uint32>(Wave * 8 + BossesSpawned++ % 8) : 0u);
	UGameplayStatics::FinishSpawningActor(Shadow, Transform);
	Shadows.Add(Shadow);
	ShadowWave.Add(Shadow, Wave);
	return Shadow;
}

bool UGPDirectorSubsystem::IsOnScreen(const AActor* Actor) const
{
	const APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);
	if (!PlayerController || !Actor)
	{
		return true;
	}
	FVector2D Screen;
	int32 Width = 0, Height = 0;
	PlayerController->GetViewportSize(Width, Height);
	return PlayerController->ProjectWorldLocationToScreen(Actor->GetActorLocation(), Screen, false)
		&& Screen.X >= 0 && Screen.Y >= 0 && Screen.X <= Width && Screen.Y <= Height;
}

bool UGPDirectorSubsystem::CanAttack(const AGPShadow* Shadow) const
{
	// Onboarding: the first Red Eye waits until the player has moved and looked around, and nothing
	// attacks during the "READY" beat.
	if (Stage == EStage::LearnShoot)
	{
		return bPlayerMoved && bPlayerLooked && GetWorld()->GetTimeSeconds() - StageStart > 4.0;
	}
	return Stage != EStage::Ready && Stage != EStage::Idle;
}

bool UGPDirectorSubsystem::TryTakeSlot(AGPShadow* Shadow, double Now)
{
	if (!Tuning || !Shadow)
	{
		return false;
	}
	if (SlotHolders.Num() >= GetAttackSlotsTotal() || Now - LastWindUpStart < Tuning->WindUpSpacing)
	{
		return false;
	}
	if (!IsOnScreen(Shadow))
	{
		int32 OffScreen = 0;
		for (const TWeakObjectPtr<AGPShadow>& Holder : SlotHolders)
		{
			OffScreen += Holder.IsValid() && !IsOnScreen(Holder.Get()) ? 1 : 0;
		}
		if (OffScreen >= Tuning->OffscreenWindUps)
		{
			return false;
		}
	}
	SlotHolders.Add(Shadow);
	LastWindUpStart = Now;
	return true;
}

void UGPDirectorSubsystem::ReleaseSlot(AGPShadow* Shadow, double Now)
{
	SlotHolders.Remove(Shadow);
}

void UGPDirectorSubsystem::OnWindUpStarted(AGPShadow* Shadow, double Now)
{
	if (Stage == EStage::LearnShoot || (Stage == EStage::LearnParry && !bSlowMoShown))
	{
		// The first wind-up of the onboarding plays in slow motion (section 4).
		SetStage(EStage::LearnParry, Now);
		bSlowMoShown = true;
		UGameplayStatics::SetGlobalTimeDilation(this, 0.35f);
		FTimerHandle Restore;
		GetWorld()->GetTimerManager().SetTimer(Restore, [this]() { UGameplayStatics::SetGlobalTimeDilation(this, 1.f); }, 0.5f * 0.35f, false);
	}
	else if (Stage == EStage::LearnParry)
	{
		++ParryTries;
	}
}

void UGPDirectorSubsystem::OnShadowKilled(AGPShadow* Shadow, AActor* Killer)
{
	++Kills;
	SlotHolders.Remove(Shadow);
	if (Shadow->GetKind() == EGPShadowKind::Boss)
	{
		++BossesKilled;
	}
	if (UGPRunSubsystem* Run = GetWorld()->GetSubsystem<UGPRunSubsystem>())
	{
		Run->BeforeKillReward(Shadow, Killer);
	}
	AGPCharacter* Player = Cast<AGPCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (Player)
	{
		Player->OnShadowKilled(Shadow); // its eye light streaks into the player: the reward
	}
	if (UGPRunSubsystem* Run = GetWorld()->GetSubsystem<UGPRunSubsystem>(); Run && !IsOnboarding())
	{
		Run->OnShadowKilled(Shadow, Killer);
	}
	if (const int32* ShadowsWave = ShadowWave.Find(Shadow))
	{
		int32& Remaining = WaveRemaining.FindOrAdd(*ShadowsWave);
		if (--Remaining == 0 && Stage == EStage::Waves)
		{
			if (UGPRunSubsystem* Run = GetWorld()->GetSubsystem<UGPRunSubsystem>())
			{
				Run->OnWaveCleared(*ShadowsWave);
			}
		}
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Stage == EStage::LearnShoot || Stage == EStage::LearnParry)
	{
		SetStage(EStage::LearnGreen, Now);
		Spawn(EGPShadowKind::GreenEye, true);
	}
	else if (Stage == EStage::LearnGreen)
	{
		SetStage(EStage::LearnRed, Now);
		Spawn(EGPShadowKind::RedEye, true);
	}
	else if (Stage == EStage::LearnRed)
	{
		SetStage(EStage::Ready, Now);
	}
}

void UGPDirectorSubsystem::TickOnboarding(double Now)
{
	if (Stage == EStage::LearnShoot || Stage == EStage::LearnParry)
	{
		// The first Red Eye survives the Finger Gun (it is there to teach the parry); the Hand
		// Cannon's 150 still kills it in one shot.
		for (const TWeakObjectPtr<AGPShadow>& Shadow : Shadows)
		{
			if (Shadow.IsValid() && Shadow->IsAlive() && Shadow->GetHealth()->GetCurrent() < 30)
			{
				Shadow->GetHealth()->Heal(Shadow->GetHealth()->GetMax());
			}
		}
	}
	if (Stage == EStage::LearnParry && ParryTries >= DirectorParryTries && GetAliveCount() > 0)
	{
		// Three tries without a parry: let the player continue rather than trap them.
		for (const TWeakObjectPtr<AGPShadow>& Shadow : Shadows)
		{
			if (Shadow.IsValid() && Shadow->IsAlive())
			{
				Shadow->GetHealth()->ApplyDamage(100000, nullptr);
			}
		}
	}
	if (Stage == EStage::Ready && Now - StageStart >= 2.0)
	{
		// "READY": health, ammo and timers reset and wave 1 begins; scoring starts here.
		if (UGPRunSubsystem* Run = GetWorld()->GetSubsystem<UGPRunSubsystem>())
		{
			Run->OnOnboardingFinished();
		}
		SetStage(EStage::Waves, Now);
		NextWaveTime = Now + 0.5;
	}
}

FString UGPDirectorSubsystem::GetPrompt() const
{
	switch (Stage)
	{
	case EStage::LearnShoot: return bFingerHit ? FString(TEXT("MOVE AND LOOK AROUND")) : FString(TEXT("SHOOT  ({Fire})"));
	case EStage::LearnParry: return TEXT("PRESS DEFEND ({Defend}) JUST BEFORE IT HITS\nTAP TO PARRY  -  HOLD TO BLOCK");
	case EStage::LearnGreen: return TEXT("GREEN EYES SHOOT FROM AFAR\nKILL THEM FOR AMMO  -  PARRY THEIR BOLTS");
	case EStage::LearnRed: return TEXT("KILL RED EYES FOR HEALTH\nBOUNCE OVER LOW WALLS  ({Bounce})");
	case EStage::Ready: return TEXT("READY");
	default: return FString();
	}
}
