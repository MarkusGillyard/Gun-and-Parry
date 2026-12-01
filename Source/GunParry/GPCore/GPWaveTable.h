// Copyright 2026-2027 Cinqic. All rights reserved.
// Pure C++ (no engine headers): built by the engine and by Tests/Core/run.sh.
//
// The wave table (First Direction section 9). Data/Waves.csv holds the hand-written rows; the game
// imports it into DT_Waves (Tools/editor/import_waves.py) and the core tests read the CSV directly.
// Waves past the last row follow the "20+" rule, whose numbers live in UGPTuning.
#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace GP::Waves
{
	inline constexpr int StandardCost = 1; // Red and Green Eyes cost 1 credit
	inline constexpr int BossCost = 4;

	struct FWave
	{
		int Wave = 0;
		int Bosses = 0;
		int Red = 0;
		int Green = 0;
		int MaxAlive = 0;
		int AttackSlots = 0;

		int Credits() const { return (Red + Green) * StandardCost + Bosses * BossCost; }
		int Standard() const { return Red + Green; }
	};

	struct FEndlessRule
	{
		int StandardCredits = 14;
		int BossEvery = 5;
		int BossesPerBossWave = 2;
		int MaxAlive = 12;
		int AttackSlots = 4;
	};

	// Splits standard credits into a Red-heavy (Red gets 60%, rounded) or Green-heavy mix.
	inline void SplitMix(int Standard, bool bRedHeavy, int& OutRed, int& OutGreen)
	{
		const int Heavy = (Standard * 6 + 5) / 10; // round(0.6 x n) for n >= 0
		OutRed = bRedHeavy ? Heavy : Standard - Heavy;
		OutGreen = Standard - OutRed;
	}

	// The wave for a 1-based wave number: a table row if there is one, else the endless rule.
	// Endless waves alternate Red-heavy (even) and Green-heavy (odd), with Bosses every BossEvery.
	inline FWave WaveFor(int Wave, const std::vector<FWave>& Table, const FEndlessRule& Rule)
	{
		for (const FWave& Row : Table)
		{
			if (Row.Wave == Wave)
			{
				return Row;
			}
		}
		FWave Out;
		Out.Wave = Wave;
		Out.Bosses = (Rule.BossEvery > 0 && Wave % Rule.BossEvery == 0) ? Rule.BossesPerBossWave : 0;
		SplitMix(Rule.StandardCredits, Wave % 2 == 0, Out.Red, Out.Green);
		Out.MaxAlive = Rule.MaxAlive;
		Out.AttackSlots = Rule.AttackSlots;
		return Out;
	}

	// Checks the rules every table must keep. Returns one line per problem; empty means valid.
	// TypeFloor: every wave has at least this share of each standard type (section 9: 30%).
	inline std::vector<std::string> Validate(const std::vector<FWave>& Table, float TypeFloor)
	{
		std::vector<std::string> Errors;
		if (Table.empty())
		{
			Errors.push_back("the wave table is empty");
			return Errors;
		}
		for (std::size_t Index = 0; Index < Table.size(); ++Index)
		{
			const FWave& W = Table[Index];
			const std::string Name = "wave " + std::to_string(W.Wave);
			if (W.Wave != static_cast<int>(Index) + 1)
			{
				Errors.push_back(Name + ": waves must be numbered 1, 2, 3... in order");
			}
			if (W.Red < 0 || W.Green < 0 || W.Bosses < 0)
			{
				Errors.push_back(Name + ": negative count");
			}
			if (W.Standard() < 1)
			{
				Errors.push_back(Name + ": needs at least one Red or Green Eye");
			}
			else
			{
				const float Floor = TypeFloor * static_cast<float>(W.Standard()) - 1e-4f;
				if (static_cast<float>(W.Red) < Floor || static_cast<float>(W.Green) < Floor)
				{
					Errors.push_back(Name + ": each standard type needs at least " +
						std::to_string(static_cast<int>(TypeFloor * 100.f + 0.5f)) + "% of the Shadows");
				}
			}
			if (W.MaxAlive < 1 || W.MaxAlive > 16)
			{
				Errors.push_back(Name + ": alive at once must be 1-16 (the Shadow pool holds 16)");
			}
			if (W.AttackSlots < 1 || W.AttackSlots > 8)
			{
				Errors.push_back(Name + ": attack slots must be 1-8");
			}
		}
		return Errors;
	}

	// Parses Data/Waves.csv: a header line, then Wave,Bosses,Red,Green,MaxAlive,AttackSlots,Notes.
	// Notes may be quoted. Returns false and sets OutError on the first malformed line.
	inline bool ParseCsv(const std::string& Text, std::vector<FWave>& OutTable, std::string& OutError)
	{
		OutTable.clear();
		std::size_t Pos = 0;
		int LineNumber = 0;
		while (Pos < Text.size())
		{
			std::size_t End = Text.find('\n', Pos);
			if (End == std::string::npos)
			{
				End = Text.size();
			}
			std::string Line = Text.substr(Pos, End - Pos);
			Pos = End + 1;
			++LineNumber;
			if (!Line.empty() && Line.back() == '\r')
			{
				Line.pop_back();
			}
			if (LineNumber == 1 || Line.empty())
			{
				continue; // header
			}
			int Fields[6] = {};
			std::size_t Cursor = 0;
			for (int Field = 0; Field < 6; ++Field)
			{
				bool bAny = false;
				int Value = 0;
				while (Cursor < Line.size() && Line[Cursor] >= '0' && Line[Cursor] <= '9')
				{
					Value = Value * 10 + (Line[Cursor] - '0');
					bAny = true;
					++Cursor;
				}
				const bool bSeparatorOk = Field == 5 ? (Cursor == Line.size() || Line[Cursor] == ',')
				                                     : (Cursor < Line.size() && Line[Cursor] == ',');
				if (!bAny || !bSeparatorOk)
				{
					OutError = "line " + std::to_string(LineNumber) + ": expected a whole number in column " + std::to_string(Field + 1);
					return false;
				}
				Fields[Field] = Value;
				++Cursor;
			}
			FWave W;
			W.Wave = Fields[0];
			W.Bosses = Fields[1];
			W.Red = Fields[2];
			W.Green = Fields[3];
			W.MaxAlive = Fields[4];
			W.AttackSlots = Fields[5];
			OutTable.push_back(W);
		}
		return true;
	}
}
