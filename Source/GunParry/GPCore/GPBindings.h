// Copyright 2026-2027 Cinqic. All rights reserved.
// Pure C++ (no engine headers): built by the engine and by Tests/Core/run.sh.
//
// Remappable controls (First Direction sections 5 and 17): "Everything can be remapped, with
// conflict warnings ... A bumper-jumper preset is included."
//
// Each action has one keyboard & mouse key and one controller button, named as Unreal names its
// keys (FKey names: "LeftMouseButton", "Gamepad_RightTrigger"). Defend also has a mirror button
// (the left bumper) on the standard controller layout. Binding a key that another action already
// uses on the same device swaps the two, so no key ever does two things; the caller shows which
// action was swapped (the conflict warning). Taking a key from an action while binding one that had
// none (Parry only) leaves the other unbound, and the warning says so.
//
// Fixed, never remapped: look (mouse and right stick), controller movement (left stick), and Pause
// (Esc / Start), so a player can always reach the menus to undo a bad binding.
#pragma once

#include <array>
#include <cmath>
#include <string>

namespace GP::Bindings
{
	enum class EAction
	{
		Fire,
		Defend,
		Parry,      // a separate parry-only input (unbound by default), for toggle block
		Bounce,
		Reload,
		Rage,
		Retry,
		MoveForward, // keyboard only: the left stick always moves
		MoveBack,
		MoveLeft,
		MoveRight,
		Count
	};

	constexpr int ActionCount = static_cast<int>(EAction::Count);

	enum class EDevice { Keyboard, Pad };

	struct FBinding
	{
		std::string Keyboard;
		std::string Pad;
		std::string PadMirror; // a second controller button for the same action (Defend's bumper)
	};

	using FTable = std::array<FBinding, ActionCount>;

	inline const char* ActionName(EAction Action)
	{
		switch (Action)
		{
		case EAction::Fire: return "FIRE";
		case EAction::Defend: return "DEFEND";
		case EAction::Parry: return "PARRY ONLY";
		case EAction::Bounce: return "BOUNCE";
		case EAction::Reload: return "RELOAD";
		case EAction::Rage: return "SHADOW RAGE";
		case EAction::Retry: return "RETRY (HOLD)";
		case EAction::MoveForward: return "MOVE FORWARD";
		case EAction::MoveBack: return "MOVE BACK";
		case EAction::MoveLeft: return "MOVE LEFT";
		case EAction::MoveRight: return "MOVE RIGHT";
		default: return "";
		}
	}

	// The save-file name of an action (stable; never shown).
	inline const char* ActionId(EAction Action)
	{
		switch (Action)
		{
		case EAction::Fire: return "Fire";
		case EAction::Defend: return "Defend";
		case EAction::Parry: return "Parry";
		case EAction::Bounce: return "Bounce";
		case EAction::Reload: return "Reload";
		case EAction::Rage: return "Rage";
		case EAction::Retry: return "Retry";
		case EAction::MoveForward: return "MoveForward";
		case EAction::MoveBack: return "MoveBack";
		case EAction::MoveLeft: return "MoveLeft";
		case EAction::MoveRight: return "MoveRight";
		default: return "";
		}
	}

	inline bool HasPadSlot(EAction Action)
	{
		return Action != EAction::MoveForward && Action != EAction::MoveBack && Action != EAction::MoveLeft && Action != EAction::MoveRight;
	}

	inline bool IsPadKey(const std::string& Key) { return Key.rfind("Gamepad_", 0) == 0; }

	// Button prompts (section 5: "device-correct prompts"). A player picks PlayStation or Xbox names,
	// or Auto, which follows the controller that is plugged in.
	enum class EPadStyle { Xbox, PlayStation };
	enum class EPromptChoice { Auto, PlayStation, Xbox };
	constexpr int PromptChoiceCount = 3;

	inline const char* PromptChoiceName(EPromptChoice Choice)
	{
		switch (Choice)
		{
		case EPromptChoice::PlayStation: return "PLAYSTATION";
		case EPromptChoice::Xbox: return "XBOX";
		default: return "AUTO";
		}
	}

	/** A controller button's name on the screen in a style, or nullptr for a key that is not a pad button. */
	inline const char* PadLabel(const std::string& Key, EPadStyle Style)
	{
		struct FRow { const char* Key; const char* Xbox; const char* PlayStation; };
		static const FRow Rows[] = {
			{"Gamepad_FaceButton_Bottom", "A", "CROSS"},
			{"Gamepad_FaceButton_Right", "B", "CIRCLE"},
			{"Gamepad_FaceButton_Left", "X", "SQUARE"},
			{"Gamepad_FaceButton_Top", "Y", "TRIANGLE"},
			{"Gamepad_LeftShoulder", "LB", "L1"},
			{"Gamepad_RightShoulder", "RB", "R1"},
			{"Gamepad_LeftTrigger", "LT", "L2"},
			{"Gamepad_RightTrigger", "RT", "R2"},
			{"Gamepad_LeftThumbstick", "L-STICK CLICK", "L3"},
			{"Gamepad_RightThumbstick", "R-STICK CLICK", "R3"},
			{"Gamepad_DPad_Up", "D-PAD UP", "D-PAD UP"},
			{"Gamepad_DPad_Down", "D-PAD DOWN", "D-PAD DOWN"},
			{"Gamepad_DPad_Left", "D-PAD LEFT", "D-PAD LEFT"},
			{"Gamepad_DPad_Right", "D-PAD RIGHT", "D-PAD RIGHT"},
			{"Gamepad_Special_Left", "VIEW", "SHARE"},
			{"Gamepad_Special_Right", "MENU", "OPTIONS"},
		};
		for (const FRow& Row : Rows)
		{
			if (Key == Row.Key)
			{
				return Style == EPadStyle::PlayStation ? Row.PlayStation : Row.Xbox;
			}
		}
		return nullptr;
	}

	/**
	 * The style of the controller plugged in, from Linux's device list (/proc/bus/input/devices): the
	 * first device with a joystick handler decides. Sony (vendor 054c) is PlayStation; anything else
	 * is Xbox. bOutFound is false when no controller is listed.
	 */
	inline EPadStyle DetectPadStyle(const std::string& DeviceList, bool& bOutFound)
	{
		bOutFound = false;
		std::string Vendor;
		size_t Start = 0;
		while (Start <= DeviceList.size())
		{
			size_t End = DeviceList.find('\n', Start);
			if (End == std::string::npos)
			{
				End = DeviceList.size();
			}
			const std::string Line = DeviceList.substr(Start, End - Start);
			Start = End + 1;
			if (Line.empty())
			{
				Vendor.clear(); // a blank line ends a device's block
				continue;
			}
			if (Line.rfind("I:", 0) == 0)
			{
				const size_t At = Line.find("Vendor=");
				Vendor = At == std::string::npos ? std::string() : Line.substr(At + 7, 4);
			}
			else if (Line.rfind("H:", 0) == 0)
			{
				// "H: Handlers=event26 js0": a joystick device (a gamepad, not its motion sensors or touchpad).
				const size_t At = Line.find(" js");
				const bool bJoystick = At != std::string::npos && At + 3 < Line.size() && Line[At + 3] >= '0' && Line[At + 3] <= '9';
				if (bJoystick)
				{
					bOutFound = true;
					return Vendor == "054c" || Vendor == "054C" ? EPadStyle::PlayStation : EPadStyle::Xbox;
				}
			}
			if (End == DeviceList.size())
			{
				break;
			}
		}
		return EPadStyle::Xbox;
	}

	// Keys a player may not bind: the fixed controls above, analog axes, and the menu-only keys.
	inline bool IsReserved(const std::string& Key)
	{
		static const char* const Reserved[] = {
			"Escape", "Gamepad_Special_Right",
			"MouseX", "MouseY", "Mouse2D", "MouseWheelAxis", "MouseScrollUp", "MouseScrollDown",
			"Gamepad_LeftX", "Gamepad_LeftY", "Gamepad_RightX", "Gamepad_RightY", "Gamepad_Left2D", "Gamepad_Right2D",
			"Gamepad_LeftStick_Up", "Gamepad_LeftStick_Down", "Gamepad_LeftStick_Left", "Gamepad_LeftStick_Right",
			"Gamepad_RightStick_Up", "Gamepad_RightStick_Down", "Gamepad_RightStick_Left", "Gamepad_RightStick_Right",
			"Gamepad_LeftTriggerAxis", "Gamepad_RightTriggerAxis",
		};
		for (const char* Name : Reserved)
		{
			if (Key == Name)
			{
				return true;
			}
		}
		return Key.empty();
	}

	// The default layout (section 5), or the bumper-jumper preset: Bounce moves to the left bumper
	// so the right thumb never leaves the stick to jump, and A takes Defend's place as a mirror.
	inline FTable Defaults(bool bBumperJumper = false)
	{
		FTable T;
		auto Set = [&T](EAction A, const char* Keyboard, const char* Pad, const char* Mirror = "")
		{
			T[static_cast<int>(A)] = {Keyboard, Pad, Mirror};
		};
		Set(EAction::Fire, "LeftMouseButton", "Gamepad_RightTrigger");
		Set(EAction::Defend, "RightMouseButton", "Gamepad_LeftTrigger", bBumperJumper ? "" : "Gamepad_LeftShoulder");
		Set(EAction::Parry, "", "");
		Set(EAction::Bounce, "SpaceBar", bBumperJumper ? "Gamepad_LeftShoulder" : "Gamepad_FaceButton_Bottom");
		Set(EAction::Reload, "R", "Gamepad_FaceButton_Left");
		Set(EAction::Rage, "Q", "Gamepad_RightShoulder");
		Set(EAction::Retry, "BackSpace", "Gamepad_Special_Left");
		Set(EAction::MoveForward, "W", "");
		Set(EAction::MoveBack, "S", "");
		Set(EAction::MoveLeft, "A", "");
		Set(EAction::MoveRight, "D", "");
		return T;
	}

	inline std::string& Slot(FTable& Table, EAction Action, EDevice Device)
	{
		FBinding& B = Table[static_cast<int>(Action)];
		return Device == EDevice::Pad ? B.Pad : B.Keyboard;
	}

	// Binds Key to Action on the key's own device. Returns the action whose key was swapped
	// (EAction::Count when nothing was), or nothing at all (bOk false) when the key is reserved or
	// the action has no slot on that device. A mirror that holds the key is cleared, not swapped.
	struct FAssignResult
	{
		bool bOk = false;
		EAction Swapped = EAction::Count;
	};

	inline FAssignResult Assign(FTable& Table, EAction Action, const std::string& Key)
	{
		FAssignResult Result;
		const EDevice Device = IsPadKey(Key) ? EDevice::Pad : EDevice::Keyboard;
		if (IsReserved(Key) || Action == EAction::Count || (Device == EDevice::Pad && !HasPadSlot(Action)))
		{
			return Result;
		}
		Result.bOk = true;
		std::string& Mine = Slot(Table, Action, Device);
		const std::string Old = Mine;
		if (Device == EDevice::Pad)
		{
			Table[static_cast<int>(Action)].PadMirror.clear(); // a new choice replaces the mirror too
		}
		for (int Index = 0; Index < ActionCount; ++Index)
		{
			const EAction Other = static_cast<EAction>(Index);
			if (Other == Action)
			{
				continue;
			}
			std::string& Theirs = Slot(Table, Other, Device);
			if (Theirs == Key)
			{
				Theirs = Old; // the swap: the other action takes this action's old key
				Result.Swapped = Other;
			}
			if (Device == EDevice::Pad && Table[Index].PadMirror == Key)
			{
				Table[Index].PadMirror.clear();
			}
		}
		Mine = Key;
		return Result;
	}

	// Every key bound on a device, for conflict checks: true when no key does two things.
	inline bool NoConflicts(const FTable& Table)
	{
		for (int A = 0; A < ActionCount; ++A)
		{
			const std::string Keys[] = {Table[A].Keyboard, Table[A].Pad, Table[A].PadMirror};
			for (int B = A + 1; B < ActionCount; ++B)
			{
				const std::string Others[] = {Table[B].Keyboard, Table[B].Pad, Table[B].PadMirror};
				for (const std::string& K : Keys)
				{
					for (const std::string& O : Others)
					{
						if (!K.empty() && K == O)
						{
							return false;
						}
					}
				}
			}
		}
		return true;
	}

	// Save format: "Fire=LeftMouseButton,Gamepad_RightTrigger,;Defend=..." (one entry per action;
	// key names never contain ',', ';' or '=').
	inline std::string Serialize(const FTable& Table)
	{
		std::string Out;
		for (int Index = 0; Index < ActionCount; ++Index)
		{
			const FBinding& B = Table[Index];
			Out += ActionId(static_cast<EAction>(Index));
			Out += "=" + B.Keyboard + "," + B.Pad + "," + B.PadMirror + ";";
		}
		return Out;
	}

	// Reads a saved table over the defaults: unknown actions and malformed entries are skipped,
	// and a result with a conflict (a hand-edited file) is refused so the defaults stay.
	inline bool Parse(const std::string& Text, FTable& Out, bool bBumperJumper = false)
	{
		FTable T = Defaults(bBumperJumper);
		size_t Start = 0;
		while (Start < Text.size())
		{
			size_t End = Text.find(';', Start);
			if (End == std::string::npos)
			{
				End = Text.size();
			}
			const std::string Entry = Text.substr(Start, End - Start);
			Start = End + 1;
			const size_t Eq = Entry.find('=');
			if (Eq == std::string::npos)
			{
				continue;
			}
			const std::string Id = Entry.substr(0, Eq);
			std::string Parts[3];
			int Part = 0;
			for (size_t Index = Eq + 1; Index < Entry.size() && Part < 3; ++Index)
			{
				if (Entry[Index] == ',')
				{
					++Part;
				}
				else
				{
					Parts[Part] += Entry[Index];
				}
			}
			for (int Index = 0; Index < ActionCount; ++Index)
			{
				const EAction A = static_cast<EAction>(Index);
				if (Id != ActionId(A))
				{
					continue;
				}
				const bool bKeyOk = Parts[0].empty() || (!IsPadKey(Parts[0]) && !IsReserved(Parts[0]));
				const bool bPadOk = Parts[1].empty() || (IsPadKey(Parts[1]) && !IsReserved(Parts[1]) && HasPadSlot(A));
				const bool bMirrorOk = Parts[2].empty() || (IsPadKey(Parts[2]) && !IsReserved(Parts[2]) && HasPadSlot(A));
				if (bKeyOk && bPadOk && bMirrorOk)
				{
					T[Index] = {Parts[0], Parts[1], Parts[2]};
				}
			}
		}
		if (!NoConflicts(T))
		{
			return false;
		}
		Out = T;
		return true;
	}
}

namespace GP::View
{
	// Hor+ field of view (section 13, "Ultrawide"): the FOV setting is the horizontal FOV on a 16:9
	// screen; wider screens see more at the sides with the same vertical view, so a 3440 x 1440
	// player is never zoomed in. Narrower screens keep the setting (Unreal fixes horizontal FOV).
	inline double HorizontalFov(double FovAt16By9, double Aspect)
	{
		constexpr double Pi = 3.14159265358979323846;
		const double Reference = 16.0 / 9.0;
		if (!(Aspect > Reference))
		{
			return FovAt16By9;
		}
		const double Half = std::tan(FovAt16By9 * Pi / 360.0) * (Aspect / Reference);
		const double Wide = std::atan(Half) * 360.0 / Pi;
		return Wide < 170.0 ? Wide : 170.0;
	}
}

namespace GP::AimAssist
{
	// Aim assist for sticks only (section 17): never on the mouse. Strength is 0-1.
	struct FParams
	{
		double SlowdownCone = 6.0;   // degrees from the crosshair to a Shadow where turning slows
		double SlowdownMin = 0.45;   // the turn rate at full strength, dead on a Shadow
		double PullCone = 8.0;       // degrees: a gentle pull toward a Shadow while moving
		double PullRate = 6.0;       // degrees per second at full strength
		double MagnetCone = 1.5;     // degrees: an airborne shot bends to a Shadow this close
	};

	// The stick turn-rate multiplier with a Shadow AngleDeg away from the crosshair.
	inline double Slowdown(double AngleDeg, double Strength, const FParams& P = FParams())
	{
		if (Strength <= 0.0 || AngleDeg >= P.SlowdownCone || AngleDeg < 0.0)
		{
			return 1.0;
		}
		const double Near = 1.0 - AngleDeg / P.SlowdownCone; // 1 dead on, 0 at the cone edge
		return 1.0 - (1.0 - P.SlowdownMin) * Near * Strength;
	}

	// How far (degrees) to turn toward a Shadow this frame while the player is moving; never more
	// than the remaining angle, and nothing while standing still.
	inline double Pull(double AngleDeg, double MoveAmount, double Strength, double DeltaSeconds, const FParams& P = FParams())
	{
		if (Strength <= 0.0 || MoveAmount <= 0.1 || AngleDeg <= 0.0 || AngleDeg >= P.PullCone)
		{
			return 0.0;
		}
		const double Step = P.PullRate * Strength * (MoveAmount > 1.0 ? 1.0 : MoveAmount) * DeltaSeconds;
		return Step < AngleDeg ? Step : AngleDeg;
	}

	// True when an airborne shot should bend to a Shadow AngleDeg away (the cone scales with strength).
	inline bool Magnetize(double AngleDeg, bool bAirborne, double Strength, const FParams& P = FParams())
	{
		return bAirborne && Strength > 0.0 && AngleDeg >= 0.0 && AngleDeg <= P.MagnetCone * Strength;
	}
}
