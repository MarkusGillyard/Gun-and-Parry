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
	Lore,        // "THE BLEAK": where the Undercroft is, in a few lines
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
	FString Help;   // one line about the row, shown under the list while it is chosen
	float Slider = -1.f; // 0-1 for a row with a slider
	FString Group;  // a heading above this row
	bool bOff = false; // the value reads as "off": drawn quieter
};

/**
 * Game flow and menus (section 16): first launch shows the content note, then the opening; every
 * later launch goes straight to the title (no logo screens). Title: Play, Records, Settings,
 * Extras (opening, onboarding, stats, credits), Quit.
 * Pause (Esc / Start, or the window losing focus): Resume, Restart, Settings, Quit to title.
 * Settings change and save at once. Menus are drawn by AGPHUD and driven by their own input
 * context, so keyboard, mouse and pads all work: the mouse chooses the row under it, a click confirms
 * (or steps a setting: right click steps back) and sliders drag. Behind the menus is the Undercroft
 * itself (AGPStage); behind Pause, the frozen game. Leaving for play and back is an ink wipe.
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
	/** Runs while paused too: the music, the display countdown and the wipe are in real time. */
	virtual void Tick(float DeltaTime) override;

	UGPInput* GetInput();
	EGPScreen GetScreen() const { return Screen; }
	TArray<FGPMenuItem> GetMenuItems() const;
	int32 GetSelection() const { return Selection; }
	FString GetMenuTitle() const;
	/** The text of an information page (Leaderboard, Stats, Credits); empty on other screens. */
	TArray<FGPPageLine> GetPageLines() const;
	static bool IsPage(EGPScreen Screen) { return Screen == EGPScreen::Leaderboard || Screen == EGPScreen::Stats || Screen == EGPScreen::Credits || Screen == EGPScreen::Lore; }
	/** Opening progress: the card being shown and how far through it (0-1). */
	int32 GetOpeningCard() const;
	float GetOpeningCardAlpha() const;
	float GetSkipHold() const;
	static int32 OpeningCardCount();

	void ShowScreen(EGPScreen NewScreen);

	/** When this screen came up and when the choice last moved (real time), for the menus' motion. */
	double GetScreenRealTime() const { return ScreenReal; }
	double GetSelectionRealTime() const { return SelectionReal; }
	/** Pause, or the settings opened from it: the frozen game is behind the menu. */
	bool InPauseMenus() const;
	/** The ink wipe: 0 none, up to 1 covering, 1 to 2 leaving. */
	float GetWipe() const;
	/** Where the menu's rows and sliders were just drawn (screen pixels), so the mouse can use them. */
	void SetMenuBoxes(const TArray<FBox2D>& Rows, const TArray<FBox2D>& Sliders);
	/**
	 * For automated checks (-GPMenu): up, down, left, right, confirm, back, click, rclick,
	 * point:<x>:<y> (0-1 across the screen) and release.
	 */
	void MenuCommand(const FString& Command);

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
	void Choose(int32 Index);
	void OnMenuUp();
	void OnMenuDown();
	void OnMenuLeft();
	void OnMenuRight();
	void OnMenuConfirm();
	void OnMenuConfirmReleased();
	void OnMenuBack();
	void Adjust(int32 Direction);
	/** Steps the chosen setting without saving; false if nothing changed. */
	bool StepSetting(int32 Direction);
	void SaveSettingsNow();
	/** Steps a slider row to the place pointed at. */
	void DragSlider(int32 Row, float Fraction);
	void PressPointer(bool bSecond);
	void UpdatePointer();
	/** Covers the screen in ink, runs Then behind it, and uncovers. Automated runs skip the ink. */
	void WipeTo(TFunction<void()> Then, double Delay = 0.0);
	void UpdateWipe(double RealNow);
	void UpdateStage();
	bool InMenu() const { return Screen != EGPScreen::Playing; }
	void Activate();
	void StartPlaying(bool bOnboarding = false);
	void UpdateContexts();
	void UpdateMusic(float DeltaTime);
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

	UPROPERTY(Transient)
	TObjectPtr<class AGPStage> Stage;
	double ScreenReal = 0.0;
	double SelectionReal = 0.0;

	double WipeReal = -1.0; // when the ink starts to cover
	bool bWipeDone = false; // what it hides has happened
	TFunction<void()> WipeThen;
	bool bShotDue = false; // the title Shadow's shot, just before the ink

	TArray<FBox2D> RowBoxes;
	TArray<FBox2D> SliderBoxes;
	FVector2D Pointer = FVector2D(-1.0, -1.0);
	FVector2D PointerOverride = FVector2D(-1.0, -1.0); // -GPMenu's pointer
	int32 DragRow = -1;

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
