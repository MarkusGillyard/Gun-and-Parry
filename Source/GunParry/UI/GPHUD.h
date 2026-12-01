// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "GPHUD.generated.h"

class UFont;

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
	void DrawResults();
	void DrawMenu();
	void DrawContentNote();
	void DrawOpening();
	void DrawTitleLogo(float CenterY);

	void DrawCaptions();
	void Text(const FString& Value, float X, float Y, const FColor& Color, float Size, float AlignX = 0.f);
	void Bar(float X, float Y, float W, float H, float Fill, const FColor& Back, const FColor& Front);

	FBox2D SafeArea() const;
	float UiScale() const;

	double SmoothedFrameMs = 0.0;
	double SmoothedGpuMs = 0.0;
	double ShownScore = 0.0;
};
