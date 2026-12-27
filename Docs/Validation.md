# Validation

What was checked, how, and what was not. Every result names the build it came from; an earlier
result is never presented as a test of a newer build.

**FLOWBOX:** AMD Ryzen 7 5700G (8 cores, 16 threads), 30 GiB RAM, NVIDIA GeForce RTX 2060 6 GB,
driver 595.99.02, Linux 7.0.0-44 (Linux Mint 22.3), X11, Unreal Engine 5.8.4 (CL 58902052),
Vulkan SM6. Evidence files are under `/media/cinqic/Cinqic Storage/GunParry/evidence/m0/` (not
versioned); the key images, checks and reports are copied into `Docs/Evidence/M0/`.

## M0 (Foundation), 2026-11-29

### Verified

#### Build and tests

| What | How | Result |
|---|---|---|
| Editor module builds | `Tools/ue.sh build_editor` (commit 42d8205 and later) | Succeeded, 0 warnings, 0 errors (25 actions, about 47 s). |
| Core tests (no engine) | `Tests/Core/run.sh` (`-std=c++20 -Wall -Wextra -Wshadow -Werror -pedantic`) | 51 checks, 0 failed: combo cap, score formula and the 10x ceiling, wave-clear points, health scaling (+4%/wave after 10, capped at +100% by wave 35), Boss health and points, Appendix A relations, `GPPalette.h` equal to `Data/Palette.json`, `Data/Waves.csv` parses and keeps the 30% type floor, the endless rule (wave 21, wave 25 with two Bosses), malformed CSV refused, broken tables caught. |
| Unreal automation tests, headless | `Tools/ue.sh run_tests` (`-nullrhi`) | 6 passed, 0 failed: `GunParry.Tuning.DefaultsAreValidAndEveryValueHasARange`, `.RangeChecksCatchBadValues`, `.AssetLoadsAndIsValid`, `GunParry.Data.WaveTableMatchesWavesCsv`, `GunParry.Look.PaletteCollectionHoldsTheFiveColors`, `GunParry.Save.AtomicWriteKeepsABackup`. |
| Assets rebuild from text | `Tools/ue.sh editor_py Tools/editor/build_m0_assets.py` | `MPC_FiveColor`, the outline and color passes, swatch materials, `DA_Tuning` (created once), `DT_Waves` (20 rows from the CSV) and `L_ColorProof` (45 swatches) saved; editor exits cleanly. |

#### Five-color proof

`L_ColorProof`: a lit chalk backdrop and 45 swatches, each of the five colors (rows) at five
emissive levels (0.25x, 0.5x, 1x, 2x, 4x, unlit) and at four angles to a directional light
(0°, 40°, 60°, 75°: lit, brightness from shading). Captured at 1920 x 1080 from the editor build
(Development, Vulkan, TSR at 100%, offscreen) by `-GPShot`, which also records where each swatch
lands on screen; checked by `Tools/proof/check_colors.py`, which reads the PNG pixel by pixel.

| Run | Result |
|---|---|
| Color pass on (`Docs/Evidence/M0/colorproof_tsr.png`) | **PASS.** Every Crimson, Azure and Emerald swatch is exactly #E6192B, #0088FF, #00CC55 at all nine brightness levels (100% of the 81 sampled pixels per swatch). Every Ink swatch is exactly #0A0A0C. Chalk is exactly #F3F0EA at 1x and above and at full light; dimmer chalk is a grey on the ink-to-chalk line, as allowed. **All 2,073,600 pixels of the frame** are either one of the three hues exactly or on the ink-to-chalk grey line (0 off-palette pixels), outlines and edges included. |
| Color pass off (`-GPRawTonemap`, `colorproof_raw.png`) | The default filmic tonemapper alone: **no colored swatch keeps its hex value.** Azure at 4x comes out #72E7FB (20° toward cyan), at 2x #43CAF1; Crimson at 2x #FF3D3C and at 1x #DB0420; Emerald at 4x #8FFABB; Chalk at 1x #D9D8D7; Ink #010101. This is the drift section 14 warned about, measured. |

The same check runs on the Shipping package below.

#### Anti-aliasing test

`Tools/proof/aa_compare.sh` on `L_ColorProof`, editor build (Development), offscreen, frame cap
500 FPS so the GPU sets the pace, 20 s of frames per run after the scene settled. "GPU" is the
engine's GPU frame time (`RHIGetGPUFrameCycles`), median over the run. Reports and crops in
`Docs/Evidence/M0/aa_*`.

| Mode | 1920 x 1080 GPU (median / p95) | 3440 x 1440 GPU (median / p95) | Colors | Outline |
|---|---|---|---|---|
| Deferred + **TSR at 100%** (the current default) | **6.43 / 6.93 ms** | **14.43 / 14.51 ms** | PASS (0 off-palette pixels) | depth + normals |
| **Forward + 4x MSAA** | **1.80 / 1.82 ms** | **3.46 / 3.50 ms** | PASS | depth only |
| Deferred, no anti-aliasing (cost baseline) | 1.69 / 1.72 ms | 3.20 / 3.21 ms | PASS | depth + normals |
| Shipping package, deferred + TSR (the earlier package below) | 5.22 / 5.41 ms | not run | PASS | depth + normals |

What the numbers and crops (`aa_edges_1080_tsr_msaa_none.png`: TSR, MSAA, none, 4x enlarged) show:

- **Cost.** On this scene TSR costs about 4.7 ms at 1080p in the editor build (3.5 ms in Shipping)
  and about 11 ms at Markus's 3440 x 1440: on its own it uses a third of the 11 ms GPU budget at
  1080p (section 19) and all of it at 3440 x 1440. Forward + 4x MSAA costs about 0.1–0.3 ms over
  no anti-aliasing. GPU memory peaked at 1.1–1.5 GB in every run.
- **Edges.** TSR gives the smoothest slanted edges. The color pass snaps every colored pixel to a
  full palette hue, so MSAA's blended edge pixels on colored edges become hard steps again; on
  grey and ink edges MSAA's blending survives (greys are allowed). The ink outlines are drawn after
  anti-aliasing in both modes, so neither smooths them.
- **Outline under forward shading.** Forward shading has no normal buffer, so the outline uses depth
  alone (`M_PP_OutlineDepth`). It loses the crease lines where depth barely changes: the side faces
  of the angled swatches lose their second line, and one lower edge breaks into dashes.
- The color pass held exactly in all six runs and the Shipping run.

**Recommendation: forward shading + 4x MSAA. Markus chose it on 2026-11-29; it is now the
project default** (commit `1b37b55514`). The reasoning: because the cost gap
is decisive on an RTX 2060 (especially at 3440 x 1440, where TSR alone takes the whole budget)
and the five-color snap already removes most of TSR's edge-smoothing advantage on colored edges.
Its one real loss, the crease lines, needs an outline that does not depend on the normal buffer
(for example per-object IDs in custom stencil, or normals rebuilt from depth); that is an M1/M3
task either way.

Not covered by this test: motion and temporal stability (the scene is static; two separate TSR
captures of it were pixel-identical, which says nothing about moving edges), TSR quality settings
lower than the default (`sg.AntiAliasingQuality`, `r.TSR.*`), forward shading's other effects on
the look (no screen-space ambient occlusion or GBuffer-based post effects), and a real game scene.

#### Linux Shipping package (current: forward + 4x MSAA)

Packaged again after the anti-aliasing decision, so the package matches the project default.

| Step | Command | Result |
|---|---|---|
| Package and release | `Tools/ue.sh package_linux Shipping`, `Tools/make_release.sh Shipping` on clean commit `1b37b55514` | Succeeded. `GunParry-0.0.1-linux-x86_64.tar.gz`, 96 MB, **SHA-256 `cd92a15f92e6b0e4190997c066666b6e3d14572ba9e3921554f8cd65d736fd07`**. `VERSION.txt`: commit `1b37b555142f6e444870625ca63ab945d9733e6d`, ruleset 1, Shipping (`Docs/Evidence/M0/shipping_msaa_*`). |
| Fresh unpack | archive `sha256sum -c`, `tar -xzf` into a new empty folder, `sha256sum -c SHA256SUMS` | Archive OK; all 15 files OK. |
| Launch, editor closed | `./GunParry.sh -windowed -ResX=1920 -ResY=1080 -GPMaxFPS=500 -GPShot=… -GPQuitAfter=22` | Real window, exit code 0. Report confirms `r.ForwardShading=1 r.AntiAliasingMethod=3 r.MSAACount=4`, outline depth-only. Frame median 2.00 ms (the 500 FPS cap), worst 156 ms; GPU median 1.28 ms. |
| Colors in Shipping | `Tools/proof/check_colors.py` | **PASS**: 45 swatches exact, 0 off-palette pixels of 2,073,600 (`shipping_msaa_colorproof.*`). |

The editor build with the new default also passed: tests 51 core checks and 6 automation tests,
color check PASS, GPU median 1.30 ms (`/media/cinqic/Cinqic Storage/GunParry/evidence/m0/msaa_default/`).

#### Earlier Linux Shipping package (TSR, superseded)

| Step | Command | Result |
|---|---|---|
| Package | `Tools/ue.sh package_linux Shipping` on clean commit `6f57754dde` | BUILD SUCCESSFUL in 3 min 6 s; 227 packages cooked. Warnings: only the ACL plugin and Steam notes listed below. |
| Release | `Tools/make_release.sh Shipping` | `GunParry-0.0.1-linux-x86_64.tar.gz`, 104 MB (194 MB unpacked), **SHA-256 `6713be3f0e5a72d2b31dda564b594ae375d318f07924a227d5a12efefba564ca`**. `VERSION.txt`: commit `6f57754dde006b4894c267c75c33b5087c13dd4e`, ruleset 1, Shipping. `SHA256SUMS` lists 15 files (`Docs/Evidence/M0/shipping_*`). |
| Fresh unpack | `sha256sum -c` on the archive, `tar -xzf` into a new empty folder, `sha256sum -c SHA256SUMS` | Archive OK; all 15 files OK. |
| Launch, editor closed | `./GunParry.sh -windowed -ResX=1920 -ResY=1080 -GPShot=… -GPQuitAfter=22` (no editor, UAT or shader worker running) | Started in a real window on the X11 desktop, rendered `L_ColorProof`, quit by itself, exit code 0. 3,744 frames: frame median 5.28 ms (p99 8.05, worst 137 ms), GPU median 5.22 ms; GPU memory peak 1.2 GB. |
| Colors in Shipping | `Tools/proof/check_colors.py` on the Shipping capture | **PASS**: 45 swatches exact, 0 off-palette pixels of 2,073,600 (`shipping_colorproof.*`). |

#### Debug overlay

`Docs/Evidence/M0/debug_overlay.png` (editor build, `-GPDebugOverlay -GPShotUI`): the overlay draws
Defend state (Idle), press time and contact time (none yet, shown as "-"), contact minus press,
attack slots (0 / 2 at wave 1, read from `DT_Waves`), frame time with FPS, GPU time and game time,
in chalk and azure on an ink panel. It is drawn by the HUD on the canvas, which exists in Shipping;
it is on by default outside Shipping and off in Shipping unless `-GPDebugOverlay`. Defend, press,
contact and slots in use are stubs until M1.

### Not verified

- **Windows.** Nothing has been built or run on Windows. `Tools/ue.ps1` has not been executed
  anywhere (no PowerShell on FLOWBOX); CINQTOP runs it first, from `Docs/CINQTOP-Setup.md`.
- The look was checked on one static test map only. Moving cameras, Shadows, glows and effects are
  not tested yet; the color pass thresholds are starting values.
- Captures come from the game's own frame readback (`FScreenshotRequest`), not from a photo of the
  monitor; the monitor's own color handling is outside the game.
- The debug overlay's Defend, press, contact and slot fields are stubs (M1 fills them).
- No controller, audio or Steam behavior exists yet.
- The Shipping package ran once for 25 seconds; no soak, no 40-start start-and-quit loop, no
  fullscreen start (those are release-candidate checks from section 19).
- Only Linux was packaged; the Windows half of the M0 gate is Markus's run on CINQTOP.
- `main` is not branch-protected: GitHub's free plan offers branch protection only on public
  repositories, and nothing is bought. Only Markus merges, by workflow.
- The ACL plugin (an engine plugin, free) is enabled since the Shadow got its animation
  (2026-11-30): it is the engine's default animation compression. `libsteam_api.so` loads although Steam is
  switched off (it ships with the Steamworks plugin).

### Found and fixed during M0

- UnrealBuildTool crashed before compiling (`ArgumentException … path` in `HotReload.ShouldDoHotReloadFromIDE`):
  a stale editor-PID file (`Engine/Intermediate/EditorRuns/2`) left by the sandboxed 2026-11-02
  install, where the editor ran as PID 2 inside its own PID namespace. On the host, PID 2 is a
  kernel thread with no executable path, which UBT does not handle. Removing that one empty file
  fixed it; UBT deletes such files itself in every other case.
- The derived-data cache ignored the `UE-LocalDataCachePath` environment variable and wrote to the
  SSD; `Tools/ue.sh` now passes `-LocalDataCachePath=` on the command line, which the engine logs as
  honored.
- `-ExecutePythonScript=` splits at spaces and the repository path has spaces; `editor_py` now runs
  a bootstrap from a space-free temporary folder.
- The first capture fell inside a 15-second shader compile that started after the scene looked
  ready; the automation now restarts its wait after any frame longer than 0.5 s.
- CommonUI logged that it needs its own viewport client; `GameViewportClientClassName` is set.

## M1 (Feel), 2026-11-29

Branch `m1-feel`. Package commit `4bd4c77734`. Evidence in `Docs/Evidence/M1/`; raw logs under
`/media/cinqic/Cinqic Storage/GunParry/evidence/m1/`.

### Verified

| What | How | Result |
|---|---|---|
| Defend rules | `Tests/Core/run.sh`: 38 new checks on `GPCore/GPDefend.h` | Parry at the press and just inside 0.25 s; not at exactly 0.25 s; empty window then 0.2 s recovery; held past the window becomes block; pressing in recovery goes straight to block (anti-mash); each catch extends the window by 0.1 s; after a catch, Defend is ready again at once; the 220° arc (110° in, 111° out, behind always hits); angles wrap; counters fire 40 ms after the parry, 80 ms apart, at most five. |
| Frame-rate independence | The same scripted presses, releases and contacts through a frame loop at 30, 60, 144, 240, 17 and 1000 FPS, and with no frames at all | Identical results and identical states at 11 check times in every case (section 22). |
| All tests | `Tools/ue.sh run_tests` | Core 89/89; automation 6/6. Editor and Shipping targets build with 0 warnings. |
| Parry loop, editor build | `Tools/proof/m1_runs.sh`: the bot faces the Red Eye and presses Defend 0.1 s before each lunge lands, for 60 s | 10 Red Eyes rose from ink pools, chased, wound up and lunged; **10 parries, 10 Hand Cannon counters, 10 kills, 0 hits taken**. The overlay shows contact minus press at +100 ms. |
| Same at other frame rates | The parry bot at 30 and 240 FPS | The same counts (10 / 10 / 10 / 0) at 30, 165 and 240 FPS. |
| Block | The bot presses 0.4 s early and holds | **28 blocks, 0 damage**, no counters (a block only buys time). |
| Damage, death, retry | The bot ignores every lunge and retries from the death screen with a fire press | 21 hits of 20 damage, 4 deaths (5 hits each, the mercy time never let two land at once), **4 in-place retries, 0.2 ms each** (no map reload). |
| Five colors in the room | A capture of `L_M1Room` with the HUD hidden | PASS: every pixel a palette hue or on the ink-chalk grey line (`room.png`). |
| Shipping package | `package_linux Shipping` + `make_release.sh` from `4bd4c77734`; fresh unpack; 15 file hashes OK; launched with the editor closed and the parry bot for 60 s | Archive SHA-256 **`476966263e3ac57e7b30cf79fc5ab7003cecfc66e176d14b081628458099a4cc`** (97 MB). Exit 0. 10 parries, 10 counter kills, 0 hits taken; frame time at the 165 FPS cap (6.06 ms, worst 68 ms), GPU median 1.67 ms; capture PASSES the five-color check. |

### Not verified

- **Feel.** Nothing here says whether the parry *feels* good, whether a block and a parry can be told
  apart by feel, or whether the bounce is fun: that is the M1 gate, and only Markus playing can pass it.
- **No human input was used.** The bot drives Defend through the same component as the buttons, but
  the keyboard, mouse and controller bindings have not been pressed by anyone. Mouse sensitivity and
  stick turn rate are guesses.
- The Finger Gun was not fired by the bot (it would kill the Red Eye before it lunges); shooting,
  headshots, reload and the Red Eye's death by gunfire are built but unexercised.
- The bounce (gravity bands, coyote time, jump buffer) is built but was not exercised by any run;
  its height with Appendix A's numbers is computed (about 1.96 m), not measured.
- Sounds were not heard: every run used `-nosound`. Spatialization of the wind-up is untested.
- One Red Eye at a time. Attack slots, wind-up spacing and the off-screen limit only matter with
  several Shadows (M2).
- The Red Eye chases in a straight line (no navigation mesh yet); it can get stuck on the pillar.

### Found and fixed during M1

- The Shipping build failed where the editor build passed: Shipping compiles several files as one
  unit, so two helpers with the same name (`HeadTag`, `SetColor`) collided, and a constant named
  `Range` shadowed a parameter in an engine header. Every file-local helper now has a unique name,
  and the Shipping target is compiled before packaging.
- Forward shading supports one directional light; the room's second one made the engine print an
  orange warning on screen (off-palette text). The fill is now four point lights.
- The map scripts could not replace a map the editor had open as its startup map; they now open it
  and clear it instead.
- The heavy-job guard matched its own caller's command line; it now matches executable names.

## Full game (placeholder art), 2026-11-29

Branch `full-game`, package commit `218ae5a6bb`. Evidence in `Docs/Evidence/Game/`.

### What is in the game now

Everything in the First Direction's game design except art, audio and Steam: the Red Eye, Green
Eye and Boss (two phases, twin slugs, its own slot); pooled, swept enemy projectiles that can be
parried; credit-based waves from `Data/Waves.csv` that flow into each other, the endless rule,
spawning out of sight, the zero-ammo rule, health scaling; score, combo, Shadow Rage (two Hand
Cannons, the Rage parry and its hop) and the 5x cap; health and ammo rewards; first and third
person; the Undercroft greybox; the first-run onboarding; title, pause, settings (with assists that
keep their own best), results with one-press retry; the content note and a placeholder opening;
settings and records saved atomically with a backup.

### Verified

| What | How | Result |
|---|---|---|
| Rules | `Tests/Core/run.sh` | 118/118: Defend (as before) plus 29 score, combo and Rage checks: 1.1x per kill step, 2x combo cap, block -5 steps, damage halves, Rage charges only from base points outside Rage and its 1 s lockout, the filling event's excess not banked, 2x start, +1x per 2 kills, +1x and +1.5 s per Rage parry, 15 s maximum, 5x cap, the 10x ceiling on one event, wave clear unmultiplied and never charging. |
| Automation tests | `Tools/ue.sh run_tests` | 6/6. Editor and Shipping targets build with 0 warnings. |
| Shipping package | `package_linux Shipping` + `make_release.sh` from `218ae5a6bb`; fresh unpack, 15 file hashes OK | Archive SHA-256 **`f46cf95c0089c07b0bbf05629e2632aa9ecf0eebea9f187343d36cc93e3aae27`** (97 MB). |
| 10-minute soak of the package | The play bot (faces the nearest Shadow, shoots, parries lunges and bolts, uses Rage, retries) for 600 s, offscreen, editor closed | Exit 0. **Wave 9**, 127 kills, 30 parries, 37,015 points, 4 deaths and 4 in-place retries. **Memory flat**: process 1,213 MB in the first tenth, 1,212 MB in the last, peak 1,214; GPU memory peak 831 MB. **No stall over 50 ms**: worst frame 28 ms over 98,661 frames; GPU median 2.0 ms. |
| Screens | `-GPScreen=title / contentnote / settings / opening` captures | Each draws as designed (`screen_*.png`). |
| Projectiles pass through Shadows | A bolt stopped by another Shadow in an early run; fixed, then the soak | World geometry only now stops a projectile. |

### Not verified

- **No human has played the full game.** Feel, difficulty, the onboarding's clarity, the menus by
  keyboard and pad, and third person by hand are all untested by a person.
- ~~Navigation mesh: not working yet.~~ **Fixed the same day** (below).
- The onboarding, the Boss's phase change and twin slugs, the Rage parry hop and third person were
  built but not specifically exercised by an evidence run (the soak reached wave 9, past the first
  Boss at wave 5, but did not log its phases).
- The soak's viewport came up at 888 x 500 offscreen in Shipping (the resolution flags were not
  applied there); frame times are therefore for that size.
- Sound was off in every run. Art, music, fonts, the logo and the opening are placeholders.
- Windows and Steam: parked by Markus.

### Found and fixed: the navigation mesh (2026-11-29)

- Cause 1: navigation was set to generate only around "invokers"; with that off, the runtime
  navmesh builds from the map's bounds volume: **75 tiles, and a path across the arena (Lamp Court
  to the north-west room) is found** (`Director: navmesh ...` in the log at 5 s).
- Cause 2: the map scripts' "clear the map" step skipped brush-type actors, so bounds volumes
  piled up across rebuilds; it now removes everything but the world settings and the builder brush.
- The map file was read-only because `.umap` files are LFS-lockable: map edits now take the lock
  (`git lfs lock`) first and release it after pushing.
- Result, play bot for 180 s in the editor build: **wave 12**, both Bosses (waves 5 and 10)
  killed, 83 kills, 24 parries, 1 hit taken, 111,985 points (before the fix: stuck at wave 2).
  The bot parries perfectly, so this says the systems work, not that the difficulty is right.

### The Shadow model and its animation (2026-11-29, animated 2026-11-30)

Built and keyframed by script from the concept sheet:
`Tools/blender/run_blender.sh Tools/blender/build_shadow.py` (MPFB 2.0.18 in an isolated Blender
5.2.2 profile; the CC0 MakeHuman base mesh and its game rig; the clips in
`Tools/blender/shadow_anim.py`), then `Tools/ue.sh editor_py Tools/editor/import_shadow.py`. One
skinned body for everyone; only the eye colors differ (`Shadows/GPShadowLook.cpp`).

| What | Result |
|---|---|
| Body | `SK_Shadow`: 1.84 m, lean and long-limbed, the head a faceless oval, hands 15% larger; **10446 triangles**, 53 bones; plus a **1780-triangle right arm** (static, for the first-person hands). Renders: `shadow_model_front.png`, `shadow_model_side.png`. |
| Clips | 11 at 30 fps, posed by code (`shadow_clips.png`): Idle, Run, WindUpRed, LungeRed, WindUpGreen, Shoot, WindUpBoss, WindUpBossTwin, Stagger, and the player's Defend and Point. One clip at a time with hard cuts; a wind-up clip is time-scaled so it ends exactly on the strike, and Run scales with speed. |
| Skinning | The shoulder weights are smoothed over a wider band and the clavicle takes part of every arm swing, so raised and drawn-back arms do not fold. |
| In game | Red Eyes, Green Eyes, the Boss and the player's third-person body play the clips (`shadow_in_game.png`: two Red Eyes closing in, a Green Eye pointing; `third_person.png`: the player's Point after a shot). The head collider and the Boss's crack ride on the head bone. Bot run, 120 s: wave 3, 74 kills, 14 parries, no animation errors. Shipping package `ab7b324a68-Shipping-20261130-011438`, bot 120 s: exit 0, wave 5, 51 kills, 17 parries, clips cooked and playing. |
| Materials | `M_ShadowBody` and `M_Eye` now allow skeletal meshes (without the flag the engine draws its default material). |

Not done or not verified: a few faint specks at the mouth; the concept's chest crack is not
modelled. Not checked by eye in motion: Markus's playtest is the real check. (The clips, hands and
hatching listed here before were done the next day, below.)

## M3 Content: sound, music, look, the rest of the clips (2026-11-30)

Done without waiting for a playtest, at Markus's request. Evidence in `Docs/Evidence/Game/`
(`look_*.png`, `shadow_finger_gun.png`, `shadow_pose_*.png`); raw logs under
`/media/cinqic/Cinqic Storage/GunParry/evidence/audio-20261130-025735/` and `content-20261130-*/`.

### What changed

| Area | Now |
|---|---|
| Sound effects | 21 sounds synthesized by `Tools/audio/make_sounds.py` in section 15's order: the three wind-ups and the Boss's two-note knock (its phase-two cue), parry ring, Hand Cannon, Finger Gun (snap, slide crack, stone echo), block, ink splash, reward chime (pitched per Shadow kind), bounce, hurt, reload breath, Rage on/off, the warnings (low ammo, low health, Rage ready), and the "Pew pew" pair. Loudness is set by role (RMS), wind-ups and parry loudest. |
| Music | Original, in the style of Elden Ring's score (Markus's direction): `Tools/audio/make_music.py` writes the score as code and renders it with FluidSynth and the FluidR3 GM soundfont (MIT). 3/4 at 138 BPM, D minor; three 20.87 s layers that loop seamlessly and stay in sync (base: low strings, choir, timpani; Boss: brass, horns, war drums, bells; Rage: full choir on our own theme, violins, organ), plus a 43.6 s menu theme (harp, cello, choir, organ). |
| Adaptive mix | `Audio/GPMusic.cpp`: layers fade in and out only on the beat; the Boss layer while a Boss lives, the Rage layer in Rage; music ducks under every wind-up, is low-passed on death and in the pause menu, keeps playing while paused. |
| Settings | Music and effects volumes, "Finger gun sounds: Realistic / Pew pew", mute in background (on by default), saved with the rest. |
| Look | The final color pass now bands the light into four values, hatches the shadow band with diagonal ink strokes, and adds a faint static paper grain (screen space, scaled to the view height). Every pixel is still a palette hue or a grey between ink and chalk. |
| Clips | 20 now (section 14's "about 20"): plus Reload (the fingertip raised to the face), Death (buckles as it melts and sinks), Transition (the Boss's shudder), Bounce, StrafeLeft/Right, RunShoot (Green Eyes aim on the run; the player shoots on the run), Parry (the snap) and Hurt. |
| Hands | Finger poses in every clip: the Finger Gun (index out, thumb up, three curled), fists for the lunge and block, relaxed otherwise. The first-person arm is baked in the Finger Gun pose. |

### Verified

| What | How | Result |
|---|---|---|
| Tests | `Tools/ue.sh run_tests` | Core 118/118, automation 6/6. Editor target builds with 0 warnings. |
| Music in play | Editor build, `GP_SOUND=1` (the full audio mixer into SDL's silent dummy driver), play bot on L_Undercroft for 200 s | Exit 0, wave 13, 115 kills, 33 parries. The log shows the score start on the run, the Rage layer in Rage, the Boss layer with a Boss alive, ducking under wind-ups (0.6), and no audio errors. |
| Look and clips | Third-person and first-person captures from bot runs (`look_first_person.png`, `look_boss_windup.png`) | Bands and hatching on the walls; black Shadows read against chalk; a Boss winding up with its Finger Gun raised; the first-person hands hold Finger Guns. |
| Clip renders | `build_shadow.py` renders (`shadow_pose_*.png`, `shadow_finger_gun.png`) | The poses read as intended. |
| Shipping package | `package_linux Shipping` from clean commit `4208f1fe09` (`builds/4208f1fe09-Shipping-20261130-030955`); play bot for 150 s with SDL's dummy audio driver, offscreen | BUILD SUCCESSFUL. Exit 0, wave 15, 123 kills, 31 parries, 0 deaths. The cooked manifest holds all 25 sounds, the 4 music loops and the 20 clips. Capture: `look_shipping.png` (finger guns, hatching, a Red Eye's bolt in flight). Shipping strips the log, so the music's mood changes were checked in the editor build only. |

### Not verified

- **Nothing was heard.** Every sound and track was made by script and checked by numbers (loudness,
  loop seams, the mixer's log), not by ear. Markus has the first music draft to listen to.
- The music is original but its resemblance to its inspiration has not been judged by anyone;
  Markus should confirm it is a style, not a copy.
- Captions for important cues and the mono option (section 15/17) are not done. *(Superseded:
  both were built in the next section, "M3/M4: effects, fonts, accessibility".)*
- The strafe, bounce, hurt and parry clips are chosen by code but were not captured in motion.
- The grain still stipples band edges where light changes slowly; whether that reads as hand-drawn
  or as noise is Markus's call.

## M3/M4: effects, fonts, accessibility (2026-11-30)

| Area | Now |
|---|---|
| Effects | `Tools/art/make_flipbooks.py` draws one 8 x 4 mask atlas (`effects_atlas.png`): ink splash, muzzle star, parry ring, spark, as wobbly brush shapes. `UGPEffectsSubsystem`: 64 pooled camera-facing cards in `M_Effect` (masked, unlit, palette color by index), on game time so hit-stop freezes them. Ink splashes where shots land and when a Shadow dies; a muzzle star at the fingertip; an azure parry ring; and the **reward streak**: the dead Shadow's eye light flies into the player in its color and chimes on arrival. The old sphere placeholders are gone. |
| Fonts | Noto Serif Display Bold (titles, score, wave, ammo) and Noto Sans Bold (small text), SIL OFL 1.1 from the system's `fonts-noto-core`; license in `SourceArt/Fonts/LICENSE-Noto.txt`. Runtime fonts built from the imported faces. |
| Accessibility (section 17) | Captions for wind-ups and warnings with direction ("BOSS WINDING UP, AHEAD"; threats in crimson); mono (no panning); patterned eye cores (crimson eyes get a chalk dot, emerald an ink ring); high-contrast crosshair (ink backing); HUD scale 75-150%. 23 settings fit one screen. |
| Fixes | The debug overlay no longer covers menu text (editor builds only); combo, health and Rage text no longer overlap their bars; all HUD text has an ink outline, so chalk text reads against chalk walls (`hud_outline.png`). |

Verified: tests (core 118/118, automation 6/6, editor build 0 warnings); captures of the effects
demo (`effects_demo.png`, `-GPEffectsDemo`), the title and settings in the new fonts
(`screen_title.png`, `screen_settings.png`), play with captions and the high-contrast crosshair
(`captions_crosshair.png`), and the HUD (`hud_fonts.png`).

Shipping package `74f0211adf` (`builds/74f0211adf-Shipping-20261130-034657`), play bot 150 s with
SDL's dummy audio: exit 0; the last life reached wave 10 (54,700 points; the report covers the last
of three lives); fonts, atlas and effect material cooked. An earlier package of this work
(`f451473c83`) also exited 0; its capture showed chalk HUD text vanishing on chalk walls, fixed by
the outline above.

Not verified: the patterned eye cores were not captured close enough to see; mono was not heard;
key remapping, aim assist, ultrawide anchoring and controller polish (rest of section 17, M4) are
not done *(superseded: built in the next section, "M4: controls, aim assist, ultrawide")*; the brush display face section 16 suggests was not used (only fonts already on the
machine, no download), so Markus may want to pick one.

## M4: controls, aim assist, ultrawide (section 17)

| Check | How | Result |
|---|---|---|
| Bindings logic | `Tests/Core/run.sh` (`GPBindings.h`) | 182 checks pass: defaults and bumper-jumper have no conflicts; binding a used key swaps the two actions; taking Defend's bumper mirror clears it; Escape, Start, axes and controller movement can't be bound; a refused binding changes nothing; save and load round-trip; a hand-edited conflict falls back to defaults. |
| Hor+ and aim assist math | same | 95° at 16:9 becomes about 112° at 3440 x 1440 with the same vertical view; narrower screens keep the setting; slowdown, pull and the 1.5° airborne cone scale with strength and never act on the mouse. |
| Remaps persist | `Tools/ue.sh run_tests` (`GunParry.Save.ControlsAndRemapsPersist`) | 7/7 automation tests pass. |
| Controls screen | `-GPScreen=controls -GPShotUI` | `Docs/Evidence/Game/screen_controls.png`: options, then 13 actions in keyboard and controller columns, reset, back. |
| Ultrawide | play bot at 3440 x 1440 | `Docs/Evidence/Game/ultrawide_3440.png` (half size): wider view at the sides, HUD inside the central 16:9 area. |
| Shipping | package `6981105123`, play bot 150 s, SDL dummy audio | Exit 0; wave 15, 184,320 points, no deaths. |

Not verified: no key was actually rebound by hand (capture needs a real key press); aim assist,
hold-to-fire, the Parry-only input and vibration were not tried with a real controller; prompts
switching between keyboard and controller were not seen. Brightness and the graphics options followed
(next section).

## M4: display options and brightness (section 17)

| Check | How | Result |
|---|---|---|
| Display logic | `Tests/Core/run.sh` (`GPDisplay.h`) | 203 checks pass: no preset lowers anti-aliasing or view distance; render scale 50-100% and brightness 50-150% step by 5% and stop at the ends; brightness 50% is -1 stop; the resolution list puts the desktop size first, drops duplicates, sizes under 1280 x 720 and sizes bigger than the desktop. |
| Display settings persist | `Tools/ue.sh run_tests` (`GunParry.Save.DisplaySettingsPersist`) | 8/8 automation tests pass: the settings round-trip; out-of-range values are clamped; an older settings file keeps today's look (borderless, desktop size, EPIC, 100%). |
| Five colors at every setting | `L_ColorProof` with `-GPQuality`, `-GPBrightness`, `-GPRenderScale`, then `Tools/proof/check_colors.py` | **0 off-palette pixels of 2,073,600** at default, LOW + 50% brightness, EPIC + 150% brightness, LOW + 50% render scale and MEDIUM + 75% render scale + 80% brightness. Report confirms `r.MSAACount=4`, `sg.AntiAliasingQuality=3` and `sg.ViewDistanceQuality=3` at LOW, and `r.ScreenPercentage=50` / `75`. |
| Render scale fix | same | The engine's default bilinear upscale ran after the color pass and gave 23,204 off-palette pixels (1.1%) at 50%. Nearest-neighbour upscaling now gives 0. A first try also left `r.ScreenPercentage` at 100 because a game-setting priority is below `[SystemSettings]`; fixed. |
| Brightness | `-GPScreen=display -GPShotUI`, 100% and 60% | `Docs/Evidence/Game/brightness_100_vs_60.png`: at 60% the far wall drops a value band into hatching; colors unchanged. |
| Display screen | `-GPScreen=display -GPShotUI` | `Docs/Evidence/Game/screen_display.png`: window mode, resolution, VSync, frame cap, quality, render scale, brightness, back, with a live view of the arena on the right. |
| Shipping | package `4efb68b9ed`, play bot 150 s offscreen, SDL dummy audio | Exit 0; wave 11, 87,820 points, one death and retry. Report: `r.MSAACount=4`, `r.ScreenPercentage=100`, `r.VSync=0`, every quality group at 3. |
| Real window | same package, `./GunParry.sh -GPQuitAfter=15` (no `-windowed`) on the 3440 x 1440 desktop | Exit 0; borderless at 3440 x 1440 (the desktop). Unreal's own `GameUserSettings.ini` was written with borderless, frame limit 120, VSync off. It also kept a stored size of 1920 x 1080, which borderless ignores. |

The proof map's own swatch table still lists six misses at every setting, default included: the
first-person hands (added in M1) now cover two Emerald swatches, and three unlit Chalk swatches read 1-3/255 below chalk white. These are
older than this work and unrelated to it; the whole-frame check above is the one that matters.

Not verified: switching window mode and resolution by hand, the 12-second undo and the start-up
re-check on Cinnamon (they need real key presses on a real window); fullscreen at a non-desktop
size; VSync on a real display; the frame-time cost of each preset (the arena is light, so EPIC
is expected to hold the cap on the 2060).


## M4: lifecycle and soak (section 22)

| Check | How | Result |
|---|---|---|
| 100 retries in a row | editor build, play bot, `-GPRetryEvery=4 -GPRetries=100` (mid-run Restart, as from the pause menu) | **Pass.** Exit 0 after 100 retries. One second after every retry the world held exactly 136 actors and 1 Shadow (min = max), so nothing leaks from one run into the next. Memory grew 7 MB after the first minute; 0 frames over 50 ms in 47,876. |
| Seeded replay (wave 1) | same run | 100 retries compared with the first run's wave 1 spawn order: 0 differ. |
| One-hour soak | Shipping package `22afb4b377`, play bot, offscreen, `-GPQuitAfter=3600 -GPMaxFPS=120`, SDL dummy audio | **Pass.** Exit 0 after 60 minutes. Memory 1,207 MB at one minute, 1,189 MB at the end (peak 1,215; **-18 MB** after the first minute), so no leak. Live actors 131-153 throughout. **1 frame over 50 ms (71 ms), 0 over 100 ms, in 431,722**; frame time median and p99 8.33 ms (the 120 FPS cap); GPU median 1.43 ms, p99 3.64 ms. |
| Seeded replay (deep waves) | same soak | Waves 1-9 of a later run compared with the first run's spawn order: 0 differ. |

The soak ran at 1280 x 720, not the 1920 x 1080 asked for. The offscreen dummy video driver falls back
to 1280 x 720 when `-windowed` is missing; the controls run at `6981105` did the same. Later offscreen
runs should pass `-windowed`. The GPU figures above are therefore for 1280 x 720. The report shows
only the last run's score line; the bot died rarely enough in the hour that it played only a few runs.
Not covered: a soak with a real window and display, and memory on the GPU side (only system memory
was sampled).

## First person only, colour proof, cost per preset (2026-11-30)

Markus decided the game is first person only. Third person is removed and kept as a possible future
feature (`Docs/DECISIONS.md`, `Docs/Future.md`). Commit `1e4aadd`.

| Check | How | Result |
|---|---|---|
| Rules | `Tests/Core/run.sh` | 211 checks pass, 0 fail. New: a save that still names the removed Switch View and Shoulder actions loads its other keys, and no such action remains. |
| Engine tests | `Tools/ue.sh run_tests` | 8 pass, 0 fail. |
| Settings | Shipping `1e4aadd6c1`, `-GPScreen=settings -GPShotUI` | `Docs/Evidence/Game/screen_settings_first_person.png`: no VIEW row. |
| Colour proof | editor, `L_ColorProof`, 1920 x 1080, `-GPHideHands` | **Pass: 45 of 45 swatches, 0 off-palette pixels of 2,073,600** (`colorproof_first_person_only.png`). This is the first full pass since the M1 hands. The hands covered two Emerald swatches; `-GPHideHands` keeps them out of the capture. Three Chalk swatches read 1-3/255 low because of the paper grain that `ColorSnap.hlsl` draws on purpose, up to 0.015 of the ink-to-chalk line. `check_colors.py` now allows that much and no more. |
| Cost per preset | Shipping `1e4aadd6c1`, play bot, offscreen at a true 1920 x 1080 (`-windowed -ForceRes`), cap 500 FPS, 180 s each | LOW 87,931 frames (about 489 FPS, held by the 500 cap). MEDIUM 70,498 (about 392 FPS, 2.6 ms). HIGH 66,028 (about 367 FPS, 2.7 ms). EPIC 63,706 (about 354 FPS, 2.8 ms). **0 frames over 50 ms in any preset**, and every run exited 0. Even EPIC runs at more than twice the 165 FPS default cap on the RTX 2060. Replay: 0 waves differ. |

These are averages over the fixed 180 s. Percentiles and GPU time are missing because the runs did
not pass `-GPFrameStats`. An earlier attempt with `-windowed` but without `-ForceRes` got an 888 x 500
window and was thrown away. Offscreen runs need both switches for a true size. The bots played
different runs on each preset (waves 8-14), so the presets did not draw identical scenes.
Not covered: a person playing first person after the change (nothing first-person changed except
that the hands no longer depend on a view setting).

## M4: achievements, Extras, pad disconnect, the wave stall (2026-12-01)

| Check | How | Result |
|---|---|---|
| Achievement rules | `Tests/Core/run.sh` (`GPAchievements.h`) | 243 checks pass. Each of the ten unlocks once and only on its rule. Empty Hands needs five out-of-ammo counter kills in one run, and a retry resets the count. Bounce House needs ten airborne kills. Double Tap needs two phase-two Boss shots from the same Boss on the same press. Untouchable needs a wave of 8 or more with no hit while it was open, judged per wave because waves overlap. Wave 20 unlocks at wave 20. |
| Achievements in play | editor, play bot, 35 s | To Fight, Return to Sender, Shadow Rage, Five Alive and Two-Faced unlocked in real play, logged and saved to the bot's profile. |
| Engine tests | `Tools/ue.sh run_tests` | 8 pass, 0 fail. |
| New screens | `-GPScreen=extras|leaderboard|stats|credits -GPShotUI` | `Docs/Evidence/Game/screen_extras.png`, `screen_leaderboard.png`, `screen_stats.png` and `screen_credits.png` (half size). |
| Pause on pad disconnect | `Tools/proof/virtual_pad.py` (a virtual Xbox 360 pad through uinput), editor build in a real 1280 x 720 window, play bot | Pad tapped A every 2 s, then unplugged: `Input: controller 0 disconnected (in use)`, and the run ended on the **PAUSED** screen. Pad plugged in but never pressed, then unplugged: logged, and the run stayed **PLAYING**. |
| Bot profile | `-GPBot` runs | Saved under `Saved/ProfileBot`, so bot scores no longer reach the player's records or the leaderboard. |
| Name search | `git grep` over the repository; byte search of the Shipping package | The two real pistol names appear only in the private design documents' rules. The package's three byte matches are inside other words ("Profiling**Lock**", "Tag**Lock**", "Missing**Lock**s"). Clear. |

**Offscreen runs never see controllers.** SDL in the engine opens no gamepad when the dummy video driver is used, even though the system's SDL2 sees the virtual pad. Controller checks need a real window.

**The wave stall (S2, fixed).** A wave-20 stress run showed 14 kills in 5 minutes and no wave
clear. The new end-of-run report line showed two Red Eyes at the same spot (-1100, 1100, 100), both
walking with a live path at speed 0. They had risen from the same ink pool within the same second
and spawned on top of each other. Two capsules on exactly the same point cannot push apart, so the
wave could never end. The one-hour soak at `22afb4b` ended on wave 15 with one death in the hour,
which fits this stall.

The fix:
- The director no longer spawns onto a pool while a living Shadow stands within 2 m of it.
- A stuck watchdog moves a Shadow that has gone nowhere for 2 s (6 s while on screen) to a clear
  spot on the navigation mesh.

After the fix:
- A 90 s editor run at wave 20 had 57 kills and 5 bot deaths, so the wave now fights back.
- A 240 s run from wave 1 had 117 kills and 4 deaths, and the watchdog never fired.
- Replay: 20 waves compared, 0 differ.

**The earlier soak's "flat memory, one hitch" result** therefore came largely from a stalled wave.
It is repeated on the fixed build below.

## Release-candidate checks on the fixed build (`0434ad7`, 2026-12-01)

Shipping package `0434ad7da9`, offscreen at a true size (`-windowed -ForceRes`), play bot, SDL dummy
audio, 165 FPS cap. Graphics memory is the whole GPU as `nvidia-smi` reports it; the desktop alone
uses 256 MiB.

**Wave-20 Rage stress (Appendix C, section 19).** HIGH preset, `-GPStartWave=20 -GPRageAlways`,
300 s per resolution. Every run that died restarted at wave 20 (17 to 18 deaths per run), so the
whole 5 minutes was wave 20 with Rage back to back.

| Target (section 19) | 1920 x 1080 | 3440 x 1440 |
|---|---|---|
| 95% of frames 16.7 ms or less | **6.06 ms** (the 165 FPS cap) | **6.06 ms** |
| 99% of frames 20 ms or less | **6.06 ms** | **6.06 ms** |
| No stall over 50 ms | **0 of 49,167** (slowest 6.08 ms) | **0 of 49,168** (slowest 6.10 ms) |
| GPU 11 ms or less | median 2.62, p99 **3.01 ms** | median 5.28, p99 **5.64 ms** |
| Graphics memory 3 GB or less | peak 1,045 MiB (about 790 MiB for the game) | peak 1,129 MiB (about 870 MiB) |
| System memory 2.5 GB or less | peak **1,303 MB**, flat after the first minute | peak **1,295 MB**, flat |
| Download under 1.5 GB | package **191 MB** on disk (pak files 59 MB) | |

Every target is met with a wide margin. The 3440 x 1440 GPU time is about double the 1080p time
and still half the budget.

**Soak, first attempt.** The run meant to last an hour stopped at 900 s, because the automation's
safety timeout was not raised. That quarter hour was clean:
- 0 frames over 50 ms in 147,997.
- Memory -2 MB after the first minute.
- 53 waves replayed identically.
- 9 bot deaths, so runs now end and restart as they should.

The full hour is below.

**One-hour soak** (`0434ad7da9`, 1920 x 1080, EPIC, 165 FPS cap, `-GPQuitAfter=3600 -GPTimeout=3900`):
**pass.**
- Exit 0 after 60 minutes.
- **0 frames over 50 ms in 593,632.** The slowest frame took 6.31 ms, so every frame held the cap.
- GPU median 2.54 ms, p99 2.71 ms.
- System memory 1,249 MB at one minute and 1,252 MB at the end: **+3 MB**, no leak.
- Graphics memory peaked at 1,037 MiB for the whole GPU.
- The bot died and retried 35 times, made 875 kills and unlocked 7 achievements.
- 202 waves replayed identically against the first run.
- No Shadow was left stuck at the end.

Unlike the `22afb4b` soak, the waves never stalled: the runs kept ending and restarting as they
should.

**40-start start-and-quit loop** (section 19, Appendix C): **pass.**
- Same package, real windows on the Cinnamon desktop.
- Each start plays 2 s with the bot, then quits.
- Windowed at 1280 x 720: **40 of 40** exited cleanly (5.1 s on average per start and quit).
- Fullscreen from the profile at the desktop size: **40 of 40** at 3440 x 1440 (5.2 s each).
- Launch to playing takes about 3 s, far under section 19's 20 s.

**First launch with an empty shader cache:** a 120 s run with the NVIDIA driver cache pointed at an
empty folder.
- It filled 51 MB of new shaders.
- **0 frames over 50 ms in 19,466**, slowest 8.4 ms.
- The engine's own pipeline precaching is enough, so no bundled pipeline cache is needed.

**Later changes, same day.** Markus decided there will be no Windows or Steam release. The Steam
plugin and stub were removed, and Leaderboard became Records. That build (`0.9.0`) passes 243 core
checks and 8 engine tests. Its own Shipping check is below.

**0.9.0 package** (`faaae609b0`, Shipping, the release build):
- No Steam files in the package. It is 190 MB on disk, and the archive is 100 MB.
- 180 s play-bot run: exit 0, 93 kills, 4 deaths and retries, **0 frames over 50 ms in 29,369**,
  and 20 waves replayed identically.
- Title screen (`Docs/Evidence/Game/screen_title.png`, half size): Play, Records, Settings, Extras,
  Quit.
- Release folder `release/faaae609b0-20261201-025142/GunParry-0.9.0-linux-x86_64`:
  - `VERSION.txt` names commit `faaae609b0598bd59d267ab98bbd7e052a870864`.
  - `SHA256SUMS` checks out.
  - `RELEASE_NOTES.md` sits beside the game, and `Licenses/` holds `LICENSES.md` and the font
    license text.
  - Archive SHA-256: `3907ac1368c0d19547d8a5a201da60f2787e07c7f81481e75cd549b1ab1bbf5e`.

The soak, the start loop and the stress runs used `0434ad7da9`. Between that build and `0.9.0`, the
code changed only to remove the Steam plugin and stub and to rename Leaderboard to Records. The
smoke run above is this build's own check.

Not verified on 0.9.0, as listed in the release notes:
- Real controllers in a person's hands.
- Rebinding and window changes by hand.
- Hardware other than the RTX 2060.
- Outside players and balance from playtests.
- The opening stills and the title logo, which are still to be drawn.

## 0.9.1: drawn-art drop-in (`9a5a090`, 2026-12-01)

| Check | How | Result |
|---|---|---|
| Art path | throwaway test PNGs (a 1920 x 1080 still and a 1200 x 300 logo with transparency), `Tools/editor/import_art.py`, editor captures of the opening and the title | Both imported. The still filled the opening card under its line; the logo replaced the title text. The colors came out exact (sky #0088FF, ember and ampersand #E6192B). The test art was then deleted and never committed. |
| Art check | `Tools/proof/check_art.py` | The test still read 0.02% off the palette (anti-aliased test text) and the logo 0.00%. The full-size color proof reads 0.00%. |
| Without art | Shipping `44e48b94a3`, `-GPScreen=opening` | It cooks with no art present and draws the placeholder card, as before. |
| 0.9.1 package | Shipping `9a5a09081e`, 120 s play bot | Exit 0. **0 frames over 50 ms in 19,470.** 5 waves replayed identically. |
| Release folder | `release/9a5a09081e-20261201-030225/GunParry-0.9.1-linux-x86_64` | `SHA256SUMS` checks out. Archive SHA-256 `c92be1c244451a16aa00e963b2fe85f94e9c1f1f6a5a08c911a41333a2e59535`. |

The longer checks (the one-hour soak, the 80 starts and the wave-20 stress) ran on `0434ad7da9`.
Since then, only the Steam removal, the Records rename and the optional art path changed.

**Still open, and only Markus can close them** (`Docs/Playtest.md`):
- Playing and approving a build.
- His DualShock 4.
- The display options by hand.
- The six opening stills and the logo.

## 0.9.2: PlayStation or Xbox button prompts (2026-12-01)

| Check | How | Result |
|---|---|---|
| Labels and detection | `Tests/Core/run.sh` | 295 checks pass. Each pad button has an Xbox and a PlayStation name. Every default binding's buttons are labelled in both styles. The device list as FLOWBOX showed it with Markus's DualShock 4 is detected as PlayStation. A virtual Xbox 360 pad is detected as Xbox. A mouse alone, or the DualShock's motion sensors alone, count as no controller. |
| Setting saved | `Tools/ue.sh run_tests` (`GunParry.Save.ControlsAndRemapsPersist`) | 8 of 8 tests pass. The choice survives a save and load, an out-of-range value is clamped, and a file from before the setting means Auto. |
| In the game | editor, `-GPScreen=controls`, with Markus's DualShock 4 connected over Bluetooth | The log shows `PlayStation controller found`. The screen reads BUTTON PROMPTS AUTO (PLAYSTATION) and lists the controller column as R2, L2 + L1, CROSS, SQUARE, R1 and SHARE (`Docs/Evidence/Game/screen_controls_playstation.png`). |
| Found on the way | the same run | Unreal's file loader reads `/proc` files as empty, because they report a size of 0. Detection reads them with a plain loop instead. |

Not verified: the prompts during play and the rumble with the real DualShock in Markus's hands.
That is his playtest.

## 0.10.0: the feel pass (2026-12-01)

Markus's first impression of 0.9.2: shooting should feel more satisfying, the characters move
robotically, the fingers and arms are jerky. Causes found: the first-person arms were rigid meshes
that jumped between two poses, with fingers that could not move; the camera had no motion at all;
Shadows cut between clips and snapped to face the player every frame; every clip moved all its
joints in lockstep on one sine curve. What changed is listed in `Docs/RELEASE_NOTES.md` and
`Docs/DECISIONS.md`.

| Check | How | Result |
|---|---|---|
| Spring and footstep math | `Tests/Core/run.sh` (`GPFeel.h`) | 313 checks pass (18 new). Springs settle on target; critically damped ones never overshoot; underdamped ones overshoot 5–30% and settle; the same motion at 30, 60 and 240 fps; a 0.25 s hitch keeps a stiff spring stable; footsteps come twice per stride, never in the air or standing still; the reload lifts and returns in time. |
| Engine tests | `Tools/ue.sh run_tests` | 8 of 8 pass. |
| Sounds | `Tools/audio/make_sounds.py`, byte compare | Only `S_FingerShot` changed; `S_Hit`, `S_Kill`, `S_Step`, `S_Land` are new. Every other sound is byte-identical (the new ones use their own seeds). |
| Shadow rebuild | `Tools/blender/build_shadow.py` | The body is unchanged (10,446 triangles, same head). 25 clips (5 new first-person hand clips). `SK_Shadow_Arms`: both arms, 3,602 triangles, on the same skeleton. |
| In the game | editor build, `-GPBot=play`, 60–75 s, 1920 x 1080 | Exit 0, no new warnings; waves replay identically (0 differ); 1 frame over 50 ms in about 7,000. The skinned hands sit where the old arms were, one arm per component (`Docs/Evidence/Game/feel_hands_rage.png`). |

Not verified: how it feels. That is Markus's call (`Docs/Playtest.md`, section 2).

Release: `GunParry-0.10.0-linux-x86_64` from `deb1f28`, folder
`release/deb1f28947-20261201-170528/`, archive SHA-256
`e26dc0609a61224b6eacf2b9ea7286658ac300ad703af2d47cdf2154db0b5a43` (101 MB). Smoke test of the
release itself (`-GPBot=play`, 45 s, Shipping): exit 0, wave 6, 0 frames over 50 ms of 5,160.

## 0.11.0: motion check, footsteps, deaths (2026-12-04)

| Check | How | Result |
|---|---|---|
| Pop detector | `Tests/Core/run.sh` (`GPMotion.h`) | 321 checks pass (8 new): a smooth swing has no pops; a one-frame snap, a hard cut and a one-frame flicker are found at their frame; an intended spring kick, a long frame and a hit-stop freeze are not pops, but the same snap without a kick behind it is. |
| Engine tests | `Tools/ue.sh run_tests` | 8 of 8 pass. |
| Motion, first run | editor build, `-GPBot=play -GPMotion=`, 90 s, 1280 x 720, 120 fps | 25 pops: hands 5, Shadows 20. The Boss's arm 70.7 cm in one frame as it fired; arms 17-42 cm mid-Run; one fingertip jump of 51 cm. |
| Causes and fixes | the probe's samples around each pop | (1) The Boss fires from an arm raised overhead into a forward pose with a 0.04 s blend: now 0.1 s, a throw. (2) The blender held 3 layers and dropped the oldest when a 4th came, so the next one jumped to full strength (rapid fire restarts the hand clip 6 times a second): now 8 layers. (3) The hands, stick look and aim assist took real time as game delta / time dilation, but hit-stop changes the dilation mid-frame: the hands leapt 0.1 s as a pause began and froze a frame as it ended, on every parry and Finger Gun kill since 0.10.0. They now use the engine's real frame time. |
| Motion, after the fixes | the same, 120 s | 0 pops in 101,240 samples over 136 tracks; 0 frames over 50 ms; waves replay identically. 638 Shadow footsteps played (the count is taken in the game; bot runs are muted). |
| Frames | `-GPFrames=`, 120 frames at 60 fps; `Tools/proof/frames_sheet.py` | A Red Eye parried and countered close up: thrown back with its arms flung out as it bursts (`Docs/Evidence/Game/motion_death_parry_sheet.png`). The frames also showed the second ink splash standing up in front of the camera when a Shadow dies close by (effect cards face the camera): now smaller, and skipped within 3.5 m. |
| Blender | `Tools/blender/build_shadow.py` | Body and arms unchanged; the Death clip is 22 frames (0.7 s). The review renders failed until FLOWBOX was restarted: an NVIDIA driver update (595.99 to 595.112) had left the old kernel module loaded. `GP_SKIP_RENDERS=1` builds without them. |

Not verified: the footsteps and the new death have not been heard or watched in motion by a
person. Frame captures stall the game (one PNG per frame), so a run with `-GPFrames` shows hitches
by design; the motion figures come from runs without it.

Release: `GunParry-0.11.0-linux-x86_64` from `296f49f`, folder
`release/296f49f65e-20261204-054856/`, archive SHA-256
`8d3100a4ec5c0807e2d437e3c9f451c61bbbe6218babf13114e508ad2b6e1e2a` (101 MB), with
`Licenses/LICENSE.txt`. Smoke test of the release itself (`-GPBot=play -GPMotion=`, 60 s,
Shipping, 1920 x 1080): exit 0, wave 5, 0 frames over 50 ms of 6,958, 0 pops in 44,824 samples,
316 footsteps.

## 0.12.0: running legs, misses, bars (2026-12-22)

Claude looked for weak spots and Markus said "Build all four". The main one: Shadows always face the
player but only ever played the forward run, so one backing away moonwalked and one circling slid
sideways, and the feet skated even straight ahead. The 0.11.0 motion check could not see it: it looks
for sudden jumps, and sliding is smooth.

The motion check now also measures sliding: how far the ball of a foot moves over the floor while it
is down (within 3 cm), as a share of how far the body moved. 0% is a planted foot; 100% is a foot
carried along with the body.

| Check | How | Result |
|---|---|---|
| Gait and slide rules | `Tests/Core/run.sh` (`GPGait.h`, `GPMotion.h`) | 336 checks pass (15 new): every direction has a clip, the hips never turn more than 60 degrees, a path along a boundary keeps its clip, and the game's three clip speeds equal the ones the clips are made to. |
| Engine tests | `Tools/ue.sh run_tests` | 8 of 8 pass. |
| The clips | `Tools/blender/build_shadow.py` | All eight travelling clips plant at exactly their speed (280, 200 and 210 cm/s at rate 1, straying 0.0). The build stops if one strays by 3%. `Docs/Evidence/Game/shadow_gaits.png`. |
| Sliding before | the 0.11.0 clips, `-GPBot=play -GPMotion=`, 65 s | Red Eyes 102%, Green Eyes 154%, the Boss 111%. |
| Sliding after | the same, 45 s | Red Eyes 15%, Green Eyes 19%, the Boss 19%. The run alone is 11%; most of the rest is the first 0.2 s of setting off or changing direction, where two poses blend. |
| Every direction | `-GPEveryWay` (new, not in Shipping): Shadows walk all the way round, 45 s | Run 10%, backpedal 17%, sidesteps 16% and 18%. In ordinary bot play they mostly come and go, so the sidesteps need this switch to be seen at all. |
| Pops | the same runs | 0. The first every-direction run had 1: a Green Eye that fired on the run and then stopped played its recoil late. It now holds its aim. |
| Shots | `-GPFrames=`, 1280 x 720 | The dash runs from the fingertip to the crosshair; misses leave ink on the wall (`Docs/Evidence/Game/shot_dash_and_marks.png`). The frames showed the muzzle flash had been drawn below the hand since the skinned hands of 0.10.0: it now sits on the fingertip. |
| Title | `-GPScreen=title`, measured in the capture | The name's centre is 1 px from the screen's at 1920 wide (it was about 54 px off). |
| Sounds | `make_sounds.py`, git | Only `S_Chip` is new; every other sound is byte-identical. |

Not verified: nobody has watched the new running in motion, or heard the chip on a wall. A player who
circles a Shadow will see the sidesteps more than the bot does.

Release: `GunParry-0.12.0-linux-x86_64` from `b56f54c`, folder
`release/b56f54c195-20261222-073549/`, archive SHA-256
`a78f3659dbe56d7db450aa08f3cb306e2c4b960afeebd1b776e0f3500ab5c996` (101 MB). Smoke test of the
release itself (Shipping, 1920 x 1080, 50 s, twice): exit 0, 0 pops, Red Eyes 15% and Green Eyes 18%
sliding, waves replay identically. The first launch had 1 frame between 50 and 100 ms; the second had
none, its slowest measured frame 8.35 ms.

## 0.13.0: the Undercroft in stone, live menus, a readable HUD (2026-12-22)

Markus: "I want you to work on making Gun and Parry have AAA quality overall." The audit put the
grey-block arena first, then the menus and HUD, then the room's atmosphere.

| Check | How | Result |
|---|---|---|
| Rules | `Tests/Core/run.sh` | 336 checks, 0 failed. |
| Engine tests | `Tools/ue.sh run_tests` | 8 of 8 pass. |
| A fight | editor build, 1920 x 1080, `-GPBot=play`, cap 120, 45 s | 5,161 frames: median and p99 8.33 ms, slowest 8.35 ms, none over 50 ms. GPU median 3.50 ms, p99 4.69 ms on the RTX 2060. Memory did not grow. 2 waves replayed after a death, 0 differ. |
| A late wave in Rage | `-GPStartWave=18 -GPRageAlways`, 20 s | GPU median 3.50 ms, p99 4.89 ms; no long frames. |
| The title scene | `-GPScreen=title`, 6 s | GPU median 3.61 ms, p99 4.98 ms; no long frames. |
| Pops and sliding | `-GPMotion=`, the fight above and `-GPEveryWay` (35 s) | 0 pops in both. Red Eyes slide 15%, Green Eyes 20% (0.12.0: 15% and 19%). |
| Every screen | `-GPMenu=`, looked at one by one at 1920 x 1080; title, settings, stats, play and results also at 3440 x 1440 | `Docs/Evidence/Game/screen_*.png`, `undercroft_*.png`, `ink_wipe.png`. |
| The mouse | `-GPMenu=` with `point`, `click`, `release`, `rclick` | Pointing selects, clicking a slider sets it and dragging moves it, clicking a choice changes it, right-click goes back. |
| Display undo while paused | window mode changed from the pause menu, then left alone | Counts down and undoes itself; the saved settings are unchanged. Before, it never ran out. |
| Quitting to the title | the report's list of living Shadows | 0. Before, they stayed standing. |
| Sound | the game's own mix recorded to a file (`SDL_AUDIODRIVER=disk`), with and without music | The draught, the menu sounds, the bell and the shot on Play all sound. The draught is about 10 dB under the music. The mix peaks at -0.9 dB: no clipping. The menu tick was lost under the music, so it is louder now. Older sound files are byte-identical. |
| Colours | `check_colors.py` on `L_ColorProof` | 45 of 45 swatches, 0 off-palette pixels. See the note below. |

Colour note: the first run failed on two chalk swatches. One to three pixels in each sample of 81
were 4/255 under chalk where the grain's limit is 3.5. The shader has not changed since 0.10.0.
Captures from 2026-12-04 do not have these pixels and captures from 0.12.0 do, so the change came in
between, probably with a system or driver update. The picture is rounded twice on its way out (to 10
bits, then 8) and the check allowed for one, so it now allows 0.75 of a step instead of 0.5. The
difference cannot be seen.

Not verified: nobody has played this version, heard it through speakers, or used the menus with a
real hand on a mouse or pad. The missed-shot marks on the new stone were seen in captures but have no
test of their own. Only one computer has run it.

What still separates it from a big-budget game, in order:

1. **The opening** is still coloured rectangles, and the title is type, until Markus draws the
   stills and the logo.
2. **Playtesting.** Difficulty and feel have been tuned by numbers and one short play.
3. **The music** is composed for the game but played by a small General MIDI soundfont. Better
   sampled instruments would be heard at once. (Done in 0.14.0, below.)
4. **The animation** is keyframed in code. It is clean now, but a hand animator or motion capture
   would give it more weight and character. (Made from recorded performances since 2026-12-26, below.)
5. **Scale:** one arena and three kinds of enemy. That is the game's chosen size, not a fault.

Release: `GunParry-0.13.0-linux-x86_64` from `813fe92`, folder
`release/813fe92df1-20261222-150223/`, archive SHA-256
`f8982bc41a2b0a6a2449b18eed4a5856b1c2ac03d97fe561f4aa73da97b22d5c` (110 MB). Smoke test of the
release itself (Shipping, 1920 x 1080): a 40 s bot fight, exit 0, 4,561 frames, slowest 8.34 ms, 0
pops, Red Eyes 14% and Green Eyes 18% sliding, GPU p99 4.78 ms, memory 1,400 MB and steady. A second
launch went title, Settings, back, Play: exit 0, its only three long frames (84 to 115 ms) match the
three screenshots it took. The cursor is in the package. The bot did not die in the fight, so the
replay check above is from the editor build only.

## 0.14.0: new music (2026-12-22)

Markus: "Improve the music", and "I added an music app on my PC for you to create music from scratch".
The app is LMMS. Both pieces were written for the game (`Tools/audio/score.py`), saved as LMMS projects
(`SourceArt/Audio/Music/*.mmp`) and rendered by LMMS with recorded instruments.

| Check | How | Result |
|---|---|---|
| Rules | `Tests/Core/run.sh` | 336 checks, 0 failed. |
| Engine tests | `Tools/ue.sh run_tests` | 9 of 9 pass. New: the fight's layers are equally long, a whole number of bars, and keep playing while silent. It failed before the fix below. |
| The score on paper | `make_music.py --check` | No note outside its instrument's range. The only clashes left are passing notes and two chords meant to rub (bars 14 and 54). |
| The four loops | `check_music.py`: beat, tuning, chords, loop point | Attacks land 8 to 22 ms after the beat; tuning within 3.3 cents; the written chord is the best fit in 263 of 272 bars, counting each layer; no step at the loop points; the three fight layers are equally long. |
| Level against 0.13.0 | loudness at the game's own volumes | Within 0.5 LU in every mood, so the balance with the shots is unchanged. |
| The layers in a fight | 125 s bot fight recorded from the game (`SDL_AUDIODRIVER=disk`), each layer then found in the recording by correlation | Base, Boss and Rage share one start time to 0.2 ms, each time one comes in and after the loop point. No gaps. |
| The title theme | 106 s on the title, recorded the same way | Plays, and loops at 96 s without a gap. |
| Clipping | 45 s bot fight, full mix recorded | Peaks at -0.7 dB. Before the limiter: +2.4 dB, over full scale in 0.6% of 10 ms slices. |
| Frame rate | the same fight, 1920 x 1080, cap 120 | 5,161 frames, none over 50 ms; memory did not grow. |
| Credits | captured and looked at | The longer list fits above BACK. The choir's CC BY credit is on it. |

Three faults that recording and capturing the running game showed; the sound files alone could not:

1. **The Boss and Rage layers were out of step with the rest**, and had been since the layered music was
   first added. Unreal stops a loop that is faded out and starts it from the top when it comes back.
   Nobody noticed: the old layers were 21 s of similar bars. The music now plays while silent.
2. **The mix clipped** when shots, a Boss and the music peaked together. There is now a limiter on the
   output. It took three tries: `SetSettings()` before attaching is undone by the engine, and with any
   attack time Unreal's limiter follows an average and lets peaks past by several dB. With none, and
   4 ms of look-ahead, it holds.
3. The Credits list had grown into the BACK button.

Not verified: nobody has listened to this music. The checks say it is in tune, in time and in step, not
that it is good; that is for Markus's ears. The choir and some tremolo notes waver by up to 0.4 of a
semitone, as recorded singers and strings do. Only one computer has run it.

Release: `GunParry-0.14.0-linux-x86_64` from `b785f83`, folder
`release/b785f83174-20261222-161546/`, archive SHA-256
`d2e087610ee410cbbedc0dbef60830ece648d818e73735da00cf1d0282a8bc08` (117 MB). Smoke test of the
release itself (Shipping, 1920 x 1080, cap 120): a 40 s bot fight, exit 0, 4,560 frames, slowest
8.35 ms, memory 1,461 MB and steady; its recorded sound peaks at -0.7 dB, with the Boss and Rage
layers in step. The title theme plays, and the Credits page fits. GPU median 4.72 ms, p99 5.44 ms.
That median is higher than the 3.50 ms noted for 0.13.0, but the 0.13.0 release run right beside it
also gave 4.72 ms: the card was running at a lower clock, and the drawing did not change.

## Playtest notes and per-run counts (2026-12-23, branch `playtest-summary`, not released)

Tested code: `8c20b4aeef`, editor build. Everything in play below was done by a bot or by scripted menu
steps. **No person has played this build or used the notes.**

| Check | How | Result |
|---|---|---|
| Rules | `Tests/Core/run.sh` | 400 checks, 0 failed (336 before). New: one summary per run, switching off, retries and restarted clocks, low spells, equal time stamps, kills by nobody, runs ending between samples or before one. |
| Engine tests | `Tools/ue.sh run_tests` | 10 of 10. New: off by default and for old settings files; entries are added; a blocked folder, a cut-off line and a file that cannot be read are survived without touching earlier entries. |
| Off | idle bot, 2 deaths | No folder and no files. |
| Each ending | scripted menus | Died, restarted, quit to the title and closed the game each wrote one entry. The gap after the last sample was 0 to 6.1 ms (measured in these runs, not a proven limit). |
| Off midway | scripted menus: turned off while paused, then died | Nothing written. |
| Against the game's own counters | play bot, 60 s from wave 9, 3 runs | Agree: 32 kills, 23 hits, 9 parry kills. |
| Per-run counts (`9474ddd`) | same run | Lifetime kills rose by 28, the kills of the two finished runs. |

**Fixed:** the pause and results screens, and the lifetime totals, counted every earlier run since launch
again. Totals saved before this are too high and were not corrected.

Not settled: whether play is the same with the notes on. Two bot runs with them off already differ from each
other, even with a fixed time step, so comparing runs shows nothing. By reading, the notes only read the game's
state. Moving about is covered by the core tests only, because the bot never moves.

## 0.15.0: the Boss is a skill check (2026-12-24)

Markus's brief: the Boss must test mastery (parrying, positioning, movement, resources, timing), not be
a Shadow with more health, damage or aggression. It must stay fair and learnable.

All of this is from the editor build, 1280 x 720 offscreen, cap 120, unless noted. The bots aim perfectly
and never tire: they show that the rules work, not how hard or how fair the fight feels.

| Check | How | Result |
|---|---|---|
| Rules | `Tests/Core/run.sh` | 371 checks, 0 failed. New: the attack list, linked attacks, the guard. |
| Engine tests | `Tools/ue.sh run_tests` | 10 of 10 pass. New: every Shadow clip and sound exists, and the lunge, held shot and sweep warnings last as long as their wind-ups. |
| It rewards playing well | wave 5, three bots | One that answers each move properly: Boss dead in 12.0 s. One that misses every third parry: 12.9 s, 7 hits taken. One that sprays and presses Defend at nothing: **died to the Boss in all three runs**; at the old 800 health it won in 10 s. The first two are close together: both aim perfectly, so this separates careless play from sound play, not good from great. |
| Each move | the Boss limited to one attack | Lunge: 4 of 4 parried, starts from 447 cm or nearer. Held shot: 8 thrown, 8 parried. Sweep: 5 thrown. |
| Every fight asks for a bounce | logs of three fights | The second half opened with the sweep each time. Before that was added, a wave 10 Boss died without using it. |
| Linked attacks | a bot that does not parry, links on | Each sweep led into a shot 1.2 s later (0.3 s, then its wind-up). Parried lunges never led on. |
| The same Boss after a retry | the same bot, wave 5, three fights in a row | The same attacks in the same order each time. 5 waves from wave 1 replayed, 0 differ. |
| Motion | the motion check in every fight | 0 pops in the last run of each. Two were reported on the way: one frozen reload starting again after a hit-stop, one retry. Both are meant, and are now marked so. |
| Frame rate | wave 10, 1920 x 1080, 45 s, with sound | 5,161 frames, none over 50 ms. |
| Clipping | the same fight, recorded | Peaks at -0.7 dB; no sample at full scale. |
| Looks | captures of each wind-up, the sweep's slugs, the guard, the results page | Each wind-up has its own outline. The Boss bar turns white in the guard. The lesson line fits. |

Fault found on the way: the twin shot's warning, meant to be two knocks, had only ever played one. The
second was cut off when the sound was generated. Fixed.

**Needs a person** (`Docs/Playtest.md`): whether the held shot is fair or cheap, whether the guard makes
you wait or only slows the fight, whether players think of bouncing, whether the warnings can be told
apart by ear, and whether 1,300 health is right. No bot can answer these. Rage still ends the fight
quickly: the Hand Cannon goes through the guard by design.

Release: `GunParry-0.15.0-linux-x86_64` from `945a146`, folder `release/945a146ef0-20261224-021359/`,
archive SHA-256 `ba7025eeb8d4f05e6bc53d3e382c9a66671317cf0ae0961cbcf9ed43a7eaa346` (118 MB). Smoke test
of the release itself (Shipping, 1920 x 1080, cap 120, wave 5): a 40 s bot fight that beat the Boss and
reached wave 7, exit 0, 4,560 frames, slowest 8.35 ms, GPU median 4.57 ms, p99 5.38 ms, memory 1,398 MB
and steady, 0 pops, recorded sound peaks at -0.7 dB. Only one computer has run it.

## 0.15.1: real shots, a real parry (2026-12-24)

Markus, after playing 0.15.0: "I hate how they shoot ball and think the bullets should look different" and
"the parry hand looks broken when parrying". Both were filmed frame by frame in the running game first.

| Check | How | Result |
|---|---|---|
| The broken hand | a parry filmed before and after; the fist rendered from four sides | Three faults: the thumb folded outward; every finger joint took the full angle, so four fingertips came out through the back of the hand (on the gun hand and on every Shadow too); the arm lay flat and foreshortened into a bent stump. All fixed. |
| A second ball | the same film | The parry ring's first frame was a solid disc, and the hit-stop holds that frame. Redrawn as a jagged clash. |
| The shots from the front | filmed in play: needle, drill, fins | Each is known by its outline. The first needle showed about a quarter of the ball's area and was hard to see from afar; it was broadened. |
| Fairness | the shot's code | The hit is still the same sphere on the same path at the same speed. The nose is where the ball's front was (checked on import: x = 50). |
| Rules, engine tests | `Tests/Core/run.sh`, `Tools/ue.sh run_tests` | 371 checks, 0 failed; 10 of 10 pass, now including the three shot meshes and their slots. |
| Motion | five bot fights, one in Rage | 0 pops for hands and Shadows. |
| Replay | 4 waves from wave 1 after a retry | 0 differ. |
| Frame rate | wave 5, 1920 x 1080, 28 s | 3,121 frames, none over 50 ms. |

**Needs a person:** whether the shots look right, whether their timing still reads, whether the raised fist
ever covers something you need to see.

Release: `GunParry-0.15.1-linux-x86_64` from `2f27ad0`, folder `release/2f27ad06c4-20261224-040209/`,
archive SHA-256 `9ff10b367b679033005189c76165c32c16dff61a1d3e0f2391d64eb0cced97d0` (118 MB). Smoke test of
the release itself (Shipping, 1920 x 1080, cap 120, wave 5): a 30 s bot fight that beat the Boss and
reached wave 7, exit 0, 3,361 frames, none over 50 ms, memory 1,487 MB and steady, 0 pops. A film of the
release shows the new shots, the raised fist and the clash. Only one computer has run it.
Published on GitHub as a pre-release, `v0.15.1`, on 2026-12-24 at Markus's request. Before that, the archive
was unpacked in a new folder and started with an empty home folder: exit 0, the content note comes first.

## Playtest notes combined with 0.15.1 (2026-12-24, branch `playtest-notes`, not released)

The two pieces were made apart and had never run together. Editor build; every fight below is a bot's.

| Check | How | Result |
|---|---|---|
| Rules, engine tests | `Tests/Core/run.sh`, `Tools/ue.sh run_tests` | 435 checks, 0 failed; 11 of 11 pass. |
| Notes off | a Boss fight, 14 s | No folder, no files. |
| Notes on | three bot sessions, one with a Boss killed | Runs that died, restarted or closed the game each wrote one entry. Where compared, kills and hits add up to the game's own totals. |
| This run's counts | the results page of two runs in one session | 2 kills and 3 parries, then 2 and 2: the first run is not added to the second. |
| Settings page | captures at 1280 x 720 | The longer page fits; the switch turns on and off. |
| Replay, motion | 3 waves from wave 1 after retries; every fight | 0 differ; 0 pops; no frame over 50 ms. |

**Needs a person:** whether the notes say anything useful after a real run.

## 0.15.2: the first test build with playtest notes (2026-12-24)

The code of the section above, with the version and notes updated; how the game plays is unchanged from 0.15.1.
Release: `GunParry-0.15.2-linux-x86_64` from `c22bb1e`, folder `release/c22bb1e960-20261224-041620/`, archive
SHA-256 `12ae289f941ccef49a211aa48f3496b649195b9a1132fc91c5598785da0ac7c0` (118 MB). Smoke test of the
release itself, unpacked in a new folder with an empty home folder (Shipping, 1920 x 1080, cap 120, wave 5,
notes on): a 30 s bot fight that beat the Boss and reached wave 7, exit 0, 3,358 frames, none over 50 ms,
memory 1,528 MB and steady, 0 pops. The notes agree with the game's totals (9 kills, 0 hits). Published on
GitHub as the pre-release `v0.15.2`; the public download has the same checksum. Only one computer has run it.

## Lessons from other shooters (2026-12-25, branch `reference-lessons`, not released)

Editor build, 1600 x 900 unless noted; every fight is a bot's.

| Check | How | Result |
|---|---|---|
| Rules, engine tests | `Tests/Core/run.sh`, `Tools/ue.sh run_tests` | 446 checks, 0 failed; 13 of 13 pass. New: the trigger when empty, early in a reload, late in one and across a block; no warning is ever muffled. |
| Hit direction | 133 filmed frames of a bot taking hits | A hit from the right flared the right edge alone, with the arc on the right; one from ahead flared both and put the arc on top. |
| Out of ammunition | a capture as the trigger clicked | The words show under the crosshair, the counter reads 0 / 0. |
| Hands and walls | nose to a wall, before and after (`-GPNoseToWall=<yaw>`) | The fingertips reach 45 to 51 cm and the wall can be 40 cm away: the pointing finger was inside the stone. Now both hands stay clear. |
| Muffled by stone | 119 steps, shots and deaths, each compared with a trace against the solid walls | 116 agree. In the other 3 (deaths) a wall was in the way and the sound was not muffled. None was muffled in the open. |
| Music | the filter logged ten times a second | 3,200 Hz at low health; 496 Hz as Rage begins, open again about 2 s later. |
| Rage's view | the motion check, which now reports it | 95.0 to 103.8 degrees: 4 for Rage, 5 for a parry. |
| Motion | two fights, one with a Boss and Rage | 0 pops for hands and Shadows. |
| Replay | 4 waves after retries | 0 differ. |
| Frame rate | wave 5, 1920 x 1080, sound on, 28 s | 4,621 frames, slowest 6.12 ms at the 165 cap; GPU p99 5.23 ms. |

**Needs a person:** all of the sound (nobody has heard it), whether the arc helps or distracts, and whether the
wider view in Rage is comfortable.

## The hall in the Bleak (2026-12-26, branch `hall-of-the-round`, not released)

Editor build except the two package rows; every fight is a bot's. Every row is the final hall. Before and after: `Docs/Evidence/Hall/`. Pictures and logs: `evidence/hall-20261225/` on the storage drive.

| Check | How | Result |
|---|---|---|
| Closed and connected | `Tools/blender/make_undercroft.sh 64`, which ends in `check` | From 1,818 places, 472,680 directions: 0 see out of the hall; 0 pieces touch nothing. |
| Rules, engine tests | `Tools/ue.sh run_tests` | 446 checks, 0 failed; 13 of 13 pass. |
| Frame rate, 1920 x 1080 | wave 5, play bot, 24 s, cap 165 | 3,631 frames, slowest 6.07 ms; GPU median 4.32 ms, p99 5.80 ms. |
| Frame rate, 3440 x 1440 | the same, 16 s | median 8.70 ms (about 115 frames a second), p99 10.31 ms, slowest 12.22 ms. |
| Motion | the same fight | 0 pops for hands and Shadows. |
| Paths | the same fights | Shadows reached and fought the bot in both; collision and navigation are the old greybox, unchanged. |
| Five colors, test map | `check_colors.py` on `L_ColorProof` | 45 of 45 swatches, 0 off-palette pixels of 2,073,600. |
| Menus | captures of Extras, Credits and The Bleak; the title and Stats one build earlier | Read clearly; each looks at its corner of the new hall. |
| Shipping package | `package_linux Shipping` from `f485404`, 298 MB unpacked; two 28 s fights from wave 5, empty home folder, 1920 x 1080, cap 120 | Exit 0, both reached wave 7. Slowest frame 10.81 ms on the first launch, 8.34 ms on the second. Memory about 1,600 MB, against 1,528 MB in 0.15.2. |
| Replay | the package, 4 retries, 15 s apart | 10 waves compared, 0 differ. |

An earlier package run had one frame over 100 ms while it saved a screenshot; without one there were none.
Not a release: no archive was made, and only one computer has run it.

**Needs a person:** the mood, the brightness, whether a Shadow is ever lost against the stone, and The Bleak's text.

## Shadows that belong in the hall (2026-12-26, branch `shadow-skin`, not released)

Editor build except the package row; every fight is a bot's. Pictures: `Docs/Evidence/Shadows/`. Logs and more pictures: `evidence/shadows-20261226/` on the storage drive.

| Check | How | Result |
|---|---|---|
| Rules, engine tests | `Tools/ue.sh run_tests` | 446 checks, 0 failed; 14 of 14 pass. New: the skin, the floor's shade, the light's size and the bones the shade follows. |
| Signal colors, the hall's look | `check_colors.py --signals` on `L_ColorProof` with `-GPNatural` | Before: 4 of 9 wrong (crimson #FF6156, azure #72E9ED). After: 9 of 9 exact at brightness 50%, 100% and 150%. |
| Five colors, test map | `check_colors.py` on `L_ColorProof` | 45 of 45 swatches, 0 off-palette pixels. |
| Frame rate, 1920 x 1080 | wave 5, play bot, 26 s, cap 165; before the color fix | 3,961 frames, slowest 6.07 ms; GPU median 4.29 ms, p99 5.92 ms (4.32 and 5.80 without the skin). |
| Frame rate, 3440 x 1440 | the same, 20 s | median 8.54 ms (about 117 frames a second), p99 10.34 ms, slowest 11.84 ms. |
| Motion | the same fight | 0 pops for hands and Shadows. |
| Replay | wave 1, play bot, 3 retries, 15 s apart | 7 waves compared, 0 differ. |
| Shipping package | `package_linux Shipping` from `e96a242`, 299 MB unpacked; two fights from wave 5 (26 s and 20 s), empty home folder, 1920 x 1080, cap 120 | Exit 0, reached waves 7 and 6. 5,039 frames, none over 50 ms. Memory 1,576 to 1,678 MB at the end, 1,754 MB at most. |
| Replay | the package, 4 retries, 15 s apart | 10 waves compared, 0 differ; 7,082 frames, none over 50 ms. |
| The Shadow's head | `build_shadow.py`, from 4,000 sides | No fold or hole. The old one had a fold that showed as a white speck on every face. |

Not photographed: the Boss from close by (it wears the same body and skin) and Green Eyes from close by.

**Needs a person:** whether the Shadows are black enough and never lost in a dark corner, and whether the azure veins read as well in a fight as the blue arm did.

## Weight (2026-12-26, branch `weight`, not released)

Markus, after playing: the character felt like "a floating gun with no real weight". Editor build except the package
row; every fight is a bot's. Pictures: `Docs/Evidence/Weight/`. Logs: `evidence/weight-20261226/` on the storage drive.

| Check | How | Result |
|---|---|---|
| Rules, engine tests | `Tools/ue.sh run_tests` | 456 checks, 0 failed; 14 of 14 pass. New: the body's lean, sink and foot planting (`GPBody.h`), and that every arm clip and body mesh exists. |
| The clips | `build_shadow.py` | Every travelling clip plants its feet at exactly the speed the game moves at (650, 440, 600 and 950 cm/s), straying 0. |
| Clips as the game stores them | source against compressed, 58 clips, every frame, seven joints | Before: up to 1.09 cm off, in 1 cm steps. After: at most 0.01 cm. |
| Pops | `-GPMotion=`: wave 3 (25 s), the Boss's wave (25 s), the player's actions in Rage (18 s) and out of it (18 s) | 0 for hands and Shadows in all four. The free hand's shape changed after the first three. The first tries had 4 to 9, and led to the row above. |
| Sliding feet | the same | Red Eyes 13 to 14%, Green Eyes 21 to 26%, the Boss 32 to 53% (it travelled under 2 s). In a run 7 to 9%; setting off is still about 100% for its first 0.2 s. |
| Frame rate, 1920 x 1080 | wave 5, play bot, 24 s, cap 165 | 3,631 frames, slowest 6.08 ms; GPU median 4.36 ms, p99 5.67 ms (4.29 and 5.92 before). |
| Frame rate, 3440 x 1440 | the same, 20 s | median 8.74 ms (about 114 frames a second), p99 10.03 ms, slowest 12.03 ms. |
| Replay | play bot, 3 retries, 15 s apart | 7 waves compared, 0 differ. |
| Colors | `check_colors.py` on `L_ColorProof`, and `--signals` with `-GPNatural` | 45 of 45, 0 off-palette pixels; 9 of 9. |
| Sources | `get_mocap.py` into an empty folder | 6 files, 14.0 MB, every checksum matches. |
| Shipping package | `package_linux Shipping` from `f9bb269`, 300 MB unpacked; two fights (wave 5 for 26 s; two retries for 47 s), empty home folder, cap 120. The window came up at 888 x 500, not the 1920 x 1080 asked for, so its GPU time is not comparable | Exit 0 both times. 2,872 frames, median 8.33 ms, p99 8.47 ms, one over 50 ms (64 ms; a screenshot was saved in this run). Replay: 4 waves compared, 0 differ. |

**Needs a person:** whether it feels heavy or only slow; whether the view's lean and dip are comfortable; whether heads
that move more are still fair to aim at; whether the arms cover too much.

## Smoother animation (2026-12-26, branch `weight`, not released)

Markus: "polishing and improving all of the current animations so they look more realistic, smooth and natural".
Editor build except the package row; every fight is a bot's. Before is `53a5366`. The same fight each time: wave 3, play
bot, 24 s, cap 60. Picture: `Docs/Evidence/Motion/before_after.png`. Logs: `evidence/polish-20261226/` on the storage drive.

| Check | How | Before | After |
|---|---|---|---|
| Feet that slide while travelling | `-GPMotion=` | Red Eyes 13%, Green Eyes 23%, the Boss 32% of the body's movement | 5%, 1%, 0% |
| The same while setting off | the same | 82% | 4% |
| Feet that slide in every other move | the same | 106 cm a second | 14 cm a second. Part of this was the Boss gliding while it shot |
| How hard a Shadow's speed breaks when its clip changes | the same, new measure (`ChangeJolts`) | median 114 cm/s, 95th percentile 440 | 58 and 236 |
| The same for the hands | the same | 9 and 145 | 8 and 35 |
| Pops | wave 3, the Boss's wave, every direction, the player's actions in and out of Rage | 1 in wave 3; the others were not run | 0 in all five |
| Soles under the floor, clips | `review_clips.py` | up to 15.5 cm (a death), 12.2 cm (the Boss's lunge) | at most 1.3 cm (the Boss winding up its lunge; 6.8 before), all others 0.2 or less |
| Sharpest jolt of a running clip | the same | 41.6 m/s in one frame (a knee) | 8.8 m/s |

| Check | How | Result |
|---|---|---|
| Rules, engine tests | `Tools/ue.sh run_tests` | 471 checks, 0 failed; 14 of 14 pass. New: the blend's curves, the held feet, the jolt measure. |
| Frame rate, 1920 x 1080 | wave 5, play bot, 24 s, cap 165 | 3,631 frames, slowest 6.08 ms; GPU median 4.30 ms, p99 5.57 ms. |
| Frame rate, 3440 x 1440 | the same, 20 s | median 8.38 ms (about 119 frames a second), p99 10.01 ms, slowest 12.03 ms. |
| Replay | play bot, 3 retries, 12 s apart | 7 waves compared, 0 differ. |
| Colors | `check_colors.py` on `L_ColorProof`, and `--signals` with `-GPNatural` | 45 of 45, 0 off-palette pixels; 9 of 9. |
| Shipping package | `package_linux Shipping` from `d601218`, 300 MB unpacked; two offscreen fights at 1920 x 1080 (wave 5 for 26 s; two retries in 38 s), empty home folder, cap 120 | Exit 0 both times. 2,879 frames, median 8.33 ms, p99 8.47 ms, slowest 11.10 ms; no frame over 50 ms in either. Memory 1,638 and 1,708 MB at most. Replay: 4 waves compared, 0 differ. |

Frame rate, replay and colors were measured one commit before the package; only the Boss's lunge wind-up and the hidden
body's parry clip changed after. The Boss's fight was checked again for motion.

In the run that goes every way the Boss travelled for only 0.3 s and slid 43% of it; two footfalls are too few to judge.

**Needs a person:** whether it looks natural. The numbers say that nothing jumps, skates or sinks, not that it is good.

## 0.16.0: early test build (2026-12-26)

Everything above since 0.15.2, with the version and notes updated. Release: `GunParry-0.16.0-linux-x86_64` from
`2e9cc50`, folder `release/2e9cc503ff-20261226-232314/`, archive SHA-256
`34a38e8b1505083026087841484b523434b7062fa992b0247e82925c6333a4c3` (215 MB). 471 core checks and 14 engine tests pass.
Smoke test of the archive itself, unpacked in a new folder with an empty home folder (Shipping, offscreen, 1920 x 1080,
cap 120, wave 5): a 28 s bot fight that reached wave 7, exit 0, 3,085 frames, one over 100 ms (a screenshot was saved
in this run; the same game code without one had none), memory 1,722 MB at most. Published on GitHub as the pre-release
`v0.16.0`; the public download has the same checksum. Only one computer has run it.
