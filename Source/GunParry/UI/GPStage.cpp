// Copyright 2026-2027 Cinqic. All rights reserved.

#include "UI/GPStage.h"

#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Player/GPPlayerController.h"

namespace
{
	struct FStageMark
	{
		FVector2D Place;
		float Yaw;
		bool bThere;
	};

	struct FStageSpot
	{
		FVector Eye;
		FVector Subject;
		float Side;     // where the subject stands: 0 the middle of a 16:9 picture, 1 its right edge
		float Fov;      // horizontal at 16:9
		float Travel;   // how far the camera drifts sideways, cm
		FStageMark Marks[3];
	};

	// The menus' ink panel covers the left of the picture, so each subject stands in what is left.
	const FStageSpot StageSpots[] = {
		// Title: the Lamp Court, the player's Shadow in front, two of the others behind it.
		{FVector(-160, -640, 116), FVector(-20, -340, 132), 0.36f, 74.f, 20.f, {{FVector2D(-20, -340), -96.f, true}, {FVector2D(196, -196), -127.f, true}, {FVector2D(300, 215), -112.f, true}}},
		// Settings, Controls, Display: under the cracked bell.
		{FVector(-1385, 1395, 128), FVector(-1650, 1650, 300), 0.55f, 84.f, 16.f, {}},
		// Extras: the candle shrine and its rose window.
		{FVector(-1700, -1290, 138), FVector(-1650, -1850, 262), 0.40f, 84.f, 24.f, {}},
		// Records: over the effigies on the tombs.
		{FVector(-430, 1400, 218), FVector(-120, 1640, 120), 0.52f, 78.f, 20.f, {}},
		// Stats: the broken faceless statue.
		{FVector(1385, -1390, 104), FVector(1680, -1620, 300), 0.55f, 84.f, 16.f, {}},
		// Credits: the stair to the dark door.
		{FVector(1385, 1385, 150), FVector(1800, 1690, 330), 0.52f, 84.f, 18.f, {}},
		// The Bleak: the pillar the whole hall is wired to.
		{FVector(-560, -420, 150), FVector(0, 0, 330), 0.52f, 84.f, 18.f, {}},
	};

	int32 StageSpotFor(EGPScreen Screen)
	{
		switch (Screen)
		{
		case EGPScreen::Settings:
		case EGPScreen::Controls:
		case EGPScreen::Display: return 1;
		case EGPScreen::Extras: return 2;
		case EGPScreen::Leaderboard: return 3;
		case EGPScreen::Stats: return 4;
		case EGPScreen::Credits: return 5;
		case EGPScreen::Lore: return 6;
		default: return 0;
		}
	}
}

AGPStage::AGPStage()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(RootComponent);
	Camera->bConstrainAspectRatio = false;
	const TCHAR* const Names[CastCount] = {TEXT("Hero"), TEXT("Red"), TEXT("Green")};
	for (int32 Index = 0; Index < CastCount; ++Index)
	{
		Marks[Index] = CreateDefaultSubobject<USceneComponent>(*FString::Printf(TEXT("%sMark"), Names[Index]));
		Marks[Index]->SetupAttachment(RootComponent);
		Cast[Index] = FGPShadowLook::Create(this, Marks[Index], Names[Index], false);
	}
}

void AGPStage::BeginPlay()
{
	Super::BeginPlay();
	const GP::EPaletteColor Eyes[CastCount] = {GP::EPaletteColor::Azure, GP::EPaletteColor::Crimson, GP::EPaletteColor::Emerald};
	for (int32 Index = 0; Index < CastCount; ++Index)
	{
		Cast[Index].Setup(Eyes[Index], Eyes[Index], false);
		Cast[Index].SetPose(0.f, 0.f, 0.f);
		// Each breathes in its own time.
		Cast[Index].Play(EGPClip::Idle, true, 0.92f + 0.07f * Index, 0.31f * Index);
	}
	Hide();
}

void AGPStage::Show(EGPScreen Screen)
{
	const int32 Wanted = StageSpotFor(Screen);
	if (Wanted != Spot)
	{
		Spot = Wanted;
		ShownAt = FPlatformTime::Seconds();
		for (int32 Index = 0; Index < CastCount; ++Index)
		{
			const FStageMark& Mark = StageSpots[Spot].Marks[Index];
			Marks[Index]->SetWorldLocationAndRotation(FVector(Mark.Place, 92.f), FRotator(0.f, Mark.Yaw, 0.f));
			Cast[Index].SetVisible(Mark.bThere);
		}
	}
	if (AimedAt >= 0.0)
	{
		AimedAt = -1.0;
		Cast[0].Play(EGPClip::Idle, true, 0.92f);
	}
	SetActorTickEnabled(true);
	Tick(0.f);
}

void AGPStage::Hide()
{
	Spot = -1;
	AimedAt = -1.0;
	for (FGPShadowLook& Look : Cast)
	{
		Look.SetVisible(false);
	}
	SetActorTickEnabled(false);
}

void AGPStage::TakeAim()
{
	if (Spot == 0)
	{
		AimedAt = FPlatformTime::Seconds();
		Cast[0].Play(EGPClip::Point, false, 1.6f);
	}
}

void AGPStage::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (Spot < 0)
	{
		return;
	}
	const FStageSpot& S = StageSpots[Spot];
	const double RealNow = FPlatformTime::Seconds();
	const float T = static_cast<float>(RealNow - ShownAt);
	const FVector Forward = (S.Subject - S.Eye).GetSafeNormal();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward).GetSafeNormal();
	// A slow sway from side to side, a slower breath up and down, and a step closer over the first
	// quarter of a minute. When the Shadow takes aim the camera leans in with it.
	const float Closer = 26.f * (1.f - FMath::Exp(-T / 7.f));
	const float Aiming = AimedAt < 0.0 ? 0.f : FMath::Clamp(static_cast<float>(RealNow - AimedAt) * 5.f, 0.f, 1.f);
	const FVector Eye = S.Eye + Right * S.Travel * FMath::Sin(T * 0.23f) + FVector::UpVector * 4.f * FMath::Sin(T * 0.37f) + Forward * (Closer + 30.f * Aiming);
	// Look at the subject, then turn away to the left until it stands where it should.
	FRotator Look = (S.Subject - Eye).Rotation();
	Look.Yaw -= FMath::RadiansToDegrees(FMath::Atan(S.Side * FMath::Tan(FMath::DegreesToRadians(S.Fov * 0.5f))));
	Camera->SetWorldLocationAndRotation(Eye, Look);
	Camera->SetFieldOfView(S.Fov);
	// The Shadow in front glances about, as if it were waiting for something; taking aim, it turns to you.
	const FStageMark& Hero = S.Marks[0];
	const float ToEye = FMath::FindDeltaAngleDegrees(Hero.Yaw, static_cast<float>((FVector(Eye.X, Eye.Y, 0.0) - FVector(Hero.Place, 0.0)).Rotation().Yaw));
	Cast[0].SetPose(0.f, FMath::Lerp(9.f * FMath::Sin(T * 0.31f) * FMath::Sin(T * 0.13f + 1.f), ToEye, Aiming), 0.f, DeltaTime);
	for (int32 Index = 0; Index < CastCount; ++Index)
	{
		Cast[Index].ShadeFloor(S.Marks[Index].bThere ? 1.f : 0.f);
	}
}
