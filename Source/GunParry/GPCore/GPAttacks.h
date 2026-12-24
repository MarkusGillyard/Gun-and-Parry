// Copyright 2026-2027 Cinqic. All rights reserved.
// Pure C++ (no engine headers): built by the engine and by Tests/Core/run.sh.
//
// Which attack an enemy uses next, when it has more than one. Each attack says when it fits (how far
// the player is, which phase the enemy is in, how long since it was last used) and how much the enemy
// favors it; the chooser picks among those that fit, by weight.
//
// The pick is not random: it comes from the enemy's seed and how many attacks it has made, so a wave
// replayed after a death meets the same Boss (section 9: a run must replay the same). And it is fair:
// every attack passed over gains weight until it is used, so no Boss leaves one out or leans on one by
// bad luck.
//
// An attack may lead straight into another (Then): once queued, that is what comes next, unless the
// first is parried (Cancel).
//
// The idea of an attack list with ranges, weights, cooldowns and phases is from the Open Soulslike
// Framework (Docs/LICENSES.md); the code is our own.
#pragma once

#include <cstdint>

namespace GP::Attacks
{
	struct FAttack
	{
		double MinRange = 0.0; // cm to the player
		double MaxRange = 0.0;
		double Weight = 1.0;   // 0 never
		double Cooldown = 0.0; // seconds from choosing it until it may be chosen again
		int FirstPhase = 1;
		int LastPhase = 1;
		int After = 0;         // only once the enemy has made this many attacks (a new trick is never the opener)
		int Then = -1;         // the attack it leads straight into, by its place in the list, or -1
	};

	// A well-mixed number in [0, 1) for the Nth choice of a seed (splitmix64).
	inline double Roll(std::uint64_t Seed, std::uint64_t N)
	{
		std::uint64_t X = Seed * 0x9E3779B97F4A7C15ull + (N + 1) * 0xD1B54A32D192ED03ull;
		X = (X ^ (X >> 30)) * 0xBF58476D1CE4E5B9ull;
		X = (X ^ (X >> 27)) * 0x94D049BB133111EBull;
		X ^= X >> 31;
		return static_cast<double>(X >> 11) / 9007199254740992.0; // 2^53
	}

	class FChooser
	{
	public:
		static constexpr int MaxAttacks = 8;
		static constexpr int MostPassed = 4; // passed over this often while it fitted, an attack comes next

		void Reset(std::uint64_t InSeed)
		{
			Seed = InSeed;
			Made = 0;
			Queued = -1;
			for (int Index = 0; Index < MaxAttacks; ++Index)
			{
				ReadyAt[Index] = -1.0e18;
				Passed[Index] = 0;
			}
		}

		// The next choice will be this one, if it comes by Until: the second half of a pair.
		void Queue(int Index, double Until)
		{
			Queued = Index;
			QueuedUntil = Until;
		}
		void Cancel() { Queued = -1; }
		bool HasQueued(double Now) const { return Queued >= 0 && Now <= QueuedUntil; }

		bool Fits(const FAttack& Attack, int Index, double Distance, int Phase, double Now) const
		{
			return Index < MaxAttacks && Attack.Weight > 0.0 && Distance >= Attack.MinRange && Distance <= Attack.MaxRange
				&& Phase >= Attack.FirstPhase && Phase <= Attack.LastPhase && Made >= Attack.After && Now >= ReadyAt[Index];
		}

		bool AnyFits(const FAttack* List, int Count, double Distance, int Phase, double Now) const
		{
			if (HasQueued(Now))
			{
				return true;
			}
			for (int Index = 0; Index < Count; ++Index)
			{
				if (Fits(List[Index], Index, Distance, Phase, Now))
				{
					return true;
				}
			}
			return false;
		}

		// An attack's weight now: its own, and half as much again for each time it fitted and was passed over.
		double WeightNow(const FAttack& Attack, int Index) const { return Attack.Weight * (1.0 + 0.5 * Passed[Index]); }

		// The attack to make now (its place in the list), or -1 if none fits. Choosing starts its cooldown.
		int Choose(const FAttack* List, int Count, double Distance, int Phase, double Now)
		{
			if (HasQueued(Now) && Queued < Count)
			{
				const int Second = Queued;
				Queued = -1;
				++Made;
				ReadyAt[Second] = Now + List[Second].Cooldown;
				Passed[Second] = 0;
				return Second;
			}
			Queued = -1;
			double Total = 0.0;
			for (int Index = 0; Index < Count; ++Index)
			{
				Total += Fits(List[Index], Index, Distance, Phase, Now) ? WeightNow(List[Index], Index) : 0.0;
			}
			if (Total <= 0.0)
			{
				return -1;
			}
			double Left = Roll(Seed, static_cast<std::uint64_t>(Made)) * Total;
			int Chosen = -1, Last = -1;
			for (int Index = 0; Index < Count; ++Index)
			{
				// Passed over often enough, it simply comes next.
				if (Fits(List[Index], Index, Distance, Phase, Now) && Passed[Index] >= MostPassed)
				{
					Chosen = Index;
					break;
				}
			}
			for (int Index = 0; Index < Count && Chosen < 0; ++Index)
			{
				if (Fits(List[Index], Index, Distance, Phase, Now))
				{
					Last = Index; // the last that fits, should rounding leave a crumb
					Left -= WeightNow(List[Index], Index);
					if (Left < 0.0)
					{
						Chosen = Index;
					}
				}
			}
			Chosen = Chosen < 0 ? Last : Chosen;
			for (int Index = 0; Index < Count; ++Index)
			{
				Passed[Index] = Index == Chosen ? 0 : Passed[Index] + (Fits(List[Index], Index, Distance, Phase, Now) ? 1 : 0);
			}
			++Made;
			ReadyAt[Chosen] = Now + List[Chosen].Cooldown;
			return Chosen;
		}

		int GetMade() const { return Made; }

	private:
		std::uint64_t Seed = 0;
		int Made = 0;
		int Queued = -1;
		double QueuedUntil = 0.0;
		int Passed[MaxAttacks] = {};
		double ReadyAt[MaxAttacks] = {-1.0e18, -1.0e18, -1.0e18, -1.0e18, -1.0e18, -1.0e18, -1.0e18, -1.0e18};
	};

	// A lunge's spring: it stops this far from the player (body to body, cm).
	inline constexpr double SpringStop = 140.0;

	// How fast to spring from Distance to strike in Left seconds (cm/s): just far enough to arrive, and
	// never further than it could from Range, the furthest it starts from. So a player who has already
	// run out of range is not caught by a longer leap.
	inline double SpringSpeed(double Distance, double Range, double Left)
	{
		const double Most = Range > SpringStop ? Range - SpringStop : 0.0;
		const double Need = Distance - SpringStop;
		return (Need < 0.0 ? 0.0 : Need > Most ? Most : Need) / (Left < 0.02 ? 0.02 : Left);
	}
}
