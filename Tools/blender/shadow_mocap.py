"""Puts recorded human performances on the Shadow's skeleton. Copyright 2026-2027 Cinqic. All rights reserved.

Used by shadow_anim.py for every clip whose body is a performance. The recordings are fetched once by
Tools/art/get_mocap.py (ACCAD and 100STYLE, CC BY; CMU, free to use) and read by mocap.py.

How a frame is fitted:
- Each bone takes the turn the performer's joint made away from standing at rest, so a hip drives and a
  shoulder follows exactly as they did, whatever the length of their limbs.
- The hips travel as the performer's did, scaled by leg length. The legs are then solved again so each foot
  comes down where theirs did: the floor carries the weight.
- `Act` cuts the moments wanted out of a take and gives each its time in the clip, so a blow lands on the
  very frame the game has always landed it.
- `Cycle` makes a loop of one stride: the feet are pinned to the floor while they bear weight and land at a
  quarter and at three quarters of the loop, as the game expects.
"""
import math
import os

import numpy as np
from mathutils import Matrix, Quaternion, Vector

import mocap

WORK = os.path.join(os.environ.get("GP_STORAGE", "/media/cinqic/Cinqic Storage/GunParry"), "downloads", "mocap")
FPS = 60
SIDES = ("l", "r")
MIRROR = np.diag((-1.0, 1.0, 1.0))
CHAIN = ("pelvis", "spine_01", "spine_02", "spine_03", "neck_01", "head")
_takes = {}


def take(name):
    """A recording by its file name, measured against its own performer at rest."""
    if name in _takes:
        return _takes[name]
    if name.startswith(("Male", "Female")):
        who = name.split("_")[0]
        path = os.path.join(WORK, "accad", who + "_bvh")
        path = next(os.path.join(d, name + ".bvh") for d, _, files in os.walk(path) if name + ".bvh" in files)
        stand = {"Male1": "Male1_A1_Stand", "Male2": "Male2_A1_Stand", "Female1": "Female1_A01_Stand"}[who]
        made = mocap.Take(path, 0.01, 0 if name == stand else (take(stand), 0))
    elif name[0].isdigit():
        made = mocap.Take(os.path.join(WORK, "cmu", "bvh", name + ".bvh"), 0.0564, 0)
    else:
        made = mocap.Take(os.path.join(WORK, "style", name + ".bvh"), 0.01, "zero")
    _takes[name] = made
    return made


# ---- Small tools ----

def quat(m):
    return Matrix(m.tolist()).to_quaternion()


def align(a, b):
    """The smallest turn that carries direction a onto b."""
    return Vector(a).rotation_difference(Vector(b))


def smooth(x):
    x = min(1.0, max(0.0, x))
    return x * x * (3 - 2 * x)


def monotone(times, frames, t, settle=False):
    """The source frame at clip time t: through every (time, frame) pair, never running backwards, and
    without a jolt in speed at any of them (Fritsch and Carlson's cubic). settle: it comes to rest at the last."""
    n = len(times)
    if t <= times[0]:
        return frames[0]
    if t >= times[-1]:
        return frames[-1]
    d = [(frames[i + 1] - frames[i]) / (times[i + 1] - times[i]) for i in range(n - 1)]
    m = [d[0]] + [0.0 if d[i - 1] * d[i] <= 0 else 2 * d[i - 1] * d[i] / (d[i - 1] + d[i]) for i in range(1, n - 1)] + [0.0 if settle else d[-1]]
    i = next(k for k in range(n - 1) if t <= times[k + 1])
    h = times[i + 1] - times[i]
    u = (t - times[i]) / h
    return ((2 * u ** 3 - 3 * u ** 2 + 1) * frames[i] + (u ** 3 - 2 * u ** 2 + u) * h * m[i]
            + (3 * u ** 2 - 2 * u ** 3) * frames[i + 1] + (u ** 3 - u ** 2) * h * m[i + 1])


# ---- One performer, one moment ----

class Moment:
    """How the performer stands at a (fractional) frame, seen as facing -Y with `heading` taken away, and
    left and right swapped when mirrored: turns from rest per joint, and places in metres."""

    def __init__(self, t, frame, heading, mirrored, origin):
        lo = int(math.floor(min(max(frame, 0), t.frames - 1)))
        hi = min(lo + 1, t.frames - 1)
        x = min(max(frame, 0), t.frames - 1) - lo
        back = mocap.yaw(-heading)
        self.turn, self.at = {}, {}
        for k in t.turn:
            a, b = back @ t.turn[k][lo], back @ t.turn[k][hi]
            p = back @ ((1 - x) * t.at[k][lo] + x * t.at[k][hi] - origin)
            if mirrored:
                a, b, p = MIRROR @ a @ MIRROR, MIRROR @ b @ MIRROR, MIRROR @ p
                k = k[:-1] + {"l": "r", "r": "l"}[k[-1]] if k[-2:] in ("_l", "_r") else k
            self.turn[k] = quat(a).slerp(quat(b), x)
            self.at[k] = Vector(p)


class Fit:
    """The Shadow's bones, and how a performer's rest lies on them."""

    LIMBS = (("upperarm", "lowerarm"), ("lowerarm", "hand"), ("thigh", "calf"), ("calf", "foot"))

    def __init__(self, rig, t, mirrored=False):
        self.bones, self.t, self.mirrored = rig.data.bones, t, mirrored
        b = self.bones
        self.size = ((b["calf_l"].head_local - b["thigh_l"].head_local).length + (b["foot_l"].head_local - b["calf_l"].head_local).length) / t.leg()
        self.lean = {}
        for side in SIDES:
            other = {"l": "r", "r": "l"}[side] if mirrored else side
            for upper, lower in self.LIMBS:
                theirs = t.rest_dir(upper + "_" + other, lower + "_" + other)
                if mirrored:
                    theirs = MIRROR @ theirs
                ours = (b[lower + "_" + side].head_local - b[upper + "_" + side].head_local).normalized()
                self.lean[upper + "_" + side] = align(ours, theirs)
        source, f = t.rest
        self.rest_ankle = {s: float(source.at["foot_" + s][f][2]) for s in SIDES}
        self.rest_hip = float(source.at["pelvis"][f][2])
        self.floor = min(float(source.at["ball_" + s][f][2]) for s in SIDES)

    def turns(self, m):
        """Every bone's turn from its rest, in the character's space."""
        d = {"pelvis": m.turn["pelvis"], "spine_03": m.turn["chest"], "head": m.turn["head"]}
        d["spine_01"] = d["pelvis"].slerp(d["spine_03"], 0.35)
        d["spine_02"] = d["pelvis"].slerp(d["spine_03"], 0.7)
        d["neck_01"] = d["spine_03"].slerp(d["head"], 0.5)
        for s in SIDES:
            d["clavicle_" + s] = m.turn["clavicle_" + s]
            for k in ("upperarm", "lowerarm", "thigh", "calf"):
                d[k + "_" + s] = m.turn[k + "_" + s] @ self.lean[k + "_" + s]
            d["hand_" + s] = m.turn["hand_" + s] @ self.lean["lowerarm_" + s]
            d["foot_" + s] = m.turn["foot_" + s]
            d["ball_" + s] = m.turn["ball_" + s]
        return d

    def hips(self, m):
        """Where the hips are: over the origin of the clip, at the performer's height scaled to ours."""
        rest = self.bones["pelvis"].head_local
        p = m.at["pelvis"] * self.size
        return Vector((rest.x + p.x, rest.y + p.y, rest.z + (m.at["pelvis"].z - self.rest_hip) * self.size))

    def ankle(self, m, side):
        """Where a foot is, the same way."""
        rest = self.bones["foot_" + side].head_local
        other = {"l": "r", "r": "l"}[side] if self.mirrored else side
        p = (m.at["foot_" + side] - m.at["pelvis"]) * self.size
        hips = self.hips(m)
        return Vector((hips.x + p.x, hips.y + p.y, rest.z + (m.at["foot_" + side].z - self.rest_ankle[other]) * self.size))


def joint(bones, d, hips, bone):
    """A joint's place, given every bone's turn: walks up to the hips."""
    path = [bones[bone]]
    while path[-1].name != "pelvis":
        path.append(path[-1].parent)
    p = hips.copy()
    for child in reversed(path[:-1]):
        p += d[child.parent.name] @ (child.head_local - child.parent.head_local)
    return p


def reach(bones, d, hips, upper, lower, end, goal, stretch=0.998):
    """Turns two bones of a limb so its end comes to goal; the elbow or knee keeps to the side it was on."""
    top = joint(bones, d, hips, upper)
    a = (bones[lower].head_local - bones[upper].head_local).length
    b = (bones[end].head_local - bones[lower].head_local).length
    way = goal - top
    far = min(max(way.length, abs(a - b) + 0.03), stretch * (a + b))
    along = way.normalized()
    old_1 = d[upper] @ (bones[lower].head_local - bones[upper].head_local).normalized()
    old_2 = d[lower] @ (bones[end].head_local - bones[lower].head_local).normalized()
    out = old_1 * a - along * (old_1 * a).dot(along)
    if upper.startswith("thigh"):
        # A knee only ever bends forward: one that would turn back is led round to the way the hips face.
        ahead = d["pelvis"] @ Vector((0, -1, 0))
        ahead = ahead - along * ahead.dot(along)
        # With the thigh straight out ahead there is no telling: then it stays as the performer had it.
        sure = smooth((ahead.length - 0.25) / 0.4)
        ahead.normalize()
        straight = smooth(1 - out.length / (0.35 * a))  # nor does a straight leg say which way it will bend
        out = out.normalized() if out.length > 1e-4 else ahead.copy()
        out = out.lerp(ahead, sure * max(straight, smooth((0.45 - out.dot(ahead)) / 0.7)))
    if out.length < 1e-4:
        out = Vector((0, -1, 0)) - along * Vector((0, -1, 0)).dot(along)
    cos = (a * a + far * far - b * b) / (2 * a * far)
    mid = along * (a * cos) + out.normalized() * (a * math.sqrt(max(0.0, 1 - cos * cos)))
    d[upper] = align(old_1, mid) @ d[upper]
    d[lower] = align(old_2, along * far - mid) @ d[lower]


def stand(bones, d, side, ankle, lay_flat=True):
    """Where an ankle has to be for its foot to stand on the floor and not in it. A foot down on its heel alone
    with the toes in the air is laid flat; one up on its toes is left so."""
    foot = bones["foot_" + side].head_local
    ball, heel = bones["ball_" + side].head_local - foot, Vector((0, 0.05, -foot.z))
    turn = d["foot_" + side]
    toes, back = (ankle + turn @ ball).z - (foot + ball).z, (ankle + turn @ heel).z
    flat = smooth(1 - back / 0.08) * smooth((toes - back) / 0.04) * 0.9 if lay_flat else 0.0
    if flat > 0:
        ahead = turn @ Vector((0, -1, 0))
        level = Quaternion((0, 0, 1), math.atan2(ahead.x, -ahead.y))
        stays = ankle + turn @ heel
        level = level if turn.dot(level) >= 0 else -level
        d["ball_" + side] = d["ball_" + side].slerp(level if d["ball_" + side].dot(level) >= 0 else -level, flat)
        turn = d["foot_" + side] = turn.slerp(level, flat)
        ankle = stays - turn @ heel
    under = min((ankle + turn @ ball).z - (foot + ball).z, (ankle + turn @ heel).z)
    return ankle - Vector((0, 0, under)) if under < 0 else ankle


def rest_hand(bones, d, hips, side):
    """A hand that would go into the floor comes to rest on it: the arm folds, and the palm lies down."""
    wrist = joint(bones, d, hips, "hand_" + side)
    if wrist.z > 0.30:
        return
    goal = wrist.copy()
    goal.z = 0.07 + 0.23 * math.exp((wrist.z - 0.30) / 0.23) - 0.23 * math.exp(-0.30 / 0.23) if wrist.z > 0 else 0.07
    reach(bones, d, hips, "upperarm_" + side, "lowerarm_" + side, "hand_" + side, goal)
    fingers = d["hand_" + side] @ (bones["middle_01_" + side].head_local - bones["hand_" + side].head_local).normalized()
    most = max(-1.0, -(goal.z - 0.02) / 0.20)  # a hand is 20 cm long
    if fingers.z < most:
        flat = Vector((fingers.x, fingers.y, 0))
        flat = flat.normalized() if flat.length > 0.05 else Vector((0, -1, 0))
        to = flat * math.sqrt(1 - most * most) + Vector((0, 0, most))
        d["hand_" + side] = align(fingers, to) @ d["hand_" + side]


def lay(p, d, hips):
    """Writes the turns into a Pose (shadow_anim.py): each bone's own, relative to its parent's."""
    bones = p.rig.data.bones
    for name, turned in d.items():
        rest = bones[name].matrix_local.to_quaternion()
        parent = bones[name].parent
        above = d.get(parent.name, Quaternion()) if parent else Quaternion()
        p.q[name] = (rest.inverted() @ above.inverted() @ turned @ rest).normalized()
    p.loc["pelvis"] = hips - bones["pelvis"].head_local


# ---- Clips ----

class Act:
    """Moments of a take, each at its time in the clip: marks = ((seconds, frame), ...).

    face: (joint, frame): that joint, seen from the hips at that frame, points straight ahead (a fist as it
    lands); or a frame alone: the head looks straight ahead then. turn: degrees more to the left.
    stay: how much of the hips' travel over the floor to keep (the game moves the body itself).
    home: the clip eases back over its start by its end. sink: metres lower throughout.
    over(p, d, hips, seconds): changes the pose before it is laid (an arm that aims, a hand that opens).
    after(p, seconds): adds to it afterwards, as the hand-made clips do.
    legs: another Act whose hips and legs carry this one's chest, arms and head.
    gather: how far (0..1) feet that the performer had out ahead or behind are brought under the hips.
    settle: the performance comes to rest at the clip's end, for a pose that is then held.
    steer: ((seconds, degrees), ...): turned this much to the left as it goes, for a performer who ended side on.
    free: in the air: the legs go where over() puts the hips, and only the floor stops them.
    """

    def __init__(self, name, marks, face=None, turn=0.0, mirrored=False, stay=1.0, sink=0.0, anchor=None, over=None, after=None, hands=("relaxed", "relaxed"),
                 legs=None, gather=0.0, settle=False, steer=None, free=False):
        self.legs, self.gather, self.settle, self.steer, self.free = legs, gather, settle, steer, free
        self.name, self.marks, self.face, self.extra, self.mirrored = name, marks, face, turn, mirrored
        self.stay, self.sink, self.anchor, self.over, self.after, self.hands = stay, sink, anchor, over, after, hands
        self.seconds = marks[-1][0]
        self.frames = int(round(self.seconds * FPS)) + 1
        self.fit = None

    def prepare(self, rig):
        t = take(self.name)
        self.fit = Fit(rig, t, self.mirrored)
        face = self.face if self.face is not None else self.marks[-1][1]
        if isinstance(face, tuple):
            v = t.at[face[0]][face[1]] - t.at["pelvis"][face[1]]
        else:
            v = t.turn["head"][face] @ np.array((0.0, -1.0, 0.0))
        self.heading = math.atan2(v[0], -v[1]) + math.radians(self.extra)
        f = self.marks[0][1] if self.anchor is None else self.anchor
        self.origin = np.array((*t.at["pelvis"][int(f)][:2], 0.0))
        times, frames = [m[0] for m in self.marks], [m[1] for m in self.marks]
        self.frame = lambda s: monotone(times, frames, s, self.settle)
        # The lowest the performer's sole ever is stands for the floor: some studios' floors were not at zero.
        used = range(int(min(frames)), int(max(frames)) + 1)
        soles = min(min(float(t.at["ball_" + s][q][2]) for q in used) for s in SIDES)
        self.lift = max(-0.06, min(0.06, self.fit.floor - soles)) * self.fit.size

    def perform(self, rig, seconds):
        """The performance itself: every bone's turn, the hips, and where the ankles go."""
        if self.fit is None:
            self.prepare(rig)
        m = Moment(self.fit.t, self.frame(seconds), self.heading, self.mirrored, self.origin)
        d, hips = self.fit.turns(m), self.fit.hips(m)
        feet = {s: self.fit.ankle(m, s) for s in SIDES}
        rest = rig.data.bones["pelvis"].head_local
        gone = Vector((hips.x - rest.x, hips.y - rest.y, 0)) * (1 - self.stay)
        up = Vector((0, 0, self.lift))
        hips = hips - gone + up
        hips.z -= self.sink
        feet = {s: v - gone + up for s, v in feet.items()}
        if self.gather:
            out = (feet["l"].y + feet["r"].y) / 2 - hips.y
            for s in SIDES:
                feet[s].y -= self.gather * out
        if self.steer:
            q = Quaternion((0, 0, 1), math.radians(monotone([m[0] for m in self.steer], [m[1] for m in self.steer], seconds, True)))
            for k in d:
                d[k] = q @ d[k]
            feet = {s: hips + q @ (v - hips) for s, v in feet.items()}
        return d, hips, feet

    def pose(self, p, seconds):
        bones = p.rig.data.bones
        d, hips, feet = self.perform(p.rig, seconds)
        if self.legs:
            low, hips, feet = self.legs.perform(p.rig, min(seconds, self.legs.seconds))
            for k in d:
                if k.startswith(("pelvis", "thigh", "calf", "foot", "ball")):
                    d[k] = low[k]
            d["spine_01"] = d["pelvis"].slerp(d["spine_03"], 0.35)
            d["spine_02"] = d["pelvis"].slerp(d["spine_03"], 0.7)
        if self.over:
            hips = self.over(p, d, hips, seconds) or hips
        # The legs last: however the hips were moved, the feet are where the performer's were, on the floor.
        for s in SIDES:
            want = joint(bones, d, hips, "foot_" + s) if self.free else feet[s]
            goal = stand(bones, d, s, want, not self.free)
            if not self.free or (goal - want).length > 1e-5:
                reach(bones, d, hips, "thigh_" + s, "calf_" + s, "foot_" + s, goal)
            rest_hand(bones, d, hips, s)
        lay(p, d, hips)
        for s, shape in zip(SIDES, self.hands):
            if callable(shape):
                shape(p, s, seconds)
            elif shape:
                p.hand(s, shape)
        if self.after:
            self.after(p, seconds)


class Cycle:
    """A loop of one stride (two steps) from a take that runs in a line: start, end = the frames on which the
    left foot lands, and lands again. way: where it travels (0 ahead, 90 to the left, 180 back, degrees).

    square: running one way and looking another: degrees each part is still turned toward the way of travel
    (hips, three spine bones, head), the rest of the turn taken out from the hips up.
    speed: metres a second over the floor at rate 1. The performer's stride is stretched along the way to
    reach it in the clip's own time; the feet are then pinned while they carry weight.
    """

    def __init__(self, name, start, end, speed, seconds, way=0.0, mirrored=False, turn=0.0, sink=0.0, narrow=1.0, down=None, lean=0.0, square=None, over=None, after=None, hands=("relaxed", "relaxed")):
        self.square = square
        self.name, self.start, self.end, self.speed, self.seconds, self.way, self.mirrored = name, start, end, speed, seconds, way, mirrored
        self.extra, self.sink, self.narrow, self.down, self.lean, self.over, self.after, self.hands = turn, sink, narrow, down, lean, over, after, hands
        self.frames = int(round(seconds * FPS))
        self.fit = None

    def prepare(self, rig):
        t = take(self.name)
        self.fit = Fit(rig, t, self.mirrored)
        a, b = self.start, self.end
        run = t.at["pelvis"][b] - t.at["pelvis"][a]
        path = math.atan2(run[0], -run[1])  # 0 is -Y, counter-clockwise from above: to the performer's left
        # Worked out travelling straight ahead (or straight back), then turned to the way it goes.
        base = 180.0 if abs(self.way) == 180.0 else 0.0
        self.heading = path - math.radians(base) * (-1 if self.mirrored else 1) + math.radians(self.extra)
        n = self.frames
        side = {"l": "r", "r": "l"} if self.mirrored else {"l": "l", "r": "r"}
        # When the other foot lands, so that it can be moved to exactly half a loop later.
        lands = self._landing(t, side["r"], a, b)
        dirs = Vector((math.sin(math.radians(self.way)), -math.cos(math.radians(self.way)), 0))
        self.dirs = dirs
        rows = []
        for i in range(n + 1):
            u = i / n  # 0: the left foot lands
            f = a + (lands - a) * (u / 0.5) if u <= 0.5 else lands + (b - lands) * ((u - 0.5) / 0.5)
            origin = t.at["pelvis"][a] + (t.at["pelvis"][b] - t.at["pelvis"][a]) * ((f - a) / (b - a))
            m = Moment(t, f, self.heading, self.mirrored, np.array((origin[0], origin[1], 0.0)))
            d, hips = self.fit.turns(m), self.fit.hips(m)
            rows.append([d, hips, {s: self.fit.ankle(m, s) - hips for s in SIDES}])
        # The last frame has to be the first: what it misses by is shared out over the loop.
        first, last = rows[0], rows[-1]
        miss = {k: (last[0][k].inverted() @ first[0][k]) for k in first[0]}
        for i, row in enumerate(rows):
            x = i / n
            for k in row[0]:
                row[0][k] = (row[0][k] @ Quaternion().slerp(miss[k] if miss[k].w >= 0 else -miss[k], x)).normalized()
            row[1] = row[1] + (first[1] - last[1]) * x
            for s in SIDES:
                row[2][s] = row[2][s] + (first[2][s] - last[2][s]) * x
        rows = rows[:n]
        # Nobody's left step is quite their right: each is averaged with the mirror of the other.
        for i in range(n // 2):
            even = self._between(rows[i], self._mirror(rows[i + n // 2]))
            rows[i], rows[i + n // 2] = even, self._mirror(even)
        if base != self.way:
            q = Quaternion((0, 0, 1), math.radians(self.way))
            rest = rig.data.bones["pelvis"].head_local
            for row in rows:
                for k in row[0]:
                    row[0][k] = q @ row[0][k]
                row[1] = rest + q @ (row[1] - rest)
                row[2] = {s: q @ v for s, v in row[2].items()}
                if self.square:
                    self._square(row[0])
        self.rows = self._round(rows)
        self._pin(rig)
        self._rise(rig)

    @staticmethod
    def _round(rows):
        """Takes the tremble of a 30 or 120 Hz recording out of a loop: each frame with a little of its neighbours."""
        n, weights = len(rows), ((-2, 0.06), (-1, 0.24), (0, 0.4), (1, 0.24), (2, 0.06))
        made = []
        for i in range(n):
            turns = {}
            for k, here in rows[i][0].items():
                total = Quaternion((0, 0, 0, 0))
                for step, w in weights:
                    q = rows[(i + step) % n][0][k]
                    total = total + (q if q.dot(here) >= 0 else -q) * w
                turns[k] = total.normalized()
            hips = sum((rows[(i + step) % n][1] * w for step, w in weights), Vector())
            made.append([turns, hips, rows[i][2]])
        return made

    def _leg(self, bones, i):
        """The body of frame i as it will be laid, down to the hips and feet."""
        d, hips, _ = self.rows[i]
        return {k: v.copy() for k, v in d.items()}, hips.copy() - Vector((0, 0, self.sink))

    def _rise(self, rig):
        """How far each heel has to come up (degrees) for the leg to reach its foot's path, eased over the loop."""
        n, bones = self.frames, rig.data.bones
        self.heels = {}
        for s in SIDES:
            need = []
            for i in range(n):
                d, hips = self._leg(bones, i)
                top = joint(bones, d, hips, "thigh_" + s)
                a = 0.99 * ((bones["calf_" + s].head_local - bones["thigh_" + s].head_local).length + (bones["foot_" + s].head_local - bones["calf_" + s].head_local).length)
                lo, hi = 0.0, 60.0
                if (self._ankle(bones, d, s, i, 0.0, hips) - top).length <= a:
                    need.append(0.0)
                    continue
                for _ in range(14):
                    mid = (lo + hi) / 2
                    if (self._ankle(bones, dict(d), s, i, mid, hips) - top).length <= a:
                        hi = mid
                    else:
                        lo = mid
                need.append(hi)
            wide = [max(need[(i + k) % n] for k in (-1, 0, 1)) for i in range(n)]
            self.heels[s] = [sum(wide[(i + k) % n] * w for k, w in ((-2, 0.1), (-1, 0.24), (0, 0.32), (1, 0.24), (2, 0.1))) for i in range(n)]

    def _ankle(self, bones, d, s, i, heel, hips):
        """The ankle over the ball of the foot with the heel this many degrees up; behind a body it comes up over
        the toes, ahead of it the foot tips back on to the heel."""
        d["foot_" + s] = d["foot_" + s].copy()
        if heel:
            behind = smooth((self.feet[s][i].y - hips.y) / 0.3 + 0.5)
            d["foot_" + s] = Quaternion((1, 0, 0), math.radians(heel * (behind - 0.6 * (1 - behind)))) @ d["foot_" + s]
        return self.feet[s][i] - d["foot_" + s] @ (bones["ball_" + s].head_local - bones["foot_" + s].head_local)

    @staticmethod
    def _mirror(row):
        flip = lambda k: k[:-1] + {"l": "r", "r": "l"}[k[-1]] if k[-2:] in ("_l", "_r") else k
        over = lambda v: Vector((-v.x, v.y, v.z))
        return [{flip(k): Quaternion((q.w, q.x, -q.y, -q.z)) for k, q in row[0].items()}, over(row[1]), {"l": over(row[2]["r"]), "r": over(row[2]["l"])}]

    @staticmethod
    def _between(a, b):
        return [{k: a[0][k].slerp(b[0][k] if a[0][k].dot(b[0][k]) >= 0 else -b[0][k], 0.5) for k in a[0]}, a[1].lerp(b[1], 0.5), {s: a[2][s].lerp(b[2][s], 0.5) for s in SIDES}]

    def _square(self, d):
        hips, low, mid, chest, head = (Quaternion((0, 0, 1), math.radians(left - self.way if self.way > 0 else -left - self.way)) for left in self.square)
        for k in d:
            part = k.rsplit("_", 1)[0]
            by = {"spine_01": low, "spine_02": mid, "spine_03": chest, "neck_01": chest.slerp(head, 0.5), "head": head}.get(k)
            d[k] = (by or (hips if part in ("pelvis", "thigh", "calf", "foot", "ball") else chest)) @ d[k]

    @staticmethod
    def _landing(t, side, a, b):
        """The frame in the middle of the stride where this foot comes down: where it reaches furthest along the run."""
        way = t.at["pelvis"][b] - t.at["pelvis"][a]
        way = way / np.linalg.norm(way)
        ahead = [float((t.at["ball_" + side][q] - t.at["pelvis"][q]) @ way) for q in range(a, b + 1)]
        lo, hi = int(0.25 * (b - a)), int(0.75 * (b - a))
        return a + lo + int(np.argmax(ahead[lo:hi]))

    def _pin(self, rig):
        """The feet: stretched along the way to match the speed, and held to the floor while they carry weight."""
        n, bones = self.frames, rig.data.bones
        ball = {s: bones["ball_" + s].head_local for s in SIDES}
        foot = {s: bones["foot_" + s].head_local for s in SIDES}
        step = self.dirs * (-self.speed / FPS)  # a planted foot's move in one frame
        self.feet, self.held = {}, {}
        paths, shares, middles = {}, [], []
        for s, lands in (("l", 0.0), ("r", 0.5)):
            # The ball of the foot, from the ankle and how the foot is turned; and how long it is down.
            path = [self.rows[i][1] + self.rows[i][2][s] + self.rows[i][0]["foot_" + s] @ (ball[s] - foot[s]) for i in range(n)]
            low = min(p.z for p in path)
            along = [(p - bones["pelvis"].head_local).dot(self.dirs) for p in path]
            i0, k = int(round(lands * n)), 0
            while k < 0.45 * n and path[(i0 + k) % n].z < low + 0.035:
                k += 1
            paths[s] = (path, low, along, i0)
            shares.append(k / n)
            middles.append(sum(along[(i0 + j) % n] for j in range(k + 1)) / (k + 1))
        # Both feet alike, and never landing further ahead than the leg can reach.
        share = self.down or min(0.36, max(0.18, sum(shares) / 2))
        held = max(3, int(round(share * n)))
        span = self.speed / FPS * held
        middle = max(-0.14, min(0.02, sum(middles) / 2, 0.40 - span / 2))
        for s in SIDES:
            path, low, along, i0 = paths[s]
            their = sum(along[(i0 + k) % n] for k in range(held + 1)) / (held + 1)
            theirs = abs(along[i0 % n] - along[(i0 + held) % n])
            grow = span / max(0.05, theirs)
            new = []
            for i in range(n):
                p = path[i].copy()
                across = p - self.dirs * p.dot(self.dirs)
                # Only the part of the swing over the floor is stretched; past it the leg reaches as theirs did.
                far, half = along[i] - their, theirs / 2
                far = math.copysign(min(abs(far), half) * grow + max(0.0, abs(far) - half) * 0.85, far)
                q = self.dirs * (bones["pelvis"].head_local.dot(self.dirs) + middle + far)
                centre = Vector((ball[s].x, ball[s].y, 0)) - self.dirs * Vector((ball[s].x, ball[s].y, 0)).dot(self.dirs)
                flat = Vector((across.x, across.y, 0))
                q = q + centre + (flat - centre) * self.narrow if abs(self.dirs.y) > 0.7 else q + flat
                q.z = max(ball[s].z, ball[s].z + (p.z - low))
                new.append(q)
            # While it is down: one straight line at the floor's own speed.
            begin = new[(i0 + held // 2) % n].copy()
            begin += self.dirs * (bones["pelvis"].head_local.dot(self.dirs) + middle - begin.dot(self.dirs)) - step * (held / 2)
            fade = max(3, int(0.12 * n))
            for k in range(-fade, held + fade + 1):
                w = 1.0 if 0 <= k <= held else smooth(1 - (-k if k < 0 else k - held) / fade)
                line = begin + step * k
                line.z = ball[s].z
                i = (i0 + k) % n
                new[i] = new[i].lerp(line, w)
            # The swing between is one easy arc; what is down stays on its line.
            down = {(i0 + k) % n for k in range(held + 1)}
            for _ in range(3):
                new = [new[i] if i in down else new[i - 1] * 0.25 + new[i] * 0.5 + new[(i + 1) % n] * 0.25 for i in range(n)]
            self.feet[s] = new
            self.held[s] = (i0, held)

    def pose(self, p, seconds):
        if self.fit is None:
            self.prepare(p.rig)
        # The game counts on the left foot landing a quarter of the way through.
        n = self.frames
        i = (int(round(seconds * FPS)) - int(round(0.25 * n))) % n
        bones = p.rig.data.bones
        d, hips = self._leg(bones, i)
        if self.lean:
            for k, share in (("spine_01", 0.4), ("spine_02", 0.7), ("spine_03", 1.0), ("neck_01", 0.6), ("head", 0.2)):
                d[k] = Quaternion((1, 0, 0), math.radians(self.lean * share)) @ d[k]
        for s in SIDES:
            # Out of reach, the heel comes up, as it does in a long stride.
            ankle = self._ankle(bones, d, s, i, self.heels[s][i], hips)
            reach(bones, d, hips, "thigh_" + s, "calf_" + s, "foot_" + s, ankle)
        if self.over:
            hips = self.over(p, d, hips, seconds) or hips
        lay(p, d, hips)
        for s, shape in zip(SIDES, self.hands):
            if callable(shape):
                shape(p, s, seconds)
            elif shape:
                p.hand(s, shape)
        if self.after:
            self.after(p, seconds)


class Loop(Act):
    """Moments of a take that end where they began: the last `blend` seconds melt into the frames before the first."""

    def __init__(self, name, start, end, seconds, blend=0.5, **more):
        super().__init__(name, ((0.0, start), (seconds, end)), **more)
        self.blend, self.frames = blend, int(round(seconds * FPS))

    def pose(self, p, seconds):
        super().pose(p, seconds)
        x = smooth((seconds - (self.seconds - self.blend)) / self.blend)
        if x <= 0:
            return
        q, loc = dict(p.q), p.loc["pelvis"].copy()
        p.q = {}
        over = seconds - self.seconds
        t0, f0 = self.marks[0]
        rate = (self.marks[1][1] - f0) / self.seconds
        keep = self.frame
        self.frame = lambda s: max(0, f0 + (over * rate))
        super().pose(p, 0.0)
        self.frame = keep
        for k, a in q.items():
            b = p.q.get(k, Quaternion())
            p.q[k] = a.slerp(b if a.dot(b) >= 0 else -b, x)
        p.loc["pelvis"] = loc.lerp(p.loc["pelvis"], x)


class Then:
    """One clip after another: `first` until `at` seconds, then `second` (from its own start), melting over `blend`."""

    def __init__(self, first, second, at, blend, start=0.0):
        self.first, self.second, self.at, self.blend, self.start = first, second, at, blend, start
        self.seconds = at + second.seconds - start
        self.frames = int(round(self.seconds * FPS)) + 1

    def pose(self, p, seconds):
        x = smooth((seconds - self.at) / self.blend + 0.5)
        if x <= 0:
            return self.first.pose(p, seconds)
        self.second.pose(p, max(0.0, seconds - self.at + self.start))
        if x < 1:
            q, loc = dict(p.q), p.loc["pelvis"].copy()
            p.q, p.loc = {}, {}
            self.first.pose(p, min(seconds, self.first.seconds))
            blend(p, q, loc, x)
            ground(p)


class Parts:
    """The legs and hips of one clip under the chest, arms and head of another."""

    LOW = ("pelvis", "thigh", "calf", "foot", "ball")

    def __init__(self, low, high):
        self.low, self.high, self.seconds, self.frames = low, high, low.seconds, low.frames

    def pose(self, p, seconds):
        self.high.pose(p, min(seconds, self.high.seconds))
        top = {k: v for k, v in p.q.items() if not k.startswith(self.LOW)}
        p.q, p.loc = {}, {}
        self.low.pose(p, seconds)
        p.q.update(top)


def blend(p, q, loc, x):
    """Moves a pose toward another (q, loc) by x."""
    for k in set(p.q) | set(q):
        a, b = p.q.get(k, Quaternion()), q.get(k, Quaternion())
        p.q[k] = a.slerp(b if a.dot(b) >= 0 else -b, x)
    p.loc["pelvis"] = p.loc["pelvis"].lerp(loc, x)


def ground(p):
    """Puts the feet of a finished pose back on the floor: halfway between two good poses is not always one."""
    bones, d = p.rig.data.bones, {}
    chains = [["pelvis"]] + [[k + "_" + s for k in ("thigh", "calf", "foot", "ball")] for s in SIDES]
    for name in sum(chains, []):
        rest, parent = bones[name].matrix_local.to_quaternion(), bones[name].parent
        above = d.get(parent.name, Quaternion()) if parent else Quaternion()
        d[name] = above @ rest @ p.q.get(name, Quaternion()) @ rest.inverted()
    hips = bones["pelvis"].head_local + p.loc["pelvis"]
    for s in SIDES:
        ankle = joint(bones, d, hips, "foot_" + s)
        goal = stand(bones, d, s, ankle, False)
        if (goal - ankle).length > 1e-5:
            reach(bones, d, hips, "thigh_" + s, "calf_" + s, "foot_" + s, goal)
    lay(p, d, hips)


# ---- Pushing a performance further (in the character's space: used from `over`) ----

ABOVE = {"spine_01": 0.3, "spine_02": 0.65, "spine_03": 1.0}


def torso(d, lean=0.0, twist=0.0, side=0.0, head=0.3):
    """Bends the spine: lean forward, twist and side to the character's left, degrees at the chest; the arms go
    with it and the head keeps `head` of it."""
    for k in d:
        share = ABOVE.get(k)
        if share is None:
            part = k.rsplit("_", 1)[0]
            if k == "head":
                share = head
            elif k == "neck_01":
                share = 0.5 + 0.5 * head
            elif part in ("clavicle", "upperarm", "lowerarm", "hand"):
                share = 1.0
            else:
                continue
        d[k] = (Quaternion((0, 0, 1), math.radians(twist * share)) @ Quaternion((0, 1, 0), math.radians(side * share))
                @ Quaternion((1, 0, 0), math.radians(lean * share)) @ d[k])


def look(d, pitch=0.0, turn=0.0, roll=0.0):
    """Turns the head on its neck: pitch down, turn and roll to the character's left."""
    q = Quaternion((0, 0, 1), math.radians(turn)) @ Quaternion((0, 1, 0), math.radians(roll)) @ Quaternion((1, 0, 0), math.radians(pitch))
    d["head"] = q @ d["head"]
    d["neck_01"] = Quaternion().slerp(q, 0.5) @ d["neck_01"]


def way(ahead, left=0.0, up=0.0):
    return Vector((left, -ahead, up)).normalized()


def arm(p, d, side, upper, lower, weight=1.0, straight=1.0):
    """Lays an arm along two directions (upper arm, forearm), by weight; the shoulder blade follows a little
    and the hand runs straight on from the forearm."""
    if weight <= 0:
        return
    weight = min(1.0, weight)
    bones = p.rig.data.bones
    u, l, h, c = ("%s_%s" % (k, side) for k in ("upperarm", "lowerarm", "hand", "clavicle"))
    rest_u = (bones[l].head_local - bones[u].head_local).normalized()
    rest_l = (bones[h].head_local - bones[l].head_local).normalized()
    d[c] = Quaternion().slerp(align(d[c] @ rest_u, upper), 0.22 * weight) @ d[c]
    for k, rest, to in ((u, rest_u, upper), (l, rest_l, lower)):
        q = align(rest, to)
        d[k] = d[k].slerp(q if d[k].dot(q) >= 0 else -q, weight)
    q = d[l] if d[h].dot(d[l]) >= 0 else -d[l]
    d[h] = d[h].slerp(q, weight * straight)
