// Copyright 2026-2027 Cinqic. All rights reserved.
// Pure C++ (no engine headers): built by the engine and by Tests/Core/run.sh.
//
// The Defend button (First Direction section 7): one button, four states.
//
//   Idle --press--> ParryWindow (0.25 s)
//   ParryWindow --ends, still held--> Block (while held)
//   ParryWindow --ends, released, nothing caught--> Recovery (0.2 s) --> Idle
//   ParryWindow --ends, released, something caught--> Idle (Defend is ready again at once)
//   Recovery --press--> Block (the only anti-mash rule)
//   Block --release--> Idle
//
// An attack that arrives inside the arc during the window is parried, and the window stays open
// ParryExtension longer so a second hit is caught too. During Block it is blocked. Anything else,
// or anything outside the arc, hits.
//
// Every time is game time in seconds, and state changes happen at the exact time they are due
// (a window that ends at 1.25 s ends at 1.25 s, however late the next frame is), so the result of
// a sequence of presses, releases and contacts never depends on the frame rate. Callers pass each
// event with its own time, in time order.
#pragma once

#include <cmath>

namespace GP::Defend
{
	enum class EState { Idle, ParryWindow, Block, Recovery };
	enum class EResult { Hit, Blocked, Parried };

	struct FParams
	{
		double ParryWindow = 0.25;
		double ParryExtension = 0.1;
		double Recovery = 0.2;
		double ArcDegrees = 220.0;
	};

	// The angle, in degrees within [-180, 180], from the aim direction to the direction an attack
	// comes from (both as yaw in degrees). 0 is straight ahead.
	inline double RelativeAngle(double AimYaw, double FromYaw)
	{
		double Delta = std::fmod(FromYaw - AimYaw, 360.0);
		if (Delta > 180.0)
		{
			Delta -= 360.0;
		}
		else if (Delta < -180.0)
		{
			Delta += 360.0;
		}
		return Delta;
	}

	class FMachine
	{
	public:
		explicit FMachine(const FParams& InParams = FParams()) : Params(InParams) {}

		void SetParams(const FParams& InParams) { Params = InParams; }
		const FParams& GetParams() const { return Params; }

		void Reset()
		{
			State = EState::Idle;
			bHeld = false;
			bCaught = false;
			WindowEnd = RecoveryEnd = 0.0;
			LastPress = LastContact = -1.0;
		}

		// Moves through every state change due at or before Time.
		void Advance(double Time)
		{
			for (;;)
			{
				if (State == EState::ParryWindow && Time >= WindowEnd)
				{
					if (bHeld)
					{
						State = EState::Block;
					}
					else if (bCaught)
					{
						State = EState::Idle;
					}
					else
					{
						State = EState::Recovery;
						RecoveryEnd = WindowEnd + Params.Recovery;
					}
					continue;
				}
				if (State == EState::Recovery && Time >= RecoveryEnd)
				{
					State = EState::Idle;
					continue;
				}
				return;
			}
		}

		void Press(double Time)
		{
			Advance(Time);
			bHeld = true;
			LastPress = Time;
			switch (State)
			{
			case EState::Idle:
				OpenWindow(Time);
				break;
			case EState::ParryWindow:
				if (bCaught)
				{
					OpenWindow(Time); // after a catch, Defend is ready again at once
				}
				break;
			case EState::Recovery:
				State = EState::Block;
				break;
			case EState::Block:
				break;
			}
		}

		void Release(double Time)
		{
			Advance(Time);
			bHeld = false;
			if (State == EState::Block)
			{
				State = EState::Idle;
			}
		}

		// An attack lands at Time from RelativeAngleDegrees (see RelativeAngle).
		EResult Contact(double Time, double RelativeAngleDegrees)
		{
			Advance(Time);
			LastContact = Time;
			const bool bInArc = std::fabs(RelativeAngleDegrees) <= Params.ArcDegrees * 0.5 + 1e-9;
			if (!bInArc)
			{
				return EResult::Hit;
			}
			if (State == EState::ParryWindow)
			{
				bCaught = true;
				const double Extended = Time + Params.ParryExtension;
				WindowEnd = Extended > WindowEnd ? Extended : WindowEnd;
				return EResult::Parried;
			}
			if (State == EState::Block)
			{
				return EResult::Blocked;
			}
			return EResult::Hit;
		}

		EState GetState() const { return State; }
		bool IsHeld() const { return bHeld; }
		bool IsBlocking() const { return State == EState::Block; }
		double GetLastPress() const { return LastPress; }
		double GetLastContact() const { return LastContact; }
		double GetWindowEnd() const { return WindowEnd; }

	private:
		void OpenWindow(double Time)
		{
			State = EState::ParryWindow;
			bCaught = false;
			WindowEnd = Time + Params.ParryWindow;
		}

		FParams Params;
		EState State = EState::Idle;
		bool bHeld = false;
		bool bCaught = false;
		double WindowEnd = 0.0;
		double RecoveryEnd = 0.0;
		double LastPress = -1.0;
		double LastContact = -1.0;
	};

	// Counters queued by parries: each fires Delay after its parry, at least Spacing after the
	// previous one, at most Cap waiting at once (section 7: 80 ms apart, up to five).
	struct FCounterQueue
	{
		static constexpr int MaxCap = 16;
		double Times[MaxCap] = {};
		int Count = 0;

		// Returns false when the queue is full.
		bool Add(double ParryTime, double Delay, double Spacing, int Cap)
		{
			const int Limit = Cap < MaxCap ? Cap : MaxCap;
			if (Count >= Limit)
			{
				return false;
			}
			double At = ParryTime + Delay;
			if (Count > 0 && At < Times[Count - 1] + Spacing)
			{
				At = Times[Count - 1] + Spacing;
			}
			Times[Count++] = At;
			return true;
		}

		// Removes and returns how many counters are due by Time.
		int PopDue(double Time)
		{
			int Due = 0;
			while (Due < Count && Times[Due] <= Time + 1e-9)
			{
				++Due;
			}
			for (int Index = Due; Index < Count; ++Index)
			{
				Times[Index - Due] = Times[Index];
			}
			Count -= Due;
			return Due;
		}

		void Clear() { Count = 0; }
	};
}
