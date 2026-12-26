// Copyright 2026-2027 Cinqic. All rights reserved.

#include "Effects/GPEffectsSubsystem.h"

#include "Audio/GPAudio.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"

namespace
{
	constexpr double EffectsStreakTime = 0.35; // seconds from the Shadow to the player
	constexpr float EffectsStreakSize = 70.f;
	constexpr double EffectsMarkLife = 9.0;    // seconds a mark stays ...
	constexpr double EffectsMarkDry = 1.0;     // ... the last of them drying up
	constexpr float EffectsMarkSpread = 0.05f; // seconds for the blot to spread as it lands
	constexpr float EffectsTracerSpeed = 16000.f; // cm/s: a few frames across the arena
	constexpr float EffectsTracerLength = 260.f;
}

bool UGPEffectsSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

TStatId UGPEffectsSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGPEffectsSubsystem, STATGROUP_Tickables);
}

void UGPEffectsSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	Cards.SetNum(PoolSize);
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	VisualActor = InWorld.SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	USceneComponent* Root = NewObject<USceneComponent>(VisualActor, TEXT("Root"));
	VisualActor->SetRootComponent(Root);
	Root->RegisterComponent();
	UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/GunParry/Look/M_Effect.M_Effect"));
	UMaterialInterface* Flat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/GunParry/Look/M_Swatch_Unlit.M_Swatch_Unlit"));
	const auto MakeVisual = [this, Root](UStaticMesh* Mesh, UMaterialInterface* Look)
	{
		UStaticMeshComponent* Card = NewObject<UStaticMeshComponent>(VisualActor);
		Card->SetStaticMesh(Mesh);
		Card->SetMaterial(0, Look);
		Card->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Card->SetCastShadow(false);
		Card->SetupAttachment(Root);
		Card->SetUsingAbsoluteLocation(true);
		Card->SetUsingAbsoluteRotation(true);
		Card->SetUsingAbsoluteScale(true);
		Card->RegisterComponent();
		Card->SetVisibility(false);
		return Card;
	};
	for (int32 Index = 0; Index < PoolSize; ++Index)
	{
		Visuals.Add(MakeVisual(Plane, Material));
	}
	Marks.SetNum(MarkPool);
	for (int32 Index = 0; Index < MarkPool; ++Index)
	{
		// The fullest frame of the ink splash, in ink.
		UStaticMeshComponent* Blot = MakeVisual(Plane, Material);
		Blot->SetCustomPrimitiveDataFloat(0, static_cast<float>(GP::EPaletteColor::Ink));
		Blot->SetCustomPrimitiveDataFloat(1, 1.f);
		Blot->SetCustomPrimitiveDataFloat(2, static_cast<float>(EGPEffect::InkSplash));
		Blot->SetCustomPrimitiveDataFloat(3, 3.f);
		MarkVisuals.Add(Blot);
	}
	Tracers.SetNum(TracerPool);
	for (int32 Index = 0; Index < TracerPool; ++Index)
	{
		UStaticMeshComponent* Dash = MakeVisual(Cube, Flat);
		Dash->SetCustomPrimitiveDataFloat(0, static_cast<float>(GP::EPaletteColor::Chalk));
		Dash->SetCustomPrimitiveDataFloat(1, 4.f);
		TracerVisuals.Add(Dash);
	}
}

int32 UGPEffectsSubsystem::Take()
{
	int32 Oldest = 0;
	for (int32 Index = 0; Index < Cards.Num(); ++Index)
	{
		if (!Cards[Index].bActive)
		{
			return Index;
		}
		Oldest = Cards[Index].Start < Cards[Oldest].Start ? Index : Oldest;
	}
	return Oldest;
}

void UGPEffectsSubsystem::Play(EGPEffect Effect, const FVector& Location, GP::EPaletteColor Color, float Size, float Fps, int32 FrameCount)
{
	Spawn(Effect, Location, Color, Size, Fps, FrameCount);
}

void UGPEffectsSubsystem::PlayOn(EGPEffect Effect, const USceneComponent* On, FName Bone, const FVector& Location, GP::EPaletteColor Color, float Size, float Fps, int32 FrameCount)
{
	const int32 Index = Spawn(Effect, Location, Color, Size, Fps, FrameCount);
	if (Index != INDEX_NONE && On)
	{
		Cards[Index].On = On;
		Cards[Index].Bone = Bone;
		Cards[Index].Offset = On->GetSocketTransform(Bone).InverseTransformPosition(Location);
	}
}

int32 UGPEffectsSubsystem::Spawn(EGPEffect Effect, const FVector& Location, GP::EPaletteColor Color, float Size, float Fps, int32 FrameCount)
{
	if (Cards.Num() == 0 || Visuals.Num() != Cards.Num())
	{
		return INDEX_NONE;
	}
	const int32 Index = Take();
	FCard& C = Cards[Index];
	C = FCard();
	C.bActive = true;
	C.Effect = Effect;
	C.Location = Location;
	C.Start = GetWorld()->GetTimeSeconds();
	C.Fps = FMath::Max(1.f, Fps);
	C.FrameCount = FMath::Clamp(FrameCount, 1, Frames);
	C.Size = Size;
	C.Roll = FMath::FRandRange(0.f, 360.f); // every splash and ring lands at its own angle
	UStaticMeshComponent* Card = Visuals[Index];
	Card->SetCustomPrimitiveDataFloat(0, static_cast<float>(Color));
	Card->SetCustomPrimitiveDataFloat(1, Color == GP::EPaletteColor::Ink ? 1.f : 4.f);
	Card->SetCustomPrimitiveDataFloat(2, static_cast<float>(Effect));
	Card->SetCustomPrimitiveDataFloat(3, 0.f);
	return Index;
}

void UGPEffectsSubsystem::Streak(const FVector& From, GP::EPaletteColor Color, float ChimePitch)
{
	const int32 Index = Spawn(EGPEffect::Spark, From, Color, EffectsStreakSize, 16.f, Frames);
	if (Index != INDEX_NONE)
	{
		Cards[Index].bStreak = true;
		Cards[Index].From = From;
		Cards[Index].ChimePitch = ChimePitch;
	}
}

void UGPEffectsSubsystem::Mark(const FVector& Location, const FVector& Normal, float Size)
{
	if (!MarkVisuals.IsValidIndex(NextMark))
	{
		return;
	}
	const FVector Out = Normal.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	FMark& M = Marks[NextMark];
	M.bActive = true;
	M.Start = GetWorld()->GetTimeSeconds();
	M.Size = Size * FMath::FRandRange(0.8f, 1.25f);
	// Flat on the surface, turned at random; each a hair further out than the last, so overlapping
	// marks never fight for the same depth.
	const FQuat Spin(Out, FMath::FRandRange(0.f, UE_TWO_PI));
	MarkVisuals[NextMark]->SetWorldLocationAndRotation(Location + Out * (0.4f + 0.02f * NextMark), Spin * FRotationMatrix::MakeFromZ(Out).ToQuat());
	NextMark = (NextMark + 1) % MarkPool;
}

void UGPEffectsSubsystem::Tracer(const FVector& From, const FVector& To, float Width)
{
	// Point blank there is nothing to see it cross.
	if (!TracerVisuals.IsValidIndex(NextTracer) || FVector::DistSquared(From, To) < FMath::Square(200.f))
	{
		return;
	}
	Tracers[NextTracer] = {true, GetWorld()->GetTimeSeconds(), From, To, Width};
	TracerVisuals[NextTracer]->SetWorldRotation((To - From).Rotation());
	NextTracer = (NextTracer + 1) % TracerPool;
}

void UGPEffectsSubsystem::TickMarks(double Now)
{
	for (int32 Index = 0; Index < Marks.Num(); ++Index)
	{
		FMark& M = Marks[Index];
		if (!M.bActive)
		{
			continue;
		}
		const double Age = Now - M.Start;
		M.bActive = Age < EffectsMarkLife;
		MarkVisuals[Index]->SetVisibility(M.bActive);
		if (M.bActive)
		{
			const float Spread = FMath::Clamp(static_cast<float>(Age) / EffectsMarkSpread, 0.35f, 1.f);
			const float Dry = FMath::Clamp(static_cast<float>((EffectsMarkLife - Age) / EffectsMarkDry), 0.f, 1.f);
			MarkVisuals[Index]->SetWorldScale3D(FVector(FMath::Max(0.001f, M.Size * Spread * Dry / 100.f)));
		}
	}
}

void UGPEffectsSubsystem::TickTracers(double Now)
{
	for (int32 Index = 0; Index < Tracers.Num(); ++Index)
	{
		FTracer& T = Tracers[Index];
		if (!T.bActive)
		{
			continue;
		}
		const float Total = static_cast<float>(FVector::Dist(T.From, T.To));
		// The head starts a dash's length out, so even its first frame shows a full dash.
		const float Head = EffectsTracerLength + static_cast<float>(Now - T.Start) * EffectsTracerSpeed;
		const float Tail = Head - EffectsTracerLength;
		T.bActive = Tail < Total;
		TracerVisuals[Index]->SetVisibility(T.bActive);
		if (T.bActive)
		{
			const float Near = FMath::Max(12.f, Tail); // just clear of the fingertip
			const float Far = FMath::Max(Near + 1.f, FMath::Min(Head, Total));
			TracerVisuals[Index]->SetWorldLocation(T.From + (T.To - T.From) / Total * ((Near + Far) * 0.5f));
			TracerVisuals[Index]->SetWorldScale3D(FVector((Far - Near) / 100.f, T.Width / 100.f, T.Width / 100.f));
		}
	}
}

void UGPEffectsSubsystem::Clear()
{
	for (int32 Index = 0; Index < Marks.Num(); ++Index)
	{
		Marks[Index].bActive = false;
		MarkVisuals[Index]->SetVisibility(false);
	}
	for (int32 Index = 0; Index < Tracers.Num(); ++Index)
	{
		Tracers[Index].bActive = false;
		TracerVisuals[Index]->SetVisibility(false);
	}
	for (int32 Index = 0; Index < Cards.Num(); ++Index)
	{
		Cards[Index].bActive = false;
		if (Visuals.IsValidIndex(Index))
		{
			Visuals[Index]->SetVisibility(false);
		}
	}
}

int32 UGPEffectsSubsystem::GetActiveCount() const
{
	int32 Count = 0;
	for (const FCard& C : Cards)
	{
		Count += C.bActive ? 1 : 0;
	}
	return Count;
}

bool UGPEffectsSubsystem::GetView(FVector& OutLocation, FRotator& OutRotation) const
{
	const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	if (!Controller || !Controller->PlayerCameraManager)
	{
		return false;
	}
	OutLocation = Controller->PlayerCameraManager->GetCameraLocation();
	OutRotation = Controller->PlayerCameraManager->GetCameraRotation();
	return true;
}

void UGPEffectsSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	TickMarks(GetWorld()->GetTimeSeconds());
	TickTracers(GetWorld()->GetTimeSeconds());
	FVector View;
	FRotator ViewRotation;
	if (!GetView(View, ViewRotation))
	{
		return;
	}
	const FVector ViewForward = ViewRotation.Vector();
	const FVector ViewUp = FRotationMatrix(ViewRotation).GetUnitAxis(EAxis::Z);
	const double Now = GetWorld()->GetTimeSeconds();
	for (int32 Index = 0; Index < Cards.Num(); ++Index)
	{
		FCard& C = Cards[Index];
		UStaticMeshComponent* Card = Visuals[Index];
		if (!C.bActive)
		{
			continue;
		}
		const double Age = Now - C.Start;
		FVector Motion = FVector::ZeroVector;
		int32 Frame = static_cast<int32>(Age * C.Fps);
		if (const USceneComponent* On = C.On.Get())
		{
			C.Location = On->GetSocketTransform(C.Bone).TransformPosition(C.Offset);
		}
		if (C.bStreak)
		{
			// Into the player: a point just below the centre of the view, easing in.
			const float T = static_cast<float>(FMath::Clamp(Age / EffectsStreakTime, 0.0, 1.0));
			const FVector Target = View + ViewForward * 60.f - ViewUp * 25.f;
			const FVector Previous = C.Location;
			C.Location = FMath::Lerp(C.From, Target, T * T);
			Motion = C.Location - Previous;
			Frame %= Frames;
			if (T >= 1.f)
			{
				C.bActive = false;
				if (C.ChimePitch > 0.f)
				{
					UGPAudio::Play2D(this, EGPSound::Reward, C.ChimePitch, 0.7f);
				}
			}
		}
		else if (Frame >= C.FrameCount)
		{
			C.bActive = false;
		}
		if (!C.bActive)
		{
			Card->SetVisibility(false);
			continue;
		}
		// Face the camera. The card's X runs along the art's U: a streak's spark points along its
		// motion so the tail trails; everything else turns by its own random roll.
		const FVector Normal = (View - C.Location).GetSafeNormal();
		FVector Across = Motion.IsNearlyZero() ? FVector::ZeroVector : FVector::VectorPlaneProject(Motion, Normal).GetSafeNormal();
		if (Across.IsNearlyZero())
		{
			const FVector Right = FVector::CrossProduct(ViewUp, Normal).GetSafeNormal();
			const FVector Up = FVector::CrossProduct(Normal, Right);
			const float R = FMath::DegreesToRadians(C.Roll);
			Across = Right * FMath::Cos(R) + Up * FMath::Sin(R);
		}
		Card->SetWorldLocationAndRotation(C.Location, FRotationMatrix::MakeFromXZ(Across, Normal).Rotator());
		// A streak keeps about the same size on screen as it closes in, instead of swelling.
		const float Near = C.bStreak ? FMath::Clamp(static_cast<float>(FVector::Dist(View, C.Location)) / 500.f, 0.08f, 1.f) : 1.f;
		Card->SetWorldScale3D(FVector(C.Size * Near / 100.f));
		Card->SetCustomPrimitiveDataFloat(3, static_cast<float>(Frame));
		Card->SetVisibility(true);
	}
}
