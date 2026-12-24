# Making the Windows version (one time)

Gun & Parry is a Linux game. On 2026-12-24 Markus asked for one Windows build so Skydive can playtest it.
No regular Windows version is planned.

Unreal cannot make a Windows game on Linux, so this has to run on a Windows 11 PC. **It has not been done
yet:** the script was rehearsed on Linux with stand-ins for Unreal, but the game has never been compiled or
run on Windows. The first try may show errors that need fixing.

## Which PC

**Building and playing do not have to happen on the same PC.**

| | Free disk | Needs |
|---|---|---|
| **Build it** | about 150 GB: Unreal 60 to 75, Visual Studio 20 to 30, the project and its builds 20 to 40 | steps 1 to 3 |
| **Play it** | well under 1 GB, going by the Linux version (118 MB zipped) | only the finished zip, step 4 |

These are estimates, not measurements. Visual Studio puts part of itself on C: even when it is installed on
another drive, so a second drive helps only if C: also has room to spare (allow 30 GB). With less than that,
do not start: use another PC to build and send the zip to this one.

Building takes a few hours, mostly downloads and waiting. Everything is free. The installs need the PC
owner's yes.

## 1. Install

1. **Unreal Engine 5.8.4** (or a later 5.8): get the Epic Games Launcher from
   https://www.unrealengine.com/download, sign in, then *Unreal Engine > Library > Engine Versions > +*.
   Keep the default folder. In *Options*, leave *Editor symbols for debugging* off.
2. **Visual Studio 2022 Community, version 17.14 or newer**, from https://visualstudio.microsoft.com. Tick
   **Game development with C++** and, on the right, *MSVC v143 build tools (latest)* and a *Windows 11 SDK*.
3. **Git for Windows** from https://git-scm.com/download/win. The defaults are fine; Git LFS is included.

Restart Windows afterwards.

## 2. Get the game

In PowerShell. The short folder avoids trouble with long Windows paths.

```powershell
git lfs install
git clone https://github.com/MarkusGillyard/Gun-and-Parry.git C:\Dev\Gun-and-Parry
```

If the pull request "One-time Windows build" is not merged yet, also run:

```powershell
git -C C:\Dev\Gun-and-Parry checkout windows-build-once
```

## 3. Build

Double-click `C:\Dev\Gun-and-Parry\Tools\make_windows.cmd`. It checks the setup, builds, runs the tests,
packages the game and makes a zip. If something is missing it says `STOPPED:` and what to do.

If Unreal is not in `C:\Program Files\Epic Games\UE_5.8`, set `GP_ENGINE` to its folder first.

The zip is `C:\Dev\GunParry-Storage\release\<commit>-<time>\GunParry-<version>-windows-x86_64.zip`, with its
SHA-256 beside it.

## 4. Try it

Unzip it into a new, empty folder and start `GunParry.exe`. It is not signed, so Windows may warn about an
unknown publisher.

Check: the content note and the title appear, a run starts, there is sound, mouse and keyboard work, and a
controller if you have one. A PlayStation controller probably needs Steam Input or a similar tool here, and
button prompts may show Xbox names; choose PlayStation names in *Settings > Controls*.

## 5. Report back

- The text of `VERSION.txt` and the zip's SHA-256, or the `STOPPED:` line and the log it names.
- What you saw, apart from what you did not check.
