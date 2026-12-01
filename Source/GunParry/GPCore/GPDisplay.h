// Copyright 2026-2027 Cinqic. All rights reserved.
// Pure C++ (no engine headers): built by the engine and by Tests/Core/run.sh.
//
// Display options (First Direction section 17): "Resolution · window mode · VSync · frame cap ·
// presets Low to Epic · render scale. No preset ever turns off eye glows, wind-ups or the
// five-color look", plus brightness under accessibility.
//
// Presets change only what the five-color look can spare: shadows, post-processing quality,
// textures, effects and shading. Anti-aliasing (forward shading with 4x MSAA) and view distance
// (so nothing in the arena is ever culled) stay at the top level in every preset. The color pass
// and the outline are post-process materials and run at every level.
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace GP::Display
{
	enum class EWindow
	{
		Fullscreen,
		Borderless, // always the desktop size
		Windowed,
	};
	constexpr int WindowCount = 3;

	inline const char* WindowName(EWindow Mode)
	{
		switch (Mode)
		{
		case EWindow::Fullscreen: return "FULLSCREEN";
		case EWindow::Borderless: return "BORDERLESS";
		default: return "WINDOWED";
		}
	}

	constexpr int PresetCount = 4;
	inline const char* PresetName(int Preset)
	{
		static const char* const Names[PresetCount] = {"LOW", "MEDIUM", "HIGH", "EPIC"};
		return Names[std::clamp(Preset, 0, PresetCount - 1)];
	}

	/** Unreal's scalability groups, 0 (low) to 3 (epic). */
	struct FLevels
	{
		int ViewDistance = 3;
		int AntiAliasing = 3;
		int Shadow = 3;
		int GlobalIllumination = 3;
		int Reflection = 3;
		int PostProcess = 3;
		int Texture = 3;
		int Effects = 3;
		int Foliage = 3;
		int Shading = 3;
		int Landscape = 3;
	};

	inline FLevels PresetLevels(int Preset)
	{
		const int L = std::clamp(Preset, 0, PresetCount - 1);
		FLevels Out;
		Out.Shadow = Out.GlobalIllumination = Out.Reflection = Out.PostProcess = L;
		Out.Texture = Out.Effects = Out.Foliage = Out.Shading = Out.Landscape = L;
		// Never lowered: the anti-aliasing and the view distance (eyes and wind-ups always visible).
		Out.AntiAliasing = 3;
		Out.ViewDistance = 3;
		return Out;
	}

	constexpr float MinRenderScale = 0.5f;
	constexpr float MaxRenderScale = 1.0f;
	inline float StepRenderScale(float Scale, int Direction)
	{
		const float Stepped = std::round((Scale + 0.05f * static_cast<float>(Direction)) * 20.f) / 20.f;
		return std::clamp(Stepped, MinRenderScale, MaxRenderScale);
	}

	constexpr float MinBrightness = 0.5f;
	constexpr float MaxBrightness = 1.5f;
	inline float StepBrightness(float Brightness, int Direction)
	{
		const float Stepped = std::round((Brightness + 0.05f * static_cast<float>(Direction)) * 20.f) / 20.f;
		return std::clamp(Stepped, MinBrightness, MaxBrightness);
	}
	/** Brightness as an exposure bias in stops: 100% is 0, 50% is -1, 150% about +0.58. */
	inline float BrightnessToStops(float Brightness)
	{
		return std::log2(std::clamp(Brightness, MinBrightness, MaxBrightness));
	}

	struct FSize
	{
		int X = 0;
		int Y = 0;
		bool operator==(const FSize&) const = default;
	};

	/**
	 * The resolutions offered: the desktop size first (stored as 0 x 0, "follow the desktop"), then
	 * the given modes, largest first, without duplicates, anything below 1280 x 720, or anything
	 * larger than the desktop.
	 */
	inline std::vector<FSize> ResolutionChoices(std::vector<FSize> Modes, FSize Desktop)
	{
		std::vector<FSize> Out{FSize{}};
		std::sort(Modes.begin(), Modes.end(), [](const FSize& A, const FSize& B) { return A.X != B.X ? A.X > B.X : A.Y > B.Y; });
		for (const FSize& Mode : Modes)
		{
			const bool bTooSmall = Mode.X < 1280 || Mode.Y < 720;
			const bool bTooBig = Desktop.X > 0 && (Mode.X > Desktop.X || Mode.Y > Desktop.Y);
			const bool bDesktop = Mode == Desktop;
			if (!bTooSmall && !bTooBig && !bDesktop && std::find(Out.begin(), Out.end(), Mode) == Out.end())
			{
				Out.push_back(Mode);
			}
		}
		return Out;
	}

	/** The next choice in a direction, stopping at the ends. A size not in the list starts from the desktop. */
	inline FSize StepResolution(const std::vector<FSize>& Choices, FSize Current, int Direction)
	{
		if (Choices.empty())
		{
			return FSize{};
		}
		const auto Found = std::find(Choices.begin(), Choices.end(), Current);
		const int Index = Found == Choices.end() ? 0 : static_cast<int>(Found - Choices.begin());
		// The list runs from the desktop size down, so "right" (+1) means a larger size.
		return Choices[static_cast<size_t>(std::clamp(Index - Direction, 0, static_cast<int>(Choices.size()) - 1))];
	}
}
