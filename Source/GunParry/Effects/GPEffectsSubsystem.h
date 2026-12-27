// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GPCore/GPPalette.h"
#include "Subsystems/WorldSubsystem.h"
#include "GPEffectsSubsystem.generated.h"

class AActor;
class UStaticMeshComponent;

/** The rows of the flipbook atlas (Tools/art/make_flipbooks.py). */
enum class EGPEffect : uint8
{
	InkSplash = 0,
	MuzzleStar = 1,
	ParryRing = 2,
	Spark = 3,
};

/**
 * Section 14's effects: flipbook cards (M_Effect, one atlas) that always face the camera. 64 are
 * pooled at start, nothing is spawned mid-fight; when the pool is full the oldest card is reused.
 * Cards run on game time, so hit-stop freezes them with everything else.
 *
 * A shot that misses leaves a mark: a blot of ink lying flat on the surface, which stays a while and
 * dries up. A tracer is a short chalk dash that flies from the fingertip to where the shot landed.
 * Both have their own small pools, so they never push out a parry ring or a splash.
 *
 * A reward streak is a spark that flies from a dead Shadow's eyes into the player, in the eyes'
 * color ("you are taking its light"), and chimes when it arrives.
 */
UCLASS()
class GUNPARRY_API UGPEffectsSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static constexpr int32 PoolSize = 64;
	static constexpr int32 Frames = 8;
	static constexpr int32 MarkPool = 32;
	static constexpr int32 TracerPool = 8;

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Plays the first FrameCount frames of an effect at Fps, Size centimetres across. */
	void Play(EGPEffect Effect, const FVector& Location, GP::EPaletteColor Color, float Size, float Fps = 12.f, int32 FrameCount = Frames);
	/** The same, but it stays on a bone that moves (a muzzle star on the finger the shot throws up). */
	void PlayOn(EGPEffect Effect, const USceneComponent* On, FName Bone, const FVector& Location, GP::EPaletteColor Color, float Size, float Fps, int32 FrameCount);
	/** A reward streak from a dead Shadow's eyes to the player; ChimePitch 0 arrives silently. */
	void Streak(const FVector& From, GP::EPaletteColor Color, float ChimePitch);
	/** A miss: a blot of ink Size centimetres across on a surface. */
	void Mark(const FVector& Location, const FVector& Normal, float Size);
	/** The dash of a shot from From to To; Width in centimetres. */
	void Tracer(const FVector& From, const FVector& To, float Width);
	void Clear();

	int32 GetActiveCount() const;

private:
	struct FCard
	{
		bool bActive = false;
		bool bStreak = false;
		EGPEffect Effect = EGPEffect::InkSplash;
		FVector Location = FVector::ZeroVector;
		FVector From = FVector::ZeroVector;
		TWeakObjectPtr<const USceneComponent> On; // rides on this bone, Offset from it
		FName Bone;
		FVector Offset = FVector::ZeroVector;
		double Start = 0.0;
		float Fps = 12.f;
		int32 FrameCount = Frames;
		float Size = 100.f;
		float Roll = 0.f;
		float ChimePitch = 0.f;
	};

	struct FMark
	{
		bool bActive = false;
		double Start = 0.0;
		float Size = 10.f;
	};
	struct FTracer
	{
		bool bActive = false;
		double Start = 0.0;
		FVector From = FVector::ZeroVector;
		FVector To = FVector::ZeroVector;
		float Width = 1.f;
	};

	void TickMarks(double Now);
	void TickTracers(double Now);
	int32 Take();
	int32 Spawn(EGPEffect Effect, const FVector& Location, GP::EPaletteColor Color, float Size, float Fps, int32 FrameCount);
	bool GetView(FVector& OutLocation, FRotator& OutRotation) const;

	TArray<FCard> Cards;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Visuals;
	TArray<FMark> Marks;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> MarkVisuals;
	int32 NextMark = 0;
	TArray<FTracer> Tracers;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> TracerVisuals;
	int32 NextTracer = 0;
	UPROPERTY()
	TObjectPtr<AActor> VisualActor;
};
