// Copyright 2026-2027 Cinqic. All rights reserved.
// Pure C++ (no engine headers): built by the engine and by Tests/Core/run.sh.
#pragma once

namespace GP
{
	// The ruleset version stored with every record (First Direction section 11). A balance patch
	// that changes scoring raises it, which starts a new leaderboard. Tools/make_release.sh reads
	// this line, so keep it in this form.
	inline constexpr int RulesetVersion = 1;
}
