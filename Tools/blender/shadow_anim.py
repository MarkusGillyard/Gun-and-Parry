"""The Shadow's animation clips, keyframed by code (First Direction section 14: "about 20 clips"). Copyright 2026-2027 Cinqic. All rights reserved.

Used by build_shadow.py. Poses are written as plain intentions: a bone "swings" toward a direction
(forward, up, out) by some degrees, measured from its rest direction, so a clip reads like a
description of the movement. MPFB humans face -Y: forward is -Y, up +Z, the character's left +X.
All clips are 30 frames per second; loops repeat their first frame at the end.

How the clips avoid looking robotic (2026-12-01, after Markus's first play):
- Nothing moves in lockstep. Each part has its own timing: the hips and spine lead, the arms
  follow a beat later, the hands and fingers last (overlapping action). `window` gives each part
  its own slice of the clip; `lag` delays a cycle.
- Strikes overshoot and settle (`back`), recoils ring out and die (`ring`), and hits snap in fast
  and recover slowly (`hit`), instead of every move being one smooth sine.
- Running feet are placed on the floor and stay there (GAITS, solve_leg); see Locomotion.
- The hips carry weight: they bob twice per stride, sway over the standing foot and twist against
  the shoulders. The pelvis is the one bone that also moves (Pose.move).
- Idle breathes, shifts its weight and glances around, on loops of several different rhythms.
- The first-person clips (FP*) move only the hands and fingers; the game swings the arms itself.
"""
import math

import bpy
from mathutils import Matrix, Quaternion, Vector

FPS = 30
FWD = Vector((0, -1, 0))
BACK = Vector((0, 1, 0))
UP = Vector((0, 0, 1))
DOWN = Vector((0, 0, -1))
LEFT = Vector((1, 0, 0))    # the character's left
RIGHT = Vector((-1, 0, 0))  # the character's right
TAU = 2 * math.pi

# Every bone a clip may move; the rest stay at their rest pose.
FINGERS = ["thumb", "index", "middle", "ring", "pinky"]
BODY_BONES = ["pelvis", "spine_01", "spine_02", "spine_03", "neck_01", "head",
              "clavicle_l", "upperarm_l", "lowerarm_l", "hand_l", "clavicle_r", "upperarm_r", "lowerarm_r", "hand_r",
              "thigh_l", "calf_l", "foot_l", "ball_l", "thigh_r", "calf_r", "foot_r", "ball_r"] + [
              "%s_%02d_%s" % (f, j, side) for f in FINGERS for j in (1, 2, 3) for side in ("l", "r")]
MOVING_BONES = ["pelvis"]  # also keyed for location


# ---- Timing curves ----

def clamp01(x):
    return max(0.0, min(1.0, x))


def ease(x):
    """Smoothstep: starts and stops gently."""
    x = clamp01(x)
    return x * x * (3 - 2 * x)


def back(x, s=1.7):
    """Gets there fast, passes a little, settles: a strike with weight behind it."""
    x = clamp01(x)
    if x >= 1.0:
        return 1.0
    y = x - 1.0
    return 1.0 + y * y * ((s + 1.0) * y + s)


def window(f, n, start, end):
    """Progress 0..1 through the part of a clip between fractions start and end."""
    x = f / max(1, n - 1)
    return clamp01((x - start) / max(1e-6, end - start))


def ring(x, rate=5.0, freq=9.0):
    """An impulse that kicks, swings back a little past rest and dies (a recoil)."""
    x = max(0.0, x)
    return math.exp(-rate * x) * math.sin(freq * x) / 0.62


def hit(x, attack=0.45):
    """A hit: snaps in fast, eases out slowly, back to 0 at the end."""
    x = clamp01(x)
    return math.sin(math.pi * x ** attack)


def wave(t, cycles=1, phase=0.0):
    """A loop-safe sine: whole cycles over the clip, phase in cycles."""
    return math.sin(TAU * (cycles * t - phase))


class Pose:
    """Accumulates rotations (and the pelvis's movement) for one frame."""

    def __init__(self, rig):
        self.rig = rig
        self.q = {}
        self.loc = {}

    def swing(self, bone, toward, degrees):
        """Rotates bone so its tip moves toward a direction, by degrees (from its rest direction)."""
        if abs(degrees) < 1e-6:
            return self
        if bone.startswith("upperarm_"):
            # A real shoulder: the clavicle takes a fifth of every arm swing, so the armpit and the
            # shoulder blade do not tear when the arm rises far from its rest.
            # Backward swings fold the rear armpit, so the shoulder blade takes more of those.
            backward = toward.dot(BACK) * degrees > 0.5 * abs(degrees)
            share = 0.45 if backward else 0.2
            self._swing(bone.replace("upperarm_", "clavicle_"), toward, share * degrees)
            degrees *= 1.0 - share
        return self._swing(bone, toward, degrees)

    def _swing(self, bone, toward, degrees):
        b = self.rig.data.bones[bone]
        rest = b.matrix_local.to_3x3()
        along = (rest @ Vector((0, 1, 0))).normalized()
        axis = along.cross(toward)
        if axis.length < 1e-6:
            return self
        q_arm = Quaternion(axis.normalized(), math.radians(degrees))
        rq = rest.to_quaternion()
        self._add(bone, rq.inverted() @ q_arm @ rq)
        return self

    def twist(self, bone, degrees):
        """Rotates bone about its own length (a torso turning, a forearm rolling)."""
        if abs(degrees) > 1e-6:
            self._add(bone, Quaternion((0, 1, 0), math.radians(degrees)))
        return self

    def move(self, bone, offset):
        """Moves a bone (the pelvis) by an offset in metres, in the character's space."""
        self.loc[bone] = self.loc.get(bone, Vector()) + offset
        return self

    def _add(self, bone, q):
        self.q[bone] = self.q.get(bone, Quaternion()) @ q

    def curl(self, finger, side, degrees, joints=(1, 2, 3)):
        """Bends a finger's joints toward the palm. The further it closes, the less the last joint
        takes: the fingertip comes to rest on the palm. (Until 2026-12-24 every joint took the full
        angle, and in a fist the fingertips came out through the back of the hand.)"""
        last = 1.0 - 0.9 * clamp01((degrees - 20.0) / 60.0)
        share = {1: 0.8, 2: 1.0, 3: 1.0} if finger == "thumb" else {1: 0.95, 2: 1.05, 3: last}
        for j in joints:
            bone = "%s_%02d_%s" % (finger, j, side)
            if bone in self.rig.data.bones:
                self._swing(bone, palm_normal(self.rig, side, finger == "thumb"), degrees * share[j])
        return self

    def fold_thumb(self, side, amount=1.0):
        """The thumb of a fist: down over the palm, then across the closed fingers."""
        bones = self.rig.data.bones
        across = (bones["pinky_01_" + side].head_local - bones["index_01_" + side].head_local).normalized()
        self._swing("thumb_01_" + side, palm_normal(self.rig, side), 22 * amount)
        for joint, degrees in ((1, 24), (2, 50), (3, 55)):
            self._swing("thumb_%02d_%s" % (joint, side), across, degrees * amount)
        return self

    def hand(self, side, shape, amount=1.0):
        """'relaxed' (a soft curl), 'fist', or 'gun' (the Finger Gun: index out, thumb up, the rest
        curled). Amount scales it, so two shapes can be blended (relaxed x (1 - a) + gun x a)."""
        if amount <= 0.0:
            return self
        for finger, degrees in SHAPES[shape].items():
            if shape == "fist" and finger == "thumb":
                self.fold_thumb(side, amount)
            else:
                self.curl(finger, side, degrees * amount)
        return self


SHAPES = {
    "relaxed": {"thumb": 8, "index": 12, "middle": 15, "ring": 17, "pinky": 19},
    "fist": {"thumb": 40, "index": 82, "middle": 86, "ring": 88, "pinky": 90},
    "gun": {"thumb": -10, "index": 3, "middle": 90, "ring": 90, "pinky": 90},
}


_PALM = {}


def palm_normal(rig, side, thumb=False):
    """The direction a finger curls toward: out of the palm, from the hand's rest pose."""
    key = (side, thumb)
    if key not in _PALM:
        bones = rig.data.bones
        hand = bones["hand_" + side]
        along = (hand.tail_local - hand.head_local).normalized()
        across = (bones["index_01_" + side].head_local - bones["pinky_01_" + side].head_local).normalized()
        # Left and right hands are mirror images: the palm side flips with the side.
        normal = along.cross(across) if side == "l" else across.cross(along)
        _PALM[(side, False)] = normal.normalized()
        # The thumb folds across the palm, toward the little finger.
        _PALM[(side, True)] = ((normal.normalized() - across) * 0.5).normalized()
    return _PALM[key]


def fingers_alive(p, side, shape, t, amount=1.0, cycles=1):
    """A hand shape that is never quite still: each finger drifts a few degrees on its own phase."""
    for k, finger in enumerate(FINGERS):
        base = SHAPES[shape][finger]
        drift = 3.0 if base < 60 else 1.5  # curled fingers are pressed in; they move less
        p.curl(finger, side, (base + drift * wave(t, cycles, 0.13 * k + (0.5 if side == "l" else 0.0))) * amount)
    return p


# ---- Locomotion ----
#
# The legs are placed, not swung: each foot has a path (down on the floor, carried back at one
# steady speed, then lifted through), and the hip and knee are solved to reach it. So a planted foot
# has an exact ground speed, and the game plays the clip at body speed over that speed: no skating.
# (Before 2026-12-22 the thighs swung on a sine, whose foot moves fastest under the body and was
# down for a fifth of the time; it slid whatever the rate.)
#
# One stride (two steps) is 40 frames. The left foot lands at t = 0.25 and the right at 0.75 in every
# gait, so the game can cross from one to another mid-stride and time the footstep sounds.
GAIT_FRAMES = 40

# speed: the planted foot's, m/s at rate 1 (GPCore/GPGait.h has the same numbers in cm/s).
# down: the share of a stride each foot is on the floor. land: where the ball of the foot comes down,
# metres ahead of the hips along the way of travel. lift, drop: how high it swings, how low the hips
# ride. toe: the heel's angle off the floor as the foot lands and as it leaves.
GAITS = {
    "run": {"speed": 2.8, "down": 0.21, "land": (0.385, 0.385), "lift": 0.44, "drop": 0.060, "bob": 0.025, "toe": (0, 42), "kick": 78, "carry": 0.5},
    "back": {"speed": 2.1, "down": 0.26, "land": (0.30, 0.30), "lift": 0.20, "drop": 0.070, "bob": 0.018, "toe": (28, 0), "kick": 34, "carry": 0.35},
    # Sidestep: the leading foot reaches out and the trailing foot closes to the middle.
    "side": {"speed": 2.0, "down": 0.25, "land": (0.47, 0.20), "lift": 0.17, "drop": 0.070, "bob": 0.018, "toe": (18, 24), "kick": 30, "carry": 0.35},
}


def mix(a, b, x):
    return a + (b - a) * x


def solve_leg(p, side, ankle, foot_pitch, toe_pitch):
    """Turns the thigh, knee, ankle and toes so the ankle reaches a point (metres, the character's
    space), the foot is pitched heel-up by foot_pitch degrees and the toes by toe_pitch. The knee
    bends forward. Call it after the pelvis is posed."""
    bones = p.rig.data.bones
    thigh, calf, foot, ball = (bones[n + "_" + side] for n in ("thigh", "calf", "foot", "ball"))
    pelvis = bones["pelvis"]
    rest_p = pelvis.matrix_local.to_quaternion()
    turn_p = rest_p @ p.q.get("pelvis", Quaternion()) @ rest_p.inverted()
    hip = pelvis.head_local + p.loc.get("pelvis", Vector()) + turn_p @ (thigh.head_local - pelvis.head_local)
    d1, d2 = calf.head_local - thigh.head_local, foot.head_local - calf.head_local
    a, b = d1.length, d2.length
    reach = ankle - hip
    far = max(abs(a - b) + 0.05, min(reach.length, 0.997 * (a + b)))
    along = reach.normalized()
    ahead = (FWD - along * FWD.dot(along)).normalized()  # the knee's side
    cos_hip = (a * a + far * far - b * b) / (2 * a * far)
    knee = hip + along * (a * cos_hip) + ahead * (a * math.sqrt(max(0.0, 1.0 - cos_hip * cos_hip)))
    end = hip + along * far
    hinge = ahead.cross(along)

    def frame(direction, side_axis):
        """The rotation whose axes are a bone's direction and the knee's hinge."""
        y = direction.normalized()
        x = (side_axis - y * side_axis.dot(y)).normalized()
        z = x.cross(y)
        return Matrix((x, y, z)).transposed().to_quaternion()

    turn_1 = frame(knee - hip, hinge) @ frame(d1, LEFT).inverted()
    turn_2 = frame(end - knee, hinge) @ frame(d2, LEFT).inverted()
    turn_3 = Quaternion(LEFT, math.radians(foot_pitch))
    turn_4 = Quaternion(LEFT, math.radians(toe_pitch))
    before = turn_p
    for bone, turn in ((thigh, turn_1), (calf, turn_2), (foot, turn_3), (ball, turn_4)):
        rest = bone.matrix_local.to_quaternion()
        p.q[bone.name] = rest.inverted() @ before.inverted() @ turn @ rest
        before = turn


def foot_path(g, u, land):
    """One foot at u (0 where it lands, 1 a stride later): (metres ahead of the hips along the way
    of travel, height, heel angle, toe angle)."""
    down, sweep = g["down"], g["speed"] * g["down"] * GAIT_FRAMES / FPS
    if u <= down:
        v = u / down
        # Flat (or on the toes) while the body passes over, then the heel peels up; the ball of the
        # foot and the toes stay where they are.
        pitch = mix(g["toe"][0], g["toe"][1], ease((v - 0.45) / 0.55) if g["toe"][1] >= g["toe"][0] else ease(v / 0.5))
        return land - sweep * v, 0.0, pitch, 0.0
    w = (u - down) / (1.0 - down)
    # Lifts off still moving with the floor, and comes down already moving back with it (half its
    # speed), so nothing jerks at either end.
    slope = -g["carry"] * g["speed"] * (1.0 - down) * GAIT_FRAMES / FPS
    w2, w3 = w * w, w * w * w
    at = (2 * w3 - 3 * w2 + 1) * (land - sweep) + (w3 - 2 * w2 + w) * slope + (3 * w2 - 2 * w3) * land + (w3 - w2) * slope
    height = g["lift"] * math.sin(math.pi * w ** 0.85) ** 1.25
    if w < 0.28:
        pitch = mix(g["toe"][1], g["kick"], ease(w / 0.28))
    elif w < 0.85:
        pitch = mix(g["kick"], g["toe"][0] - 8, ease((w - 0.28) / 0.57))
    else:
        pitch = mix(g["toe"][0] - 8, g["toe"][0], ease((w - 0.85) / 0.15))
    toes = pitch * ease(w / 0.2) * (1.0 - ease((w - 0.8) / 0.2))
    return at, height, pitch, toes


def gait_legs(p, t, kind, way):
    """Both legs for one frame of a gait travelling along way; the pelvis's own ride goes with it."""
    g = GAITS[kind]
    # The hips are lowest as each foot takes the weight, half-way through its time on the floor.
    p.move("pelvis", DOWN * (g["drop"] + g["bob"] * math.cos(2 * TAU * (t - 0.25 - g["down"] / 2))))
    for side, lands, outward in (("l", 0.25, 1.0), ("r", 0.75, -1.0)):
        leading = way.dot(LEFT) * outward > 0
        at, height, pitch, toes = foot_path(g, (t - lands) % 1.0, g["land"][0 if leading or kind != "side" else 1])
        rest = p.rig.data.bones["ball_" + side].head_local
        if kind == "side":
            # The trailing foot passes a little behind the leading one.
            ball = way * at + FWD * (0.17 if leading else 0.07)
        else:
            ball = way * at + LEFT * (outward * (0.095 if kind == "run" else 0.13))
        ball.z = rest.z + height
        ankle = ball + Quaternion(LEFT, math.radians(pitch)) @ (p.rig.data.bones["foot_" + side].head_local - rest)
        solve_leg(p, side, ankle, pitch, toes)


def aim_arms(p, t):
    """The right arm on target with only the bob of the stride in it; the left swings for balance."""
    a = wave(t, 1, 0.06)
    p.hand("r", "gun")
    fingers_alive(p, "l", "relaxed", t, cycles=2)
    p.swing("upperarm_l", FWD, -28 * a).swing("lowerarm_l", FWD, 55 + 15 * max(0.0, -a))
    p.swing("upperarm_r", FWD, 88 + 2 * math.cos(2 * TAU * t)).swing("upperarm_r", LEFT, 6).twist("spine_02", 14)


def run_cycle(p, t, lean, aim=False):
    """The run: the hips drop as each foot takes the weight, sway over it and twist with the leg
    that swings through; the shoulders twist the other way; the arms swing a beat behind the legs;
    the head stays steady on the target."""
    s = wave(t)
    drop = 0.5 * (1.0 + math.cos(2 * TAU * (t - 0.25 - GAITS["run"]["down"] / 2)))
    p.move("pelvis", LEFT * (0.015 * wave(t, 1, 0.1)))
    p.twist("pelvis", -7 * s)
    # Shoulders against the hips, a touch late; the head turns back so the eyes stay forward.
    p.swing("spine_01", FWD, lean + 2.5 * drop)
    p.twist("spine_02", 9 * wave(t, 1, 0.04))
    p.twist("head", -4 * wave(t, 1, 0.06))
    p.swing("head", BACK, lean * 0.6 + 1.5 * drop)
    if aim:
        aim_arms(p, t)
    else:
        a = wave(t, 1, 0.06)
        fingers_alive(p, "l", "relaxed", t, cycles=2)
        fingers_alive(p, "r", "relaxed", t, cycles=2)
        p.swing("upperarm_l", FWD, -32 * a).swing("upperarm_r", FWD, 32 * a)
        # Elbows bend more as the arm comes forward; the hands trail a little more.
        p.swing("lowerarm_l", FWD, 55 + 18 * max(0.0, -a)).swing("lowerarm_r", FWD, 55 + 18 * max(0.0, a))
        p.swing("hand_l", FWD, -6 * wave(t, 1, 0.14)).swing("hand_r", FWD, 6 * wave(t, 1, 0.14))
    gait_legs(p, t, "run", FWD)


def backpedal(p, t, aim=False):
    """Backing away in quick, low steps on the toes, the chest and eyes still on the target, the
    arms up and working for balance."""
    s = wave(t)
    drop = 0.5 * (1.0 + math.cos(2 * TAU * (t - 0.25 - GAITS["back"]["down"] / 2)))
    p.move("pelvis", LEFT * (0.02 * wave(t, 1, 0.1)))
    p.twist("pelvis", 6 * s)
    p.swing("spine_01", FWD, 9 + 2 * drop)
    p.twist("spine_02", -8 * wave(t, 1, 0.05))
    p.swing("head", BACK, 7 + drop)
    if aim:
        aim_arms(p, t)
    else:
        a = wave(t, 1, 0.08)
        fingers_alive(p, "l", "relaxed", t, cycles=2)
        fingers_alive(p, "r", "relaxed", t, cycles=2)
        p.swing("upperarm_l", FWD, 14 + 16 * a).swing("upperarm_r", FWD, 14 - 16 * a)
        p.swing("upperarm_l", LEFT, 12 + 3 * drop).swing("upperarm_r", RIGHT, 12 + 3 * drop)
        p.swing("lowerarm_l", FWD, 66 + 10 * a).swing("lowerarm_r", FWD, 66 - 10 * a)
    gait_legs(p, t, "back", BACK)


def sidestep(p, t, direction, aim=False):
    """A quick sidestep: the leading foot reaches out, the trailing foot closes behind it, the body
    tips into the move and the arms ride out for balance."""
    lead = 1.0 if direction is LEFT else -1.0
    drop = 0.5 * (1.0 + math.cos(2 * TAU * (t - 0.25 - GAITS["side"]["down"] / 2)))
    p.move("pelvis", direction * (0.02 * lead * wave(t, 1, 0.1)))
    p.swing("spine_01", direction, 5 + 2.5 * lead * wave(t, 1, 0.05)).swing("spine_01", FWD, 9 + 2 * drop)
    p.twist("spine_02", 5 * wave(t, 1, 0.08))
    p.swing("head", direction, -4 - 2 * lead * wave(t, 1, 0.08)).swing("head", BACK, 6)  # the head stays level
    if aim:
        aim_arms(p, t)
    else:
        a = wave(t, 1, 0.1)
        fingers_alive(p, "l", "relaxed", t, cycles=2)
        fingers_alive(p, "r", "relaxed", t, cycles=2)
        p.swing("upperarm_l", LEFT, 16 + 6 * a).swing("upperarm_r", RIGHT, 16 - 6 * a)
        p.swing("upperarm_l", FWD, 8 + 10 * a).swing("upperarm_r", FWD, 8 - 10 * a)
        p.swing("lowerarm_l", FWD, 58 + 8 * a).swing("lowerarm_r", FWD, 58 - 8 * a)
    gait_legs(p, t, "side", direction)


def foot_speeds(rig):
    """Measures each gait clip as it will be played: the ball of the foot's speed over the floor
    while it is down (cm/s, straight lines between the keys), and the most it strays from that.
    build_shadow.py writes them to shadow_report.json."""
    speeds = {}
    for name, (frames, _, _) in CLIPS.items():
        if frames != GAIT_FRAMES:
            continue
        path = {"l": [], "r": []}
        for f in range(frames + 1):
            pose_at(rig, name, f % frames)
            for side in path:
                path[side].append(rig.pose.bones["ball_" + side].head.copy())
        kind = "run" if name.startswith("Run") else "back" if name.startswith("Back") else "side"
        steps = []
        for side, lands in (("l", 0.25), ("r", 0.75)):
            first = math.ceil(lands * frames - 1e-6)
            last = math.floor((lands + GAITS[kind]["down"]) * frames + 1e-6)
            for f in range(first, last):
                d = path[side][(f + 1) % frames] - path[side][f % frames]
                steps.append(math.hypot(d.x, d.y) * FPS * 100)
        speeds[name] = (sum(steps) / len(steps), max(abs(v - sum(steps) / len(steps)) for v in steps))
    return speeds


# ---- Clips: name: (frames, loop, function(pose, frame, frames)) ----

def _idle(p, f, n):
    # Three seconds: one breath cycle per second and a half, one weight shift, a glance around.
    t = f / n
    breath = wave(t, 2)
    shift = wave(t, 1, 0.2)
    p.move("pelvis", LEFT * (0.01 * shift) + DOWN * (0.004 * abs(shift)))
    p.swing("pelvis", LEFT, 1.5 * shift)
    # The unweighted knee softens.
    p.swing("calf_l", BACK, 4 + 5 * max(0.0, -shift)).swing("calf_r", BACK, 4 + 5 * max(0.0, shift))
    p.swing("spine_01", LEFT, -1.2 * shift)  # the torso balances over the hips
    p.swing("spine_02", FWD, 1.5 * breath).swing("spine_03", BACK, 1.2 * breath)
    p.swing("head", BACK, 1.0 * breath + 1.5 * wave(t, 1, 0.4))
    p.twist("head", 5 * wave(t, 1, 0.65) + 2 * wave(t, 3, 0.1))
    p.swing("upperarm_l", LEFT, 4 + 1.2 * breath).swing("upperarm_r", RIGHT, 4 + 1.2 * wave(t, 2, 0.1))
    p.swing("lowerarm_l", FWD, 8 + 2.5 * wave(t, 1, 0.3)).swing("lowerarm_r", FWD, 8 + 2.5 * wave(t, 1, 0.8))
    fingers_alive(p, "l", "relaxed", t, cycles=2)
    fingers_alive(p, "r", "relaxed", t, cycles=2)


def _run(p, f, n):
    run_cycle(p, f / n, 10)


def _windup_red(p, f, n):
    # The arm draws back and the body coils: a dry scrape, 0.5 s. The hips and knees go first,
    # the torso twists after them, the arm draws back last and the fist closes at the end.
    legs = ease(window(f, n, 0.0, 0.55))
    body = ease(window(f, n, 0.05, 0.8))
    arm = ease(window(f, n, 0.2, 1.0))
    grip = ease(window(f, n, 0.5, 1.0))
    p.hand("r", "relaxed", 1 - grip).hand("r", "fist", grip).hand("l", "relaxed")
    p.move("pelvis", DOWN * (0.05 * legs))
    p.swing("thigh_l", FWD, 22 * legs).swing("thigh_r", FWD, 12 * legs).swing("calf_l", BACK, 38 * legs).swing("calf_r", BACK, 28 * legs)
    p.twist("spine_02", -25 * body).swing("spine_01", FWD, 12 * body).twist("head", 12 * body)
    p.swing("upperarm_r", BACK, 70 * arm).swing("upperarm_r", RIGHT, 15 * arm).swing("lowerarm_r", FWD, 75 * arm)
    p.swing("upperarm_l", FWD, 25 * body).swing("lowerarm_l", FWD, 40 * body)


def _lunge_red(p, f, n):
    # The strike: the body drives first, the fist a frame behind, both overshoot and settle, then
    # the body follows through a little further.
    body = back(f / 4.0, 1.4)
    arm = back((f - 1) / 4.0, 2.0)
    follow = ease(window(f, n, 0.45, 1.0))
    p.hand("r", "fist").hand("l", "relaxed")
    p.move("pelvis", DOWN * (0.05 * (1 - body) + 0.03 * body) + FWD * (0.06 * body))
    p.swing("upperarm_r", FWD, 95 * arm).swing("lowerarm_r", FWD, 10 * arm)
    p.swing("spine_01", FWD, 25 * body + 4 * follow).twist("spine_02", 20 * body + 3 * follow)
    p.swing("thigh_r", FWD, 35 * body).swing("thigh_l", FWD, -20 * body).swing("calf_l", BACK, 35 * body)
    p.swing("upperarm_l", FWD, -25 * arm)
    p.swing("head", BACK, 8 * body)  # eyes stay on the target as the body pitches forward


def _windup_green(p, f, n):
    # Side-on, the finger pointed at the target: a rising whistle, 0.6 s. The torso turns first,
    # the arm rises after it and the hand forms the gun on the way up.
    body = ease(window(f, n, 0.0, 0.6))
    arm = back(window(f, n, 0.15, 1.0), 1.2)
    shape = ease(window(f, n, 0.1, 0.55))
    p.hand("r", "relaxed", 1 - shape).hand("r", "gun", shape).hand("l", "relaxed")
    p.swing("upperarm_r", FWD, 88 * arm).swing("upperarm_r", LEFT, 6 * arm)
    p.twist("spine_02", 18 * body).twist("pelvis", 6 * body).swing("head", RIGHT, 6 * body)
    p.swing("upperarm_l", LEFT, 6 + 4 * body)
    p.move("pelvis", DOWN * (0.015 * body))


def _shoot(p, f, n):
    # The shot rings through the arm: it kicks up, swings back a touch past aim and settles; the
    # wrist flicks a frame later, the shoulders rock back.
    x = f / max(1, n - 1)
    kick = ring(x * 1.2)
    flick = ring(max(0.0, x * 1.2 - 0.08))
    p.hand("r", "gun").hand("l", "relaxed")
    p.curl("thumb", "r", 30 * max(0.0, ring(x * 1.4, 7.0, 10.0)))  # the thumb drops like a hammer
    p.swing("upperarm_r", FWD, 88 + 16 * kick).swing("lowerarm_r", FWD, 9 * kick).swing("hand_r", UP, 10 * flick)
    p.twist("spine_02", 18).swing("spine_02", BACK, 4 * kick).swing("head", BACK, 2 * flick)


def _windup_boss(p, f, n):
    # The arm raised high at the player: a deep bell, 0.75 s. The Boss rears back, then the arm
    # climbs, the gun forming as it rises.
    body = ease(window(f, n, 0.0, 0.7))
    arm = back(window(f, n, 0.15, 1.0), 1.1)
    shape = ease(window(f, n, 0.1, 0.5))
    p.hand("r", "relaxed", 1 - shape).hand("r", "gun", shape).hand("l", "fist", body)
    p.swing("upperarm_r", FWD, 165 * arm).swing("lowerarm_r", FWD, 10 * arm)
    p.swing("spine_01", BACK, 8 * body).swing("head", BACK, 6 * body)
    p.move("pelvis", DOWN * (0.03 * body))
    p.swing("calf_l", BACK, 10 * body).swing("calf_r", BACK, 10 * body)


def _windup_boss_twin(p, f, n):
    # Phase 2: both hands become Hand Cannons, the left a beat behind the right.
    body = ease(window(f, n, 0.0, 0.6))
    p.hand("l", "gun").hand("r", "gun")
    for side, start in (("r", 0.1), ("l", 0.25)):
        a = back(window(f, n, start, 1.0), 1.1)
        p.swing("upperarm_" + side, FWD, 155 * a).swing("lowerarm_" + side, FWD, 10 * a)
    p.swing("spine_01", BACK, 10 * body)
    p.move("pelvis", DOWN * (0.03 * body))


def _coil_boss(p, legs, body, arm, drive, strike):
    """The Boss's lunge, shared by its coil and its strike so that one ends where the other starts:
    crouched with the open left hand reaching for the player and the right fist drawn far back; then
    `drive` throws the body forward and `strike` the fist."""
    p.hand("r", "fist").hand("l", "relaxed", 1 - 0.6 * body)
    p.move("pelvis", DOWN * (0.095 * legs * (1 - drive) + 0.165 * drive) + BACK * (0.05 * legs * (1 - drive)) + FWD * (0.08 * drive))
    # Crouched on both legs, then a long step through on the left.
    p.swing("thigh_l", FWD, mix(38 * legs, 48, drive)).swing("calf_l", BACK, mix(60 * legs, 38, drive))
    p.swing("thigh_r", FWD, mix(26 * legs, -34, drive)).swing("calf_r", BACK, mix(56 * legs, 26, drive))
    p.swing("spine_01", FWD, mix(18 * body, 26, drive)).twist("spine_02", mix(-30 * body, 14, strike)).twist("spine_03", mix(-12 * body, 4, strike))
    p.twist("head", mix(26 * body, -8, strike)).swing("head", BACK, mix(8 * body, 14, drive))
    p.swing("upperarm_l", FWD, mix(74 * body, -30, strike)).swing("upperarm_l", LEFT, 30 * body * (1 - strike)).swing("lowerarm_l", FWD, mix(14 * body, 40, strike))
    p.swing("upperarm_r", BACK, 62 * arm * (1 - strike)).swing("upperarm_r", RIGHT, 24 * arm * (1 - strike))
    p.swing("upperarm_r", FWD, 100 * strike).swing("upperarm_r", RIGHT, 22 * strike).swing("lowerarm_r", FWD, mix(88 * arm, 6, strike))


def _windup_boss_lunge(p, f, n):
    # Up close: it sinks and coils (0.5 s), then springs, and the fist arrives with the last frame
    # (0.7 s). The game carries the body over those last 0.2 s (AGPShadow, the lunge's spring).
    x = f / max(1, n - 1)
    legs = ease(x / 0.45)
    body = ease((x - 0.04) / 0.5)
    arm = ease((x - 0.14) / 0.5)
    drive = ease((x - 0.70) / 0.26)
    strike = ease((x - 0.80) / 0.20)
    _coil_boss(p, legs, body, arm, drive, strike)


def _lunge_boss(p, f, n):
    # The strike lands on the first frame: the weight carries on through, then it gathers itself up
    # slowly. This is the moment to shoot it.
    through = hit(f / 14.0, 0.5) if f < 14 else 0.0
    up = ease((f - 9) / (n - 10.0))
    _coil_boss(p, 1 - up, 1 - up, 1 - up, 1 - up, 1 - up)
    p.swing("spine_01", FWD, 9 * through).twist("spine_02", 8 * through)
    p.swing("upperarm_r", LEFT, 14 * through).move("pelvis", DOWN * (0.02 * through))


def _windup_boss_held(p, f, n):
    # The held shot (1.25 s): nothing like the arm raised high. It turns side-on like a bowman, the left
    # arm out toward the player, and draws the Finger Gun back to its ear; and holds there, shaking
    # harder and harder. Only in the last tenth of a second does the gun arm snap out to aim.
    x = f / max(1, n - 1)
    draw = ease(x / 0.32)
    turn = ease(x / 0.26)
    out = back((x - 0.90) / 0.10, 1.0) if x > 0.90 else 0.0
    held = clamp01((x - 0.30) / 0.60) * (1 - out)
    shake = held * (math.sin(f * 2.3) + 0.6 * math.sin(f * 3.7 + 1.0))
    keep = draw * (1 - out)
    p.hand("r", "relaxed", 1 - draw).hand("r", "gun", draw).hand("l", "relaxed", 1 - 0.4 * draw)
    p.move("pelvis", DOWN * (0.05 * keep) + BACK * (0.03 * keep))
    p.swing("calf_l", BACK, 18 * keep).swing("calf_r", BACK, 18 * keep).swing("thigh_l", FWD, 10 * keep).swing("thigh_r", FWD, 8 * keep)
    p.twist("pelvis", 6 * turn * (1 - out)).twist("spine_02", mix(-34 * turn, 18, out) + 0.8 * shake)
    p.swing("spine_01", BACK, 5 * keep).twist("head", 26 * turn * (1 - out)).swing("head", RIGHT, 6 * keep)
    p.swing("upperarm_r", RIGHT, 74 * keep).swing("upperarm_r", FWD, 88 * out + 1.6 * shake)
    p.swing("lowerarm_r", FWD, 40 * keep + 1.5 * shake).swing("lowerarm_r", UP, 88 * keep)
    p.swing("upperarm_l", FWD, 80 * keep + 0.8 * shake).swing("upperarm_l", LEFT, 34 * keep).swing("lowerarm_l", FWD, 6 * keep)


def _sweep_pose(p, low, across, out):
    """The Boss's low sweep, shared by its wind-up and its strike: `low` sinks it right down, `across`
    winds the gun arm round to its left at knee height, `out` swings it flat across to the right."""
    p.hand("r", "relaxed", 1 - low).hand("r", "gun", low).hand("l", "relaxed")
    p.move("pelvis", DOWN * (0.27 * low) + BACK * (0.06 * low))
    p.swing("thigh_l", FWD, 62 * low).swing("calf_l", BACK, 76 * low)
    p.swing("thigh_r", FWD, 34 * low).swing("thigh_r", RIGHT, 26 * low).swing("calf_r", BACK, 92 * low)
    p.swing("spine_01", FWD, 30 * low).swing("spine_02", FWD, 12 * low)
    p.twist("spine_02", mix(30 * across, -26, out)).twist("spine_03", mix(16 * across, -14, out))
    p.twist("head", mix(-30 * across, 26, out)).swing("head", BACK, 34 * low)
    p.swing("upperarm_r", FWD, mix(52 * across, 40, out)).swing("upperarm_r", LEFT, mix(38 * across, 0, out)).swing("upperarm_r", RIGHT, 46 * out)
    p.swing("lowerarm_r", FWD, mix(24 * across, 6, out)).swing("lowerarm_r", LEFT, 20 * across * (1 - out))
    p.swing("upperarm_l", LEFT, 34 * low).swing("upperarm_l", BACK, 24 * low).swing("lowerarm_l", FWD, 20 * low)


def _windup_boss_sweep(p, f, n):
    # The low sweep (0.9 s): it drops almost to one knee and winds the Finger Gun round behind its
    # left side, level with the floor: the one attack that comes from below. Swings on the last frames.
    x = f / max(1, n - 1)
    _sweep_pose(p, ease(x / 0.45), ease((x - 0.10) / 0.55), ease((x - 0.86) / 0.22))


def _sweep_boss(p, f, n):
    # The rest of the swing, past the right side, and up again.
    x = f / max(1, n - 1)
    start = ease(0.14 / 0.22)  # where the wind-up left off
    out = start + (1 - start) * back(f / 3.0, 1.2) if f < 3 else 1.0
    up = ease((x - 0.42) / 0.58)
    _sweep_pose(p, 1 - up, 1 - up, out * (1 - up))


def _guard_boss(p, f, n):
    # The guard: the player's own block, planted. The left forearm snaps up across the face, the weight
    # drops and the Finger Gun waits at the hip. It holds the last frame.
    x = f / max(1, n - 1)
    arm = back(x / 0.8, 1.4)
    body = ease(x)
    p.hand("l", "relaxed", 1 - body).hand("l", "fist", body).hand("r", "relaxed", 1 - body).hand("r", "gun", body)
    p.move("pelvis", DOWN * (0.06 * body) + BACK * (0.04 * body))
    p.swing("thigh_l", FWD, 34 * body).swing("calf_l", BACK, 42 * body)
    p.swing("thigh_r", FWD, 6 * body).swing("calf_r", BACK, 52 * body)
    p.swing("spine_01", FWD, 12 * body).twist("spine_02", 12 * body).swing("head", FWD, 8 * body)
    p.swing("upperarm_l", FWD, 78 * arm).swing("upperarm_l", RIGHT, 34 * arm).swing("lowerarm_l", FWD, 104 * arm)
    p.swing("upperarm_r", BACK, 26 * body).swing("upperarm_r", RIGHT, 10 * body).swing("lowerarm_r", FWD, 84 * body)


def _stagger(p, f, n):
    # Rocked by a parry: the head snaps back first, the spine follows, the arms fly out late and
    # wobble, the knees give; everything recovers slowly.
    x = f / max(1, n - 1)
    head = hit(x, 0.35)
    body = hit(x, 0.5)
    arms = hit(x, 0.7) + 0.15 * math.sin(3 * math.pi * x) * (1 - x)
    knees = hit(x, 0.6)
    p.hand("l", "relaxed").hand("r", "relaxed")
    for finger in FINGERS[1:]:
        p.curl(finger, "l", -12 * arms).curl(finger, "r", -12 * arms)  # fingers splay with the shock
    p.swing("spine_01", BACK, 22 * body).swing("head", BACK, 25 * head).twist("head", 8 * head)
    p.swing("upperarm_l", LEFT, 40 * arms).swing("upperarm_r", RIGHT, 40 * arms)
    p.swing("lowerarm_l", FWD, 30 * arms).swing("lowerarm_r", FWD, 30 * arms)
    p.swing("calf_l", BACK, 20 * knees).swing("calf_r", BACK, 20 * knees)
    p.move("pelvis", DOWN * (0.05 * knees) + BACK * (0.04 * body))


def _defend(p, f, n):
    # The player's block and parry: the left forearm up across the face, a little past and back.
    a = back(f / max(1, n - 1), 1.6)
    grip = ease(f / max(1, n - 2))
    p.hand("l", "relaxed", 1 - grip).hand("l", "fist", grip).hand("r", "gun")
    p.swing("upperarm_l", FWD, 70 * a).swing("upperarm_l", RIGHT, 35 * a).swing("lowerarm_l", FWD, 100 * a)
    p.twist("spine_02", 10 * a)


def _point(p, f, n):
    # The player's Finger Gun aimed forward.
    a = back(f / max(1, n - 1), 1.3)
    p.hand("r", "gun").hand("l", "relaxed")
    p.swing("upperarm_r", FWD, 88 * a).swing("upperarm_r", LEFT, 8 * a)


def _reload(p, f, n):
    # The Shadow blows on its fingertip (section 6, 0.9 s): the Finger Gun raised to the face, the
    # head tipping toward it, a little shake as it blows, then back down.
    up = ease(window(f, n, 0.0, 0.35)) * ease(1 - window(f, n, 0.75, 1.0))
    head = ease(window(f, n, 0.1, 0.4)) * ease(1 - window(f, n, 0.7, 0.95))
    blow = math.sin(math.pi * window(f, n, 0.4, 0.7)) * math.sin(6 * math.pi * window(f, n, 0.4, 0.7))
    p.hand("r", "gun").hand("l", "relaxed")
    p.swing("upperarm_r", FWD, 45 * up).swing("upperarm_r", LEFT, 28 * up).swing("lowerarm_r", FWD, 125 * up)
    p.swing("hand_r", UP, 4 * blow)
    p.swing("head", FWD, 10 * head).twist("spine_02", 8 * up)


def _death(p, f, n):
    # The killing shot, 0.73 s. First the hit throws the body back: the head snaps, the chest
    # follows, the arms fling out late and the knees give (0 to 0.35). Then it buckles and folds
    # forward as it melts into ink (the game flattens it from 0.3 s): the knees go, then the spine,
    # the head drops last and the arms swing loose.
    x = f / max(1, n - 1)
    head = hit(window(f, n, 0.0, 0.4), 0.3)
    chest = hit(window(f, n, 0.0, 0.45), 0.45)
    fling = hit(window(f, n, 0.03, 0.55), 0.6)
    legs = back(window(f, n, 0.15, 0.75), 1.2)
    body = ease(window(f, n, 0.3, 0.9))
    drop = ease(window(f, n, 0.45, 1.0))
    arms = back(window(f, n, 0.35, 1.0), 2.0)
    p.hand("l", "relaxed").hand("r", "relaxed")
    for finger in FINGERS[1:]:
        p.curl(finger, "l", -14 * fling).curl(finger, "r", -14 * fling)  # the hands spring open with the hit
    p.swing("head", BACK, 32 * head).swing("spine_02", BACK, 18 * chest).swing("spine_01", BACK, 8 * chest)
    p.swing("upperarm_l", LEFT, 45 * fling).swing("upperarm_r", RIGHT, 45 * fling)
    p.swing("lowerarm_l", FWD, 25 * fling).swing("lowerarm_r", FWD, 25 * fling)
    p.swing("thigh_l", FWD, 40 * legs).swing("thigh_r", FWD, 35 * legs).swing("calf_l", BACK, 80 * legs).swing("calf_r", BACK, 75 * legs)
    p.move("pelvis", DOWN * (0.22 * legs) + BACK * (0.05 * chest))
    p.swing("spine_01", FWD, 35 * body).swing("spine_02", FWD, 15 * body).swing("head", FWD, 30 * drop)
    p.swing("upperarm_l", LEFT, 20 * arms).swing("upperarm_r", RIGHT, 20 * arms).swing("lowerarm_l", FWD, 20 * arms).swing("lowerarm_r", FWD, 20 * arms)
    p.twist("spine_02", 6 * chest * (1 - x))


def _transition(p, f, n):
    # The Boss at half health: arms flung wide, the whole body shuddering (a loop), each part on
    # its own tremor.
    t = f / n
    j = wave(t, 3)
    k = wave(t, 4, 0.3)
    p.hand("l", "gun").hand("r", "gun")
    p.swing("upperarm_l", LEFT, 55 + 6 * j).swing("upperarm_r", RIGHT, 55 - 6 * k).swing("lowerarm_l", FWD, 20 + 4 * k).swing("lowerarm_r", FWD, 20 + 4 * j)
    p.swing("spine_01", BACK, 14 + 3 * j).swing("head", BACK, 30 + 5 * k).twist("spine_02", 5 * j)
    p.swing("calf_l", BACK, 12).swing("calf_r", BACK, 12)
    p.move("pelvis", DOWN * (0.03 + 0.008 * k))


def _bounce(p, f, n):
    # In the air: knees tuck (fast, a touch past and back), arms rise for balance a beat later.
    legs = back(f / max(1, n - 1), 1.5)
    arms = ease(window(f, n, 0.2, 1.0))
    p.hand("l", "relaxed").hand("r", "gun")
    p.swing("thigh_l", FWD, 55 * legs).swing("thigh_r", FWD, 40 * legs).swing("calf_l", BACK, 85 * legs).swing("calf_r", BACK, 70 * legs)
    p.swing("upperarm_l", LEFT, 35 * arms).swing("upperarm_r", RIGHT, 25 * arms).swing("lowerarm_l", FWD, 30 * arms).swing("lowerarm_r", FWD, 30 * arms)
    p.swing("spine_01", FWD, 8 * legs)


# The aiming versions carry the Finger Gun level whichever way the legs go (the Green Eye shoots on
# the run; so does the player).

def _travel(fn, *args, **kwargs):
    return lambda p, f, n: fn(p, f / n, *args, **kwargs)


def _parry(p, f, n):
    # The parry snap: the left forearm whips outward across the body, sharper than the block.
    a = back(min(1.0, f / 2.0), 2.2)
    p.hand("l", "fist").hand("r", "gun")
    p.swing("upperarm_l", FWD, 75 * a).swing("upperarm_l", RIGHT, 20 * a).swing("lowerarm_l", FWD, 60 * a)
    p.twist("spine_02", -14 * a).swing("head", BACK, 4 * a)


def _hurt(p, f, n):
    # Hit: the head snaps back first, the chest follows, the left arm flinches up.
    x = f / max(1, n - 1)
    head = hit(x, 0.35)
    body = hit(x, 0.55)
    p.hand("l", "relaxed").hand("r", "gun")
    p.swing("spine_01", BACK, 12 * body).swing("spine_02", BACK, 8 * body).swing("head", BACK, 18 * head)
    p.swing("upperarm_l", LEFT, 15 * body).swing("lowerarm_l", FWD, 25 * body)
    p.move("pelvis", BACK * (0.02 * body))


# ---- First person: the hands only (the game moves the arms on springs) ----

def _fp_idle(p, f, n):
    # The Finger Gun held ready, the left hand loose; never quite still.
    t = f / n
    fingers_alive(p, "r", "gun", t, cycles=2)
    fingers_alive(p, "l", "relaxed", t, cycles=2)
    p.swing("hand_r", UP, 1.5 * wave(t, 2, 0.2)).swing("hand_l", UP, 1.5 * wave(t, 2, 0.7))


def _fp_shot(side):
    other = "l" if side == "r" else "r"

    def clip(p, f, n):
        # A shot: the thumb drops like a hammer and springs back, the index flicks up past straight
        # and settles, the wrist cocks a frame later.
        x = f / max(1, n - 1)
        hammer = max(0.0, ring(x * 1.3, 6.0, 10.0))
        flick = ring(x * 1.2)
        wrist = ring(max(0.0, x * 1.2 - 0.1))
        p.hand(side, "gun")
        p.curl("thumb", side, 38 * hammer)
        p.curl("index", side, -8 * flick)
        for k, finger in enumerate(("middle", "ring", "pinky")):
            p.curl(finger, side, -4 * ring(max(0.0, x * 1.2 - 0.05 * k)))  # the grip squeezes and lets go
        p.swing("hand_" + side, UP, 9 * wrist)
        p.hand(other, "gun")  # the other hand is hidden in first person; Rage holds both as guns
        return p
    return clip


def _fp_rage(p, f, n):
    # Shadow Rage: both hands are Hand Cannons.
    t = f / n
    fingers_alive(p, "r", "gun", t, cycles=2)
    fingers_alive(p, "l", "gun", t, cycles=2)
    p.swing("hand_r", UP, 1.5 * wave(t, 2, 0.2)).swing("hand_l", UP, 1.5 * wave(t, 2, 0.7))


def _fp_defend(p, f, n):
    # The left hand closes as the forearm comes up: the index first, the little finger last, the
    # thumb wrapping over them.
    for k, finger in enumerate(FINGERS[1:]):
        x = back(window(f, n, 0.08 * k, 0.7 + 0.08 * k), 1.3)
        p.curl(finger, "l", SHAPES["relaxed"][finger] * (1 - x) + SHAPES["fist"][finger] * x)
    x = ease(window(f, n, 0.05, 0.85))
    p.curl("thumb", "l", SHAPES["relaxed"]["thumb"] * (1 - x)).fold_thumb("l", x)
    p.swing("hand_l", UP, 6 * ease(f / max(1, n - 1)))
    p.hand("r", "gun")


CLIPS = {
    "Idle": (90, True, _idle),
    "Run": (GAIT_FRAMES, True, _run),
    "WindUpRed": (15, False, _windup_red),
    "LungeRed": (12, False, _lunge_red),
    "WindUpGreen": (18, False, _windup_green),
    "Shoot": (10, False, _shoot),
    "WindUpBoss": (22, False, _windup_boss),
    "WindUpBossTwin": (20, False, _windup_boss_twin),
    "Stagger": (24, False, _stagger),
    "Defend": (6, False, _defend),
    "Point": (6, False, _point),
    "Reload": (27, False, _reload),
    "Death": (22, False, _death),
    "Transition": (20, True, _transition),
    "Bounce": (8, False, _bounce),
    "StrafeLeft": (GAIT_FRAMES, True, _travel(sidestep, LEFT)),
    "StrafeRight": (GAIT_FRAMES, True, _travel(sidestep, RIGHT)),
    "RunShoot": (GAIT_FRAMES, True, _travel(run_cycle, 6, aim=True)),
    "Parry": (6, False, _parry),
    "Hurt": (9, False, _hurt),
    "Backpedal": (GAIT_FRAMES, True, _travel(backpedal)),
    "BackpedalShoot": (GAIT_FRAMES, True, _travel(backpedal, aim=True)),
    "StrafeLeftShoot": (GAIT_FRAMES, True, _travel(sidestep, LEFT, aim=True)),
    "StrafeRightShoot": (GAIT_FRAMES, True, _travel(sidestep, RIGHT, aim=True)),
    "FPIdle": (90, True, _fp_idle),
    "FPShootR": (8, False, _fp_shot("r")),
    "FPShootL": (8, False, _fp_shot("l")),
    "FPRage": (90, True, _fp_rage),
    "FPDefend": (5, False, _fp_defend),
    "WindUpBossLunge": (22, False, _windup_boss_lunge),
    "LungeBoss": (30, False, _lunge_boss),
    "WindUpBossHeld": (39, False, _windup_boss_held),
    "WindUpBossSweep": (28, False, _windup_boss_sweep),
    "SweepBoss": (18, False, _sweep_boss),
    "GuardBoss": (8, False, _guard_boss),
}


def _location_key(rig, bone, offset):
    """The pose-bone location for a move given in armature space (the pelvis's parent is unposed)."""
    rest = rig.data.bones[bone].matrix_local.to_3x3()
    return rest.inverted() @ offset


def make_actions(rig):
    """Creates one action per clip on rig. Returns {name: (action, frames)}."""
    rig.animation_data_create()
    for pb in rig.pose.bones:
        pb.rotation_mode = "QUATERNION"
    made = {}
    for name, (frames, loop, fn) in CLIPS.items():
        action = bpy.data.actions.new("AN_Shadow_" + name)
        action.use_fake_user = True
        rig.animation_data.action = action
        last = frames if loop else frames - 1
        for f in range(0, last + 1):
            pose = Pose(rig)
            fn(pose, f % frames, frames)
            for bone in BODY_BONES:
                pb = rig.pose.bones[bone]
                pb.rotation_quaternion = pose.q.get(bone, Quaternion())
                pb.keyframe_insert("rotation_quaternion", frame=f)
            for bone in MOVING_BONES:
                pb = rig.pose.bones[bone]
                pb.location = _location_key(rig, bone, pose.loc.get(bone, Vector()))
                pb.keyframe_insert("location", frame=f)
        made[name] = (action, last)
    rig.animation_data.action = None
    for bone in MOVING_BONES:
        rig.pose.bones[bone].location = (0, 0, 0)
    return made


def pose_at(rig, name, frame):
    """Poses rig at a clip's frame (for review renders)."""
    frames, _, fn = CLIPS[name]
    pose = Pose(rig)
    fn(pose, frame, frames)
    for pb in rig.pose.bones:
        pb.rotation_mode = "QUATERNION"
        pb.rotation_quaternion = pose.q.get(pb.name, Quaternion())
        pb.location = _location_key(rig, pb.name, pose.loc[pb.name]) if pb.name in pose.loc else Vector()
    bpy.context.view_layer.update()
