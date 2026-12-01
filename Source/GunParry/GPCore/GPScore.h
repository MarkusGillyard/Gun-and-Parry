// Copyright 2026-2027 Cinqic. All rights reserved.
// Pure C++ (no engine headers): built by the engine and by Tests/Core/run.sh.
//
// Score, combo and Shadow Rage accounting (First Direction sections 10 and 11).
//
//   points = (base + bonuses) x combo multiplier x Rage multiplier
//
// Combo: a kill adds 1 step, a parry 2; each step is +0.1x, up to 2.0x. It expires 5 s after the
// last kill or parry. A blocked hit removes 5 steps; taking damage halves the steps.
//
// Rage: charged by base points (before multipliers) earned outside Rage. The meter does not fill
// during Rage or for 1 s after it, and points beyond what the filling event needs are not banked,
// so Rage can never pay for Rage. Activated by the player; lasts 10 s, +1.5 s per Rage parry, at
// most 15 s. Its multiplier starts at 2x, +1x per 2 kills, +1x per Rage parry, capped at 5x.
//
// Wave-clear bonuses are never multiplied and never charge Rage.
#pragma once

#include <cmath>
#include <cstdint>

namespace GP::Score
{
	struct FParams
	{
		int ComboKillSteps = 1;
		int ComboParrySteps = 2;
		double ComboPerStep = 0.1;
		double ComboCap = 2.0;
		double ComboTimer = 5.0;
		int ComboBlockLoss = 5;
		double ComboDamageKeep = 0.5;

		int RageCharge = 1500;
		double RageLockoutAfter = 1.0;
		double RageDuration = 10.0;
		double RagePerRageParry = 1.5;
		double RageMaxDuration = 15.0;
		double RageMultiplierStart = 2.0;
		int RageKillsPerStep = 2;
		double RageMultiplierPerStep = 1.0;
		double RageMultiplierPerRageParry = 1.0;
		double RageMultiplierCap = 5.0;

		int ScoreParry = 50;
		int ScoreHeadshotKill = 50;
		int ScoreExtraParryKill = 100;
		int ScoreAirborneKill = 50;
		int ScoreWaveClearPerWave = 100;
	};

	struct FKill
	{
		int Base = 100;          // 100 Red, 150 Green, Boss 1000 + 250 per earlier Boss
		bool bHeadshot = false;  // a Finger Gun headshot kill (+50)
		bool bAirborne = false;  // the player was in the air (+50)
		bool bExtraFromParry = false; // a second or later kill from one parry window (+100)
	};

	class FState
	{
	public:
		explicit FState(const FParams& InParams = FParams()) : P(InParams) {}

		void Reset()
		{
			Score = 0;
			Steps = 0;
			ComboExpire = 0.0;
			Meter = 0;
			bRage = false;
			RageEnd = 0.0;
			LockoutUntil = 0.0;
			RageMult = 1.0;
			RageKills = 0;
			PeakCombo = 1.0;
			PeakRageMult = 1.0;
		}

		// Moves through combo expiry and the end of Rage due by Time.
		void Advance(double Time)
		{
			if (Steps > 0 && Time >= ComboExpire)
			{
				Steps = 0;
			}
			if (bRage && Time >= RageEnd)
			{
				bRage = false;
				RageMult = 1.0;
				LockoutUntil = RageEnd + P.RageLockoutAfter;
			}
		}

		double ComboMultiplier() const
		{
			const double Value = 1.0 + Steps * P.ComboPerStep;
			return Value < P.ComboCap ? Value : P.ComboCap;
		}
		double RageMultiplier() const { return bRage ? RageMult : 1.0; }

		// A kill. Returns the points scored.
		std::int64_t AddKill(double Time, const FKill& Kill)
		{
			Advance(Time);
			int Base = Kill.Base;
			Base += Kill.bHeadshot ? P.ScoreHeadshotKill : 0;
			Base += Kill.bAirborne ? P.ScoreAirborneKill : 0;
			Base += Kill.bExtraFromParry ? P.ScoreExtraParryKill : 0;
			const std::int64_t Points = Pay(Time, Base);
			AddSteps(Time, P.ComboKillSteps);
			if (bRage)
			{
				++RageKills;
				if (P.RageKillsPerStep > 0 && RageKills % P.RageKillsPerStep == 0)
				{
					RaiseRageMult(P.RageMultiplierPerStep);
				}
			}
			return Points;
		}

		// A successful parry (paid at the moment of the parry). bRageParry: the Rage parry fired.
		std::int64_t AddParry(double Time, bool bRageParry)
		{
			Advance(Time);
			const std::int64_t Points = Pay(Time, P.ScoreParry);
			AddSteps(Time, P.ComboParrySteps);
			if (bRage && bRageParry)
			{
				RaiseRageMult(P.RageMultiplierPerRageParry);
				const double Max = RageStart + P.RageMaxDuration;
				RageEnd = RageEnd + P.RagePerRageParry < Max ? RageEnd + P.RagePerRageParry : Max;
			}
			return Points;
		}

		// Wave clear: 100 x wave, never multiplied, never charges Rage.
		std::int64_t AddWaveClear(double Time, int Wave)
		{
			Advance(Time);
			const std::int64_t Points = static_cast<std::int64_t>(Wave) * P.ScoreWaveClearPerWave;
			Score += Points;
			return Points;
		}

		void OnBlockedHit(double Time)
		{
			Advance(Time);
			Steps = Steps > P.ComboBlockLoss ? Steps - P.ComboBlockLoss : 0;
		}

		void OnDamaged(double Time)
		{
			Advance(Time);
			Steps = static_cast<int>(std::floor(Steps * P.ComboDamageKeep));
		}

		bool CanActivateRage(double Time)
		{
			Advance(Time);
			return !bRage && Meter >= P.RageCharge;
		}

		bool ActivateRage(double Time)
		{
			if (!CanActivateRage(Time))
			{
				return false;
			}
			bRage = true;
			RageStart = Time;
			RageEnd = Time + P.RageDuration;
			RageMult = P.RageMultiplierStart;
			RageKills = 0;
			Meter = 0;
			if (RageMult > PeakRageMult) PeakRageMult = RageMult;
			return true;
		}

		std::int64_t GetScore() const { return Score; }
		int GetSteps() const { return Steps; }
		int GetMeter() const { return Meter; }
		/** Stress tests only (-GPRageAlways): a full meter. */
		void FillMeter() { if (!bRage) Meter = P.RageCharge; }
		double GetMeterFraction() const { return P.RageCharge > 0 ? static_cast<double>(Meter) / P.RageCharge : 0.0; }
		bool IsRage() const { return bRage; }
		double GetRageEnd() const { return RageEnd; }
		double GetComboExpire() const { return ComboExpire; }
		double GetPeakCombo() const { return PeakCombo; }
		double GetPeakRageMult() const { return PeakRageMult; }
		const FParams& GetParams() const { return P; }

	private:
		std::int64_t Pay(double Time, int Base)
		{
			const std::int64_t Points = static_cast<std::int64_t>(std::llround(Base * ComboMultiplier() * RageMultiplier()));
			Score += Points;
			// Rage charges from base points earned outside Rage and outside the lockout, and never
			// beyond full: the excess of the filling event is not banked.
			if (!bRage && Time >= LockoutUntil)
			{
				const int Room = P.RageCharge - Meter;
				Meter += Base < Room ? Base : Room;
			}
			return Points;
		}

		void AddSteps(double Time, int Count)
		{
			Steps += Count;
			ComboExpire = Time + P.ComboTimer;
			if (ComboMultiplier() > PeakCombo) PeakCombo = ComboMultiplier();
		}

		void RaiseRageMult(double By)
		{
			RageMult = RageMult + By < P.RageMultiplierCap ? RageMult + By : P.RageMultiplierCap;
			if (RageMult > PeakRageMult) PeakRageMult = RageMult;
		}

		FParams P;
		std::int64_t Score = 0;
		int Steps = 0;
		double ComboExpire = 0.0;
		int Meter = 0;
		bool bRage = false;
		double RageStart = 0.0;
		double RageEnd = 0.0;
		double LockoutUntil = 0.0;
		double RageMult = 1.0;
		int RageKills = 0;
		double PeakCombo = 1.0;
		double PeakRageMult = 1.0;
	};
}
