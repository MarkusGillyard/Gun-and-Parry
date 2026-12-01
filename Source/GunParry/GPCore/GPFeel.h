// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

// Engine-free math for how the game feels in the hand: springs for the first-person arms and the
// camera, the footstep rhythm, and the shape of the reload. Tested by Tests/Core.
//
// Why springs: a pose that jumps straight to its target reads as robotic. A spring gets there
// fast, carries a little momentum and settles, which is how arms and heads really move. Every
// motion in the hands (raise, recoil, sway, landing) is a target or a kick on a spring.

#include <algorithm>
#include <cmath>

namespace GP::Feel
{
	inline constexpr double Pi = 3.14159265358979323846;

	/**
	 * A damped spring toward a target. Frequency is in hertz (how fast it gets there); Damping 1 is
	 * critical (no overshoot), below 1 overshoots and settles, which reads as weight.
	 * Kick adds velocity for impulses (recoil, landing). Steps in small pieces, so a long frame
	 * cannot make it explode.
	 */
	struct FSpring
	{
		double Value = 0.0;
		double Velocity = 0.0;

		void Step(double Target, double Dt, double Frequency, double Damping)
		{
			const double Omega = 2.0 * Pi * Frequency;
			const double MaxStep = 1.0 / 480.0;
			Dt = std::clamp(Dt, 0.0, 0.25);
			while (Dt > 0.0)
			{
				const double H = std::min(Dt, MaxStep);
				const double Accel = Omega * Omega * (Target - Value) - 2.0 * Damping * Omega * Velocity;
				Velocity += Accel * H; // semi-implicit Euler: velocity first, then position
				Value += Velocity * H;
				Dt -= H;
			}
		}

		void Kick(double DeltaVelocity) { Velocity += DeltaVelocity; }
		void Reset(double InValue = 0.0) { Value = InValue; Velocity = 0.0; }
	};

	/**
	 * The footstep rhythm while running. Phase runs 0..2 pi over two steps (one stride); a step lands
	 * at every half turn. Amount fades in and out with speed so the bob never pops.
	 */
	struct FStride
	{
		double Phase = 0.0;
		double Amount = 0.0;

		/** Returns true on the frame a foot lands. */
		bool Step(double GroundSpeed, bool bGrounded, double Dt, double StepLength, double TopSpeed)
		{
			const double Wanted = bGrounded ? std::clamp(GroundSpeed / std::max(1.0, TopSpeed), 0.0, 1.0) : 0.0;
			// Fades in over about 0.15 s, out over 0.1 s.
			const double Rate = Wanted > Amount ? 7.0 : 10.0;
			Amount += (Wanted - Amount) * std::min(1.0, Rate * Dt);
			if (!bGrounded || GroundSpeed < 30.0)
			{
				return false;
			}
			const double Before = std::floor(Phase / Pi);
			Phase += Pi * GroundSpeed * Dt / std::max(1.0, StepLength);
			const double After = std::floor(Phase / Pi);
			if (Phase > 2000.0 * Pi)
			{
				Phase = std::fmod(Phase, 2.0 * Pi);
				return false;
			}
			return After > Before;
		}

		/** Side to side, one swing per stride (-1..1). */
		double Sway() const { return std::sin(Phase) * Amount; }
		/** Up and down, one dip per step (0 at the top of the step, -1 as the foot lands). */
		double Dip() const { return -0.5 * (1.0 - std::cos(2.0 * Phase)) * Amount; }
	};

	/** Smoothstep. */
	inline double Ease(double X)
	{
		X = std::clamp(X, 0.0, 1.0);
		return X * X * (3.0 - 2.0 * X);
	}

	/**
	 * The reload's shape over its time (0..1): the hand comes up to the face quickly, holds while
	 * the Shadow blows on the fingertip, and drops back in time for the next shot.
	 */
	inline double ReloadLift(double T)
	{
		if (T <= 0.0 || T >= 1.0)
		{
			return 0.0;
		}
		return Ease(T / 0.3) * Ease((1.0 - T) / 0.25);
	}

	/** The breath at the fingertip in the middle of the reload: a small shake, 0 outside it. */
	inline double ReloadBlow(double T)
	{
		if (T < 0.4 || T > 0.7)
		{
			return 0.0;
		}
		const double U = (T - 0.4) / 0.3;
		return std::sin(U * Pi) * std::sin(U * 6.0 * Pi);
	}

	/**
	 * How hard a landing feels (0..1.5) from the downward speed at touchdown, cm/s. A step off a
	 * kerb is nothing; a full bounce (about 760 cm/s) is 1.
	 */
	inline double LandingWeight(double FallSpeed)
	{
		return std::clamp((FallSpeed - 250.0) / 510.0, 0.0, 1.5);
	}
}
