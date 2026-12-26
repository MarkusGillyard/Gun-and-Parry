// Copyright 2026-2027 Cinqic. All rights reserved.

#include "Debug/GPAutomation.h"

#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GPCore/GPVersion.h"
#include "GPGameInstance.h"
#include "GunParry.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Look/GPLookSubsystem.h"
#include "Director/GPDirectorSubsystem.h"
#include "HAL/PlatformMemory.h"
#include "Misc/Paths.h"
#include "Run/GPRunSubsystem.h"
#include "AIController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Player/GPCharacter.h"
#include "Player/GPPlayerController.h"
#include "Save/GPProfile.h"
#include "GPCore/GPAchievements.h"
#include "Combat/GPHealthComponent.h"
#include "Combat/GPProjectileSubsystem.h"
#include "Shadows/GPShadow.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/EngineVersion.h"
#include "RHI.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Modules/ModuleManager.h"
#include "UI/GPHUD.h"
#include "UnrealClient.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

namespace
{
	float Percentile(TArray<float> Values, double P)
	{
		if (Values.IsEmpty())
		{
			return 0.f;
		}
		Values.Sort();
		const int32 Index = FMath::Clamp(FMath::CeilToInt32(P * Values.Num()) - 1, 0, Values.Num() - 1);
		return Values[Index];
	}

	FString CVarText(const TCHAR* Name)
	{
		const IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name);
		return Var ? Var->GetString() : FString(TEXT("?"));
	}
}

void UGPAutomation::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	const TCHAR* Cmd = FCommandLine::Get();
	FParse::Value(Cmd, TEXT("-GPShot="), ShotPath);
	bShotUI = FParse::Param(Cmd, TEXT("GPShotUI"));
	bShotOnWindUp = FParse::Param(Cmd, TEXT("GPShotOnWindUp"));
	bShotOnHurt = FParse::Param(Cmd, TEXT("GPShotOnHurt"));
	bShotOnDry = FParse::Param(Cmd, TEXT("GPShotOnDry"));
	FParse::Value(Cmd, TEXT("-GPShotOnBoss="), ShotOnBoss);
	FParse::Value(Cmd, TEXT("-GPShotDelay="), ShotDelay);
	FString ViewFile, ViewText;
	if (FParse::Value(Cmd, TEXT("-GPViews="), ViewFile) && FFileHelper::LoadFileToString(ViewText, *ViewFile))
	{
		TArray<FString> Rows;
		ViewText.ParseIntoArrayLines(Rows);
		for (const FString& Row : Rows)
		{
			TArray<FString> N;
			Row.ParseIntoArrayWS(N);
			if (N.Num() >= 6)
			{
				Views.Add({FVector(FCString::Atof(*N[0]), FCString::Atof(*N[1]), FCString::Atof(*N[2])),
					FRotator(FCString::Atof(*N[3]), FCString::Atof(*N[4]), 0.f), FCString::Atof(*N[5])});
			}
		}
		ViewBase = ShotPath;
	}
	FString MenuText;
	if (FParse::Value(Cmd, TEXT("-GPMenu="), MenuText, false))
	{
		MenuText.ParseIntoArray(MenuSteps, TEXT(","));
		ViewBase = ShotPath;
		bShotUI = true;
	}
	FParse::Value(Cmd, TEXT("-GPFrameStats="), StatsPath);
	FParse::Value(Cmd, TEXT("-GPReport="), ReportPath);
	FParse::Value(Cmd, TEXT("-GPQuitAfter="), QuitAfter);
	FParse::Value(Cmd, TEXT("-GPTimeout="), Timeout);
	FParse::Value(Cmd, TEXT("-GPRetryEvery="), RetryEvery);
	FParse::Value(Cmd, TEXT("-GPRetries="), RetriesWanted);
	bActive = !ShotPath.IsEmpty() || !StatsPath.IsEmpty() || !ReportPath.IsEmpty() || QuitAfter >= 0.0 || RetryEvery > 0.0;
	StartTime = FPlatformTime::Seconds();
	if (bActive)
	{
		UE_LOG(LogGunParry, Log, TEXT("Automation: shot '%s' stats '%s' report '%s' quit after %.1f s"), *ShotPath, *StatsPath, *ReportPath, QuitAfter);
	}
	if (!ShotPath.IsEmpty() && !bShotUI)
	{
		AGPHUD::SetOverlaySuppressed(true);
	}
}

void UGPAutomation::Deinitialize()
{
	if (ShotHandle.IsValid())
	{
		UGameViewportClient::OnScreenshotCaptured().Remove(ShotHandle);
	}
	Super::Deinitialize();
}

TStatId UGPAutomation::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGPAutomation, STATGROUP_Tickables);
}

void UGPAutomation::Tick(float DeltaTime)
{
	if (bFinished)
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (Now - StartTime > Timeout)
	{
		Finish(TEXT("timeout"));
		return;
	}
	const UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (!World || !World->HasBegunPlay())
	{
		return;
	}

	if (ReadyTime < 0.0)
	{
		bool bCompiling = false;
#if WITH_EDITOR
		bCompiling = GShaderCompilingManager && GShaderCompilingManager->IsCompiling();
#endif
		QuietFrames = bCompiling ? 0 : QuietFrames + 1;
		if (QuietFrames >= 60)
		{
			ReadyTime = Now;
			UE_LOG(LogGunParry, Log, TEXT("Automation: ready after %.1f s"), Now - StartTime);
		}
		return;
	}

	// A long frame before the capture (a shader compiled on first use, say) means the scene had not
	// settled: start the wait and the frame statistics again.
	if (!ShotPath.IsEmpty() && !bShotRequested && DeltaTime > 0.5f)
	{
		UE_LOG(LogGunParry, Log, TEXT("Automation: %.1f s frame before the capture; settling again"), DeltaTime);
		ReadyTime = Now;
		FrameMs.Reset();
		GpuMs.Reset();
		return;
	}

	const double SinceReady = Now - ReadyTime;
	if (SinceReady >= 2.0)
	{
		const double FrameSeconds = FApp::GetDeltaTime();
		++HitchFrames;
		Hitches50 += FrameSeconds > 0.050 ? 1 : 0;
		Hitches100 += FrameSeconds > 0.100 ? 1 : 0;
	}
	if (Now >= NextSample)
	{
		NextSample = Now + 10.0;
		Sample(*World, SinceReady);
	}

	// Timed retries, mid-run, as a player pressing Restart in the pause menu would.
	UGPRunSubsystem* Run = const_cast<UWorld*>(World)->GetSubsystem<UGPRunSubsystem>();
	if (RetryEvery > 0.0 && Run)
	{
		if (LastRetry <= 0.0)
		{
			LastRetry = Now;
		}
		if (CheckAfterRetry > 0.0 && Now >= CheckAfterRetry)
		{
			CheckAfterRetry = -1.0;
			int32 Actors = 0;
			int32 Shadows = 0;
			for (TActorIterator<AActor> It(const_cast<UWorld*>(World)); It; ++It)
			{
				++Actors;
				Shadows += It->IsA<AGPShadow>() ? 1 : 0;
			}
			ActorsAfterRetry.Add(Actors);
			ShadowsAfterRetry.Add(Shadows);
			if (RetriesWanted > 0 && RetriesDone >= RetriesWanted)
			{
				Finish(TEXT("retries done"));
				return;
			}
		}
		if (Now - LastRetry >= RetryEvery && CheckAfterRetry < 0.0)
		{
			LastRetry = Now;
			Run->Retry();
			++RetriesDone;
			CheckAfterRetry = Now + 1.0;
		}
	}

	if (!StatsPath.IsEmpty() && SinceReady >= 2.0)
	{
		FrameMs.Add(static_cast<float>(FApp::GetDeltaTime() * 1000.0));
		GpuMs.Add(static_cast<float>(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles())));
	}

	if (MenuSteps.Num() > 0)
	{
		if (SinceReady >= ShotDelay && TickMenu(*const_cast<UWorld*>(World), Now))
		{
			Finish(TEXT("menu steps done"));
		}
		return;
	}
	if (Views.Num() > 0)
	{
		if (SinceReady >= ShotDelay && TickViews(*const_cast<UWorld*>(World), Now))
		{
			Finish(TEXT("views done"));
		}
		return;
	}

	bool bWindUpMoment = !bShotOnWindUp;
	if (bShotOnWindUp && SinceReady >= ShotDelay)
	{
		const APawn* Player = World->GetFirstPlayerController() ? World->GetFirstPlayerController()->GetPawn() : nullptr;
		for (TActorIterator<AGPShadow> It(const_cast<UWorld*>(World)); It && Player; ++It)
		{
			const double End = It->GetWindUpEnd();
			const double Length = 0.5;
			if (End > 0.0 && End - World->GetTimeSeconds() < 0.2 * Length && FVector::Dist(It->GetActorLocation(), Player->GetActorLocation()) < 800.f)
			{
				bWindUpMoment = true;
			}
		}
	}
	if ((bShotOnHurt || bShotOnDry) && !bShotRequested)
	{
		const APlayerController* Controller = World->GetFirstPlayerController();
		const AGPCharacter* Player = Controller ? Cast<AGPCharacter>(Controller->GetPawn()) : nullptr;
		const double Since = Player ? Now - (bShotOnHurt ? Player->GetLastHurtRealTime() : Player->GetLastDryRealTime()) : 0.0;
		bWindUpMoment = Player && Player->IsAlive() && Since > 0.1 && Since < 0.25;
	}
	if (!ShotOnBoss.IsEmpty() && !bShotRequested)
	{
		bWindUpMoment = false;
		for (TActorIterator<AGPShadow> It(const_cast<UWorld*>(World)); It; ++It)
		{
			if (It->GetKind() != EGPShadowKind::Boss)
			{
				continue;
			}
			const TCHAR* Names[] = {TEXT("shot"), TEXT("twin"), TEXT("lunge"), TEXT("held"), TEXT("sweep")};
			const UGPProjectileSubsystem* Projectiles = World->GetSubsystem<UGPProjectileSubsystem>();
			bWindUpMoment |= ShotOnBoss == TEXT("guard") ? It->GetHealth()->Stops(false)
				: ShotOnBoss == TEXT("slugs") ? Projectiles && Projectiles->GetActiveCount() >= 8
				: ShotOnBoss == Names[static_cast<int32>(It->GetBossAttack())] && It->GetWindUpEnd() > 0.0 && It->GetWindUpEnd() - World->GetTimeSeconds() < 0.22;
		}
	}
	if (!ShotPath.IsEmpty() && !bShotRequested && SinceReady >= ShotDelay && bWindUpMoment)
	{
		bShotRequested = true;
		ShotHandle = UGameViewportClient::OnScreenshotCaptured().AddUObject(this, &UGPAutomation::OnScreenshot);
		FScreenshotRequest::RequestScreenshot(bShotUI);
	}

	const bool bShotSettled = ShotPath.IsEmpty() || bShotDone;
	if (QuitAfter >= 0.0 && SinceReady >= QuitAfter && bShotSettled)
	{
		Finish(TEXT("quit after the set time"));
	}
}

bool UGPAutomation::TickMenu(UWorld& World, double Now)
{
	AGPPlayerController* Player = Cast<AGPPlayerController>(World.GetFirstPlayerController());
	if (!Player || Now < NextStepAt || (bShotRequested && !bShotDone))
	{
		return false;
	}
	bShotRequested = false;
	if (!MenuSteps.IsValidIndex(NextStep))
	{
		return true;
	}
	if (MenuSteps[NextStep] == TEXT("until:results"))
	{
		const UGPRunSubsystem* Run = World.GetSubsystem<UGPRunSubsystem>();
		if (!Run || Run->GetPhase() != EGPRunPhase::Results)
		{
			return false;
		}
	}
	const FString Step = MenuSteps[NextStep++];
	NextStepAt = Now + 0.3;
	if (Step.StartsWith(TEXT("wait:")))
	{
		NextStepAt = Now + FCString::Atod(*Step.Mid(5));
	}
	else if (Step.StartsWith(TEXT("shot:")))
	{
		bShotRequested = true;
		bShotDone = false;
		ShotPath = FString::Printf(TEXT("%s_%s.png"), *FPaths::Combine(FPaths::GetPath(ViewBase), FPaths::GetBaseFilename(ViewBase)), *Step.Mid(5));
		ShotHandle = UGameViewportClient::OnScreenshotCaptured().AddUObject(this, &UGPAutomation::OnScreenshot);
		FScreenshotRequest::RequestScreenshot(true);
	}
	else
	{
		UE_LOG(LogGunParry, Log, TEXT("Automation: menu %s"), *Step);
		Player->MenuCommand(Step);
	}
	return false;
}

bool UGPAutomation::TickViews(UWorld& World, double Now)
{
	APlayerController* Player = World.GetFirstPlayerController();
	if (!Player || (ViewSetAt >= 0.0 && Now - ViewSetAt < 0.25))
	{
		return false; // a few frames for the view (and its shadows) to settle
	}
	if (ViewSetAt >= 0.0)
	{
		if (!bShotRequested)
		{
			bShotRequested = true;
			bShotDone = false;
			ShotPath = FString::Printf(TEXT("%s_%02d.png"), *FPaths::Combine(FPaths::GetPath(ViewBase), FPaths::GetBaseFilename(ViewBase)), NextView);
			ShotHandle = UGameViewportClient::OnScreenshotCaptured().AddUObject(this, &UGPAutomation::OnScreenshot);
			FScreenshotRequest::RequestScreenshot(bShotUI);
			return false;
		}
		if (!bShotDone)
		{
			return false;
		}
		++NextView;
		ViewSetAt = -1.0;
		bShotRequested = false;
	}
	if (!Views.IsValidIndex(NextView))
	{
		return true;
	}
	const FView& View = Views[NextView];
	ACameraActor* Camera = Cast<ACameraActor>(Player->GetViewTarget());
	if (!Camera)
	{
		Camera = World.SpawnActor<ACameraActor>();
	}
	Camera->SetActorLocationAndRotation(View.Location, View.Rotation);
	Camera->GetCameraComponent()->SetFieldOfView(View.Fov);
	Camera->GetCameraComponent()->bConstrainAspectRatio = false;
	Player->SetViewTarget(Camera);
	ViewSetAt = Now;
	return false;
}

void UGPAutomation::Sample(const UWorld& World, double SinceReady)
{
	int32 Actors = 0;
	for (TActorIterator<AActor> It(const_cast<UWorld*>(&World)); It; ++It)
	{
		++Actors;
	}
	SampleTime.Add(SinceReady);
	MemoryMb.Add(static_cast<float>(FPlatformMemory::GetStats().UsedPhysical / (1024.0 * 1024.0)));
	ActorCount.Add(Actors);
}

void UGPAutomation::OnScreenshot(int32 Width, int32 Height, const TArray<FColor>& Colors)
{
	UGameViewportClient::OnScreenshotCaptured().Remove(ShotHandle);
	ShotHandle.Reset();
	bShotDone = true;

	IImageWrapperModule& Images = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	TSharedPtr<IImageWrapper> Png = Images.CreateImageWrapper(EImageFormat::PNG);
	if (!Png || !Png->SetRaw(Colors.GetData(), Colors.Num() * sizeof(FColor), Width, Height, ERGBFormat::BGRA, 8))
	{
		ShotOutcome = TEXT("encode failed");
		return;
	}
	const TArray64<uint8> Bytes = Png->GetCompressed();
	if (!FFileHelper::SaveArrayToFile(Bytes, *ShotPath))
	{
		ShotOutcome = TEXT("write failed");
		return;
	}
	WriteSwatches(Width, Height);
	ShotOutcome = FString::Printf(TEXT("%dx%d written"), Width, Height);
	UE_LOG(LogGunParry, Log, TEXT("Automation: screenshot %s (%s)"), *ShotPath, *ShotOutcome);
}

void UGPAutomation::WriteSwatches(int32 Width, int32 Height) const
{
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
	FString Json = FString::Printf(TEXT("{\n  \"width\": %d,\n  \"height\": %d,\n  \"swatches\": ["), Width, Height);
	bool bFirst = true;
	if (Player)
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			for (const FName& Tag : It->Tags)
			{
				const FString Text = Tag.ToString();
				if (!Text.StartsWith(TEXT("Swatch|")))
				{
					continue;
				}
				FVector2D Screen;
				if (Player->ProjectWorldLocationToScreen(It->GetActorLocation(), Screen, false))
				{
					Json += FString::Printf(TEXT("%s\n    {\"tag\": \"%s\", \"x\": %.1f, \"y\": %.1f}"), bFirst ? TEXT("") : TEXT(","), *Text, Screen.X, Screen.Y);
					bFirst = false;
				}
			}
		}
	}
	Json += TEXT("\n  ]\n}\n");
	FFileHelper::SaveStringToFile(Json, *(FPaths::ChangeExtension(ShotPath, TEXT("json"))));
}

void UGPAutomation::Finish(const TCHAR* Outcome)
{
	bFinished = true;
	const UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	const UGPLookSubsystem* Look = World ? World->GetSubsystem<UGPLookSubsystem>() : nullptr;

	if (!StatsPath.IsEmpty())
	{
		FString Csv = TEXT("frame,frame_ms,gpu_ms\n");
		for (int32 Index = 0; Index < FrameMs.Num(); ++Index)
		{
			Csv += FString::Printf(TEXT("%d,%.3f,%.3f\n"), Index, FrameMs[Index], GpuMs[Index]);
		}
		FFileHelper::SaveStringToFile(Csv, *StatsPath);
	}
	if (!ReportPath.IsEmpty())
	{
		FIntPoint Size(0, 0);
		if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport)
		{
			Size = GEngine->GameViewport->Viewport->GetSizeXY();
		}
		TArray<FString> Lines;
		Lines.Add(FString::Printf(TEXT("outcome: %s"), Outcome));
		Lines.Add(FString::Printf(TEXT("build: %s, ruleset %d, engine %s"), LexToString(FApp::GetBuildConfiguration()), GP::RulesetVersion, *FEngineVersion::Current().ToString()));
		Lines.Add(FString::Printf(TEXT("rhi: %s, adapter %s"), GDynamicRHI ? GDynamicRHI->GetName() : TEXT("?"), *GRHIAdapterName));
		Lines.Add(FString::Printf(TEXT("viewport: %dx%d"), Size.X, Size.Y));
		Lines.Add(FString::Printf(TEXT("r.ForwardShading=%s r.AntiAliasingMethod=%s r.MSAACount=%s r.ScreenPercentage=%s t.MaxFPS=%s"),
			*CVarText(TEXT("r.ForwardShading")), *CVarText(TEXT("r.AntiAliasingMethod")), *CVarText(TEXT("r.MSAACount")), *CVarText(TEXT("r.ScreenPercentage")), *CVarText(TEXT("t.MaxFPS"))));
		Lines.Add(FString::Printf(TEXT("display: r.VSync=%s sg.ShadowQuality=%s sg.PostProcessQuality=%s sg.AntiAliasingQuality=%s sg.ViewDistanceQuality=%s"),
			*CVarText(TEXT("r.VSync")), *CVarText(TEXT("sg.ShadowQuality")), *CVarText(TEXT("sg.PostProcessQuality")), *CVarText(TEXT("sg.AntiAliasingQuality")), *CVarText(TEXT("sg.ViewDistanceQuality"))));
		Lines.Add(FString::Printf(TEXT("look: color pass %s, outline %s%s"), Look && Look->IsColorPassOn() ? TEXT("on") : TEXT("off"),
			Look && Look->IsOutlineOn() ? TEXT("on") : TEXT("off"), Look && Look->IsOutlineDepthOnly() ? TEXT(" (depth only)") : TEXT("")));
		Lines.Add(FString::Printf(TEXT("ready after: %.1f s"), ReadyTime < 0.0 ? -1.0 : ReadyTime - StartTime));
		Lines.Add(FString::Printf(TEXT("screenshot: %s"), *ShotOutcome));
		if (World)
		{
			// Every Shadow still alive at the end: kind, state, where and how far, to explain a stall.
			const APawn* PlayerPawn = World->GetFirstPlayerController() ? World->GetFirstPlayerController()->GetPawn() : nullptr;
			TArray<FString> Alive;
			for (TActorIterator<AGPShadow> It(const_cast<UWorld*>(World)); It; ++It)
			{
				if (It->IsAlive())
				{
					const FVector L = It->GetActorLocation();
					const UCharacterMovementComponent* Move = It->GetCharacterMovement();
					const AAIController* AI = Cast<AAIController>(It->GetController());
					Alive.Add(FString::Printf(TEXT("%s state %d at (%.0f, %.0f, %.0f) %.0f cm away, mode %d, speed %.0f, path %d, controller %s"),
						It->GetKind() == EGPShadowKind::Boss ? TEXT("Boss") : It->GetKind() == EGPShadowKind::GreenEye ? TEXT("Green") : TEXT("Red"),
						static_cast<int32>(It->GetState()), L.X, L.Y, L.Z, PlayerPawn ? FVector::Dist(L, PlayerPawn->GetActorLocation()) : -1.f,
						Move ? static_cast<int32>(Move->MovementMode.GetValue()) : -1, It->GetVelocity().Size(),
						AI ? static_cast<int32>(AI->GetMoveStatus()) : -1, AI ? TEXT("AI") : TEXT("none")));
				}
			}
			Lines.Add(FString::Printf(TEXT("shadows alive at the end: %d%s%s"), Alive.Num(), Alive.Num() ? TEXT(": ") : TEXT(""), *FString::Join(Alive, TEXT("; "))));
		}
		if (const AGPPlayerController* Controller = World ? Cast<AGPPlayerController>(World->GetFirstPlayerController()) : nullptr)
		{
			const FString Title = Controller->GetMenuTitle();
			Lines.Add(FString::Printf(TEXT("screen at the end: %s"), Controller->GetScreen() == EGPScreen::Playing ? TEXT("PLAYING") : *Title));
		}
		if (const UGPProfile* Profile = GetGameInstance() ? GetGameInstance()->GetSubsystem<UGPProfile>() : nullptr)
		{
			FString Names;
			int32 Count = 0;
			for (int32 Index = 0; Index < GP::Achievements::AchievementCount; ++Index)
			{
				if (Profile->Records.Achievements & (1u << Index))
				{
					++Count;
					Names += (Names.IsEmpty() ? TEXT("") : TEXT(", ")) + FString(UTF8_TO_TCHAR(GP::Achievements::Name(static_cast<GP::Achievements::EId>(Index))));
				}
			}
			Lines.Add(FString::Printf(TEXT("achievements: %d of %d in this profile (%s)"), Count, GP::Achievements::AchievementCount, *Names));
		}
		if (const UGPRunSubsystem* Run = World ? World->GetSubsystem<UGPRunSubsystem>() : nullptr)
		{
			Lines.Add(FString::Printf(TEXT("run: %s"), *Run->GetSummary()));
		}
		if (const UGPDirectorSubsystem* Director = World ? World->GetSubsystem<UGPDirectorSubsystem>() : nullptr)
		{
			Lines.Add(FString::Printf(TEXT("replay: %d waves compared with the first run, %d differ"), Director->GetReplayWavesCompared(), Director->GetReplayMismatches()));
		}
		if (RetryEvery > 0.0)
		{
			auto Range = [](const TArray<int32>& Values)
			{
				return Values.IsEmpty() ? FString(TEXT("none")) : FString::Printf(TEXT("first %d, last %d, min %d, max %d"), Values[0], Values.Last(), FMath::Min(Values), FMath::Max(Values));
			};
			Lines.Add(FString::Printf(TEXT("retries: %d timed (every %.1f s)"), RetriesDone, RetryEvery));
			Lines.Add(FString::Printf(TEXT("actors 1 s after each retry: %s"), *Range(ActorsAfterRetry)));
			Lines.Add(FString::Printf(TEXT("shadows 1 s after each retry: %s"), *Range(ShadowsAfterRetry)));
		}
		if (!MemoryMb.IsEmpty())
		{
			// Growth is measured from the first sample after a minute of play, once pools and caches have filled.
			int32 Warm = 0;
			while (Warm + 1 < SampleTime.Num() && SampleTime[Warm] < 60.0)
			{
				++Warm;
			}
			float Peak = 0.f;
			for (const float Mb : MemoryMb) Peak = FMath::Max(Peak, Mb);
			Lines.Add(FString::Printf(TEXT("memory MB: %d samples, first %.0f, at 1 min %.0f, last %.0f, peak %.0f, growth after 1 min %+.0f"),
				MemoryMb.Num(), MemoryMb[0], MemoryMb[Warm], MemoryMb.Last(), Peak, MemoryMb.Last() - MemoryMb[Warm]));
			Lines.Add(FString::Printf(TEXT("actors: first %d, last %d, max %d"), ActorCount[0], ActorCount.Last(), FMath::Max(ActorCount)));
			FString Csv = TEXT("seconds,memory_mb,actors\n");
			for (int32 Index = 0; Index < MemoryMb.Num(); ++Index)
			{
				Csv += FString::Printf(TEXT("%.0f,%.1f,%d\n"), SampleTime[Index], MemoryMb[Index], ActorCount[Index]);
			}
			FFileHelper::SaveStringToFile(Csv, *(FPaths::ChangeExtension(ReportPath, TEXT("samples.csv"))));
		}
		Lines.Add(FString::Printf(TEXT("hitches: %d frames over 50 ms, %d over 100 ms, of %d"), Hitches50, Hitches100, HitchFrames));
		if (!FrameMs.IsEmpty())
		{
			Lines.Add(FString::Printf(TEXT("frames: %d"), FrameMs.Num()));
			Lines.Add(FString::Printf(TEXT("frame ms: median %.2f, p95 %.2f, p99 %.2f, max %.2f"), Percentile(FrameMs, 0.5), Percentile(FrameMs, 0.95), Percentile(FrameMs, 0.99), Percentile(FrameMs, 1.0)));
			Lines.Add(FString::Printf(TEXT("gpu ms: median %.2f, p95 %.2f, p99 %.2f"), Percentile(GpuMs, 0.5), Percentile(GpuMs, 0.95), Percentile(GpuMs, 0.99)));
		}
		FFileHelper::SaveStringArrayToFile(Lines, *ReportPath);
	}
	UE_LOG(LogGunParry, Log, TEXT("Automation: finished (%s)"), Outcome);
	FPlatformMisc::RequestExit(false, TEXT("GunParry automation"));
}
