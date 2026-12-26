"""The tools every one of the Shadow's animation clips is made with. Copyright 2026-2027 Cinqic. All rights reserved.

Used by build_shadow.py. Poses are written as plain intentions: a bone "swings" toward a direction
(forward, up, out) by some degrees, measured from its rest direction, so a clip reads like a
description of the movement. MPFB humans face -Y: forward is -Y, up +Z, the character's left +X.
Loops repeat their first frame at the end.

The body's clips are recorded performances since 2026-12-26 (shadow_clips.py, shadow_mocap.py). What is left
here are the tools they share (a Pose, hand shapes, timing curves) and make_actions, which keys everything.
The player's own arms (FP*) are posed in shadow_hands.py.
"""
import math

import bpy
from mathutils import Quaternion, Vector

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
    "open": {"thumb": -6, "index": 0, "middle": 3, "ring": 5, "pinky": 4},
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


# ---- Travelling ----
#
# Each foot is held to the floor while it carries weight and goes back at one steady speed, and the game
# plays the clip at body speed over that speed: no skating. The left foot lands at a quarter of the loop
# and the right at three quarters in every clip, so the game can cross from one to another mid-stride and
# time the footstep sounds.
# speed: the planted foot's, m/s at rate 1 (GPCore/GPGait.h has the same numbers in cm/s). seconds: one stride.
GAITS = {
    "run": {"speed": 6.5, "seconds": 32 / 60},
    "back": {"speed": 4.4, "seconds": 32 / 60},
    "side": {"speed": 6.0, "seconds": 32 / 60},
    # The player's own legs, whichever way: longer strides, three metres to a step, so the feet land heavily
    # instead of pattering.
    "long": {"speed": 9.5, "seconds": 38 / 60},
}


def clips():
    """name: (frames, loops, frames a second, function(pose, frame))."""
    import shadow_clips
    import shadow_hands
    made = {}
    for name, (clip, loop) in shadow_clips.BODY.items():
        made[name] = (clip.frames, loop, 60, lambda p, f, clip=clip: clip.pose(p, f / 60.0))
    made.update(shadow_hands.clips())
    return made


def _location_key(rig, bone, offset):
    """The pose-bone location for a move given in armature space (the pelvis's parent is unposed)."""
    rest = rig.data.bones[bone].matrix_local.to_3x3()
    return rest.inverted() @ offset


def _steady(poses, loop):
    """Takes the tremble of the recording out of a clip (a frame's worth of smoothing); the first and the last
    frame stay as they are, since the game times strikes to them. poses: [(quaternions, locations)]."""
    n = len(poses)
    weights = ((-2, 1), (-1, 4), (0, 6), (1, 4), (2, 1))
    made = []
    for f in range(n):
        room = 2 if loop else min(2, f, n - 1 - f)
        turns, places = {}, {}
        for step, weight in weights:
            if abs(step) > room:
                continue
            q, loc = poses[(f + step) % n]
            for bone, value in q.items():
                if bone in turns:
                    turns[bone] = turns[bone] + (value if turns[bone].dot(value) >= 0 else -value) * weight
                else:
                    turns[bone] = value * weight
            for bone, value in loc.items():
                places[bone] = places.get(bone, Vector()) + value * weight
        total = sum(w for step, w in weights if abs(step) <= room)
        made.append(({bone: q.normalized() for bone, q in turns.items()}, {bone: v / total for bone, v in places.items()}))
    return made


def make_actions(rig):
    """Creates one action per clip on rig. Returns {name: (action, last frame, frames a second)}."""
    import shadow_clips
    rig.animation_data_create()
    for pb in rig.pose.bones:
        pb.rotation_mode = "QUATERNION"
    made = {}
    for name, (frames, loop, fps, fn) in clips().items():
        action = bpy.data.actions.new("AN_Shadow_" + name)
        action.use_fake_user = True
        rig.animation_data.action = action
        last = frames if loop else frames - 1
        before, poses = {}, []
        for f in range(0, frames):
            pose = Pose(rig)
            fn(pose, f)
            poses.append((pose.q, pose.loc))
        if name in shadow_clips.BODY and not hasattr(shadow_clips.BODY[name][0], "way"):  # a stride's feet are exact
            poses = _steady(poses, loop)
        for f in range(0, last + 1):
            pose = Pose(rig)
            pose.q, pose.loc = poses[f % frames]
            for bone in BODY_BONES:
                pb = rig.pose.bones[bone]
                q = pose.q.get(bone, Quaternion())
                if bone in before and before[bone].dot(q) < 0:
                    q = -q  # the short way round, so nothing spins between two keys
                before[bone] = pb.rotation_quaternion = q
                pb.keyframe_insert("rotation_quaternion", frame=f)
            for bone in MOVING_BONES:
                pb = rig.pose.bones[bone]
                pb.location = _location_key(rig, bone, pose.loc.get(bone, Vector()))
                pb.keyframe_insert("location", frame=f)
        made[name] = (action, last, fps)
    rig.animation_data.action = None
    for bone in MOVING_BONES:
        rig.pose.bones[bone].location = (0, 0, 0)
    return made


def pose_at(rig, name, frame):
    """Poses rig at a clip's frame (for review renders)."""
    pose = Pose(rig)
    clips()[name][3](pose, frame)
    for pb in rig.pose.bones:
        pb.rotation_mode = "QUATERNION"
        pb.rotation_quaternion = pose.q.get(pb.name, Quaternion())
        pb.location = _location_key(rig, pb.name, pose.loc[pb.name]) if pb.name in pose.loc else Vector()
    bpy.context.view_layer.update()


def foot_speeds(rig):
    """Measures each travelling clip as it will be played: the ball of the foot's speed over the floor while
    it is down (cm/s), and the most it strays from that. build_shadow.py writes them to shadow_report.json."""
    import shadow_clips
    speeds = {}
    for name, (clip, _) in shadow_clips.BODY.items():
        if not hasattr(clip, "way"):
            continue
        n, steps = clip.frames, []
        path = {"l": [], "r": []}
        for f in range(n):
            pose_at(rig, name, f)
            for side in path:
                path[side].append(rig.pose.bones["ball_" + side].head.copy())
        for side in path:
            lands, held = clip.held[side]
            first = lands + int(round(0.25 * n))
            for f in range(first, first + held):
                d = path[side][(f + 1) % n] - path[side][f % n]
                steps.append(math.hypot(d.x, d.y) * 60 * 100)
        speeds[name] = (sum(steps) / len(steps), max(abs(v - sum(steps) / len(steps)) for v in steps))
    return speeds
