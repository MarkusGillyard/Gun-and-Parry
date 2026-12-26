// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

// Engine-free rules for a body's weight: how it leans into a start and against a stop, how its knees give,
// and how its feet stay where they are planted while it turns on the spot. Shadows/GPShadowLook feeds it and
// Shadows/GPShadowAnim lays the result over whatever clip is playing. Tested by Tests/Core.

#include "GPFeel.h"

#include <algorithm>
#include <cmath>

namespace GP::Body
{
	/**
	 * Lean and knee bend from a change of speed. A body that sets off tips the way it goes before its feet
	 * have caught up, and one that stops rides back against it: what tells is the speed it has now against
	 * the speed it is used to, which follows a fifth of a second behind.
	 */
	struct FMomentum
	{
		double Used[2] = {0.0, 0.0}; // the velocity it is used to, ahead and right, cm/s
		Feel::FSpring Lean[2];       // degrees, ahead and right
		Feel::FSpring Sink;          // centimetres the hips drop

		static constexpr double DegreesPerSpeed = 0.017;
		static constexpr double MostLean = 13.0;
		static constexpr double SinkPerSpeed = 0.011;
		static constexpr double MostSink = 24.0;

		/** Share (0..1) is how much of it shows: a clip that already leans into its own move takes less. */
		void Step(double Ahead, double Right, double Share, double Dt)
		{
			const double Now[2] = {Ahead, Right};
			double Off[2];
			for (int I = 0; I < 2; ++I)
			{
				Used[I] += (Now[I] - Used[I]) * (1.0 - std::exp(-6.0 * std::max(0.0, Dt)));
				Off[I] = Now[I] - Used[I];
			}
			const double Size = std::sqrt(Off[0] * Off[0] + Off[1] * Off[1]);
			const double Angle = std::min(MostLean, Size * DegreesPerSpeed) * Share;
			for (int I = 0; I < 2; ++I)
			{
				Lean[I].Step(Size > 1.0 ? Off[I] / Size * Angle : 0.0, Dt, 3.2, 0.62);
			}
			Sink.Step(std::min(8.0, Size * SinkPerSpeed) * Share, Dt, 3.6, 0.55);
		}

		/** The knees give under a blow or a landing, by about this many centimetres, and push back up. */
		void Give(double Centimetres) { Sink.Kick(Centimetres * 2.0 * Feel::Pi * 3.6 * 1.75); }

		/** The hips never rise over a straight leg, and never drop into a squat. */
		double Drop() const { return std::clamp(Sink.Value, 0.0, MostSink); }

		void Reset()
		{
			*this = FMomentum();
		}
	};

	/**
	 * Feet that stay put while the body turns on the spot, and step round after it one at a time. Angles are
	 * degrees of each foot from where the clip has it, clockwise from above; index 0 is the left foot.
	 */
	struct FFootPlant
	{
		double Turned[2] = {0.0, 0.0};
		double Swing[2] = {-1.0, -1.0}; // 0..1 through a step, or -1 with the foot down
		double From[2] = {0.0, 0.0};

		static constexpr double StepAt = 38.0;    // a foot left this far behind steps
		static constexpr double FollowAt = 12.0;  // the other follows if it is at least this far
		static constexpr double Furthest = 80.0;  // no hip turns further: the foot is dragged along
		static constexpr double StepSeconds = 0.2;
		static constexpr double Height = 9.0;

		/** bStanding: on the ground and going nowhere. Otherwise the clip has the feet, and they go back to it. */
		void Step(double BodyTurn, bool bStanding, double Dt)
		{
			Dt = std::max(0.0, Dt);
			if (!bStanding)
			{
				for (int I = 0; I < 2; ++I)
				{
					Turned[I] *= std::exp(-14.0 * Dt);
					Swing[I] = -1.0;
				}
				return;
			}
			for (int I = 0; I < 2; ++I)
			{
				if (Swing[I] >= 0.0)
				{
					Swing[I] += Dt / StepSeconds;
					Turned[I] = From[I] * (1.0 - Feel::Ease(Swing[I]));
					if (Swing[I] >= 1.0)
					{
						Swing[I] = -1.0;
						Turned[I] = 0.0;
						// The other foot follows at once.
						const int Other = 1 - I;
						if (Swing[Other] < 0.0 && std::abs(Turned[Other]) > FollowAt)
						{
							Lift(Other);
						}
					}
				}
				else
				{
					Turned[I] = std::clamp(Turned[I] - BodyTurn, -Furthest, Furthest);
				}
			}
			if (Swing[0] < 0.0 && Swing[1] < 0.0 && std::max(std::abs(Turned[0]), std::abs(Turned[1])) > StepAt)
			{
				// The foot on the side it turns to goes first: turning right leaves the feet turned left.
				const int First = Turned[0] + Turned[1] < 0.0 ? 1 : 0;
				Lift(std::abs(Turned[First]) > FollowAt ? First : 1 - First);
			}
		}

		void Lift(int Foot)
		{
			Swing[Foot] = 0.0;
			From[Foot] = Turned[Foot];
		}

		/** How far a foot is off the ground in its step, cm. */
		double Raised(int Foot) const { return Swing[Foot] < 0.0 ? 0.0 : Height * std::sin(Feel::Pi * std::clamp(Swing[Foot], 0.0, 1.0)); }
		/** The hips stay between the feet and the chest. */
		double Hips() const { return 0.25 * (Turned[0] + Turned[1]); }
	};
}
