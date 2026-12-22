// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

// Engine-free rules for matching a body's legs to the way it is really moving.
//
// Shadows always face the player, whichever way they go, so one forward run cannot fit: backing off
// it looked like a moonwalk and circling it slid sideways. There is a clip for each quarter (run,
// sidestep left and right, backpedal); the nearest one plays, and the hips turn the rest of the way
// (Shadows/GPShadowAnim). Each clip carries its planted foot backward at a known speed, so playing
// it at body speed over clip speed keeps that foot still on the floor. Tested by Tests/Core.
//
// Angles are degrees clockwise from the way the body faces, as Unreal's yaw: 0 ahead, 90 right.

#include <algorithm>
#include <cmath>

namespace GP::Gait
{
	enum class EWay : int
	{
		Forward = 0,
		Right = 1,
		Back = 2,
		Left = 3
	};

	// The planted foot's speed in each clip at rate 1, cm/s. Tools/blender/shadow_anim.py (GAITS)
	// has the same numbers (Tests/Core compares them), and build_shadow.py measures the finished
	// clips against it.
	inline constexpr double RunSpeed = 280.0;
	inline constexpr double SideSpeed = 200.0;
	inline constexpr double BackSpeed = 210.0;

	/** An angle brought into (-180, 180]. */
	inline double Wrap(double Degrees)
	{
		double A = std::fmod(Degrees, 360.0);
		if (A > 180.0) A -= 360.0;
		if (A <= -180.0) A += 360.0;
		return A;
	}

	/** The way a clip travels, in degrees. */
	inline double Heading(EWay Way)
	{
		switch (Way)
		{
		case EWay::Right: return 90.0;
		case EWay::Back: return 180.0;
		case EWay::Left: return -90.0;
		default: return 0.0;
		}
	}

	/** How far the hips must turn from the clip's own way to point along Travel. */
	inline double HipTurn(double Travel, EWay Way)
	{
		return Wrap(Travel - Heading(Way));
	}

	/**
	 * The clip for a direction of travel. Runs forward up to 50 degrees off, backpedals within 50 of
	 * straight back, sidesteps between. The clip already playing keeps going 10 degrees past its
	 * edge, so a path along a boundary does not flicker between two clips.
	 */
	inline EWay Choose(double Travel, EWay Current, bool bMoving)
	{
		const auto Reach = [](EWay Way) { return Way == EWay::Forward || Way == EWay::Back ? 50.0 : 40.0; };
		if (bMoving && std::abs(HipTurn(Travel, Current)) <= Reach(Current) + 10.0)
		{
			return Current;
		}
		for (const EWay Way : {EWay::Forward, EWay::Back, EWay::Right, EWay::Left})
		{
			if (std::abs(HipTurn(Travel, Way)) <= Reach(Way))
			{
				return Way;
			}
		}
		return EWay::Forward;
	}

	inline double ClipSpeed(EWay Way)
	{
		return Way == EWay::Forward ? RunSpeed : Way == EWay::Back ? BackSpeed : SideSpeed;
	}

	/** The play rate that keeps the planted foot still: a bigger body (Scale) covers more per stride. */
	inline double Rate(double GroundSpeed, EWay Way, double Scale)
	{
		return std::clamp(GroundSpeed / (ClipSpeed(Way) * std::max(0.1, Scale)), 0.5, 6.0);
	}
}
