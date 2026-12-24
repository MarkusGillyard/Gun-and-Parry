// Copyright 2026-2027 Cinqic. All rights reserved.

#include "Run/GPRunSubsystem.h"

#include "Audio/GPAudio.h"

#include "Combat/GPHealthComponent.h"
#include "Data/GPTuning.h"
#include "Director/GPDirectorSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GPCore/GPRules.h"
#include "GPCore/GPVersion.h"
#include "GPGameInstance.h"
#include "GunParry.h"
#include "Player/GPCharacter.h"
#include "Save/GPPlaytestLog.h"
#include "Save/GPProfile.h"
#include "Shadows/GPShadow.h"
#include "Combat/GPWeaponComponent.h"

namespace
{
	GP::Score::FParams RunParams(const UGPTuning* T)
	{
		GP::Score::FParams P;
		if (!T)
		{
			return P;
		}
		P.ComboKillSteps = T->ComboKillSteps;
		P.ComboParrySteps = T->ComboParrySteps;
		P.ComboPerStep = T->ComboPerStep;
		P.ComboCap = T->ComboCap;
		P.ComboTimer = T->ComboTimer;
		P.ComboBlockLoss = T->ComboBlockLoss;
		P.ComboDamageKeep = T->ComboDamageKeep;
		P.RageCharge = T->RageCharge;
		P.RageLockoutAfter = T->RageLockoutAfter;
		P.RageDuration = T->RageDuration;
		P.RagePerRageParry = T->RagePerRageParry;
		P.RageMaxDuration = T->RageMaxDuration;
		P.RageMultiplierStart = T->RageMultiplierStart;
		P.RageKillsPerStep = T->RageKillsPerStep;
		P.RageMultiplierPerStep = T->RageMultiplierPerStep;
		P.RageMultiplierPerRageParry = T->RageMultiplierPerRageParry;
		P.RageMultiplierCap = T->RageMultiplierCap;
		P.ScoreParry = T->ScoreParry;
		P.ScoreHeadshotKill = T->ScoreHeadshotKill;
		P.ScoreExtraParryKill = T->ScoreExtraParryKill;
		P.ScoreAirborneKill = T->ScoreAirborneKill;
		P.ScoreWaveClearPerWave = T->ScoreWaveClearPerWave;
		return P;
	}

	const UGPTuning* RunTuning(const UWorld* World)
	{
		const UGPGameInstance* GameInstance = World ? Cast<UGPGameInstance>(World->GetGameInstance()) : nullptr;
		return GameInstance ? GameInstance->GetTuning() : GetDefault<UGPTuning>();
	}

	UGPProfile* RunProfile(const UWorld* World)
	{
		const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		return GameInstance ? GameInstance->GetSubsystem<UGPProfile>() : nullptr;
	}
}

namespace
{
	GP::Playtest::EKind RunPlaytestKind(const AActor* Actor)
	{
		const AGPShadow* Shadow = Cast<AGPShadow>(Actor);
		if (!Shadow)
		{
			return GP::Playtest::EKind::Unknown;
		}
		return Shadow->GetKind() == EGPShadowKind::Boss ? GP::Playtest::EKind::Boss
			: Shadow->GetKind() == EGPShadowKind::GreenEye ? GP::Playtest::EKind::Green : GP::Playtest::EKind::Red;
	}
}

int32 UGPRunSubsystem::GetRulesetVersion() { return GP::RulesetVersion; }

bool UGPRunSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

TStatId UGPRunSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGPRunSubsystem, STATGROUP_Tickables);
}

double UGPRunSubsystem::Now() const
{
	return GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
}

void UGPRunSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Score.Advance(Now());
	if (Playtest.IsActive())
	{
		Playtest.Sample(PlaytestSample());
	}
	// Stress tests (Appendix C): -GPRageAlways keeps the meter full, so Rage runs back to back.
	static const bool bRageAlways = FParse::Param(FCommandLine::Get(), TEXT("GPRageAlways"));
	if (bRageAlways && IsScoring())
	{
		Score.FillMeter();
	}
	if (Score.IsRage())
	{
		Award(Achievements.OnRageMultiplier(Score.RageMultiplier()));
	}
}

void UGPRunSubsystem::Award(uint32 NewBits)
{
	if (NewBits == 0)
	{
		return;
	}
	UGPProfile* Profile = RunProfile(GetWorld());
	for (int32 Index = 0; Index < GP::Achievements::AchievementCount; ++Index)
	{
		if (NewBits & (1u << Index))
		{
			const GP::Achievements::EId Id = static_cast<GP::Achievements::EId>(Index);
			LastAchievement = UTF8_TO_TCHAR(GP::Achievements::Name(Id));
			LastAchievementReal = FPlatformTime::Seconds();
			UE_LOG(LogGunParry, Log, TEXT("Achievement: %s"), *LastAchievement);
		}
	}
	if (Profile)
	{
		Profile->Records.Achievements |= NewBits;
		Profile->SaveRecords();
	}
}

void UGPRunSubsystem::RegisterPlayer(AGPCharacter* Player)
{
	PlayerRef = Player;
	Start = Player->GetActorTransform();
}

void UGPRunSubsystem::BeginRun(bool bAllowOnboarding, bool bForceOnboarding)
{
	const double RealStart = FPlatformTime::Seconds();
	EndPlaytestNotes("restarted"); // a retry from the results screen has already ended its run
	UGPProfile* Profile = RunProfile(GetWorld());
	const bool bOnboarding = bForceOnboarding || (bAllowOnboarding && Profile && !Profile->Records.bOnboardingDone);
	Achievements.Unlocked = Profile ? Profile->Records.Achievements : Achievements.Unlocked;
	Achievements.BeginRun();
	if (Phase == EGPRunPhase::Results)
	{
		Stats.Retries++;
	}
	StartStats();
	Score = GP::Score::FState(RunParams(RunTuning(GetWorld())));
	Score.Reset();
	Results = FGPResults();
	ResultsRealTime = -1.0;
	LastCounterKillTime = -1e9;
	bAssistedRun = Profile && Profile->Settings.AssistsOn();
	if (PlayerRef.IsValid())
	{
		PlayerRef->ResetForRetry(Start);
	}
	if (UGPDirectorSubsystem* Director = GetWorld()->GetSubsystem<UGPDirectorSubsystem>())
	{
		Director->StartRun(bOnboarding);
	}
	Phase = bOnboarding ? EGPRunPhase::Onboarding : EGPRunPhase::Playing;
	RunStart = Now();
	if (!bOnboarding)
	{
		BeginPlaytestNotes();
	}
	UE_LOG(LogGunParry, Log, TEXT("Run: %s (%.1f ms to reset)"), bOnboarding ? TEXT("onboarding") : TEXT("wave 1"), (FPlatformTime::Seconds() - RealStart) * 1000.0);
}

void UGPRunSubsystem::StartStats()
{
	EarlierStats.Add(Stats);
	Stats = FGPRunStats();
}

void UGPRunSubsystem::Deinitialize()
{
	EndPlaytestNotes("closed the game");
	Super::Deinitialize();
}

GP::Playtest::FSample UGPRunSubsystem::PlaytestSample(const AGPShadow* JustKilled) const
{
	GP::Playtest::FSample Out;
	Out.Time = Now();
	if (const AGPCharacter* Player = PlayerRef.Get())
	{
		Out.X = Player->GetActorLocation().X;
		Out.Y = Player->GetActorLocation().Y;
		Out.Health = Player->GetHealth()->GetCurrent();
		Out.MaxHealth = Player->GetHealth()->GetMax();
		Out.Ammo = Player->GetWeapon()->GetMagazine() + Player->GetWeapon()->GetReserve();
	}
	if (const UGPDirectorSubsystem* Director = GetWorld()->GetSubsystem<UGPDirectorSubsystem>())
	{
		for (const TWeakObjectPtr<AGPShadow>& Shadow : Director->GetShadows())
		{
			// Risen only: one still rising cannot be hit, so it was no choice.
			if (Shadow.IsValid() && (Shadow.Get() == JustKilled || (Shadow->IsAlive() && Shadow->IsRisen())))
			{
				++Out.Alive[static_cast<int32>(RunPlaytestKind(Shadow.Get()))];
			}
		}
	}
	return Out;
}

void UGPRunSubsystem::BeginPlaytestNotes()
{
	const UGPProfile* Profile = RunProfile(GetWorld());
	Playtest.Begin(Now(), Profile && Profile->Settings.bPlaytestNotes);
}

void UGPRunSubsystem::EndPlaytestNotes(const char* Ending)
{
	GP::Playtest::FSummary Summary;
	const double Unsampled = Playtest.Unsampled(Now());
	if (!Playtest.End(Now(), Summary))
	{
		return;
	}
	UE_LOG(LogGunParry, Log, TEXT("Playtest notes: run %s, %s"), UTF8_TO_TCHAR(Ending),
		Unsampled < 0.0 ? TEXT("before its first sample") : *FString::Printf(TEXT("%.1f ms after its last sample"), Unsampled * 1000.0));
	const UGPDirectorSubsystem* Director = GetWorld() ? GetWorld()->GetSubsystem<UGPDirectorSubsystem>() : nullptr;
	Summary.Ending = Ending;
	Summary.Ruleset = GetRulesetVersion();
	Summary.Wave = Director ? Director->GetCurrentWave() : 0;
	Summary.Score = Score.GetScore();
	Summary.bAssisted = bAssistedRun;
	FGPPlaytestLog::Write(FGPPlaytestLog::Dir(), Summary);
}

void UGPRunSubsystem::GoIdle()
{
	EndPlaytestNotes("quit to the title");
	Phase = EGPRunPhase::Idle;
	if (UGPDirectorSubsystem* Director = GetWorld()->GetSubsystem<UGPDirectorSubsystem>())
	{
		Director->SetPaused(true);
		Director->ClearArena(); // the title stands in the same rooms
	}
}

void UGPRunSubsystem::OnOnboardingFinished()
{
	if (UGPProfile* Profile = RunProfile(GetWorld()))
	{
		Profile->Records.bOnboardingDone = true;
		Profile->SaveRecords();
	}
	// "READY": health, ammo and timers reset; scoring starts here (section 4).
	if (PlayerRef.IsValid())
	{
		PlayerRef->RefillForWaveOne();
	}
	Score.Reset();
	StartStats(); // the onboarding is unscored, and its parries are not the run's
	Phase = EGPRunPhase::Playing;
	RunStart = Now();
	BeginPlaytestNotes();
}

void UGPRunSubsystem::BeforeKillReward(const AGPShadow* Shadow, const AActor* Killer)
{
	if (!Playtest.IsActive() || !Shadow)
	{
		return;
	}
	const UGPWeaponComponent* Weapon = PlayerRef.IsValid() ? PlayerRef->GetWeapon() : nullptr;
	const bool bCannon = Shadow->GetHealth() && Shadow->GetHealth()->WasLastHitCannon();
	// The Rage parry's extra shots are parry kills too.
	const GP::Playtest::EMethod Method = !Killer || Killer != PlayerRef.Get() ? GP::Playtest::EMethod::Other
		: !bCannon ? GP::Playtest::EMethod::FingerGun
		: Weapon && Weapon->IsRageShotLanding() ? GP::Playtest::EMethod::RageShot : GP::Playtest::EMethod::Parry;
	Playtest.OnKill(PlaytestSample(Shadow), RunPlaytestKind(Shadow), Method);
}

void UGPRunSubsystem::OnShadowKilled(AGPShadow* Shadow, AActor* Killer)
{
	if (!IsScoring() || !Shadow)
	{
		return;
	}
	const UGPTuning* Tuning = RunTuning(GetWorld());
	const UGPHealthComponent* Health = Shadow->GetHealth();
	GP::Score::FKill Kill;
	switch (Shadow->GetKind())
	{
	case EGPShadowKind::GreenEye: Kill.Base = Tuning->ScoreGreen; break;
	case EGPShadowKind::Boss: Kill.Base = GP::Rules::BossPoints(Tuning->ScoreBoss, Tuning->ScoreBossPerEarlier, Shadow->GetEarlierBosses()); break;
	default: Kill.Base = Tuning->ScoreRed; break;
	}
	const bool bCounter = Health && Health->WasLastHitCannon();
	Kill.bHeadshot = Health && Health->WasLastHitHeadshot() && !bCounter; // Finger Gun headshots only
	Kill.bAirborne = PlayerRef.IsValid() && PlayerRef->GetCharacterMovement()->IsFalling();
	if (bCounter)
	{
		const double Time = Now();
		Kill.bExtraFromParry = Time - LastCounterKillTime < 0.3; // another kill from the same parry window
		LastCounterKillTime = Time;
	}
	Score.AddKill(Now(), Kill);
	Stats.Kills++;
	const UGPWeaponComponent* Weapon = PlayerRef.IsValid() ? PlayerRef->GetWeapon() : nullptr;
	const bool bOutOfAmmo = Weapon && Weapon->GetMagazine() == 0 && Weapon->GetReserve() == 0;
	const GP::Achievements::EKind Kind = Shadow->GetKind() == EGPShadowKind::Boss ? GP::Achievements::EKind::Boss
		: Shadow->GetKind() == EGPShadowKind::GreenEye ? GP::Achievements::EKind::Green : GP::Achievements::EKind::Red;
	Award(Achievements.OnKill(Kind, bCounter, bOutOfAmmo, Kill.bAirborne));
}

void UGPRunSubsystem::OnParry(bool bRageParry, AActor* Attacker, double PressTime)
{
	Stats.Parries++;
	const AGPShadow* Shadow = Cast<AGPShadow>(Attacker);
	const bool bTwin = Shadow && Shadow->GetKind() == EGPShadowKind::Boss && Shadow->GetBossStrike() == EGPBossAttack::Twin;
	Award(Achievements.OnParry(bTwin, bTwin ? static_cast<uint64>(Shadow->GetUniqueID()) + 1 : 0, PressTime));
	if (IsScoring())
	{
		Score.AddParry(Now(), bRageParry);
	}
}

void UGPRunSubsystem::OnBlockedHit()
{
	Stats.Blocks++;
	Score.OnBlockedHit(Now());
}

void UGPRunSubsystem::OnPlayerDamaged(const AActor* Attacker)
{
	Playtest.OnHit(RunPlaytestKind(Attacker)); // after a death this does nothing: OnPlayerDied counted that hit
	Stats.HitsTaken++;
	Achievements.OnDamaged();
	Score.OnDamaged(Now());
}

void UGPRunSubsystem::OnWaveStarted(int32 Wave, int32 Size)
{
	if (IsScoring())
	{
		UGPAudio::Play2D(GetWorld(), EGPSound::WaveBell);
		Award(Achievements.OnWaveStarted(Wave, Size));
	}
}

void UGPRunSubsystem::OnWaveCleared(int32 Wave)
{
	if (IsScoring())
	{
		Award(Achievements.OnWaveCleared(Wave));
	}
	if (IsScoring())
	{
		Score.AddWaveClear(Now(), Wave);
	}
}

bool UGPRunSubsystem::TryActivateRage()
{
	if (IsScoring() && Score.ActivateRage(Now()))
	{
		Award(Achievements.OnRageStarted());
		return true;
	}
	return false;
}

void UGPRunSubsystem::OnPlayerDied(const AActor* Killer)
{
	Playtest.OnDeath(RunPlaytestKind(Killer));
	EndPlaytestNotes("died");
	Stats.Deaths++;
	UGPDirectorSubsystem* Director = GetWorld()->GetSubsystem<UGPDirectorSubsystem>();
	if (Director)
	{
		Director->SetPaused(true);
	}
	Results.Score = Score.GetScore();
	Results.Wave = Director ? Director->GetCurrentWave() : 0;
	Results.Kills = Stats.Kills;
	Results.Parries = Stats.Parries;
	Results.PeakCombo = Score.GetPeakCombo();
	Results.PeakRage = Score.GetPeakRageMult();
	Results.Seconds = Now() - RunStart;
	Results.bAssisted = bAssistedRun;
	if (UGPProfile* Profile = RunProfile(GetWorld()); Profile && Phase == EGPRunPhase::Playing)
	{
		Results.bNewBest = Profile->RecordRun(Results.Score, Results.Wave, Results.Kills, Results.Parries, bAssistedRun);
		Results.Best = Profile->GetBest(bAssistedRun);
	}
	Phase = EGPRunPhase::Results;
	ResultsRealTime = FPlatformTime::Seconds();
	UE_LOG(LogGunParry, Log, TEXT("Run: died on wave %d with %lld points after %.1f s%s"), Results.Wave, Results.Score, Results.Seconds,
		Results.bNewBest ? TEXT(" (new best)") : TEXT(""));
}

FString UGPRunSubsystem::GetSummary() const
{
	const UGPDirectorSubsystem* Director = GetWorld() ? GetWorld()->GetSubsystem<UGPDirectorSubsystem>() : nullptr;
	FGPRunStats All = EarlierStats;
	All.Add(Stats);
	return FString::Printf(TEXT("score %lld, wave %d, parries %d, blocks %d, hits taken %d, counters %d (kills %d), shots %d (hits %d), kills %d, deaths %d, retries %d"),
		Score.GetScore(), Director ? Director->GetCurrentWave() : 0, All.Parries, All.Blocks, All.HitsTaken, All.Counters,
		All.CounterKills, All.Shots, All.ShotHits, All.Kills, All.Deaths, All.Retries);
}
