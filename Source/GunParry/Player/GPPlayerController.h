// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Audio/GPMusic.h"
#include "GPCore/GPBindings.h"
#include "GameFramework/PlayerController.h"
#include "GPPlayerController.generated.h"

class UGPInput;

/** Which screen is up (section 16). */
UENUM()
enum class EGPScreen : uint8
{
	ContentNote, // first launch only, before the opening
	Opening,     // the wordless opening (placeholder cards until the drawn stills exist)
	Title,
	Playing,     // includes the results screen, which is drawn over the arena
	Paused,
	Settings,
	Controls,    // remapping and the control options (section 17), opened from Settings
	Display,     // window, resolution, VSync, frame cap, quality, render scale, brightness (section 17)
	Extras,      // opening, onboarding, stats, credits (section 16)
	Leaderboard, // "RECORDS": the bests on this computer (the game is offline only)
	Stats,       // records and achievements
	Credits,
};

/** One line of an information page (Leaderboard, Stats, Credits): a label and a value. */
struct FGPPageLine
{
	FString Left;
	FString Right; // empty: Left is a heading, centred
	bool bDim = false;
};

/** One line of a menu. */
struct FGPMenuItem
{
	FString Label;
	FString Value; // empty for plain buttons
	int32 Id = -1; // what the row changes (settings and controls screens)
	FString Value2; // a binding row's controller column
};

/**
 * Game flow and menus (section 16): first launch shows the content note, then the opening; every
 * later launch goes straight to the title (no logo screens). Title: Play, Records, Settings,
 * Extras (opening, onboarding, stats, credits), Quit.
 * Pause (Esc / Start, or the window losing focus): Resume, Restart, Settings, Quit to title.
 * Settings change and save at once. Menus are drawn by AGPHUD and driven by their own input
 * context, so keyboard, mouse buttons and pads all work.
 *
 * Automated runs (-GPBot, -GPAutoStart) skip straight into a run; -GPScreen=contentnote|opening|title|settings|controls|display|extras|leaderboard|stats|credits
 * opens that screen for a capture.
 */
UCLASS()
class GUNPARRY_API AGPPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaTime) override;

	UGPInput* GetInput();
	EGPScreen GetScreen() const { return Screen; }
	TArray<FGPMenuItem> GetMenuItems() const;
	int32 GetSelection() const { return Selection; }
	FString GetMenuTitle() const;
	/** The text of an information page (Leaderboard, Stats, Credits); empty on other screens. */
	TArray<FGPPageLine> GetPageLines() const;
	static bool IsPage(EGPScreen Screen) { return Screen == EGPScreen::Leaderboard || Screen == EGPScreen::Stats || Screen == EGPScreen::Credits; }
	/** Opening progress: the card being shown and how far through it (0-1). */
	int32 GetOpeningCard() const;
	float GetOpeningCardAlpha() const;
	float GetSkipHold() const;
	static int32 OpeningCardCount();

	void ShowScreen(EGPScreen NewScreen);

	/** Rebuilds the gameplay bindings from the profile (after loading or any change). */
	void ApplyBindings();
	/** The bindings in use. */
	const GP::Bindings::FTable& GetBindings() const { return Bindings; }
	/** True when the last input came from a controller: prompts show its buttons. */
	bool IsUsingPad() const { return bPadLast; }
	/** A short name for a key ("LEFT MOUSE", "RT" or "R2" by the prompt style), or "-" when unbound. */
	FString KeyLabel(const FString& KeyName) const;
	/** The controller names in use: the setting, or with Auto the controller plugged in. */
	GP::Bindings::EPadStyle GetPadStyle() const;
	/** The key for an action on the device in use, for prompts. */
	FString PromptKey(GP::Bindings::EAction Action) const;
	/** The Controls screen's line under the list: waiting for a key, or the last conflict warning. */
	FString GetControlsNote() const;
	bool IsCapturing() const { return CaptureAction >= 0; }
	/** The Display screen's line under the list: the keep-or-undo countdown after a window change. */
	FString GetDisplayNote() const;
	bool IsDisplayPending() const { return bDisplayPending; }

	virtual bool InputKey(const FInputKeyEventArgs& Params) override;

private:
	void OnPause();
	void OnMenuUp();
	void OnMenuDown();
	void OnMenuLeft();
	void OnMenuRight();
	void OnMenuConfirm();
	void OnMenuConfirmReleased();
	void OnMenuBack();
	void Adjust(int32 Direction);
	void Activate();
	void StartPlaying(bool bOnboarding = false);
	void UpdateContexts();
	void UpdateMusic(float DeltaTime);
	bool InPauseMenus() const;
	void FinishCapture(const FKey& Key);
	void SaveBindings();
	void ChangeWindow(int32 Mode, int32 ResX, int32 ResY);
	void KeepDisplay();
	void RevertDisplay();
	void UpdateDisplay(double RealNow);
	/** A controller connected or disconnected (any thread): noted here, acted on in PlayerTick. */
	void OnDeviceConnection(EInputDeviceConnectionState State, FPlatformUserId User, FInputDeviceId Device);
	FDelegateHandle DeviceHandle;
	TAtomic<bool> bPadDisconnected{false};

	UPROPERTY(Transient)
	FGPMusic Music;
	double LastMusicLog = 0.0;
	double LastMusicTick = 0.0;

	UPROPERTY(Transient)
	TObjectPtr<UGPInput> Input;

	EGPScreen Screen = EGPScreen::Title;
	EGPScreen SettingsReturn = EGPScreen::Title;
	int32 Selection = 0;
	double OpeningStartReal = 0.0;
	double SkipHeldSince = -1.0;
	bool bAutomated = false;

	GP::Bindings::FTable Bindings = GP::Bindings::Defaults();
	int32 CaptureAction = -1;   // the action waiting for a key on the Controls screen
	double CaptureStartReal = 0.0;
	FString ControlsNote;
	bool bPadLast = false;
	// Auto prompts: the plugged-in controller's style, looked up every 2 s (Linux's device list).
	GP::Bindings::EPadStyle DetectedPadStyle = GP::Bindings::EPadStyle::Xbox;
	bool bPadDetected = false;
	double NextPadCheck = 0.0;
	void DetectPad();

	// A window or resolution change waits for a confirm and undoes itself otherwise.
	bool bDisplayPending = false;
	int32 RevertMode = 1;
	int32 RevertResX = 0;
	int32 RevertResY = 0;
	double DisplayChangedReal = 0.0;
	FString DisplayNote;
	double WindowCheckReal = -1.0; // the start-up check that the window took (Cinnamon could miss it)
};
