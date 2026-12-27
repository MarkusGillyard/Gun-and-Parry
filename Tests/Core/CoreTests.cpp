// Copyright 2026-2027 Cinqic. All rights reserved.
// Engine-free tests of Source/GunParry/GPCore. Run with Tests/Core/run.sh.
#include "GPAchievements.h"
#include "GPAttacks.h"
#include "GPBindings.h"
#include "GPDisplay.h"
#include "GPDefend.h"
#include "GPFeel.h"
#include "GPGait.h"
#include "GPGuard.h"
#include "GPMotion.h"
#include "GPPalette.h"
#include "GPPlaytest.h"
#include "GPBlend.h"
#include "GPBody.h"
#include "GPRules.h"
#include "GPScore.h"
#include "GPTuningDefaults.h"
#include "GPVersion.h"
#include "GPWaveTable.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace
{
	int Failures = 0;
	int Checks = 0;

	void Check(bool bOk, const std::string& What)
	{
		++Checks;
		if (!bOk)
		{
			++Failures;
			std::printf("FAIL %s\n", What.c_str());
		}
	}

	bool Near(double A, double B) { return std::fabs(A - B) < 1e-5; }

	std::string ReadFile(const std::string& Path)
	{
		std::ifstream In(Path, std::ios::binary);
		std::stringstream Buffer;
		Buffer << In.rdbuf();
		return Buffer.str();
	}

	void TestRules()
	{
		using namespace GP;
		using namespace GP::Rules;
		const float Per = Defaults::ComboPerStep, Cap = Defaults::ComboCap;
		Check(Near(ComboMultiplier(0, Per, Cap), 1.0), "combo starts at 1x");
		Check(Near(ComboMultiplier(5, Per, Cap), 1.5), "5 steps give 1.5x");
		Check(Near(ComboMultiplier(10, Per, Cap), 2.0), "10 steps reach the 2x cap");
		Check(Near(ComboMultiplier(25, Per, Cap), 2.0), "the combo never passes 2x");
		Check(Near(ComboMultiplier(-3, Per, Cap), 1.0), "negative steps count as none");
		Check(EventPoints(100, 1.f, 1.f) == 100, "a plain Red kill is 100 points");
		Check(EventPoints(100, 2.f, 5.f) == 1000, "the largest multiplier on one event is 10x");
		Check(EventPoints(150, 1.3f, 2.f) == 390, "Green kill at 1.3x combo in 2x Rage");
		Check(WaveClearPoints(7, Defaults::ScoreWaveClearPerWave) == 700, "wave clear is 100 x wave");
		const float P = Defaults::HealthScalePerWave, M = Defaults::HealthScaleMax;
		const int After = Defaults::HealthScaleAfterWave;
		Check(Near(ShadowHealthMultiplier(10, P, After, M), 1.0), "no health scaling up to wave 10");
		Check(Near(ShadowHealthMultiplier(11, P, After, M), 1.04), "+4% at wave 11");
		Check(Near(ShadowHealthMultiplier(35, P, After, M), 2.0), "+100% at wave 35");
		Check(Near(ShadowHealthMultiplier(60, P, After, M), 2.0), "health scaling caps at +100%");
		Check(BossHealth(1000, 100, 2) == 1200, "health per earlier Boss adds up");
		Check(BossHealth(Defaults::BossHealth, Defaults::BossHealthPerEarlierBoss, 2) == Defaults::BossHealth, "later Bosses do more, not take more");
		Check(Defaults::BossHealth >= 4 * (Defaults::CannonDamage + 5 * Defaults::BodyDamage), "a Boss lasts for at least four parries and their openings, so its moves are seen");
		Check(BossPoints(Defaults::ScoreBoss, Defaults::ScoreBossPerEarlier, 1) == 1250, "second Boss is worth 1250");
		Check(RulesetVersion >= 1, "ruleset version is set");
	}

	void TestDefaults()
	{
		using namespace GP::Defaults;
		Check(StartMagazine <= Magazine, "start magazine fits the magazine");
		Check(StartReserve <= ReserveMax, "start reserve fits the reserve");
		Check(FovMin <= FirstPersonFov && FirstPersonFov <= FovMax, "default FOV inside its range");
		Check(GreenRangeMin < GreenRangeMax && GreenFleeDistance < GreenRangeMin, "Green Eye ranges ordered");
		Check(SpawnDistanceMin < SpawnDistanceMax, "spawn distances ordered");
		Check(RageDuration <= RageMaxDuration, "Rage duration within its maximum");
		Check(RageMultiplierStart <= RageMultiplierCap, "Rage multiplier starts below its cap");
		Check(AssistParryWindow > ParryWindow, "the relaxed-assist window is wider");
		Check(RageSpeed > RunSpeed && RedSpeed < RunSpeed && GreenSpeed < RunSpeed, "every Shadow is slower than the player");
		Check(CannonDamage >= RedHealth && CannonDamage >= GreenHealth, "a counter kills an unscaled Red or Green Eye");
	}


	using GP::Defend::EResult;
	using GP::Defend::EState;

	// One scripted input or attack, at an exact game time.
	struct FEvent
	{
		double Time;
		char Kind;    // 'p' press, 'r' release, 'c' contact
		double Angle; // contacts only
	};

	struct FRun
	{
		std::vector<EResult> Results;
		std::vector<EState> StatesAtChecks;
	};

	// Plays the events through a frame loop at Fps: each frame handles the events due by then (each
	// with its own time, as the game does) and then advances to the frame time. Records every
	// contact result, and the state at each check time.
	FRun Simulate(const std::vector<FEvent>& Events, double Fps, const std::vector<double>& CheckTimes, double End)
	{
		GP::Defend::FMachine Machine;
		FRun Run;
		size_t Next = 0, Check = 0;
		const double Step = Fps > 0.0 ? 1.0 / Fps : End;
		for (double Frame = 0.0; Frame <= End + 1e-9; Frame += Step)
		{
			while (Next < Events.size() && Events[Next].Time <= Frame + 1e-12)
			{
				const FEvent& E = Events[Next++];
				while (Check < CheckTimes.size() && CheckTimes[Check] < E.Time)
				{
					// A check falls between frames: the state is what Advance gives at that time.
					GP::Defend::FMachine Copy = Machine;
					Copy.Advance(CheckTimes[Check++]);
					Run.StatesAtChecks.push_back(Copy.GetState());
				}
				if (E.Kind == 'p') Machine.Press(E.Time);
				if (E.Kind == 'r') Machine.Release(E.Time);
				if (E.Kind == 'c') Run.Results.push_back(Machine.Contact(E.Time, E.Angle));
			}
			while (Check < CheckTimes.size() && CheckTimes[Check] <= Frame)
			{
				GP::Defend::FMachine Copy = Machine;
				Copy.Advance(CheckTimes[Check++]);
				Run.StatesAtChecks.push_back(Copy.GetState());
			}
			Machine.Advance(Frame);
		}
		return Run;
	}

	void TestDefend()
	{
		using namespace GP::Defend;
		{
			FMachine M;
			M.Press(1.0);
			Check(M.GetState() == EState::ParryWindow, "a press opens the parry window");
			Check(M.Contact(1.0, 0.0) == EResult::Parried, "a hit at the press is parried");
			M.Reset();
			M.Press(1.0);
			M.Release(1.05);
			Check(M.Contact(1.2499, 0.0) == EResult::Parried, "a hit just inside the 0.25 s window is parried");
			M.Reset();
			M.Press(1.0);
			M.Release(1.05);
			Check(M.Contact(1.25, 0.0) == EResult::Hit, "a hit at the window's end is not parried (window is [press, press + 0.25))");
			Check(M.GetState() == EState::Recovery, "an empty window, released, goes to recovery");
			M.Advance(1.45);
			Check(M.GetState() == EState::Idle, "recovery lasts 0.2 s");
		}
		{
			FMachine M;
			M.Press(0.0);
			Check(M.Contact(0.24, 0.0) == EResult::Parried, "first hit parried");
			Check(M.Contact(0.30, 0.0) == EResult::Parried, "a second hit 0.06 s after the window would have closed is caught by the extension");
			Check(M.Contact(0.401, 0.0) == EResult::Blocked, "each catch extends the window again (to 0.40 s here); after it, still held: block");
		}
		{
			FMachine M;
			M.Press(0.0);
			Check(M.Contact(0.1, 0.0) == EResult::Parried, "parry");
			M.Release(0.12);
			M.Advance(0.3);
			Check(M.GetState() == EState::Idle, "after a catch the window ends with no recovery");
			M.Press(0.3);
			Check(M.GetState() == EState::ParryWindow, "Defend is ready again at once after a catch");
		}
		{
			FMachine M;
			M.Press(0.0);
			M.Contact(0.05, 0.0);
			M.Press(0.08);
			Check(M.GetState() == EState::ParryWindow && M.GetWindowEnd() > 0.32, "after a catch a new press opens a fresh window");
		}
		{
			FMachine M;
			M.Press(0.0);
			M.Advance(0.25);
			Check(M.GetState() == EState::Block, "still held after the window: block");
			Check(M.Contact(1.0, 30.0) == EResult::Blocked, "a hit while blocking is blocked");
			M.Release(1.2);
			Check(M.GetState() == EState::Idle, "releasing a block goes to idle (no recovery)");
		}
		{
			FMachine M;
			M.Press(0.0);
			M.Release(0.05);
			M.Press(0.30); // in recovery (0.25 to 0.45)
			Check(M.GetState() == EState::Block, "pressing during recovery goes straight to block (anti-mash)");
			Check(M.Contact(0.31, 0.0) == EResult::Blocked, "so a mashed press cannot parry");
			M.Release(0.35);
			M.Press(0.5);
			Check(M.GetState() == EState::ParryWindow, "after recovery a press parries again");
		}
		{
			FMachine M;
			M.Press(0.0);
			Check(M.Contact(0.1, 110.0) == EResult::Parried, "110 degrees off the aim is inside the 220-degree arc");
			Check(M.Contact(0.12, -110.0) == EResult::Parried, "-110 degrees too");
			Check(M.Contact(0.14, 111.0) == EResult::Hit, "111 degrees is behind the arc: it hits");
			Check(M.Contact(0.16, 180.0) == EResult::Hit, "straight behind always hits");
			Check(std::fabs(RelativeAngle(350.0, 10.0) - 20.0) < 1e-9, "angles wrap through 0");
			Check(std::fabs(RelativeAngle(10.0, 200.0) + 170.0) < 1e-9, "angles wrap through 180");
		}
		{
			FMachine M;
			Check(M.Contact(0.5, 0.0) == EResult::Hit, "with no Defend a hit lands");
		}

		// Section 22: the same inputs give the same results at 30, 60, 144 and 240 FPS, and with no
		// frames at all between events.
		const std::vector<FEvent> Script = {
			{0.100, 'p', 0}, {0.180, 'c', 0}, {0.200, 'r', 0},   // parry
			{0.290, 'c', 20},                                     // caught by the extension
			{0.500, 'p', 0}, {0.520, 'r', 0}, {0.760, 'c', 0},   // empty window, hit in recovery
			{0.800, 'p', 0}, {0.900, 'c', -40},                  // pressed in recovery: block
			{1.300, 'r', 0}, {1.400, 'p', 0}, {1.649, 'c', 0},   // edge of the window: parried
			{1.700, 'c', 0}, {2.000, 'r', 0},                    // inside the extension (1.649 + 0.1): parried
			{2.100, 'p', 0}, {2.150, 'c', 150}, {2.200, 'r', 0}, // behind the arc
			{3.000, 'p', 0}, {3.250, 'c', 0}, {3.260, 'r', 0},   // exactly at the window's end, still held: block
		};
		const std::vector<double> CheckTimes = {0.15, 0.36, 0.55, 0.75, 0.95, 1.35, 1.75, 2.5, 3.1, 3.3, 3.5};
		const FRun Reference = Simulate(Script, 0.0, CheckTimes, 4.0);
		const EResult Expected[] = {EResult::Parried, EResult::Parried, EResult::Hit, EResult::Blocked, EResult::Parried,
		                            EResult::Parried, EResult::Hit, EResult::Blocked};
		bool bAsExpected = Reference.Results.size() == 8;
		for (size_t Index = 0; bAsExpected && Index < 8; ++Index)
		{
			bAsExpected = Reference.Results[Index] == Expected[Index];
		}
		Check(bAsExpected, "the scripted sequence gives the expected parries, blocks and hits");
		for (double Fps : {30.0, 60.0, 144.0, 240.0, 17.0, 1000.0})
		{
			const FRun Run = Simulate(Script, Fps, CheckTimes, 4.0);
			Check(Run.Results == Reference.Results && Run.StatesAtChecks == Reference.StatesAtChecks,
				"identical results and states at " + std::to_string(static_cast<int>(Fps)) + " FPS");
		}

		FCounterQueue Queue;
		Check(Queue.Add(1.0, 0.04, 0.08, 5) && Queue.Add(1.0, 0.04, 0.08, 5) && Queue.Add(1.01, 0.04, 0.08, 5), "three counters queue");
		Check(Queue.PopDue(1.039) == 0, "the first counter waits 40 ms");
		Check(Queue.PopDue(1.04) == 1, "the first counter fires 40 ms after the parry");
		Check(Queue.PopDue(1.12) == 1 && Queue.PopDue(1.2) == 1, "the next ones follow 80 ms apart");
		for (int Index = 0; Index < 5; ++Index) Queue.Add(2.0, 0.04, 0.08, 5);
		Check(!Queue.Add(2.0, 0.04, 0.08, 5), "at most five counters wait at once");
	}


	void TestScore()
	{
		using namespace GP::Score;
		FState S;
		FKill Red;
		Red.Base = 100;
		Check(S.AddKill(0.0, Red) == 100, "first Red kill: 100 at 1x");
		Check(S.AddKill(1.0, Red) == 110, "second kill at 1.1x combo");
		Check(S.AddParry(2.0, false) == 60, "a parry pays 50 at 1.2x");
		Check(S.GetSteps() == 4, "kill 1 + kill 1 + parry 2 = 4 steps");
		S.Advance(6.99);
		Check(S.GetSteps() == 4, "the combo lasts 5 s after the last kill or parry");
		S.Advance(7.0);
		Check(S.GetSteps() == 0, "and then expires");

		S.Reset();
		for (int Index = 0; Index < 15; ++Index) S.AddKill(Index * 0.1, Red);
		Check(std::fabs(S.ComboMultiplier() - 2.0) < 1e-9, "combo caps at 2x");
		S.OnBlockedHit(2.0);
		Check(S.GetSteps() == 10, "a blocked hit removes 5 steps");
		S.OnDamaged(2.1);
		Check(S.GetSteps() == 5, "taking damage halves the combo");

		// Rage charges from base points outside Rage, never past full.
		S.Reset();
		FKill Boss;
		Boss.Base = 1000;
		S.AddKill(0.0, Boss);
		Check(S.GetMeter() == 1000, "base points charge the meter");
		S.AddKill(10.0, Boss);
		Check(S.GetMeter() == 1500, "the excess of the filling event is not banked");
		Check(S.CanActivateRage(10.0), "a full meter can be activated");
		S.AddWaveClear(11.0, 5);
		Check(S.ActivateRage(12.0) && S.IsRage(), "Rage activates");
		Check(S.GetMeter() == 0, "activation empties the meter");
		Check(std::fabs(S.RageMultiplier() - 2.0) < 1e-9, "Rage starts at 2x");
		S.Advance(12.0);
		const long long Before = S.GetScore();
		const long long Got = S.AddKill(12.5, Red);
		Check(Got == 220, "kills in Rage are multiplied: 100 x 1.1 combo x 2 Rage");
		Check(S.GetMeter() == 0, "Rage cannot charge Rage");
		S.AddKill(12.6, Red);
		Check(std::fabs(S.RageMultiplier() - 3.0) < 1e-9, "+1x per 2 kills in Rage");
		S.AddParry(13.0, true);
		Check(std::fabs(S.RageMultiplier() - 4.0) < 1e-9, "+1x per Rage parry");
		Check(std::fabs(S.GetRageEnd() - 23.5) < 1e-9, "a Rage parry adds 1.5 s");
		for (int Index = 0; Index < 10; ++Index) S.AddParry(13.1 + Index * 0.01, true);
		Check(std::fabs(S.RageMultiplier() - 5.0) < 1e-9, "the Rage multiplier caps at 5x");
		Check(std::fabs(S.GetRageEnd() - 27.0) < 1e-9, "Rage lasts at most 15 s");
		S.Advance(27.0);
		Check(!S.IsRage() && std::fabs(S.RageMultiplier() - 1.0) < 1e-9, "Rage ends and its multiplier with it");
		S.AddKill(27.5, Red);
		Check(S.GetMeter() == 0, "no charging for 1 s after Rage");
		S.AddKill(28.0, Red);
		Check(S.GetMeter() == 100, "charging resumes after the lockout");
		Check(S.AddWaveClear(29.0, 7) == 700 && S.GetMeter() == 100, "wave clear: 100 x wave, unmultiplied, no charge");
		Check(Before > 0 && std::fabs(S.GetPeakRageMult() - 5.0) < 1e-9, "the peak Rage multiplier is kept for the results");

		FKill Extra;
		Extra.Base = 150;
		Extra.bHeadshot = true;
		Extra.bAirborne = true;
		FState T;
		Check(T.AddKill(0.0, Extra) == 250, "Green headshot airborne kill: 150 + 50 + 50");
		// The most one event can be multiplied is 10x.
		FState U;
		for (int Index = 0; Index < 15; ++Index) U.AddKill(0.0, Boss);
		U.ActivateRage(0.5);
		for (int Index = 0; Index < 10; ++Index) U.AddParry(0.6, true);
		Check(U.AddKill(0.7, Red) == 1000, "100 base at 2x combo and 5x Rage is 1000 (the 10x ceiling)");
	}

	void TestPalette(const std::string& Root)
	{
		const std::string Json = ReadFile(Root + "/Data/Palette.json");
		Check(!Json.empty(), "Data/Palette.json readable");
		for (int Index = 0; Index < static_cast<int>(GP::EPaletteColor::Count); ++Index)
		{
			const std::string Name = GP::Palette::Names[Index];
			std::smatch Match;
			const std::regex Pattern("\"" + Name + "\"\\s*:\\s*\"#([0-9A-Fa-f]{6})\"");
			const bool bFound = std::regex_search(Json, Match, Pattern);
			Check(bFound, "Palette.json has " + Name);
			if (bFound)
			{
				const unsigned long Hex = std::stoul(Match[1].str(), nullptr, 16);
				const GP::FColor8 C = GP::Palette::All[Index];
				Check(C.R == ((Hex >> 16) & 0xFF) && C.G == ((Hex >> 8) & 0xFF) && C.B == (Hex & 0xFF),
					Name + " in GPPalette.h equals Palette.json");
			}
		}
		Check(GP::Palette::Crimson == GP::FColor8{0xE6, 0x19, 0x2B}, "crimson is #E6192B");
		Check(GP::Palette::Azure == GP::FColor8{0x00, 0x88, 0xFF}, "azure is #0088FF");
	}

	void TestWaves(const std::string& Root)
	{
		using namespace GP::Waves;
		std::vector<FWave> Table;
		std::string Error;
		const bool bParsed = ParseCsv(ReadFile(Root + "/Data/Waves.csv"), Table, Error);
		Check(bParsed, "Data/Waves.csv parses: " + Error);
		Check(Table.size() == 20, "Waves.csv holds waves 1-20");
		for (const std::string& Problem : Validate(Table, GP::Defaults::TypeFloor))
		{
			Check(false, "Waves.csv: " + Problem);
		}
		if (Table.size() >= 5)
		{
			Check(Table[0].Credits() == 3 && Table[0].Red == 2 && Table[0].Green == 1, "wave 1 is 2 Red and 1 Green");
			Check(Table[4].Bosses == 1, "wave 5 is the first Boss");
		}
		const FEndlessRule Rule;
		const FWave W21 = WaveFor(21, Table, Rule);
		Check(W21.Bosses == 0 && W21.Credits() == 14 && W21.MaxAlive == 12 && W21.AttackSlots == 4, "wave 21 follows the endless rule");
		const FWave W25 = WaveFor(25, Table, Rule);
		Check(W25.Bosses == 2 && W25.Credits() == 22, "wave 25 has two Bosses: 14 + 4 per Boss");
		FWave A = W21, B = W25;
		A.Wave = 1;
		B.Wave = 2;
		Check(Validate({A, B}, GP::Defaults::TypeFloor).empty(), "endless waves keep the type floor and limits");

		// Malformed input is refused, and the validator catches broken tables.
		std::vector<FWave> Bad;
		Check(!ParseCsv("Wave,Bosses\n1,x,2,1,4,2,\"\"\n", Bad, Error), "a non-number is refused");
		std::vector<FWave> Lopsided = {{1, 0, 9, 1, 4, 2}};
		Check(!Validate(Lopsided, 0.3f).empty(), "a 90/10 mix breaks the 30% floor");
		std::vector<FWave> Gap = {{1, 0, 2, 1, 4, 2}, {3, 0, 2, 1, 4, 2}};
		Check(!Validate(Gap, 0.3f).empty(), "a gap in wave numbers is caught");
		int Red = 0, Green = 0;
		SplitMix(7, true, Red, Green);
		Check(Red == 4 && Green == 3, "7 credits Red-heavy is 4 + 3");
		SplitMix(14, false, Red, Green);
		Check(Red == 6 && Green == 8, "14 credits Green-heavy is 6 + 8");
	}

	void TestBindings()
	{
		using namespace GP::Bindings;
		const FTable D = Defaults();
		Check(NoConflicts(D), "the default layout has no conflicts");
		Check(NoConflicts(Defaults(true)), "the bumper-jumper layout has no conflicts");
		Check(D[(int)EAction::Defend].PadMirror == "Gamepad_LeftShoulder", "the left bumper mirrors Defend by default");
		const FTable BJ = Defaults(true);
		Check(BJ[(int)EAction::Bounce].Pad == "Gamepad_LeftShoulder" && BJ[(int)EAction::Defend].PadMirror.empty(), "bumper-jumper bounces on the left bumper");
		for (int Index = 0; Index < ActionCount; ++Index)
		{
			const EAction A = (EAction)Index;
			Check(A == EAction::Parry || !D[Index].Keyboard.empty(), std::string("every action but Parry has a key: ") + ActionId(A));
			Check(A == EAction::Parry || !HasPadSlot(A) || !D[Index].Pad.empty(), std::string("every pad action but Parry has a button: ") + ActionId(A));
		}

		FTable T = Defaults();
		FAssignResult R = Assign(T, EAction::Fire, "SpaceBar");
		Check(R.bOk && R.Swapped == EAction::Bounce, "binding Fire to Space swaps with Bounce");
		Check(T[(int)EAction::Fire].Keyboard == "SpaceBar" && T[(int)EAction::Bounce].Keyboard == "LeftMouseButton", "the swap trades the two keys");
		Check(T[(int)EAction::Fire].Pad == "Gamepad_RightTrigger", "a keyboard binding leaves the controller alone");
		Check(NoConflicts(T), "no conflicts after a swap");

		R = Assign(T, EAction::Reload, "Gamepad_LeftShoulder");
		Check(R.bOk && R.Swapped == EAction::Count && T[(int)EAction::Defend].PadMirror.empty(), "taking the mirror button clears the mirror without a swap");
		Check(NoConflicts(T), "no conflicts after taking a mirror");

		R = Assign(T, EAction::Defend, "Gamepad_RightShoulder");
		Check(R.Swapped == EAction::Rage && T[(int)EAction::Rage].Pad == "Gamepad_LeftTrigger", "Defend to RB swaps with Rage");

		FTable U = Defaults();
		R = Assign(U, EAction::Parry, "E");
		Check(R.bOk && R.Swapped == EAction::Count && U[(int)EAction::Parry].Keyboard == "E", "Parry binds to a free key");
		R = Assign(U, EAction::Parry, "R");
		Check(R.Swapped == EAction::Reload && U[(int)EAction::Reload].Keyboard == "E", "Parry takes R and Reload gets Parry's old key");

		FTable V = Defaults();
		Check(!Assign(V, EAction::Fire, "Escape").bOk, "Escape (pause) can't be bound");
		Check(!Assign(V, EAction::Fire, "Gamepad_Special_Right").bOk, "Start (pause) can't be bound");
		Check(!Assign(V, EAction::Fire, "MouseX").bOk, "an axis can't be bound");
		Check(!Assign(V, EAction::MoveForward, "Gamepad_DPad_Up").bOk, "controller movement stays on the stick");
		Check(Serialize(V) == Serialize(Defaults()), "a refused binding changes nothing");

		FTable Loaded;
		Check(Parse(Serialize(T), Loaded) && Serialize(Loaded) == Serialize(T), "a remapped table survives save and load");
		FTable Fallback = Defaults();
		Check(!Parse("Fire=SpaceBar,,;Bounce=SpaceBar,,;", Fallback), "a hand-edited file with a conflict is refused");
		Check(Parse("Nonsense;Fire=Escape,,;Shoot=X,,;", Fallback) && Serialize(Fallback) == Serialize(Defaults()), "junk entries fall back to defaults");
		Check(Parse("", Fallback, true) && Fallback[(int)EAction::Bounce].Pad == "Gamepad_LeftShoulder", "an empty save loads the chosen preset");
		// Saves from before first person only (2026-11-30) still name the removed view actions.
		FTable Old;
		Check(Parse("Reload=T,,;SwitchView=V,Gamepad_RightThumbstick,;Shoulder=MiddleMouseButton,Gamepad_DPad_Left,;", Old)
			&& Old[(int)EAction::Reload].Keyboard == "T", "a save with the removed view actions still loads its other keys");
		for (int Index = 0; Index < ActionCount; ++Index)
		{
			const std::string Id = ActionId(static_cast<EAction>(Index));
			Check(Id != "SwitchView" && Id != "Shoulder", "no view-switch or shoulder action remains");
		}
	}

	void TestAchievements()
	{
		using namespace GP::Achievements;
		Check(AchievementCount == 10, "Appendix B lists ten achievements");
		for (int Index = 0; Index < AchievementCount; ++Index)
		{
			const EId Id = static_cast<EId>(Index);
			Check(std::string(Name(Id)).size() > 0 && std::string(Description(Id)).size() > 0, "every achievement has a name and a description");
		}
		FTracker T;
		T.BeginRun();
		Check(T.OnParry() == Bit(EId::ToFight), "the first parry unlocks To Fight");
		Check(T.OnParry() == 0, "an achievement unlocks only once");
		Check(T.OnKill(EKind::Red, false, false, false) == 0, "a plain kill unlocks nothing");
		Check(T.OnKill(EKind::Red, true, false, false) == Bit(EId::ReturnToSender), "a counter kill unlocks Return to Sender");
		Check(T.OnKill(EKind::Boss, false, false, false) == Bit(EId::TwoFaced), "a Boss kill unlocks Two-Faced");
		Check(T.OnRageStarted() == Bit(EId::ShadowRage), "Rage unlocks Shadow Rage");
		Check(T.OnRageMultiplier(4.99) == 0 && T.OnRageMultiplier(5.0) == Bit(EId::FiveAlive), "5x, not 4.99x, unlocks Five Alive");

		// Empty Hands: five out-of-ammo counter kills in one run; a retry starts the count again.
		for (int Kill = 0; Kill < 4; ++Kill) T.OnKill(EKind::Red, true, true, false);
		T.BeginRun();
		Check(T.OnKill(EKind::Red, true, true, false) == 0 && T.EmptyCounterKills == 1, "a retry resets the Empty Hands count");
		T.OnKill(EKind::Green, true, false, false); // with ammo: does not count
		for (int Kill = 0; Kill < 3; ++Kill) T.OnKill(EKind::Red, true, true, false);
		Check(!T.Has(EId::EmptyHands), "four out-of-ammo counter kills are not enough");
		Check(T.OnKill(EKind::Red, true, true, false) == Bit(EId::EmptyHands), "the fifth unlocks Empty Hands");

		// Bounce House: ten airborne kills in one run.
		T.BeginRun();
		for (int Kill = 0; Kill < 9; ++Kill) T.OnKill(EKind::Red, false, false, true);
		Check(!T.Has(EId::BounceHouse), "nine airborne kills are not enough");
		Check(T.OnKill(EKind::Red, false, false, true) == Bit(EId::BounceHouse), "the tenth airborne kill unlocks Bounce House");

		// Double Tap: two twin shots of the same Boss parried on the same press.
		FTracker D;
		D.OnParry(true, 7, 10.0);
		Check(D.OnParry(true, 7, 11.0) == 0, "twin shots on different presses do not count");
		Check(D.OnParry(true, 8, 11.0) == 0, "shots from two different Bosses do not count");
		Check(D.OnParry(true, 8, 11.0) == Bit(EId::DoubleTap), "both twin shots on one press unlock Double Tap");

		// Untouchable: a wave of 8 or more cleared without damage.
		FTracker U;
		U.OnWaveStarted(1, 7);
		Check(U.OnWaveCleared(1) == 0, "a wave of 7 is too small");
		U.OnWaveStarted(2, 8);
		U.OnDamaged();
		U.OnWaveStarted(3, 8); // rises while wave 2 is still open
		Check(U.OnWaveCleared(2) == 0, "a hit during the wave spoils it");
		Check(U.OnWaveCleared(4) == 0, "a wave that never started unlocks nothing");
		Check(U.OnWaveCleared(3) == Bit(EId::Untouchable), "an overlapping wave started after the hit still counts");
		Check(U.OnWaveStarted(19, 14) == 0 && U.OnWaveStarted(20, 14) == Bit(EId::Wave20), "wave 20 unlocks Wave 20");
		Check(T.CountUnlocked() == 7 && (T.Unlocked & ~AllBits) == 0, "the count matches the unlocked bits");
	}

	void TestPadPrompts()
	{
		using namespace GP::Bindings;
		Check(std::string(PadLabel("Gamepad_FaceButton_Bottom", EPadStyle::Xbox)) == "A"
			&& std::string(PadLabel("Gamepad_FaceButton_Bottom", EPadStyle::PlayStation)) == "CROSS", "the bottom face button is A or CROSS");
		Check(std::string(PadLabel("Gamepad_RightShoulder", EPadStyle::PlayStation)) == "R1"
			&& std::string(PadLabel("Gamepad_LeftTrigger", EPadStyle::PlayStation)) == "L2", "bumpers and triggers are R1 / L2 on PlayStation");
		Check(std::string(PadLabel("Gamepad_Special_Right", EPadStyle::PlayStation)) == "OPTIONS"
			&& std::string(PadLabel("Gamepad_Special_Right", EPadStyle::Xbox)) == "MENU", "start is OPTIONS or MENU");
		Check(PadLabel("SpaceBar", EPadStyle::PlayStation) == nullptr, "keyboard keys have no pad label");
		// Every pad button a default binding uses has a label in both styles.
		for (const FTable& T : {Defaults(false), Defaults(true)})
		{
			for (const FBinding& B : T)
			{
				for (const std::string& Key : {B.Pad, B.PadMirror})
				{
					Check(Key.empty() || (PadLabel(Key, EPadStyle::Xbox) && PadLabel(Key, EPadStyle::PlayStation)), "every default pad button has both labels");
				}
			}
		}

		// Linux's device list, as FLOWBOX showed it with Markus's DualShock 4 over Bluetooth (2026-12-01).
		const std::string Ds4 =
			"I: Bus=0003 Vendor=046d Product=c52b Version=0111\nN: Name=\"Logitech USB Receiver\"\nH: Handlers=sysrq kbd event3\n\n"
			"I: Bus=0005 Vendor=054c Product=09cc Version=8100\nN: Name=\"Wireless Controller Touchpad\"\nH: Handlers=mouse1 event28\n\n"
			"I: Bus=0005 Vendor=054c Product=09cc Version=8100\nN: Name=\"Wireless Controller\"\nH: Handlers=event26 js0\n\n";
		bool bFound = false;
		Check(DetectPadStyle(Ds4, bFound) == EPadStyle::PlayStation && bFound, "a DualShock 4 is detected as PlayStation");
		const std::string Xbox = "I: Bus=0003 Vendor=045e Product=028e Version=0110\nN: Name=\"Microsoft X-Box 360 pad\"\nH: Handlers=event26 js0\n";
		Check(DetectPadStyle(Xbox, bFound) == EPadStyle::Xbox && bFound, "an Xbox 360 pad is detected as Xbox");
		const std::string None = "I: Bus=0003 Vendor=046d Product=c52b Version=0111\nN: Name=\"Mouse\"\nH: Handlers=mouse0 event2\n";
		DetectPadStyle(None, bFound);
		Check(!bFound, "no controller is found when none is listed");
		const std::string Sensors = "I: Bus=0005 Vendor=054c Product=09cc Version=8100\nN: Name=\"Wireless Controller Motion Sensors\"\nH: Handlers=event27\n";
		DetectPadStyle(Sensors, bFound);
		Check(!bFound, "the motion sensors alone are not a controller");
	}

	void TestDisplay()
	{
		using namespace GP::Display;
		for (int Preset = 0; Preset < PresetCount; ++Preset)
		{
			const FLevels L = PresetLevels(Preset);
			Check(L.AntiAliasing == 3 && L.ViewDistance == 3, "no preset lowers anti-aliasing or view distance");
			Check(L.Shadow == Preset && L.PostProcess == Preset && L.Effects == Preset, "a preset sets the spare groups to its level");
		}
		Check(PresetLevels(-4).Shadow == 0 && PresetLevels(9).Shadow == 3, "presets are clamped");
		Check(std::string(PresetName(3)) == "EPIC" && std::string(PresetName(0)) == "LOW", "preset names");

		Check(Near(StepRenderScale(1.f, +1), 1.0) && Near(StepRenderScale(0.5f, -1), 0.5), "render scale stays in 50-100%");
		Check(Near(StepRenderScale(1.f, -1), 0.95), "render scale steps by 5%");
		Check(Near(StepBrightness(1.f, +1), 1.05) && Near(StepBrightness(1.5f, +1), 1.5) && Near(StepBrightness(0.5f, -1), 0.5), "brightness steps and stops");
		Check(Near(BrightnessToStops(1.f), 0.0) && Near(BrightnessToStops(0.5f), -1.0) && BrightnessToStops(1.5f) > 0.5f, "brightness as exposure stops");

		const FSize Desktop{2560, 1440};
		const std::vector<FSize> Choices = ResolutionChoices({{1920, 1080}, {800, 600}, {3840, 2160}, {2560, 1440}, {1920, 1080}, {1280, 720}}, Desktop);
		Check(Choices.size() == 3, "desktop, 1920 x 1080, 1280 x 720 (no duplicates, nothing too small or too big)");
		Check(Choices[0] == FSize{} && Choices[1] == FSize{1920, 1080} && Choices[2] == FSize{1280, 720}, "the desktop size comes first, then largest first");
		Check(StepResolution(Choices, FSize{}, -1) == FSize{1920, 1080}, "left from the desktop size is smaller");
		Check(StepResolution(Choices, FSize{}, +1) == FSize{}, "right stops at the desktop size");
		Check(StepResolution(Choices, FSize{1280, 720}, -1) == FSize{1280, 720}, "left stops at the smallest");
		Check(StepResolution(Choices, FSize{1600, 900}, -1) == FSize{1920, 1080}, "an unlisted size starts from the desktop");
		Check(StepResolution({}, FSize{1920, 1080}, 1) == FSize{}, "no list falls back to the desktop size");
	}

	void TestViewAndAssist()
	{
		Check(Near(GP::View::HorizontalFov(95.0, 16.0 / 9.0), 95.0), "16:9 keeps the FOV setting");
		Check(Near(GP::View::HorizontalFov(95.0, 4.0 / 3.0), 95.0), "narrower screens keep the setting");
		const double Wide = GP::View::HorizontalFov(95.0, 3440.0 / 1440.0);
		Check(Wide > 110.0 && Wide < 115.0, "3440 x 1440 widens 95 to about 112 (Hor+)");
		const double Pi = 3.14159265358979323846;
		const double V16 = 2 * std::atan(std::tan(95.0 * Pi / 360.0) / (16.0 / 9.0));
		const double V21 = 2 * std::atan(std::tan(Wide * Pi / 360.0) / (3440.0 / 1440.0));
		Check(Near(V16, V21), "the vertical view is the same at 16:9 and ultrawide");
		Check(GP::View::HorizontalFov(110.0, 32.0 / 9.0) <= 170.0, "the widened FOV is capped");

		using namespace GP::AimAssist;
		Check(Near(Slowdown(0.0, 0.0), 1.0), "no slowdown at 0% strength");
		Check(Near(Slowdown(0.0, 1.0), 0.45), "full slowdown dead on a Shadow");
		Check(Near(Slowdown(10.0, 1.0), 1.0), "no slowdown outside the cone");
		Check(Slowdown(3.0, 1.0) > Slowdown(1.0, 1.0), "slowdown eases off toward the cone edge");
		Check(Near(Pull(4.0, 0.0, 1.0, 0.1), 0.0), "no pull while standing still");
		Check(Near(Pull(4.0, 1.0, 1.0, 0.1), 0.6), "pull is 6 degrees a second at full strength");
		Check(Near(Pull(0.2, 1.0, 1.0, 0.1), 0.2), "pull never overshoots the Shadow");
		Check(Near(Pull(4.0, 1.0, 0.5, 0.1), 0.3), "pull scales with strength");
		Check(Magnetize(1.4, true, 1.0) && !Magnetize(1.4, false, 1.0), "magnetism only when airborne");
		Check(!Magnetize(1.6, true, 1.0), "the magnetism cone is 1.5 degrees");
		Check(!Magnetize(1.0, true, 0.5), "a weaker assist narrows the cone");
	}

	void TestFeel()
	{
		using namespace GP::Feel;
		// A critically damped spring reaches its target without passing it.
		FSpring Spring;
		double Peak = 0.0;
		for (int Frame = 0; Frame < 120; ++Frame)
		{
			Spring.Step(1.0, 1.0 / 60.0, 4.0, 1.0);
			Peak = std::max(Peak, Spring.Value);
		}
		Check(std::fabs(Spring.Value - 1.0) < 0.001, "a spring settles on its target");
		Check(Peak <= 1.0 + 1e-6, "a critically damped spring never overshoots");
		// An underdamped one overshoots a little, then settles: that is the weight.
		FSpring Loose;
		Peak = 0.0;
		for (int Frame = 0; Frame < 240; ++Frame)
		{
			Loose.Step(1.0, 1.0 / 60.0, 4.0, 0.5);
			Peak = std::max(Peak, Loose.Value);
		}
		Check(Peak > 1.05 && Peak < 1.3, "an underdamped spring overshoots by 5 to 30 percent");
		Check(std::fabs(Loose.Value - 1.0) < 0.01, "and still settles");
		// The same motion at 30, 60 and 240 frames a second.
		FSpring A, B, C;
		for (int Frame = 0; Frame < 30; ++Frame) A.Step(1.0, 1.0 / 30.0, 6.0, 0.6);
		for (int Frame = 0; Frame < 60; ++Frame) B.Step(1.0, 1.0 / 60.0, 6.0, 0.6);
		for (int Frame = 0; Frame < 240; ++Frame) C.Step(1.0, 1.0 / 240.0, 6.0, 0.6);
		Check(std::fabs(A.Value - C.Value) < 0.01 && std::fabs(B.Value - C.Value) < 0.01, "springs move the same at any frame rate");
		// A hitch of a quarter second cannot make it explode.
		FSpring Hitch;
		Hitch.Kick(500.0);
		Hitch.Step(0.0, 0.25, 30.0, 0.4);
		Check(std::isfinite(Hitch.Value) && std::fabs(Hitch.Value) < 50.0, "a long frame keeps a stiff spring stable");
		// A kick comes back to rest.
		FSpring Kick;
		Kick.Kick(300.0);
		double Furthest = 0.0;
		for (int Frame = 0; Frame < 120; ++Frame)
		{
			Kick.Step(0.0, 1.0 / 60.0, 5.0, 0.45);
			Furthest = std::max(Furthest, Kick.Value);
		}
		Check(Furthest > 4.0 && std::fabs(Kick.Value) < 0.05, "a kick moves the spring and it comes back");

		// Footsteps: two per stride, none in the air or standing still.
		FStride Stride;
		int Steps = 0;
		for (int Frame = 0; Frame < 600; ++Frame) // 10 s at full speed, 300 cm per step
		{
			Steps += Stride.Step(950.0, true, 1.0 / 60.0, 300.0, 950.0) ? 1 : 0;
		}
		Check(Steps >= 31 && Steps <= 32, "950 cm/s at 300 cm a step is about 31.7 steps in 10 s");
		Check(Stride.Amount > 0.99, "the bob is full at top speed");
		int AirSteps = 0;
		for (int Frame = 0; Frame < 60; ++Frame)
		{
			AirSteps += Stride.Step(950.0, false, 1.0 / 60.0, 300.0, 950.0) ? 1 : 0;
		}
		Check(AirSteps == 0 && Stride.Amount < 0.01, "no steps and no bob in the air");
		int StillSteps = 0;
		for (int Frame = 0; Frame < 60; ++Frame)
		{
			StillSteps += Stride.Step(0.0, true, 1.0 / 60.0, 300.0, 950.0) ? 1 : 0;
		}
		Check(StillSteps == 0, "no steps standing still");
		Check(Stride.Dip() <= 0.0 && Stride.Dip() >= -1.0, "the dip stays between -1 and 0");

		Check(LandingWeight(100.0) == 0.0 && std::fabs(LandingWeight(760.0) - 1.0) < 1e-9, "a step is nothing, a full bounce is 1");
		Check(LandingWeight(5000.0) == 1.5, "landing weight is capped");
	}

	void TestMotion()
	{
		using namespace GP::Motion;
		const double Pi = 3.14159265358979323846;
		// A hand swinging 10 cm back and forth twice a second, sampled at 60 fps: smooth, no pops.
		std::vector<FSample> Swing;
		for (int Frame = 0; Frame < 240; ++Frame)
		{
			const double T = Frame / 60.0;
			Swing.push_back({10.0 * std::sin(2.0 * Pi * 2.0 * T), 0.0, 0.0, Frame == 0 ? 0.0 : 1.0 / 60.0, 0});
		}
		Check(FindPops(Swing).empty(), "a smooth swing has no pops");
		// The same swing with one pose snapped 6 cm for a frame: found, at that frame.
		std::vector<FSample> Snap = Swing;
		Snap[100].Z += 6.0;
		const std::vector<FPop> Pops = FindPops(Snap);
		Check(!Pops.empty() && Pops.front().Index == 100, "a one-frame snap is a pop at its frame");
		// A pose that cuts to a new place and stays there (a hard clip cut): one pop.
		std::vector<FSample> Cut = Swing;
		for (size_t I = 150; I < Cut.size(); ++I) Cut[I].Y += 8.0;
		const std::vector<FPop> CutPops = FindPops(Cut);
		Check(CutPops.size() == 1 && CutPops.front().Index == 150, "a hard cut is exactly one pop");
		// A fast but smooth move (a recoil spring kicking 8 cm and settling) is not a pop.
		std::vector<FSample> Kick;
		GP::Feel::FSpring Spring;
		for (int Frame = 0; Frame < 120; ++Frame)
		{
			if (Frame == 30) Spring.Kick(250.0);
			Spring.Step(0.0, 1.0 / 60.0, 10.0, 0.5);
			Kick.push_back({Spring.Value, 0.0, 0.0, Frame == 0 ? 0.0 : 1.0 / 60.0, 0, Frame == 30});
		}
		Check(FindPops(Kick).empty(), "an intended spring kick is fast but not a pop");
		std::vector<FSample> Unmarked = Kick;
		for (FSample& Sample : Unmarked) Sample.bImpulse = false;
		Check(!FindPops(Unmarked).empty(), "the same snap with no kick behind it is a pop");
		// A long frame (a hitch) covers more ground at the same speed: not a pop.
		std::vector<FSample> Hitch;
		double X = 0.0;
		for (int Frame = 0; Frame < 60; ++Frame)
		{
			const double Dt = Frame == 30 ? 0.1 : 1.0 / 60.0;
			X += 50.0 * Dt;
			Hitch.push_back({X, 0.0, 0.0, Frame == 0 ? 0.0 : Dt, 0});
		}
		Check(FindPops(Hitch).empty(), "a long frame at steady speed is not a pop");
		// Frozen frames (hit-stop) are skipped, so a freeze and the motion after it is not a pop.
		std::vector<FSample> Freeze = Swing;
		for (int Frame = 80; Frame < 84; ++Frame) Freeze[Frame] = Freeze[79], Freeze[Frame].Dt = 0.0;
		for (size_t I = 84; I < Freeze.size(); ++I) Freeze[I].X = Swing[I - 4].X;
		Check(FindPops(Freeze).empty(), "a hit-stop freeze is not a pop");
		// Feet: a runner at 600 cm/s whose foot stays put for a tenth of a second, then swings.
		const auto Runner = [](double FootSpeed)
		{
			std::vector<FFootSample> Track;
			double Foot = 0.0;
			for (int Frame = 0; Frame < 120; ++Frame)
			{
				const bool bDown = Frame % 40 < 12;
				Foot += (bDown ? FootSpeed : 850.0) / 120.0;
				Track.push_back({Foot, 0.0, bDown ? 1.0 : 20.0, Frame == 0 ? 0.0 : 1.0 / 120.0, 600.0});
			}
			return Track;
		};
		const FFootSlide Planted = FootSlide(Runner(0.0), 3.0);
		Check(Planted.Plants == 3 && Planted.Slid < 1e-9 && Planted.PlantedTime > 0.25, "a planted foot does not slide");
		const FFootSlide Skating = FootSlide(Runner(150.0), 3.0);
		Check(std::abs(Skating.Share() - 0.25) < 1e-9, "a foot carried at a quarter of the body's speed slides 25%");
		Check(FootSlide(Runner(600.0), 3.0).Share() > 0.999, "a foot dragged along with the body slides 100%");
		std::vector<FFootSample> Tagged = Runner(150.0);
		for (size_t I = 0; I < Tagged.size(); ++I) Tagged[I].Tag = I < 60 ? 1 : 2;
		std::map<int, FFootSlide> ByTag;
		const FFootSlide Both = FootSlide(Tagged, 3.0, &ByTag);
		Check(ByTag.size() == 2 && Near(ByTag[1].Slid + ByTag[2].Slid, Both.Slid), "the slide splits by clip and adds up");
		Check(FootSlide(Runner(150.0), 0.5).Plants == 0, "a foot that never comes down is not judged");
		// From one clip to the next: a hand moving on at its speed does not break, one stopped dead breaks by all of it.
		const auto Change = [](double After, bool bKicked)
		{
			std::vector<FSample> Track;
			double At = 0.0;
			for (int Frame = 0; Frame < 40; ++Frame)
			{
				At += (Frame < 20 ? 200.0 : After) / 60.0;
				Track.push_back({At, 0.0, 0.0, Frame == 0 ? 0.0 : 1.0 / 60.0, Frame < 20 ? 1 : 2, bKicked && Frame == 20});
			}
			return ChangeJolts(Track);
		};
		Check(Change(200.0, false).size() == 1 && Near(Change(200.0, false)[0], 0.0), "momentum kept over a change of clip is no jolt");
		Check(Near(Change(0.0, false)[0], 200.0), "a hand stopped dead by a new clip jolts by all its speed");
		Check(Change(0.0, true).empty() && ChangeJolts(Swing).empty(), "a kick, or no change of clip, is not judged");
		Check(SpeedPercentile(Swing, 0.5) > 50.0 && SpeedPercentile(Swing, 1.0) <= 2.0 * Pi * 2.0 * 10.0 + 1e-6, "speed percentiles stay within the motion's peak");
	}

	void TestFeelLessons()
	{
		using namespace GP::Feel;
		// Where a blow came from (Unreal's axes: yaw 0 looks along X, 90 along Y).
		Check(Near(Bearing(0.0, 1.0, 0.0), 0.0) && Near(Bearing(0.0, 0.0, 1.0), 90.0) && Near(Bearing(0.0, 0.0, -1.0), -90.0), "a blow from the right is at +90, from the left at -90");
		Check(Near(std::abs(Bearing(0.0, -1.0, 0.0)), 180.0) && Near(Bearing(90.0, 0.0, 5.0), 0.0), "behind is 180, and the view turns the bearing");
		Check(Near(Bearing(350.0, 1.0, 0.0), 10.0) && Near(Bearing(-725.0, 1.0, 0.0), 5.0), "any winding of the view gives the short way round");
		Check(Near(Bearing(33.0, 0.0, 0.0), 0.0), "a blow from nowhere points ahead");
		Check(Near(HurtSide(90.0, true), 1.0) && Near(HurtSide(90.0, false), 0.0) && Near(HurtSide(-90.0, false), 1.0), "a blow from the side lights that side alone");
		Check(Near(HurtSide(0.0, true), HurtSide(0.0, false)) && Near(HurtSide(180.0, true), HurtSide(180.0, false)) && HurtSide(0.0, true) > 0.5, "ahead and behind light both alike");
		// Climb: up to a third more over six quick shots, gone after a pause.
		FStreak Streak;
		double LastKick = 0.0;
		bool bClimbs = true;
		for (int Shot = 0; Shot < 6; ++Shot)
		{
			const double Kick = Streak.Shot(10.0 + Shot / 6.0);
			bClimbs = bClimbs && Kick > LastKick;
			LastKick = Kick;
		}
		Check(bClimbs && Near(LastKick, 1.35), "quick shots climb to 1.35");
		Check(Near(Streak.Shot(10.0 + 6.0 / 6.0), 1.35), "and no further");
		Check(Near(Streak.Shot(12.0), 1.0), "a pause starts over");
		// Hands and walls.
		Check(Near(WallTuck(100.0), 0.0) && Near(WallTuck(85.0), 0.0) && Near(WallTuck(45.0), 1.0) && Near(WallTuck(0.0), 1.0) && WallTuck(60.0) > WallTuck(70.0), "the hands draw back only close to a wall");
		// The music: death over the pause over slow motion over low health.
		Check(Near(MusicCutoff(false, false, false, false), 20000.0) && Near(MusicCutoff(true, true, true, true), 700.0)
			&& Near(MusicCutoff(false, true, true, true), 1800.0) && MusicCutoff(false, false, true, true) < MusicCutoff(false, false, false, true), "the music is muffled for the most pressing reason");
	}

	void TestBody()
	{
		using namespace GP::Body;
		const double Dt = 1.0 / 60.0;
		// Setting off: it leans the way it goes, the knees give, and it all comes back to nothing at a steady run.
		FMomentum Run;
		double MostAhead = 0.0, MostSink = 0.0, LeastAhead = 0.0;
		for (int I = 0; I < 120; ++I) { Run.Step(800.0, 0.0, 1.0, Dt); MostAhead = std::max(MostAhead, Run.Lean[0].Value); MostSink = std::max(MostSink, Run.Drop()); }
		Check(MostAhead > 5.0 && MostAhead < 16.0, "a body leans into its start");
		Check(MostSink > 2.0 && MostSink < 12.0, "its knees give as it sets off");
		Check(std::abs(Run.Lean[0].Value) < 0.3 && Run.Drop() < 0.3 && std::abs(Run.Lean[1].Value) < 1e-9, "at a steady run the lean is the clip's own");
		for (int I = 0; I < 120; ++I) { Run.Step(0.0, 0.0, 1.0, Dt); LeastAhead = std::min(LeastAhead, Run.Lean[0].Value); }
		Check(LeastAhead < -5.0 && LeastAhead > -16.0, "it rides back against a stop");
		FMomentum Side;
		for (int I = 0; I < 12; ++I) { Side.Step(0.0, -600.0, 1.0, Dt); }
		Check(Side.Lean[1].Value < -3.0 && std::abs(Side.Lean[0].Value) < 1e-9, "stepping left leans left");
		FMomentum Land;
		Land.Give(12.0);
		double Deepest = 0.0;
		for (int I = 0; I < 90; ++I) { Land.Step(0.0, 0.0, 1.0, Dt); Deepest = std::max(Deepest, Land.Drop()); }
		Check(Deepest > 9.0 && Deepest < 15.0, "the knees give by about what they are asked to");
		Check(Land.Drop() < 0.2, "and push back up");
		Land.Give(500.0);
		for (int I = 0; I < 8; ++I) { Land.Step(0.0, 0.0, 1.0, Dt); }
		Check(Land.Drop() <= FMomentum::MostSink, "never into a squat");

		// Turning on the spot: the feet stay, then step round one at a time.
		using EFoot = FFootHold::EFoot;
		FFootHold Feet;
		double Yaw = 0.0;
		FFootHold::FWant Want[2];
		const auto Stand = [&](double X, double Y)
		{
			// A body at X, Y facing Yaw, its feet ten centimetres to either side.
			const double Turn = Yaw * GP::Feel::Pi / 180.0;
			for (int I = 0; I < 2; ++I)
			{
				const double Out = I == 0 ? -10.0 : 10.0;
				Want[I] = {X - std::sin(Turn) * Out, Y + std::cos(Turn) * Out, Yaw, 0.9};
			}
		};
		Stand(0.0, 0.0);
		Feet.Step(Want, true, Dt);
		Check(Feet.Feet[0].State == EFoot::Down && Feet.Feet[1].State == EFoot::Down, "a foot near the floor is planted");
		const double PlantedX = Feet.Feet[0].X;
		for (int I = 0; I < 10; ++I) { Yaw += 3.0; Stand(0.0, 0.0); Feet.Step(Want, true, Dt); }
		Check(Near(Feet.Feet[0].OffYaw, -30.0) && Near(Feet.Feet[0].X, PlantedX) && Near(Feet.Feet[0].Yaw, 0.0), "a small turn leaves the feet where they stand");
		bool bBoth = false, bRightFirst = false, bAny = false, bJumped = false;
		double Furthest = 0.0;
		for (int I = 0; I < 120; ++I)
		{
			const double Was[2] = {Feet.Feet[0].X, Feet.Feet[1].X};
			Yaw += 3.0;
			Stand(0.0, 0.0);
			Feet.Step(Want, true, Dt);
			const bool bLeft = Feet.Feet[0].State == EFoot::Step, bRight = Feet.Feet[1].State == EFoot::Step;
			bBoth |= bLeft && bRight;
			if (!bAny && (bLeft || bRight)) { bAny = true; bRightFirst = bRight; }
			Furthest = std::max({Furthest, std::abs(Feet.Feet[0].OffYaw), std::abs(Feet.Feet[1].OffYaw)});
			bJumped |= std::abs(Feet.Feet[0].X - Was[0]) > 6.0 || std::abs(Feet.Feet[1].X - Was[1]) > 6.0;
		}
		Check(bAny && bRightFirst, "turning right, the right foot steps first");
		Check(!bBoth, "never both feet off the ground at once");
		Check(Furthest <= FFootHold::FurthestTurn, "no hip turns too far");
		Check(!bJumped, "a stepping foot travels, it does not jump");

		// Pushed two metres in a third of a second, and left standing: it catches itself, and ends over its feet.
		FFootHold Pushed;
		Yaw = 0.0;
		Stand(0.0, 0.0);
		Pushed.Step(Want, true, Dt);
		double Slid = 0.0;
		int Steps = 0;
		for (int I = 0; I < 90; ++I)
		{
			const FFootHold Was = Pushed;
			Stand(std::min(200.0, 10.0 * I), 0.0);
			Pushed.Step(Want, true, Dt);
			for (int F = 0; F < 2; ++F)
			{
				if (Was.Feet[F].State == EFoot::Down && Pushed.Feet[F].State == EFoot::Down) { Slid += std::abs(Pushed.Feet[F].X - Was.Feet[F].X); }
				if (Was.Feet[F].State != EFoot::Step && Pushed.Feet[F].State == EFoot::Step) { ++Steps; }
			}
		}
		Check(Steps >= 3, "a body that is pushed takes steps");
		Check(Slid < 40.0, "and hardly slides, though pushed faster than it can step");
		Check(std::max(FFootHold::Strain(Pushed.Feet[0]), FFootHold::Strain(Pushed.Feet[1])) <= 1.0, "it ends with its feet under it");

		// A foot the clip lifts goes with the clip; off the ground nothing holds it.
		Want[0].Height = 20.0;
		Pushed.Step(Want, true, Dt);
		Check(Pushed.Feet[0].State == EFoot::Free, "the clip lifts a foot");
		for (int I = 0; I < 60; ++I) { Stand(200.0 + 10.0 * I, 0.0); Pushed.Step(Want, false, Dt); }
		Check(std::hypot(Pushed.Feet[1].OffX, Pushed.Feet[1].OffY) < 0.5 && std::abs(Pushed.Hips()) < 0.1, "in the air the clip has the feet");
	}

	void TestBlend()
	{
		using namespace GP::Blend;
		Check(Near(Offset(10.0, 0.0, 0.0, 0.2), 10.0) && Near(Offset(10.0, 50.0, 0.0, 0.2), 10.0), "a blend starts where the body was");
		Check(Near(Offset(10.0, 50.0, 0.2, 0.2), 0.0) && Near(Offset(10.0, 50.0, 9.0, 0.2), 0.0) && Near(Offset(10.0, 50.0, 0.1, 0.0), 0.0), "and ends on the clip");
		const double H = 1e-5;
		Check(std::abs((Offset(10.0, 50.0, H, 0.2) - Offset(10.0, 50.0, 0.0, 0.2)) / H - 50.0) < 0.1, "it sets out at the speed the body had");
		Check(std::abs(Offset(10.0, 50.0, 0.2 - H, 0.2)) / H < 0.1, "and comes in at rest");
		double Last = 10.0;
		bool bFalls = true;
		for (int I = 1; I <= 20; ++I) { const double Now = Offset(10.0, 0.0, I * 0.01, 0.2); bFalls = bFalls && Now < Last; Last = Now; }
		Check(bFalls, "from rest it only ever comes closer");
		double Past = 0.0;
		for (int I = 0; I <= 20; ++I) { Past = std::max(Past, Offset(0.0, 100.0, I * 0.01, 0.2)); }
		Check(Past > 1.0 && Past < 5.0, "a body in full swing carries a little past, and comes back");
		Check(Near(Limit(50.0, 100.0), 1.0) && Near(Limit(400.0, 100.0), 0.25), "a wild speed is held to its limit");
	}

	void TestGait(const std::string& Root)
	{
		using namespace GP::Gait;
		Check(Near(Wrap(190.0), -170.0), "angles wrap past 180");
		Check(Near(Wrap(-540.0), 180.0), "angles wrap down to 180, never -180");
		Check(Choose(0.0, EWay::Forward, false) == EWay::Forward && Choose(180.0, EWay::Forward, false) == EWay::Back
			&& Choose(90.0, EWay::Forward, false) == EWay::Right && Choose(-90.0, EWay::Forward, false) == EWay::Left, "each quarter has its clip");
		bool bCovered = true, bClose = true;
		for (int Angle = -180; Angle <= 180; ++Angle)
		{
			for (int From = 0; From < 4; ++From)
			{
				for (const bool bMoving : {false, true})
				{
					const EWay Way = Choose(Angle, static_cast<EWay>(From), bMoving);
					const double Turn = std::abs(HipTurn(Angle, Way));
					bCovered = bCovered && Turn <= 70.0;
					bClose = bClose && (bMoving || Turn <= 60.0);
				}
			}
		}
		Check(bCovered && bClose, "the hips never turn more than 70 degrees, 60 from a standing start");
		Check(Choose(55.0, EWay::Forward, true) == EWay::Forward && Choose(55.0, EWay::Right, true) == EWay::Right
			&& Choose(65.0, EWay::Forward, true) == EWay::Right && Choose(115.0, EWay::Forward, false) == EWay::Right, "a path along a boundary keeps the clip it has");
		Check(Near(Rate(800.0, EWay::Forward, 1.0) * RunSpeed, 800.0), "the run's foot matches a Red Eye's speed");
		Check(Near(Rate(650.0, EWay::Back, 1.15) * BackSpeed * 1.15, 650.0), "and the Boss's, at its size");
		// The clips are made to the same speeds (metres in the script; build_shadow.py measures the
		// finished clips and stops if a planted foot strays from its number).
		const std::string Script = ReadFile(Root + "/Tools/blender/shadow_anim.py");
		const auto Made = [&Script](const char* Gait)
		{
			std::smatch Match;
			const std::regex Line("\"" + std::string(Gait) + "\": \\{\"speed\": ([0-9.]+)");
			return std::regex_search(Script, Match, Line) ? std::atof(Match[1].str().c_str()) * 100.0 : -1.0;
		};
		Check(Near(Made("run"), RunSpeed), "the run is made at RunSpeed");
		Check(Near(Made("side"), SideSpeed), "the sidestep is made at SideSpeed");
		Check(Near(Made("back"), BackSpeed), "the backpedal is made at BackSpeed");
	}
	void TestAttacks()
	{
		using namespace GP::Attacks;
		namespace D = GP::Defaults;
		// The Boss's list, as Shadows/GPShadow.cpp builds it.
		const FAttack List[] = {
			{0.0, 1600.0, D::BossShotWeight, 0.0, 1, 1, 0},
			{0.0, 2600.0, D::BossShotWeight, 0.0, 2, 2, 0},
			{0.0, D::BossLungeRange, D::BossLungeWeight, D::BossLungeCooldown, 1, 2, 0},
			{D::BossHeldMinRange, 2600.0, D::BossHeldWeight, D::BossHeldCooldown, 1, 2, 1},
			{D::BossSweepMinRange, D::BossSweepMaxRange, D::BossSweepWeight, D::BossSweepCooldown, 2, 2, 0}};
		constexpr int Count = 5;
		enum { Shot, Twin, Lunge, Held, Sweep };

		// One made-up fight: the player drifts in and out, and the Boss turns at half time.
		const auto Fight = [&List](std::uint64_t Seed)
		{
			FChooser Chooser;
			Chooser.Reset(Seed);
			std::vector<int> Made;
			for (int Index = 0; Index < 60; ++Index)
			{
				const double Distance = 700.0 + 600.0 * std::sin(Index * 0.7);
				Made.push_back(Chooser.Choose(List, Count, Distance, Index < 30 ? 1 : 2, Index * 2.4));
			}
			return Made;
		};
		Check(Fight(3) == Fight(3), "the same Boss in the same fight makes the same attacks");
		Check(Fight(3) != Fight(4), "another Boss makes others");

		bool bOpens = true, bPhase = true, bRange = true, bRest = true, bAlways = true;
		int Seen[Count] = {};
		for (std::uint64_t Seed = 0; Seed < 500; ++Seed)
		{
			const std::vector<int> Made = Fight(Seed);
			double Last[Count] = {-100.0, -100.0, -100.0, -100.0, -100.0};
			bOpens = bOpens && Made[0] != Held;
			for (int Index = 0; Index < static_cast<int>(Made.size()); ++Index)
			{
				const int Choice = Made[static_cast<std::size_t>(Index)];
				bAlways = bAlways && Choice >= 0;
				if (Choice < 0)
				{
					continue;
				}
				const double Distance = 700.0 + 600.0 * std::sin(Index * 0.7);
				const int Phase = Index < 30 ? 1 : 2;
				++Seen[Choice];
				bPhase = bPhase && Phase >= List[Choice].FirstPhase && Phase <= List[Choice].LastPhase;
				bRange = bRange && Distance >= List[Choice].MinRange && Distance <= List[Choice].MaxRange;
				bRest = bRest && Index * 2.4 - Last[Choice] >= List[Choice].Cooldown - 1e-9;
				Last[Choice] = Index * 2.4;
			}
		}
		Check(bAlways, "in range, the Boss always has an attack");
		Check(bOpens, "the held shot is never a Boss's first attack");
		Check(bPhase, "every attack keeps to its phase");
		Check(bRange, "every attack keeps to its range");
		Check(bRest, "every attack rests for its cooldown");
		Check(Seen[Shot] > 0 && Seen[Twin] > 0 && Seen[Lunge] > 0 && Seen[Held] > 0 && Seen[Sweep] > 0, "every attack is used");
		Check(Seen[Shot] > Seen[Held] && Seen[Twin] > Seen[Sweep], "the plain shots stay the most common");

		// No luck: at mid range in phase two, every Boss shows every attack that fits within eight.
		bool bAll = true;
		for (std::uint64_t Seed = 0; Seed < 2000; ++Seed)
		{
			FChooser Chooser;
			Chooser.Reset(Seed);
			std::set<int> Shown;
			for (int Index = 0; Index < 8; ++Index)
			{
				Shown.insert(Chooser.Choose(List, Count, 1200.0, 2, Index * 2.65));
			}
			bAll = bAll && Shown.count(Twin) && Shown.count(Held) && Shown.count(Sweep);
		}
		Check(bAll, "no Boss leaves an attack out by luck");

		// Linked attacks: the second half follows, unless the first is parried or too long has passed.
		{
			FChooser Chooser;
			Chooser.Reset(7);
			Chooser.Queue(Shot, 1.5);
			Check(Chooser.AnyFits(List, Count, 5000.0, 2, 1.0) && Chooser.Choose(List, Count, 1200.0, 2, 1.0) == Shot, "a linked attack comes next, whatever its phase");
			Check(!Chooser.HasQueued(1.1), "and only once");
			Chooser.Queue(Shot, 3.0);
			Chooser.Cancel();
			Check(Chooser.Choose(List, Count, 1200.0, 2, 2.0) != Shot, "a parry breaks the link");
			Chooser.Queue(Shot, 3.0);
			Check(Chooser.Choose(List, Count, 1200.0, 2, 9.0) != Shot, "a link does not wait for ever");
		}

		// Weights hold: at arm's length, first attack, the lunge against the plain shot is 5 to 3.
		int Lunges = 0;
		for (std::uint64_t Seed = 0; Seed < 20000; ++Seed)
		{
			FChooser Chooser;
			Chooser.Reset(Seed);
			Lunges += Chooser.Choose(List, Count, 300.0, 1, 0.0) == Lunge ? 1 : 0;
		}
		const double Share = D::BossLungeWeight / (D::BossLungeWeight + D::BossShotWeight);
		Check(std::fabs(Lunges / 20000.0 - Share) < 0.015, "attacks come in proportion to their weights");

		FChooser Empty;
		Empty.Reset(1);
		Check(Empty.Choose(List, Count, 5000.0, 1, 0.0) == -1 && Empty.GetMade() == 0, "out of range nothing is chosen, and the order is not used up");
		Check(!Empty.AnyFits(List, Count, 5000.0, 1, 0.0) && Empty.AnyFits(List, Count, 1000.0, 1, 0.0), "AnyFits agrees");

		// Fairness. The held shot: a parry pressed as the plain shot would have come has closed again
		// before the slug leaves, and there is time to recover and press again.
		Check(D::BossHeldWindUp > D::BossP1WindUp + D::ParryWindow + D::Recovery, "an early parry misses the held shot, but there is time for a second");
		// The lunge: where a player running at Speed away (or sideways) ends up from the Boss at the strike.
		const auto AtStrike = [](double Start, double Reaction, double Away, double Sideways)
		{
			const double Running = std::max(0.0, D::BossLungeWindUp - D::BossLungeDash - Reaction);
			const double X = Start + Away * Running, Y = Sideways * Running;
			const double Before = std::hypot(X, Y);
			const double Sprung = SpringSpeed(Before, D::BossLungeRange, D::BossLungeDash) * D::BossLungeDash;
			const double Dash = D::BossLungeDash;
			return std::hypot(X * (1.0 - Sprung / Before) + Away * Dash, Y * (1.0 - Sprung / Before) + Sideways * Dash);
		};
		Check(AtStrike(D::BossLungeRange, 0.35, 0.0, 0.0) <= D::BossLungeReach && AtStrike(150.0, 0.35, 0.0, 0.0) <= D::BossLungeReach, "the lunge reaches a player who stands still");
		Check(AtStrike(D::BossLungeRange, 0.35, D::RunSpeed, 0.0) > D::BossLungeReach && AtStrike(150.0, 0.35, D::RunSpeed, 0.0) > D::BossLungeReach, "running straight away dodges it, near or far");
		Check(AtStrike(300.0, 0.6, 0.0, D::RunSpeed) <= D::BossLungeReach, "a late sidestep does not");
		Check(D::BossLungeWindUp >= D::RedWindUp && D::BossLungeDash < D::BossLungeWindUp, "the lunge warns for longer than a Red Eye's");
		// The sweep: a bounce clears it with time to spare, and no gap near enough to matter is safe by luck.
		const double Clear = D::BossSweepHeight + 20.0 + 5.0; // the slug's top, and a little
		const double Rise = D::BounceVelocity;
		const double Gravity = Rise * Rise / (2.0 * 196.0); // the bounce is 196 cm high
		const double Above = 2.0 * std::sqrt(2.0 * (196.0 - Clear) / Gravity);
		Check(Above > 0.35, "a bounce is over the sweep for more than a third of a second");
		const double Fan = (D::BossSweepSlugs - 1) * 0.5 * D::BossSweepSpacing;
		Check(Fan >= 30.0 && Fan <= 60.0, "the fan is wide, but not a circle");
		Check(2.0 * 700.0 * std::sin(D::BossSweepSpacing * 0.5 * 3.14159265 / 180.0) < 110.0, "within 7 m there is no gap to stand in");
	}

	void TestGuard()
	{
		using namespace GP::Guard;
		namespace D = GP::Defaults;
		FParams P;
		P.Hits = D::BossGuardHits;
		P.Memory = D::BossGuardMemory;
		P.Raise = D::BossGuardRaise;
		P.Time = D::BossGuardTime;
		P.Rest = D::BossGuardRest;
		FGuard Guard;
		Guard.SetParams(P);
		Guard.Reset();
		const double Gap = 1.0 / D::FireRate;

		int Landed = 0;
		double Now = 10.0;
		while (!Guard.Stops(Now) && Landed < 100)
		{
			Guard.OnHit(Now, true);
			++Landed;
			Now += Gap;
		}
		Check(Landed >= D::BossGuardHits && Landed <= D::BossGuardHits + 1, "holding the trigger raises the guard after a few hits");
		Check(!Guard.OnHit(Now, true) && Guard.Stops(Now), "and shooting on neither breaks nor renews it");
		const double Raised = 10.0 + (D::BossGuardHits - 1) * Gap;
		Check(Guard.IsRaised(Raised) && !Guard.Stops(Raised + 0.1) && Guard.Stops(Raised + 0.16), "the arm takes a moment to come up");
		Check(!Guard.IsRaised(Raised + D::BossGuardRaise + D::BossGuardTime + 0.01), "it comes down by itself");

		Guard.Reset();
		bool bUp = false;
		for (int Index = 0; Index < 40; ++Index)
		{
			bUp = bUp || Guard.OnHit(20.0 + Index * (D::BossGuardMemory + 0.05), true);
		}
		Check(!bUp, "a patient shooter never meets it");
		for (int Index = 0; Index < 40; ++Index)
		{
			bUp = bUp || Guard.OnHit(100.0 + Index * Gap, false);
		}
		Check(!bUp && !Guard.IsRaised(107.0), "it cannot guard while it attacks, recovers or staggers: every hit lands");

		Guard.Reset();
		for (int Index = 0; Index < D::BossGuardHits; ++Index)
		{
			Guard.OnHit(200.0 + Index * Gap, true);
		}
		Guard.Drop(201.0);
		Check(!Guard.Stops(201.0), "attacking, a parry or a Hand Cannon drops it at once");
		bUp = false;
		for (double After = 0.0; After < D::BossGuardRest; After += 0.05)
		{
			bUp = bUp || Guard.OnHit(201.0 + After, true);
		}
		Check(!bUp, "and it rests before it can guard again");
	}

	void TestPlaytest()
	{
		using namespace GP::Playtest;
		const auto At = [](double Time, double X, int Health, int Ammo, int Red = 1, int Green = 3, int Boss = 0)
		{
			FSample Out;
			Out.Time = Time;
			Out.X = X;
			Out.Health = Health;
			Out.MaxHealth = 100;
			Out.Ammo = Ammo;
			Out.Alive[0] = Red;
			Out.Alive[1] = Green;
			Out.Alive[2] = Boss;
			return Out;
		};
		FTracker T;
		FSummary None;
		const auto Finish = [&T](double Time)
		{
			FSummary Out;
			Check(T.End(Time, Out), "a recorded run ends with a summary");
			return Out;
		};
		T.OnKill(At(0.5, 0.0, 100, 51), EKind::Red, EMethod::Parry);
		T.OnHit(EKind::Red);
		T.Sample(At(0.0, 0.0, 10, 0));
		Check(!T.IsActive() && !T.End(1.0, None), "nothing is recorded before a run begins");

		// Movement: 10 s running, then 5 s standing.
		T.Begin(100.0, true);
		for (int Step = 0; Step <= 150; ++Step)
		{
			T.Sample(At(100.0 + Step * 0.1, std::min(Step, 100) * 95.0, 100, 51));
		}
		FSummary S = Finish(115.0);
		Check(Near(S.Seconds, 15.0) && std::fabs(S.Distance - 9500.0) < 0.01, "a run's time and distance");
		Check(std::fabs(S.StillSeconds - 5.0) < 0.01, "standing still is timed");
		Check(S.LongestSpot > 4.99 && S.LongestSpot < 5.5, "holding a spot is timed from arriving near it");
		Check(S.Health.Spells == 0 && S.Ammo.Spells == 0, "full supplies are not low");
		Check(!T.IsActive(), "finishing stops the recording");

		// Pacing on the spot is moving, but it is still one spot.
		T.Begin(0.0, true);
		for (int Step = 0; Step <= 100; ++Step)
		{
			T.Sample(At(Step * 0.1, Step % 2 ? 95.0 : 0.0, 100, 51));
		}
		S = Finish(10.0);
		Check(S.StillSeconds < 0.01 && Near(S.LongestSpot, 10.0), "pacing in place is moving but holds one spot");

		// Low on health: one spell, judged once, by its first kill.
		T.Begin(0.0, true);
		T.Sample(At(0.0, 0.0, 41, 51));
		T.OnKill(At(0.5, 0.0, 41, 51), EKind::Red, EMethod::FingerGun);
		T.Sample(At(1.0, 0.0, 40, 51));
		T.OnKill(At(1.5, 0.0, 40, 51), EKind::Red, EMethod::Parry);
		T.OnKill(At(1.6, 0.0, 40, 51), EKind::Green, EMethod::FingerGun);
		T.Sample(At(2.0, 0.0, 40, 51));
		T.Sample(At(3.0, 0.0, 60, 51));
		T.OnKill(At(3.5, 0.0, 60, 51), EKind::Green, EMethod::FingerGun);
		S = Finish(4.0);
		Check(S.Health.Spells == 1 && S.Health.FirstKills == 1 && S.Health.Matched == 1 && S.Health.ByParry == 1, "a low spell is judged by its first kill only");
		Check(Near(S.Health.ExpectedByChance, 0.25), "one Red among four living: a random target matches a quarter of the time");
		Check(Near(S.Health.Seconds, 2.0), "time spent low");
		Check(S.TotalKills() == 4 && S.KillsBy(EMethod::Parry) == 1 && S.KillsOf(EKind::Green) == 2, "kills by kind and by method");

		// Ammunition: a Red Eye does not help, a Boss does; recovering without a kill is not judged.
		T.Begin(0.0, true);
		T.Sample(At(0.0, 0.0, 100, 17));
		T.OnKill(At(0.5, 0.0, 100, 17), EKind::Red, EMethod::FingerGun);
		T.Sample(At(1.0, 0.0, 100, 18));
		T.Sample(At(2.0, 0.0, 100, 5, 1, 0, 1));
		T.OnKill(At(2.5, 0.0, 100, 5, 1, 0, 1), EKind::Boss, EMethod::RageShot);
		T.Sample(At(3.0, 0.0, 100, 68));
		T.Sample(At(4.0, 0.0, 100, 3));
		T.Sample(At(5.0, 0.0, 100, 40));
		S = Finish(5.0);
		Check(S.Ammo.Spells == 3 && S.Ammo.FirstKills == 2 && S.Ammo.Matched == 1, "a Boss refills ammo, a Red Eye does not");
		Check(Near(S.Ammo.ExpectedByChance, 0.75 + 0.5), "chance adds up over spells");

		// The killing shot spends the ammunition that makes the player low: a spell begins, but this
		// target was not chosen because of it. The next kill is.
		T.Begin(0.0, true);
		T.Sample(At(0.9, 0.0, 100, 18));
		T.Sample(At(1.0, 0.0, 100, 18));
		T.OnKill(At(1.0, 0.0, 100, 17), EKind::Red, EMethod::FingerGun);
		T.Sample(At(1.1, 0.0, 100, 17));
		T.Sample(At(1.2, 0.0, 100, 16));
		T.OnKill(At(1.2, 0.0, 100, 16, 0, 1), EKind::Green, EMethod::FingerGun);
		S = Finish(2.0);
		Check(S.Ammo.Spells == 1 && S.Ammo.FirstKills == 1 && S.Ammo.Matched == 1, "the shot that crosses the line is not judged; the next kill is");
		Check(Near(S.Ammo.ExpectedByChance, 1.0), "the living are counted at the kill, not a tick earlier");

		// Everything in one frame has one time: sample, hit (seen by the first kill), kill, kill. Their
		// order cannot be told, so neither kill is judged; one in a later frame is.
		T.Begin(0.0, true);
		T.Sample(At(1.0, 0.0, 60, 51));
		T.OnHit(EKind::Red);
		T.OnKill(At(1.0, 0.0, 40, 51), EKind::Green, EMethod::FingerGun);
		T.OnKill(At(1.0, 0.0, 40, 51), EKind::Green, EMethod::Parry);
		T.Sample(At(1.0, 0.0, 40, 51));
		T.OnKill(At(1.1, 0.0, 40, 51), EKind::Red, EMethod::FingerGun);
		S = Finish(2.0);
		Check(S.TotalKills() == 3 && S.Health.Spells == 1 && S.Health.FirstKills == 1 && S.Health.Matched == 1, "events sharing one time stamp are left unjudged, and the spell stays open");

		// The line crossed after one frame's sample and first seen by a kill in the next frame: also left
		// out (conservative sampling), and the spell waits for a later kill.
		T.Begin(0.0, true);
		T.Sample(At(1.0, 0.0, 60, 51));
		T.OnKill(At(1.006, 0.0, 40, 51), EKind::Green, EMethod::FingerGun);
		T.OnKill(At(1.012, 0.0, 40, 51), EKind::Red, EMethod::FingerGun);
		S = Finish(2.0);
		Check(S.Health.Spells == 1 && S.Health.FirstKills == 1 && S.Health.Matched == 1, "a spell first seen by a kill is not judged by it; the next kill is");

		// The same, with the reward ending the spell at once.
		T.Begin(0.0, true);
		T.Sample(At(1.0, 0.0, 100, 18));
		T.OnKill(At(1.0, 0.0, 100, 17), EKind::Green, EMethod::FingerGun);
		T.Sample(At(1.1, 0.0, 100, 34));
		S = Finish(2.0);
		Check(S.Ammo.Spells == 1 && S.Ammo.FirstKills == 0 && !S.Ammo.bLow, "a spell the reward ends at once is judged by nothing");

		// Damage and a kill in one tick; then two kills in one tick, the first one's reward ending the spell.
		T.Begin(0.0, true);
		T.Sample(At(1.0, 0.0, 60, 51));
		T.OnKill(At(1.0, 0.0, 40, 51), EKind::Red, EMethod::Parry);
		S = Finish(2.0);
		Check(S.Health.Spells == 1 && S.Health.FirstKills == 0, "damage in the same tick as a kill is not judged by it");
		T.Begin(0.0, true);
		T.Sample(At(0.5, 0.0, 40, 10));
		T.OnKill(At(1.0, 0.0, 40, 10), EKind::Red, EMethod::Parry);
		T.OnKill(At(1.0, 0.0, 60, 10), EKind::Green, EMethod::Parry);
		S = Finish(2.0);
		Check(S.Health.FirstKills == 1 && S.Health.Matched == 1 && S.Ammo.FirstKills == 1 && S.Ammo.Matched == 0, "each spell takes the first of two kills in one tick");

		// Low, recovered, low again, with no kill between: two spells, and the kill answers only the second.
		// Recovering and relapsing between samples goes unseen: one spell (a documented limit).
		T.Begin(0.0, true);
		T.Sample(At(1.0, 0.0, 40, 51));
		T.Sample(At(2.0, 0.0, 60, 51));
		T.Sample(At(3.0, 0.0, 40, 51));
		T.OnKill(At(3.5, 0.0, 40, 51), EKind::Red, EMethod::Parry);
		T.OnKill(At(3.6, 0.0, 40, 51), EKind::Red, EMethod::Parry);
		S = Finish(4.0);
		Check(S.Health.Spells == 2 && S.Health.FirstKills == 1 && S.Health.Matched == 1 && Near(S.Health.Seconds, 2.0), "a relapse is a new spell, and the unanswered one stays unanswered");
		T.Begin(0.0, true);
		T.Sample(At(1.0, 0.0, 40, 51));
		T.Sample(At(2.0, 0.0, 60, 51));
		T.OnKill(At(2.5, 0.0, 40, 51), EKind::Red, EMethod::Parry);
		S = Finish(4.0);
		Check(S.Health.Spells == 2 && S.Health.FirstKills == 0, "a relapse first seen by a kill is not answered by it");

		// Ending between samples: low until the end, while a spell already over gains nothing.
		T.Begin(0.0, true);
		T.Sample(At(1.0, 0.0, 40, 10));
		T.Sample(At(2.0, 0.0, 40, 51));
		S = Finish(2.25);
		Check(Near(S.Health.Seconds, 1.25) && Near(S.Ammo.Seconds, 1.0) && Near(S.LongestSpot, 1.0) && Near(S.StillSeconds, 1.0) && Near(S.Seconds, 2.25), "a run that ends between samples stays low until its end; place and movement stop at the last sample");

		// Over in the frame it began: no sample is not a gap of zero, and the summary is still sound.
		T.Begin(5.0, true);
		Check(T.Unsampled(5.0) < 0.0, "no sample yet is told apart from no gap");
		S = Finish(5.0);
		Check(Near(S.Seconds, 0.0) && Near(S.Distance, 0.0) && S.Health.Spells == 0 && ToText(S).find("nan") == std::string::npos, "a run with no sample is empty, not wrong");
		T.Begin(5.0, true);
		T.Sample(At(5.0, 0.0, 100, 51));
		Check(Near(T.Unsampled(5.0), 0.0) && Near(T.Unsampled(5.25), 0.25), "the gap is measured from the last sample");
		T.Cancel();

		// A new world's clock starts again from zero: nothing pending or timed is carried back.
		T.Begin(500.0, true);
		T.Sample(At(500.0, 0.0, 10, 0));
		T.Begin(0.0, true);
		T.Sample(At(0.0, 900.0, 40, 51));
		T.OnKill(At(1.0, 900.0, 40, 51), EKind::Red, EMethod::Parry);
		S = Finish(2.0);
		Check(Near(S.Seconds, 2.0) && Near(S.Distance, 0.0) && S.Health.Spells == 1 && S.Health.FirstKills == 1 && S.Ammo.Spells == 0, "a clock that starts again carries nothing over");

		// A death that was not the player's doing is counted as such and judges nothing.
		T.Begin(0.0, true);
		T.Sample(At(0.0, 0.0, 10, 0));
		T.OnKill(At(1.0, 0.0, 10, 0), EKind::Red, EMethod::Other);
		T.OnKill(At(1.0, 0.0, 10, 0), EKind::Green, EMethod::FingerGun);
		S = Finish(2.0);
		Check(S.TotalKills() == 2 && S.KillsBy(EMethod::Other) == 1 && S.KillsBy(EMethod::Parry) == 0, "a kill by nobody is not a weapon's");
		Check(S.Health.FirstKills == 1 && S.Health.Matched == 0 && S.Ammo.Matched == 1, "nor does it use up the choice: the player's next kill is judged");

		// A second look within a tick must not lose distance.
		T.Begin(0.0, true);
		T.Sample(At(0.0, 0.0, 100, 51));
		T.Sample(At(0.0, 50.0, 100, 51));
		T.Sample(At(0.1, 95.0, 100, 51));
		Check(Near(Finish(0.1).Distance, 95.0), "sampling twice in a tick keeps the distance");

		// One run, one summary; turning the notes off discards; turning them on midway waits for the next run.
		T.Begin(0.0, true);
		T.OnKill(At(0.5, 0.0, 100, 51), EKind::Red, EMethod::Parry);
		Finish(1.0);
		Check(!T.End(1.0, None), "a second ending gives nothing");
		T.OnKill(At(0.5, 0.0, 100, 51), EKind::Red, EMethod::Parry);
		T.OnHit(EKind::Red);
		T.OnDeath(EKind::Red);
		Check(!T.End(2.0, None), "events after the end do not revive the run");
		T.Begin(0.0, true);
		T.OnKill(At(0.5, 0.0, 100, 51), EKind::Red, EMethod::Parry);
		T.Cancel();
		Check(!T.End(1.0, None), "turned off midway, the run is discarded");
		T.Begin(0.0, false);
		T.Sample(At(0.0, 0.0, 10, 0));
		T.OnKill(At(0.5, 0.0, 100, 51), EKind::Red, EMethod::Parry);
		Check(!T.End(1.0, None), "a run begun with the notes off is never recorded");
		T.Begin(5.0, true);
		S = Finish(6.0);
		Check(S.TotalKills() == 0 && S.TotalHits() == 0 && S.Health.Spells == 0 && Near(S.Distance, 0.0), "nothing of a discarded run reaches the next");

		// Abandoned mid-spell far away: the retry starts from its own first sample.
		T.Begin(0.0, true);
		T.Sample(At(0.0, 0.0, 10, 0));
		T.Sample(At(1.0, 5000.0, 10, 0));
		Finish(1.0);
		T.Begin(1.0, true);
		T.Sample(At(1.0, 0.0, 100, 51));
		T.Sample(At(2.0, 0.0, 100, 51));
		S = Finish(2.0);
		Check(Near(S.Distance, 0.0) && S.Health.Spells == 0 && S.Ammo.Spells == 0 && Near(S.LongestSpot, 1.0), "a retry inherits no place, distance or low spell");

		// Death: the fatal hit counts, and names who did it. A new run starts clean.
		T.Begin(0.0, true);
		T.OnHit(EKind::Green);
		T.OnDeath(EKind::Boss);
		S = Finish(9.0);
		T.OnHit(EKind::Boss); // the game reports the damage after the death it caused
		Check(S.bDied && S.KilledBy == EKind::Boss && S.TotalHits() == 2 && S.HitsTaken[2] == 1, "the fatal hit is counted and named");
		T.Begin(20.0, true);
		Check(Finish(21.0).TotalHits() == 0, "a new run starts clean");

		S.Version = "1.2.3";
		S.When = "now";
		S.Ending = "a \"quoted\"\nending";
		const std::string Json = ToJson(S);
		Check(Json.find("a \\\"quoted\\\" ending") != std::string::npos && Json.find('\n') == std::string::npos, "JSON text is escaped and stays on one line");
		Check(Json.find("\"killedBy\":\"Boss\"") != std::string::npos && Json.find("nan") == std::string::npos, "JSON names the killer");
		const std::string Text = ToText(FSummary());
		Check(Text.find("nan") == std::string::npos && Text.find("inf") == std::string::npos, "an empty run divides by nothing");
	}
}

int main(int ArgCount, char** Args)
{
	const std::string Root = ArgCount > 1 ? Args[1] : ".";
	TestRules();
	TestDefaults();
	TestDefend();
	TestScore();
	TestPalette(Root);
	TestWaves(Root);
	TestBindings();
	TestViewAndAssist();
	TestDisplay();
	TestAchievements();
	TestPadPrompts();
	TestFeel();
	TestMotion();
	TestFeelLessons();
	TestGait(Root);
	TestBody();
	TestBlend();
	TestAttacks();
	TestGuard();
	TestPlaytest();
	std::printf("core tests: %d checks, %d failed\n", Checks, Failures);
	return Failures == 0 ? 0 : 1;
}
