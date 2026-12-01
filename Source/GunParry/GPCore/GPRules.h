// Copyright 2026-2027 Cinqic. All rights reserved.
// Pure C++ (no engine headers): built by the engine and by Tests/Core/run.sh.
//
// Pure scoring and scaling rules from First Direction sections 8, 9 and 11. Plain functions with
// no engine state, so they are unit-tested in Tests/Core. M0 carries only the rules that need no
// gameplay yet; the Defend timing and Rage accounting arrive with M1 and M2.
#pragma once

#include <cmath>
#include <cstdint>

namespace GP::Rules
{
	// Combo multiplier for a number of combo steps: 1 + steps x per-step, capped (section 11).
	inline float ComboMultiplier(int Steps, float PerStep, float Cap)
	{
		if (Steps < 0)
		{
			Steps = 0;
		}
		const float Value = 1.f + static_cast<float>(Steps) * PerStep;
		return Value < Cap ? Value : Cap;
	}

	// points = (base + bonuses) x combo multiplier x Rage multiplier, rounded to whole points.
	inline std::int64_t EventPoints(int BaseAndBonuses, float ComboMult, float RageMult)
	{
		const double Value = static_cast<double>(BaseAndBonuses) * ComboMult * RageMult;
		return static_cast<std::int64_t>(std::llround(Value));
	}

	// Wave clear bonus: 100 x wave, never multiplied (section 11).
	inline std::int64_t WaveClearPoints(int Wave, int PerWave) { return static_cast<std::int64_t>(Wave) * PerWave; }

	// Shadow health multiplier for a wave: +PerWave for every wave after AfterWave, capped at
	// 1 + Max (section 9: +4% per wave after wave 10, capped at +100% at wave 35).
	inline float ShadowHealthMultiplier(int Wave, float PerWave, int AfterWave, float Max)
	{
		const int Extra = Wave > AfterWave ? Wave - AfterWave : 0;
		const float Bonus = static_cast<float>(Extra) * PerWave;
		return 1.f + (Bonus < Max ? Bonus : Max);
	}

	// Boss health and points grow with every Boss already killed this run (section 8).
	inline int BossHealth(int Base, int PerEarlier, int EarlierBosses) { return Base + PerEarlier * EarlierBosses; }
	inline int BossPoints(int Base, int PerEarlier, int EarlierBosses) { return Base + PerEarlier * EarlierBosses; }
}
