"""Looks every clip of the Shadow over: measures it, and draws it as a film strip. Copyright 2026-2027 Cinqic. All rights reserved.

    GP_SAVE_RIG=<rig.blend> Tools/blender/run_blender.sh Tools/blender/build_shadow.py     (once)
    Tools/blender/run_blender.sh Tools/blender/review_clips.py -- <rig.blend> <out folder> [measure|strips] [clip ...]

measure (the default) writes <out>/clips.json and prints one line a clip:
  slide     cm the feet drift while they are down (body clips that do not travel; those are pinned and checked elsewhere)
  under     cm the lowest sole goes below the floor
  jolt      the sharpest change of speed of any of the joints watched, in m/s from one frame to the next, and where
  start,end the fastest joint as the clip begins and as it stops, m/s: a clip that ends at speed stops dead
  still     the longest stretch in seconds in which nothing moves faster than 1 cm/s: a statue
strips draws <out>/tiles/<clip>_<view>_NN.png: ten moments of the clip from the side and the front, or, for the
player's hands, the arms alone as the player's eye sees them.
"""
import json
import math
import os
import sys

import bpy

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import shadow_anim  # noqa: E402
import shadow_clips  # noqa: E402

FPS = 60
WATCHED = ("pelvis", "spine_03", "head", "hand_l", "hand_r", "lowerarm_l", "lowerarm_r", "calf_l", "calf_r", "foot_l", "foot_r")
SHOTS = 10


def places(rig):
    out = {b: rig.pose.bones[b].head.copy() for b in WATCHED + ("ball_l", "ball_r")}
    out["tip_r"] = rig.pose.bones["index_03_r"].tail.copy()
    out["tip_l"] = rig.pose.bones["index_03_l"].tail.copy()
    return out


def measure(rig, name, frames, loop, body):
    action = bpy.data.actions["AN_Shadow_" + name]
    rig.animation_data.action = action
    path = []
    for f in range(frames + (1 if loop else 0)):
        bpy.context.scene.frame_set(f)
        path.append(places(rig))
    n = len(path)
    names = WATCHED + ("tip_l", "tip_r")
    if not body:
        names = ("lowerarm_l", "lowerarm_r", "hand_l", "hand_r", "tip_l", "tip_r")
    speed = [{b: (path[f + 1][b] - path[f][b]) * FPS for b in names} for f in range(n - 1)]
    jolt = (0.0, "", 0)
    for f in range(1, n - 1):
        for b in names:
            jolt = max(jolt, ((speed[f][b] - speed[f - 1][b]).length, b, f))
    fastest = [max(v.length for v in s.values()) for s in speed]
    still = run = 0
    for v in fastest:
        run = run + 1 if v < 0.01 else 0
        still = max(still, run)
    slide = under = 0.0
    if body:
        floor = min(rig.data.bones["ball_" + s].head_local.z for s in "lr")
        for s in "lr":
            down = [f for f in range(n) if path[f]["ball_" + s].z < floor + 0.025]
            for f in down:
                under = max(under, floor - path[f]["ball_" + s].z)
                if f + 1 < n and f + 1 in down:
                    d = path[f + 1]["ball_" + s] - path[f]["ball_" + s]
                    slide += math.hypot(d.x, d.y)
    seam = max((speed[0][b] - speed[-1][b]).length for b in names) if loop else 0.0
    return {"seconds": round((n - 1) / FPS, 2), "slide": round(slide * 100, 1), "under": round(under * 100, 1),
            "jolt": round(jolt[0], 2), "at": "%s@%d" % jolt[1:], "start": round(fastest[0], 2), "end": round(fastest[-1], 2),
            "peak": round(max(fastest), 2), "still": round(still / FPS, 2), "seam": round(seam, 2)}


def arms_only(body):
    """A mask that leaves the arms, for the view from inside the head."""
    names = ("clavicle", "upperarm", "lowerarm", "hand", "thumb", "index", "middle", "ring", "pinky")
    arms = {g.index for g in body.vertex_groups if g.name.startswith(names[1:])}
    chosen = [v.index for v in body.data.vertices if sum(g.weight for g in v.groups if g.group in arms) > 0.5]
    body.vertex_groups.new(name="ReviewArms").add(chosen, 1.0, "REPLACE")
    mask = body.modifiers.new("ReviewArms", "MASK")
    mask.vertex_group = "ReviewArms"
    return mask


def stage(body):
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.light = "STUDIO"
    scene.display.shading.color_type = "MATERIAL"
    scene.display.shading.show_shadows = False
    scene.display.shading.show_cavity = True
    scene.display.render_aa = "FXAA"
    scene.render.film_transparent = False
    scene.world = scene.world or bpy.data.worlds.new("World")
    for m in bpy.data.materials:
        m.diffuse_color = (0.32, 0.33, 0.36, 1) if m.name == "Body" else (0.8, 0.05, 0.05, 1)
    cam_data = bpy.data.cameras.new("Review")
    cam = bpy.data.objects.new("Review", cam_data)
    scene.collection.objects.link(cam)
    scene.camera = cam
    bpy.ops.mesh.primitive_plane_add(size=60, location=(0, 0, 0))
    return cam


def strip(rig, body, cam, name, frames, loop, is_body, out):
    scene = bpy.context.scene
    rig.animation_data.action = bpy.data.actions["AN_Shadow_" + name]
    views = ("side", "front") if is_body else ("eye",)
    tiles = []
    for view in views:
        for i in range(SHOTS):
            f = int(round(i * (frames - (0 if loop else 1)) / (SHOTS - (0 if loop else 1))))
            scene.frame_set(f)
            if view == "eye":
                import shadow_hands as H
                b = rig.data.bones["upperarm_r"].head_local
                cam.data.type, cam.data.angle = "PERSP", math.radians(75)
                cam.location = (0.0, b.y + H.SHOULDER[0] / 100 / H.SCALE, b.z - H.SHOULDER[2] / 100 / H.SCALE)
                cam.rotation_euler = (math.radians(90), 0, math.radians(180))
                cam.data.clip_start = 0.02
                scene.render.resolution_x, scene.render.resolution_y = 384, 240
            else:
                cam.data.type, cam.data.ortho_scale = "ORTHO", 2.3
                scene.render.resolution_x, scene.render.resolution_y = 200, 260
                if view == "side":
                    cam.location, cam.rotation_euler = (6, 0, 0.92), (math.radians(90), 0, math.radians(90))
                else:
                    cam.location, cam.rotation_euler = (0, -6, 0.92), (math.radians(90), 0, 0)
            path = os.path.join(out, "tiles", "%s_%s_%02d.png" % (name, view, i))
            scene.render.filepath = path
            bpy.ops.render.render(write_still=True)
            tiles.append(path)
    return tiles


def main():
    args = sys.argv[sys.argv.index("--") + 1:]
    blend, out, args = args[0], args[1], args[2:]
    mode = args.pop(0) if args and args[0] in ("measure", "strips") else "measure"
    bpy.ops.wm.open_mainfile(filepath=blend)
    rig, body = bpy.data.objects["Armature"], bpy.data.objects["SK_Shadow"]
    os.makedirs(os.path.join(out, "tiles"), exist_ok=True)
    every = shadow_anim.clips()
    wanted = [n for n in every if not args or n in args]
    keep, shadow_anim.clips = shadow_anim.clips, lambda: {n: every[n] for n in wanted}
    shadow_anim.make_actions(rig)
    shadow_anim.clips = keep
    if mode == "strips":
        cam, mask = stage(body), arms_only(body)
        for name in wanted:
            is_body = name in shadow_clips.BODY
            mask.show_render = mask.show_viewport = not is_body
            strip(rig, body, cam, name, every[name][0], every[name][1], is_body, out)
        return
    found = {}
    print("%-20s %5s %6s %6s %6s %-16s %6s %6s %6s %6s %6s" % ("clip", "sec", "slide", "under", "jolt", "where", "start", "end", "peak", "still", "seam"))
    for name in wanted:
        frames, loop = every[name][0], every[name][1]
        m = found[name] = measure(rig, name, frames, loop, name in shadow_clips.BODY)
        print("%-20s %5.2f %6.1f %6.1f %6.2f %-16s %6.2f %6.2f %6.2f %6.2f %6.2f" % (name, m["seconds"], m["slide"], m["under"], m["jolt"], m["at"], m["start"], m["end"], m["peak"], m["still"], m["seam"]), flush=True)
    with open(os.path.join(out, "clips.json"), "w") as f:
        json.dump(found, f, indent=1)


try:
    main()
except Exception:
    import traceback
    traceback.print_exc()
    sys.exit(1)
