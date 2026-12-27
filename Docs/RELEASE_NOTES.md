# Gun & Parry: release notes

© 2026–2027 Cinqic. All rights reserved. Developed by Markus Gillyard.

This file ships beside every release package. `VERSION.txt` next to it names the exact commit, and
`SHA256SUMS` lists a checksum for every file. Full evidence is in `Docs/Validation.md` in the
repository.

## 0.16.0: a body, a hall and an early test build (2026-12-26)

### Weight

- **You have a body.** Look down and it is there: chest, hips and legs that run, sidestep, back away, jump and land
  with you, in step with your footsteps.
- **Your arms do everything on purpose.** Eighteen actions, each from the shoulder: ready, running, firing, the Hand
  Cannons, the empty click, reloading, guarding, parrying, being hit, leaping, falling, landing, turning on Rage, dying.
  They used to be a hand held in front of the camera.
- **The Finger Gun points.** You see the finger, not only the thumb, and the flash sits on its tip while the arm is
  thrown up.
- **Starting, stopping and landing take effort.** The body leans into a start, rocks back on a stop and sinks when it
  lands; the view follows a little (Camera Kick in Settings turns that off).
- **Every Shadow moves like a person.** Their runs, blows, stances, staggers and falls are made from recorded human
  performances. Red Eyes throw their whole body into a blow, a shot runs down a Green Eye to its feet, and the Boss
  has its own stance and its own shot. There are three ways to die instead of one.
- **Movements flow into each other.** A body or an arm carries its own momentum from one action into the next; before,
  two poses were mixed and everything passed through a half-way pose.
- **Feet stay where they come down,** in every action and not only when turning. A Shadow that is moved or turned
  steps after itself.
- **The blows were reworked.** A Red Eye's punch now leaves from the hip and is fastest as it lands. The Boss stands on
  braced legs to raise its arm or hold a shot. A stagger throws one arm up and the other back.
- **The dying fall properly.** Knees and hands come to rest on the floor instead of passing through it.
- **Fixed: the Boss no longer glides across the floor** while it shudders at half health, or while it shoots.
- **Shadows look at you** with their heads, breathe when they stand still, and no two sway together.
- **Every movement is smoother.** The engine had been storing the animation too coarsely, up to a centimetre off.
- Damage, health, speeds, the parry window and every warning's length are unchanged.

### The hall in the Bleak

- **The Undercroft is rebuilt.** Real stone, vaulted ceilings, fire, moonlight, carpets, banners, books and old
  furniture. Nothing floats and nothing is left open.
- **Something still runs beneath the stones.** Lines of light in the floor lead from the Court's pillar to every
  room.
- **The world has a name.** Extras has a new page, The Bleak: where the Shadow woke, and what this place is in the
  Wyseforge.
- The way you move, fight and find your way is unchanged; every wall and step is where it was.

### Shadows that belong in the hall

- **Shadows and your hands have skin:** wet black ink over sinew. Fire, moonlight and the glass now fall on them.
  They were flat black shapes with a pale edge.
- **They stand on the floor,** with a soft dark under each foot.
- **Azure burns inside your arm.** It breaks through the hand in thin veins when you parry, and through both in
  Shadow Rage. The arms used to turn plain blue.
- **Signal colours stay true.** In the new hall, eyes and shots had bleached to pink and parry marks to cyan.
  They are exact again at every brightness setting tested.
- Health, damage, speeds and timing are unchanged.

### Lessons from other shooters

- **You can see where a hit came from.** A crimson arc around the crosshair points at whoever hit you and turns
  with your view. The screen edge now flares on that side; it used to flare on both, whatever happened.
- **An empty gun says so.** Pulling the trigger with no ammunition at all clicks, twitches the hand and shows
  OUT OF AMMO. It used to do nothing.
- **A shot pressed in the last fifth of a second of a reload fires as the reload ends.** It used to be lost.
- **A shot waiting to fire is dropped when you Defend,** so letting go of a block never fires by surprise.
- **Walls muffle footsteps, enemy shots and deaths,** so you can hear that a Shadow is behind stone. Attack
  warnings are never muffled.
- **The music goes under water as Rage begins** and surfaces with the world. It stays duller while your health
  is low.
- **Your hands draw back from a wall** instead of going into it.
- **Rage opens the view by 4 degrees,** and quick shots kick a little harder one after another. Camera Kick off
  removes the first and the view's part of the second. Your aim never moves.
- Damage, speeds, the parry window and every Shadow are unchanged.

## 0.15.2: this run's counts, and playtest notes (2026-12-24)

- **Kills and parries on the pause and results screens are this run's.** They counted every run since the
  game was started, and so did the lifetime totals. Totals saved before this are too high and stay so.
- **Playtest Notes** (Settings, off unless you turn it on): a short summary of each run, saved on your
  computer only and never sent. The files are `notes.txt` and `runs.jsonl`, in the `Playtest` folder of
  the game's saved data. If you are testing the game, sending `notes.txt` with your own words helps.
- `Licenses/LICENSE.txt` names the music's real sources. It still listed a soundfont that is long gone.
- How the game plays is unchanged from 0.15.1.

## 0.15.1: real shots, a real parry (2026-12-24)

- **Shadows no longer shoot balls.** Every shot is still crimson, for danger, and each kind now has a
  shape of its own, made to be known from the front:
  - **Green Eyes** fire a slim three-pointed needle.
  - **The Boss** fires a heavy black and crimson drill that spins.
  - **The Boss's low sweep** is a row of fins cutting along the floor.
- Shots leave the fingertip with a burst. They used to appear at the chest.
- **The parry hand is fixed.** The forearm now stands up with a closed fist at the top. It used to lie flat
  across the view, bent at the wrist, with the thumb sticking out like a broken finger.
- **Fists and Finger Guns are whole:** fingertips no longer poke out through the back of the hand, on you or
  on any Shadow.
- **A parry lands with a jagged clash.** Until now the game froze on a plain blue ball.
- Speed, damage, reach and the parry window are unchanged. The nose of a shot is where the front of the
  ball was.

## 0.15.0: the Boss is a skill check (2026-12-24)

The Boss was a Shadow with more health and one attack in each half of its fight. Now every move it has
asks for something the game has already taught you, and there is an answer to all of them.

| The Boss... | It asks for | The answer |
|---|---|---|
| shoots, once or (in its second half) twice | timing | Defend just before the slug lands |
| **holds its shot** | patience | wait for the arm to snap out |
| **lunges** when you crowd it | distance | run back as it coils, or parry the blow |
| **sweeps low** (second half) | movement | bounce over the slugs, or parry |
| **raises its guard** when you keep shooting it between attacks | restraint | save your shots; it opens to attack, and a parry or a Hand Cannon shot knocks the guard down |

- **The second half opens with the sweep,** so every Boss fight asks for a bounce.
- **It notices you.** Press Defend at nothing and it holds its shots more often. Spray it and it guards.
- **Later Bosses ask harder questions.** From the second Boss of a run on, a lunge or a sweep leads
  straight into a shot. Parry the first half and the second never comes.
- **Health:** 1,300 for every Boss. It was 800, plus 100 for each earlier Boss; at 800 the fight was over
  before the Boss had shown its moves. Later Bosses no longer grow.
- **Each move looks and sounds different from its first moment,** with its own caption. The Boss's health
  bar turns white while it guards, and shots that die on the guard clack and give no hit marker.
- **The results page says what ended the run,** and what would have answered it.
- **Nothing is left to chance:** what the Boss does follows from the wave, the Boss and what you do. Play
  it the same way and it fights the same way.
- **Fixed: the twin shot's warning had only one knock.** The second was cut off when the sound was made.
- The Double Tap achievement counts twin shots only.
- The parry window, the damage of every older attack, and the Red and Green Eyes are unchanged.

## 0.14.0: new music (2026-12-22)

- **A new score, played by real instruments.** Recorded strings, horns, trombones, trumpets, timpani,
  harp, organ, bells and a choir replace the old synthetic ones.
- **The fight has a full piece of music:** 1 minute 44 seconds in ten parts, with a quiet stretch in the
  middle, before it comes round again. It used to repeat every 21 seconds.
- **A Boss brings the weight:** low brass, organ, men's voices, war drums and a gong. **Rage brings the
  fury:** the full choir, trumpets, bells and racing violins. Both still come in on the beat.
- **A new theme for the title:** a lone violin over a harp, then the choir. It is the fight's tune, slow.
- A run opens on the music's first stroke, where the old music faded in.
- **Fixed: the Boss and Rage music played out of step.** Each started from its beginning whenever it came
  in, over whatever bar the rest had reached. All the layers now share every bar.
- **Fixed: the loudest moments distorted.** When shots, a Boss and the music peaked together the sound
  could clip. The whole mix now stops just under full level.
- The Credits page fits its longer list.

## 0.13.0: the Undercroft in stone (2026-12-22)

- **The arena is a real place.** The grey blocks are gone: the Undercroft is now cut stone, drawn in
  ink, with vaults going up into the dark, a bell cracked through, tombs with stone sleepers, a
  candle shrine, a rose window, a broken statue and pools of ink. You walk, jump and hide exactly
  where you did before; only four columns in the Gallery are new to bump into.
- **The title is a live scene.** Your Shadow waits in the Lamp Court with two others behind it, and
  aims at you when you choose Play. Every other menu looks at its own corner of the Undercroft.
- **New menus.** Sharp type at every size, brush strokes for what is chosen, sliders, a line of help
  for each setting, and full mouse control (point, click, drag, right-click to go back) beside the
  keyboard and the pad. Ink wipes across between the title and a run.
- **New results page:** your score counts up, the run is told line by line, and a new best slams in
  green.
- **A HUD you can read anywhere:** health, ammunition, score and wave sit on strokes of ink, so pale
  stone never hides them. Each wave has a banner and a bell, points pop up as you earn them, and the
  health bar shows what a hit took.
- **The room has a sound:** a low draught under everything. Menus click and thud softly. The effects
  volume turns all of it down.
- **Fixed:** Shadows stayed standing in the arena after quitting to the title. The 12-second undo
  for a new display mode never ran out when it was opened from the pause menu.

## 0.12.0 (2026-12-22)

- **Shadows run properly.** They always face you, but until now their legs only knew how to run
  forward: one backing away looked like a moonwalk and one circling you slid sideways. Now they
  backpedal, sidestep and run, with their hips turned toward where they are going and their eyes
  still on you. Their feet stay where they land instead of skating.
- **Red Eyes hunch** from the spine, so their shoulders come down over their feet.
- **Every shot does something.** A dash of chalk flies from your fingertip to where the shot lands.
  A miss leaves a blot of ink on the wall for nine seconds, with a chip and a dry tick. The muzzle
  flash is on the fingertip (it was drawn below the hand).
- **Bars you can read:** the health, Rage, combo and Boss bars have a rim. Your health bar no longer
  disappears against a white floor.
- The title is centred.
- For development: the motion check (`-GPMotion=`) now also measures how far feet slide.

## 0.11.0 (2026-12-04)

- **Deaths:** the killing shot throws a Shadow back (further from the Hand Cannon, never through a
  wall). Its head snaps back and its hands spring open, then it buckles, collapses and melts into
  ink.
- **Shadow footsteps:** you hear Shadows running nearby, from where they are. The Boss's steps are
  heavier.
- **Smoother hands through hit-stop:** since 0.10.0 the hands leapt ahead when a parry or kill
  paused the world and stalled for a frame as it ended. Fixed.
- **Smoother Shadows:** the Boss's arm no longer snaps from overhead to forward when it fires, and
  fast clip changes no longer make a pose jump.
- The license (`Licenses/LICENSE.txt`) ships with the game: Gun & Parry is proprietary, all rights
  reserved.
- For development: a motion check (`-GPMotion=`, `-GPFrames=`) finds pops, single frames that jump.
  It found every fix above.

## 0.10.0: the feel pass (2026-12-01)

After Markus's first play: shooting should feel more satisfying, movement less robotic, the hands
less jerky.

- **Shooting:** each Finger Gun shot kicks the hand up and back and nudges the view, with a little
  random flick so no two shots look alike. The thumb drops like a hammer. The Hand Cannon kicks
  much harder. In Rage the two hands kick in turn.
- **Hits you can feel:** a hit marker on the crosshair (crimson and larger on a kill), a thwack on
  every hit, a deeper crunch on a kill, and a 35 ms pause when the Finger Gun kills. Shadows jolt
  back when shot.
- **Your hands:** they move on springs instead of snapping. They trail your look a little, lean
  into a strafe, bob with each step, sink when you land, rise to your face to reload and breathe
  when you stand still. The fingers are real now: the left hand closes into a fist to defend.
- **Your view:** a small step bob, a lean into strafes, a dip on landing, and the shot kick. The
  aim never moves; every shot still goes down the crosshair. Settings → Camera Kick turns all of
  it off.
- **Footsteps and landings** have sounds. The Finger Gun shot has a low punch under it.
- **The Shadows:** they blend between movements instead of cutting, turn toward you at a body's
  pace instead of snapping, and every clip was reworked. Hips lead and arms follow, strikes
  overshoot and settle, runs bob and sway, and the idle breathes and shifts its weight.
- Scores and rules are unchanged (ruleset 1).

## 0.9.2 (2026-12-01)

- **Button prompts:** Settings → Controls → Button prompts: Auto, PlayStation or Xbox. Auto
  follows the controller plugged in, so a DualShock shows CROSS, SQUARE, R1, R2, OPTIONS and so on.
  Every prompt follows the choice, including Rage Ready, the opening's skip hint, the results
  screen and the rebinding note.

## 0.9.1 (2026-12-01)

- The opening and the title now show Markus's drawn stills and logo once they are imported
  (`SourceArt/Opening`, `SourceArt/UI`, `Tools/editor/import_art.py`). Until then, the placeholders
  stay.
- `Docs/Playtest.md` lists what to try by hand.
- Otherwise the same as 0.9.0.

## 0.9.0: Linux build of a small learning project (2026-12-01)

A free, first-person score-attack shooter, made as a learning project. Linux only; there is no
Windows or Steam release. Parry everything, counter with the Hand Cannon and chase
the high score through endless waves.

### In this build

- **First person only.** Third person is set aside as a possible future feature.
- **The loop:**
  - Finger Gun, Defend (tap to parry, hold to block), counters and bounce.
  - Red Eyes, Green Eyes and the Boss.
  - Shadow Rage up to 5x.
  - Combo, endless waves, and one-press retry.
- **Onboarding** on the first run, replayable from Extras.
- **The opening** with its content note, skippable and replayable from Extras. It uses placeholder
  text cards until the drawn stills exist.
- **Title screen:** Play, Records (the bests on this computer), Settings, Extras (Opening,
  Onboarding, Stats and achievements, Credits), Quit.
- **Ten achievements**, saved on this computer. The game is offline only.
- **Settings:**
  - Remappable controls, with a bumper-jumper preset.
  - Aim assist for sticks.
  - Display: window mode, resolution, VSync, frame cap, LOW to EPIC presets, render scale and
    brightness.
  - Accessibility: reduced flashes, patterned eyes, high-contrast crosshair, captions, mono, HUD
    scale, wide parry and 80% speed. Assisted runs keep a separate best.
- **Pauses** when the window loses focus or the controller in use disconnects.
- **Saves:** written atomically with a backup. A damaged file falls back to the backup, and a file
  from a newer version is set aside rather than overwritten.

### Verified on this build's code (Linux, RTX 2060, Shipping)

- **Tests:** core rules 243/243 and engine tests 8/8.
- **Colors:** every pixel of the color proof is one of the five colors or a grey between ink and
  chalk (45/45 swatches).
- **Wave-20 Rage stress at 1080p and 3440 x 1440:**
  - 99% of frames at the 6.06 ms cap and 0 stalls over 50 ms.
  - GPU p99 3.0 ms and 5.6 ms.
  - About 1.3 GB system memory and under 1.2 GB on the GPU.
- **Soak and start-and-quit loop:** results are in `Docs/Validation.md` under "Release-candidate
  checks".
- **Wave stall fixed:** two Shadows spawned on one pool used to freeze a wave.
- **Pad disconnect:** pauses, checked with a virtual Xbox 360 pad in a real window.
- **Package size:** 191 MB on disk.

### Not verified

- **Real controllers:** not tried with a person's hands. That covers a DualShock 4, an Xbox pad,
  rumble and prompt switching.
- **By hand:** no key was rebound by hand. Window-mode changes and the 12 s undo were not tried by
  hand. VSync was not checked on a real display.
- **Other hardware:** nothing below an RTX 2060. The minimum specification is not published until
  it is tested.
- **Playtesting:** no outside players have tried this build, and balance has not been tuned from
  playtests.
- **Art:** the opening stills and the hand-drawn title logo are not made yet.
