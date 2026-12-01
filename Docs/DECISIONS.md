# Decisions

Every SET item of the First Direction that is overruled, every OPEN item that is closed, and every
decision made during the work, with its date and reason. Markus Gillyard has final authority over
all of them. Newest milestone last.

## Before M0

| Date | Decision | By | Notes |
|---|---|---|---|
| 2026-11-29 | **The First Direction is approved** as the master plan for Gun & Parry 1.0. | Markus | Copy in `Docs/Design/` (in the private archive only). The Outline (`Docs/Design/`) stays locked wherever it locks something. |

## Settled for M0 (from the M0 kickoff; not reopened)

| Decision | Detail |
|---|---|
| Engine | Unreal Engine 5.8.4, Vulkan SM6 on Linux, DirectX 12 SM6 on Windows. |
| Project | A C++ project from the Blank template (`GunParry`). Gameplay in C++; Shadow AI is a small C++ state machine. No Gameplay Ability System, no StateTree or Behavior Tree assets. Blueprints only wire assets. |
| Text over binary | Game data lives in text wherever possible (C++, CSV/JSON imported by script, `.ini`, Python that rebuilds assets) so GPT can review diffs. |
| Budget | $100 total, the Steam Direct fee, paid by Markus. Nothing else is bought; only free tools and CC0 / CC BY assets. |
| Windows | Windows builds and tests happen on CINQTOP (Markus's Windows 11 laptop), from `Docs/CINQTOP-Setup.md` and `Tools/ue.ps1`. Unreal cannot package Windows on Linux. |
| Steamworks | Account registered to Cinqic. Store page: Developer Markus Gillyard, Publisher Cinqic. Copyright line: "© 2026–2027 Cinqic. All rights reserved." |
| Names | Public weapon names are "Finger Gun" and "Hand Cannon". The real pistol names never appear in anything that ships or is public. |
| Five colors | Ink black #0A0A0C, chalk white #F3F0EA, crimson red #E6192B, azure blue #0088FF, emerald green #00CC55, held in one Material Parameter Collection (`MPC_FiveColor`). Greys between black and white are allowed for shading. |

## Made during M0

| Date | Decision | By | Reason |
|---|---|---|---|
| 2026-11-29 | The GitHub repository is **private, under Markus's account (`MarkusGillyard`)**. | Markus | Asked before creating it, as the kickoff required. Matches section 18. |
| 2026-11-29 | The engine installer archive (`UE5-Setup-20261102-045949/downloads/Linux_Unreal_Engine_5.8.4.zip`, 38 GB) was **deleted** to free Cinqic Storage. | Markus | The drive had 2.3 GB free. The installed engine is untouched; the archive can be downloaded again from Epic (SHA-256 `cdff1e0c…f607`, in the FLOWBOX setup notes). 40 GB free afterwards. |
| 2026-11-29 | **Intermediates stay on the SSD**, inside the repository folder (`Binaries/`, `Intermediate/`, `Saved/`). The derived-data cache, staging and packages go to `Cinqic Storage/GunParry/` through command-line flags. | Markus | The kickoff asked for intermediates on Cinqic Storage via links, as in an earlier project. A safety hook blocks creating links onto that drive even after approval, and Markus chose the SSD over running the command himself. The SSD had about 15 GB free; the editor build uses about 1 GB. |
| 2026-11-29 | The engine lives at `/media/cinqic/Cinqic Storage/UE5-Setup-20261102-045949/engine/UE_5.8.4` (same 5.8.4 build, CL 58902052). `Tools/ue.sh` defaults to it; `GP_ENGINE` overrides. | Found | The path in the kickoff and the FLOWBOX setup notes (`UnrealEngine/UE_5.8.4`) no longer exists; the engine was reinstalled there on 2026-11-02. `~/.local/bin/unreal-editor` and the menu entry still point at the old path. |
| 2026-11-29 | **Every engine plugin is off by default** (`"DisableEnginePluginsByDefault": true`) and only the section 18 list is on: Enhanced Input, CommonUI, Niagara, MetaSounds, Modeling Tools (editor only), Python scripting (editor only), Steamworks (`OnlineSubsystemSteam`). Their own dependencies load with them. | Claude | Kickoff: turn off every plugin not in section 18. |
| 2026-11-29 | Steamworks is enabled but **switched off** in `DefaultEngine.ini` (`[OnlineSubsystemSteam] bEnabled=false`) until there is an App ID; `UGPSteam` does nothing without Steam. | Claude | Steam integration is M4. Keeps M0 packages free of Steam start-up behavior. Markus can switch it on once the App ID exists. |
| 2026-11-29 | **The five colors are guaranteed by a color pass after tonemapping** (`M_PP_ColorSnap`, last post-process material). Each colored pixel is set to the exact palette hue nearest in hue angle; every other pixel to a grey on the line from ink black to chalk white. The outline pass (`M_PP_Outline`) runs just before it, also after tonemapping. Thresholds are scalars in `MPC_FiveColor` (`GreyLow` 0.06, `GreyHigh` 0.80, `ChromaMin` 0.12). | Claude | Section 14's fix for the tonemapper drift. The thresholds are starting values for Markus and the art pass; a strong colored glow fading on a wall now snaps to a hard edge (comic-like), which M3 may want to soften with value bands. |
| 2026-11-29 | One unbound post-process volume is added by code (`UGPLookSubsystem`) to every game world: the two passes, fixed exposure, no bloom, vignette, grain or fringe. | Claude | Maps need nothing of their own, and the look cannot be lost by a map missing its volume. |
| 2026-11-29 | A frame cap always applies: 165 FPS by default, `-GPMaxFPS=<n>` for automated runs. The Vulkan CPU frame pacer is off. | Claude | FLOWBOX lessons (driver memory growth uncapped; 165 Hz held to 60). The player-facing cap setting is M3/M4. |
| 2026-11-29 | The tools never delete anything on Cinqic Storage: each package and release goes into a new folder named by commit and time. Old builds are cleared by hand (`gio trash`). | Claude | The storage safety hook forbids recursive deletes there. |
| 2026-11-29 | Appendix A's "Block: combo loss 5 steps" and "Combo: block −5" are **one value**, `ComboBlockLoss`, under Combo. | Claude | The same number appears twice in Appendix A. |
| 2026-11-29 | The per-wave values of Appendix A (mix, alive at once, attack slots) live in `Data/Waves.csv`; the "20+" rule and everything else in `UGPTuning`. | Claude | Appendix A: "Every value lives in the UGPTuning Data Asset or the wave spreadsheet." |
| 2026-11-29 | **Anti-aliasing: forward shading + 4x MSAA** (`r.ForwardShading=True`, `r.AntiAliasingMethod=3`, `r.MSAACount=4`). The outline uses depth alone until it no longer needs the normal buffer (M1/M3). | Markus | Chosen after the M0 test (`Docs/Validation.md`): GPU 1.8 ms against 6.4 ms for TSR at 1080p, 3.5 against 14.4 ms at 3440 x 1440. Claude recommended it. |
| 2026-11-29 | `main` is protected by workflow only (Claude never merges; Markus merges). | Claude | Section 18 asks for a protected main branch, but GitHub's free plan does not offer branch protection on private repositories, and nothing is bought. |
| 2026-11-29 | **Windows (CINQTOP) and Steamworks are parked** to focus on the game. The Windows half of the M0 gate stays open; `Docs/CINQTOP-Setup.md` and `Tools/ue.ps1` wait as they are. | Markus | Gameplay first. |

## Made during M1

| Date | Decision | By | Reason |
|---|---|---|---|
| 2026-11-29 | **Each catch extends the parry window again** (to contact + 0.1 s), so a chain of hits arriving within 0.1 s of each other is caught. | Claude | Section 7 says the window "stays open 0.1 s longer so a second hit is caught too"; extending from each catch is the simplest reading that also covers a third hit. |
| 2026-11-29 | **The window is [press, press + 0.25 s)**: a hit exactly at 0.25 s is not parried. Block uses the same 220° arc as the parry. | Claude | Section 7 gives the arc for the parry only; using one arc keeps attacks from behind dangerous for both. |
| 2026-11-29 | **Hit-stop freezes game time for 50 ms of real time** (global time dilation). Everything timed in game time (windows, wind-ups, counters) waits with it. | Claude | Keeps every rule in game time (section 18). |
| 2026-11-29 | **Four tuning values added** (marked "Added in M1" in `GPTuningDefaults.h`): `BounceTopBand` 150 cm/s (what "near the top" means), `RedLungeReach` 300 cm (the lunge hits only if the player is still this close), `MouseSensitivity` 0.07°/count and `StickTurnRate` 220°/s. | Claude | Needed to build M1; Appendix A does not name them. |
| 2026-11-29 | **Input bindings are built in code** (`Input/GPInput.cpp`), not as input assets. Legacy input scales are off, so mouse sensitivity is exactly `MouseSensitivity`. | Claude | Text over binary. Remapping is M4. |
| 2026-11-29 | **The M1 room has one directional light** and four unshadowed point lights as fill. | Claude | Forward shading uses a single directional light; a second one made the engine print a warning on screen. |
| 2026-11-29 | **Placeholder sounds are synthesized by our own script** (`Tools/audio/make_placeholders.py`), so they carry no third-party license. | Claude | Free, reviewable, replaced in M3. |

| 2026-11-29 | **The bounce stays at Appendix A's values: it peaks at about 1.96 m** (760 cm/s; gravity 1.6x rising, 0.6x near the top, 2.2x falling), not the "about 1.4 m" in section 5. | Markus | Chosen over lowering `BounceVelocity` to about 640 cm/s. The greybox in M2 sizes around it: low walls stay 1.3 m, and the Pit (section 12) is made shallow enough that one bounce from its floor reaches the bridge. |

## Made while building the full game

| Date | Decision | By | Reason |
|---|---|---|---|
| 2026-11-29 | **Build the whole game end to end now**, with placeholder art; speed and quality over quantity. Windows and Steamworks stay parked. | Markus | A small game should not take long; art passes slot in later without code changes. |
| 2026-11-29 | **The concept sheet "Shadow eye variants" is the reference for every Shadow**: one slender faceless body, black with a chalk-white rim, slanted almond eyes; the Boss's crack splits its red eye from its green. The placeholders follow it now (rim material `M_ShadowBody`, almond eyes, the Boss crack); the scripted model (Blender, M3) will follow its proportions. | Markus | Concept art supplied 2026-11-29. |
| 2026-11-29 | **Menus and the HUD are drawn on the canvas in C++**, not built with UMG/CommonUI widgets. CommonUI stays enabled for later controller-navigation polish. | Claude | Text over binary and speed: one reviewable file draws every screen, and it exists in Shipping. |
| 2026-11-29 | **The opening is a code-drawn placeholder** (six timed cards using the Outline's text exactly, with the ember, the sky, the eyes), skippable by holding Confirm, replayable from the title. It is replaced by Markus's six Krita stills. | Claude | Keeps the content note, opening, skip and replay flow working now. |
| 2026-11-29 | **The onboarding is shortened** to: shoot; the first wind-up in slow motion with "Press Defend just before it hits"; a Green Eye; a second Red Eye; "READY" then wave 1. The first Red Eye survives the Finger Gun so only the parry kills it; the player cannot die; after three tries the game moves on. | Claude | Section 4's beats in the smallest form. |
| 2026-11-29 | **Toggle block** works as one button: a press opens the parry window, which becomes a block that stays on until the next press. | Claude | Section 7 asks for toggle block for players who cannot hold; a separate Parry input would need another binding. |
| 2026-11-29 | **The Pit is 1.6 m deep** so one 1.96 m bounce from its floor reaches the bridge. | Claude | Follows Markus's decision to keep the 1.96 m bounce. |
| 2026-11-29 | **The navigation mesh is generated at runtime from the map's bounds volume** (RuntimeGeneration=Dynamic, not invoker-only). Shadows still steer straight at their goal if a path request ever fails. | Claude | The editor cannot build navigation in a headless session, and runtime generation keeps the greybox free to change. |
| 2026-11-30 | **The Shadow is animated by keyframes written in code** (`Tools/blender/shadow_anim.py`), not motion capture: 11 clips, one at a time with hard cuts (crossfaded since 0.10.0, see below), wind-ups time-scaled to end exactly on the strike. The ACL plugin is enabled for the engine's default animation compression. | Claude; ACL confirmed by Markus | Stark, readable telegraphs that stay exactly in sync with the parry timing; no licensing; quick to change. ACL was the M0 plan for when animation arrived (engine plugin, free). Markus confirmed keeping ACL (2026-11-30). |
| 2026-11-30 | **The music is original orchestral, inspired by the style of Elden Ring's score** (Markus; he first named Skyrim, then changed it to Elden Ring the same day). It replaces section 15's "dark synth and breakbeat at 125 BPM". 3/4 at 138 BPM in D minor; the same three synced layers (base, Boss, Rage) plus a menu theme. Composed as code (`Tools/audio/make_music.py`) and rendered with FluidSynth and the FluidR3 GM soundfont (MIT). Sound effects are synthesized by `Tools/audio/make_sounds.py`. | Markus (style); Claude (method) | Only the style is borrowed (choir, organ, brass, timpani, low strings in triple time, harmonic minor); every melody, rhythm and progression is our own. Nothing bought, no samples with unclear licenses, and Markus may replace any track with his own later. |
| 2026-11-29 | **Wave 1 starts without the onboarding for automated runs** (`-GPBot`, `-GPAutoStart`); `-GPScreen=` opens a screen for captures. | Claude | Evidence runs. |
| 2026-11-30 | **First person only. Third person is removed** and kept as a possible future feature, not a priority. It overrules the First Direction's "both camera views" (sections 5 and 13, and the cut list's "never cut"). Gone: the third-person camera and spring arm, the VIEW setting, the Switch View (V / right stick click) and Swap Shoulder (middle mouse / d-pad left) actions, `-GPView=` and `ThirdPersonDistance`. Old saves with the removed settings or bindings still load; the extra keys are ignored. | Markus | Smaller scope; quality over quantity. The player's hidden body stays, because it casts the player's shadow. The last commit with third person is `496a275`; `Docs/Future.md` says how to bring it back. |
| 2026-12-01 | **Title: Play, Leaderboard, Settings, Extras, Quit; Extras: Opening, Onboarding, Stats, Credits** (section 16). Until Steam is on, Leaderboard shows the local bests, per ruleset, and says the online board opens on Steam. | Claude | Section 16's flow. The Steam board joins the same screen later. |
| 2026-12-01 | **Achievements are tracked and saved locally** (`records.json`) and sent to Steam once it is on. They work offline. A notice shows for 3 s on unlock. All ten of Appendix B are in, the cut-list five included. | Claude | They are small, tested and cost no art except the Steam icons. Markus can drop any of them before submission. |
| 2026-12-01 | **Automated runs (`-GPBot`) use their own profile** (`Saved/ProfileBot`). | Claude | Bot scores (172,570 in the soak) were landing in the player's records and would have reached the Steam leaderboard. |
| 2026-12-01 | **A stuck watchdog moves a Shadow that has gone nowhere for 2 s** (6 s while on screen) to a clear spot on the navigation mesh, and the director never spawns onto an occupied pool. | Claude | It fixes a stall that ended runs at wave 20 and probably the one-hour soak at wave 15. The 6 s wait keeps visible pops rare. |
| 2026-12-01 | **Version 0.9.0 for the Linux beta candidate.** Markus sets 1.0.0 when he approves the release. | Claude | `Config/DefaultGame.ini` `ProjectVersion`; `make_release.sh` names the archive after it. |
| 2026-12-01 | **No Windows and no Steam release. Gun & Parry is a small, free learning project for Linux, with no development pressure.** It overrules the First Direction's Steam plan (sections 11, 21 and 23, Appendix C's Steam and Windows items, the Steam Playtest round and the leaderboard sanity ceiling). The Steam stub, the `OnlineSubsystemSteam` plugin (and `libsteam_api.so` with it) and `Docs/Store.md` are removed. The Leaderboard screen becomes Records (the bests on this computer). Achievements stay as a local list. `Docs/CINQTOP-Setup.md` and `Tools/ue.ps1` are kept but not used. | Markus | Focus on gaining experience. Milestone dates are no longer deadlines. |
| 2026-12-01 | **The feel pass after Markus's first play** ("the shooting should feel more satisfying, the movements look robotic, the fingers and arms are jerky"). Everything in the first-person view now moves on springs (`GPCore/GPFeel.h`): shots kick the hand and the view, the arms trail the look and the move, bob with each step, dip on landing and lift to reload. The view's motion is visual only (the camera's additive offset): every shot still goes where the crosshair was, and the Camera Kick setting turns it all off. Shadows crossfade between clips (`UGPShadowAnimInstance`, 0.04 s into a strike, up to 0.25 s into idle) instead of cutting, turn at 540°/s (900°/s winding up) instead of snapping, and jolt when hit. The clips were rewritten so nothing moves in lockstep (hips lead, arms follow, fingers last; strikes overshoot and settle; the hips bob and sway). The first-person hands are now the Shadow's own skinned arms (`SK_Shadow_Arms`), so the fingers move: the thumb drops like a hammer on each shot, the left hand closes to defend. New sounds: hit, kill, footsteps, landing; the Finger Gun gained a low punch. A Finger Gun kill pauses the world for 35 ms. | Claude, from Markus's notes | His first impression; all of it is tuning he can change (spring numbers in `GPCharacter.cpp`'s UpdateHands, blend times in `GPShadowLook.cpp`, clips in `shadow_anim.py`). The ruleset is unchanged: none of it touches timing or damage. |
| 2026-12-01 | **The repository is public; the game stays proprietary, all rights reserved** (`LICENSE`). Published as a new public `MarkusGillyard/Gun-and-Parry` starting from one clean commit (author: Markus's GitHub no-reply address); the private repository with the full history, the three PRs and `Docs/Design` is kept as `Gun-and-Parry-archive`. Mentions of Markus's other projects were reworded and the real pistol names removed before publishing. | Markus | The game is original with no stated connection to his other stories. A fresh history keeps his personal email, the other projects and the design documents out of public view. |
| 2026-12-01 | **Button prompts are chooseable: Auto, PlayStation or Xbox** (Settings → Controls). Auto reads Linux's device list every 2 s; a Sony controller (vendor 054c) gives PlayStation names, anything else Xbox. PlayStation names are words (CROSS, CIRCLE, SQUARE, TRIANGLE, L1/R1, L2/R2, L3/R3, SHARE, OPTIONS), not symbols. | Markus (asked for it); Claude (Auto, words) | He plays on a DualShock 4 and the Xbox names were wrong. The fonts have no reliable ✕ ○ □ △ glyphs, and words read clearly at small sizes. |

## For Markus to check (interpretations, not yet confirmed)

These fill gaps in the First Direction's wave table. They are data in `Data/Waves.csv` and the
Director tuning, so any of them changes without code.

1. **Waves 6–20 mixes.** "Red-heavy" means 60% Red Eyes (rounded), "Green-heavy" 60% Green Eyes.
   Even waves are Red-heavy and odd waves Green-heavy from wave 6 on; waves 3 and 4 follow the
   table (Red-heavy, Green-heavy).
2. **Waves 11–14 credits.** "+1 per wave, up to 14" read as 11, 12, 13, 14 credits.
3. **Wave 15 has a Boss** (Boss + 10, 14 credits), as every fifth wave does; the table does not say
   so for 11–19.
4. **Wave 20 and the endless rule.** 14 standard credits plus two Bosses on every fifth wave
   (14 + 4 per Boss), 12 alive at once, 4 attack slots, alternating mixes.
5. **"Alive at once" is capped at 16** (the Shadow pool size in section 18).
6. **The credits name Claude (Anthropic) for code, tools, generated art and audio, and GPT (OpenAI)
   for review** (Extras -> Credits). This matches the AI disclosure in `Docs/LICENSES.md`. Change
   the wording if you want it worded differently.
