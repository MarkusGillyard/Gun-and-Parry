"""Builds the Shadow: one faceless body for every character (First Direction section 14 and the
"Shadow eye variants" concept sheet). Copyright 2026-2027 Cinqic. All rights reserved.

    Tools/blender/run_blender.sh Tools/blender/build_shadow.py
    GP_SKIP_RENDERS=1 Tools/blender/run_blender.sh Tools/blender/build_shadow.py   (no review images)

A CC0 MakeHuman body made in MPFB (lean, idealised proportions), posed from the T-pose to a relaxed
stance, the head smoothed into a faceless oval, the hands a little large, decimated to about 10k
triangles, with slanted almond eyes as their own material slots.

Writes to SourceArt/Shadow/ (not versioned; this script rebuilds it):
  SK_Shadow.fbx            the skinned body on the MPFB game rig; slots 0 Body, 1 EyeLeft, 2 EyeRight
  AN_Shadow_<clip>.fbx     one per clip in shadow_clips.py and shadow_anim.py (the rig only, baked)
  SK_Shadow_Arms.fbx       both arms, skinned to the same skeleton: the first-person hands, whose
                           fingers play the FP* clips
  SK_Shadow_Trunk.fbx      the body below the neck without arms: what the player sees looking down
  shadow_front.png, shadow_side.png, shadow_pose_<clip>.png, shadow_report.json
"""
import importlib
import json
import math
import os
import sys
import time

import bmesh
import bpy

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import shadow_anim  # noqa: E402
from mathutils import Quaternion, Matrix, Vector
from mathutils.bvhtree import BVHTree
from mathutils.geometry import delaunay_2d_cdt

ADDON = "bl_ext.user_default.mpfb"
HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
OUT = os.path.join(REPO, "SourceArt", "Shadow")
T0 = time.time()

HEIGHT_M = 1.84          # placeholder height; the capsule is 1.84 m
TARGET_TRIS = 10000      # section 14: about 10,000 triangles
HAND_SCALE = 1.15        # "slightly large, fully articulated hands"
ARM_DROP_DEG = 76.0      # from horizontal (T-pose) toward the sides


def log(*a):
    print("[shadow %6.2fs]" % (time.time() - T0), *a, flush=True)


def mpfb(mod, name):
    return getattr(importlib.import_module(ADDON + "." + mod), name)


def with_active(obj, extra=()):
    sel = [obj] + list(extra)
    return bpy.context.temp_override(object=obj, active_object=obj, selected_objects=sel, selected_editable_objects=sel)


def clean_scene():
    for coll in (bpy.data.objects, bpy.data.meshes, bpy.data.materials, bpy.data.cameras, bpy.data.lights, bpy.data.armatures):
        for idb in list(coll):
            coll.remove(idb)


def build_body():
    if ADDON not in bpy.context.preferences.addons:
        if bpy.ops.preferences.addon_enable(module=ADDON) != {"FINISHED"}:
            raise RuntimeError("could not enable " + ADDON)
    HS = mpfb("services.humanservice", "HumanService")
    TS = mpfb("services.targetservice", "TargetService")
    clean_scene()
    macro = TS.get_default_macro_info_dict()
    macro.update({"gender": 0.85, "age": 0.5, "muscle": 0.62, "weight": 0.22, "proportions": 1.0, "height": 0.75})
    body = HS.create_human(macro_detail_dict=macro)
    rig = HS.add_builtin_rig(body, "game_engine")
    TS.bake_targets(body)
    for mod in list(body.modifiers):
        if mod.type == "MASK":  # removes the helper geometry
            with with_active(body):
                bpy.ops.object.modifier_apply(modifier=mod.name)
    keep_largest_island(body)
    return body, rig


def keep_largest_island(body):
    """Keeps only the largest connected piece of the mesh (the skin); helper pieces such as lash,
    brow and clothing proxies are separate islands that reshaping would stretch into slivers."""
    bm = bmesh.new()
    bm.from_mesh(body.data)
    bm.faces.ensure_lookup_table()
    seen, islands = set(), []
    for face in bm.faces:
        if face.index in seen:
            continue
        stack, island = [face], []
        seen.add(face.index)
        while stack:
            f = stack.pop()
            island.append(f)
            for e in f.edges:
                for g in e.link_faces:
                    if g.index not in seen:
                        seen.add(g.index)
                        stack.append(g)
        islands.append(island)
    islands.sort(key=len, reverse=True)
    doomed = [f for island in islands[1:] for f in island]
    bmesh.ops.delete(bm, geom=doomed, context="FACES")
    loose = [v for v in bm.verts if not v.link_faces]
    bmesh.ops.delete(bm, geom=loose, context="VERTS")
    bm.to_mesh(body.data)
    bm.free()
    log("kept the skin:", len(islands[0]), "faces; removed", len(islands) - 1, "loose pieces,", len(doomed), "faces")


def fit_height(body, rig):
    """Scale body and rig together to HEIGHT_M with the feet on z = 0. The body is unparented first
    (its armature modifier needs no parent), so the scale is applied once, not twice."""
    world = body.matrix_world.copy()
    body.parent = None
    body.matrix_world = world
    bpy.context.view_layer.update()
    zs = [(body.matrix_world @ v.co).z for v in body.data.vertices]
    scale = HEIGHT_M / (max(zs) - min(zs))
    floor = min(zs) * scale
    for ob in (body, rig):
        ob.matrix_world = Matrix.Translation((0, 0, -floor)) @ Matrix.Scale(scale, 4) @ ob.matrix_world
    bpy.context.view_layer.update()
    for ob in (rig, body):
        with with_active(ob):
            bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)


def bone_world(rig, name):
    b = rig.data.bones[name]
    return rig.matrix_world @ b.head_local, rig.matrix_world @ b.tail_local


def relax_arms(rig):
    """Rotate each upper arm down from the T-pose toward the side, in armature space."""
    bpy.context.view_layer.objects.active = rig
    bpy.ops.object.mode_set(mode="POSE")
    for side, sign in (("l", 1.0), ("r", -1.0)):
        pb = rig.pose.bones["upperarm_" + side]
        head, tail = Vector(pb.head), Vector(pb.tail)
        current = (tail - head).normalized()
        drop = math.radians(ARM_DROP_DEG)
        horizontal = Vector((1.0 if current.x > 0 else -1.0, 0.0, 0.0))  # straight out to the side
        target = (horizontal * math.cos(drop) + Vector((0, 0, -1)) * math.sin(drop)).normalized()
        R = current.rotation_difference(target).to_matrix().to_4x4()
        pb.matrix = Matrix.Translation(head) @ R @ Matrix.Translation(-head) @ pb.matrix
        bpy.context.view_layer.update()
        # The forearm follows the upper arm with a slight natural bend forward (the T-pose's elbow
        # bend would otherwise swing it out in front).
        lower = rig.pose.bones["lowerarm_" + side]
        lhead, ltail = Vector(lower.head), Vector(lower.tail)
        upper_dir = (Vector(pb.tail) - Vector(pb.head)).normalized()
        want = (upper_dir + Vector((0, -0.12, 0))).normalized()
        R2 = (ltail - lhead).normalized().rotation_difference(want).to_matrix().to_4x4()
        lower.matrix = Matrix.Translation(lhead) @ R2 @ Matrix.Translation(-lhead) @ lower.matrix
        bpy.context.view_layer.update()
    bpy.ops.object.mode_set(mode="OBJECT")


def apply_pose(body):
    if body.data.shape_keys:
        log("shape keys before posing:", len(body.data.shape_keys.key_blocks))
    for mod in list(body.modifiers):
        if mod.type == "ARMATURE":
            with with_active(body):
                bpy.ops.object.modifier_apply(modifier=mod.name)
        else:
            body.modifiers.remove(mod)


def group_weights(body):
    """Per vertex: {group name: weight}."""
    names = {g.index: g.name for g in body.vertex_groups}
    return [{names[g.group]: g.weight for g in v.groups} for v in body.data.vertices]


def smooth_weights(body, factor, repeat, limit=4, only=None):
    """Laplacian smoothing of every vertex group (on the vertices in `only`, or all), then the top
    `limit` weights renormalized to 1."""
    count = len(body.data.vertices)
    near = [[] for _ in range(count)]
    for e in body.data.edges:
        a, b = e.vertices
        near[a].append(b)
        near[b].append(a)
    w = [{g.group: g.weight for g in v.groups} for v in body.data.vertices]
    for _ in range(repeat):
        new = []
        for i in range(count):
            if not near[i] or (only is not None and i not in only):
                new.append(w[i])
                continue
            avg = {}
            for j in near[i]:
                for g, x in w[j].items():
                    avg[g] = avg.get(g, 0.0) + x / len(near[i])
            keys = sorted(set(avg) | set(w[i]))
            new.append({g: (1 - factor) * w[i].get(g, 0.0) + factor * avg.get(g, 0.0) for g in keys})
        w = new
    for group in body.vertex_groups:
        group.remove(list(range(count)))
    groups = list(body.vertex_groups)
    for i, d in enumerate(w):
        top = sorted(((x, g) for g, x in d.items() if x > 1e-4), reverse=True)[:limit]
        total = sum(x for x, _ in top)
        for x, g in top:
            groups[g].add([i], x / total, "REPLACE")


def faceless(body, rig):
    """Replace the head above the neck with a narrow faceless oval (the concept sheet): every vertex
    is projected onto an ellipsoid fitted to the head, blended in over the top of the neck."""
    neck, _ = bone_world(rig, "head")
    if body.data.shape_keys:
        # Shape keys would override edits to the vertex positions: fold them in first.
        with with_active(body):
            bpy.ops.object.shape_key_remove(all=True, apply_mix=True)
    # Teeth and tongue sit inside the mouth: remove them before the head is reshaped.
    inner = [g.index for g in body.vertex_groups if g.name.lower() in ("teeth", "tongue", "helper-tongue", "helper-upper-teeth", "helper-lower-teeth")]
    if inner:
        bm = bmesh.new()
        bm.from_mesh(body.data)
        layer = bm.verts.layers.deform.verify()
        doomed = [v for v in bm.verts if any(i in v[layer] and v[layer][i] > 0.5 for i in inner)]
        bmesh.ops.delete(bm, geom=doomed, context="VERTS")
        bm.to_mesh(body.data)
        bm.free()
        log("removed teeth and tongue:", len(doomed), "vertices")
    # The rig's head joint sits about at the mouth; the oval reaches 7.5 cm below it, past the jaw.
    chin = neck.z - 0.075
    top = max(v.co.z for v in body.data.vertices)
    skull = [v for v in body.data.vertices if v.co.z > neck.z + 0.05]
    center = Vector(((max(v.co.x for v in skull) + min(v.co.x for v in skull)) / 2,
                     (max(v.co.y for v in skull) + min(v.co.y for v in skull)) / 2 + 0.005,
                     (top + chin) / 2))
    # A narrow oval: narrower than the ears, deeper than wide, crown to chin tall.
    radii = Vector((0.07, 0.088, (top - chin) / 2))
    # Inner mouth and eye-socket geometry sits well inside the oval; projecting it would fold it
    # onto the surface as specks, so it goes first.
    bm = bmesh.new()
    bm.from_mesh(body.data)
    bm.normal_update()
    inner = []
    for v in bm.verts:
        if v.co.z > chin + 0.01:
            local = Vector(((v.co.x - center.x) / radii.x, (v.co.y - center.y) / radii.y, (v.co.z - center.z) / radii.z))
            outward = (v.co - center).normalized()
            # Deep inside, or an inside-facing surface (eye sockets, the mouth cavity, nostrils).
            if local.length < 0.78 or (local.length < 1.02 and v.normal.dot(outward) < -0.1):
                inner.append(v)
    bmesh.ops.delete(bm, geom=inner, context="VERTS")
    # Close the openings that leaves (the mouth, the eye sockets) so the oval has no holes.
    edges = [e for e in bm.edges if e.is_boundary and min(v.co.z for v in e.verts) > chin - 0.02]
    filled = bmesh.ops.holes_fill(bm, edges=edges, sides=0)
    bmesh.ops.triangulate(bm, faces=filled["faces"])
    log("filled head holes:", len(filled["faces"]), "faces")
    bm.to_mesh(body.data)
    bm.free()
    log("removed inner head geometry:", len(inner), "vertices")
    verts = [v for v in body.data.vertices if v.co.z > chin - 0.05]
    for v in verts:
        local = Vector(((v.co.x - center.x) / radii.x, (v.co.y - center.y) / radii.y, (v.co.z - center.z) / radii.z))
        if local.length < 1e-6:
            continue
        on = local.normalized()
        target = Vector((center.x + on.x * radii.x, center.y + on.y * radii.y, center.z + on.z * radii.z))
        blend = min(1.0, max(0.0, (v.co.z - (chin - 0.05)) / 0.05))  # fully oval from the chin up
        blend = blend * blend * (3 - 2 * blend)
        v.co = v.co.lerp(target, blend)
    # Relax the head on the oval: move each vertex toward its neighbours' average and back onto the
    # surface, repeatedly. Triangles even out and any sliver left by the projection lies flat.
    bm = bmesh.new()
    bm.from_mesh(body.data)
    bm.verts.ensure_lookup_table()

    def onto_oval(co):
        local = Vector(((co.x - center.x) / radii.x, (co.y - center.y) / radii.y, (co.z - center.z) / radii.z))
        on = local.normalized()
        return Vector((center.x + on.x * radii.x, center.y + on.y * radii.y, center.z + on.z * radii.z))

    head_verts = [v for v in bm.verts if v.co.z > chin + 0.015]
    for _ in range(25):
        moves = {}
        for v in head_verts:
            ring = [e.other_vert(v).co for e in v.link_edges]
            if ring:
                moves[v] = onto_oval(sum(ring, Vector()) / len(ring))
        for v, co in moves.items():
            v.co = co
    bm.to_mesh(body.data)
    bm.free()
    # Faces folded inside out by the reshaping would catch the chalk rim as specks: point every
    # face outward again.
    bm = bmesh.new()
    bm.from_mesh(body.data)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(body.data)
    bm.free()
    # A light smooth over the seam.
    group = body.vertex_groups.new(name="FacelessSeam")
    group.add([v.index for v in verts], 1.0, "REPLACE")
    mod = body.modifiers.new("Seam", "SMOOTH")
    mod.vertex_group = group.name
    mod.factor = 0.5
    mod.iterations = 4
    with with_active(body):
        bpy.ops.object.modifier_apply(modifier=mod.name)
    return center, radii


def big_hands(body, rig, weights):
    """Scale each hand about its wrist by HAND_SCALE, weighted by the hand and finger groups."""
    for side in ("l", "r"):
        wrist, _ = bone_world(rig, "hand_" + side)
        for v, w in zip(body.data.vertices, weights):
            share = sum(wt for g, wt in w.items() if g == "hand_" + side or (g.endswith("_" + side) and g.split("_")[0] in ("thumb", "index", "middle", "ring", "pinky")))
            if share > 0.0:
                v.co = wrist + (v.co - wrist) * (1.0 + (HAND_SCALE - 1.0) * min(1.0, share))


def decimate(body):
    tris = sum(len(p.vertices) - 2 for p in body.data.polygons)
    mod = body.modifiers.new("Decimate", "DECIMATE")
    mod.ratio = min(1.0, TARGET_TRIS / max(1, tris))
    with with_active(body):
        bpy.ops.object.modifier_apply(modifier=mod.name)
    return tris


def clean_head(body, centre, radii):
    """Filling the mouth and the eye sockets left folds and slivers that light catches as specks. The oval is
    simple, so its skin from the jaw up is made afresh: even points on it, stitched to the edge that is left
    of the neck. Then the head is looked at from
    every side: each ray must meet skin that faces it."""
    # The cut slopes: under the chin in front, where the mouth's folds reach, and up at the nape, where the
    # neck runs into the skull.
    def above(co, more=0.0):
        return co.z > centre.z - 0.52 * radii.z + 0.36 * radii.z * (co.y - centre.y) / radii.y + more

    def outward(co):
        return Vector(tuple((co[i] - centre[i]) / radii[i] ** 2 for i in range(3))).normalized()

    def onto(co):
        local = Vector(tuple((co[i] - centre[i]) / radii[i] for i in range(3))).normalized()
        return Vector(tuple(centre[i] + local[i] * radii[i] for i in range(3)))
    bm = bmesh.new()
    bm.from_mesh(body.data)
    layer, head = bm.verts.layers.deform.verify(), body.vertex_groups["head"].index
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if above(v.co)], context="VERTS")
    # What is left of the old skin inside the jaw goes too: only the one ring round the neck may be open.
    rim = {v for e in bm.edges if e.is_boundary for v in e.verts if above(v.co, -0.03)}
    ring, seen = [], set()
    bm.verts.index_update()
    for v in sorted(rim, key=lambda v: v.index):  # in the same order every time: a set's order is chance
        if v in seen:
            continue
        loop, stack = [], [v]
        seen.add(v)
        while stack:
            u = stack.pop()
            loop.append(u)
            for e in u.link_edges:
                w = e.other_vert(u)
                if e.is_boundary and w in rim and w not in seen:
                    seen.add(w)
                    stack.append(w)
        ring = max(ring, loop, key=len)
    for v in ring:
        v.co = onto(v.co)
    count, fresh = 900, []
    for i in range(count):
        z = 1 - 2 * (i + 0.5) / count
        way = Vector((math.cos(2.39996323 * i) * math.sqrt(1 - z * z), math.sin(2.39996323 * i) * math.sqrt(1 - z * z), z))
        spot = Vector(tuple(centre[k] + way[k] * radii[k] for k in range(3)))
        if above(spot, 0.004):
            v = bm.verts.new(spot)
            v[layer][head] = 1.0
            fresh.append(v)
    # Flattened like a map, seen from the neck, the edge is the map's border: every point of it is kept.
    order = [ring[0]]
    while len(order) < len(ring):
        order.append(next(v for v in ring if v not in order and any(e.is_boundary and e.other_vert(v) is order[-1] for e in v.link_edges)))
    down = Vector((0.0, -0.36, -1.0)).normalized()
    side = down.cross(Vector((1, 0, 0))).normalized()
    across = side.cross(down)

    def flat(co):
        local = Vector(tuple((co[i] - centre[i]) / radii[i] for i in range(3))).normalized()
        return Vector((local.dot(across), local.dot(side))) / (1.02 - local.dot(down))
    points = order + fresh
    _, _, faces, origins, _, _ = delaunay_2d_cdt([flat(v.co) for v in points], [], [list(range(len(order)))], 1, 1e-7)
    if any(len(o) != 1 for o in origins):
        raise RuntimeError("the edge of the head crosses itself")
    for face in faces:
        f = bm.faces.new([points[origins[i][0]] for i in face])
        f.smooth = True
        f.normal_update()
        if f.normal.dot(outward(f.calc_center_median())) < 0:
            f.normal_flip()
    log("a fresh head:", len(fresh), "points inside an edge of", len(ring))
    # Now and then the cut leaves a slit of three or four points under the chin, beside the ring: closed too.
    bmesh.ops.holes_fill(bm, edges=[e for e in bm.edges if e.is_boundary and above(e.verts[0].co, -0.03)], sides=8)
    left = [tuple(round(c, 4) for c in e.verts[0].co) for e in bm.edges if e.is_boundary and above(e.verts[0].co, -0.03)]
    if left:
        raise RuntimeError("the head is open at %s" % left[:6])
    tree = BVHTree.FromBMesh(bm)
    bm.to_mesh(body.data)
    bm.free()
    bad, count = 0, 4000
    for i in range(count):
        z = 1 - 1.85 * (i + 0.5) / count
        way = Vector((math.cos(2.39996323 * i) * math.sqrt(1 - z * z), math.sin(2.39996323 * i) * math.sqrt(1 - z * z), z))
        spot = Vector(tuple(centre[k] + way[k] * radii[k] for k in range(3)))
        if not above(spot, 0.006):
            continue  # the neck
        out = outward(spot)
        hit, normal, _, far = tree.ray_cast(spot + out * 0.05, -out)
        if hit is None or normal.dot(out) < 0.5 or abs(far - 0.05) > 0.01:
            bad += 1
            if bad < 12:
                log("  at", tuple(round(c, 4) for c in spot), "far", None if far is None else round(far, 3))
    if bad:
        raise RuntimeError("%d of %d looks at the head meet a hole or a fold" % (bad, count))
    log("the head is whole from", count, "sides")


def add_eyes(body, rig):
    """Slanted almond eyes on the face, angled down toward the centre (concept sheet)."""
    head, tail = bone_world(rig, "head")
    zs = [v.co.z for v in body.data.vertices]
    top = max(zs)
    # Eye line: just above the middle of the oval, from the chin (5 cm below the head joint) to the crown.
    z = (head.z - 0.05) + 0.55 * (top - (head.z - 0.05))
    log("head bone", tuple(round(c, 3) for c in head), tuple(round(c, 3) for c in tail), "crown", round(top, 3), "eye z", round(z, 3))
    bvh = BVHTree.FromObject(body, bpy.context.evaluated_depsgraph_get())
    eyes = []
    for name, x, slant in (("EyeLeft", 0.034, 16.0), ("EyeRight", -0.034, -16.0)):
        # MPFB humans face -Y: cast from in front of the face toward it.
        hit, normal, _, _ = bvh.ray_cast(Vector((x, -1.0, z)), Vector((0, 1, 0)))
        if hit is None:
            hit, normal, _, _ = bvh.ray_cast(Vector((x * 0.5, -1.0, z)), Vector((0, 1, 0)))
        if hit is None:
            raise RuntimeError("eye ray missed the face at x %.3f z %.3f" % (x, z))
        bpy.ops.mesh.primitive_uv_sphere_add(segments=16, ring_count=8, radius=1.0, location=hit + Vector((0, -0.004, 0)))
        eye = bpy.context.active_object
        eye.name = name
        eye.scale = (0.024, 0.006, 0.0085)
        eye.rotation_euler = (0.0, math.radians(slant), 0.0)
        with with_active(eye):
            bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
        # The eyes ride on the head bone.
        eye.vertex_groups.new(name="head").add([v.index for v in eye.data.vertices], 1.0, "REPLACE")
        eyes.append(eye)
    return eyes


def assign_slots(body, eyes):
    names = ["Body", "EyeLeft", "EyeRight"]
    mats = [bpy.data.materials.get(n) or bpy.data.materials.new(n) for n in names]
    for ob in [body] + eyes:
        ob.data.materials.clear()
    body.data.materials.append(mats[0])
    for index, eye in enumerate(eyes):
        eye.data.materials.append(mats[index + 1])
    # Join the eyes into the body; the slots stay separate.
    with with_active(body, eyes):
        bpy.ops.object.join()
    return body


ARM_BONES = {"%s_%s" % (b, side) for side in ("l", "r") for b in ("upperarm", "lowerarm", "hand")} | {
    "%s_%02d_%s" % (f, j, side) for side in ("l", "r") for f in shadow_anim.FINGERS for j in (1, 2, 3)}


def skinned_arms(body):
    """A copy of the skinned body with only the arms (shoulder to fingertips, both sides), still
    weighted to the whole skeleton, for the first-person hands."""
    arms = body.copy()
    arms.data = body.data.copy()
    bpy.context.scene.collection.objects.link(arms)
    names = {g.index: g.name for g in arms.vertex_groups}
    keep = set()
    for v in arms.data.vertices:
        bones = [g for g in v.groups if g.weight > 0.0]
        if bones and names[max(bones, key=lambda g: g.weight).group] in ARM_BONES:
            keep.add(v.index)
    bm = bmesh.new()
    bm.from_mesh(arms.data)
    bm.verts.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if v.index not in keep], context="VERTS")
    bm.to_mesh(arms.data)
    bm.free()
    arms.name = "SK_Shadow_Arms"
    log("first-person arm vertices", len(arms.data.vertices))
    return arms


def skinned_trunk(body):
    """The body below the neck without its arms, for looking down in first person: the neck and the arm
    holes are closed, since the player looks straight into them. No armpit is left behind either: what
    follows the arms or the shoulder blades more than the chest goes."""
    trunk = body.copy()
    trunk.data = body.data.copy()
    bpy.context.scene.collection.objects.link(trunk)
    names = {g.index: g.name for g in trunk.vertex_groups}
    gone = set()
    for v in trunk.data.vertices:
        arm = sum(g.weight for g in v.groups if names[g.group] in ARM_BONES)
        head = sum(g.weight for g in v.groups if names[g.group] in ("head", "neck_01"))
        if arm > 0.35 or head > 0.35:
            gone.add(v.index)
    bm = bmesh.new()
    bm.from_mesh(trunk.data)
    bm.verts.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[bm.verts[i] for i in gone], context="VERTS")
    # Islands (a fingertip's worth of skin) go too: only the largest piece stays.
    left, pieces = set(bm.verts), []
    while left:
        stack, piece = [left.pop()], []
        while stack:
            v = stack.pop()
            piece.append(v)
            for e in v.link_edges:
                w = e.other_vert(v)
                if w in left:
                    left.discard(w)
                    stack.append(w)
        pieces.append(piece)
    pieces.sort(key=len)
    bmesh.ops.delete(bm, geom=[v for piece in pieces[:-1] for v in piece], context="VERTS")
    # The edges it leaves are ragged: drawn smooth before they are closed.
    for _ in range(14):
        rim = {}
        for e in bm.edges:
            if e.is_boundary:
                for v in e.verts:
                    rim.setdefault(v, []).append(e.other_vert(v).co.copy())
        for v, near in rim.items():
            v.co = v.co.lerp(sum(near, Vector()) / len(near), 0.5)
    bmesh.ops.holes_fill(bm, edges=[e for e in bm.edges if e.is_boundary], sides=0)
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(trunk.data)
    bm.free()
    trunk.name = "SK_Shadow_Trunk"
    log("first-person trunk vertices", len(trunk.data.vertices))
    return trunk


def render(objs, path, view, rig=None):
    # GP_SKIP_RENDERS=1 skips the review images (they need a working GPU); the exports do not.
    if os.environ.get("GP_SKIP_RENDERS") == "1":
        return
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.light = "STUDIO"
    scene.display.shading.color_type = "MATERIAL"
    scene.render.resolution_x, scene.render.resolution_y = 600, 900
    for m in bpy.data.materials:
        m.diffuse_color = (0.02, 0.02, 0.02, 1) if m.name == "Body" else (0.8, 0.05, 0.05, 1)
    cam_data = bpy.data.cameras.new("Cam")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = 2.2
    cam = bpy.data.objects.new("Cam", cam_data)
    scene.collection.objects.link(cam)
    if view == "hand":
        # A close-up of the right hand (the Finger Gun), from the character's right side.
        bpy.context.view_layer.update()
        pb = rig.pose.bones["hand_r"]
        tip = rig.matrix_world @ pb.tail
        cam_data.ortho_scale = 0.35
        cam.location, cam.rotation_euler = (tip.x - 3, tip.y, tip.z), (math.radians(90), 0, math.radians(-90))
    elif view == "front":
        cam.location, cam.rotation_euler = (0, -5, 0.95), (math.radians(90), 0, 0)
    else:
        cam.location, cam.rotation_euler = (5, 0, 0.95), (math.radians(90), 0, math.radians(90))
    scene.camera = cam
    scene.world = scene.world or bpy.data.worlds.new("World")
    # Only the objects asked for (the first-person arms also sit in the scene).
    hidden = [o for o in scene.objects if o.type == "MESH" and o not in objs and not o.hide_render]
    for o in hidden:
        o.hide_render = True
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)
    for o in hidden:
        o.hide_render = False
    bpy.data.objects.remove(cam)


def crown(body, label):
    zs = [(body.matrix_world @ v.co).z for v in body.data.vertices]
    log("crown after", label, round(max(zs), 3), "verts", len(zs))


def export_skeletal(rig, body, path):
    bpy.ops.object.select_all(action="DESELECT")
    for ob in (rig, body):
        ob.select_set(True)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={"ARMATURE", "MESH"}, apply_unit_scale=True,
                             apply_scale_options="FBX_SCALE_NONE", global_scale=1.0, axis_forward="-Y", axis_up="Z",
                             bake_space_transform=False, use_mesh_modifiers=False, mesh_smooth_type="FACE", use_tspace=False,
                             add_leaf_bones=False, primary_bone_axis="Y", secondary_bone_axis="X", use_armature_deform_only=True,
                             armature_nodetype="NULL", bake_anim=False, path_mode="STRIP", embed_textures=False, colors_type="NONE")


def export_clip(rig, action, last, fps, path):
    """One clip, armature only. Unreal drops the "Armature" root node and with it the metres-to-
    centimetres scale, so Tools/editor/import_shadow.py imports clips at uniform scale 100."""
    scene = bpy.context.scene
    rig.animation_data.action = action
    scene.frame_start, scene.frame_end = 0, last
    scene.render.fps = fps
    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={"ARMATURE"}, apply_unit_scale=True,
                             apply_scale_options="FBX_SCALE_NONE", global_scale=1.0, axis_forward="-Y", axis_up="Z",
                             bake_space_transform=False, add_leaf_bones=False, primary_bone_axis="Y", secondary_bone_axis="X",
                             use_armature_deform_only=True, armature_nodetype="NULL", bake_anim=True,
                             bake_anim_use_all_bones=True, bake_anim_use_nla_strips=False, bake_anim_use_all_actions=False,
                             bake_anim_force_startend_keying=True, bake_anim_step=1.0, bake_anim_simplify_factor=0.0)
    rig.animation_data.action = None


def main():
    os.makedirs(OUT, exist_ok=True)
    body, rig = build_body()
    crown(body, "create")
    fit_height(body, rig)
    crown(body, "fit")
    relax_arms(rig)
    apply_pose(body)
    crown(body, "pose")
    bpy.context.view_layer.objects.active = rig
    bpy.ops.object.mode_set(mode="POSE")
    bpy.ops.pose.armature_apply()  # the relaxed pose becomes the rest pose, so bone positions match
    bpy.ops.object.mode_set(mode="OBJECT")
    head_centre, head_radii = faceless(body, rig)
    crown(body, "faceless")
    # Weights are read per vertex index, so only after faceless() has deleted the inner head.
    weights = group_weights(body)
    big_hands(body, rig, weights)
    source_tris = decimate(body)
    crown(body, "decimate")
    clean_head(body, head_centre, head_radii)
    eyes = add_eyes(body, rig)
    body = assign_slots(body, eyes)
    bone_names = {b.name for b in rig.data.bones}

    # The skinned body: only the skeleton's groups, an armature modifier, parented to the rig.
    for group in list(body.vertex_groups):
        if group.name not in bone_names:
            body.vertex_groups.remove(group)
    for mod in list(body.modifiers):
        body.modifiers.remove(mod)
    # Even out the skin weights so the shoulders and hips stretch smoothly, then make each vertex's
    # weights sum to one again.
    smooth_weights(body, factor=0.5, repeat=4)
    # The armpits fold when an arm swings far: spread the arm-to-chest blend over a wider band.
    joints = [bone_world(rig, "upperarm_" + side)[0] for side in ("l", "r")]
    shoulders = {v.index for v in body.data.vertices if min((v.co - j).length for j in joints) < 0.13}
    smooth_weights(body, factor=0.5, repeat=20, only=shoulders)
    body.modifiers.new("Armature", "ARMATURE").object = rig
    body.parent = rig
    with with_active(body):
        bpy.ops.object.shade_smooth()
    body.name = "SK_Shadow"
    rig.name = "Armature"
    rig.data.name = "SK_Shadow_Skeleton"

    # GP_SAVE_RIG=<file.blend>: only the finished body on its skeleton, for shadow_mocap.py to try clips on.
    if os.environ.get("GP_SAVE_RIG"):
        bpy.ops.wm.save_as_mainfile(filepath=os.environ["GP_SAVE_RIG"])
        return
    render([body], os.path.join(OUT, "shadow_front.png"), "front")
    render([body], os.path.join(OUT, "shadow_side.png"), "side")
    clips = shadow_anim.make_actions(rig)
    for name, frame, view in (("WindUpRed", 24, "side"), ("LungeRed", 6, "side"), ("Run", 13, "side"), ("Backpedal", 13, "side"), ("WindUpBoss", 40, "side"),
                              ("WindUpGreen", 34, "front"), ("Stagger", 12, "side"), ("Death", 16, "side"), ("Transition", 4, "front"),
                              ("StrafeLeft", 22, "front"), ("RunShoot", 20, "side"), ("WindUpBossLunge", 26, "side"), ("WindUpBossHeld", 40, "front"),
                              ("Shoot", 0, "hand"), ("Idle", 0, "hand"), ("FPShoot", 2, "hand"), ("FPDefend", 4, "hand")):
        shadow_anim.pose_at(rig, name, frame)
        suffix = "_hand" if view == "hand" else ""
        render([body], os.path.join(OUT, "shadow_pose_%s%s.png" % (name, suffix)), view, rig)
    # GP_STRIP="LungeBoss:0,4,9 Shoot:0,2" GP_STRIP_OUT=<folder>: those frames only, from the side and
    # the front, to look a clip over; nothing is exported.
    if os.environ.get("GP_STRIP"):
        for part in os.environ["GP_STRIP"].split():
            name, frames = part.split(":")
            for frame in frames.split(","):
                shadow_anim.pose_at(rig, name, int(frame))
                for view in ("side", "front"):
                    render([body], os.path.join(os.environ["GP_STRIP_OUT"], "%s_%s_%02d.png" % (name, view, int(frame))), view, rig)
        return
    # How fast each gait's planted foot really moves: GPCore/GPGait.h plays the clips by these.
    speeds = shadow_anim.foot_speeds(rig)
    for name, (speed, stray) in speeds.items():
        log("%s: planted foot %.1f cm/s, strays %.1f" % (name, speed, stray))
        kind = "long" if name.startswith("Long") else "run" if name.startswith("Run") else "back" if name.startswith("Back") else "side"
        if stray > 0.03 * speed or abs(speed - 100 * shadow_anim.GAITS[kind]["speed"]) > 0.03 * speed:
            raise RuntimeError("%s: the planted foot is not steady (the leg cannot reach its path)" % name)
    shadow_anim.pose_at(rig, "Idle", 0)
    for pb in rig.pose.bones:
        pb.rotation_quaternion = (1, 0, 0, 0)
        pb.location = (0, 0, 0)

    export_skeletal(rig, body, os.path.join(OUT, "SK_Shadow.fbx"))
    arms = skinned_arms(body)
    export_skeletal(rig, arms, os.path.join(OUT, "SK_Shadow_Arms.fbx"))
    trunk = skinned_trunk(body)
    render([trunk], os.path.join(OUT, "shadow_trunk.png"), "front")
    export_skeletal(rig, trunk, os.path.join(OUT, "SK_Shadow_Trunk.fbx"))
    for name, (action, last, fps) in clips.items():
        export_clip(rig, action, last, fps, os.path.join(OUT, "AN_Shadow_%s.fbx" % name))

    tris = {"body": sum(len(p.vertices) - 2 for p in body.data.polygons), "arms (first person)": sum(len(p.vertices) - 2 for p in arms.data.polygons)}
    report = {"height_m": HEIGHT_M, "source_triangles": source_tris, "triangles": tris, "bones": len(rig.data.bones),
              "clips": {n: c[1] + 1 for n, c in clips.items()},
              "foot_speed_cm_s": {n: round(v[0], 1) for n, v in speeds.items()}, "shoulder_m": [round(c, 4) for c in bone_world(rig, "upperarm_r")[0]],
              "head_centre_m": [round(c, 4) for c in head_centre], "head_radii_m": [round(c, 4) for c in head_radii],
              "slots": [m.name for m in body.data.materials], "seconds": round(time.time() - T0, 1)}
    with open(os.path.join(OUT, "shadow_report.json"), "w") as f:
        json.dump(report, f, indent=1)
    log("SUMMARY", json.dumps(report))


try:
    main()
except Exception:
    import traceback
    traceback.print_exc()
    sys.exit(1)
