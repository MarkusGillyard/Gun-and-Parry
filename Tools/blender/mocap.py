"""Reads motion-capture recordings (BVH) and says how the performer's joints stand, frame by frame.
Copyright 2026-2027 Cinqic. All rights reserved.

Used by shadow_mocap.py, which puts the performances on the Shadow. Needs only numpy.

A Take is one recording, turned to Blender's axes (Z up, metres) with the performer's joints under one set
of names whatever the recording calls them. Rotations are measured from the performer standing at rest,
facing -Y (the way our Shadow is built), so a joint's turn can be laid straight onto the same bone.
"""
import math
import os

import numpy as np

NAMES = {
    "pelvis": ("Hips",), "spine": ("Spine", "LowerBack"), "chest": ("Spine1",), "neck": ("Neck",), "head": ("Head",),
    "clavicle_l": ("LeftShoulder",), "upperarm_l": ("LeftArm",), "lowerarm_l": ("LeftForeArm",), "hand_l": ("LeftHand",),
    "clavicle_r": ("RightShoulder",), "upperarm_r": ("RightArm",), "lowerarm_r": ("RightForeArm",), "hand_r": ("RightHand",),
    "thigh_l": ("LeftUpLeg",), "calf_l": ("LeftLeg",), "foot_l": ("LeftFoot",), "ball_l": ("LeftToeBase",),
    "thigh_r": ("RightUpLeg",), "calf_r": ("RightLeg",), "foot_r": ("RightFoot",), "ball_r": ("RightToeBase",),
}
# 100STYLE's names; its "Shoulder" is the joint others call the arm.
STYLE = {
    "pelvis": "Hips", "spine": "Chest2", "chest": "Chest4", "neck": "Neck", "head": "Head",
    "clavicle_l": "LeftCollar", "upperarm_l": "LeftShoulder", "lowerarm_l": "LeftElbow", "hand_l": "LeftWrist",
    "clavicle_r": "RightCollar", "upperarm_r": "RightShoulder", "lowerarm_r": "RightElbow", "hand_r": "RightWrist",
    "thigh_l": "LeftHip", "calf_l": "LeftKnee", "foot_l": "LeftAnkle", "ball_l": "LeftToe",
    "thigh_r": "RightHip", "calf_r": "RightKnee", "foot_r": "RightAnkle", "ball_r": "RightToe",
}
# BVH is Y up; Blender is Z up.
AXES = np.array(((1.0, 0, 0), (0, 0, -1.0), (0, 1.0, 0)))


def turn(axis, degrees):
    a = np.radians(degrees)
    c, s, o, i = np.cos(a), np.sin(a), np.zeros_like(a), np.ones_like(a)
    rows = {"X": (i, o, o, o, c, -s, o, s, c), "Y": (c, o, s, o, i, o, -s, o, c), "Z": (c, -s, o, s, c, o, o, o, i)}[axis]
    return np.stack(rows, -1).reshape(a.shape + (3, 3))


def yaw(radians):
    return turn("Z", np.degrees(np.asarray(radians, float)))


class Take:
    def __init__(self, path, scale, rest=None):
        """scale: file units to metres. rest: (Take, frame) in which this performer stands at rest, a frame
        number of this very recording, or "zero": the skeleton with every joint unturned."""
        joints, parent, offset, channels = [], [], [], []
        stack, rows, at = [], [], None
        with open(path, encoding="latin-1") as handle:
            lines = iter(handle.read().split("\n"))
        for line in lines:
            w = line.split()
            if not w:
                continue
            if w[0] in ("ROOT", "JOINT"):
                joints.append(w[1]); parent.append(stack[-1] if stack else -1); offset.append(None); channels.append([])
                at = len(joints) - 1
            elif w[0] == "End":
                at = None
            elif w[0] == "{":
                stack.append(at)
            elif w[0] == "}":
                stack.pop()
            elif w[0] == "OFFSET" and at is not None:
                offset[at] = [float(v) for v in w[1:4]]
            elif w[0] == "CHANNELS":
                channels[at] = w[2:]
            elif w[0] == "Frame" and w[1] == "Time:":
                self.fps = 1.0 / float(w[2])
                break
        for line in lines:
            w = line.split()
            if w:
                rows.append([float(v) for v in w])
        data = np.array(rows)
        if rest == "zero":
            still = np.zeros((1, data.shape[1]))
            still[0, 1] = data[0, 1]
            data, rest = np.vstack((still, data)), 0
        n = len(data)
        where, turned, k = [], [], 0
        for j, name in enumerate(joints):
            t = np.tile(np.array(offset[j]), (n, 1))
            r = np.tile(np.eye(3), (n, 1, 1))
            for c in channels[j]:
                v = data[:, k]
                k += 1
                if c.endswith("position"):
                    if parent[j] < 0:
                        t[:, "XYZ".index(c[0])] = v
                else:
                    r = r @ turn(c[0], v)
            if parent[j] < 0:
                where.append(t); turned.append(r)
            else:
                p = parent[j]
                where.append(where[p] + np.einsum("nij,nj->ni", turned[p], t)); turned.append(turned[p] @ r)
        index = {}
        names = {k: (v,) for k, v in STYLE.items()} if "LeftCollar" in joints else NAMES
        for ours, theirs in names.items():
            index[ours] = next(joints.index(x) for x in theirs if x in joints)
        self.name = os.path.basename(path)[:-4]
        self.frames = n
        self.at = {k: where[i] @ AXES.T * scale for k, i in index.items()}
        self.raw = {k: AXES @ turned[i] @ AXES.T for k, i in index.items()}
        source, frame = rest if isinstance(rest, tuple) else (self, rest or 0)
        self.rest = (source, frame)
        self.stand = source.facing(frame)
        # Every joint's turn away from the performer standing at rest, facing -Y.
        back = yaw(-self.stand)
        self.turn = {k: self.raw[k] @ source.raw[k][frame].T @ back.T for k in self.raw}

    def facing(self, f):
        """The way the hips face (radians; 0 is -Y), from the line between the hip joints."""
        side = self.at["thigh_l"][f] - self.at["thigh_r"][f]
        return math.atan2(side[1], side[0])

    def rest_dir(self, a, b):
        """The direction from one joint to another as the performer stands at rest, facing -Y."""
        source, f = self.rest
        d = yaw(-self.stand) @ (source.at[b][f] - source.at[a][f])
        return d / np.linalg.norm(d)

    def leg(self):
        source, f = self.rest
        p = source.at
        return float(np.linalg.norm(p["calf_l"][f] - p["thigh_l"][f]) + np.linalg.norm(p["foot_l"][f] - p["calf_l"][f]))
