// Copyright 2026-2027 Cinqic. All rights reserved.

#include "Save/GPPlaytestLog.h"

#include "GunParry.h"
#include "HAL/FileManager.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Save/GPProfile.h"

namespace
{
	enum class EPlaytestTail
	{
		Clean,      // missing, empty, or ends with a line break
		Torn,       // the last write was cut off (power loss, full disk): no closing line break
		Unreadable, // there is a file, but how it ends cannot be told
	};

	EPlaytestTail PlaytestTail(const FString& Path)
	{
		if (!IFileManager::Get().FileExists(*Path))
		{
			return EPlaytestTail::Clean;
		}
		const TUniquePtr<FArchive> File(IFileManager::Get().CreateFileReader(*Path, FILEREAD_Silent));
		if (!File || File->TotalSize() < 0)
		{
			return EPlaytestTail::Unreadable;
		}
		if (File->TotalSize() == 0)
		{
			return EPlaytestTail::Clean;
		}
		uint8 Last = 0;
		File->Seek(File->TotalSize() - 1);
		File->Serialize(&Last, 1);
		return File->IsError() ? EPlaytestTail::Unreadable : Last == '\n' ? EPlaytestTail::Clean : EPlaytestTail::Torn;
	}

	bool PlaytestAppend(const FString& Path, const std::string& Text)
	{
		const EPlaytestTail Tail = PlaytestTail(Path);
		if (Tail == EPlaytestTail::Unreadable)
		{
			return false; // adding blindly could spoil this entry and the one before it
		}
		// A torn entry keeps its own line, so it cannot spoil this one.
		const FString Out = (Tail == EPlaytestTail::Torn ? TEXT("\n") : TEXT("")) + FString(UTF8_TO_TCHAR(Text.c_str()));
		return FFileHelper::SaveStringToFile(Out, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
			&IFileManager::Get(), FILEWRITE_Append);
	}
}

FString FGPPlaytestLog::Dir()
{
	return UGPProfile::Dir() / TEXT("Playtest");
}

bool FGPPlaytestLog::Write(const FString& Folder, GP::Playtest::FSummary Summary)
{
	FString Version;
	GConfig->GetString(TEXT("/Script/EngineSettings.GeneralProjectSettings"), TEXT("ProjectVersion"), Version, GGameIni);
	Summary.Version = TCHAR_TO_UTF8(*Version);
	Summary.When = TCHAR_TO_UTF8(*FDateTime::Now().ToString(TEXT("%Y-%m-%d %H:%M:%S")));
	IFileManager::Get().MakeDirectory(*Folder, true);
	const bool bText = PlaytestAppend(Folder / TEXT("notes.txt"), GP::Playtest::ToText(Summary) + "\n");
	const bool bJson = PlaytestAppend(Folder / TEXT("runs.jsonl"), GP::Playtest::ToJson(Summary) + "\n");
	if (!bText || !bJson)
	{
		UE_LOG(LogGunParry, Warning, TEXT("Playtest notes: could not write to %s; the game goes on without them"), *Folder);
		return false;
	}
	UE_LOG(LogGunParry, Log, TEXT("Playtest notes: %s"), *FPaths::ConvertRelativePathToFull(Folder));
	return true;
}
