// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GPCore/GPMotion.h"
#include "Shadows/GPShadow.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "GPMotionProbe.generated.h"

/**
 * The motion check: lets Claude see movement, not just still frames. Driven from the command line
 * (works in Shipping), usually with -GPBot=play and -GPQuitAfter:
 *   -GPMotion=<file.txt>   every frame, sample both first-person fingertips (in the camera's space)
 *                          and every Shadow's head and right hand (in its own space); at the end,
 *                          write how many pops each had (GPCore/GPMotion.h: one frame that jumps
 *                          far faster than the frames around it), the worst ones with the clips
 *                          that were playing, and how lively each was overall; and how far each
 *                          travelling Shadow's feet slid over the floor while they were down
 *   -GPFrames=<folder>     save consecutive frames as frame_000.png ... from -GPFramesAt=<s> (after
 *                          the world starts, default 12) for -GPFramesCount=<n> (default 90),
 *                          or from -GPFramesGameAt=<s> of game time (with -usefixedtimestep -fps=30 every frame is
 *                          a thirtieth of a second, however long saving it takes);
 *                          Tools/proof/frames_sheet.py turns them into a contact sheet and a GIF
 *   -GPEveryWay            (not in Shipping) Shadows walk every way round instead of hunting, so
 *                          the sidesteps and the turned hips get checked too
 * Intended kicks (shots, hits, landings) may snap; only jumps without one count.
 */
UCLASS()
class GUNPARRY_API UGPMotionProbe : public UGameInstanceSubsystem, public FTickableGameObject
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
	struct FTrack
	{
		FString Name;
		bool bShadow = false;
		std::vector<GP::Motion::FSample> Samples;
	};
	struct FShadowTracks
	{
		FTrack Head;
		FTrack Hand;
		// The feet while the body travels, one list per foot; a pause in the travel breaks them.
		std::vector<GP::Motion::FFootSample> Feet[2];
		std::vector<GP::Motion::FFootSample> ActFeet[2]; // the same while it stands, strikes, reels or guards
		bool bActing = false;
		bool bTravelling = false;
		int32 TravelClip = -1;
		double ClipTime = 0.0; // how long that clip has been on top
		int32 Change = -1;     // how it came on: -1 setting off, -2 from another way of travelling
		EGPShadowKind Kind = EGPShadowKind::RedEye;
	};
	struct FFound
	{
		FString Text;
		double Ratio = 0.0;
	};

	void SampleHands(class AGPCharacter& Player, double RealDt);
	void SampleShadows(const UWorld& World, double GameDt);
	/** Counts a finished track's pops into the totals. */
	void Close(FTrack& Track);
	void CloseFeet(FShadowTracks& Tracks);
	void WriteReport();
	void OnFrame(int32 Width, int32 Height, const TArray<FColor>& Colors);

	bool bActive = false;
	FString ReportPath;
	FString FramesDir;
	double FramesAt = 12.0;
	double FramesGameAt = -1.0;
	int32 FramesWanted = 90;
	int32 FramesSaved = 0;
	bool bFramePending = false;
	FDelegateHandle FrameHandle;

	double StartReal = -1.0;   // when the world began play
	double LastReal = 0.0;
	double LastGame = 0.0;
	bool bReported = false;

	FTrack RightTip;
	FTrack LeftTip;
	TMap<TWeakObjectPtr<AGPShadow>, FShadowTracks> Shadows;

	int32 TracksClosed = 0;
	int64 SamplesClosed = 0;
	int32 HandPops = 0;
	float NarrowestView = 360.f; // the field of view: Rage and the parry open it
	float WidestView = 0.f;
	int32 ShadowPops = 0;
	TArray<FFound> Worst;
	FString Details;   // samples around each pop (capped)
	TArray<double> ShadowSpeedP95;
	GP::Motion::FFootSlide Slides[3]; // by EGPShadowKind
	double TravelTime[3] = {0.0, 0.0, 0.0};
	std::map<int, GP::Motion::FFootSlide> SlidesByClip; // or -1: setting off, -2: changing way
	std::map<int, GP::Motion::FFootSlide> ActSlides; // the feet in every clip that does not travel
	TArray<double> ShadowJolts; // how hard motion breaks at a change of clip, cm/s
	TArray<double> HandJolts;
	double HandSpeedP95 = 0.0;
};
