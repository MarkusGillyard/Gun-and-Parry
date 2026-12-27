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
	 * Feet that stay where they are planted, whatever the body does over them. The clip says where each foot
	 * should be; while it has the foot down, the foot stays on the spot it came down on, and when that spot is
	 * too far from where the clip wants it, the foot steps there. So a body that is pushed, turns on the spot,
	 * sets off or comes to rest takes steps instead of skating. Index 0 is the left foot. Places are world
	 * centimetres, angles degrees clockwise from above, for a body of size 1 (Shadows/GPShadowAnim scales them).
	 */
	struct FFootHold
	{
		enum class EFoot : int { Free, Down, Step };

		struct FFoot
		{
			EFoot State = EFoot::Free;
			double X = 0.0, Y = 0.0, Yaw = 0.0; // where it is held
			double OffX = 0.0, OffY = 0.0, OffYaw = 0.0; // how far it is from where the clip has it
			double FromX = 0.0, FromY = 0.0, FromYaw = 0.0; // the same as it began to step
			double Through = 0.0; // 0..1 of a step
			double Haste = 1.0;   // the further it was left behind, the quicker it steps
			double Raised = 0.0;  // centimetres higher than the clip has it
		};
		FFoot Feet[2];

		static constexpr double DownAt = 2.2;       // the ball of a foot this near the floor bears weight
		static constexpr double UpAt = 3.6;         // and here it no longer does
		static constexpr double Reach = 24.0;       // a foot this far from its place steps
		static constexpr double TurnReach = 38.0;   // or turned this far from it
		static constexpr double Follow = 0.35;      // the other foot follows a step if it is this share of the way there
		static constexpr double Furthest = 60.0;    // no leg trails further: the foot is dragged along
		static constexpr double FurthestTurn = 80.0;
		static constexpr double StepSeconds = 0.22;
		static constexpr double Settle = 11.0;      // how fast a lifted foot goes back to its clip, per second

		/** Where the clip has a foot now, and how high its ball is off the floor. */
		struct FWant
		{
			double X = 0.0, Y = 0.0, Yaw = 0.0, Height = 0.0;
		};

		static double Wrap(double Degrees)
		{
			const double A = std::fmod(Degrees, 360.0);
			return A > 180.0 ? A - 360.0 : A <= -180.0 ? A + 360.0 : A;
		}

		/** bHold: on the ground, in a clip whose feet mean what they do. Otherwise they go back to the clip. */
		void Step(const FWant (&Want)[2], bool bHold, double Dt)
		{
			if (Dt <= 0.0)
			{
				return;
			}
			for (int I = 0; I < 2; ++I)
			{
				FFoot& Foot = Feet[I];
				const FWant& To = Want[I];
				if (Foot.State == EFoot::Down)
				{
					// The clip has moved on under a foot that stays.
					Foot.OffX = Foot.X - To.X;
					Foot.OffY = Foot.Y - To.Y;
					Foot.OffYaw = Wrap(Foot.Yaw - To.Yaw);
					const double Far = std::hypot(Foot.OffX, Foot.OffY);
					if (Far > Furthest)
					{
						Foot.OffX *= Furthest / Far;
						Foot.OffY *= Furthest / Far;
					}
					Foot.OffYaw = std::clamp(Foot.OffYaw, -FurthestTurn, FurthestTurn);
					if (!bHold || To.Height > UpAt)
					{
						Foot.State = EFoot::Free;
					}
					Hold(Foot, To);
				}
				else if (Foot.State == EFoot::Step)
				{
					Foot.Through += Dt / StepSeconds * Foot.Haste;
					const double Left = 1.0 - Feel::Ease(Foot.Through);
					Foot.OffX = Foot.FromX * Left;
					Foot.OffY = Foot.FromY * Left;
					Foot.OffYaw = Foot.FromYaw * Left;
					// A short step barely clears the floor; a long one is lifted.
					const double Size = std::hypot(Foot.FromX, Foot.FromY) + 0.35 * std::abs(Foot.FromYaw);
					Foot.Raised = std::clamp(0.22 * Size, 2.5, 9.0) * std::sin(Feel::Pi * std::clamp(Foot.Through, 0.0, 1.0));
					if (Foot.Through >= 1.0)
					{
						Foot.Raised = 0.0;
						Foot.State = EFoot::Free;
						FFoot& Other = Feet[1 - I];
						if (Other.State == EFoot::Down && Strain(Other) > Follow)
						{
							Lift(Other);
						}
					}
					Hold(Foot, To);
				}
				if (Foot.State == EFoot::Free)
				{
					const double Keep = std::exp(-Settle * Dt);
					Foot.OffX *= Keep;
					Foot.OffY *= Keep;
					Foot.OffYaw *= Keep;
					Foot.Raised *= Keep;
					if (bHold && To.Height < DownAt)
					{
						Foot.State = EFoot::Down;
						Foot.Raised = 0.0;
					}
					Hold(Foot, To);
				}
			}
			if (Feet[0].State == EFoot::Down && Feet[1].State == EFoot::Down && std::max(Strain(Feet[0]), Strain(Feet[1])) > 1.0)
			{
				// Turning, the foot on the side it turns to goes first (turning right leaves the feet turned left);
				// otherwise the one left furthest behind.
				int First = Strain(Feet[0]) > Strain(Feet[1]) ? 0 : 1;
				if (std::abs(Strain(Feet[0]) - Strain(Feet[1])) < 0.2)
				{
					First = Feet[0].OffYaw + Feet[1].OffYaw < 0.0 ? 1 : 0;
				}
				Lift(Feet[First]);
			}
			else
			{
				// One foot in the air by the clip's own doing: the other may still have to be let go.
				for (FFoot& Foot : Feet)
				{
					const FFoot& Other = &Foot == &Feet[0] ? Feet[1] : Feet[0];
					// Pushed faster than one foot at a time can follow, the other leaves before the first is down.
					const bool bAlone = Other.State != EFoot::Step || (Other.Through > 0.5 && std::hypot(Foot.OffX, Foot.OffY) > 1.6 * Reach);
					if (Foot.State == EFoot::Down && bAlone && Strain(Foot) > 1.0)
					{
						Lift(Foot);
					}
				}
			}
		}

		/** How far a foot is from its place: past 1 it steps. */
		static double Strain(const FFoot& Foot)
		{
			return std::max(std::hypot(Foot.OffX, Foot.OffY) / Reach, std::abs(Foot.OffYaw) / TurnReach);
		}

		/** The hips stay between the feet and the chest: how far they lag behind a body that turns. */
		double Hips() const { return 0.25 * (Feet[0].OffYaw + Feet[1].OffYaw); }

		void Reset() { *this = FFootHold(); }

	private:
		static void Hold(FFoot& Foot, const FWant& To)
		{
			Foot.X = To.X + Foot.OffX;
			Foot.Y = To.Y + Foot.OffY;
			Foot.Yaw = Wrap(To.Yaw + Foot.OffYaw);
		}

		static void Lift(FFoot& Foot)
		{
			Foot.State = EFoot::Step;
			Foot.Through = 0.0;
			Foot.Haste = std::clamp(Strain(Foot), 1.0, 1.8);
			Foot.FromX = Foot.OffX;
			Foot.FromY = Foot.OffY;
			Foot.FromYaw = Foot.OffYaw;
		}
	};
}
