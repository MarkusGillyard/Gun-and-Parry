# Possible future features

Ideas kept on purpose but not planned for 1.0. None of them is a priority. Markus Gillyard decides
whether any of them comes back.

## Third person

Removed on 2026-11-30 so the game can focus on first person (see `Docs/DECISIONS.md`).

**What it was:**
- An over-the-shoulder camera 2.4 m behind the player on a spring arm, with wall collision and no
  lag.
- A swappable shoulder.
- Switching with V or the right stick click, and a VIEW setting.
- The player's own Shadow body, drawn and animated.
- Aiming identical in both views: the camera's ray found the aim point, and a trace from the chest
  decided the hit.

**Where to find it:** commit `496a275` on `full-game`, in the private archive, is the last one with third person. The pieces
are in:
- `Source/GunParry/Player/GPCharacter.cpp`: `SetView`, `OnSwitchView`, `OnSwapShoulder`, and the
  camera setup in the constructor.
- `GPBindings.h`: the `SwitchView` and `Shoulder` actions.
- `GPProfile`: `thirdPerson` and `leftShoulder`.
- `GPTuning`: `ThirdPersonDistance`.

**What stayed:** the player's body is still there and still plays its clips. It is never drawn,
but it casts the player's shadow, so a third-person camera would only need to show it again.

**Before bringing it back:**
- Section 22's parity check: recorded inputs must give identical results in both views, and
  blocked shots must hit cover in both.
- Fresh-player playtests of the view.
- Muzzle and parry-ring effect sizes for the outside view.
