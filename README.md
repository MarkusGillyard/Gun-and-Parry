# Gun & Parry

A small, free first-person score-attack shooter in Unreal Engine 5.8.4, made for Linux as a learning
project, set in the Wyseforge. You are a Shadow with azure eyes and finger guns, in a hall where the dead stop to
fight; defending is the strongest way to attack.

![Two Shadows with crimson eyes close in on the player's raised hands in a torchlit hall](Docs/Evidence/Hall/fight.jpg)

| The Court | The Gallery |
|---|---|
| ![A vaulted hall around a pillar of glowing glass](Docs/Evidence/Hall/court.jpg) | ![A stone tomb, a carpet and a fireplace under a vaulted ceiling](Docs/Evidence/Hall/gallery.jpg) |

The pictures show the next version. The download below still has the earlier black and white hall
([before and after](Docs/Evidence/Hall/before_after.jpg)).

**[Download the early test build, 0.15.2](https://github.com/MarkusGillyard/Gun-and-Parry/releases/tag/v0.15.2)**
for 64-bit Linux: unpack it and run `./GunParry.sh`. The opening implies a suicide (not shown) and shows
smoking; you can skip it.

**The latest release is 0.15.2** (2026-12-24); `main` is ahead of it. What is new in both is in
[Docs/RELEASE_NOTES.md](Docs/RELEASE_NOTES.md); what still needs a person to judge is in
[Docs/Playtest.md](Docs/Playtest.md).

Developed by Markus Gillyard. Published by Cinqic.

© 2026–2027 Cinqic. All rights reserved.

Proprietary: all rights reserved, no license granted. The source is public to read, not to reuse,
copy or redistribute. See [LICENSE](LICENSE); third-party parts keep their own licenses
([Docs/LICENSES.md](Docs/LICENSES.md)).

## Who does what

- **Markus Gillyard** decides, tunes, playtests every milestone, merges and releases. He has final
  authority on every decision.
- **Claude** writes the code, data, scripts and shaders, builds, tests and documents, on a branch
  with a draft pull request. Claude never merges.
- **GPT** reviews every pull request and its evidence independently.

The design sources, the Outline (Markus) and the First Direction (approved 2026-11-29), are private
and not in the public repository; "section N" in the code and docs refers to the First Direction.
Decisions are logged in [Docs/DECISIONS.md](Docs/DECISIONS.md), third-party
licenses in [Docs/LICENSES.md](Docs/LICENSES.md), and what has and has not been verified in
[Docs/Validation.md](Docs/Validation.md).

## Layout

| Path | What |
|---|---|
| `Source/GunParry/GPCore/` | Pure C++ rules and data (no engine headers): palette, Appendix A defaults, scoring, wave table. Tested by `Tests/Core`. |
| `Source/GunParry/` | The game module: one folder per area (Player, Combat, Shadows, Director, Run, Data, Save, UI, Look, Debug, Tests). |
| `Data/` | Text data: `Waves.csv` (the wave table) and `Palette.json` (the five colors). |
| `Tools/editor/` | Editor Python that builds the binary assets from text, and the HLSL of the hall's surfaces, the tone map and the five-color pass. |
| `Tools/blender/`, `Tools/art/`, `Tools/audio/` | Scripts that make the Undercroft, the models and clips, the effects and menu art, and the sounds and music. |
| `Tools/ue.sh` | Engine commands on FLOWBOX (Linux). `Tools/ue.ps1` is a Windows twin, kept but not used. |
| `Tools/make_release.sh` | Wraps a package with `VERSION.txt` and `SHA256SUMS`. |
| `Tools/proof/` | The five-color pixel check (`check_colors.py`) and a virtual Xbox 360 pad through uinput (`virtual_pad.py`; needs a real window, as offscreen runs see no controllers). |
| `Content/GunParry/` | Binary assets (Git LFS). Rebuilt by the scripts in `Tools/editor/`, except `DA_Tuning`, which Markus tunes by hand. |
| `SourceArt/` | What those assets are imported from: sounds, music projects, fonts and drawn art. |
| `Docs/` | Decisions, release notes, checks and their evidence, the playtest checklist and licenses. |

## Playing

`Tools/ue.sh run_game` (or `GunParry.sh` in a package). First launch shows the content note and the
opening; then the title: Play, Records, Settings, Extras (opening, The Bleak, onboarding, stats
and achievements, credits), Quit. Records and achievements stay on this computer; the game is offline only.

| | Keyboard & mouse | Controller |
|---|---|---|
| Move / look | WASD / mouse | left / right stick |
| Fire (Finger Gun) | left mouse | right trigger |
| Defend: tap to parry, hold to block | right mouse | left trigger or left bumper |
| Bounce | Space | A / Cross |
| Reload | R | X / Square |
| Shadow Rage | Q | right bumper |
| Pause | Esc | Start / Options |
| Retry | fire on the results screen, or hold Backspace 1 s | same, or hold View 1 s |

## Everyday commands (FLOWBOX)

```bash
Tools/ue.sh build_editor
Tools/ue.sh run_tests
Tools/ue.sh editor
Tools/ue.sh run_game
Tools/ue.sh editor_py Tools/editor/import_waves.py
Tools/ue.sh editor_py Tools/editor/build_game.py                 # sounds, Shadow material, the Undercroft's layout
python3 -I Tools/art/get_cc0.py                                  # the hall's CC0 surfaces and models, once
Tools/blender/make_undercroft.sh 64                              # shape, light and check the hall (2 min), then lay it:
Tools/ue.sh editor_py Tools/editor/build_undercroft.py textures materials meshes level
Tools/ue.sh editor_py Tools/editor/build_skin.py                 # the hall's light on the Shadows, their skin, their shade
python3 -I Tools/art/get_mocap.py                                # the performances behind the clips, once
Tools/blender/run_blender.sh Tools/blender/build_shadow.py       # the Shadow and its clips, then:
Tools/ue.sh editor_py Tools/editor/import_shadow.py
Tools/blender/run_blender.sh Tools/blender/build_shots.py        # the Shadows' shots, then:
Tools/ue.sh editor_py Tools/editor/import_shots.py
python3 -I Tools/art/make_flipbooks.py && Tools/ue.sh editor_py Tools/editor/build_effects.py
Tools/ue.sh package_linux Shipping && Tools/make_release.sh Shipping
```

The music is written in `Tools/audio/score.py` and played by LMMS with recorded instruments:

```bash
python3 -I Tools/audio/get_orchestra.py                      # once: the recordings, 2 GB, to Cinqic Storage
Tools/audio/numpy_python.sh Tools/audio/build_orchestra.py   # once: the instruments LMMS plays
Tools/audio/numpy_python.sh Tools/audio/make_music.py        # one minute: LMMS projects and the four loops
Tools/audio/numpy_python.sh Tools/audio/check_music.py       # beat, tuning, chords, loop seams
Tools/ue.sh editor_py Tools/editor/import_audio.py S_Music_Base S_Music_Boss S_Music_Rage S_Music_Menu
```

Heavy jobs (builds, shader compiles, cooks, packaging, game runs) refuse to start while a language
model server or training job is running: one heavy job at a time on FLOWBOX. The derived-data
cache, staging and packages go to `/media/cinqic/Cinqic Storage/GunParry/`; intermediates stay in
the repository folder on the SSD (Markus's choice, 2026-11-29).

Automation switches for evidence runs (all start with `-GP`): `Bot=play|parry|block|idle|crowd|duel|average|masher`,
`BossAttack=lunge|held|sweep`, `BossLinks`, `ShotOnBoss=<move>`, `NoRetry`, `NoDebugOverlay`,
`Frames=<folder>` with `FramesAt=` and `FramesCount=` (a film, frame by frame),
`AutoStart`, `QuitAfter=<s>`, `Report=<file>`, `FrameStats=<csv>`, `Shot=<png>`, `ShotUI`,
`Screen=<name>`, `MaxFPS=<n>`, `Quality=0-3`, `Brightness=`, `RenderScale=`, `RetryEvery=<s>`,
`Retries=<n>`, `StartWave=<n>`, `RageAlways`, `HideHands`, `Motion=<file>`, `EveryWay`, `NoseToWall=<yaw>`,
`ShotDelay=<s>`, `ShotOnWindUp`, `ShotOnHurt`, `ShotOnDry`, `Timeout=<s>`, `EffectsDemo`, `DebugOverlay`,
`FiveColor` (the old black and white look), `Natural` (the hall's look on the test maps), `RawTonemap`, `NoOutline`,
`Views=<file>` (a capture from each listed camera) and `Menu=<steps>` (drives the menus and the mouse;
see `GPAutomation.h`). `GP_SOUND=1 SDL_AUDIODRIVER=disk SDL_AUDIO_DISK_OUTPUT_FILE=<raw>` records the
game's own sound output. Bot and `Menu` runs keep their own
profile (`Saved/ProfileBot`). Offscreen runs need `-windowed -ForceRes` for a true resolution.

After changing `Data/Waves.csv`, re-import it with `import_waves.py`; the automation test
`GunParry.Data.WaveTableMatchesWavesCsv` fails until the two match.

There is no Windows or Steam release (Markus, 2026-12-01). `Docs/CINQTOP-Setup.md` and
`Tools/ue.ps1` are kept in case that ever changes.

Maps are locked through Git LFS (`*.umap` is lockable): `git lfs lock Content/GunParry/Maps/<map>.umap`
before editing one, `git lfs unlock` after.
