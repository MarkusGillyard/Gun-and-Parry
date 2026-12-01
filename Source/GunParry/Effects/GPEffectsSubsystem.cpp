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
	UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/GunParry/Look/M_Effect.M_Effect"));
	for (int32 Index = 0; Index < PoolSize; ++Index)
	{
		UStaticMeshComponent* Card = NewObject<UStaticMeshComponent>(VisualActor);
		Card->SetStaticMesh(Plane);
		Card->SetMaterial(0, Material);
		Card->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Card->SetCastShadow(false);
		Card->SetupAttachment(Root);
		Card->SetUsingAbsoluteLocation(true);
		Card->SetUsingAbsoluteRotation(true);
		Card->SetUsingAbsoluteScale(true);
		Card->RegisterComponent();
		Card->SetVisibility(false);
		Visuals.Add(Card);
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

void UGPEffectsSubsystem::Clear()
{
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
