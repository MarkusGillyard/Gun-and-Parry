// Copyright 2026-2027 Cinqic. All rights reserved.
// Unreal automation tests (headless: Tools/ue.sh run_tests). Names start with "GunParry.".

#include "Animation/AnimSequence.h"
#include "Audio/GPAudio.h"
#include "Combat/GPWeaponComponent.h"
#include "Data/GPTuning.h"
#include "Director/GPDirectorSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/DataTable.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/VolumeTexture.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GPCore/GPBindings.h"
#include "GPCore/GPPalette.h"
#include "GPCore/GPWaveTable.h"
#include "Player/GPCharacter.h"
#include "GPGameInstance.h"
#include "HAL/FileManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Save/GPPlaytestLog.h"
#include "Save/GPProfile.h"
#include "Save/GPSave.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Shadows/GPShadowLook.h"
#include "Sound/SoundWave.h"

#if PLATFORM_LINUX
#include <sys/stat.h>
#endif

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPTuningDefaultsValid, "GunParry.Tuning.DefaultsAreValidAndEveryValueHasARange", TestFlags)
bool FGPTuningDefaultsValid::RunTest(const FString& Parameters)
{
	const UGPTuning* Tuning = GetDefault<UGPTuning>();
	TArray<FString> Errors;
	const bool bValid = Tuning->Validate(Errors);
	for (const FString& Error : Errors)
	{
		AddError(Error);
	}
	TestTrue(TEXT("defaults are valid"), bValid);

	TArray<FString> Missing;
	const int32 Ranged = Tuning->CountRangedProperties(&Missing);
	for (const FString& Name : Missing)
	{
		AddError(FString::Printf(TEXT("%s has no ClampMin/ClampMax"), *Name));
	}
	// Appendix A, every value: one property each (see GPCore/GPTuningDefaults.h).
	TestTrue(FString::Printf(TEXT("every Appendix A value present (found %d ranged values)"), Ranged), Ranged >= 120);
	TestEqual(TEXT("RunSpeed default"), Tuning->RunSpeed, 950.f);
	TestEqual(TEXT("ParryWindow default"), Tuning->ParryWindow, 0.25f);
	TestEqual(TEXT("ParryArcDegrees default"), Tuning->ParryArcDegrees, 220.f);
	TestEqual(TEXT("RageMultiplierCap default"), Tuning->RageMultiplierCap, 5.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPTuningCatchesBadValues, "GunParry.Tuning.RangeChecksCatchBadValues", TestFlags)
bool FGPTuningCatchesBadValues::RunTest(const FString& Parameters)
{
	UGPTuning* Tuning = NewObject<UGPTuning>();
	Tuning->RunSpeed = 99999.f;      // outside 100-3000
	Tuning->ParryWindow = 0.f;       // outside 0.05-1
	Tuning->StartMagazine = 30;      // more than the magazine holds
	TArray<FString> Errors;
	TestFalse(TEXT("bad values are refused"), Tuning->Validate(Errors));
	const FString All = FString::Join(Errors, TEXT("\n"));
	TestTrue(TEXT("RunSpeed reported"), All.Contains(TEXT("RunSpeed")));
	TestTrue(TEXT("ParryWindow reported"), All.Contains(TEXT("ParryWindow")));
	TestTrue(TEXT("StartMagazine reported"), All.Contains(TEXT("StartMagazine")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPTuningAsset, "GunParry.Tuning.AssetLoadsAndIsValid", TestFlags)
bool FGPTuningAsset::RunTest(const FString& Parameters)
{
	const UGPTuning* Tuning = GetDefault<UGPGameInstance>()->TuningAsset.LoadSynchronous();
	if (!TestNotNull(TEXT("DA_Tuning loads from the configured path"), Tuning))
	{
		return false;
	}
	TArray<FString> Errors;
	TestTrue(TEXT("DA_Tuning is valid"), Tuning->Validate(Errors));
	for (const FString& Error : Errors)
	{
		AddError(Error);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPWaveTableMatchesCsv, "GunParry.Data.WaveTableMatchesWavesCsv", TestFlags)
bool FGPWaveTableMatchesCsv::RunTest(const FString& Parameters)
{
	const UDataTable* Table = GetDefault<UGPGameInstance>()->WaveTable.LoadSynchronous();
	if (!TestNotNull(TEXT("DT_Waves loads from the configured path"), Table))
	{
		return false;
	}
	std::vector<GP::Waves::FWave> Imported;
	FString Error;
	TestTrue(TEXT("DT_Waves rows are wave numbers"), UGPDirectorSubsystem::ReadWaveTable(*Table, Imported, Error));

	FString Csv;
	const FString CsvPath = FPaths::ProjectDir() / TEXT("Data/Waves.csv");
	if (!TestTrue(TEXT("Data/Waves.csv readable"), FFileHelper::LoadFileToString(Csv, *CsvPath)))
	{
		return false;
	}
	std::vector<GP::Waves::FWave> FromCsv;
	std::string ParseError;
	TestTrue(TEXT("Data/Waves.csv parses"), GP::Waves::ParseCsv(TCHAR_TO_UTF8(*Csv), FromCsv, ParseError));
	if (!TestEqual(TEXT("same number of waves"), static_cast<int32>(Imported.size()), static_cast<int32>(FromCsv.size())))
	{
		AddInfo(TEXT("Re-import with Tools/ue.sh editor_py Tools/editor/import_waves.py"));
		return false;
	}
	for (size_t Index = 0; Index < FromCsv.size(); ++Index)
	{
		const GP::Waves::FWave& A = Imported[Index];
		const GP::Waves::FWave& B = FromCsv[Index];
		const bool bSame = A.Wave == B.Wave && A.Bosses == B.Bosses && A.Red == B.Red && A.Green == B.Green && A.MaxAlive == B.MaxAlive && A.AttackSlots == B.AttackSlots;
		TestTrue(FString::Printf(TEXT("wave %d matches the CSV (re-import if not)"), B.Wave), bSame);
	}
	for (const std::string& Problem : GP::Waves::Validate(Imported, GetDefault<UGPTuning>()->TypeFloor))
	{
		AddError(UTF8_TO_TCHAR(Problem.c_str()));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPPaletteCollection, "GunParry.Look.PaletteCollectionHoldsTheFiveColors", TestFlags)
bool FGPPaletteCollection::RunTest(const FString& Parameters)
{
	const UMaterialParameterCollection* Mpc = GetDefault<UGPGameInstance>()->PaletteCollection.LoadSynchronous();
	if (!TestNotNull(TEXT("MPC_FiveColor loads from the configured path"), Mpc))
	{
		return false;
	}
	TestEqual(TEXT("exactly five colors"), Mpc->VectorParameters.Num(), 5);
	for (int32 Index = 0; Index < static_cast<int32>(GP::EPaletteColor::Count); ++Index)
	{
		const GP::FColor8 C = GP::Palette::All[Index];
		const FName Name(GP::Palette::Names[Index]);
		const FCollectionVectorParameter* Param = Mpc->VectorParameters.FindByPredicate([&](const FCollectionVectorParameter& P) { return P.ParameterName == Name; });
		if (!TestNotNull(*FString::Printf(TEXT("%s present"), *Name.ToString()), Param))
		{
			continue;
		}
		const FColor Back = Param->DefaultValue.ToFColorSRGB();
		TestTrue(FString::Printf(TEXT("%s is #%02X%02X%02X (got #%02X%02X%02X)"), *Name.ToString(), C.R, C.G, C.B, Back.R, Back.G, Back.B),
			Back.R == C.R && Back.G == C.G && Back.B == C.B);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPMusicLayers, "GunParry.Audio.MusicLayersStayTogether", TestFlags)
bool FGPMusicLayers::RunTest(const FString& Parameters)
{
	// The fight's layers share every bar, so they must be equally long and never stop while faded out:
	// Unreal starts a stopped loop from the top. (Until 0.14.0 the Boss and Rage layers did just that.)
	int32 Frames = 0;
	for (const TCHAR* Name : {TEXT("S_Music_Base"), TEXT("S_Music_Boss"), TEXT("S_Music_Rage"), TEXT("S_Music_Menu")})
	{
		const USoundWave* Wave = LoadObject<USoundWave>(nullptr, *FString::Printf(TEXT("/Game/GunParry/Audio/%s.%s"), Name, Name));
		if (!TestNotNull(Name, Wave))
		{
			continue;
		}
		TestTrue(FString::Printf(TEXT("%s loops"), Name), Wave->bLooping);
		TestTrue(FString::Printf(TEXT("%s plays when silent"), Name), Wave->VirtualizationMode == EVirtualizationMode::PlayWhenSilent);
		TestTrue(FString::Printf(TEXT("%s outranks other sounds"), Name), Wave->Priority >= 100.f);
		if (FCString::Strcmp(Name, TEXT("S_Music_Menu")) != 0)
		{
			const int32 Length = FMath::RoundToInt(Wave->Duration * Wave->GetSampleRateForCurrentPlatform());
			TestEqual(FString::Printf(TEXT("%s is as long as the others"), Name), Length, Frames ? Frames : Length);
			Frames = Length;
			const double Bars = Wave->Duration * 138.0 / 60.0 / 3.0;
			TestTrue(FString::Printf(TEXT("%s is a whole number of bars (%.4f)"), Name, Bars), FMath::Abs(Bars - FMath::RoundToDouble(Bars)) < 0.001);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPClipsAndSounds, "GunParry.Shadows.EveryClipAndSoundExists", TestFlags)
bool FGPClipsAndSounds::RunTest(const FString& Parameters)
{
	// The game skips a missing clip or sound without a word, so a warning could go missing too.
	for (int32 Index = 0; Index < static_cast<int32>(EGPClip::Count); ++Index)
	{
		const FString Name = FString::Printf(TEXT("AN_Shadow_%s"), FGPShadowLook::ClipName(static_cast<EGPClip>(Index)));
		TestNotNull(*Name, LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/GunParry/Characters/%s.%s"), *Name, *Name)));
	}
	for (const TCHAR* Hand : AGPCharacter::GetHandClipNames())
	{
		const FString Name = FString::Printf(TEXT("AN_Shadow_%s"), Hand);
		TestNotNull(*Name, LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/GunParry/Characters/%s.%s"), *Name, *Name)));
	}
	for (const TCHAR* Name : {TEXT("SK_Shadow"), TEXT("SK_Shadow_Arms"), TEXT("SK_Shadow_Trunk")})
	{
		TestNotNull(Name, LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/GunParry/Characters/%s.%s"), Name, Name)));
	}
	for (const TCHAR* Name : {TEXT("SM_Shot_Bolt"), TEXT("SM_Shot_Slug"), TEXT("SM_Shot_Fin")})
	{
		const UStaticMesh* Shot = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/GunParry/Effects/%s.%s"), Name, Name));
		TestTrue(Name, Shot && Shot->GetMaterialIndex(TEXT("Crimson")) == 0 && Shot->GetMaterialIndex(TEXT("Ink")) == 1);
	}
	for (int32 Index = 0; Index < static_cast<int32>(EGPSound::Count); ++Index)
	{
		const FString Name = UGPAudio::AssetName(static_cast<EGPSound>(Index));
		TestNotNull(*FString::Printf(TEXT("sound %d (%s)"), Index, *Name), LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/GunParry/Audio/%s.%s"), *Name, *Name)));
	}
	// The Boss's new warnings last exactly as long as what they warn of.
	const UGPTuning* Tuning = GetDefault<UGPTuning>();
	const TPair<EGPSound, float> Cues[] = {{EGPSound::LungeBoss, Tuning->BossLungeWindUp}, {EGPSound::HeldBoss, Tuning->BossHeldWindUp}, {EGPSound::SweepBoss, Tuning->BossSweepWindUp}};
	for (const TPair<EGPSound, float>& Cue : Cues)
	{
		const FString Name = UGPAudio::AssetName(Cue.Key);
		if (const USoundWave* Wave = LoadObject<USoundWave>(nullptr, *FString::Printf(TEXT("/Game/GunParry/Audio/%s.%s"), *Name, *Name)))
		{
			TestTrue(FString::Printf(TEXT("%s ends on the strike (%.2f s, %.2f s)"), *Name, Wave->Duration, Cue.Value), FMath::IsNearlyEqual(static_cast<float>(Wave->Duration), Cue.Value, 0.03f));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPSkin, "GunParry.Look.TheShadowsWearTheirSkin", TestFlags)
bool FGPSkin::RunTest(const FString& Parameters)
{
	// Without any one of these a Shadow turns up in the engine's grey, or in the dark.
	UMaterial* Skin = LoadObject<UMaterial>(nullptr, TEXT("/Game/GunParry/Look/M_ShadowSkin.M_ShadowSkin"));
	TestTrue(TEXT("the skin may be worn by a moving body"), Skin && Skin->bUsedWithSkeletalMesh);
	UMaterial* Floor = LoadObject<UMaterial>(nullptr, TEXT("/Game/GunParry/Look/M_FloorShade.M_FloorShade"));
	TestTrue(TEXT("the floor's shade lets the floor through"), Floor && Floor->BlendMode == BLEND_Translucent);
	// Six ways of light at five heights, 80 places square (Tools/blender/undercroft_light.py, AIR_*).
	const UVolumeTexture* Air = LoadObject<UVolumeTexture>(nullptr, TEXT("/Game/GunParry/Look/T_HallAir.T_HallAir"));
	if (TestNotNull(TEXT("the light in the hall's air"), Air))
	{
		TestEqual(TEXT("its width"), static_cast<int32>(Air->Source.GetSizeX()), 80);
		TestEqual(TEXT("its depth"), static_cast<int32>(Air->Source.GetSizeY()), 80);
		TestEqual(TEXT("its slices"), static_cast<int32>(Air->Source.GetNumSlices()), 30);
	}
	for (const TCHAR* Name : {TEXT("SK_Shadow"), TEXT("SK_Shadow_Arms")})
	{
		const USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/GunParry/Characters/%s.%s"), Name, Name));
		for (const TCHAR* Bone : {TEXT("pelvis"), TEXT("foot_l"), TEXT("ball_l"), TEXT("foot_r"), TEXT("ball_r")})
		{
			TestTrue(FString::Printf(TEXT("%s has %s, which the floor's shade follows"), Name, Bone), Mesh && Mesh->GetRefSkeleton().FindBoneIndex(Bone) != INDEX_NONE);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPTrigger, "GunParry.Combat.AnEmptyOrEarlyTriggerIsNeverLost", TestFlags)
bool FGPTrigger::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	const UGPTuning* Tuning = GetDefault<UGPTuning>();
	AActor* Owner = World->SpawnActor<AActor>();
	UGPWeaponComponent* Weapon = NewObject<UGPWeaponComponent>(Owner);
	Weapon->RegisterComponentWithWorld(World);
	Weapon->Setup(Tuning, nullptr);
	int32 Shots = 0, Clicks = 0;
	Weapon->OnFingerShot.AddLambda([&Shots](const FGPShotResult&) { ++Shots; });
	Weapon->OnDryFire.AddLambda([&Clicks]() { ++Clicks; });
	const auto At = [&](double Time) { World->TimeSeconds = Time; Weapon->TickComponent(0.f, LEVELTICK_All, nullptr); };

	// Nothing at all left: every pull clicks, no faster than the gun could fire, and nothing is reloaded.
	Weapon->ResetAmmo(0, 0);
	At(1.0);
	Weapon->PullTrigger();
	Weapon->PullTrigger();
	TestEqual(TEXT("one click for two pulls at once"), Clicks, 1);
	At(1.5);
	Weapon->PullTrigger();
	TestEqual(TEXT("a click for a later pull"), Clicks, 2);
	TestTrue(TEXT("no shot and no reload"), Shots == 0 && !Weapon->IsReloading());

	// A pull early in a reload does nothing; one near its end fires as it ends.
	const double Reload = Tuning->ReloadTime;
	Weapon->ResetAmmo(0, 10);
	At(2.0);
	Weapon->PullTrigger();
	TestTrue(TEXT("an empty magazine reloads"), Weapon->IsReloading() && Clicks == 2);
	At(2.0 + Reload * 0.3);
	Weapon->PullTrigger();
	At(2.0 + Reload + 0.01);
	TestTrue(TEXT("a pull early in the reload is not kept"), !Weapon->IsReloading() && Shots == 0 && Weapon->GetMagazine() == 10);
	Weapon->ResetAmmo(0, 10);
	At(4.0);
	Weapon->PullTrigger();
	At(4.0 + Reload - UGPWeaponComponent::ReloadBuffer * 0.5);
	Weapon->PullTrigger();
	TestEqual(TEXT("it waits for the reload"), Shots, 0);
	At(4.0 + Reload + 0.01);
	TestTrue(TEXT("and fires as it ends, once"), Shots == 1 && Weapon->GetMagazine() == 9);
	At(5.5);
	TestEqual(TEXT("only once"), Shots, 1);

	// Defend drops a waiting shot: letting go of a block never fires one by surprise.
	Weapon->ResetAmmo(0, 10);
	At(6.0);
	Weapon->PullTrigger();
	At(6.0 + Reload - 0.05);
	Weapon->PullTrigger();
	Weapon->SetBlocked(true);
	At(6.0 + Reload + 0.1);
	Weapon->SetBlocked(false);
	At(6.0 + Reload + 0.2);
	TestEqual(TEXT("a block drops the waiting shot"), Shots, 1);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPMuffled, "GunParry.Audio.StoneNeverMufflesAWarning", TestFlags)
bool FGPMuffled::RunTest(const FString& Parameters)
{
	for (const EGPSound Warning : {EGPSound::WindUpRed, EGPSound::WindUpGreen, EGPSound::WindUpBoss, EGPSound::KnockBoss, EGPSound::LungeBoss, EGPSound::HeldBoss, EGPSound::SweepBoss, EGPSound::GuardBoss})
	{
		TestFalse(UGPAudio::AssetName(Warning), UGPAudio::IsMuffledByStone(Warning));
	}
	TestTrue(TEXT("steps are"), UGPAudio::IsMuffledByStone(EGPSound::Step));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPSaveAtomic, "GunParry.Save.AtomicWriteKeepsABackup", TestFlags)
bool FGPSaveAtomic::RunTest(const FString& Parameters)
{
	const FString Dir = FPaths::AutomationTransientDir() / TEXT("GunParrySave");
	IFileManager::Get().DeleteDirectory(*Dir, false, true);
	IFileManager::Get().MakeDirectory(*Dir, true);
	const FString Path = Dir / TEXT("records.bin");
	const TArray<uint8> First = {1, 2, 3};
	const TArray<uint8> Second = {4, 5, 6, 7};
	const auto IsValid = [](const TArray<uint8>& Bytes) { return Bytes.Num() >= 3; };

	TestTrue(TEXT("first write"), UGPSave::WriteAtomic(Path, First));
	TestTrue(TEXT("second write"), UGPSave::WriteAtomic(Path, Second));
	TestFalse(TEXT("no temporary file left"), IFileManager::Get().FileExists(*UGPSave::TempPath(Path)));

	TArray<uint8> Read;
	bool bBackup = true;
	TestTrue(TEXT("read main"), UGPSave::ReadWithBackup(Path, Read, IsValid, &bBackup));
	TestTrue(TEXT("main holds the latest"), Read == Second && !bBackup);

	// A damaged main file falls back to the previous good copy.
	FFileHelper::SaveArrayToFile(TArray<uint8>{9}, *Path);
	TestTrue(TEXT("read falls back"), UGPSave::ReadWithBackup(Path, Read, IsValid, &bBackup));
	TestTrue(TEXT("backup holds the previous save"), Read == First && bBackup);

	IFileManager::Get().DeleteDirectory(*Dir, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPControlsPersist, "GunParry.Save.ControlsAndRemapsPersist", TestFlags)

bool FGPControlsPersist::RunTest(const FString& Parameters)
{
	// Section 22: "settings and remaps persist".
	GP::Bindings::FTable Table = GP::Bindings::Defaults(true);
	GP::Bindings::Assign(Table, GP::Bindings::EAction::Fire, "SpaceBar");
	FGPSettings In;
	In.AimAssist = 0.3f;
	In.bHoldToFire = true;
	In.bVibration = false;
	In.bBumperJumper = true;
	In.PadPrompts = static_cast<int32>(GP::Bindings::EPromptChoice::PlayStation);
	In.Bindings = UTF8_TO_TCHAR(GP::Bindings::Serialize(Table).c_str());
	FGPSettings Out;
	TestTrue(TEXT("settings parse"), UGPProfile::SettingsFromJson(UGPProfile::SettingsToJson(In), Out));
	TestEqual(TEXT("aim assist"), Out.AimAssist, 0.3f);
	TestTrue(TEXT("hold to fire, vibration, bumper-jumper"), Out.bHoldToFire && !Out.bVibration && Out.bBumperJumper);
	TestEqual(TEXT("remaps"), Out.Bindings, In.Bindings);
	TestEqual(TEXT("button prompts"), Out.PadPrompts, static_cast<int32>(GP::Bindings::EPromptChoice::PlayStation));
	{
		FGPSettings Odd;
		TestTrue(TEXT("an out-of-range prompt choice parses"), UGPProfile::SettingsFromJson(TEXT("{\"version\": 1, \"padPrompts\": 9}"), Odd));
		TestEqual(TEXT("and is clamped"), Odd.PadPrompts, GP::Bindings::PromptChoiceCount - 1);
		FGPSettings Old;
		UGPProfile::SettingsFromJson(TEXT("{\"version\": 1}"), Old);
		TestEqual(TEXT("a file from before the setting means Auto"), Old.PadPrompts, static_cast<int32>(GP::Bindings::EPromptChoice::Auto));
	}

	// A hand-edited table with a conflict is dropped, so the preset's defaults apply.
	FGPSettings Bad = In;
	Bad.Bindings = TEXT("Fire=SpaceBar,,;Bounce=SpaceBar,,;");
	TestTrue(TEXT("bad table still parses the rest"), UGPProfile::SettingsFromJson(UGPProfile::SettingsToJson(Bad), Out));
	TestTrue(TEXT("a conflicting table falls back to defaults"), Out.Bindings.IsEmpty() && Out.AimAssist == 0.3f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPDisplayPersist, "GunParry.Save.DisplaySettingsPersist", TestFlags)

bool FGPDisplayPersist::RunTest(const FString& Parameters)
{
	FGPSettings In;
	In.WindowMode = 2;
	In.ResX = 1600;
	In.ResY = 900;
	In.bVSync = true;
	In.Quality = 1;
	In.RenderScale = 0.75f;
	In.Brightness = 1.25f;
	FGPSettings Out;
	TestTrue(TEXT("settings parse"), UGPProfile::SettingsFromJson(UGPProfile::SettingsToJson(In), Out));
	TestTrue(TEXT("window and size"), Out.WindowMode == 2 && Out.ResX == 1600 && Out.ResY == 900);
	TestTrue(TEXT("vsync, quality"), Out.bVSync && Out.Quality == 1);
	TestEqual(TEXT("render scale"), Out.RenderScale, 0.75f);
	TestEqual(TEXT("brightness"), Out.Brightness, 1.25f);

	// Out-of-range values from a hand-edited file are clamped; a nonsense size follows the desktop.
	FGPSettings Odd;
	TestTrue(TEXT("odd settings parse"), UGPProfile::SettingsFromJson(
		TEXT("{\"windowMode\":7,\"resX\":12,\"resY\":5,\"quality\":-3,\"renderScale\":4,\"brightness\":0.1}"), Odd));
	TestTrue(TEXT("window mode clamped"), Odd.WindowMode == 2);
	TestTrue(TEXT("tiny size means the desktop"), Odd.ResX == 0 && Odd.ResY == 0);
	TestTrue(TEXT("quality clamped"), Odd.Quality == 0);
	TestEqual(TEXT("render scale clamped"), Odd.RenderScale, 1.f);
	TestEqual(TEXT("brightness clamped"), Odd.Brightness, 0.5f);

	// An old settings file without the display keys keeps today's look: borderless, desktop size, epic.
	FGPSettings Old;
	TestTrue(TEXT("old settings parse"), UGPProfile::SettingsFromJson(TEXT("{\"fov\":100}"), Old));
	TestTrue(TEXT("old file defaults"), Old.WindowMode == 1 && Old.ResX == 0 && !Old.bVSync && Old.Quality == 3 && Old.RenderScale == 1.f && Old.Brightness == 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGPPlaytestNotes, "GunParry.Save.PlaytestNotesAreOptInAndNeverFatal", TestFlags)

bool FGPPlaytestNotes::RunTest(const FString& Parameters)
{
	// Off unless asked for, also for a settings file from before the setting; the choice is kept.
	TestFalse(TEXT("off by default"), FGPSettings().bPlaytestNotes);
	FGPSettings Out;
	Out.bPlaytestNotes = true;
	TestTrue(TEXT("an old file parses"), UGPProfile::SettingsFromJson(TEXT("{\"version\": 1}"), Out));
	TestFalse(TEXT("an old file means off"), Out.bPlaytestNotes);
	FGPSettings In;
	In.bPlaytestNotes = true;
	TestTrue(TEXT("settings parse"), UGPProfile::SettingsFromJson(UGPProfile::SettingsToJson(In), Out));
	TestTrue(TEXT("the choice is kept"), Out.bPlaytestNotes);
	TestTrue(TEXT("the notes live in the profile folder"), FPaths::IsUnderDirectory(FGPPlaytestLog::Dir(), UGPProfile::Dir()));

	const FString Folder = FPaths::AutomationTransientDir() / TEXT("GunParryPlaytest");
	IFileManager::Get().DeleteDirectory(*Folder, false, true);
	GP::Playtest::FSummary Summary;
	Summary.Ending = "died";
	Summary.Wave = 3;
	TestTrue(TEXT("first run written"), FGPPlaytestLog::Write(Folder, Summary));
	Summary.Wave = 4;
	TestTrue(TEXT("second run written"), FGPPlaytestLog::Write(Folder, Summary));
	TArray<FString> Lines;
	FFileHelper::LoadFileToStringArray(Lines, *(Folder / TEXT("runs.jsonl")));
	Lines.RemoveAll([](const FString& Line) { return Line.IsEmpty(); });
	if (TestEqual(TEXT("one line per run, the first one kept"), Lines.Num(), 2))
	{
		for (int32 Index = 0; Index < 2; ++Index)
		{
			TSharedPtr<FJsonObject> Object;
			const bool bRead = FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Lines[Index]), Object) && Object.IsValid();
			TestTrue(TEXT("each line is JSON"), bRead && Object->GetIntegerField(TEXT("wave")) == 3 + Index);
			TestTrue(TEXT("with the game's version"), bRead && !Object->GetStringField(TEXT("version")).IsEmpty());
		}
	}

	// A write cut off partway costs only its own line: the runs before and after it still read.
	const FString Json = Folder / TEXT("runs.jsonl");
	FFileHelper::SaveStringToFile(TEXT("{\"format\":1,\"wa"), *Json, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	Summary.Wave = 5;
	TestTrue(TEXT("written after a torn line"), FGPPlaytestLog::Write(Folder, Summary));
	FFileHelper::LoadFileToStringArray(Lines, *Json);
	FString Waves;
	for (const FString& Line : Lines)
	{
		TSharedPtr<FJsonObject> Object;
		if (!Line.IsEmpty() && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Line), Object) && Object.IsValid())
		{
			Waves += FString::FromInt(Object->GetIntegerField(TEXT("wave")));
		}
	}
	TestEqual(TEXT("every whole entry survives a torn one"), Waves, FString(TEXT("345")));

	// A folder that cannot exist (a file is in its place): reported, not fatal, and the file is untouched.
	const FString Blocked = Folder / TEXT("notes.txt");
	FString Before, After;
	FFileHelper::LoadFileToString(Before, *Blocked);
	AddExpectedMessage(TEXT("Playtest notes: could not write"), ELogVerbosity::Warning, EAutomationExpectedErrorFlags::Contains, 0);
	TestFalse(TEXT("an unwritable folder is reported"), FGPPlaytestLog::Write(Blocked, Summary));
	FFileHelper::LoadFileToString(After, *Blocked);
	TestTrue(TEXT("and nothing else is harmed"), !Before.IsEmpty() && Before == After);

#if PLATFORM_LINUX
	// A file that can be added to but not read (its ending is unknown): refused, and left as it is.
	const FString Full = FPaths::ConvertRelativePathToFull(Json);
	FFileHelper::SaveStringToFile(TEXT("torn"), *Json, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	chmod(TCHAR_TO_UTF8(*Full), S_IWUSR);
	TArray<uint8> Bytes;
	const bool bReadFails = !FFileHelper::LoadFileToArray(Bytes, *Json, FILEREAD_Silent);
	const bool bAddWorks = FFileHelper::SaveStringToFile(TEXT("+"), *Json, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	TestTrue(TEXT("the case is real: reading fails, adding works"), bReadFails && bAddWorks);
	TestFalse(TEXT("an unknown ending is not added to"), FGPPlaytestLog::Write(Folder, Summary));
	chmod(TCHAR_TO_UTF8(*Full), S_IRUSR | S_IWUSR);
	FString Kept;
	FFileHelper::LoadFileToString(Kept, *Json);
	TestEqual(TEXT("and it is left as it was"), Kept, FString(TEXT("torn+")));
#endif
	IFileManager::Get().DeleteDirectory(*Folder, false, true);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
