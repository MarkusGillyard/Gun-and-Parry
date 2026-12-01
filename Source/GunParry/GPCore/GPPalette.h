// Copyright 2026-2027 Cinqic. All rights reserved.
// Pure C++ (no engine headers): built by the engine and by Tests/Core/run.sh.
//
// The five colors (First Direction section 14). The same values are in Data/Palette.json, which the
// editor script writes into MPC_FiveColor; the core test and an automation test hold all three
// equal. Greys between ink black and chalk white are allowed for shading; no other hue is.
#pragma once

#include <cstdint>

namespace GP
{
	struct FColor8
	{
		std::uint8_t R, G, B;
		constexpr bool operator==(const FColor8& O) const { return R == O.R && G == O.G && B == O.B; }
	};

	enum class EPaletteColor : int { Ink = 0, Chalk = 1, Crimson = 2, Azure = 3, Emerald = 4, Count = 5 };

	namespace Palette
	{
		inline constexpr FColor8 Ink     { 0x0A, 0x0A, 0x0C }; // shadows, outlines, the void
		inline constexpr FColor8 Chalk   { 0xF3, 0xF0, 0xEA }; // fighting surfaces, light, UI text
		inline constexpr FColor8 Crimson { 0xE6, 0x19, 0x2B }; // threat: Red Eyes, wind-ups, damage
		inline constexpr FColor8 Azure   { 0x00, 0x88, 0xFF }; // the player: eyes, parry, Rage
		inline constexpr FColor8 Emerald { 0x00, 0xCC, 0x55 }; // reward: Green Eyes, ammo, score

		inline constexpr FColor8 All[] = { Ink, Chalk, Crimson, Azure, Emerald };
		inline constexpr const char* Names[] = { "Ink", "Chalk", "Crimson", "Azure", "Emerald" };

		constexpr FColor8 Get(EPaletteColor C) { return All[static_cast<int>(C)]; }
	}
}
