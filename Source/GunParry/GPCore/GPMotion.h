// Copyright 2026-2027 Cinqic. All rights reserved.

#pragma once

// Engine-free motion analysis for the motion check (-GPMotion=, Debug/GPMotionProbe): finds pops,
// the single-frame jumps that read as jerky or robotic (a pose that snaps, a clip that cuts, a
// spring that explodes). Tested by Tests/Core.
//
// A point is sampled every frame (a fingertip, a Shadow's head). Its speed each frame is compared
// with the frames on either side: smooth motion, however fast, changes speed gradually; a pop is
// one frame far faster than both neighbours. Speeds, not distances, so a long frame is not a pop.

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

namespace GP::Motion
{
	struct FSample
	{
		double X = 0.0, Y = 0.0, Z = 0.0; // centimetres
		double Dt = 0.0;                  // seconds since the previous sample (0 for the first)
		int Tag = -1;                     // what was playing (a clip index), for the report
		bool bImpulse = false;            // an intended kick landed this frame (a shot, a hit)
	};

	struct FPop
	{
		int Index = 0;        // the sample that arrived with the jump
		double Jump = 0.0;    // its movement, cm
		double Ratio = 0.0;   // its speed over its neighbours' mean speed
	};

	struct FParams
	{
		double MinJump = 1.0;     // cm in one frame: anything smaller is invisible
		double MinRatio = 4.0;    // this many times faster than the frames around it
		double MinDt = 1e-4;      // frames shorter than this (a frozen world) are skipped
		int ImpulseFrames = 3;    // after an intended kick, this many samples may jump
	};

	inline double Distance(const FSample& A, const FSample& B)
	{
		return std::sqrt((A.X - B.X) * (A.X - B.X) + (A.Y - B.Y) * (A.Y - B.Y) + (A.Z - B.Z) * (A.Z - B.Z));
	}

	/**
	 * The pops in a track, in order. Two shapes count:
	 * - a cut: one frame far faster than the frames on both sides (a pose that jumps and stays);
	 * - a spike: a jump straight back the next frame (a pose that flickers for one frame).
	 * Jumps right after an intended kick (bImpulse) are left alone: a recoil is meant to snap.
	 */
	inline std::vector<FPop> FindPops(const std::vector<FSample>& Track, const FParams& P = FParams())
	{
		struct FStep { int Index; double Jump; double Speed; double DX, DY, DZ; };
		std::vector<FStep> Steps;
		for (size_t I = 1; I < Track.size(); ++I)
		{
			if (Track[I].Dt < P.MinDt)
			{
				continue; // a frozen frame (hit-stop): no time passed, nothing to judge
			}
			const double DX = Track[I].X - Track[I - 1].X, DY = Track[I].Y - Track[I - 1].Y, DZ = Track[I].Z - Track[I - 1].Z;
			const double Jump = std::sqrt(DX * DX + DY * DY + DZ * DZ);
			Steps.push_back({static_cast<int>(I), Jump, Jump / Track[I].Dt, DX, DY, DZ});
		}
		const auto Intended = [&Track, &P](int Index)
		{
			for (int K = std::max(0, Index - P.ImpulseFrames); K <= Index; ++K)
			{
				if (Track[K].bImpulse) return true;
			}
			return false;
		};
		std::vector<FPop> Pops;
		for (size_t I = 1; I + 1 < Steps.size(); ++I)
		{
			const FStep& S = Steps[I];
			if (S.Jump < P.MinJump || Intended(S.Index))
			{
				continue;
			}
			const FStep& Next = Steps[I + 1];
			// A spike: the next frame comes almost exactly back.
			const double BackX = S.DX + Next.DX, BackY = S.DY + Next.DY, BackZ = S.DZ + Next.DZ;
			const bool bReturns = Next.Jump >= P.MinJump && std::sqrt(BackX * BackX + BackY * BackY + BackZ * BackZ) < 0.35 * S.Jump;
			if (bReturns && I + 2 < Steps.size())
			{
				const double Around = 0.5 * (Steps[I - 1].Speed + Steps[I + 2].Speed);
				const double Ratio = S.Speed / std::max(Around, 1e-3);
				if (Ratio >= P.MinRatio)
				{
					Pops.push_back({S.Index, S.Jump, Ratio});
					++I; // the return is part of the same pop
					continue;
				}
			}
			// A cut: far faster than both neighbours.
			const double Around = 0.5 * (Steps[I - 1].Speed + Next.Speed);
			const double Ratio = S.Speed / std::max(Around, 1e-3);
			if (Ratio >= P.MinRatio)
			{
				Pops.push_back({S.Index, S.Jump, Ratio});
			}
		}
		return Pops;
	}

	/** The Nth percentile (0..1) of the per-frame speeds, cm/s: how lively a track is overall. */
	inline double SpeedPercentile(const std::vector<FSample>& Track, double Fraction, const FParams& P = FParams())
	{
		std::vector<double> Speeds;
		for (size_t I = 1; I < Track.size(); ++I)
		{
			if (Track[I].Dt >= P.MinDt)
			{
				Speeds.push_back(Distance(Track[I], Track[I - 1]) / Track[I].Dt);
			}
		}
		if (Speeds.empty())
		{
			return 0.0;
		}
		std::sort(Speeds.begin(), Speeds.end());
		const size_t At = std::min(Speeds.size() - 1, static_cast<size_t>(std::ceil(Fraction * Speeds.size())) - (Fraction > 0.0 ? 1 : 0));
		return Speeds[At];
	}

	/**
	 * How hard a point's motion breaks as one clip gives way to another: the biggest change of velocity from one
	 * frame to the next, cm/s, over the first two frames of each new Tag. A body keeps its momentum, so this
	 * should be small; intended kicks are left out.
	 */
	inline std::vector<double> ChangeJolts(const std::vector<FSample>& Track, const FParams& P = FParams())
	{
		std::vector<double> Out;
		for (size_t I = 2; I + 1 < Track.size(); ++I)
		{
			if (Track[I].Tag == Track[I - 1].Tag)
			{
				continue;
			}
			double Most = -1.0;
			for (size_t K = I; K <= I + 1; ++K)
			{
				const FSample& A = Track[K - 2];
				const FSample& B = Track[K - 1];
				const FSample& C = Track[K];
				if (A.bImpulse || B.bImpulse || C.bImpulse)
				{
					Most = -1.0;
					break;
				}
				if (B.Dt < P.MinDt || C.Dt < P.MinDt)
				{
					continue;
				}
				const double X = (C.X - B.X) / C.Dt - (B.X - A.X) / B.Dt;
				const double Y = (C.Y - B.Y) / C.Dt - (B.Y - A.Y) / B.Dt;
				const double Z = (C.Z - B.Z) / C.Dt - (B.Z - A.Z) / B.Dt;
				Most = std::max(Most, std::sqrt(X * X + Y * Y + Z * Z));
			}
			if (Most >= 0.0)
			{
				Out.push_back(Most);
			}
		}
		return Out;
	}

	/** One frame of a foot while its body travels: where it is over the floor, and its height. */
	struct FFootSample
	{
		double X = 0.0, Y = 0.0; // the ball of the foot in the world, cm
		double Height = 0.0;     // above the floor, cm
		double Dt = 0.0;         // seconds since the previous sample (0 breaks the track)
		double BodySpeed = 0.0;  // the body's own speed over the floor, cm/s
		int Tag = -1;            // what was playing, for the report
	};

	struct FFootSlide
	{
		double PlantedTime = 0.0; // seconds with the foot down
		double Slid = 0.0;        // cm it moved over the floor while down
		double Travelled = 0.0;   // cm the body moved in that time
		int Plants = 0;           // how many times it came down

		/** 0 is a foot that stays where it lands; 1 is a foot carried along with the body. */
		double Share() const { return Travelled > 0.0 ? Slid / Travelled : 0.0; }
		double PerPlant() const { return Plants > 0 ? Slid / Plants : 0.0; }
		void Add(const FFootSlide& Other)
		{
			PlantedTime += Other.PlantedTime;
			Slid += Other.Slid;
			Travelled += Other.Travelled;
			Plants += Other.Plants;
		}
	};

	/**
	 * How much a foot skates: while it is down (at or under MaxHeight on both ends of a frame) it
	 * should not move at all, however fast the body goes.
	 */
	inline FFootSlide FootSlide(const std::vector<FFootSample>& Track, double MaxHeight, std::map<int, FFootSlide>* ByTag = nullptr, double MinDt = 1e-4)
	{
		FFootSlide Out;
		bool bDown = false;
		for (size_t I = 1; I < Track.size(); ++I)
		{
			const FFootSample& A = Track[I - 1];
			const FFootSample& B = Track[I];
			if (B.Dt < MinDt)
			{
				bDown = false; // a frozen frame, or the start of a new stretch of travel
				continue;
			}
			const bool bNow = A.Height <= MaxHeight && B.Height <= MaxHeight;
			if (bNow)
			{
				FFootSlide Step;
				Step.Plants = bDown ? 0 : 1;
				Step.PlantedTime = B.Dt;
				Step.Slid = std::hypot(B.X - A.X, B.Y - A.Y);
				Step.Travelled = B.BodySpeed * B.Dt;
				Out.Add(Step);
				if (ByTag)
				{
					(*ByTag)[B.Tag].Add(Step);
				}
			}
			bDown = bNow;
		}
		return Out;
	}
}
