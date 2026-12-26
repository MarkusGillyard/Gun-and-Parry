// Copyright 2026-2027 Cinqic. All rights reserved.

#include "Player/GPPlayerController.h"

#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "HAL/PlatformApplicationMisc.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "Input/GPInput.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include <cstdio>
#include <string>
#include "Director/GPDirectorSubsystem.h"
#include "GPCore/GPAchievements.h"
#include "GPCore/GPVersion.h"
#include "GunParry.h"
#include "GPCore/GPDisplay.h"
#include "Look/GPLookSubsystem.h"
#include "GameFramework/GameUserSettings.h"
#include "Engine/Engine.h"
#include "Audio/GPAudio.h"
#include "Engine/GameViewportClient.h"
#include "Player/GPCharacter.h"
#include "Shadows/GPShadow.h"
#include "Run/GPRunSubsystem.h"
#include "Save/GPProfile.h"
#include "UI/GPStage.h"

namespace
{
	constexpr double ControllerCardSeconds = 6.5; // about 40 s for the six shots (section 3)
	constexpr double ControllerSkipHold = 1.0;    // hold to skip the opening
	const int32 ControllerFrameCaps[] = {60, 120, 144, 165, 240};

	UGPProfile* ControllerProfile(const APlayerController* Controller)
	{
		return Controller->GetGameInstance() ? Controller->GetGameInstance()->GetSubsystem<UGPProfile>() : nullptr;
	}

	FString OnOff(bool bValue) { return bValue ? TEXT("ON") : TEXT("OFF"); }

	// What each settings or controls row changes. Binding rows are BindBase + the action.
	enum EItem : int32
	{
		ItemFov, ItemVolume, ItemMusic, ItemEffects, ItemPewPew, ItemMuteUnfocused, ItemMono, ItemCaptions,
		ItemHitStop, ItemCameraKick, ItemReducedFlashes, ItemPatternedEyes, ItemCrosshair, ItemHudScale,
		ItemFrameCap, ItemWideParry, ItemSlowGame, ItemPlaytestNotes, ItemControls, ItemBack,
		ItemMouse, ItemStick, ItemInvert, ItemAimAssist, ItemToggleBlock, ItemHoldToFire, ItemVibration, ItemLayout, ItemPrompts, ItemReset,
		ItemDisplay, ItemWindow, ItemResolution, ItemVSync, ItemQuality, ItemRenderScale, ItemBrightness,
		ItemBindBase = 100,
	};

	constexpr double CaptureTimeout = 6.0; // a forgotten "press a key" gives up by itself
	constexpr double DisplayRevertSeconds = 12.0; // an unconfirmed window change undoes itself
	constexpr double WindowCheckDelay = 1.5;
	constexpr double WipeCover = 0.24; // the ink crossing the screen ...
	constexpr double WipeLeave = 0.34; // ... and drawing off it

	FIntPoint ControllerDesktop()
	{
		const UGameUserSettings* User = GEngine ? GEngine->GetGameUserSettings() : nullptr;
		return User ? User->GetDesktopResolution() : FIntPoint(1920, 1080);
	}

	std::vector<GP::Display::FSize> ControllerResolutions(int32 Mode)
	{
		TArray<FIntPoint> Modes;
		if (Mode == static_cast<int32>(GP::Display::EWindow::Windowed))
		{
			UKismetSystemLibrary::GetConvenientWindowedResolutions(Modes);
		}
		else
		{
			UKismetSystemLibrary::GetSupportedFullscreenResolutions(Modes);
		}
		std::vector<GP::Display::FSize> List;
		for (const FIntPoint& Size : Modes)
		{
			List.push_back({Size.X, Size.Y});
		}
		const FIntPoint Desktop = ControllerDesktop();
		return GP::Display::ResolutionChoices(List, {Desktop.X, Desktop.Y});
	}
}

int32 AGPPlayerController::OpeningCardCount() { return 6; }

UGPInput* AGPPlayerController::GetInput()
{
	if (!Input)
	{
		Input = UGPInput::Create(this);
	}
	return Input;
}

void AGPPlayerController::BeginPlay()
{
	Super::BeginPlay();
	DeviceHandle = IPlatformInputDeviceMapper::Get().GetOnInputDeviceConnectionChange().AddUObject(this, &AGPPlayerController::OnDeviceConnection);
	bAutomated = FParse::Param(FCommandLine::Get(), TEXT("GPAutoStart")) || FCString::Strifind(FCommandLine::Get(), TEXT("-GPBot=")) != nullptr;
	const UGPProfile* Profile = ControllerProfile(this);
	ApplyBindings();
	if (UGameViewportClient* View = GetWorld()->GetGameViewport(); View && !bAutomated)
	{
		View->SetHardwareCursor(EMouseCursor::Default, FName(TEXT("Slate/GPCursor")), FVector2D(0.07, 0.07));
	}
	// The window from the profile, once per launch, then a check that it took (section 19's lesson:
	// on Cinnamon a fullscreen request was sometimes missed, so it is asked for again).
	static bool bWindowApplied = false;
	if (!bWindowApplied && UGPProfile::CanChangeWindow())
	{
		bWindowApplied = true;
		if (UGPProfile* WindowProfile = ControllerProfile(this))
		{
			WindowProfile->ApplyWindow();
			WindowCheckReal = FPlatformTime::Seconds() + WindowCheckDelay;
		}
	}
	FString Wanted;
	if (FParse::Value(FCommandLine::Get(), TEXT("-GPScreen="), Wanted))
	{
		// Evidence captures of a given screen.
		const EGPScreen Target = Wanted == TEXT("contentnote") ? EGPScreen::ContentNote : Wanted == TEXT("opening") ? EGPScreen::Opening
			: Wanted == TEXT("settings") ? EGPScreen::Settings : Wanted == TEXT("controls") ? EGPScreen::Controls
			: Wanted == TEXT("display") ? EGPScreen::Display : Wanted == TEXT("extras") ? EGPScreen::Extras
			: Wanted == TEXT("leaderboard") ? EGPScreen::Leaderboard : Wanted == TEXT("stats") ? EGPScreen::Stats
			: Wanted == TEXT("credits") ? EGPScreen::Credits : Wanted == TEXT("bleak") ? EGPScreen::Lore : EGPScreen::Title;
		SettingsReturn = EGPScreen::Title;
		ShowScreen(Target);
		return;
	}
	if (bAutomated)
	{
		StartPlaying();
	}
	else
	{
		ShowScreen(Profile && !Profile->Records.bSeenContentNote ? EGPScreen::ContentNote : EGPScreen::Title);
	}
}

void AGPPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	UGPInput* In = GetInput();
	if (UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(InputComponent))
	{
		EIC->BindAction(In->Pause, ETriggerEvent::Started, this, &AGPPlayerController::OnPause);
		EIC->BindAction(In->MenuUp, ETriggerEvent::Started, this, &AGPPlayerController::OnMenuUp);
		EIC->BindAction(In->MenuDown, ETriggerEvent::Started, this, &AGPPlayerController::OnMenuDown);
		EIC->BindAction(In->MenuLeft, ETriggerEvent::Started, this, &AGPPlayerController::OnMenuLeft);
		EIC->BindAction(In->MenuRight, ETriggerEvent::Started, this, &AGPPlayerController::OnMenuRight);
		EIC->BindAction(In->MenuConfirm, ETriggerEvent::Started, this, &AGPPlayerController::OnMenuConfirm);
		EIC->BindAction(In->MenuConfirm, ETriggerEvent::Completed, this, &AGPPlayerController::OnMenuConfirmReleased);
		EIC->BindAction(In->MenuBack, ETriggerEvent::Started, this, &AGPPlayerController::OnMenuBack);
	}
}

void AGPPlayerController::UpdateContexts()
{
	UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());
	if (!Subsystem)
	{
		return;
	}
	UGPInput* In = GetInput();
	const bool bMenu = Screen != EGPScreen::Playing;
	Subsystem->RemoveMappingContext(In->Context);
	Subsystem->RemoveMappingContext(In->MenuContext);
	if (bMenu)
	{
		Subsystem->AddMappingContext(In->MenuContext, 1);
	}
	else
	{
		Subsystem->AddMappingContext(In->Context, 0);
	}
	// The mouse is for menus only; it hides again when a controller or the keys take over (UpdatePointer).
	if (bMenu && Screen != EGPScreen::Opening)
	{
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(Mode);
		bShowMouseCursor = !bAutomated;
	}
	else
	{
		SetInputMode(FInputModeGameOnly());
		bShowMouseCursor = false;
	}
}

void AGPPlayerController::ShowScreen(EGPScreen NewScreen)
{
	const EGPScreen From = Screen;
	Screen = NewScreen;
	Selection = 0;
	// Coming back from a page, its own entry is still the one chosen.
	if (NewScreen == EGPScreen::Title)
	{
		Selection = From == EGPScreen::Leaderboard ? 1 : From == EGPScreen::Settings ? 2 : From == EGPScreen::Extras ? 3 : 0;
	}
	else if (NewScreen == EGPScreen::Settings)
	{
		Selection = From == EGPScreen::Display ? 1 : 0;
	}
	else if (NewScreen == EGPScreen::Extras)
	{
		Selection = From == EGPScreen::Lore ? 1 : From == EGPScreen::Stats ? 3 : From == EGPScreen::Credits ? 4 : 0;
	}
	else if (NewScreen == EGPScreen::Paused)
	{
		Selection = From == EGPScreen::Settings ? 2 : 0;
	}
	ScreenReal = SelectionReal = FPlatformTime::Seconds();
	RowBoxes.Reset();
	SliderBoxes.Reset();
	DragRow = -1;
	SkipHeldSince = -1.0;
	CaptureAction = -1;
	ControlsNote.Reset();
	if (NewScreen == EGPScreen::Opening)
	{
		OpeningStartReal = FPlatformTime::Seconds();
	}
	SetPause(InPauseMenus());
	if (NewScreen == EGPScreen::Title || NewScreen == EGPScreen::ContentNote || NewScreen == EGPScreen::Opening
		|| NewScreen == EGPScreen::Extras || NewScreen == EGPScreen::Leaderboard || IsPage(NewScreen))
	{
		if (UGPRunSubsystem* Run = GetWorld()->GetSubsystem<UGPRunSubsystem>())
		{
			Run->GoIdle();
		}
	}
	UpdateContexts();
	UpdateStage();
}

void AGPPlayerController::UpdateStage()
{
	// Menus outside a run are drawn over the Undercroft; Pause and its settings over the frozen game.
	const bool bWanted = InMenu() && !InPauseMenus() && Screen != EGPScreen::ContentNote && Screen != EGPScreen::Opening;
	if (bWanted && !Stage)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Stage = GetWorld()->SpawnActor<AGPStage>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	}
	AGPCharacter* Player = Cast<AGPCharacter>(GetPawn());
	if (Player)
	{
		Player->SetOffstage(bWanted);
	}
	if (bWanted && Stage)
	{
		Stage->Show(Screen);
		SetViewTarget(Stage);
	}
	else if (Stage)
	{
		Stage->Hide();
		if (Player)
		{
			SetViewTarget(Player);
		}
	}
}

// ---- The ink wipe ----

void AGPPlayerController::WipeTo(TFunction<void()> Then, double Delay)
{
	if (bAutomated)
	{
		Then();
		return;
	}
	WipeReal = FPlatformTime::Seconds() + Delay;
	bWipeDone = false;
	WipeThen = MoveTemp(Then);
}

float AGPPlayerController::GetWipe() const
{
	if (WipeReal < 0.0)
	{
		return 0.f;
	}
	const double Since = FPlatformTime::Seconds() - WipeReal;
	return !bWipeDone ? static_cast<float>(FMath::Clamp(Since / WipeCover, 0.0, 1.0)) : 1.f + static_cast<float>(FMath::Clamp(Since / WipeLeave, 0.0, 1.0));
}

void AGPPlayerController::UpdateWipe(double RealNow)
{
	if (WipeReal < 0.0)
	{
		return;
	}
	if (bShotDue && RealNow >= WipeReal - 0.03)
	{
		bShotDue = false;
		UGPAudio::Play2D(this, EGPSound::FingerShot, 0.92f, 0.8f);
	}
	if (!bWipeDone)
	{
		// One frame past full cover, so the frame that does the work is hidden.
		if (RealNow - WipeReal >= WipeCover + 0.02)
		{
			bWipeDone = true;
			if (WipeThen)
			{
				const TFunction<void()> Then = MoveTemp(WipeThen);
				WipeThen = nullptr;
				Then();
			}
			WipeReal = FPlatformTime::Seconds() + 0.03;
		}
	}
	else if (RealNow - WipeReal >= WipeLeave)
	{
		WipeReal = -1.0;
	}
}

// ---- The mouse ----

void AGPPlayerController::SetMenuBoxes(const TArray<FBox2D>& Rows, const TArray<FBox2D>& Sliders)
{
	RowBoxes = Rows;
	SliderBoxes = Sliders;
}

void AGPPlayerController::UpdatePointer()
{
	if (!InMenu() || Screen == EGPScreen::Opening || WipeReal >= 0.0)
	{
		return;
	}
	float X = -1.f, Y = -1.f;
	if (PointerOverride.X >= 0.0)
	{
		int32 W = 0, H = 0;
		GetViewportSize(W, H);
		X = static_cast<float>(PointerOverride.X * W);
		Y = static_cast<float>(PointerOverride.Y * H);
	}
	else if (!GetMousePosition(X, Y))
	{
		return;
	}
	const FVector2D Now(X, Y);
	const bool bMoved = !Now.Equals(Pointer, 0.5);
	const bool bFirst = Pointer.X < 0.0;
	Pointer = Now;
	if (!bMoved || bFirst)
	{
		return; // a mouse lying still never steals the choice from the keys or a controller
	}
	if (!bAutomated)
	{
		bShowMouseCursor = true;
	}
	if (DragRow >= 0 && SliderBoxes.IsValidIndex(DragRow) && SliderBoxes[DragRow].bIsValid)
	{
		const FBox2D& Box = SliderBoxes[DragRow];
		DragSlider(DragRow, static_cast<float>((Now.X - Box.Min.X) / FMath::Max(1.0, Box.GetSize().X)));
		return;
	}
	for (int32 Index = 0; Index < RowBoxes.Num(); ++Index)
	{
		if (RowBoxes[Index].bIsValid && RowBoxes[Index].IsInside(Now))
		{
			Choose(Index);
			return;
		}
	}
}

void AGPPlayerController::PressPointer(bool bSecond)
{
	if (!RowBoxes.IsValidIndex(Selection) || !RowBoxes[Selection].bIsValid || !RowBoxes[Selection].IsInside(Pointer))
	{
		return; // a click on nothing does nothing
	}
	if (SliderBoxes.IsValidIndex(Selection) && SliderBoxes[Selection].bIsValid)
	{
		const FBox2D& Box = SliderBoxes[Selection];
		if (Pointer.X >= Box.Min.X - 16.0 && Pointer.X <= Box.Max.X + 16.0)
		{
			DragRow = Selection;
			DragSlider(Selection, static_cast<float>((Pointer.X - Box.Min.X) / FMath::Max(1.0, Box.GetSize().X)));
		}
		return;
	}
	if (bSecond)
	{
		Adjust(-1);
	}
	else
	{
		OnMenuConfirm();
	}
}

void AGPPlayerController::DragSlider(int32 Row, float Fraction)
{
	Selection = Row;
	Fraction = FMath::Clamp(Fraction, 0.f, 1.f);
	// Step towards the place, and stop as soon as a step would not bring it nearer.
	bool bChanged = false;
	for (int32 Guard = 0; Guard < 80; ++Guard)
	{
		const float Before = GetMenuItems()[Row].Slider;
		const int32 Direction = Fraction > Before ? 1 : -1;
		if (Before < 0.f || FMath::IsNearlyEqual(Before, Fraction, 1e-4f) || !StepSetting(Direction))
		{
			break;
		}
		const float After = GetMenuItems()[Row].Slider;
		if (FMath::Abs(After - Fraction) >= FMath::Abs(Before - Fraction))
		{
			if (!FMath::IsNearlyEqual(After, Before, 1e-5f))
			{
				StepSetting(-Direction);
			}
			break;
		}
		bChanged = true;
	}
	if (bChanged)
	{
		SaveSettingsNow();
		UGPAudio::Play2D(this, EGPSound::MenuMove, 1.15f, 2.f);
	}
}

void AGPPlayerController::MenuCommand(const FString& Command)
{
	if (Command == TEXT("up")) OnMenuUp();
	else if (Command == TEXT("down")) OnMenuDown();
	else if (Command == TEXT("left")) OnMenuLeft();
	else if (Command == TEXT("right")) OnMenuRight();
	else if (Command == TEXT("confirm")) OnMenuConfirm();
	else if (Command == TEXT("back")) OnMenuBack();
	else if (Command == TEXT("pause")) OnPause();
	else if (Command == TEXT("click")) PressPointer(false);
	else if (Command == TEXT("rclick")) PressPointer(true);
	else if (Command == TEXT("release")) DragRow = -1;
	else if (Command.StartsWith(TEXT("point:")))
	{
		TArray<FString> Parts;
		Command.ParseIntoArray(Parts, TEXT(":"));
		if (Parts.Num() == 3)
		{
			PointerOverride = FVector2D(FCString::Atod(*Parts[1]), FCString::Atod(*Parts[2]));
			Pointer = FVector2D(0.0, 0.0);
			UpdatePointer();
		}
	}
}

void AGPPlayerController::StartPlaying(bool bOnboarding)
{
	ShowScreen(EGPScreen::Playing);
	if (UGPRunSubsystem* Run = GetWorld()->GetSubsystem<UGPRunSubsystem>())
	{
		Run->BeginRun(!bAutomated, bOnboarding);
	}
}

void AGPPlayerController::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const double RealNow = FPlatformTime::Seconds();
	UpdatePointer();
	UpdateWipe(RealNow);
	UpdateMusic(DeltaTime);
	UpdateDisplay(RealNow);
	if (RealNow >= NextPadCheck)
	{
		NextPadCheck = RealNow + 2.0;
		DetectPad();
	}
	if (CaptureAction >= 0 && RealNow - CaptureStartReal >= CaptureTimeout)
	{
		CaptureAction = -1;
		ControlsNote = TEXT("NOTHING CHANGED");
	}
	if (Screen == EGPScreen::Opening)
	{
		if (SkipHeldSince >= 0.0 && RealNow - SkipHeldSince >= ControllerSkipHold)
		{
			ShowScreen(EGPScreen::Title);
		}
		else if (RealNow - OpeningStartReal >= ControllerCardSeconds * OpeningCardCount())
		{
			ShowScreen(EGPScreen::Title); // the match-cut lands on the title until the drawn opening exists
		}
	}
	// The game pauses when the window loses focus or the controller in use disconnects (section 16).
	const bool bLostPad = bPadDisconnected.Exchange(false);
	if (Screen == EGPScreen::Playing && ((!bAutomated && !FPlatformApplicationMisc::IsThisApplicationForeground()) || bLostPad))
	{
		const UGPRunSubsystem* Run = GetWorld()->GetSubsystem<UGPRunSubsystem>();
		if (Run && Run->GetPhase() != EGPRunPhase::Results)
		{
			ShowScreen(EGPScreen::Paused);
		}
	}
}

void AGPPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	IPlatformInputDeviceMapper::Get().GetOnInputDeviceConnectionChange().Remove(DeviceHandle);
	Super::EndPlay(Reason);
}

void AGPPlayerController::OnDeviceConnection(EInputDeviceConnectionState State, FPlatformUserId /*User*/, FInputDeviceId Device)
{
	UE_LOG(LogGunParry, Log, TEXT("Input: controller %d %s%s"), Device.GetId(),
		State == EInputDeviceConnectionState::Connected ? TEXT("connected") : State == EInputDeviceConnectionState::Disconnected ? TEXT("disconnected") : TEXT("changed"),
		bPadLast ? TEXT(" (in use)") : TEXT(""));
	// Only the controller in use: a pad unplugged while playing on keyboard & mouse changes nothing.
	if (State == EInputDeviceConnectionState::Disconnected && bPadLast)
	{
		bPadDisconnected = true;
	}
}

void AGPPlayerController::UpdateMusic(float DeltaTime)
{
	// Real time: the music ignores hit-stop, Rage slow-motion and the pause.
	const double RealNow = FPlatformTime::Seconds();
	const float RealDelta = static_cast<float>(FMath::Clamp(RealNow - (LastMusicTick > 0.0 ? LastMusicTick : RealNow), 0.0, 0.1));
	LastMusicTick = RealNow;
	EGPMusicMood Mood = EGPMusicMood::Menu;
	bool bBoss = false;
	if (Screen == EGPScreen::Playing || InPauseMenus())
	{
		const UGPRunSubsystem* Run = GetWorld()->GetSubsystem<UGPRunSubsystem>();
		Mood = !Run ? EGPMusicMood::Run : Run->IsPlayerDead() ? EGPMusicMood::Dead : Run->IsRage() ? EGPMusicMood::Rage : EGPMusicMood::Run;
		if (const UGPDirectorSubsystem* Director = GetWorld()->GetSubsystem<UGPDirectorSubsystem>())
		{
			for (const TWeakObjectPtr<AGPShadow>& Shadow : Director->GetShadows())
			{
				bBoss |= Shadow.IsValid() && Shadow->GetKind() == EGPShadowKind::Boss && Shadow->IsAlive();
			}
		}
	}
	const UGPProfile* Profile = ControllerProfile(this);
	const AGPCharacter* Body = Cast<AGPCharacter>(GetPawn());
	Music.Tick(this, Mood, bBoss, Screen != EGPScreen::Playing && Mood != EGPMusicMood::Menu, Body && Body->IsRageWaking(), Body && Body->IsLowOnHealth(), Profile ? Profile->Settings.MusicVolume : 1.f, RealNow, RealDelta);
	if (RealNow - LastMusicLog >= 10.0)
	{
		LastMusicLog = RealNow;
		UE_LOG(LogGunParry, Log, TEXT("Music: %s"), *Music.Describe());
	}
}

int32 AGPPlayerController::GetOpeningCard() const
{
	return FMath::Clamp(static_cast<int32>((FPlatformTime::Seconds() - OpeningStartReal) / ControllerCardSeconds), 0, OpeningCardCount() - 1);
}

float AGPPlayerController::GetOpeningCardAlpha() const
{
	const double Into = FPlatformTime::Seconds() - OpeningStartReal - GetOpeningCard() * ControllerCardSeconds;
	return FMath::Clamp(static_cast<float>(Into / ControllerCardSeconds), 0.f, 1.f);
}

float AGPPlayerController::GetSkipHold() const
{
	return SkipHeldSince < 0.0 ? 0.f : FMath::Clamp(static_cast<float>((FPlatformTime::Seconds() - SkipHeldSince) / ControllerSkipHold), 0.f, 1.f);
}

FString AGPPlayerController::GetMenuTitle() const
{
	switch (Screen)
	{
	case EGPScreen::ContentNote: return TEXT("BEFORE YOU BEGIN");
	case EGPScreen::Title: return TEXT("GUN & PARRY");
	case EGPScreen::Paused: return TEXT("PAUSED");
	case EGPScreen::Settings: return TEXT("SETTINGS");
	case EGPScreen::Controls: return TEXT("CONTROLS");
	case EGPScreen::Display: return TEXT("DISPLAY");
	case EGPScreen::Extras: return TEXT("EXTRAS");
	case EGPScreen::Leaderboard: return TEXT("RECORDS");
	case EGPScreen::Stats: return TEXT("STATS");
	case EGPScreen::Credits: return TEXT("CREDITS");
	case EGPScreen::Lore: return TEXT("THE BLEAK");
	default: return FString();
	}
}

TArray<FGPMenuItem> AGPPlayerController::GetMenuItems() const
{
	TArray<FGPMenuItem> Items;
	const UGPProfile* Profile = ControllerProfile(this);
	auto Add = [&Items](const FString& Label, const FString& Help, int32 Id = -1)
	{
		FGPMenuItem& Item = Items.AddDefaulted_GetRef();
		Item.Label = Label;
		Item.Help = Help;
		Item.Id = Id;
	};
	auto Row = [&Items, &Add](const FString& Label, const FString& Value, int32 Id, const FString& Help, float Slider = -1.f, const FString& Group = FString())
	{
		Add(Label, Help, Id);
		Items.Last().Value = Value;
		Items.Last().Slider = Slider;
		Items.Last().Group = Group;
	};
	auto Toggle = [&Items, &Row](const FString& Label, bool bOn, int32 Id, const FString& Help, const FString& Group = FString())
	{
		Row(Label, OnOff(bOn), Id, Help, -1.f, Group);
		Items.Last().bOff = !bOn;
	};
	auto Percent = [](float Value) { return FString::Printf(TEXT("%.0f%%"), Value * 100.f); };
	switch (Screen)
	{
	case EGPScreen::ContentNote:
		Items = {{TEXT("PLAY OPENING"), {}}, {TEXT("SKIP TO GAME"), {}}};
		break;
	case EGPScreen::Title:
		Add(TEXT("PLAY"), TEXT("ONE RUN. THE WAVES DO NOT END; YOU DO."));
		Add(TEXT("RECORDS"), TEXT("YOUR BEST ON THIS COMPUTER."));
		Add(TEXT("SETTINGS"), TEXT("SOUND, PICTURE, CONTROLS AND ASSISTS."));
		Add(TEXT("EXTRAS"), TEXT("THE OPENING, THE BLEAK, THE FIRST LESSONS, STATS AND CREDITS."));
		Add(TEXT("QUIT"), TEXT("LEAVE THE UNDERCROFT."));
		break;
	case EGPScreen::Extras:
		Add(TEXT("OPENING"), TEXT("HOW THE SHADOW CAME HERE. IT IMPLIES A SUICIDE AND SHOWS SMOKING."));
		Add(TEXT("THE BLEAK"), TEXT("WHERE THE SHADOW WOKE."));
		Add(TEXT("ONBOARDING"), TEXT("THE FIRST LESSONS AGAIN, UNSCORED."));
		Add(TEXT("STATS"), TEXT("EVERY RUN ADDED UP, AND THE ACHIEVEMENTS."));
		Add(TEXT("CREDITS"), TEXT("WHO MADE THIS, AND WITH WHAT."));
		Add(TEXT("BACK"), {});
		break;
	case EGPScreen::Leaderboard:
	case EGPScreen::Stats:
	case EGPScreen::Credits:
	case EGPScreen::Lore:
		Add(TEXT("BACK"), {});
		break;
	case EGPScreen::Paused:
		Add(TEXT("RESUME"), TEXT("BACK TO THE FIGHT."));
		Add(TEXT("RESTART"), TEXT("END THIS RUN AND BEGIN AGAIN AT WAVE 1."));
		Add(TEXT("SETTINGS"), TEXT("SOUND, PICTURE, CONTROLS AND ASSISTS."));
		Add(TEXT("QUIT TO TITLE"), TEXT("END THIS RUN. ITS SCORE IS NOT KEPT."));
		break;
	case EGPScreen::Settings:
		if (Profile)
		{
			const FGPSettings& S = Profile->Settings;
			Add(TEXT("CONTROLS"), TEXT("SENSITIVITY, AIM ASSIST AND EVERY KEY AND BUTTON."), ItemControls);
			Add(TEXT("DISPLAY"), TEXT("WINDOW, RESOLUTION, QUALITY AND BRIGHTNESS."), ItemDisplay);
			Row(TEXT("VOLUME"), Percent(S.MasterVolume), ItemVolume, TEXT("EVERYTHING AT ONCE."), S.MasterVolume, TEXT("SOUND"));
			Row(TEXT("MUSIC"), Percent(S.MusicVolume), ItemMusic, TEXT("THE SCORE THAT BUILDS WITH THE FIGHT."), S.MusicVolume);
			Row(TEXT("EFFECTS"), Percent(S.EffectsVolume), ItemEffects, TEXT("SHOTS, PARRIES AND THE SOUNDS THAT WARN YOU OF AN ATTACK."), S.EffectsVolume);
			Row(TEXT("FINGER GUN SOUNDS"), S.bPewPew ? TEXT("PEW PEW") : TEXT("REALISTIC"), ItemPewPew, TEXT("A REAL REPORT, OR A MOUTH GOING PEW."));
			Toggle(TEXT("MUTE IN BACKGROUND"), S.bMuteUnfocused, ItemMuteUnfocused, TEXT("SILENT WHILE ANOTHER WINDOW IS IN FRONT."));
			Toggle(TEXT("MONO SOUND"), S.bMono, ItemMono, TEXT("THE SAME SOUND IN BOTH EARS."));
			Toggle(TEXT("CAPTIONS"), S.bCaptions, ItemCaptions, TEXT("WARNINGS IN WORDS, WITH WHERE THEY COME FROM."));
			Row(TEXT("FIELD OF VIEW"), FString::Printf(TEXT("%.0f"), S.Fov), ItemFov, TEXT("HOW WIDE YOU SEE. WIDER FEELS FASTER."), (S.Fov - 80.f) / 30.f, TEXT("PICTURE"));
			Row(TEXT("HUD SCALE"), Percent(S.HudScale), ItemHudScale, TEXT("THE SIZE OF THE NUMBERS AND BARS IN PLAY."), (S.HudScale - 0.75f) / 0.75f);
			Toggle(TEXT("HIGH-CONTRAST CROSSHAIR"), S.bHighContrastCrosshair, ItemCrosshair, TEXT("A LARGER CROSSHAIR ON AN INK BACKING."));
			Toggle(TEXT("PATTERNED EYES"), S.bPatternedEyes, ItemPatternedEyes, TEXT("RED AND GREEN EYES ALSO DIFFER BY PATTERN, NOT ONLY COLOR."));
			Toggle(TEXT("REDUCED FLASHES"), S.bReducedFlashes, ItemReducedFlashes, TEXT("SMALLER MUZZLE STARS, AND NO CRIMSON EDGE WHEN HIT."));
			Toggle(TEXT("HIT-STOP"), S.bHitStop, ItemHitStop, TEXT("THE WORLD CATCHES FOR AN INSTANT ON A PARRY OR A KILL."), TEXT("FEEL"));
			Toggle(TEXT("CAMERA KICK"), S.bCameraKick, ItemCameraKick, TEXT("THE VIEW JOLTS WITH SHOTS, HITS AND LANDINGS."));
			Toggle(TEXT("WIDE PARRY"), S.bWideParry, ItemWideParry, TEXT("MORE TIME TO PARRY. ASSISTED RUNS KEEP THEIR OWN BEST SCORE."), TEXT("ASSISTS"));
			Toggle(TEXT("80% SPEED"), S.bSlowGame, ItemSlowGame, TEXT("THE WHOLE GAME A LITTLE SLOWER. ASSISTED RUNS KEEP THEIR OWN BEST SCORE."));
			Toggle(TEXT("PLAYTEST NOTES"), S.bPlaytestNotes, ItemPlaytestNotes, TEXT("FROM THE NEXT RUN, SAVES A SUMMARY OF EACH RUN. ON THIS COMPUTER ONLY; NEVER SENT."), TEXT("PLAYTEST"));
			Add(TEXT("BACK"), {}, ItemBack);
		}
		break;
	case EGPScreen::Controls:
		if (Profile)
		{
			const FGPSettings& S = Profile->Settings;
			Row(TEXT("MOUSE SENSITIVITY"), FString::Printf(TEXT("%.3f"), S.MouseSensitivity), ItemMouse, TEXT("HOW FAR A MOVE OF THE MOUSE TURNS YOU."),
				FMath::Loge(S.MouseSensitivity / 0.005f) / FMath::Loge(200.f), TEXT("LOOKING"));
			Row(TEXT("STICK SENSITIVITY"), FString::Printf(TEXT("%.1f"), S.StickSensitivity), ItemStick, TEXT("HOW FAST THE RIGHT STICK TURNS YOU."), (S.StickSensitivity - 0.2f) / 2.8f);
			Row(TEXT("AIM ASSIST (STICKS)"), S.AimAssist <= 0.f ? FString(TEXT("OFF")) : Percent(S.AimAssist), ItemAimAssist, TEXT("SLOWS THE STICK OVER A SHADOW. NEVER USED WITH THE MOUSE."), S.AimAssist);
			Toggle(TEXT("INVERT LOOK"), S.bInvertY, ItemInvert, TEXT("UP LOOKS DOWN AND DOWN LOOKS UP."));
			Toggle(TEXT("TOGGLE BLOCK"), S.bToggleBlock, ItemToggleBlock, TEXT("PRESS ONCE TO KEEP BLOCKING, AGAIN TO STOP."), TEXT("FIGHTING"));
			Toggle(TEXT("HOLD TO FIRE"), S.bHoldToFire, ItemHoldToFire, TEXT("KEEP FIRING WHILE THE BUTTON IS DOWN."));
			Toggle(TEXT("VIBRATION"), S.bVibration, ItemVibration, TEXT("THE CONTROLLER SHAKES WITH SHOTS, PARRIES AND HITS."));
			Row(TEXT("CONTROLLER LAYOUT"), S.bBumperJumper ? TEXT("BUMPER-JUMPER") : TEXT("STANDARD"), ItemLayout, TEXT("BUMPER-JUMPER PUTS THE BOUNCE ON THE LEFT BUMPER."));
			{
				using namespace GP::Bindings;
				const EPromptChoice Choice = static_cast<EPromptChoice>(S.PadPrompts);
				FString Value = UTF8_TO_TCHAR(PromptChoiceName(Choice));
				if (Choice == EPromptChoice::Auto)
				{
					Value += bPadDetected ? (DetectedPadStyle == EPadStyle::PlayStation ? TEXT(" (PLAYSTATION)") : TEXT(" (XBOX)")) : TEXT(" (NO PAD)");
				}
				Row(TEXT("BUTTON PROMPTS"), Value, ItemPrompts, TEXT("WHICH CONTROLLER'S BUTTON NAMES TO SHOW."));
			}
			for (int32 Index = 0; Index < GP::Bindings::ActionCount; ++Index)
			{
				using namespace GP::Bindings;
				const EAction Action = static_cast<EAction>(Index);
				const FBinding& B = Bindings[Index];
				FString Value = KeyLabel(UTF8_TO_TCHAR(B.Keyboard.c_str()));
				FString Pad = HasPadSlot(Action) ? KeyLabel(UTF8_TO_TCHAR(B.Pad.c_str())) : FString(TEXT("LEFT STICK"));
				if (!B.PadMirror.empty())
				{
					Pad += TEXT(" + ") + KeyLabel(UTF8_TO_TCHAR(B.PadMirror.c_str()));
				}
				if (CaptureAction == Index)
				{
					Value = TEXT("PRESS A KEY");
					Pad = TEXT("OR BUTTON");
				}
				Row(UTF8_TO_TCHAR(ActionName(Action)), Value, ItemBindBase + Index, TEXT("CONFIRM, THEN PRESS THE NEW KEY OR BUTTON."), -1.f, Index == 0 ? TEXT("KEYS") : TEXT(""));
				Items.Last().Value2 = Pad;
			}
			Add(TEXT("RESET CONTROLS"), TEXT("EVERY KEY AND BUTTON BACK TO HOW IT CAME."), ItemReset);
			Add(TEXT("BACK"), {}, ItemBack);
		}
		break;
	case EGPScreen::Display:
		if (Profile)
		{
			using namespace GP::Display;
			const FGPSettings& S = Profile->Settings;
			const FIntPoint Desktop = ControllerDesktop();
			const bool bFollowDesktop = S.WindowMode == static_cast<int32>(EWindow::Borderless) || S.ResX <= 0;
			const FString Resolution = bFollowDesktop ? FString::Printf(TEXT("DESKTOP (%d x %d)"), Desktop.X, Desktop.Y) : FString::Printf(TEXT("%d x %d"), S.ResX, S.ResY);
			Row(TEXT("WINDOW MODE"), UTF8_TO_TCHAR(WindowName(static_cast<EWindow>(S.WindowMode))), ItemWindow, TEXT("BORDERLESS SWITCHES TO OTHER WINDOWS FASTEST."), -1.f, TEXT("WINDOW"));
			Row(TEXT("RESOLUTION"), Resolution, ItemResolution, TEXT("BORDERLESS ALWAYS USES THE DESKTOP'S SIZE."));
			Toggle(TEXT("VSYNC"), S.bVSync, ItemVSync, TEXT("NO TEARING, FOR A LITTLE MORE DELAY."));
			Row(TEXT("FRAME CAP"), FString::Printf(TEXT("%d"), S.FrameCap), ItemFrameCap, TEXT("THE MOST FRAMES A SECOND THE GAME WILL DRAW."));
			Row(TEXT("QUALITY"), UTF8_TO_TCHAR(PresetName(S.Quality)), ItemQuality, TEXT("NO PRESET EVER TURNS OFF EYE GLOWS, WIND-UPS OR THE FIVE COLORS."), -1.f, TEXT("PICTURE"));
			Row(TEXT("RENDER SCALE"), Percent(S.RenderScale), ItemRenderScale, TEXT("DRAWS FEWER PIXELS, FOR SPEED."), (S.RenderScale - MinRenderScale) / (MaxRenderScale - MinRenderScale));
			Row(TEXT("BRIGHTNESS"), Percent(S.Brightness), ItemBrightness, TEXT("SET IT SO THE STONE IS PALE AND THE CEILING IS BLACK."), (S.Brightness - MinBrightness) / (MaxBrightness - MinBrightness));
			Add(TEXT("BACK"), {}, ItemBack);
		}
		break;
	default:
		break;
	}
	return Items;
}

TArray<FGPPageLine> AGPPlayerController::GetPageLines() const
{
	TArray<FGPPageLine> Lines;
	const UGPProfile* Profile = ControllerProfile(this);
	auto Number = [](int64 Value)
	{
		FString Digits = FString::Printf(TEXT("%lld"), Value);
		for (int32 Index = Digits.Len() - 3; Index > 0; Index -= 3)
		{
			Digits.InsertAt(Index, TEXT(","));
		}
		return Digits;
	};
	switch (Screen)
	{
	case EGPScreen::Leaderboard:
		if (Profile)
		{
			const FGPRecords& R = Profile->Records;
			Lines.Add({FString::Printf(TEXT("THIS RULESET (%d)"), GP::RulesetVersion), {}});
			Lines.Add({TEXT("BEST"), R.Best > 0 ? Number(R.Best) : FString(TEXT("-"))});
			Lines.Add({TEXT("BEST WAVE"), R.BestWave > 0 ? FString::FromInt(R.BestWave) : FString(TEXT("-"))});
			Lines.Add({TEXT("BEST WITH ASSISTS"), R.BestAssisted > 0 ? Number(R.BestAssisted) : FString(TEXT("-")), true});
			if (R.History.Num() > 0)
			{
				Lines.Add({TEXT("EARLIER RULESETS"), {}});
				TArray<int32> Keys;
				R.History.GetKeys(Keys);
				Keys.Sort([](int32 A, int32 B) { return A > B; });
				for (const int32 Key : Keys)
				{
					Lines.Add({FString::Printf(TEXT("RULESET %d"), Key), Number(R.History[Key]), true});
				}
			}
		}
		break;
	case EGPScreen::Stats:
		if (Profile)
		{
			const FGPRecords& R = Profile->Records;
			Lines.Add({TEXT("RUNS"), Number(R.Runs)});
			Lines.Add({TEXT("KILLS"), Number(R.TotalKills)});
			Lines.Add({TEXT("PARRIES"), Number(R.TotalParries)});
			int32 Count = 0;
			for (int32 Index = 0; Index < GP::Achievements::AchievementCount; ++Index)
			{
				Count += (R.Achievements >> Index) & 1u;
			}
			Lines.Add({FString::Printf(TEXT("ACHIEVEMENTS  %d / %d"), Count, GP::Achievements::AchievementCount), {}});
			for (int32 Index = 0; Index < GP::Achievements::AchievementCount; ++Index)
			{
				const GP::Achievements::EId Id = static_cast<GP::Achievements::EId>(Index);
				const bool bHave = (R.Achievements >> Index) & 1u;
				Lines.Add({UTF8_TO_TCHAR(GP::Achievements::Name(Id)), UTF8_TO_TCHAR(GP::Achievements::Description(Id)), !bHave});
			}
		}
		break;
	case EGPScreen::Lore:
		// An empty line is a pause. The Outline's opening is never repeated or changed here.
		for (const TCHAR* Text : {
			TEXT("All who die pass through the Bleak."),
			TEXT("It is the lowest realm of the Wyseforge, and it has no shape."),
			TEXT("Most are gone in a moment, each to the afterlife that waits for them."),
			TEXT(""),
			TEXT("A few stop."),
			TEXT("They have no name, no face and no voice, only the wish to fight,"),
			TEXT("and around that wish the Bleak has grown them a hall."),
			TEXT("Some have stood here so long that two souls share one Shadow."),
			TEXT(""),
			TEXT("Something still runs beneath the stones. It counts all who pass."),
			TEXT("It has no number for those who stay."),
			TEXT("At the top of the Stair is a door where petals fall. It is shut."),
			TEXT(""),
			TEXT("All roads return to the Azur Sky."),
			TEXT("You looked at it last, and your eyes have kept its blue."),
			TEXT("You have not taken your road yet.")})
		{
			Lines.Add({Text, {}});
		}
		break;
	case EGPScreen::Credits:
		Lines.Add({TEXT("DEVELOPED BY"), TEXT("MARKUS GILLYARD")});
		Lines.Add({TEXT("PUBLISHED BY"), TEXT("CINQIC")});
		Lines.Add({TEXT("CODE, TOOLS, GENERATED ART AND AUDIO"), TEXT("CLAUDE (ANTHROPIC), DIRECTED BY MARKUS GILLYARD")});
		Lines.Add({TEXT("REVIEW"), TEXT("GPT (OPENAI)")});
		Lines.Add({TEXT("MUSIC"), TEXT("ORIGINAL, PLAYED IN LMMS WITH VSCO 2 CE AND VCSL BY VERSILIAN STUDIOS (CC0)")});
		// CC BY 4.0: this credit must stay as long as the choir is in the music. The full one, with its links,
		// is in Docs/LICENSES.md, which ships beside the game.
		Lines.Add({TEXT("CHOIR"), TEXT("EPIC-CHOIR BY THEPOK, FROM VOCALSET (WILKINS, SEETHARAMAN, WAHL, PARDO), CC BY 4.0")});
		Lines.Add({TEXT("STONE, WOOD AND CLOTH SURFACES, EIGHT MODELS"), TEXT("POLY HAVEN (CC0)")});
		Lines.Add({TEXT("SHADOW BODY"), TEXT("MAKEHUMAN BASE MESH VIA MPFB (CC0)")});
		// CC BY 3.0 and 4.0: these credits must stay as long as the Shadows move as they do.
		Lines.Add({TEXT("SHADOWS' MOVES"), TEXT("OPEN MOTION PROJECT, ACCAD, THE OHIO STATE UNIVERSITY, CC BY 3.0")});
		Lines.Add({TEXT("SHADOWS' STANCES"), TEXT("THE 100STYLE DATASET - IAN MASON, CC BY 4.0")});
		Lines.Add({TEXT("BOW AND FALL"), TEXT("MOCAP.CS.CMU.EDU, CREATED WITH FUNDING FROM NSF EIA-0196217")});
		Lines.Add({TEXT("FONTS"), TEXT("NOTO SERIF DISPLAY, NOTO SANS (SIL OPEN FONT LICENSE 1.1)")});
		Lines.Add({TEXT("ANIMATION COMPRESSION"), TEXT("ACL BY NICHOLAS FRECHETTE (MIT)")});
		Lines.Add({TEXT("GUN & PARRY USES THE UNREAL\u00AE ENGINE. UNREAL\u00AE IS A TRADEMARK OR REGISTERED TRADEMARK"), {}, true});
		Lines.Add({TEXT("OF EPIC GAMES, INC. IN THE UNITED STATES OF AMERICA AND ELSEWHERE."), {}, true});
		Lines.Add({TEXT("UNREAL\u00AE ENGINE, COPYRIGHT 1998\u20132026, EPIC GAMES, INC. ALL RIGHTS RESERVED."), {}, true});
		Lines.Add({TEXT("FULL LICENSES: LICENSES/LICENSES.MD BESIDE THE GAME"), {}, true});
		Lines.Add({TEXT("\u00A9 2026\u20132027 CINQIC. ALL RIGHTS RESERVED."), {}});
		break;
	default:
		break;
	}
	return Lines;
}

void AGPPlayerController::OnPause()
{
	if (Screen != EGPScreen::Playing)
	{
		return;
	}
	const UGPRunSubsystem* Run = GetWorld()->GetSubsystem<UGPRunSubsystem>();
	if (WipeReal >= 0.0)
	{
		return;
	}
	if (Run && Run->GetPhase() == EGPRunPhase::Results)
	{
		WipeTo([this]() { ShowScreen(EGPScreen::Title); });
	}
	else
	{
		UGPAudio::Play2D(this, EGPSound::MenuBack, 1.f, 1.6f);
		ShowScreen(EGPScreen::Paused);
	}
}

void AGPPlayerController::Choose(int32 Index)
{
	if (Index == Selection || !GetMenuItems().IsValidIndex(Index))
	{
		return;
	}
	Selection = Index;
	SelectionReal = FPlatformTime::Seconds();
	UGPAudio::Play2D(this, EGPSound::MenuMove, FMath::FRandRange(0.94f, 1.06f), 2.f);
}

void AGPPlayerController::OnMenuUp()
{
	const int32 Count = GetMenuItems().Num();
	if (Count > 0 && WipeReal < 0.0)
	{
		Choose((Selection + Count - 1) % Count);
	}
}

void AGPPlayerController::OnMenuDown()
{
	const int32 Count = GetMenuItems().Num();
	if (Count > 0 && WipeReal < 0.0)
	{
		Choose((Selection + 1) % Count);
	}
}

void AGPPlayerController::OnMenuLeft()
{
	if (Screen == EGPScreen::ContentNote) Choose(0); // its two buttons stand side by side
	else Adjust(-1);
}

void AGPPlayerController::OnMenuRight()
{
	if (Screen == EGPScreen::ContentNote) Choose(1);
	else Adjust(+1);
}

void AGPPlayerController::OnMenuConfirm()
{
	if (Screen == EGPScreen::Opening)
	{
		SkipHeldSince = FPlatformTime::Seconds(); // hold to skip at any time
		return;
	}
	if (WipeReal < 0.0)
	{
		Activate();
	}
}

void AGPPlayerController::OnMenuConfirmReleased()
{
	SkipHeldSince = -1.0;
}

void AGPPlayerController::OnMenuBack()
{
	if (WipeReal >= 0.0)
	{
		return;
	}
	if (Screen != EGPScreen::Title && Screen != EGPScreen::ContentNote && Screen != EGPScreen::Opening)
	{
		UGPAudio::Play2D(this, EGPSound::MenuBack, 1.f, 1.6f);
	}
	switch (Screen)
	{
	case EGPScreen::Paused: ShowScreen(EGPScreen::Playing); break;
	case EGPScreen::Settings: ShowScreen(SettingsReturn); break;
	case EGPScreen::Controls: ShowScreen(EGPScreen::Settings); break;
	case EGPScreen::Display:
		if (bDisplayPending) RevertDisplay(); // Back undoes an unconfirmed window change
		else ShowScreen(EGPScreen::Settings);
		break;
	case EGPScreen::Opening: SkipHeldSince = FPlatformTime::Seconds(); break;
	case EGPScreen::Extras:
	case EGPScreen::Leaderboard: ShowScreen(EGPScreen::Title); break;
	case EGPScreen::Stats:
	case EGPScreen::Credits:
	case EGPScreen::Lore: ShowScreen(EGPScreen::Extras); break;
	default: break;
	}
}

void AGPPlayerController::Adjust(int32 Direction)
{
	if (StepSetting(Direction))
	{
		SaveSettingsNow();
		UGPAudio::Play2D(this, EGPSound::MenuMove, Direction > 0 ? 1.15f : 0.88f, 2.f);
	}
}

void AGPPlayerController::SaveSettingsNow()
{
	if (UGPProfile* Profile = ControllerProfile(this))
	{
		Profile->SaveSettings();
		Profile->ApplyGlobalSettings();
	}
	if (AGPCharacter* Player = Cast<AGPCharacter>(GetPawn()))
	{
		Player->ApplySettings();
	}
}

bool AGPPlayerController::StepSetting(int32 Direction)
{
	UGPProfile* Profile = ControllerProfile(this);
	const TArray<FGPMenuItem> Items = GetMenuItems();
	if ((Screen != EGPScreen::Settings && Screen != EGPScreen::Controls && Screen != EGPScreen::Display) || !Profile || !Items.IsValidIndex(Selection))
	{
		return false;
	}
	FGPSettings& S = Profile->Settings;
	switch (Items[Selection].Id)
	{
	case ItemFov: S.Fov = FMath::Clamp(S.Fov + 5.f * Direction, 80.f, 110.f); break;
	case ItemMouse: S.MouseSensitivity = FMath::Clamp(S.MouseSensitivity * (Direction > 0 ? 1.15f : 1.f / 1.15f), 0.005f, 1.f); break;
	case ItemStick: S.StickSensitivity = FMath::Clamp(S.StickSensitivity + 0.1f * Direction, 0.2f, 3.f); break;
	case ItemInvert: S.bInvertY = !S.bInvertY; break;
	case ItemAimAssist: S.AimAssist = FMath::Clamp(FMath::RoundToFloat((S.AimAssist + 0.1f * Direction) * 10.f) / 10.f, 0.f, 1.f); break;
	case ItemHoldToFire: S.bHoldToFire = !S.bHoldToFire; break;
	case ItemVibration: S.bVibration = !S.bVibration; break;
	case ItemPrompts: S.PadPrompts = (S.PadPrompts + (Direction < 0 ? GP::Bindings::PromptChoiceCount - 1 : 1)) % GP::Bindings::PromptChoiceCount; break;
	case ItemLayout:
	{
		// The preset changes the controller buttons only; keyboard bindings stay as they are.
		S.bBumperJumper = !S.bBumperJumper;
		const GP::Bindings::FTable Preset = GP::Bindings::Defaults(S.bBumperJumper);
		for (int32 Index = 0; Index < GP::Bindings::ActionCount; ++Index)
		{
			Bindings[Index].Pad = Preset[Index].Pad;
			Bindings[Index].PadMirror = Preset[Index].PadMirror;
		}
		SaveBindings();
		ControlsNote = S.bBumperJumper ? TEXT("BOUNCE IS ON THE LEFT BUMPER") : TEXT("STANDARD CONTROLLER BUTTONS");
		break;
	}
	case ItemVolume: S.MasterVolume = FMath::Clamp(S.MasterVolume + 0.1f * Direction, 0.f, 1.f); break;
	case ItemMusic: S.MusicVolume = FMath::Clamp(S.MusicVolume + 0.1f * Direction, 0.f, 1.f); break;
	case ItemEffects: S.EffectsVolume = FMath::Clamp(S.EffectsVolume + 0.1f * Direction, 0.f, 1.f); break;
	case ItemPewPew: S.bPewPew = !S.bPewPew; break;
	case ItemMuteUnfocused: S.bMuteUnfocused = !S.bMuteUnfocused; break;
	case ItemMono: S.bMono = !S.bMono; break;
	case ItemCaptions: S.bCaptions = !S.bCaptions; break;
	case ItemHitStop: S.bHitStop = !S.bHitStop; break;
	case ItemCameraKick: S.bCameraKick = !S.bCameraKick; break;
	case ItemReducedFlashes: S.bReducedFlashes = !S.bReducedFlashes; break;
	case ItemPatternedEyes: S.bPatternedEyes = !S.bPatternedEyes; break;
	case ItemCrosshair: S.bHighContrastCrosshair = !S.bHighContrastCrosshair; break;
	case ItemHudScale: S.HudScale = FMath::Clamp(S.HudScale + 0.05f * Direction, 0.75f, 1.5f); break;
	case ItemToggleBlock: S.bToggleBlock = !S.bToggleBlock; break;
	case ItemFrameCap:
	{
		int32 Index = 0;
		for (int32 Cap = 0; Cap < UE_ARRAY_COUNT(ControllerFrameCaps); ++Cap)
		{
			Index = ControllerFrameCaps[Cap] == S.FrameCap ? Cap : Index;
		}
		Index = FMath::Clamp(Index + Direction, 0, static_cast<int32>(UE_ARRAY_COUNT(ControllerFrameCaps)) - 1);
		S.FrameCap = ControllerFrameCaps[Index];
		break;
	}
	case ItemWindow:
		ChangeWindow((S.WindowMode + Direction + GP::Display::WindowCount) % GP::Display::WindowCount, S.ResX, S.ResY);
		return false;
	case ItemResolution:
	{
		if (S.WindowMode == static_cast<int32>(GP::Display::EWindow::Borderless))
		{
			DisplayNote = TEXT("BORDERLESS ALWAYS USES THE DESKTOP SIZE");
			return false;
		}
		const GP::Display::FSize Next = GP::Display::StepResolution(ControllerResolutions(S.WindowMode), {S.ResX, S.ResY}, Direction);
		if (Next.X == S.ResX && Next.Y == S.ResY)
		{
			return false;
		}
		ChangeWindow(S.WindowMode, Next.X, Next.Y);
		return false;
	}
	case ItemVSync: S.bVSync = !S.bVSync; break;
	case ItemQuality: S.Quality = FMath::Clamp(S.Quality + Direction, 0, GP::Display::PresetCount - 1); break;
	case ItemRenderScale: S.RenderScale = GP::Display::StepRenderScale(S.RenderScale, Direction); break;
	case ItemBrightness:
		S.Brightness = GP::Display::StepBrightness(S.Brightness, Direction);
		if (UGPLookSubsystem* Look = GetWorld()->GetSubsystem<UGPLookSubsystem>())
		{
			Look->SetBrightness(S.Brightness);
		}
		break;
	case ItemWideParry: S.bWideParry = !S.bWideParry; break;
	case ItemSlowGame: S.bSlowGame = !S.bSlowGame; break;
	case ItemPlaytestNotes:
		S.bPlaytestNotes = !S.bPlaytestNotes;
		if (UGPRunSubsystem* Run = GetWorld()->GetSubsystem<UGPRunSubsystem>(); Run && !S.bPlaytestNotes)
		{
			Run->DiscardPlaytestNotes(); // off means off: the run being played is not written either
		}
		break;
	default: return false;
	}
	return true;
}

bool AGPPlayerController::InPauseMenus() const
{
	return Screen == EGPScreen::Paused || ((Screen == EGPScreen::Settings || Screen == EGPScreen::Controls || Screen == EGPScreen::Display) && SettingsReturn == EGPScreen::Paused);
}

void AGPPlayerController::ApplyBindings()
{
	const UGPProfile* Profile = ControllerProfile(this);
	const bool bBumperJumper = Profile && Profile->Settings.bBumperJumper;
	GP::Bindings::FTable Table = GP::Bindings::Defaults(bBumperJumper);
	if (Profile && !Profile->Settings.Bindings.IsEmpty())
	{
		GP::Bindings::Parse(TCHAR_TO_UTF8(*Profile->Settings.Bindings), Table, bBumperJumper);
	}
	Bindings = Table;
	GetInput()->ApplyBindings(Bindings);
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = GetLocalPlayer() ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()) : nullptr)
	{
		Subsystem->RequestRebuildControlMappings();
	}
}

void AGPPlayerController::SaveBindings()
{
	if (UGPProfile* Profile = ControllerProfile(this))
	{
		Profile->Settings.Bindings = UTF8_TO_TCHAR(GP::Bindings::Serialize(Bindings).c_str());
		Profile->SaveSettings();
	}
	GetInput()->ApplyBindings(Bindings);
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = GetLocalPlayer() ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()) : nullptr)
	{
		Subsystem->RequestRebuildControlMappings();
	}
}

bool AGPPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	// Prompts follow whichever device was used last (section 5). Small stick and mouse drift do not count.
	if (Params.Key.IsGamepadKey())
	{
		bPadLast |= !Params.Key.IsAnalog() || FMath::Abs(Params.AmountDepressed) > 0.4f;
	}
	else if (!Params.Key.IsAnalog() || FMath::Abs(Params.AmountDepressed) > 2.f)
	{
		bPadLast = false;
	}
	if (CaptureAction >= 0 && Params.Event != IE_Released && !Params.Key.IsAnalog())
	{
		// Waiting for a key on the Controls screen: the next press is the new binding, and nothing
		// else sees it (so it cannot also move the menu). Releases and axes still pass, so Enhanced
		// Input never thinks a key is stuck down; stick flicks and the wheel are ignored.
		const bool bCancel = Params.Key == EKeys::Escape || Params.Key == EKeys::Gamepad_Special_Right;
		if (Params.Event == IE_Pressed && (bCancel || !GP::Bindings::IsReserved(TCHAR_TO_UTF8(*Params.Key.GetFName().ToString()))))
		{
			FinishCapture(Params.Key);
		}
		return true;
	}
	const bool bMouse = Params.Key == EKeys::LeftMouseButton || Params.Key == EKeys::RightMouseButton;
	if (bMouse && InMenu() && Screen != EGPScreen::Opening)
	{
		if (Params.Event == IE_Pressed || Params.Event == IE_DoubleClick)
		{
			if (WipeReal < 0.0)
			{
				PressPointer(Params.Key == EKeys::RightMouseButton);
			}
		}
		else if (Params.Event == IE_Released)
		{
			DragRow = -1;
		}
		return true; // the menu's own confirm key must not fire as well
	}
	if (InMenu() && Params.Event == IE_Pressed && !Params.Key.IsMouseButton())
	{
		bShowMouseCursor = false; // the keys or a controller have taken over; moving the mouse brings it back
	}
	return Super::InputKey(Params);
}

void AGPPlayerController::FinishCapture(const FKey& Key)
{
	using namespace GP::Bindings;
	const EAction Action = static_cast<EAction>(CaptureAction);
	CaptureAction = -1;
	const std::string Name = TCHAR_TO_UTF8(*Key.GetFName().ToString());
	if (Key == EKeys::Escape || Key == EKeys::Gamepad_Special_Right)
	{
		ControlsNote = TEXT("NOTHING CHANGED");
		return;
	}
	const FAssignResult Result = Assign(Bindings, Action, Name);
	if (!Result.bOk)
	{
		ControlsNote = IsPadKey(Name) && !HasPadSlot(Action) ? FString(TEXT("THE LEFT STICK ALWAYS MOVES")) : FString::Printf(TEXT("%s CAN'T BE BOUND"), *KeyLabel(Key.GetFName().ToString()));
		return;
	}
	if (Result.Swapped != EAction::Count)
	{
		// The conflict warning: the key was in use, so the two actions traded keys.
		const std::string& Given = Slot(Bindings, Result.Swapped, IsPadKey(Name) ? EDevice::Pad : EDevice::Keyboard);
		ControlsNote = Given.empty()
			? FString::Printf(TEXT("%s WAS ON %s. IT IS NOW UNBOUND"), *KeyLabel(Key.GetFName().ToString()), UTF8_TO_TCHAR(ActionName(Result.Swapped)))
			: FString::Printf(TEXT("%s WAS ON %s. SWAPPED: %s IS NOW %s"), *KeyLabel(Key.GetFName().ToString()), UTF8_TO_TCHAR(ActionName(Result.Swapped)),
				UTF8_TO_TCHAR(ActionName(Result.Swapped)), *KeyLabel(UTF8_TO_TCHAR(Given.c_str())));
	}
	else
	{
		ControlsNote = FString::Printf(TEXT("%s IS NOW %s"), UTF8_TO_TCHAR(ActionName(Action)), *KeyLabel(Key.GetFName().ToString()));
	}
	SaveBindings();
}

FString AGPPlayerController::GetControlsNote() const
{
	if (CaptureAction >= 0)
	{
		return FString::Printf(TEXT("PRESS THE NEW KEY OR BUTTON FOR %s   -   ESC / %s TO CANCEL"), UTF8_TO_TCHAR(GP::Bindings::ActionName(static_cast<GP::Bindings::EAction>(CaptureAction))),
			*KeyLabel(TEXT("Gamepad_Special_Right")));
	}
	return ControlsNote;
}

GP::Bindings::EPadStyle AGPPlayerController::GetPadStyle() const
{
	const UGPProfile* Profile = ControllerProfile(this);
	const GP::Bindings::EPromptChoice Choice = Profile ? static_cast<GP::Bindings::EPromptChoice>(Profile->Settings.PadPrompts) : GP::Bindings::EPromptChoice::Auto;
	switch (Choice)
	{
	case GP::Bindings::EPromptChoice::PlayStation: return GP::Bindings::EPadStyle::PlayStation;
	case GP::Bindings::EPromptChoice::Xbox: return GP::Bindings::EPadStyle::Xbox;
	default: return DetectedPadStyle;
	}
}

void AGPPlayerController::DetectPad()
{
#if PLATFORM_LINUX
	// Linux lists every input device with its maker; a DualShock or DualSense is Sony (054c).
	// Files under /proc report a size of 0, so read until the end rather than by size.
	std::string List;
	if (FILE* File = fopen("/proc/bus/input/devices", "r"))
	{
		char Buffer[4096];
		size_t Read = 0;
		while ((Read = fread(Buffer, 1, sizeof(Buffer), File)) > 0 && List.size() < 262144)
		{
			List.append(Buffer, Read);
		}
		fclose(File);
		bool bFound = false;
		const GP::Bindings::EPadStyle Style = GP::Bindings::DetectPadStyle(List, bFound);
		if (bFound && (Style != DetectedPadStyle || !bPadDetected))
		{
			UE_LOG(LogGunParry, Log, TEXT("Input: %s controller found; Auto prompts use its names"), Style == GP::Bindings::EPadStyle::PlayStation ? TEXT("PlayStation") : TEXT("Xbox-style"));
		}
		if (bFound)
		{
			DetectedPadStyle = Style; // with none plugged in, the last one stays
		}
		bPadDetected = bFound;
	}
#endif
}

FString AGPPlayerController::KeyLabel(const FString& KeyName) const
{
	if (KeyName.IsEmpty())
	{
		return TEXT("-");
	}
	// Controller buttons by the chosen names (Settings -> Controls -> Button prompts).
	if (const char* PadName = GP::Bindings::PadLabel(TCHAR_TO_UTF8(*KeyName), GetPadStyle()))
	{
		return UTF8_TO_TCHAR(PadName);
	}
	static const TMap<FString, FString> Pad = {
		{TEXT("LeftMouseButton"), TEXT("LEFT MOUSE")}, {TEXT("RightMouseButton"), TEXT("RIGHT MOUSE")},
		{TEXT("MiddleMouseButton"), TEXT("MIDDLE MOUSE")}, {TEXT("ThumbMouseButton"), TEXT("MOUSE 4")},
		{TEXT("ThumbMouseButton2"), TEXT("MOUSE 5")}, {TEXT("SpaceBar"), TEXT("SPACE")}, {TEXT("BackSpace"), TEXT("BACKSPACE")},
	};
	if (const FString* Found = Pad.Find(KeyName))
	{
		return *Found;
	}
	return FKey(FName(*KeyName)).GetDisplayName(false).ToString().ToUpper();
}

FString AGPPlayerController::PromptKey(GP::Bindings::EAction Action) const
{
	const GP::Bindings::FBinding& B = Bindings[static_cast<int32>(Action)];
	const std::string& Name = bPadLast && GP::Bindings::HasPadSlot(Action) ? B.Pad : B.Keyboard;
	return KeyLabel(UTF8_TO_TCHAR(Name.c_str()));
}

void AGPPlayerController::Activate()
{
	UGPProfile* Profile = ControllerProfile(this);
	const TArray<FGPMenuItem> Chosen = GetMenuItems();
	const bool bPlay = (Screen == EGPScreen::Title && Selection == 0) || (Screen == EGPScreen::Extras && Selection == 2);
	if (!bPlay && Chosen.IsValidIndex(Selection))
	{
		UGPAudio::Play2D(this, Chosen[Selection].Label == TEXT("BACK") ? EGPSound::MenuBack : EGPSound::MenuConfirm);
	}
	switch (Screen)
	{
	case EGPScreen::ContentNote:
		if (Profile)
		{
			Profile->Records.bSeenContentNote = true;
			Profile->SaveRecords();
		}
		ShowScreen(Selection == 0 ? EGPScreen::Opening : EGPScreen::Title);
		break;
	case EGPScreen::Title:
		if (Selection == 0)
		{
			// The Shadow raises its finger at you, fires, and the ink of it covers the screen.
			if (Stage && !bAutomated)
			{
				Stage->TakeAim();
			}
			bShotDue = !bAutomated;
			WipeTo([this]() { StartPlaying(); }, 0.2);
		}
		else if (Selection == 1) ShowScreen(EGPScreen::Leaderboard);
		else if (Selection == 2) { SettingsReturn = EGPScreen::Title; ShowScreen(EGPScreen::Settings); }
		else if (Selection == 3) ShowScreen(EGPScreen::Extras);
		else UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
		break;
	case EGPScreen::Extras:
		if (Selection == 0) ShowScreen(EGPScreen::Opening);
		else if (Selection == 1) ShowScreen(EGPScreen::Lore);
		else if (Selection == 2) WipeTo([this]() { StartPlaying(true); }); // the onboarding again, unscored
		else if (Selection == 3) ShowScreen(EGPScreen::Stats);
		else if (Selection == 4) ShowScreen(EGPScreen::Credits);
		else ShowScreen(EGPScreen::Title);
		break;
	case EGPScreen::Leaderboard:
		ShowScreen(EGPScreen::Title);
		break;
	case EGPScreen::Stats:
	case EGPScreen::Credits:
	case EGPScreen::Lore:
		ShowScreen(EGPScreen::Extras);
		break;
	case EGPScreen::Paused:
		if (Selection == 0) ShowScreen(EGPScreen::Playing);
		else if (Selection == 1) { ShowScreen(EGPScreen::Playing); if (UGPRunSubsystem* Run = GetWorld()->GetSubsystem<UGPRunSubsystem>()) Run->Retry(); }
		else if (Selection == 2) { SettingsReturn = EGPScreen::Paused; ShowScreen(EGPScreen::Settings); }
		else WipeTo([this]() { ShowScreen(EGPScreen::Title); });
		break;
	case EGPScreen::Settings:
	case EGPScreen::Controls:
	case EGPScreen::Display:
	{
		if (bDisplayPending)
		{
			KeepDisplay(); // the confirm that keeps a window change does nothing else
			break;
		}
		const TArray<FGPMenuItem> Items = GetMenuItems();
		const int32 Id = Items.IsValidIndex(Selection) ? Items[Selection].Id : -1;
		if (Id == ItemBack)
		{
			ShowScreen(Screen == EGPScreen::Settings ? SettingsReturn : EGPScreen::Settings);
		}
		else if (Id == ItemControls)
		{
			ShowScreen(EGPScreen::Controls);
		}
		else if (Id == ItemDisplay)
		{
			DisplayNote.Reset();
			ShowScreen(EGPScreen::Display);
		}
		else if (Id == ItemReset && Profile)
		{
			Bindings = GP::Bindings::Defaults(Profile->Settings.bBumperJumper);
			SaveBindings();
			ControlsNote = TEXT("CONTROLS RESET");
		}
		else if (Id >= ItemBindBase)
		{
			CaptureAction = Id - ItemBindBase;
			CaptureStartReal = FPlatformTime::Seconds();
			ControlsNote.Reset();
		}
		else
		{
			Adjust(+1);
		}
		break;
	}
	default:
		break;
	}
}

void AGPPlayerController::ChangeWindow(int32 Mode, int32 ResX, int32 ResY)
{
	UGPProfile* Profile = ControllerProfile(this);
	if (!Profile)
	{
		return;
	}
	FGPSettings& S = Profile->Settings;
	if (!bDisplayPending)
	{
		RevertMode = S.WindowMode;
		RevertResX = S.ResX;
		RevertResY = S.ResY;
	}
	S.WindowMode = Mode;
	S.ResX = ResX;
	S.ResY = ResY;
	Profile->SaveSettings();
	if (UGPProfile::CanChangeWindow())
	{
		Profile->ApplyWindow();
		bDisplayPending = true;
		DisplayChangedReal = FPlatformTime::Seconds();
	}
	else
	{
		DisplayNote = TEXT("SAVED: APPLIES NEXT TIME THE GAME OPENS IN A WINDOW");
	}
}

void AGPPlayerController::KeepDisplay()
{
	bDisplayPending = false;
	DisplayNote = TEXT("DISPLAY KEPT");
}

void AGPPlayerController::RevertDisplay()
{
	bDisplayPending = false;
	if (UGPProfile* Profile = ControllerProfile(this))
	{
		Profile->Settings.WindowMode = RevertMode;
		Profile->Settings.ResX = RevertResX;
		Profile->Settings.ResY = RevertResY;
		Profile->SaveSettings();
		Profile->ApplyWindow();
	}
	DisplayNote = TEXT("DISPLAY UNDONE");
}

void AGPPlayerController::UpdateDisplay(double RealNow)
{
	if (bDisplayPending && RealNow - DisplayChangedReal >= DisplayRevertSeconds)
	{
		RevertDisplay();
	}
	if (WindowCheckReal > 0.0 && RealNow >= WindowCheckReal)
	{
		WindowCheckReal = -1.0;
		UGPProfile* Profile = ControllerProfile(this);
		int32 Mode = 0;
		FIntPoint Size;
		if (Profile && UGPProfile::GetWindowNow(Mode, Size) && Mode != Profile->Settings.WindowMode && !FParse::Param(FCommandLine::Get(), TEXT("windowed")))
		{
			UE_LOG(LogGunParry, Warning, TEXT("Display: the window is in mode %d, not %d; asking again"), Mode, Profile->Settings.WindowMode);
			Profile->ApplyWindow();
		}
	}
}

FString AGPPlayerController::GetDisplayNote() const
{
	if (bDisplayPending)
	{
		const int32 Left = FMath::Max(0, FMath::CeilToInt(DisplayRevertSeconds - (FPlatformTime::Seconds() - DisplayChangedReal)));
		return FString::Printf(TEXT("KEEP THIS DISPLAY? CONFIRM TO KEEP, BACK TO UNDO   -   UNDOING IN %d"), Left);
	}
	return DisplayNote;
}
