# Playtest checklist

For Markus, at your own pace. These are the things the machine checks can't cover. Play the release
build in `release/<newest>/GunParry-<version>-linux-x86_64/` (run `GunParry.sh`), not the editor, so
what you feel is what the build does. Points marked *next version* are not in 0.15.2 yet: run
`Tools/ue.sh run_game` for those. Write down whatever you notice, even "felt off" with no
reason. That is useful on its own.

**Optional: let the game take notes.** (Needs 0.15.2 or newer.) Settings → Playtest Notes, off
unless you turn it on. From the next run, each run adds a short entry to `Playtest/notes.txt` (for
reading) and `Playtest/runs.jsonl` (for comparing) in the game's profile folder. Nothing is sent
anywhere. It counts kills by finishing blow, hits, movement, and what died first when you ran low on
health or ammunition. It cannot tell what you meant to do, so your own words still matter more.
Turning it off throws away the run in progress; entries already written stay until you delete them.

## 1. A first run, as a new player would see it

The bot's old records were moved aside, so your profile starts empty and this really is a first
launch.

- [ ] The content note appears. Try both choices: play the opening, then skip it.
- [ ] The onboarding: is each prompt clear? Did you know when to parry?
- [ ] The first waves: can you tell a block from a parry by feel? (This was the M1 go/no-go gate.)
- [ ] Do you want another attempt after dying? Retry should take one press.

## 2. Feel and balance (the part only you can judge)

0.10.0 is the feel pass from your first play. Tell me what is too much, too little or still off:

- [ ] **Shooting:** does the Finger Gun feel satisfying now (the kick, the hammer thumb, the hit
  marker, the hit and kill sounds)? Is the 35 ms pause on a kill nice or annoying?
- [ ] **Your hands:** smooth, or floaty? Too much sway when you turn fast? Too much bob?
- [ ] **Your view:** the step bob, strafe lean and landing dip. Any hint of motion sickness? (Camera
  Kick off removes all of it.)
- [ ] **Deaths and footsteps (0.11.0):** does the death read as the shot's force? Can you hear
  where Shadows are coming from? Are the steps too loud or too busy?
- [ ] **Running (0.12.0):** watch a Green Eye back away and one circle you. Do the legs look right?
  Do the feet feel planted?
- [ ] **Misses (0.12.0):** shoot a wall. Are the dash, the ink blot and the tick good, or too much?
- [ ] **Weight (next version):** run, stop dead, strafe, jump and land. Do you feel like a body now, or still a floating
  gun? Heavy, or only slow? Any motion sickness?
- [ ] **Your arms and body (next version):** fire, reload, guard, parry, use Rage, look down while running. Does any
  action look wrong or cover too much of the screen?
- [ ] **The Shadows' moves (next version):** watch a Red Eye punch, a Green Eye shoot, the Boss do each attack, and all
  three die. Their heads move more now: are they still fair to hit?
- [ ] **Smoothness (next version):** watch the moments between two moves: a Shadow stopping to punch, reeling from a
  parry, setting off again; your own hand going from a shot to a guard. Does anything still snap, float or skate?
  Is a head that turns to you alive, or unsettling in the wrong way?
- [ ] **The rebuilt hall (next version):** does it feel old, mysterious and all one place? Too bright, too dark, too
  busy? Do you ever lose a Shadow, a shot or an eye against it, or bump into something you could not see? Do the
  floor lines help you find your way? Do the four Gallery columns get in the way?
- [ ] **The Shadows' skin (next version):** do they belong in the hall now? Still black enough? Do you ever lose one
  in a dark corner? Do your own hands look right up close?
- [ ] **Veins of azure (next version):** parry, then use Rage. Better than the blue arms, or too much?
- [ ] **The Bleak (Extras, next version):** is the page true to the Wyseforge, and in the right voice?
- [ ] **Menus (0.13.0):** try them with the mouse, then the pad. Is the ink wipe into a run quick
  enough? Is anything hard to read?
- [ ] **HUD (0.13.0):** are the ink strokes, the point pop-ups and the wave banner useful, or too much?
- [ ] **New sounds (0.13.0):** the draught in the room, the wave bell, the menu clicks. Louder,
  quieter, gone?
- [ ] **The Shadows:** still robotic anywhere? Name the move (running, the lunge, getting shot,
  dying) and I will rework that clip.
- [ ] **Parry window:** too tight, too loose, or right? (`DA_Tuning`: `ParryWindow`.)
- [ ] **Wind-ups:** can you read every Red Eye lunge and Green Eye shot in time, including off
  screen (the threat markers)?
- [ ] **Difficulty:** where do runs usually end? The parry bot dies around waves 6 to 15. A wave
  where you die every time with no chance to react is worth noting.
- [ ] **The Boss (0.15.0):** only a person can judge these.
  - After a few tries, do you lose because of something you did, and know what?
  - **Held shot:** does it fool you once and then feel readable, or just feel cheap?
  - **Lunge:** walk right up to it. Can you see it coming? Is backing off or parrying fair?
  - **Low sweep:** do you think of bouncing by yourself?
  - **Guard:** does it make you stop and wait for an opening, or only slow the fight down?
  - **Second Boss (wave 10):** are the linked attacks a fair step up?
  - Can you tell the warnings apart by ear?
  - Is 1,300 health too long? Does Rage still end the fight too easily?
- [ ] **Shots and parry (0.15.1):** do the new shots look right, and can you still judge when to parry them?
  Does the raised fist feel like a block? Does it ever cover something you need to see?
- [ ] **Lessons from other shooters (next version):**
  - When you are hit, does the crimson arc tell you where to look? Is it in the way?
  - Is the empty click clear, and quiet enough?
  - Can you hear that a Shadow is behind a wall, and does it help?
  - Is the duller music at low health useful, or just dull? Does the plunge as Rage begins feel good?
  - Is the wider view in Rage exciting, or does it bother your aim or your stomach?
  - Walk up to a wall: do the hands draw back smoothly?
- [ ] **Rage:** does it feel strong? Is 5x reachable?
- [ ] **Bounce:** is the jump fun on the 500th time?
- [ ] **Music (0.14.0):** all new, and no one has heard it yet. Does it fit the fight? Too busy under
  the shooting, or too loud? Does a Boss sound heavier and Rage wilder? Is the title theme right?
  Which part do you like least? To change it yourself, open `SourceArt/Audio/Music/GunParry-Fight.mmp`
  or `GunParry-Menu.mmp` in LMMS.
- [ ] **Sounds:** too loud, too quiet, annoying?

Most of these are numbers in `Content/GunParry/Data/DA_Tuning` (Appendix A). Tell Claude what felt
wrong and it can suggest a change, or open the asset in the editor and try values yourself.

## 3. Your DualShock 4 (Bluetooth)

- [ ] Every menu works with the pad alone, title to settings to a run and back.
- [ ] Prompts show pad buttons after you touch the pad, and keyboard keys after you touch the
  keyboard. With your DualShock, Settings → Controls → Button prompts should read AUTO
  (PLAYSTATION) and the prompts should say CROSS, R2 and so on. PLAYSTATION or XBOX fixes the
  choice.
- [ ] Rumble: a short, sharp pulse on a parry and a heavier one on a block. Is it too much or too
  little?
- [ ] Aim assist (stick only): helpful, too sticky, or not noticeable?
- [ ] Turn the pad off mid-run: the game should pause.
- [ ] Rebind a button in Settings → Controls, then restart the game: the binding should still be
  there.

## 4. The display options, by hand

- [ ] Settings → Display: switch window mode and resolution, and let the 12 s undo run out once.
- [ ] VSync on: does motion look smooth on your 165 Hz screen?

## 5. Afterwards

- [ ] Extras → Stats: the achievements you earned are listed.
- [ ] Records: your best score is there.

When you are happy with a build, that is the approval: say so, and Claude records it in
`Docs/Validation.md`.

## Art, whenever you feel like it

The six opening stills and the logo: see `SourceArt/Opening/README.md` and `SourceArt/UI/README.md`.
Until they exist, the game shows its placeholders.
