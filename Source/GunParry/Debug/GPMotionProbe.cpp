// Copyright 2026-2027 Cinqic. All rights reserved.

#include "Debug/GPMotionProbe.h"

#include "Audio/GPAudio.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GunParry.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Player/GPCharacter.h"
#include "Shadows/GPShadow.h"
#include "UnrealClient.h"

namespace
{
	const TCHAR* ProbeKind(EGPShadowKind Kind)
	{
		return Kind == EGPShadowKind::RedEye ? TEXT("Red Eye") : Kind == EGPShadowKind::GreenEye ? TEXT("Green Eye") : TEXT("Boss");
	}

	GP::Motion::FSample ProbeSample(const FVector& P, double Dt, int32 Tag, bool bImpulse)
	{
		GP::Motion::FSample S;
		S.X = P.X;
		S.Y = P.Y;
		S.Z = P.Z;
		S.Dt = Dt;
		S.Tag = Tag;
		S.bImpulse = bImpulse;
		return S;
	}
}

void UGPMotionProbe::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	const TCHAR* Cmd = FCommandLine::Get();
	FParse::Value(Cmd, TEXT("-GPMotion="), ReportPath);
	FParse::Value(Cmd, TEXT("-GPFrames="), FramesDir);
	FParse::Value(Cmd, TEXT("-GPFramesAt="), FramesAt);
	FParse::Value(Cmd, TEXT("-GPFramesGameAt="), FramesGameAt);
	FParse::Value(Cmd, TEXT("-GPFramesCount="), FramesWanted);
	bActive = !ReportPath.IsEmpty() || !FramesDir.IsEmpty();
	RightTip.Name = TEXT("right fingertip");
	LeftTip.Name = TEXT("left hand");
	if (!FramesDir.IsEmpty())
	{
		IFileManager::Get().MakeDirectory(*FramesDir, true);
	}
}

void UGPMotionProbe::Deinitialize()
{
	if (FrameHandle.IsValid())
	{
		UGameViewportClient::OnScreenshotCaptured().Remove(FrameHandle);
	}
	if (bActive && !ReportPath.IsEmpty())
	{
		WriteReport();
	}
	Super::Deinitialize();
}

TStatId UGPMotionProbe::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGPMotionProbe, STATGROUP_Tickables);
}

void UGPMotionProbe::Tick(float DeltaTime)
{
	UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (!World || !World->HasBegunPlay())
	{
		return;
	}
	const double RealNow = FPlatformTime::Seconds();
	const double GameNow = World->GetTimeSeconds();
	if (StartReal < 0.0)
	{
		StartReal = RealNow;
		LastReal = RealNow;
		LastGame = GameNow;
		return;
	}
	const double RealDt = RealNow - LastReal;
	const double GameDt = GameNow - LastGame;
	LastReal = RealNow;
	LastGame = GameNow;
	if (!FramesDir.IsEmpty() && !bFramePending && FramesSaved < FramesWanted && (FramesGameAt >= 0.0 ? GameNow >= FramesGameAt : RealNow - StartReal >= FramesAt))
	{
		bFramePending = true;
		FrameHandle = UGameViewportClient::OnScreenshotCaptured().AddUObject(this, &UGPMotionProbe::OnFrame);
		FScreenshotRequest::RequestScreenshot(false);
	}
	// The first seconds load and settle; judge only the game itself.
	if (RealNow - StartReal < 3.0)
	{
		return;
	}
	if (!ReportPath.IsEmpty())
	{
		if (AGPCharacter* Player = World->GetFirstPlayerController() ? Cast<AGPCharacter>(World->GetFirstPlayerController()->GetPawn()) : nullptr)
		{
			SampleHands(*Player, RealDt);
			if (const UCameraComponent* Camera = Player->GetViewCamera())
			{
				NarrowestView = FMath::Min(NarrowestView, Camera->FieldOfView);
				WidestView = FMath::Max(WidestView, Camera->FieldOfView);
			}
		}
		SampleShadows(*World, GameDt);
	}
}

void UGPMotionProbe::SampleHands(AGPCharacter& Player, double RealDt)
{
	const UCameraComponent* Camera = Player.GetViewCamera();
	if (!Camera || !Player.IsAlive())
	{
		// A death or a retry breaks the track: judge what came before, start again after.
		Close(RightTip);
		Close(LeftTip);
		return;
	}
	const FTransform View = Camera->GetComponentTransform();
	const bool bImpulse = Player.GetLastImpulseFrame() == GFrameCounter;
	if (const USkeletalMeshComponent* Right = Player.GetHandMesh(false))
	{
		const FVector Tip = View.InverseTransformPosition(Right->GetBoneLocation(TEXT("index_03_r")));
		RightTip.Samples.push_back(ProbeSample(Tip, RightTip.Samples.empty() ? 0.0 : RealDt, Player.GetHandClip(false), bImpulse));
	}
	if (const USkeletalMeshComponent* Left = Player.GetHandMesh(true))
	{
		const FVector Hand = View.InverseTransformPosition(Left->GetBoneLocation(TEXT("middle_01_l")));
		LeftTip.Samples.push_back(ProbeSample(Hand, LeftTip.Samples.empty() ? 0.0 : RealDt, Player.GetHandClip(true), bImpulse));
	}
}

void UGPMotionProbe::SampleShadows(const UWorld& World, double GameDt)
{
	TSet<TWeakObjectPtr<AGPShadow>> Seen;
	for (TActorIterator<AGPShadow> It(const_cast<UWorld*>(&World)); It; ++It)
	{
		AGPShadow* Shadow = *It;
		// Rising from the ink and melting into it move the whole body on purpose.
		if (!Shadow->IsAlive() || Shadow->GetState() == EGPShadowState::Rising || !Shadow->GetLook().Body)
		{
			continue;
		}
		Seen.Add(Shadow);
		FShadowTracks& Tracks = Shadows.FindOrAdd(Shadow);
		if (Tracks.Head.Name.IsEmpty())
		{
			Tracks.Head.Name = FString::Printf(TEXT("%s head"), ProbeKind(Shadow->GetKind()));
			Tracks.Hand.Name = FString::Printf(TEXT("%s right hand"), ProbeKind(Shadow->GetKind()));
			Tracks.Head.bShadow = Tracks.Hand.bShadow = true;
			Tracks.Kind = Shadow->GetKind();
		}
		const FTransform Body = Shadow->GetActorTransform();
		const USkeletalMeshComponent* Mesh = Shadow->GetLook().Body;
		const int32 Clip = static_cast<int32>(Shadow->GetLook().Current);
		const bool bImpulse = Shadow->GetLastImpulseFrame() == GFrameCounter;
		const double Dt = Tracks.Head.Samples.empty() ? 0.0 : GameDt;
		Tracks.Head.Samples.push_back(ProbeSample(Body.InverseTransformPosition(Mesh->GetBoneLocation(TEXT("head"))), Dt, Clip, bImpulse));
		Tracks.Hand.Samples.push_back(ProbeSample(Body.InverseTransformPosition(Mesh->GetBoneLocation(TEXT("hand_r"))), Dt, Clip, bImpulse));

		// The feet, in the world, while a run, sidestep or backpedal carries the body along.
		const double Speed = Shadow->GetVelocity().Size2D();
		const bool bTravelling = Speed > 200.0 && FGPShadowLook::IsTravel(Shadow->GetLook().Current) && Shadow->GetCharacterMovement()->IsMovingOnGround();
		if (bTravelling)
		{
			if (!Tracks.bTravelling || Tracks.TravelClip != Clip)
			{
				Tracks.Change = Tracks.bTravelling ? -2 : -1;
				Tracks.ClipTime = 0.0;
			}
			Tracks.ClipTime += GameDt;
			Tracks.TravelClip = Clip;
			const double Scale = Shadow->GetActorScale3D().Z;
			const double Floor = Shadow->GetActorLocation().Z - Shadow->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			const FName Balls[2] = {TEXT("ball_l"), TEXT("ball_r")};
			for (int32 Foot = 0; Foot < 2; ++Foot)
			{
				const FVector Ball = Mesh->GetBoneLocation(Balls[Foot]);
				GP::Motion::FFootSample S;
				S.X = Ball.X;
				S.Y = Ball.Y;
				S.Height = (Ball.Z - Floor) / Scale;
				S.Dt = Tracks.bTravelling ? GameDt : 0.0;
				S.BodySpeed = Speed;
				S.Tag = Tracks.ClipTime < 0.2 ? Tracks.Change : Clip;
				Tracks.Feet[Foot].push_back(S);
			}
			TravelTime[static_cast<int32>(Tracks.Kind)] += GameDt;
		}
		Tracks.bTravelling = bTravelling;

		// And in everything else it does on the ground: a foot that is down stays where it is.
		const bool bActing = !bTravelling && Shadow->GetCharacterMovement()->IsMovingOnGround();
		if (bActing)
		{
			const double Scale = Shadow->GetActorScale3D().Z;
			const double Floor = Shadow->GetActorLocation().Z - Shadow->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			const FName Balls[2] = {TEXT("ball_l"), TEXT("ball_r")};
			for (int32 Foot = 0; Foot < 2; ++Foot)
			{
				const FVector Ball = Mesh->GetBoneLocation(Balls[Foot]);
				GP::Motion::FFootSample S;
				S.X = Ball.X;
				S.Y = Ball.Y;
				S.Height = (Ball.Z - Floor) / Scale;
				S.Dt = Tracks.bActing ? GameDt : 0.0;
				S.BodySpeed = Speed;
				S.Tag = Clip;
				Tracks.ActFeet[Foot].push_back(S);
			}
		}
		Tracks.bActing = bActing;
	}
	// A Shadow that died or rose no longer: its tracks are complete.
	for (auto It = Shadows.CreateIterator(); It; ++It)
	{
		if (!Seen.Contains(It.Key()))
		{
			Close(It.Value().Head);
			Close(It.Value().Hand);
			CloseFeet(It.Value());
			It.RemoveCurrent();
		}
	}
}

void UGPMotionProbe::Close(FTrack& Track)
{
	if (Track.Samples.size() >= 10)
	{
		++TracksClosed;
		SamplesClosed += static_cast<int64>(Track.Samples.size());
		const std::vector<GP::Motion::FPop> Pops = GP::Motion::FindPops(Track.Samples);
		(Track.bShadow ? ShadowPops : HandPops) += static_cast<int32>(Pops.size());
		for (const double Jolt : GP::Motion::ChangeJolts(Track.Samples))
		{
			(Track.bShadow ? ShadowJolts : HandJolts).Add(Jolt);
		}
		const double P95 = GP::Motion::SpeedPercentile(Track.Samples, 0.95);
		if (Track.bShadow)
		{
			ShadowSpeedP95.Add(P95);
		}
		else
		{
			HandSpeedP95 = FMath::Max(HandSpeedP95, P95);
		}
		for (const GP::Motion::FPop& Pop : Pops)
		{
			double At = 0.0;
			for (int32 K = 0; K <= Pop.Index; ++K)
			{
				At += Track.Samples[K].Dt;
			}
			const int32 From = Track.Samples[FMath::Max(0, Pop.Index - 1)].Tag;
			const int32 To = Track.Samples[Pop.Index].Tag;
			const FString FromName = Track.bShadow ? FGPShadowLook::ClipName(static_cast<EGPClip>(From)) : AGPCharacter::HandClipName(From);
			const FString ToName = Track.bShadow ? FGPShadowLook::ClipName(static_cast<EGPClip>(To)) : AGPCharacter::HandClipName(To);
			Worst.Add({FString::Printf(TEXT("%s: %.1f cm in one frame, %.1fx its neighbours, %.2f s into the track (%d samples), clip %s%s%s"), *Track.Name, Pop.Jump, Pop.Ratio, At, static_cast<int32>(Track.Samples.size()),
				*FromName, From == To ? TEXT("") : TEXT(" -> "), From == To ? TEXT("") : *ToName), Pop.Ratio});
		}
		// The samples around each pop, for working out what caused it.
		for (const GP::Motion::FPop& Pop : Pops)
		{
			FString Around = FString::Printf(TEXT("%s pop at sample %d:\n"), *Track.Name, Pop.Index);
			for (int32 K = FMath::Max(1, Pop.Index - 4); K < FMath::Min(static_cast<int32>(Track.Samples.size()), Pop.Index + 5); ++K)
			{
				const GP::Motion::FSample& S = Track.Samples[K];
				const GP::Motion::FSample& B = Track.Samples[K - 1];
				Around += FString::Printf(TEXT("    %d: (%.2f, %.2f, %.2f) moved (%.2f, %.2f, %.2f) dt %.2f ms tag %d%s\n"), K, S.X, S.Y, S.Z,
					S.X - B.X, S.Y - B.Y, S.Z - B.Z, S.Dt * 1000.0, S.Tag, S.bImpulse ? TEXT(" impulse") : TEXT(""));
			}
			if (Details.Len() < 20000)
			{
				Details += Around;
			}
		}
		Worst.Sort([](const FFound& A, const FFound& B) { return A.Ratio > B.Ratio; });
		if (Worst.Num() > 10)
		{
			Worst.SetNum(10);
		}
	}
	Track.Samples.clear();
}

void UGPMotionProbe::CloseFeet(FShadowTracks& Tracks)
{
	// The ball of the foot rests 0.9 cm up; 3 cm allows for the bend of the clip between its keys.
	for (std::vector<GP::Motion::FFootSample>& Foot : Tracks.Feet)
	{
		Slides[static_cast<int32>(Tracks.Kind)].Add(GP::Motion::FootSlide(Foot, 3.0, &SlidesByClip));
		Foot.clear();
	}
	for (std::vector<GP::Motion::FFootSample>& Foot : Tracks.ActFeet)
	{
		GP::Motion::FootSlide(Foot, 3.0, &ActSlides);
		Foot.clear();
	}
}

void UGPMotionProbe::WriteReport()
{
	if (bReported)
	{
		return;
	}
	bReported = true;
	Close(RightTip);
	Close(LeftTip);
	for (auto& Pair : Shadows)
	{
		Close(Pair.Value.Head);
		Close(Pair.Value.Hand);
		CloseFeet(Pair.Value);
	}
	Shadows.Reset();
	ShadowSpeedP95.Sort();
	const double MedianShadowP95 = ShadowSpeedP95.IsEmpty() ? 0.0 : ShadowSpeedP95[ShadowSpeedP95.Num() / 2];
	FString Text = FString::Printf(TEXT("motion: %d tracks, %lld samples\n"), TracksClosed, SamplesClosed);
	Text += FString::Printf(TEXT("pops: hands %d, shadows %d\n"), HandPops, ShadowPops);
	Text += FString::Printf(TEXT("shadow footsteps played: %d\n"), UGPAudio::GetStepsPlayed());
	Text += FString::Printf(TEXT("liveliness (95th percentile speed): hands %.0f cm/s, shadows %.0f cm/s (median of tracks)\n"), HandSpeedP95, MedianShadowP95);
	Text += FString::Printf(TEXT("view: %.1f to %.1f degrees wide\n"), NarrowestView, WidestView);
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const GP::Motion::FFootSlide& Slide = Slides[Index];
		if (Slide.Plants > 0)
		{
			Text += FString::Printf(TEXT("feet, %s: %.1f s travelling, %d plants, slid %.1f cm per plant, %.0f%% of the body's own movement\n"),
				ProbeKind(static_cast<EGPShadowKind>(Index)), TravelTime[Index], Slide.Plants, Slide.PerPlant(), 100.0 * Slide.Share());
		}
	}
	for (const auto& [Clip, Slide] : SlidesByClip)
	{
		Text += FString::Printf(TEXT("  %s: %.1f s planted, slid %.0f%%\n"), Clip == -1 ? TEXT("setting off") : Clip == -2 ? TEXT("changing way") : FGPShadowLook::ClipName(static_cast<EGPClip>(Clip)), Slide.PlantedTime, 100.0 * Slide.Share());
	}
	GP::Motion::FFootSlide Acts;
	FString ActText;
	for (const auto& [Clip, Slide] : ActSlides)
	{
		Acts.Add(Slide);
		ActText += FString::Printf(TEXT("  %s: %.1f s planted, slid %.0f cm a second, the body moved %.0f\n"), FGPShadowLook::ClipName(static_cast<EGPClip>(Clip)), Slide.PlantedTime, Slide.Slid / FMath::Max(0.01, Slide.PlantedTime), Slide.Travelled / FMath::Max(0.01, Slide.PlantedTime));
	}
	if (Acts.PlantedTime > 0.0)
	{
		Text += FString::Printf(TEXT("feet in every other move: %.1f s planted, slid %.1f cm a second\n"), Acts.PlantedTime, Acts.Slid / Acts.PlantedTime) + ActText;
	}
	const auto Jolts = [&Text](const TCHAR* Who, TArray<double>& Found)
	{
		if (!Found.IsEmpty())
		{
			Found.Sort();
			Text += FString::Printf(TEXT("changes of clip, %s: %d, the speed breaks by %.0f cm/s (median), %.0f (95th percentile)\n"), Who, Found.Num(), Found[Found.Num() / 2], Found[FMath::Min(Found.Num() - 1, Found.Num() * 95 / 100)]);
		}
	};
	Jolts(TEXT("Shadows"), ShadowJolts);
	Jolts(TEXT("hands"), HandJolts);
	for (const FFound& Found : Worst)
	{
		Text += TEXT("  ") + Found.Text + TEXT("\n");
	}
	if (!Details.IsEmpty())
	{
		Text += TEXT("details:\n") + Details;
	}
	if (!FramesDir.IsEmpty())
	{
		Text += FString::Printf(TEXT("frames: %d of %d saved to %s\n"), FramesSaved, FramesWanted, *FramesDir);
	}
	FFileHelper::SaveStringToFile(Text, *ReportPath);
	UE_LOG(LogGunParry, Log, TEXT("Motion: %s"), *Text.Replace(TEXT("\n"), TEXT(" | ")));
}

void UGPMotionProbe::OnFrame(int32 Width, int32 Height, const TArray<FColor>& Colors)
{
	UGameViewportClient::OnScreenshotCaptured().Remove(FrameHandle);
	FrameHandle.Reset();
	bFramePending = false;
	IImageWrapperModule& Images = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	TSharedPtr<IImageWrapper> Png = Images.CreateImageWrapper(EImageFormat::PNG);
	if (Png && Png->SetRaw(Colors.GetData(), Colors.Num() * sizeof(FColor), Width, Height, ERGBFormat::BGRA, 8))
	{
		FFileHelper::SaveArrayToFile(Png->GetCompressed(), *FPaths::Combine(FramesDir, FString::Printf(TEXT("frame_%03d.png"), FramesSaved)));
	}
	++FramesSaved;
}
