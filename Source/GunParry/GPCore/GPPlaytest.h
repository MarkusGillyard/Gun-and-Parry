// Copyright 2026-2027 Cinqic. All rights reserved.
// Pure C++ (no engine headers): built by the engine and by Tests/Core/run.sh.
//
// The playtest summary: what one run was like, for tuning by evidence. It only watches; nothing here
// feeds back into play. UGPRunSubsystem samples it once a tick and tells it about kills and hits, and
// writes the result to this computer if the player turned PLAYTEST NOTES on. Times are game seconds,
// distances centimetres.
//
// One run, one summary: a run that has ended, was cancelled, or never began returns nothing from End,
// so a second ending event writes nothing. Turning the notes off throws the current run away.
//
// The question behind the "low" figures: when health or ammunition runs short, which Shadow dies next?
// Only a hint of what the player meant. The limits, said wherever the numbers are:
//   - A kill belongs to its finishing blow. A Boss worn down by the Finger Gun and finished by a
//     counter is a parry kill.
//   - The chance figure is the share of living Shadows that would have matched. It knows nothing of
//     distance, sight, health left or who was attacking, so beating it does not prove a choice.
//   - A parry kill says how it died, not who approached whom: Green Eyes are countered from afar.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <string>

namespace GP::Playtest
{
	inline constexpr int FormatVersion = 1;
	inline constexpr double LowHealth = 0.4;       // of full health: two Red Eye hits from death
	inline constexpr int LowAmmo = 17;             // one magazine, counting the reserve
	inline constexpr double StillSpeed = 100.0;    // slower than this is standing still (running is 950)
	inline constexpr double SpotRadius = 300.0;    // staying this close to one place is holding a spot

	enum class EKind { Red, Green, Boss, Unknown };
	enum class EMethod { FingerGun, Parry, RageShot, Other }; // Other: not the player's doing
	inline constexpr int KindCount = 3;            // the kinds that can be killed
	inline constexpr int MethodCount = 4;

	struct FSample
	{
		double Time = 0.0;
		double X = 0.0;
		double Y = 0.0;
		int Health = 0;
		int MaxHealth = 1;
		int Ammo = 0;                              // magazine and reserve
		int Alive[KindCount] = {0, 0, 0};
	};

	/**
	 * Spells of being short of one thing, each judged by the first kill made after it began. A kill at
	 * the very moment it began (the killing shot spent the ammunition) was not aimed at because of it.
	 * More broadly, a kill with the same time stamp as the first sample that saw the spell is not judged,
	 * whatever crossed the line. Events in one frame share a time, so their order cannot be told here:
	 * this is conservative sampling, leaving out what is unclear, not proof that no one chose. The spell
	 * then waits for the next kill. Recovering ends it unjudged. A recovery and relapse between two
	 * samples is not seen: it reads as one spell.
	 */
	struct FLow
	{
		int Spells = 0;
		int FirstKills = 0;                        // spells in which something was killed before recovery
		int Matched = 0;                           // ... and that kill gives back what was short
		double ExpectedByChance = 0.0;             // matches a random living target would have given
		int ByParry = 0;                           // first kills whose finishing blow was a parry counter
		double Seconds = 0.0;
		double Since = 0.0;
		bool bLow = false;
		bool bWaiting = false;                     // low, and nothing killed yet
	};

	struct FSummary
	{
		// Filled in by the caller when the run ends.
		std::string Version;
		std::string When;
		std::string Ending;
		int Ruleset = 0;
		int Wave = 0;
		long long Score = 0;
		bool bAssisted = false;

		double Seconds = 0.0;
		int Kills[KindCount][MethodCount] = {};
		int HitsTaken[KindCount + 1] = {};
		EKind KilledBy = EKind::Unknown;
		bool bDied = false;
		double Distance = 0.0;
		double StillSeconds = 0.0;
		double LongestSpot = 0.0;
		FLow Health;
		FLow Ammo;

		int KillsBy(EMethod Method) const
		{
			int Sum = 0;
			for (int Kind = 0; Kind < KindCount; ++Kind)
			{
				Sum += Kills[Kind][static_cast<int>(Method)];
			}
			return Sum;
		}
		int KillsOf(EKind Kind) const
		{
			int Sum = 0;
			for (int Method = 0; Kind != EKind::Unknown && Method < MethodCount; ++Method)
			{
				Sum += Kills[static_cast<int>(Kind)][Method];
			}
			return Sum;
		}
		int TotalKills() const { return KillsOf(EKind::Red) + KillsOf(EKind::Green) + KillsOf(EKind::Boss); }
		int TotalHits() const
		{
			int Sum = 0;
			for (int Hits : HitsTaken)
			{
				Sum += Hits;
			}
			return Sum;
		}
	};

	class FTracker
	{
	public:
		/** bOn: the player's setting. Off, the run is never recorded, even if it is turned on midway. */
		void Begin(double Time, bool bOn)
		{
			S = FSummary();
			Last = FSample();
			Start = Time;
			bActive = bOn;
			bHasLast = false;
		}

		/** Turned off: what was recorded of this run is thrown away. */
		void Cancel() { bActive = false; }
		bool IsActive() const { return bActive; }

		/** Seconds since the last sample; -1 if there is none yet (a run over in the frame it began). */
		double Unsampled(double Time) const { return bHasLast ? std::max(0.0, Time - Last.Time) : -1.0; }

		/**
		 * Once a tick. OnKill samples again, so supplies and living Shadows are never read from an
		 * older moment.
		 */
		void Sample(const FSample& Now)
		{
			if (!bActive)
			{
				return;
			}
			if (!bHasLast)
			{
				SpotX = Now.X;
				SpotY = Now.Y;
				SpotSince = Now.Time;
			}
			else if (const double Step = Now.Time - Last.Time; Step <= 0.0)
			{
				// The same tick again: only supplies and the living can be news. The position stays, so
				// the next tick measures the whole way.
				UpdateLow(S.Health, Now.Health <= LowHealth * Now.MaxHealth, Now.Time);
				UpdateLow(S.Ammo, Now.Ammo <= LowAmmo, Now.Time);
				std::copy(std::begin(Now.Alive), std::end(Now.Alive), std::begin(Last.Alive));
				return;
			}
			else
			{
				const double Moved = std::hypot(Now.X - Last.X, Now.Y - Last.Y);
				S.Distance += Moved;
				S.StillSeconds += Moved / Step < StillSpeed ? Step : 0.0;
				S.Health.Seconds += S.Health.bLow ? Step : 0.0;
				S.Ammo.Seconds += S.Ammo.bLow ? Step : 0.0;
			}
			if (std::hypot(Now.X - SpotX, Now.Y - SpotY) > SpotRadius)
			{
				SpotX = Now.X;
				SpotY = Now.Y;
				SpotSince = Now.Time;
			}
			S.LongestSpot = std::max(S.LongestSpot, Now.Time - SpotSince);
			UpdateLow(S.Health, Now.Health <= LowHealth * Now.MaxHealth, Now.Time);
			UpdateLow(S.Ammo, Now.Ammo <= LowAmmo, Now.Time);
			Last = Now;
			bHasLast = true;
		}

		/**
		 * Now: the state at the kill, after the shot spent its ammunition and before the reward is paid,
		 * with the killed Shadow still among the living.
		 */
		void OnKill(const FSample& Now, EKind Kind, EMethod Method)
		{
			if (!bActive || Kind == EKind::Unknown)
			{
				return;
			}
			Sample(Now);
			++S.Kills[static_cast<int>(Kind)][static_cast<int>(Method)];
			if (Method != EMethod::Other)
			{
				Judge(S.Health, EKind::Red, Kind, Method);
				Judge(S.Ammo, EKind::Green, Kind, Method);
			}
		}

		void OnHit(EKind From)
		{
			if (bActive)
			{
				++S.HitsTaken[static_cast<int>(From)];
			}
		}

		/** The fatal hit, counted here and only here: call End next, and a later OnHit for it is ignored. */
		void OnDeath(EKind From)
		{
			if (bActive)
			{
				OnHit(From);
				S.bDied = true;
				S.KilledBy = From;
			}
		}

		/** The summary, once. False if there is no run to end: already ended, cancelled, or never on. */
		bool End(double Time, FSummary& Out)
		{
			if (!bActive)
			{
				return false;
			}
			bActive = false;
			S.Seconds = std::max(0.0, Time - Start);
			// From the last sample to the end (the game samples every unpaused tick, and logs this gap), being
			// low is assumed to go on. Distance, standing still and the longest spot stop at the last sample.
			const double Tail = std::max(0.0, Unsampled(Time));
			S.Health.Seconds += S.Health.bLow ? Tail : 0.0;
			S.Ammo.Seconds += S.Ammo.bLow ? Tail : 0.0;
			Out = S;
			return true;
		}

	private:
		static void UpdateLow(FLow& Low, bool bNow, double Time)
		{
			if (bNow && !Low.bLow)
			{
				++Low.Spells;
				Low.bWaiting = true;
				Low.Since = Time;
			}
			Low.bWaiting = Low.bWaiting && bNow;
			Low.bLow = bNow;
		}

		void Judge(FLow& Low, EKind Gives, EKind Killed, EMethod Method)
		{
			if (!Low.bWaiting || Last.Time <= Low.Since)
			{
				return;
			}
			Low.bWaiting = false;
			++Low.FirstKills;
			Low.Matched += Killed == Gives || Killed == EKind::Boss ? 1 : 0; // a Boss gives both
			Low.ByParry += Method == EMethod::Parry ? 1 : 0;
			const int Total = Last.Alive[0] + Last.Alive[1] + Last.Alive[2];
			const int Matching = Last.Alive[static_cast<int>(Gives)] + Last.Alive[static_cast<int>(EKind::Boss)];
			Low.ExpectedByChance += Total > 0 ? static_cast<double>(Matching) / Total : 0.0;
		}

		FSummary S;
		FSample Last;
		double Start = 0.0;
		double SpotX = 0.0;
		double SpotY = 0.0;
		double SpotSince = 0.0;
		bool bActive = false;
		bool bHasLast = false;
	};

	inline const char* KindName(EKind Kind)
	{
		switch (Kind)
		{
		case EKind::Red: return "Red Eye";
		case EKind::Green: return "Green Eye";
		case EKind::Boss: return "Boss";
		default: return "unknown";
		}
	}

	namespace Detail
	{
		// Always a decimal point, whatever the system's language is.
		inline std::string Num(double Value, int Decimals = 1)
		{
			char Buffer[64];
			std::snprintf(Buffer, sizeof(Buffer), "%.*f", Decimals, std::isfinite(Value) ? Value : 0.0);
			std::string Out = Buffer;
			std::replace(Out.begin(), Out.end(), ',', '.');
			return Out;
		}

		inline std::string Quote(const std::string& Text)
		{
			std::string Out = "\"";
			for (const char C : Text)
			{
				if (C == '"' || C == '\\')
				{
					Out += '\\';
				}
				Out += static_cast<unsigned char>(C) < 0x20 ? ' ' : C;
			}
			return Out + "\"";
		}

		inline std::string LowText(const char* What, const FLow& Low, const char* Gives)
		{
			std::string Out = std::string("Low on ") + What + ": " + std::to_string(Low.Spells) + " times, " + Num(Low.Seconds) + " s in all\n";
			if (Low.FirstKills > 0)
			{
				Out += "  first kill while low was " + std::string(Gives) + ": " + std::to_string(Low.Matched) + " of " + std::to_string(Low.FirstKills)
					+ " (picking any living Shadow at random: " + Num(Low.ExpectedByChance) + "); finished by a parry: " + std::to_string(Low.ByParry) + "\n";
			}
			return Out;
		}

		inline std::string LowJson(const FLow& Low)
		{
			return "{\"spells\":" + std::to_string(Low.Spells) + ",\"seconds\":" + Num(Low.Seconds, 2) + ",\"firstKills\":" + std::to_string(Low.FirstKills)
				+ ",\"matched\":" + std::to_string(Low.Matched) + ",\"expectedByChance\":" + Num(Low.ExpectedByChance, 3) + ",\"byParry\":" + std::to_string(Low.ByParry) + "}";
		}
	}

	/** For people: one short page. */
	inline std::string ToText(const FSummary& S)
	{
		using Detail::Num;
		const double Still = S.Seconds > 0.0 ? 100.0 * S.StillSeconds / S.Seconds : 0.0;
		const double Speed = S.Seconds > 0.0 ? S.Distance / 100.0 / S.Seconds : 0.0;
		std::string Out = "Gun & Parry " + S.Version + " playtest notes, " + S.When + "\n\n";
		Out += "Ended: " + S.Ending + (S.bDied ? std::string(" (last hit: ") + KindName(S.KilledBy) + ")" : std::string()) + ", wave " + std::to_string(S.Wave)
			+ ", " + Num(S.Seconds) + " s, " + std::to_string(S.Score) + " points" + (S.bAssisted ? ", assisted" : "") + "\n";
		Out += "Kills: " + std::to_string(S.TotalKills()) + " (Finger Gun " + std::to_string(S.KillsBy(EMethod::FingerGun)) + ", parry " + std::to_string(S.KillsBy(EMethod::Parry))
			+ ", Rage shots " + std::to_string(S.KillsBy(EMethod::RageShot)) + (S.KillsBy(EMethod::Other) ? ", other " + std::to_string(S.KillsBy(EMethod::Other)) : std::string()) + "; Red " + std::to_string(S.KillsOf(EKind::Red)) + ", Green " + std::to_string(S.KillsOf(EKind::Green))
			+ ", Boss " + std::to_string(S.KillsOf(EKind::Boss)) + ")\n";
		Out += "Hits taken: " + std::to_string(S.TotalHits()) + " (Red " + std::to_string(S.HitsTaken[0]) + ", Green " + std::to_string(S.HitsTaken[1])
			+ ", Boss " + std::to_string(S.HitsTaken[2]) + ")\n";
		Out += "Moved: " + Num(S.Distance / 100.0, 0) + " m (" + Num(Speed) + " m/s), standing still " + Num(Still, 0) + "% of the time, longest in one spot " + Num(S.LongestSpot) + " s\n";
		Out += Detail::LowText("health", S.Health, "a Red Eye or Boss");
		Out += Detail::LowText("ammo", S.Ammo, "a Green Eye or Boss");
		Out += "Kills go to the finishing blow. The random figure ignores distance, sight, health and who was attacking: a hint, not proof of a choice.\n";
		return Out;
	}

	/** For comparing runs: one line of JSON, no line break. */
	inline std::string ToJson(const FSummary& S)
	{
		using Detail::Num;
		using Detail::Quote;
		static const char* const Kinds[KindCount] = {"red", "green", "boss"};
		std::string Out = "{\"format\":" + std::to_string(FormatVersion) + ",\"version\":" + Quote(S.Version) + ",\"when\":" + Quote(S.When) + ",\"ruleset\":" + std::to_string(S.Ruleset)
			+ ",\"ending\":" + Quote(S.Ending) + ",\"killedBy\":" + (S.bDied ? Quote(KindName(S.KilledBy)) : std::string("null")) + ",\"assisted\":" + (S.bAssisted ? "true" : "false")
			+ ",\"wave\":" + std::to_string(S.Wave) + ",\"score\":" + std::to_string(S.Score) + ",\"seconds\":" + Num(S.Seconds, 2) + ",\"kills\":{";
		for (int Kind = 0; Kind < KindCount; ++Kind)
		{
			Out += std::string(Kind ? "," : "") + "\"" + Kinds[Kind] + "\":{\"fingerGun\":" + std::to_string(S.Kills[Kind][0]) + ",\"parry\":" + std::to_string(S.Kills[Kind][1])
				+ ",\"rageShot\":" + std::to_string(S.Kills[Kind][2]) + ",\"other\":" + std::to_string(S.Kills[Kind][3]) + "}";
		}
		Out += "},\"hitsTaken\":{\"red\":" + std::to_string(S.HitsTaken[0]) + ",\"green\":" + std::to_string(S.HitsTaken[1]) + ",\"boss\":" + std::to_string(S.HitsTaken[2])
			+ ",\"unknown\":" + std::to_string(S.HitsTaken[3]) + "},\"metres\":" + Num(S.Distance / 100.0, 1) + ",\"stillSeconds\":" + Num(S.StillSeconds, 2)
			+ ",\"longestSpotSeconds\":" + Num(S.LongestSpot, 2) + ",\"lowHealth\":" + Detail::LowJson(S.Health) + ",\"lowAmmo\":" + Detail::LowJson(S.Ammo) + "}";
		return Out;
	}
}
