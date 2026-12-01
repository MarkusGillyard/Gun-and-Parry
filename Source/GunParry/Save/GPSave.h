// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "GPSave.generated.h"

/**
 * Records saved atomically with a backup (section 11). A save is written to <file>.tmp, the
 * current file is kept as <file>.bak, and the temporary file is moved into place, so a crash
 * mid-write never leaves a half-written record. Loading falls back to the backup when the main
 * file is missing or unreadable. M0: the file layer only; the record format is M3.
 */
UCLASS()
class GUNPARRY_API UGPSave : public UObject
{
	GENERATED_BODY()

public:
	static bool WriteAtomic(const FString& Path, const TArray<uint8>& Bytes);

	/** Reads Path, or its backup if Path is missing or rejected by IsValid. */
	static bool ReadWithBackup(const FString& Path, TArray<uint8>& OutBytes, TFunctionRef<bool(const TArray<uint8>&)> IsValid, bool* bOutUsedBackup = nullptr);

	static FString BackupPath(const FString& Path) { return Path + TEXT(".bak"); }
	static FString TempPath(const FString& Path) { return Path + TEXT(".tmp"); }
};
