// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

// Engine-free math for going from one clip to another without losing the body's momentum.
//
// A crossfade plays both clips at once and mixes them: a fist on its way out is dragged to a halt by the clip
// it leaves. Here only the new clip plays. What the body was off by when it began, and how fast that was
// changing, is laid over it and dies away, so every joint goes on moving as it was and curves into the new
// motion (the way David Bollo describes for Gears of War, "Inertialization", GDC 2018). Shadows/GPShadowAnim
// keeps one offset a joint; Tests/Core checks the curves.

#include <algorithm>
#include <cmath>

namespace GP::Blend
{
	/** How much of the offset itself is left, 1 to 0: it leaves and arrives at rest, without a jolt. */
	inline double Hold(double X)
	{
		X = std::clamp(X, 0.0, 1.0);
		return 1.0 + X * X * X * (-10.0 + X * (15.0 - 6.0 * X));
	}

	/** How far the offset's own speed still carries it, in blend lengths: starts at that speed, ends at nothing. */
	inline double Carry(double X)
	{
		X = std::clamp(X, 0.0, 1.0);
		return X * (1.0 + X * X * (-6.0 + X * (8.0 - 3.0 * X)));
	}

	/** An offset Elapsed seconds into a blend of Length: it began at Start, changing by Speed a second. */
	inline double Offset(double Start, double Speed, double Elapsed, double Length)
	{
		if (Length <= 0.0 || Elapsed >= Length)
		{
			return 0.0;
		}
		const double X = Elapsed / Length;
		return Start * Hold(X) + Speed * Length * Carry(X);
	}

	/** A speed (its size) no greater than Most, as a factor: a joint flung round carries on a little, not a turn. */
	inline double Limit(double Size, double Most)
	{
		return Size > Most ? Most / Size : 1.0;
	}
}
