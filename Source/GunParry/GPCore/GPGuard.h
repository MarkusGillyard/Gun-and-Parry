// Copyright 2026-2027 Cinqic. All rights reserved.
// Pure C++ (no engine headers): built by the engine and by Tests/Core/run.sh.
//
// The Boss's guard: the player's own Defend, turned on the player. Shot again and again while it is
// not attacking, it raises its forearm and the Finger Gun does nothing but waste ammunition. The way
// past it is what the game has taught all along: hold fire, let it attack, parry. It cannot guard while
// it winds up, recovers or staggers, so every attack is also an opening.
//
//   Open --Hits hits, none more than Memory apart--> Raising (Raise seconds; shots still land)
//   Raising --> Up (Time seconds) --> Open, and not again for Rest seconds
//   any --Drop (it attacks, a Hand Cannon hits it, it is parried)--> Open, same rest
//
// Times are game time in seconds; state follows from the times alone, never from the frame rate.
#pragma once

namespace GP::Guard
{
	struct FParams
	{
		int Hits = 4;
		double Memory = 1.0;
		double Raise = 0.15;
		double Time = 1.2;
		double Rest = 2.0;
	};

	class FGuard
	{
	public:
		void SetParams(const FParams& InParams) { Params = InParams; }

		void Reset()
		{
			Count = 0;
			LastHit = RaisedAt = -1.0e18;
			ReadyAt = -1.0e18;
			bRaised = false;
		}

		// A shot landed. bCanGuard: the Boss is free to raise its arm. True if this one makes it do so.
		bool OnHit(double Now, bool bCanGuard)
		{
			Advance(Now);
			if (bRaised || !bCanGuard || Now < ReadyAt)
			{
				Count = 0;
				return false;
			}
			Count = Now - LastHit <= Params.Memory ? Count + 1 : 1;
			LastHit = Now;
			if (Count < Params.Hits)
			{
				return false;
			}
			Count = 0;
			bRaised = true;
			RaisedAt = Now;
			return true;
		}

		void Drop(double Now)
		{
			Advance(Now);
			if (bRaised)
			{
				bRaised = false;
				ReadyAt = Now + Params.Rest;
			}
			Count = 0;
		}

		// The arm is up or on its way up.
		bool IsRaised(double Now) const { return bRaised && Now < RaisedAt + Params.Raise + Params.Time; }
		// Shots are stopped.
		bool Stops(double Now) const { return IsRaised(Now) && Now >= RaisedAt + Params.Raise; }

	private:
		void Advance(double Now)
		{
			if (bRaised && !IsRaised(Now))
			{
				bRaised = false;
				ReadyAt = RaisedAt + Params.Raise + Params.Time + Params.Rest;
			}
		}

		FParams Params;
		int Count = 0;
		double LastHit = -1.0e18;
		double RaisedAt = -1.0e18;
		double ReadyAt = -1.0e18;
		bool bRaised = false;
	};
}
