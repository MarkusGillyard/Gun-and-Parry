"""Every action of the Shadow's body, cut from recorded human performances. Copyright 2026-2027 Cinqic. All rights reserved.

Markus, 2026-12-26: "I want you to make clean animations for everything each shadow does so the animations feel
realistic with legitimate weight." Until then every pose was written by hand. Now the body is a person's:
shadow_mocap.py puts a performance on our skeleton, and each clip below says which moments of which take it
uses and when each falls in the clip, so that a strike still lands on the very frame it always has. Where a
warning has to read across the hall, the pose is pushed further (`over`): a deeper coil, an arm held out.

The takes: Male1_* and Male2_* are ACCAD's (CC BY 3.0), names in numbers are CMU's, the rest are 100STYLE's
(CC BY 4.0). Docs/LICENSES.md has the credits; Tools/art/get_mocap.py fetches them.
"""
import math

from mathutils import Quaternion, Vector

import shadow_anim as A
from shadow_anim import GAITS, back, ease, hit, ring, wave
from shadow_mocap import Act, Cycle, Loop, Parts, Then, arm, look, smooth, take, torso, way

AHEAD = way(1.0)


def between(s, a, b):
    """0 before a, 1 after b, easing between (seconds)."""
    return ease((s - a) / (b - a))


def shape(first, last=None, a=0.0, b=0.1):
    """A hand going from one shape to another between a and b seconds; alive if it is one shape."""
    def pose(p, side, s):
        if last is None:
            return A.fingers_alive(p, side, first, s, cycles=1)
        x = between(s, a, b)
        p.hand(side, first, 1 - x).hand(side, last, x)
    return pose


def gun_up(p, d, s, side="r", weight=1.0, up=0.0, bend=0.06):
    """The Finger Gun on target: the arm nearly straight at the shoulder's height, whatever the body does."""
    out = -1 if side == "r" else 1
    arm(p, d, side, way(1, 0.03 * out, up - bend), way(1, -0.05 * out, up + bend), weight)


# ---- Travelling: the left foot lands a quarter of the way through, the right at three quarters ----

def stride(kind, take_, start, end, angle, aim=False, **more):
    g = GAITS[kind]

    def over(p, d, hips, s):
        if aim:
            # The arm floats against the stride: the chest gives, the gun stays on its mark.
            t = s / g["seconds"]
            gun_up(p, d, s, up=0.02 * wave(t, 2, 0.1))

    return Cycle(take_, start, end, g["speed"], g["seconds"], way=angle, over=over, hands=(shape("relaxed"), shape("gun") if aim else shape("relaxed")), **more)


def run(aim=False):
    return stride("run", "Male1_C03_Run", 2, 21, 0.0, aim, sink=0.03, lean=4.0)


def backpedal(aim=False):
    return stride("back", "Male2_C7_RunBackwards", 42, 64, 180.0, aim, sink=0.03, lean=-4.0)


def strafe(angle, aim=False):
    # A back running with the ball-carrier: the legs run sideways, the chest and eyes stay on the target.
    square = (52, 34, 18, 6, 0)
    return stride("side", "Male1_C03_Run", 2, 21, angle, aim, sink=0.05, lean=2.0, square=square)


def long_stride(angle):
    """The player's legs (only the player sees them, looking down, and in the shadow they cast)."""
    if angle == 180.0:
        return stride("long", "Male2_C7_RunBackwards", 42, 64, angle, sink=0.05, lean=-4.0, down=0.12)
    return stride("long", "Male1_C03_Run", 2, 21, angle, sink=0.05, lean=3.0, down=0.12, square=(52, 34, 18, 6, 0) if angle else None)


# ---- The Red Eye: coils, then throws itself in behind the punch ----

# The performer finishes his advance side on, a fencer's: led round as he lands, so the feet point the way he went.
STEER = -45


def _red_out(s):
    """How far the punch is out, 0 drawn to 1 through: it leaves in the last tenth of the warning and is through
    a little after the blow lands, so it is at its fastest as it hits. s: seconds from the blow."""
    x = min(1.0, max(0.0, (s + 0.10) / 0.18))
    out = x ** 3 * (10 - 15 * x + 6 * x * x)
    # Its own weight carries it on, and it is caught.
    return out + (0.10 * hit((s - 0.05) / 0.22, 0.35) if s > 0.05 else 0.0)


def _red_arms(p, d, s, coil, keep):
    out = _red_out(s)
    x = min(1.0, out)
    torso(d, lean=mix(10 * coil, 17, x) * keep, twist=mix(-34 * coil, 28, out) * keep, head=0.05)
    # The fist comes from past the hip, the elbow high behind it, straight through the shoulder's line.
    arm(p, d, "r", (way(1, -0.10, -0.06) * x + way(-0.80, -0.50, -0.35) * (1 - x) + way(0.0, -0.45, -0.25) * math.sin(math.pi * x) * 0.5).normalized(),
        (way(1, 0.12, -0.02) * x + way(0.45, -0.25, -0.80) * (1 - x)).normalized(), max(0.9 * coil, x) * keep)
    # The open hand measures the distance, and is pulled back as the other goes: the body turns about its spine.
    arm(p, d, "l", (way(0.85, 0.35, -0.35) * (1 - x) + way(-0.45, 0.55, -0.70) * x).normalized(), (way(0.95, -0.15, 0.10) * (1 - x) + way(0.55, 0.20, -0.55) * x).normalized(), 0.8 * coil * keep)


def _red_coil(p, d, hips, s):
    x = between(s, 0.02, 0.32)
    _red_arms(p, d, s - 0.5, x, 1.0)
    hips.z -= 0.07 * x
    hips.y += 0.05 * x * (1 - between(s, 0.40, 0.5))  # sat back on the rear leg, then off it


def _red_strike(p, d, hips, s):
    keep = 1 - between(s, 0.22, 0.52)
    _red_arms(p, d, s, 1.0, keep)
    hips.z -= 0.07 * (1 - between(s, 0.25, 0.6))


def mix(a, b, x):
    return a + (b - a) * x


WINDUP_RED = Act("Male2_E9_BodyHookLeft", ((0.0, 14), (0.34, 30), (0.5, 31.2)), face=0, mirrored=True, over=_red_coil, hands=("relaxed", shape("relaxed", "fist", 0.05, 0.3)))
LUNGE_RED = Act("Male2_E7_SuperFastAdvance", ((0.0, 19), (0.08, 22), (0.26, 28), (0.40, 30.5), (0.62, 32)), face=0, mirrored=True, stay=0.0, gather=0.5, settle=True, steer=((0.0, 0), (0.12, 0), (0.42, STEER), (0.62, STEER)), over=_red_strike, hands=("relaxed", "fist"))


# ---- The Finger Gun: raised with the whole body behind it, and a recoil that travels down to the feet ----

def _green_raise(p, d, hips, s):
    x = back((s - 0.10) / 0.42, 0.9) if s > 0.10 else 0.0
    gun_up(p, d, s, weight=min(1.0, x), up=0.10 * max(0.0, x - 1.0) * 10)
    torso(d, lean=-3 * between(s, 0.1, 0.5), head=0.0)


WINDUP_GREEN = Act("Male2_E2_JabRight", ((0.0, 14), (0.28, 21), (0.6, 24)), face=0, over=_green_raise, hands=("relaxed", shape("relaxed", "gun", 0.05, 0.3)))


def recoil(p, d, hips, s, size=1.0, side="r"):
    """A shot's kick: the wrist goes first, then the elbow gives, the shoulder is driven back, the chest rocks
    and the hips sink on to the back leg; each a beat later and slower to come home than the last."""
    out = -1 if side == "r" else 1
    wrist, elbow = ring(s / 0.32), ring(max(0.0, s - 0.012) / 0.38)
    chest, seat = ring(max(0.0, s - 0.025) / 0.50), ring(max(0.0, s - 0.045) / 0.62)
    gun_up(p, d, s, side, up=0.34 * size * elbow, bend=0.06 + 0.16 * size * max(0.0, elbow))
    d["hand_" + side] = Quaternion((1, 0, 0), math.radians(-20 * size * wrist)) @ d["hand_" + side]
    torso(d, lean=-9 * size * chest, twist=9 * size * chest * out, head=0.25)
    hips.y += 0.035 * size * chest
    hips.z -= 0.030 * size * seat


SHOOT = Act("Male2_E2_JabRight", ((0.0, 24), (0.45, 27)), face=0, over=recoil, hands=("relaxed", "gun"),
            after=lambda p, s: p.curl("thumb", "r", 30 * max(0.0, ring(s / 0.24, 7.0, 10.0))))
POINT = Act("Male2_E2_JabRight", ((0.0, 19), (0.2, 24)), face=0, over=lambda p, d, h, s: gun_up(p, d, s, weight=back(s / 0.18, 1.1) if s < 0.18 else 1.0), hands=("relaxed", "gun"))


# ---- The Boss: bigger, slower, every attack its own silhouette ----

def _boss_raise(p, d, hips, s):
    x = between(s, 0.05, 0.55)
    high = back((s - 0.12) / 0.5, 1.0) if s > 0.12 else 0.0
    arm(p, d, "r", way(0.30, -0.12, 0.95), way(0.05, 0.02, 1.0), min(1.0, high))
    torso(d, lean=-13 * x, side=6 * x, head=0.1)
    look(d, pitch=8 * x)
    hips.z -= 0.03 * x


# Hauling back takes a base: the legs are a fighter's, settling on to the rear one.
BRACED = Act("Male2_E2_JabRight", ((0.0, 14), (0.55, 20), (0.75, 21)), face=0, settle=True, sink=0.03)
WINDUP_BOSS = Act("Male2_D10_Victory2", ((0.0, 31), (0.55, 47), (0.75, 49)), face=34, stay=0.35, over=_boss_raise, legs=BRACED, hands=("relaxed", shape("relaxed", "gun", 0.05, 0.35)))


def _boss_throw(p, d, hips, s):
    # The raised arm is thrown down on to the target like a hammer; the slug leaves as it comes level.
    down = ease(s / 0.10)
    recoil(p, d, hips, max(0.0, s - 0.06), 1.25)
    arm(p, d, "r", way(0.30, -0.12, 0.95), way(0.05, 0.02, 1.0), 1 - down)
    torso(d, lean=mix(-10, 12, down) * (1 - between(s, 0.2, 0.55)), head=0.1)


SHOOT_BOSS = Act("Male2_E2_JabRight", ((0.0, 19), (0.12, 23), (0.6, 27)), face=0, over=_boss_throw, hands=("relaxed", "gun"))


def _boss_twin(p, d, hips, s):
    for side, start, out in (("r", 0.04, -1), ("l", 0.12, 1)):
        x = back((s - start) / 0.42, 1.0) if s > start else 0.0
        arm(p, d, side, way(0.25, 0.48 * out, 0.84), way(0.15, 0.10 * out, 1.0), x)
    torso(d, lean=-12 * between(s, 0.05, 0.5), head=0.1)


WINDUP_TWIN = Act("Male2_D10_Victory2", ((0.0, 77), (0.4, 88), (0.65, 91)), face=76, stay=0.3, over=_boss_twin, hands=(shape("relaxed", "gun", 0.0, 0.25), shape("relaxed", "gun", 0.0, 0.25)))


def _boss_coil(p, d, hips, s):
    x = between(s, 0.06, 0.42)
    look(d, pitch=4 * x)
    arm(p, d, "l", way(0.95, 0.22, -0.12), way(1.0, 0.0, 0.12), 0.75 * x)
    arm(p, d, "r", way(-0.72, -0.62, 0.30), way(-0.25, -0.25, 0.94), 0.7 * x)


def _boss_spring(p, d, hips, s):
    # Off the back leg: the hips lead, the fist arrives with the last frame.
    x = ease(s / 0.2)
    torso(d, lean=26 * math.sin(math.pi * min(1.0, 0.25 + 0.6 * x)), twist=mix(-30, 24, ease((s - 0.05) / 0.15)), head=0.05)
    fist = ease((s - 0.07) / 0.13)
    arm(p, d, "r", (way(-0.72, -0.62, 0.30) * (1 - fist) + way(1, -0.10, -0.02) * fist).normalized(),
        (way(-0.25, -0.25, 0.94) * (1 - fist) + way(1, 0.10, -0.03) * fist).normalized(), 1.0)


_coil = Act("Male2_D9_Victory1", ((0.0, 70), (0.42, 90), (0.6, 94)), face=40, turn=0, mirrored=True, stay=0.4, over=_boss_coil, hands=("relaxed", shape("relaxed", "fist", 0.1, 0.35)))
_spring = Act("Male2_E7_SuperFastAdvance", ((0.0, 18), (0.2, 25)), face=0, mirrored=True, stay=0.0, over=_boss_spring, hands=("relaxed", "fist"))
WINDUP_LUNGE = Then(_coil, _spring, 0.5, 0.16)


def _boss_land(p, d, hips, s):
    # The weight carries on through, then it hauls itself up: the moment to shoot it.
    held = 1 - between(s, 0.30, 0.85)
    through = hit(s / 0.5, 0.5) if s < 0.5 else 0.0
    torso(d, lean=mix(6, 22, held) + 12 * through, twist=24 * held + 10 * through, head=0.15)
    arm(p, d, "r", way(1, 0.10 * through, -0.04 - 0.25 * through), way(1, 0.10, -0.03 - 0.35 * through), held)
    hips.z -= 0.09 * held + 0.05 * through


LUNGE_BOSS = Act("Male2_E7_SuperFastAdvance", ((0.0, 25), (0.12, 28), (0.45, 31), (0.98, 34)), face=0, mirrored=True, stay=0.0, gather=0.5, settle=True, steer=((0.0, 0), (0.05, 0), (0.45, STEER), (0.98, STEER)), over=_boss_land, hands=("relaxed", "fist"))


def _boss_held(p, d, hips, s):
    # Drawn like a bow and held, shaking harder and harder; only at the very end does the gun snap out.
    draw = between(s, 0.04, 0.38)
    out = ease((s - 1.09) / 0.15)
    held = min(1.0, max(0.0, (s - 0.38) / 0.75)) * (1 - min(1.0, out))
    shake = held * (math.sin(s * 50) + 0.6 * math.sin(s * 71 + 1.0))
    w = min(1.0, max(0.0, out))
    torso(d, lean=-7 * draw * (1 - w) + 0.5 * shake, twist=0.8 * shake + 30 * w, head=0.0)
    arm(p, d, "l", way(1.0, 0.10, 0.02 + 0.015 * shake), way(1.0, 0.0, 0.05), 0.8 * draw * (1 - w))
    ear = (way(-0.55, -0.80, 0.10 + 0.012 * shake), way(0.62, 0.55, 0.62 + 0.03 * shake))
    fire = (way(1, -0.03, -0.04), way(1, 0.05, 0.06))
    arm(p, d, "r", (ear[0] * (1 - w) + fire[0] * w).normalized(), (ear[1] * (1 - w) + fire[1] * w).normalized(), draw)
    hips.z -= 0.05 * draw * (1 - w)


# An archer from the waist up; the legs are braced wide, a fighter's, and sink as the draw is held.
ROOTED = Act("Male2_E9_BodyHookLeft", ((0.0, 14), (0.38, 25), (1.25, 29)), face=0, mirrored=True, settle=True)
WINDUP_HELD = Act("79_86", ((0.0, 262), (0.38, 364), (1.13, 500), (1.25, 512)), face=("hand_l", 440), over=_boss_held, legs=ROOTED, hands=("relaxed", shape("relaxed", "gun", 0.05, 0.3)))


def _sweep(p, d, hips, low, across, out):
    twist = mix(38 * across, -34, out)
    torso(d, lean=16 * low, twist=twist, head=0.0)
    look(d, pitch=-14 * low)
    left, right = (way(0.55, 0.75, -0.55), way(0.10, 0.98, -0.40)), (way(0.35, -0.90, -0.45), way(0.45, -0.85, -0.35))
    arm(p, d, "r", (left[0] * (1 - out) + right[0] * out + AHEAD * 1.1 * math.sin(math.pi * out)).normalized(),
        (left[1] * (1 - out) + right[1] * out + AHEAD * 1.1 * math.sin(math.pi * out)).normalized(), low * max(across, out))


def _windup_sweep(p, d, hips, s):
    _sweep(p, d, hips, between(s, 0.0, 0.4), between(s, 0.1, 0.55), 0.6 * ease((s - 0.80) / 0.1) if s > 0.80 else 0.0)


def _strike_sweep(p, d, hips, s):
    up = between(s, 0.30, 0.62)
    _sweep(p, d, hips, 1 - up, 1 - up, mix(0.6, 1.0, back(s / 0.12, 1.2)) if s < 0.12 else 1.0)


WINDUP_SWEEP = Act("Male2_A7_Crouch", ((0.0, 150), (0.42, 262), (0.9, 300)), face=100, over=_windup_sweep, hands=("relaxed", shape("relaxed", "gun", 0.05, 0.4)))
SWEEP_BOSS = Act("Male2_A7_Crouch", ((0.0, 300), (0.28, 290), (0.7, 175)), face=100, over=_strike_sweep, hands=("relaxed", "gun"))


def _boss_guard(p, d, hips, s):
    x = back(s / 0.18, 1.3) if s < 0.18 else 1.0
    arm(p, d, "l", way(0.86, -0.22, 0.10), way(0.22, -0.55, 0.85), min(1.0, x))
    arm(p, d, "r", way(-0.45, -0.35, -0.80), way(0.85, -0.05, -0.30), 0.9 * min(1.0, x))
    torso(d, lean=9 * x, twist=-14 * x, head=0.0)
    look(d, pitch=6 * x)
    hips.z -= 0.05 * x


GUARD_BOSS = Act("Male2_E15_BlockLeftMiddle", ((0.0, 19), (0.2, 27), (0.3, 28)), face=0, over=_boss_guard, hands=(shape("relaxed", "fist", 0.0, 0.1), shape("relaxed", "gun", 0.0, 0.1)))


def _shudder(p, d, hips, s):
    j, k = wave(s / 0.6, 3), wave(s / 0.6, 4, 0.3)
    torso(d, lean=-15 + 3 * j, twist=5 * j, side=3 * k, head=0.6)
    look(d, pitch=-16 + 5 * k, roll=4 * j)
    # Every muscle pulls at once: the arms strain out and down from the ribs, the hands clawed, no two parts in time.
    for side, out, t, u in (("l", 1, j, k), ("r", -1, -k, j)):
        arm(p, d, side, way(-0.32 + 0.05 * t, 0.62 * out, -0.68 + 0.05 * u), way(0.42 + 0.06 * u, 0.42 * out, -0.52 + 0.09 * t), 1.0)
    hips.z -= 0.05 + 0.008 * k


def clawed(p, side, s):
    p.hand(side, "relaxed")
    for finger in A.FINGERS[1:]:
        p.curl(finger, side, -10 + 5 * wave(s / 0.6, 3, 0.1), joints=(1,))
        p.curl(finger, side, 16, joints=(2, 3))


TRANSITION = Loop("Male2_D10_Victory2", 86, 87, 0.6, blend=0.2, face=76, over=_shudder, hands=(clawed, clawed))


# ---- Being hit ----

def _reel(p, d, hips, s):
    head, chest, arms = hit(s / 0.75, 0.35), hit(s / 0.8, 0.5), hit(max(0.0, s - 0.03) / 0.77, 0.65)
    torso(d, lean=-24 * chest, twist=12 * chest, head=0.4)
    look(d, pitch=-22 * head, turn=10 * head)
    hips.z -= 0.07 * chest
    hips.y += 0.05 * chest
    # The near arm is thrown up to ward the next one off; the other trails behind and catches the balance.
    late = hit(max(0.0, s - 0.07) / 0.73, 0.6)
    arm(p, d, "l", way(0.42, 0.72, -0.30), way(0.62, 0.10, 0.62), 0.8 * arms)
    arm(p, d, "r", way(-0.52, -0.52, -0.62), way(0.05, -0.62, -0.52), 0.8 * late)


def splay(shape_="relaxed", until=0.6):
    def pose(p, side, s):
        p.hand(side, shape_)
        for finger in A.FINGERS[1:]:
            p.curl(finger, side, -14 * hit(s / until, 0.5))
    return pose


# Reeling back on its heels, catching itself: a man stopping from a run backwards.
STAGGER = Act("Male1_C08_RunBackToStand", ((0.0, 62), (0.42, 78), (0.8, 90)), face=130, stay=0.12, settle=True, over=_reel, hands=(splay(), splay()))


def _flinch(p, d, hips, s):
    x = hit(s / 0.32, 0.4)
    torso(d, lean=-14 * x, twist=10 * x, head=0.5)
    look(d, pitch=-10 * x)
    gun_up(p, d, s, weight=1 - 0.4 * x)


HURT = Act("Male2_E2_JabRight", ((0.0, 24), (0.32, 27)), face=0, settle=True, over=_flinch, hands=(splay(until=0.3), "gun"))


def _shot_back(p, d, hips, s):
    head, chest, fling = hit(s / 0.34, 0.3), hit(s / 0.42, 0.45), hit(max(0.0, s - 0.03) / 0.5, 0.6)
    torso(d, lean=-20 * chest, twist=14 * chest, head=0.5)
    look(d, pitch=-28 * head)
    # Flung after the chest, one arm and then the other: never a mirror of itself.
    late = hit(max(0.0, s - 0.08) / 0.5, 0.6)
    arm(p, d, "l", way(0.40, 0.72, 0.10), way(0.80, 0.25, 0.42), 0.75 * fling)
    arm(p, d, "r", way(0.12, -0.74, -0.34), way(0.72, -0.48, 0.05), 0.7 * late)


# Shot off its feet: the legs go out from under it and the back meets the floor.
DEATH = Act("90_18", ((0.0, 66), (0.12, 84), (0.46, 122), (0.60, 136), (0.8, 146)), face=58, settle=True, over=_shot_back, hands=(splay(), splay()))


def _crumple(p, d, hips, s):
    head, chest = hit(s / 0.30, 0.3), hit(s / 0.34, 0.45)
    fold = between(s, 0.20, 0.62)
    torso(d, lean=-22 * chest + 46 * fold, twist=-12 * chest, side=-10 * fold, head=0.8)
    look(d, pitch=-26 * head + 30 * fold)
    hips.z -= 0.08 * between(s, 0.30, 0.66)
    # Nothing holds the arms any more: they hang from the shoulders and swing once as the body goes over.
    swing = 0.35 * math.sin((s - 0.2) * 11) * between(s, 0.2, 0.35) * (1 - between(s, 0.5, 0.8))
    for side, out, lag in (("l", 1, 0.0), ("r", -1, 0.05)):
        w = between(s, 0.14 + lag, 0.42 + lag)
        arm(p, d, side, way(0.25 + swing, 0.22 * out, -0.94), way(0.42 + 1.4 * swing, 0.02 * out, -0.88), 0.9 * w)


# The knees go: rocked back by the shot, then straight down and over.
DEATH_FOLD = Act("Male2_A7_Crouch", ((0.0, 165), (0.14, 190), (0.42, 270), (0.60, 330), (0.8, 380)), face=100, settle=True, over=_crumple, hands=(splay(), splay()))


def _blown(p, d, hips, s):
    _shot_back(p, d, hips, s)
    air = math.sin(math.pi * min(1.0, s / 0.42))
    hips.z += 0.26 * air
    hips.y += 0.40 * ease(s / 0.4)


# The Hand Cannon: lifted, thrown and laid out.
DEATH_THROWN = Act("90_18", ((0.0, 72), (0.10, 100), (0.40, 128), (0.52, 138), (0.8, 150)), face=58, settle=True, free=True, over=_blown, hands=(splay(), splay()))


# ---- Everything else ----

IDLE = Loop("Angry_ID", 700, 940, 4.0, blend=1.0, face=700, hands=(shape("relaxed"), shape("relaxed")))
IDLE_BOSS = Loop("Heavyset_ID", 620, 890, 4.5, blend=1.0, face=620, hands=(shape("relaxed"), shape("relaxed")))
RISE = Act("Male2_D13_CrouchToReady", ((0.0, 24), (0.25, 32), (0.7, 48), (1.0, 57)), face=57, hands=("relaxed", "relaxed"))


def _block(p, d, hips, s):
    x = back(s / 0.12, 1.5) if s < 0.12 else 1.0
    arm(p, d, "l", way(0.90, -0.10, 0.02), way(0.25, -0.60, 0.80), min(1.0, x))
    torso(d, lean=5 * x, twist=-10 * x, head=0.0)
    gun_up(p, d, s, weight=0.5)


def _parry(p, d, hips, s):
    # The forearm whips outward across the body, and the shoulders go with it.
    x = back(s / 0.09, 1.8) if s < 0.09 else 1.0
    home = 1 - between(s, 0.16, 0.36)
    arm(p, d, "l", way(0.92, mix(-0.35, 0.40, x), 0.05), way(0.45, mix(-0.75, 0.55, x), 0.70), home)
    torso(d, twist=mix(-16, 22, x) * home, lean=6 * home, head=0.0)
    gun_up(p, d, s, weight=0.5)


DEFEND = Act("Male2_E15_BlockLeftMiddle", ((0.0, 20), (0.12, 26), (0.25, 28)), face=0, over=_block, hands=(shape("relaxed", "fist", 0.0, 0.1), "gun"))
PARRY = Act("Male2_E15_BlockLeftMiddle", ((0.0, 23), (0.1, 27), (0.36, 33)), face=0, settle=True, over=_parry, hands=("fist", "gun"))


def _blow(p, d, hips, s):
    # The Shadow blows on its fingertip (section 6).
    up = between(s, 0.0, 0.3) * (1 - between(s, 0.68, 0.9))
    arm(p, d, "r", way(0.72, 0.15, -0.55), way(0.42, 0.50, 0.80), up)
    look(d, pitch=12 * up)
    torso(d, lean=4 * up, head=0.5)


RELOAD = Act("Male2_E2_JabRight", ((0.0, 5), (0.9, 14)), face=0, settle=True, over=_blow, hands=("relaxed", "gun"))


def _airborne(p, d, hips, s):
    rest = p.rig.data.bones["pelvis"].head_local
    hips.z = rest.z + 0.02  # the game lifts the body itself


BOUNCE = Act("Male2_C19_RunToJumpToWalk", ((0.0, 13), (0.12, 16), (0.4, 25), (0.7, 29)), face=10, stay=0.0, gather=0.5, settle=True, free=True, over=_airborne, hands=("relaxed", "gun"))
LAND = Act("Male2_C19_RunToJumpToWalk", ((0.0, 33), (0.10, 37), (0.42, 45)), face=40, stay=0.0, gather=0.85, settle=True, hands=("relaxed", "gun"))


BODY = {
    "Idle": (IDLE, True), "IdleBoss": (IDLE_BOSS, True), "Rise": (RISE, False),
    "Run": (run(), True), "Backpedal": (backpedal(), True), "StrafeLeft": (strafe(90.0), True), "StrafeRight": (strafe(-90.0), True),
    "RunShoot": (run(True), True), "BackpedalShoot": (backpedal(True), True),
    "StrafeLeftShoot": (strafe(90.0, True), True), "StrafeRightShoot": (strafe(-90.0, True), True),
    "LongRun": (long_stride(0.0), True), "LongBack": (long_stride(180.0), True), "LongLeft": (long_stride(90.0), True), "LongRight": (long_stride(-90.0), True),
    "WindUpRed": (WINDUP_RED, False), "LungeRed": (LUNGE_RED, False),
    "WindUpGreen": (WINDUP_GREEN, False), "Shoot": (SHOOT, False), "Point": (POINT, False),
    "WindUpBoss": (WINDUP_BOSS, False), "WindUpBossTwin": (WINDUP_TWIN, False), "ShootBoss": (SHOOT_BOSS, False),
    "WindUpBossLunge": (WINDUP_LUNGE, False), "LungeBoss": (LUNGE_BOSS, False), "WindUpBossHeld": (WINDUP_HELD, False),
    "WindUpBossSweep": (WINDUP_SWEEP, False), "SweepBoss": (SWEEP_BOSS, False), "GuardBoss": (GUARD_BOSS, False), "Transition": (TRANSITION, True),
    "Stagger": (STAGGER, False), "Hurt": (HURT, False), "Death": (DEATH, False), "DeathFold": (DEATH_FOLD, False), "DeathThrown": (DEATH_THROWN, False),
    "Defend": (DEFEND, False), "Parry": (PARRY, False), "Reload": (RELOAD, False), "Bounce": (BOUNCE, False), "Land": (LAND, False),
}
