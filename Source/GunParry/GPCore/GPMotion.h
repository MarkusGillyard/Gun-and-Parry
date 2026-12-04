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
}
