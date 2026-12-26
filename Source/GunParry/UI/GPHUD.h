// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "GPHUD.generated.h"

namespace GPHud
{
	enum class EFace : uint8;
	enum class EBrush : uint8;
}

/**
 * Everything on screen, drawn on the canvas in the five colors (section 16). Canvas drawing exists
 * in Shipping builds (debug drawing does not), and it is text, so it reviews as a diff.
 *
 * In play: crosshair (azure; white on a parry; grey when the shot would hit cover), threat markers
 * for off-screen wind-ups and incoming shots, health (bottom left), ammo (bottom right), Rage
 * (bottom centre), score and combo (top right), wave (top left), Boss health (top centre), and the
 * onboarding prompts. Then the results screen, the menus, the content note and the opening.
 * The HUD stays inside a 16:9 safe area on wider screens.
 *
 * The debug overlay (Defend state, press and contact times, attack slots, frame time) is on by
 * default outside Shipping; -GPDebugOverlay / gp.DebugOverlay 1 turns it on anywhere.
 */
UCLASS()
class GUNPARRY_API AGPHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

	static bool IsOverlayEnabled();
	/** For automated captures that must not show the HUD. */
	static void SetOverlaySuppressed(bool bSuppressed);

	TArray<FString> BuildOverlayLines() const;

private:
	void DrawOverlay();
	void DrawGameHud();
	void DrawThreats();
	/** Arcs toward where the last blows came from. */
	void DrawHurts(const class AGPCharacter& Player);
	/** Degrees from the middle of the view to where a blow came from, positive to the right. */
	double HurtBearing(const FVector& From) const;
	void DrawCaptions();
	void DrawWaveBanner();
	void NoteScore(int64 Score, double RealNow);
	void DrawScorePops(float Cx, float Cy);

	// GPHUDMenus.cpp
	void DrawResults();
	void DrawMenu();
	void DrawContentNote();
	void DrawOpening();
	void DrawTitleLogo(float X, float Y, float S);
	void DrawWipe();
	/** The menus' ink panel from the left edge to X, with its torn edge beyond. */
	void Panel(float X);
	/** One menu entry with its brush stroke when chosen; returns its hit box. */
	FBox2D Entry(const FString& Label, float X, float Y, float Pixels, bool bChosen, float Grow, float PanelX);
	/** The keys that work here, along the bottom of the panel. */
	void KeyHints(float X, float Y, float S, bool bAdjust, bool bBack);

	void Text(const FString& Value, float X, float Y, const FColor& Color, float Size, float AlignX = 0.f);
	/** Text in either face at a size in screen pixels; Tracking in thousandths of an em. */
	void Type(const FString& Value, float X, float Y, float Pixels, const FColor& Color, GPHud::EFace Face, float AlignX = 0.f, float Tracking = 0.f, bool bOutline = false);
	float TypeWidth(const FString& Value, float Pixels, GPHud::EFace Face, float Tracking = 0.f) const;
	/** One of the brush shapes, stretched and colored; bFlip mirrors it. */
	void Paint(GPHud::EBrush Shape, float X, float Y, float W, float H, const FColor& Color, bool bFlip = false, float U0 = 0.f, float U1 = 1.f);
	void Plate(const FString& Value, float Cx, float Y, float Pixels, const FColor& Color, GPHud::EFace Face);
	void Hatch(float X, float Y, float W, float H, const FColor& Color);
	void Bar(float X, float Y, float W, float H, float Fill, const FColor& Back, const FColor& Front, float Trail = 0.f);

	FBox2D SafeArea() const;
	float UiScale() const;

	double SmoothedFrameMs = 0.0;
	double SmoothedGpuMs = 0.0;
	double ShownScore = 0.0;

	struct FScorePop
	{
		int64 Amount;
		double RealTime;
	};
	TArray<FScorePop> ScorePops;
	int64 LastScore = -1;
	float HealthTrail = 0.f;
	double HealthTrailHold = 0.0;
	int32 BannerWave = 0;
	double BannerAt = -1.0;
	int32 ResultRowsShown = 0;
};
