// Copyright 2026-2027 Cinqic. All rights reserved.
// Pure C++ (no engine headers): built by the engine and by Tests/Core/run.sh.
//
// The ten achievements of First Direction Appendix B. The tracker is fed the run's events and
// returns, from each call, a bit mask of the achievements that call unlocked for the first time.
// Unlocked achievements are kept in the profile (records.json); the game is offline only. Per-run counts (Empty Hands, Bounce House) reset with every run and
// retry; Untouchable is judged per wave, and waves overlap (the next rises while the last few
// Shadows of the one before are still alive), so a hit spoils every wave open at that moment.
#pragma once

#include <cstdint>
#include <map>

namespace GP::Achievements
{
	enum class EId
	{
		ToFight,        // your first parry
		ReturnToSender, // kill a Shadow with a counter
		TwoFaced,       // defeat a Boss
		ShadowRage,     // activate Shadow Rage
		FiveAlive,      // reach the 5x Rage multiplier
		EmptyHands,     // kill 5 Shadows with counters while out of ammo, in one run
		DoubleTap,      // parry both of a Boss's twin shots in one window
		BounceHouse,    // 10 airborne kills in one run
		Untouchable,    // clear a wave of 8 or more without taking damage
		Wave20,         // reach wave 20
		Count
	};
	constexpr int AchievementCount = static_cast<int>(EId::Count);
	constexpr uint32_t AllBits = (1u << AchievementCount) - 1u;

	constexpr uint32_t Bit(EId Id) { return 1u << static_cast<int>(Id); }

	inline const char* Name(EId Id)
	{
		switch (Id)
		{
		case EId::ToFight: return "TO FIGHT";
		case EId::ReturnToSender: return "RETURN TO SENDER";
		case EId::TwoFaced: return "TWO-FACED";
		case EId::ShadowRage: return "SHADOW RAGE";
		case EId::FiveAlive: return "FIVE ALIVE";
		case EId::EmptyHands: return "EMPTY HANDS";
		case EId::DoubleTap: return "DOUBLE TAP";
		case EId::BounceHouse: return "BOUNCE HOUSE";
		case EId::Untouchable: return "UNTOUCHABLE";
		case EId::Wave20: return "WAVE 20";
		default: return "";
		}
	}

	inline const char* Description(EId Id)
	{
		switch (Id)
		{
		case EId::ToFight: return "YOUR FIRST PARRY";
		case EId::ReturnToSender: return "KILL A SHADOW WITH A COUNTER";
		case EId::TwoFaced: return "DEFEAT A BOSS";
		case EId::ShadowRage: return "ACTIVATE SHADOW RAGE";
		case EId::FiveAlive: return "REACH THE 5X RAGE MULTIPLIER";
		case EId::EmptyHands: return "5 COUNTER KILLS WITH NO AMMO IN ONE RUN";
		case EId::DoubleTap: return "PARRY BOTH OF A BOSS'S TWIN SHOTS IN ONE WINDOW";
		case EId::BounceHouse: return "10 AIRBORNE KILLS IN ONE RUN";
		case EId::Untouchable: return "CLEAR A WAVE OF 8 OR MORE UNHURT";
		case EId::Wave20: return "REACH WAVE 20";
		default: return "";
		}
	}

	constexpr int EmptyHandsKills = 5;
	constexpr int BounceHouseKills = 10;
	constexpr int UntouchableWaveSize = 8;
	constexpr int Wave20Number = 20;
	constexpr double FiveAliveMultiplier = 5.0;

	enum class EKind { Red, Green, Boss };

	struct FTracker
	{
		uint32_t Unlocked = 0; // saved

		/** A new run or a retry: the per-run counts start again. */
		void BeginRun()
		{
			EmptyCounterKills = 0;
			AirborneKills = 0;
			OpenWaves.clear();
			TwinSource = 0;
			TwinPress = -1.0;
			TwinParries = 0;
		}

		/**
		 * A parry. For a Boss's phase-two shot, BossId names the Boss (any non-zero value) and
		 * PressTime the Defend press that parried it: two such parries from the same Boss on the
		 * same press are both twin shots in one window.
		 */
		uint32_t OnParry(bool bBossTwinShot = false, uint64_t BossId = 0, double PressTime = 0.0)
		{
			uint32_t New = Unlock(EId::ToFight);
			if (bBossTwinShot && BossId != 0)
			{
				if (BossId == TwinSource && PressTime == TwinPress)
				{
					++TwinParries;
				}
				else
				{
					TwinSource = BossId;
					TwinPress = PressTime;
					TwinParries = 1;
				}
				if (TwinParries >= 2)
				{
					New |= Unlock(EId::DoubleTap);
				}
			}
			return New;
		}

		uint32_t OnKill(EKind Kind, bool bCounter, bool bOutOfAmmo, bool bAirborne)
		{
			uint32_t New = 0;
			if (bCounter)
			{
				New |= Unlock(EId::ReturnToSender);
				if (bOutOfAmmo && ++EmptyCounterKills >= EmptyHandsKills)
				{
					New |= Unlock(EId::EmptyHands);
				}
			}
			if (Kind == EKind::Boss)
			{
				New |= Unlock(EId::TwoFaced);
			}
			if (bAirborne && ++AirborneKills >= BounceHouseKills)
			{
				New |= Unlock(EId::BounceHouse);
			}
			return New;
		}

		uint32_t OnRageStarted() { return Unlock(EId::ShadowRage); }

		uint32_t OnRageMultiplier(double Multiplier)
		{
			return Multiplier >= FiveAliveMultiplier ? Unlock(EId::FiveAlive) : 0u;
		}

		/** A wave starts with Size Shadows in it (all of its spawns, not just those alive at once). */
		uint32_t OnWaveStarted(int Wave, int Size)
		{
			OpenWaves[Wave] = FWaveState{Size, false};
			return Wave >= Wave20Number ? Unlock(EId::Wave20) : 0u;
		}

		void OnDamaged()
		{
			for (auto& Pair : OpenWaves)
			{
				Pair.second.bHurt = true;
			}
		}

		uint32_t OnWaveCleared(int Wave)
		{
			const auto Found = OpenWaves.find(Wave);
			if (Found == OpenWaves.end())
			{
				return 0;
			}
			const FWaveState State = Found->second;
			OpenWaves.erase(Found);
			return State.Size >= UntouchableWaveSize && !State.bHurt ? Unlock(EId::Untouchable) : 0u;
		}

		bool Has(EId Id) const { return (Unlocked & Bit(Id)) != 0; }
		int CountUnlocked() const
		{
			int N = 0;
			for (int Index = 0; Index < AchievementCount; ++Index)
			{
				N += (Unlocked >> Index) & 1u;
			}
			return N;
		}

		int EmptyCounterKills = 0;
		int AirborneKills = 0;

	private:
		uint32_t Unlock(EId Id)
		{
			const uint32_t B = Bit(Id);
			if (Unlocked & B)
			{
				return 0;
			}
			Unlocked |= B;
			return B;
		}

		struct FWaveState
		{
			int Size = 0;
			bool bHurt = false;
		};
		std::map<int, FWaveState> OpenWaves;
		uint64_t TwinSource = 0;
		double TwinPress = -1.0;
		int TwinParries = 0;
	};
}
