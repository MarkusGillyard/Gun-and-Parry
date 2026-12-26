// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "GPAutomation.generated.h"

/**
 * Unattended runs for evidence, driven from the command line (works in Shipping):
 *   -GPShot=<file.png>      capture the frame once the scene is ready; also writes <file>.json with
 *                           the screen position of every actor tagged "Swatch|<color>|<kind>|<level>"
 *   -GPShotOnWindUp         take the capture instead when a Shadow within 8 m is 80% through a wind-up
 *   -GPShotOnHurt           ... or a moment after the player takes a hit
 *   -GPShotOnDry            ... or a moment after the trigger is pulled with no ammo at all
 *   -GPShotUI               include the HUD in the capture (default: overlay hidden)
 *   -GPShotDelay=<s>        seconds to wait after the scene is ready (default 2)
 *   -GPViews=<file>         with -GPShot: look through a list of cameras instead of the player's eyes, one
 *                           per line (x y z pitch yaw fov), and save <shot>_00.png, _01.png ...
 *   -GPMenu=<a,b,c>         drive the menus, a step every 0.3 s: the commands of
 *                           AGPPlayerController::MenuCommand, wait:<s>, until:results, and shot:<name>, which saves
 *                           <shot>_<name>.png with the HUD (needs -GPShot and usually -GPScreen)
 *   -GPFrameStats=<file>    frame and GPU times, one row per frame, from ready + 2 s until quit
 *   -GPQuitAfter=<s>        quit this long after the scene is ready (and after the capture)
 *   -GPTimeout=<s>          quit regardless after this long (default 900)
 *   -GPReport=<file>        a short report: build, RHI, render settings, timings, outcome, and the
 *                           soak figures: memory, live actors and hitches every 10 s, and whether
 *                           every retry replayed the same wave script
 *   -GPRetryEvery=<s>       retry the run this often (section 22: "100 automated retries in a row")
 *   -GPRetries=<n>          finish after this many timed retries
 * "Ready" means the world has begun play and, in editor builds, no shaders have been compiling
 * for 60 frames in a row.
 */
UCLASS()
class GUNPARRY_API UGPAutomation : public UGameInstanceSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return bActive; }
	virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Conditional; }
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	void OnScreenshot(int32 Width, int32 Height, const TArray<FColor>& Colors);
	void WriteSwatches(int32 Width, int32 Height) const;
	void Finish(const TCHAR* Outcome);

	/** Steps through the -GPViews cameras; true once every one has been captured (or there are none). */
	bool TickViews(UWorld& World, double Now);
	/** Steps through -GPMenu; true when it has all been done. */
	bool TickMenu(UWorld& World, double Now);
	TArray<FString> MenuSteps;
	int32 NextStep = 0;
	double NextStepAt = 0.0;
	struct FView
	{
		FVector Location;
		FRotator Rotation;
		float Fov;
	};
	TArray<FView> Views;
	int32 NextView = 0;
	double ViewSetAt = -1.0;
	FString ViewBase; // the shot path the numbers are added to

	bool bActive = false;
	FString ShotPath;
	bool bShotUI = false;
	/** -GPShotOnBoss=lunge|held|sweep|shot|guard|slugs: the shot waits for the Boss to be doing that. */
	FString ShotOnBoss;
	bool bShotOnWindUp = false;
	bool bShotOnHurt = false;
	bool bShotOnDry = false;
	double ShotDelay = 2.0;
	FString StatsPath;
	FString ReportPath;
	double QuitAfter = -1.0;
	double Timeout = 900.0;

	double StartTime = 0.0;
	double ReadyTime = -1.0;
	int32 QuietFrames = 0;
	bool bShotRequested = false;
	bool bShotDone = false;
	bool bFinished = false;
	FString ShotOutcome = TEXT("not requested");

	void Sample(const UWorld& World, double Now);

	double RetryEvery = -1.0;
	int32 RetriesWanted = -1;
	int32 RetriesDone = 0;
	double LastRetry = 0.0;
	double CheckAfterRetry = -1.0;   // one second after a retry: count what is left alive
	TArray<int32> ActorsAfterRetry;
	TArray<int32> ShadowsAfterRetry;

	double NextSample = 0.0;
	TArray<double> SampleTime;       // seconds since ready
	TArray<float> MemoryMb;
	TArray<int32> ActorCount;
	int32 Hitches50 = 0;
	int32 Hitches100 = 0;
	int32 HitchFrames = 0;

	TArray<float> FrameMs;
	TArray<float> GpuMs;
	FDelegateHandle ShotHandle;
};
