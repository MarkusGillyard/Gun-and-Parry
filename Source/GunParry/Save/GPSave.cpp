// Copyright 2026-2027 Cinqic. All rights reserved.

#include "Save/GPSave.h"

#include "GunParry.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"

bool UGPSave::WriteAtomic(const FString& Path, const TArray<uint8>& Bytes)
{
	IFileManager& Files = IFileManager::Get();
	const FString Temp = TempPath(Path);
	if (!FFileHelper::SaveArrayToFile(Bytes, *Temp))
	{
		UE_LOG(LogGunParry, Error, TEXT("Save: could not write %s"), *Temp);
		return false;
	}
	// Read the temporary file back before it replaces anything.
	TArray<uint8> Check;
	if (!FFileHelper::LoadFileToArray(Check, *Temp) || Check != Bytes)
	{
		UE_LOG(LogGunParry, Error, TEXT("Save: %s did not read back"), *Temp);
		Files.Delete(*Temp);
		return false;
	}
	if (Files.FileExists(*Path) && Files.Copy(*BackupPath(Path), *Path, /*bReplace=*/true) != COPY_OK)
	{
		UE_LOG(LogGunParry, Warning, TEXT("Save: could not keep a backup of %s"), *Path);
	}
	if (!Files.Move(*Path, *Temp, /*bReplace=*/true))
	{
		UE_LOG(LogGunParry, Error, TEXT("Save: could not move %s into place"), *Temp);
		return false;
	}
	return true;
}

bool UGPSave::ReadWithBackup(const FString& Path, TArray<uint8>& OutBytes, TFunctionRef<bool(const TArray<uint8>&)> IsValid, bool* bOutUsedBackup)
{
	if (bOutUsedBackup)
	{
		*bOutUsedBackup = false;
	}
	if (FFileHelper::LoadFileToArray(OutBytes, *Path, FILEREAD_Silent) && IsValid(OutBytes))
	{
		return true;
	}
	if (FFileHelper::LoadFileToArray(OutBytes, *BackupPath(Path), FILEREAD_Silent) && IsValid(OutBytes))
	{
		UE_LOG(LogGunParry, Warning, TEXT("Save: %s was missing or damaged; using the backup"), *Path);
		if (bOutUsedBackup)
		{
			*bOutUsedBackup = true;
		}
		return true;
	}
	OutBytes.Reset();
	return false;
}
