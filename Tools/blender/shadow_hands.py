"""The player's own arms: what the hands do in every action, seen through the player's eyes. Copyright 2026-2027 Cinqic. All rights reserved.

Used by shadow_anim.py. The game stands SK_Shadow_Arms upright under the camera, as a body stands under its own
eyes (SHOULDER, SCALE: Player/GPCharacter.cpp has the same numbers), and plays these clips on it. A clip is a list
of keys: at this second the wrist is here, the hand points there, the fingers are in this shape. The elbow and the
shoulder follow from that, so the whole arm works instead of a stiff hand sliding about.

Everything is in the camera's own space, centimetres: ahead, out (to the arm's own side) and up. A right and a left
arm mirror each other, so one list of keys can serve both. Turns are degrees: pitch up, yaw out, roll with the
thumb going in (0 is thumb up).

The weight is in the timing: a shot leaves in two frames and takes twenty to come home; the wrist and the fingers
come a little after the arm that carries them; nothing starts or ends at full speed.
"""
import math

from mathutils import Matrix, Quaternion, Vector

FPS = 60
SCALE = 0.85
SHOULDER = (-7.0, 17.7, -25.0)  # ahead, out, up of the eye, cm
COCKED = 34.0  # degrees the gun's thumb stands off the hand
SHAPES = ("relaxed", "fist", "gun", "open")
CHANNELS = ("ahead", "out", "up", "pitch", "yaw", "roll", "elbow", "hammer", "index", "grip") + SHAPES
LATE = {"pitch": 0.018, "yaw": 0.018, "roll": 0.025}  # seconds behind the wrist
LATE.update({shape: 0.02 for shape in SHAPES})


def key(at, wrist, turn, shape, elbow=20.0, hammer=0.0, index=0.0, grip=0.0):
    """at: seconds. shape: a name or {name: amount}. hammer: the thumb's fall, degrees. index: the first finger's
    curl on top of its shape. grip: the other three fingers' the same."""
    shape = {shape: 1.0} if isinstance(shape, str) else shape
    values = dict(zip(CHANNELS, tuple(wrist) + tuple(turn) + (elbow, hammer, index, grip)))
    values.update({name: shape.get(name, 0.0) for name in SHAPES})
    return at, values


def but(at, like, move=(0, 0, 0), turn=(0, 0, 0), shape=None, **more):
    """The pose of another key, moved and turned a little."""
    values = dict(like[1])
    for name, by in zip(CHANNELS, tuple(move) + tuple(turn)):
        values[name] += by
    if shape is not None:
        shape = {shape: 1.0} if isinstance(shape, str) else shape
        values.update({name: shape.get(name, 0.0) for name in SHAPES})
    for name, by in more.items():  # the elbow is where it is said to be; the fingers move from where they are
        values[name] = by if name == "elbow" else values[name] + by
    return at, values


def _slopes(keys, name, loop, length):
    """Tangents that never overshoot a key (Fritsch-Carlson): every swing past a pose is one that was asked for."""
    n = len(keys)
    out = []
    for i in range(n):
        if not loop and i in (0, n - 1):
            out.append(0.0)
            continue
        t0, v0 = keys[i - 1][0] - (length if i == 0 else 0.0), keys[i - 1][1][name]
        t1, v1 = keys[i][0], keys[i][1][name]
        t2, v2 = keys[(i + 1) % n][0] + (length if i == n - 1 else 0.0), keys[(i + 1) % n][1][name]
        a, b = (v1 - v0) / max(1e-6, t1 - t0), (v2 - v1) / max(1e-6, t2 - t1)
        out.append(0.0 if a * b <= 0.0 else 2.0 * a * b / (a + b))
    return out


class Arm:
    """One arm through one clip."""

    def __init__(self, keys, loop=False, length=None):
        self.keys = sorted(keys, key=lambda k: k[0])
        self.loop = loop
        self.length = length or self.keys[-1][0]
        self.slopes = {name: _slopes(self.keys, name, loop, self.length) for name in CHANNELS}

    def value(self, name, t):
        keys, slopes = self.keys, self.slopes[name]
        n = len(keys)
        if self.loop:
            t = keys[0][0] + (t - keys[0][0]) % self.length
        elif t <= keys[0][0]:
            return keys[0][1][name]
        elif t >= keys[-1][0]:
            return keys[-1][1][name]
        i = max(k for k in range(n) if keys[k][0] <= t)
        j = (i + 1) % n
        t0, t1 = keys[i][0], keys[j][0] + (self.length if j <= i else 0.0)
        h = t1 - t0
        x = (t - t0) / h
        a, b = keys[i][1][name], keys[j][1][name]
        return ((1 + 2 * x) * (1 - x) ** 2 * a + x * (1 - x) ** 2 * h * slopes[i]
                + x * x * (3 - 2 * x) * b + x * x * (x - 1) * h * slopes[j])

    def at(self, t):
        now = {}
        for name in CHANNELS:
            late = LATE.get(name, 0.0)
            if not self.loop:
                late *= max(0.0, min(1.0, (self.length - t) / 0.05))  # everything has arrived by the last frame
            now[name] = self.value(name, t - late)
        return now


def _frame(along, side):
    """A turn that carries X along a direction with Y as near to side as it can be."""
    x = along.normalized()
    y = (side - x * side.dot(x)).normalized()
    return Matrix((x, y, x.cross(y))).transposed()


def pose(p, side, now):
    """Puts one arm of the rig where a clip has it now."""
    rig, bones = p.rig, p.rig.data.bones
    out = 1.0 if side == "l" else -1.0  # the character's left is +X
    names = ["%s_%s" % (b, side) for b in ("clavicle", "upperarm", "lowerarm", "hand")]
    shoulder = bones[names[1]].head_local
    eye = Vector((0.0, shoulder.y + SHOULDER[0] / 100.0 / SCALE, shoulder.z - SHOULDER[2] / 100.0 / SCALE))

    def space(ahead, sideways, up):
        return Vector((out * sideways, -ahead, up))
    wrist = eye + space(now["ahead"], now["out"], now["up"]) / 100.0 / SCALE
    # The shoulder comes along: up with a raised hand, forward with a far one.
    high = max(0.0, min(1.0, (now["up"] + 22.0) / 34.0))
    far = max(0.0, min(1.0, (now["ahead"] - 22.0) / 20.0))
    clavicle = Quaternion(Vector((0, 0, 1)), math.radians(-out * 14.0 * far)) @ Quaternion(Vector((0, 1, 0)), math.radians(-out * 12.0 * high))
    base = bones[names[0]].head_local
    root = base + clavicle @ (shoulder - base)
    upper = (bones[names[2]].head_local - shoulder).length
    lower = (bones[names[3]].head_local - bones[names[2]].head_local).length
    reach = wrist - root
    distance = min(reach.length, 0.995 * (upper + lower))
    ahead = reach.normalized()
    wrist = root + ahead * distance
    along = (upper ** 2 - lower ** 2 + distance ** 2) / (2 * distance)
    height = math.sqrt(max(0.0, upper ** 2 - along ** 2))
    swivel = math.radians(now["elbow"])
    hang = Vector((out * math.sin(swivel), 0.0, -math.cos(swivel)))
    hang = (hang - ahead * hang.dot(ahead)).normalized()
    elbow = root + ahead * along + hang * height
    # Both bones keep the elbow's hinge square to the bend.
    rest_upper = bones[names[2]].head_local - shoulder
    rest_lower = bones[names[3]].head_local - bones[names[2]].head_local
    rest_hinge = rest_upper.cross(rest_lower)
    hinge = (elbow - root).cross(wrist - elbow)
    if hinge.length < 1e-6:
        hinge = hang.cross(ahead)
    turn_upper = _frame(elbow - root, hinge) @ _frame(rest_upper, rest_hinge).transposed()
    turn_lower = _frame(wrist - elbow, hinge) @ _frame(rest_lower, rest_hinge).transposed()
    # The hand: its first finger along the aim, the thumb side up, then rolled.
    pitch, yaw, roll = (math.radians(now[k]) for k in ("pitch", "yaw", "roll"))
    aim = space(math.cos(pitch) * math.cos(yaw), math.cos(pitch) * math.sin(yaw), math.sin(pitch))
    thumb = space(-math.sin(pitch) * math.cos(yaw), -math.sin(pitch) * math.sin(yaw), math.cos(pitch))
    thumb = Quaternion(aim, out * roll) @ thumb
    index = bones["index_03_" + side].tail_local - bones["index_01_" + side].head_local
    across = bones["index_01_" + side].head_local - bones["pinky_01_" + side].head_local
    turn_hand = _frame(aim, thumb) @ _frame(index, across).transposed()
    # The forearm rolls most of the way with the hand, as two bones turn over each other.
    rolled = (turn_hand @ turn_lower.transposed()).to_quaternion()
    axis = (wrist - elbow).normalized()
    twist = 2.0 * math.atan2(Vector((rolled.x, rolled.y, rolled.z)).dot(axis), rolled.w)
    twist = (twist + math.pi) % (2 * math.pi) - math.pi
    turn_lower = Quaternion(axis, 0.6 * twist).to_matrix() @ turn_lower
    above, above_rest = None, None
    for name, turn in zip(names, (clavicle.to_matrix(), turn_upper, turn_lower, turn_hand)):
        rest = bones[name].matrix_local.to_3x3()
        want = turn @ rest
        held = rest if above is None else above @ above_rest.transposed() @ rest
        p.q[name] = (held.transposed() @ want).to_quaternion()
        above, above_rest = want, rest
    for shape in SHAPES:
        p.hand(side, shape, now[shape])
    # The hammer: a gun's thumb stands up off the hand, and falls at its knuckles.
    p._swing("thumb_01_" + side, across.normalized(), COCKED * max(0.0, min(1.0, now["gun"])))
    p.curl("thumb", side, now["hammer"], joints=(2, 3))
    p.curl("index", side, now["index"])
    for finger in ("middle", "ring", "pinky"):
        p.curl(finger, side, now["grip"])


# ---- The poses everything starts from and comes back to ----

GUN = key(0, (31.5, 14.5, -15.5), (26, -24, 76), "gun", 46)    # the Finger Gun, held ready
LOOSE = key(0, (28.5, 13.5, -15.5), (22, -32, 55), {"relaxed": 0.8, "open": 0.2}, 60, index=-3)  # the other hand, half raised, loosely open
CANNON = key(0, (32, 14, -15), (27, -23, 72), "gun", 48)   # Rage: both hands
GUARD = key(0, (27, 6, -9), (74, -12, -62), "fist", 12)      # Defend: the forearm stands in the way


def breathe(like, length=4.0, depth=0.85):
    """Never quite still: the chest lifts the arms, the hand settles after it, no two parts together."""
    return Arm([but(0, like), but(0.27 * length, like, (0.15, 0.15, depth), (1.5, 0.4, 0.9), grip=2.2),
                but(0.45 * length, like, (0.0, 0.25, 0.8 * depth), (0.4, 0.8, 1.5), grip=0.8),
                but(0.76 * length, like, (-0.15, 0.0, -0.45 * depth), (-1.2, -0.3, -0.6), grip=-1.6)], True, length)


def shot(like, back, up, lift, length, hammer=40):
    """A shot: the thumb falls, the whole arm is driven back into the shoulder and thrown up, the elbow gives; it
    hangs there a moment with its own weight, comes down a touch too far, and settles."""
    return Arm([but(0, like),
                but(0.018, like, (-0.35 * back, 0, 0.1 * up), (0.35 * lift, 0, 0), hammer=hammer, index=-4),
                but(0.05, like, (-back, 0.06 * back, 0.75 * up), (lift, 0.12 * lift, -0.15 * lift), hammer=0.7 * hammer, index=-9, grip=-5),
                but(0.05 + 0.17 * length, like, (-0.8 * back, 0.08 * back, up), (0.82 * lift, 0.1 * lift, -0.12 * lift), hammer=0.1 * hammer, index=-2),
                but(0.05 + 0.56 * length, like, (0.1 * back, 0, -0.12 * up), (-0.1 * lift, 0, 0.03 * lift)),
                but(length, like)])


STRIDE = 38 / 60  # as long as the player's legs take (shadow_anim.GAITS["long"]): a left foot lands at a quarter


def run_gun(like):
    """The gun arm on the run: held ready, it still carries the body's weight, sinking as each foot lands."""
    return Arm([but(0.0, like, (-3.0, 1.0, 0.6), (3, 1, 2)),
                but(0.29 * STRIDE, like, (-4.2, 1.8, -2.2), (-2.5, 2.5, 5), grip=2),
                but(0.5 * STRIDE, like, (-2.0, 0.4, 0.8), (3, 0, 1)),
                but(0.79 * STRIDE, like, (-0.6, -1.0, -2.0), (-3, -2, -3), grip=2)], True, STRIDE)


def run_free():
    """The free arm swings with the opposite leg: up in front as the right foot lands, away below and back."""
    up = key(0, (29.5, 11.5, -12), (32, -30, 42), "fist", 56, index=6)
    return Arm([but(0.0, up, (-6, 3, -5), (-14, 6, 4)), but(0.29 * STRIDE, up, (-19, 8, -17), (-40, 16, 10)),
                but(0.54 * STRIDE, up, (-8, 4, -7), (-22, 4, 2)), but(0.79 * STRIDE, up)], True, STRIDE)


RELOAD = Arm([
    but(0, GUN),
    but(0.10, GUN, (1.5, 0.5, -2.0), (-7, 1, 2)),                         # down first, to come up with a swing
    but(0.30, GUN, (-10.5, -5.5, 5.5), (60, -14, 4), elbow=48),            # up before the mouth
    but(0.36, GUN, (-11.0, -6.1, 6.0), (64, -15, 4), elbow=49),
    but(0.47, GUN, (-10.0, -5.8, 5.4), (58, -14, 3), elbow=48, index=-3),  # the breath pushes it
    but(0.56, GUN, (-10.8, -5.2, 5.2), (62, -12, 6), elbow=46, hammer=6),
    but(0.70, GUN, (1.8, 0.6, 1.2), (-5, 2, -4), elbow=58, hammer=-14),   # thrown back out, the thumb cocked
    but(0.75, GUN, (2.4, 0.4, -1.6), (-9, 1, 0), hammer=-10, grip=3),
    but(0.83, GUN, (-0.5, 0.0, 0.4), (2.5, 0, 1), hammer=2),
    but(0.90, GUN)])

DRY = Arm([but(0, GUN), but(0.03, GUN, (-0.3, 0, -0.2), (-1.5, 0, 0), hammer=42),
           but(0.12, GUN, (-0.1, 0, 0), (1, 0, 0), hammer=30), but(0.26, GUN)])

RAISE = Arm([but(0, LOOSE), but(0.035, GUARD, (-4.5, 4.4, -4.4), (-28, -10, 62), {"relaxed": 0.6, "fist": 0.4}, elbow=43),
             but(0.08, GUARD, (1.4, -0.7, 1.2), (5, -3, -6), elbow=17), but(0.15, GUARD, (-0.5, 0.2, -0.4), (-1.5, 1, 1), elbow=11), but(0.26, GUARD)])
# The gun is drawn in to the ribs while the other arm guards: the body closes up.
COVER = Arm([but(0, GUN), but(0.09, GUN, (-14.5, 1.5, -2.2), (9, -7, 6), elbow=44),
             but(0.17, GUN, (-13.4, 1.2, -1.6), (7, -6, 5), elbow=43), but(0.26, GUN, (-13.7, 1.3, -1.8), (7.5, -6, 5), elbow=43)])

# The parry: the forearm bats the blow aside, out and down, and the arm's own weight carries it on.
SWAT = Arm([but(0, GUARD), but(0.03, GUARD, (3, -2, 0.5), (-4, -8, -4)),
            but(0.09, GUARD, (4.5, 9, 2.0), (-14, 30, 14), elbow=34),
            but(0.15, GUARD, (1.0, 14, -1.5), (-22, 40, 26), elbow=42),
            but(0.27, GUARD, (-3, 12.5, -7), (-36, 14, 60), {"fist": 0.5, "relaxed": 0.5}, elbow=36),
            but(0.42, LOOSE, (1, 0.5, 1), (4, 2, -4)), but(0.52, LOOSE)])


def hurt(like):
    """A blow taken: the arm is knocked in and down, the hand clenches, and it is brought back up."""
    return Arm([but(0, like), but(0.05, like, (-6, 2.0, -4.5), (-13, 8, 12), grip=4),
                but(0.12, like, (-6.8, 1.4, -5.4), (-10, 6, 9), grip=2),
                but(0.27, like, (1.2, -0.2, 0.9), (3, -1, -2)), but(0.38, like)])


def leap(like):
    """The push off the floor leaves the arms behind, then they float up as the body slows at the top."""
    return Arm([but(0, like), but(0.07, like, (-1.5, 1.0, -5.0), (-9, 2, 4)),
                but(0.28, like, (-1.0, 2.6, 1.6), (6, 4, -4)), but(0.5, like, (-0.8, 2.2, 2.4), (7, 4, -5))])


def fall(like):
    return Arm([but(0, like, (-0.8, 2.2, 2.4), (7, 4, -5)), but(0.4, like, (-0.4, 2.7, 2.9), (8.5, 5, -6), grip=-3),
                but(0.85, like, (-1.0, 2.0, 2.0), (6, 3.5, -4))], True, 1.1)


def land(like):
    """Down, and down goes the weight in the hands; they are caught and brought back."""
    return Arm([but(0, like, (-0.8, 2.2, 2.4), (7, 4, -5)), but(0.06, like, (0.5, 0.8, -5.2), (-9, 1, 4), grip=4),
                but(0.11, like, (0.2, 0.6, -5.9), (-7, 1, 3)), but(0.27, like, (-0.2, -0.1, 0.9), (2.5, 0, -1)), but(0.4, like)])


def rage_on(like, late):
    """Shadow Rage: both fists are drawn in and shake with it, then thrown open into Hand Cannons."""
    fist = key(0, (19, 9, -11), (50, -34, 4), "fist", 44)
    return Arm([but(0, like), but(0.13 + late, fist, (0, 0, -1)), but(0.20 + late, fist, (0.5, -0.8, 0.4), (3, -2, 0)),
                but(0.26 + late, fist, (-0.4, 0.1, -0.2), (-2, 1, 2)), but(0.33 + late, fist, (-1.0, 0.6, -1.5), (-4, 3, 0)),
                but(0.43 + late, CANNON, (2.5, 3.5, 4.0), (17, 5, -8), elbow=64),
                but(0.52 + late, CANNON, (1.5, 1.5, -1.2), (-6, 1, 2), grip=4),
                but(0.64 + late, CANNON, (-0.6, 0, 0.5), (2, 0, 0)), but(0.76, CANNON)])


def draw(like, late):
    """Up from the sides, to begin."""
    down = but(0, like, (-14, 4, -22), (-52, 8, 10), "relaxed")
    return Arm([down, (0.05 + late, down[1]), but(0.30 + late, like, (1.8, -0.4, 1.8), (9, -1, -3)),
                but(0.42 + late, like, (-0.4, 0.1, -0.6), (-2.5, 0, 1)), but(0.62, like)])


def drop(like, late):
    """The strength goes: the hand opens and the arm falls of its own weight, and swings once."""
    return Arm([but(0, like), but(0.08 + late, like, (-3, 2, 2.2), (14, 6, -8), "open"),
                but(0.40 + late, like, (-9, 6, -24), (-55, 12, 14), "relaxed"),
                but(0.55 + late, like, (-6, 5, -21), (-46, 9, 10), "relaxed"), but(0.8, like, (-8, 5.5, -23), (-52, 11, 12), "relaxed")])


# name: (right arm, left arm). The game shows one arm of each: every clip has both, so it plays on either.
CLIPS = {
    "FPIdle": (breathe(GUN), breathe(LOOSE, 4.0, 1.1)),
    "FPRun": (run_gun(GUN), run_free()),
    "FPShoot": (shot(GUN, 3.8, 1.6, 12, 0.34), breathe(LOOSE)),
    "FPCannon": (shot(CANNON, 11.0, 8.5, 46, 0.62, 48), shot(CANNON, 11.0, 8.5, 46, 0.62, 48)),
    "FPRageShot": (shot(CANNON, 7.5, 4.8, 28, 0.46, 46), shot(CANNON, 7.5, 4.8, 28, 0.46, 46)),
    "FPDry": (DRY, breathe(LOOSE)),
    "FPReload": (RELOAD, breathe(LOOSE)),
    "FPDefend": (COVER, RAISE),
    "FPParry": (COVER, SWAT),
    "FPHurt": (hurt(GUN), hurt(LOOSE)),
    "FPLeap": (leap(GUN), leap(LOOSE)),
    "FPAir": (fall(GUN), fall(LOOSE)),
    "FPLand": (land(GUN), land(LOOSE)),
    "FPRage": (breathe(CANNON), breathe(CANNON, 4.0, 1.05)),
    "FPRageRun": (run_gun(CANNON), run_gun(CANNON)),
    "FPRageOn": (rage_on(GUN, 0.0), rage_on(LOOSE, 0.02)),
    "FPDraw": (draw(GUN, 0.0), draw(LOOSE, 0.05)),
    "FPDeath": (drop(GUN, 0.0), drop(LOOSE, 0.05)),
}


def clips():
    """name: (frames, loops, frames a second, function(pose, frame)), as shadow_anim.make_actions wants them."""
    made = {}
    for name, (right, left) in CLIPS.items():
        length = max(a.length for a in (right, left) if a.loop == right.loop)
        frames = int(round(length * FPS))

        def show(p, f, right=right, left=left):
            pose(p, "r", right.at(f / FPS))
            pose(p, "l", left.at(f / FPS))
        made[name] = (frames if right.loop else frames + 1, right.loop, FPS, show)
    return made
