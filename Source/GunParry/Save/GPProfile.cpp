// Copyright 2026-2027 Cinqic. All rights reserved.

#include "Save/GPProfile.h"

#include "Audio/GPAudio.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "GPCore/GPAchievements.h"
#include "GPCore/GPBindings.h"
#include "GPCore/GPDisplay.h"
#include "GameFramework/GameUserSettings.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/SWindow.h"
#include "Scalability.h"
#include "HAL/IConsoleManager.h"
#include "GPCore/GPVersion.h"
#include "GunParry.h"
#include "HAL/FileManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Save/GPSave.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	FString ProfileWrite(const TSharedRef<FJsonObject>& Object)
	{
		FString Out;
		const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Out);
		FJsonSerializer::Serialize(Object, Writer);
		return Out;
	}

	TSharedPtr<FJsonObject> ProfileRead(const FString& Json)
	{
		TSharedPtr<FJsonObject> Object;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
		return FJsonSerializer::Deserialize(Reader, Object) ? Object : nullptr;
	}

	float ProfileFloat(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, float Default, float Min, float Max)
	{
		double Value = Default;
		return O->TryGetNumberField(Key, Value) && FMath::IsFinite(Value) ? FMath::Clamp(static_cast<float>(Value), Min, Max) : Default;
	}

	bool ProfileBool(const TSharedPtr<FJsonObject>& O, const TCHAR* Key, bool Default)
	{
		bool Value = Default;
		return O->TryGetBoolField(Key, Value) ? Value : Default;
	}

	TArray<uint8> ProfileBytes(const FString& Text)
	{
		const FTCHARToUTF8 Utf8(*Text);
		return TArray<uint8>(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length());
	}

	FString ProfileText(const TArray<uint8>& Bytes)
	{
		const FUTF8ToTCHAR Text(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()), Bytes.Num());
		return FString(Text.Length(), Text.Get());
	}
}

FString UGPProfile::Dir()
{
	// Automated runs (-GPBot, -GPMenu) keep their own profile, so a bot's scores, records and achievements
	// never mix with a player's.
	static const bool bBot = FCString::Strifind(FCommandLine::Get(), TEXT("-GPBot=")) != nullptr || FCString::Strifind(FCommandLine::Get(), TEXT("-GPMenu=")) != nullptr;
	return FPaths::ProjectSavedDir() / (bBot ? TEXT("ProfileBot") : TEXT("Profile"));
}

void UGPProfile::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	LoadAll();
	ApplyGlobalSettings();
}

FString UGPProfile::SettingsToJson(const FGPSettings& In)
{
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetNumberField(TEXT("version"), FGPSettings::Version);
	O->SetNumberField(TEXT("fov"), In.Fov);
	O->SetNumberField(TEXT("mouseSensitivity"), In.MouseSensitivity);
	O->SetNumberField(TEXT("stickSensitivity"), In.StickSensitivity);
	O->SetBoolField(TEXT("invertY"), In.bInvertY);
	O->SetNumberField(TEXT("masterVolume"), In.MasterVolume);
	O->SetNumberField(TEXT("musicVolume"), In.MusicVolume);
	O->SetNumberField(TEXT("effectsVolume"), In.EffectsVolume);
	O->SetBoolField(TEXT("pewPew"), In.bPewPew);
	O->SetBoolField(TEXT("muteUnfocused"), In.bMuteUnfocused);
	O->SetBoolField(TEXT("mono"), In.bMono);
	O->SetBoolField(TEXT("captions"), In.bCaptions);
	O->SetBoolField(TEXT("patternedEyes"), In.bPatternedEyes);
	O->SetBoolField(TEXT("highContrastCrosshair"), In.bHighContrastCrosshair);
	O->SetNumberField(TEXT("hudScale"), In.HudScale);
	O->SetBoolField(TEXT("hitStop"), In.bHitStop);
	O->SetBoolField(TEXT("cameraKick"), In.bCameraKick);
	O->SetBoolField(TEXT("reducedFlashes"), In.bReducedFlashes);
	O->SetBoolField(TEXT("toggleBlock"), In.bToggleBlock);
	O->SetNumberField(TEXT("frameCap"), In.FrameCap);
	O->SetBoolField(TEXT("wideParry"), In.bWideParry);
	O->SetBoolField(TEXT("slowGame"), In.bSlowGame);
	O->SetBoolField(TEXT("playtestNotes"), In.bPlaytestNotes);
	O->SetNumberField(TEXT("aimAssist"), In.AimAssist);
	O->SetBoolField(TEXT("holdToFire"), In.bHoldToFire);
	O->SetBoolField(TEXT("vibration"), In.bVibration);
	O->SetBoolField(TEXT("bumperJumper"), In.bBumperJumper);
	O->SetNumberField(TEXT("padPrompts"), In.PadPrompts);
	O->SetStringField(TEXT("bindings"), In.Bindings);
	O->SetNumberField(TEXT("windowMode"), In.WindowMode);
	O->SetNumberField(TEXT("resX"), In.ResX);
	O->SetNumberField(TEXT("resY"), In.ResY);
	O->SetBoolField(TEXT("vsync"), In.bVSync);
	O->SetNumberField(TEXT("quality"), In.Quality);
	O->SetNumberField(TEXT("renderScale"), In.RenderScale);
	O->SetNumberField(TEXT("brightness"), In.Brightness);
	return ProfileWrite(O);
}

bool UGPProfile::SettingsFromJson(const FString& Json, FGPSettings& Out)
{
	const TSharedPtr<FJsonObject> O = ProfileRead(Json);
	if (!O)
	{
		return false;
	}
	const FGPSettings D;
	Out.Fov = ProfileFloat(O, TEXT("fov"), D.Fov, 80.f, 110.f);
	Out.MouseSensitivity = ProfileFloat(O, TEXT("mouseSensitivity"), D.MouseSensitivity, 0.005f, 1.f);
	Out.StickSensitivity = ProfileFloat(O, TEXT("stickSensitivity"), D.StickSensitivity, 0.2f, 3.f);
	Out.bInvertY = ProfileBool(O, TEXT("invertY"), D.bInvertY);
	Out.MasterVolume = ProfileFloat(O, TEXT("masterVolume"), D.MasterVolume, 0.f, 1.f);
	Out.MusicVolume = ProfileFloat(O, TEXT("musicVolume"), D.MusicVolume, 0.f, 1.f);
	Out.EffectsVolume = ProfileFloat(O, TEXT("effectsVolume"), D.EffectsVolume, 0.f, 1.f);
	Out.bPewPew = ProfileBool(O, TEXT("pewPew"), D.bPewPew);
	Out.bMuteUnfocused = ProfileBool(O, TEXT("muteUnfocused"), D.bMuteUnfocused);
	Out.bMono = ProfileBool(O, TEXT("mono"), D.bMono);
	Out.bCaptions = ProfileBool(O, TEXT("captions"), D.bCaptions);
	Out.bPatternedEyes = ProfileBool(O, TEXT("patternedEyes"), D.bPatternedEyes);
	Out.bHighContrastCrosshair = ProfileBool(O, TEXT("highContrastCrosshair"), D.bHighContrastCrosshair);
	Out.HudScale = ProfileFloat(O, TEXT("hudScale"), D.HudScale, 0.75f, 1.5f);
	Out.bHitStop = ProfileBool(O, TEXT("hitStop"), D.bHitStop);
	Out.bCameraKick = ProfileBool(O, TEXT("cameraKick"), D.bCameraKick);
	Out.bReducedFlashes = ProfileBool(O, TEXT("reducedFlashes"), D.bReducedFlashes);
	Out.bToggleBlock = ProfileBool(O, TEXT("toggleBlock"), D.bToggleBlock);
	Out.FrameCap = FMath::RoundToInt(ProfileFloat(O, TEXT("frameCap"), static_cast<float>(D.FrameCap), 30.f, 240.f));
	Out.bWideParry = ProfileBool(O, TEXT("wideParry"), D.bWideParry);
	Out.bSlowGame = ProfileBool(O, TEXT("slowGame"), D.bSlowGame);
	Out.bPlaytestNotes = ProfileBool(O, TEXT("playtestNotes"), D.bPlaytestNotes);
	Out.AimAssist = ProfileFloat(O, TEXT("aimAssist"), D.AimAssist, 0.f, 1.f);
	Out.bHoldToFire = ProfileBool(O, TEXT("holdToFire"), D.bHoldToFire);
	Out.bVibration = ProfileBool(O, TEXT("vibration"), D.bVibration);
	Out.bBumperJumper = ProfileBool(O, TEXT("bumperJumper"), D.bBumperJumper);
	Out.PadPrompts = FMath::RoundToInt(ProfileFloat(O, TEXT("padPrompts"), static_cast<float>(D.PadPrompts), 0.f, GP::Bindings::PromptChoiceCount - 1.f));
	Out.WindowMode = FMath::RoundToInt(ProfileFloat(O, TEXT("windowMode"), static_cast<float>(D.WindowMode), 0.f, GP::Display::WindowCount - 1.f));
	Out.ResX = FMath::RoundToInt(ProfileFloat(O, TEXT("resX"), 0.f, 0.f, 16384.f));
	Out.ResY = FMath::RoundToInt(ProfileFloat(O, TEXT("resY"), 0.f, 0.f, 16384.f));
	if (Out.ResX < 640 || Out.ResY < 360)
	{
		Out.ResX = Out.ResY = 0; // a missing or nonsense size follows the desktop
	}
	Out.bVSync = ProfileBool(O, TEXT("vsync"), D.bVSync);
	Out.Quality = FMath::RoundToInt(ProfileFloat(O, TEXT("quality"), static_cast<float>(D.Quality), 0.f, GP::Display::PresetCount - 1.f));
	Out.RenderScale = ProfileFloat(O, TEXT("renderScale"), D.RenderScale, GP::Display::MinRenderScale, GP::Display::MaxRenderScale);
	Out.Brightness = ProfileFloat(O, TEXT("brightness"), D.Brightness, GP::Display::MinBrightness, GP::Display::MaxBrightness);
	{
		// A table that does not parse (a hand-edited conflict) falls back to the preset's defaults.
		FString Text;
		GP::Bindings::FTable Table;
		Out.Bindings = O->TryGetStringField(TEXT("bindings"), Text) && GP::Bindings::Parse(TCHAR_TO_UTF8(*Text), Table, Out.bBumperJumper) ? Text : FString();
	}
	return true;
}

FString UGPProfile::RecordsToJson(const FGPRecords& In)
{
	const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
	O->SetNumberField(TEXT("version"), FGPRecords::Version);
	O->SetNumberField(TEXT("ruleset"), In.Ruleset);
	O->SetStringField(TEXT("best"), FString::Printf(TEXT("%lld"), In.Best));
	O->SetStringField(TEXT("bestAssisted"), FString::Printf(TEXT("%lld"), In.BestAssisted));
	O->SetNumberField(TEXT("bestWave"), In.BestWave);
	O->SetNumberField(TEXT("runs"), In.Runs);
	O->SetStringField(TEXT("totalKills"), FString::Printf(TEXT("%lld"), In.TotalKills));
	O->SetStringField(TEXT("totalParries"), FString::Printf(TEXT("%lld"), In.TotalParries));
	O->SetBoolField(TEXT("seenContentNote"), In.bSeenContentNote);
	O->SetBoolField(TEXT("onboardingDone"), In.bOnboardingDone);
	O->SetNumberField(TEXT("achievements"), In.Achievements);
	const TSharedRef<FJsonObject> History = MakeShared<FJsonObject>();
	for (const TPair<int32, int64>& Pair : In.History)
	{
		History->SetStringField(FString::FromInt(Pair.Key), FString::Printf(TEXT("%lld"), Pair.Value));
	}
	O->SetObjectField(TEXT("history"), History);
	return ProfileWrite(O);
}

bool UGPProfile::RecordsFromJson(const FString& Json, FGPRecords& Out, bool& bOutNewerVersion)
{
	bOutNewerVersion = false;
	const TSharedPtr<FJsonObject> O = ProfileRead(Json);
	if (!O)
	{
		return false;
	}
	int32 Version = 0;
	if (!O->TryGetNumberField(TEXT("version"), Version))
	{
		return false;
	}
	if (Version > FGPRecords::Version)
	{
		bOutNewerVersion = true;
		return false;
	}
	auto Int64 = [&O](const TCHAR* Key) { FString Text; return O->TryGetStringField(Key, Text) ? FMath::Max<int64>(0, FCString::Atoi64(*Text)) : 0; };
	O->TryGetNumberField(TEXT("ruleset"), Out.Ruleset);
	Out.Best = Int64(TEXT("best"));
	Out.BestAssisted = Int64(TEXT("bestAssisted"));
	O->TryGetNumberField(TEXT("bestWave"), Out.BestWave);
	O->TryGetNumberField(TEXT("runs"), Out.Runs);
	Out.TotalKills = Int64(TEXT("totalKills"));
	Out.TotalParries = Int64(TEXT("totalParries"));
	Out.bSeenContentNote = ProfileBool(O, TEXT("seenContentNote"), false);
	Out.bOnboardingDone = ProfileBool(O, TEXT("onboardingDone"), false);
	{
		double Bits = 0.0;
		O->TryGetNumberField(TEXT("achievements"), Bits);
		Out.Achievements = static_cast<uint32>(FMath::Clamp(Bits, 0.0, static_cast<double>(GP::Achievements::AllBits))) & GP::Achievements::AllBits;
	}
	const TSharedPtr<FJsonObject>* History = nullptr;
	if (O->TryGetObjectField(TEXT("history"), History) && History)
	{
		for (const auto& Pair : (*History)->Values)
		{
			Out.History.Add(FCString::Atoi(*Pair.Key), FCString::Atoi64(*Pair.Value->AsString()));
		}
	}
	return true;
}

void UGPProfile::LoadAll()
{
	IFileManager::Get().MakeDirectory(*Dir(), true);
	const auto IsJson = [](const TArray<uint8>& Bytes) { return ProfileRead(ProfileText(Bytes)).IsValid(); };
	TArray<uint8> Bytes;
	if (UGPSave::ReadWithBackup(Dir() / TEXT("settings.json"), Bytes, IsJson))
	{
		SettingsFromJson(ProfileText(Bytes), Settings);
	}
	if (UGPSave::ReadWithBackup(Dir() / TEXT("records.json"), Bytes, IsJson))
	{
		bool bNewer = false;
		if (!RecordsFromJson(ProfileText(Bytes), Records, bNewer) && bNewer)
		{
			// A newer game's records: keep them aside, untouched, and start fresh.
			const FString Aside = Dir() / FString::Printf(TEXT("records.newer-%s.json"), *FDateTime::UtcNow().ToString());
			IFileManager::Get().Copy(*Aside, *(Dir() / TEXT("records.json")));
			UE_LOG(LogGunParry, Warning, TEXT("Profile: records from a newer version kept as %s"), *Aside);
			Records = FGPRecords();
		}
	}
	// Evidence captures: -GPQuality=0-3, -GPBrightness=0.5-1.5, -GPRenderScale=0.5-1 (this session only, unless changed in the menu).
	{
		int32 Quality = Settings.Quality;
		float Brightness = Settings.Brightness;
		float RenderScale = Settings.RenderScale;
		FParse::Value(FCommandLine::Get(), TEXT("-GPQuality="), Quality);
		FParse::Value(FCommandLine::Get(), TEXT("-GPBrightness="), Brightness);
		FParse::Value(FCommandLine::Get(), TEXT("-GPRenderScale="), RenderScale);
		Settings.Quality = FMath::Clamp(Quality, 0, GP::Display::PresetCount - 1);
		Settings.Brightness = FMath::Clamp(Brightness, GP::Display::MinBrightness, GP::Display::MaxBrightness);
		Settings.RenderScale = FMath::Clamp(RenderScale, GP::Display::MinRenderScale, GP::Display::MaxRenderScale);
	}
	if (Records.Ruleset != GP::RulesetVersion)
	{
		// A new ruleset starts a new board; the old best stays visible as history (section 11).
		if (Records.Ruleset != 0 && Records.Best > 0)
		{
			Records.History.Add(Records.Ruleset, Records.Best);
		}
		Records.Best = 0;
		Records.BestAssisted = 0;
		Records.BestWave = 0;
		Records.Ruleset = GP::RulesetVersion;
	}
}

void UGPProfile::SaveSettings()
{
	UGPSave::WriteAtomic(Dir() / TEXT("settings.json"), ProfileBytes(SettingsToJson(Settings)));
}

void UGPProfile::SaveRecords()
{
	UGPSave::WriteAtomic(Dir() / TEXT("records.json"), ProfileBytes(RecordsToJson(Records)));
}

void UGPProfile::ApplyGlobalSettings()
{
	FApp::SetVolumeMultiplier(Settings.MasterVolume);
	FApp::SetUnfocusedVolumeMultiplier(Settings.bMuteUnfocused ? 0.f : 1.f);
	UGPAudio::SetOptions(Settings.EffectsVolume, Settings.bPewPew, Settings.bMono);
	// A frame cap always applies (FLOWBOX lesson); automated runs override it with -GPMaxFPS.
	float Cap = static_cast<float>(Settings.FrameCap);
	FParse::Value(FCommandLine::Get(), TEXT("-GPMaxFPS="), Cap);
	Cap = FMath::Clamp(Cap, 30.f, 1000.f);
	if (GEngine)
	{
		GEngine->SetMaxFPS(Cap);
	}

	// Quality preset: anti-aliasing and view distance stay at the top in every preset (GPDisplay.h).
	const GP::Display::FLevels L = GP::Display::PresetLevels(Settings.Quality);
	Scalability::FQualityLevels Levels = Scalability::GetQualityLevels();
	Levels.ViewDistanceQuality = L.ViewDistance;
	Levels.AntiAliasingQuality = L.AntiAliasing;
	Levels.ShadowQuality = L.Shadow;
	Levels.GlobalIlluminationQuality = L.GlobalIllumination;
	Levels.ReflectionQuality = L.Reflection;
	Levels.PostProcessQuality = L.PostProcess;
	Levels.TextureQuality = L.Texture;
	Levels.EffectsQuality = L.Effects;
	Levels.FoliageQuality = L.Foliage;
	Levels.ShadingQuality = L.Shading;
	Levels.LandscapeQuality = L.Landscape;
	Levels.ResolutionQuality = Settings.RenderScale * 100.f;
	Scalability::SetQualityLevels(Levels);

	// Render scale and VSync at game-override priority: above the [SystemSettings] defaults in
	// DefaultEngine.ini (a game-setting priority is below them and would be ignored), below the
	// command line and the console.
	if (IConsoleVariable* Percentage = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage")))
	{
		Percentage->Set(Settings.RenderScale * 100.f, ECVF_SetByGameOverride);
	}
	// The color pass runs before the upscale, so a blending upscaler would invent in-between colors
	// at every edge (measured: 1.1% of pixels off-palette at 50%). Nearest-neighbour adds none.
	if (IConsoleVariable* Upscale = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Upscale.Quality")))
	{
		Upscale->Set(0, ECVF_SetByGameOverride);
	}
	if (IConsoleVariable* VSync = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VSync")))
	{
		VSync->Set(Settings.bVSync ? 1 : 0, ECVF_SetByGameOverride);
	}

	// Unreal's own user settings mirror ours, so anything the engine re-applies agrees with them.
	if (UGameUserSettings* User = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		User->ScalabilityQuality = Levels;
		User->SetFrameRateLimit(Cap);
		User->SetVSyncEnabled(Settings.bVSync);
	}
}

bool UGPProfile::CanChangeWindow()
{
	return !GIsEditor && FApp::CanEverRender() && !FParse::Param(FCommandLine::Get(), TEXT("RenderOffscreen")) && GEngine && GEngine->GameViewport && GEngine->GameViewport->GetWindow().IsValid();
}

bool UGPProfile::GetWindowNow(int32& OutMode, FIntPoint& OutSize)
{
	const UGameViewportClient* Viewport = GEngine ? GEngine->GameViewport : nullptr;
	const TSharedPtr<SWindow> Window = Viewport ? Viewport->GetWindow() : nullptr;
	if (!Window.IsValid())
	{
		return false;
	}
	switch (Window->GetWindowMode())
	{
	case EWindowMode::Fullscreen: OutMode = static_cast<int32>(GP::Display::EWindow::Fullscreen); break;
	case EWindowMode::WindowedFullscreen: OutMode = static_cast<int32>(GP::Display::EWindow::Borderless); break;
	default: OutMode = static_cast<int32>(GP::Display::EWindow::Windowed); break;
	}
	const FVector2D Size = Window->GetSizeInScreen();
	OutSize = FIntPoint(FMath::RoundToInt(Size.X), FMath::RoundToInt(Size.Y));
	return true;
}

void UGPProfile::ApplyWindow()
{
	UGameUserSettings* User = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (!User || !CanChangeWindow())
	{
		return;
	}
	using GP::Display::EWindow;
	const EWindow Mode = static_cast<EWindow>(FMath::Clamp(Settings.WindowMode, 0, GP::Display::WindowCount - 1));
	const FIntPoint Desktop = User->GetDesktopResolution();
	FIntPoint Size(Settings.ResX, Settings.ResY);
	if (Mode == EWindow::Borderless || Size.X <= 0 || Size.Y <= 0)
	{
		Size = Desktop;
	}
	User->SetFullscreenMode(Mode == EWindow::Fullscreen ? EWindowMode::Fullscreen : Mode == EWindow::Borderless ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed);
	User->SetScreenResolution(Size);
	User->ApplyResolutionSettings(true); // true: -windowed, -ResX and the like still win
	User->SaveSettings();
	UE_LOG(LogGunParry, Log, TEXT("Display: %s %dx%d"), UTF8_TO_TCHAR(GP::Display::WindowName(Mode)), Size.X, Size.Y);
}

bool UGPProfile::RecordRun(int64 Score, int32 Wave, int32 Kills, int32 Parries, bool bAssisted)
{
	Records.Runs++;
	Records.TotalKills += Kills;
	Records.TotalParries += Parries;
	bool bNewBest = false;
	int64& Best = bAssisted ? Records.BestAssisted : Records.Best;
	if (Score > Best)
	{
		Best = Score;
		bNewBest = true;
	}
	if (!bAssisted)
	{
		Records.BestWave = FMath::Max(Records.BestWave, Wave);
	}
	SaveRecords();
	return bNewBest;
}
