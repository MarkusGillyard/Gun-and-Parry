> **Not planned (Markus, 2026-12-01):** Gun & Parry has no Windows or Steam release. This guide is
> kept only in case that changes.

# CINQTOP setup (Windows 11)

CINQTOP is the Windows build and test machine (First Direction section 18). Unreal cannot package
Windows builds on Linux, and Claude cannot reach CINQTOP, so this is a checklist for Markus. Every
tool here is free. Tick each box; if a step fails, copy the exact error into the M0 pull request.

Time: about 2–4 hours, mostly downloads. Keep the laptop plugged in.

## 0. Before you start

- [ ] **Free disk: about 150 GB.** Open *Settings → System → Storage* and check the drive you will
  use. Rough budget: Unreal Engine 5.8.4 about 60–75 GB, Visual Studio with the C++ game workload
  about 20–30 GB, the project, its derived-data cache and builds about 20–40 GB.
  If there is not enough space, stop here and tell Claude: the fallback (section 18) is a free
  Windows evaluation virtual machine on FLOWBOX for packaging, with CINQTOP kept for testing.
- [ ] Plug in the charger and set *Settings → System → Power → Power mode* to *Best performance*.
  Set *Screen and sleep → When plugged in, put my device to sleep after* to *Never* for the day,
  so a long build or download is not cut off. Set it back afterwards if you like.
- [ ] Run *Windows Update* and restart once, so no update restarts the laptop mid-install.

## 1. Unreal Engine 5.8.4 (the same version as FLOWBOX)

- [ ] Download the **Epic Games Launcher** from https://www.unrealengine.com/download and install it.
- [ ] Sign in with your Epic account.
- [ ] *Unreal Engine → Library → Engine Versions → +*, choose **5.8.4** exactly (not a newer 5.8.x),
  then *Install*. Keep the default folder `C:\Program Files\Epic Games\UE_5.8` (`Tools\ue.ps1`
  assumes it; another folder works if you set `GP_ENGINE`).
- [ ] In *Options* before installing: leave *Core Components* and *Starter Content* on; *Editor
  symbols for debugging* off (saves about 40 GB); target platforms: none needed (Windows is built in).
- [ ] When it finishes, launch 5.8.4 once from the Library, let it compile its shaders (it can take
  a long time the first time), then close it with *File → Exit*.

## 2. Visual Studio 2022 Community (the C++ compiler)

- [ ] Download **Visual Studio 2022 Community** from https://visualstudio.microsoft.com/vs/community/
  (free; sign-in is optional).
- [ ] In the installer, on *Workloads*, tick **Game development with C++**.
- [ ] On the right, under that workload, make sure these are ticked: *MSVC v143 build tools (latest)*,
  a *Windows 11 SDK*, *C++ profiling tools*, *Unreal Engine installer* is **not** needed (you used
  the launcher). Also tick *.NET desktop development* only if the installer asks for a .NET SDK.
- [ ] Before installing, check Epic's page *Setting Up Visual Studio for Unreal Engine* for 5.8 and
  tick any MSVC toolchain version it names (it sometimes asks for a specific 14.xx version under
  *Individual components*).
- [ ] Install, then restart Windows.

## 3. Git and Git LFS

- [ ] Download **Git for Windows** from https://git-scm.com/download/win and install it. The defaults
  are fine; Git LFS is included. On the line-ending page keep *Checkout Windows-style, commit
  Unix-style* (the repository's `.gitattributes` decides for its own files anyway).
- [ ] Open *PowerShell* and run:

  ```powershell
  git --version
  git lfs version
  git lfs install
  ```
  Each should print a version; the last should say *Git LFS initialized*.
- [ ] Optional but easiest for signing in: install the **GitHub CLI** from https://cli.github.com and
  run `gh auth login` (GitHub.com → HTTPS → log in with a browser), as `MarkusGillyard`.

## 4. Get the project

- [ ] Pick a folder with a short path and plenty of space, for example `C:\Dev`. Short paths avoid
  Windows path-length trouble in Unreal builds.

  ```powershell
  mkdir C:\Dev; cd C:\Dev
  gh repo clone MarkusGillyard/GunParry
  cd GunParry
  git lfs pull
  git checkout <the branch named in the pull request>
  ```
  (Without the GitHub CLI: `git clone https://github.com/MarkusGillyard/GunParry.git`.)
- [ ] Check that LFS files arrived: `git lfs ls-files` lists the `.uasset` and `.umap` files, and
  `Content\GunParry\Maps\L_ColorProof.umap` is about 95 KB, not a few hundred bytes.

## 5. Build, test and package (M0 gate: the empty project packages on Windows)

Run these in PowerShell from the repository folder. The first build compiles shaders and is slow.

- [ ] `powershell -ExecutionPolicy Bypass -File Tools\ue.ps1 build_editor`
  Ends with *Result: Succeeded*.
- [ ] `powershell -ExecutionPolicy Bypass -File Tools\ue.ps1 run_tests`
  Ends with *automation tests: passed 6, failed 0* (or more passed, if the branch has more tests).
- [ ] `powershell -ExecutionPolicy Bypass -File Tools\ue.ps1 package_win64 Shipping`
  Ends with *package: …\builds\<commit>-Shipping-<time>\Windows*.
- [ ] `powershell -ExecutionPolicy Bypass -File Tools\ue.ps1 release_win64 Shipping`
  Prints *VERSION.txt* and a SHA-256 for `GunParry-0.0.1-windows-x86_64.zip`.
- [ ] Unzip that zip into a **new, empty folder** (for example on the Desktop), close the editor if it
  is open, and double-click `GunParry.exe`. You should see the five-color test wall: a grid of red,
  blue, green, black and white squares. Press *Alt+F4* to quit.
- [ ] Optional, to prove the colors on Windows the same way as on Linux, run it once from PowerShell
  in that folder: `.\GunParry.exe -windowed -ResX=1920 -ResY=1080 -GPShot=$PWD\win_shot.png -GPQuitAfter=10 -GPReport=$PWD\win_report.txt`
  and attach `win_shot.png`, `win_shot.json` and `win_report.txt` to the pull request. Claude will
  run the same pixel check on them.

## 6. Report back

Paste into the M0 pull request: the `VERSION.txt` text, the zip's SHA-256 line, whether the game
started and showed the wall, and anything that failed (with its exact message). Keep *what you
saw* separate from *what you did not check*.

## Later (not needed for M0)

- The DualShock 4 test on Windows (from M1): pair it in *Settings → Bluetooth & devices*.
- Uploading the Windows depot to Steam (M4–M5) is done from CINQTOP with SteamPipe.
- Windows Defender can slow Unreal builds a lot. Excluding the engine and project folders from
  scanning speeds them up, but it is a security setting: only change it if you are comfortable
  with it.
