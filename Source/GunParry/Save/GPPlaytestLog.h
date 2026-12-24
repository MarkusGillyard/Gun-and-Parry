// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GPCore/GPPlaytest.h"

/**
 * The playtest notes on disk: notes.txt for reading and runs.jsonl for comparing, one entry added to
 * each per run. They stay in the game's own save folder; nothing in the game sends or reads them.
 * A failure is logged and otherwise ignored: notes are never worth a stalled or lost run.
 *
 * Entries are only ever added, so a failed write leaves the earlier ones alone. One cut off partway
 * can leave a broken last line, which the next entry starts below; readers should skip a line that
 * does not parse. The two files are written one after the other, so one can hold a run the other lacks.
 */
struct FGPPlaytestLog
{
	/** <Profile>/Playtest: bots keep theirs apart, as they do their records. */
	static FString Dir();
	/** Adds the version and time, then appends. False if either file could not be written. */
	static bool Write(const FString& Folder, GP::Playtest::FSummary Summary);
};
