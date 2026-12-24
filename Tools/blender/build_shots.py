# Builds the Shadows' shots: SM_Shot_Bolt (Green Eyes), SM_Shot_Slug (the Boss), SM_Shot_Fin (its sweep).
# Copyright 2026-2027 Cinqic. All rights reserved.
#
#   Tools/blender/run_blender.sh Tools/blender/build_shots.py
#   Tools/ue.sh editor_py Tools/editor/import_shots.py
#
# They were balls until 0.15.1. A shot flies straight at the player's eyes, and from there any round
# bullet is a ball again, so each shape is made to be known from the front: a three-pointed star, a
# four-bladed drill, an upright fin.
#
# Nose along +X, 1 unit = 1 m at component scale 1, where the shot's reach is 0.5 m. The nose is at
# 0.5, where the ball's front was, so a parry is read at the same distance as before. The stars reach a
# little past 0.5 so that from the front they show about as much as the ball did (0.51 and 0.73 of a
# square metre against 0.79): a far shot must not be harder to see. Two slots: Crimson (threat), Ink.
import math
import os

import bpy

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "SourceArt", "Shots")
CRIMSON, INK = 0, 1


class Shape:
    def __init__(self):
        self.verts, self.faces, self.slots = [], [], []

    def ring(self, points):
        first = len(self.verts)
        self.verts += points
        return list(range(first, first + len(points)))

    def face(self, corners, slot):
        self.faces.append(corners)
        self.slots.append(slot)

    def loft(self, rings, slot_of):
        """Joins rings (nose first) into a skin; a ring of one point is a tip."""
        ids = [self.ring(r) for r in rings]
        for a, b in zip(ids, ids[1:]):
            count = max(len(a), len(b))
            for k in range(count):
                n = (k + 1) % count
                slot = slot_of(k)
                if len(a) == 1:
                    self.face([a[0], b[k], b[n]], slot)
                elif len(b) == 1:
                    self.face([a[k], b[0], a[n]], slot)
                else:
                    self.face([a[k], b[k], b[n], a[n]], slot)

    def prism(self, outline, slot, half):
        """A blade: a flat outline of (x, y, z) with a thickness along the axis given by half."""
        a = self.ring([tuple(p[i] + half[i] * p[3] for i in range(3)) for p in outline])
        b = self.ring([tuple(p[i] - half[i] * p[3] for i in range(3)) for p in outline])
        self.face(a, slot)
        self.face(b[::-1], slot)
        for k in range(len(a)):
            n = (k + 1) % len(a)
            self.face([a[n], a[k], b[k], b[n]], slot)

    def export(self, name):
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata(self.verts, [], self.faces)
        for slot in ("Crimson", "Ink"):
            mesh.materials.append(bpy.data.materials.get(slot) or bpy.data.materials.new(slot))
        for polygon, slot in zip(mesh.polygons, self.slots):
            polygon.material_index = slot
            polygon.use_smooth = False
        mesh.validate()
        ob = bpy.data.objects.new(name, mesh)
        bpy.context.scene.collection.objects.link(ob)
        bpy.ops.object.select_all(action="DESELECT")
        ob.select_set(True)
        bpy.context.view_layer.objects.active = ob
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.mesh.normals_make_consistent(inside=False)
        bpy.ops.object.mode_set(mode="OBJECT")
        bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, name + ".fbx"), use_selection=True, object_types={"MESH"},
                                 apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE", global_scale=1.0,
                                 axis_forward="-Y", axis_up="Z", bake_space_transform=False, mesh_smooth_type="FACE",
                                 path_mode="STRIP", embed_textures=False, colors_type="NONE", bake_anim=False)
        print("GP shots:", name, len(mesh.polygons), "faces")


def star(x, points, outer, inner, turn):
    """A star across the shot's way: tips at outer, valleys at inner, turned by degrees."""
    out = []
    for k in range(points * 2):
        angle = math.radians(turn + 90.0) + math.pi * k / points
        radius = outer if k % 2 == 0 else inner
        out.append((x, radius * math.cos(angle), radius * math.sin(angle)))
    return out


def bolt():
    """Green Eyes: slim and quick, three swept points and a long tail; an ink needle for a nose."""
    s = Shape()
    s.loft([[(0.36, 0, 0)], star(0.08, 3, 0.36, 0.17, 0), star(-0.35, 3, 0.86, 0.23, 8), star(-0.75, 3, 0.5, 0.14, 18),
            star(-1.9, 3, 0.12, 0.04, 40), [(-3.2, 0, 0)]], lambda k: CRIMSON)
    s.loft([[(0.5, 0, 0)], star(0.08, 3, 0.2, 0.17, 60), [(-0.1, 0, 0)]], lambda k: INK)
    return s


def slug():
    """The Boss: a heavy drill, four twisted blades with one side of each in ink, so it is seen to turn."""
    s = Shape()
    s.loft([[(0.36, 0, 0)], star(0.2, 4, 0.44, 0.26, -14), star(-0.25, 4, 0.68, 0.38, 0), star(-0.75, 4, 0.58, 0.3, 26),
            star(-1.3, 4, 0.28, 0.12, 60), star(-1.9, 4, 0.12, 0.05, 95), [(-2.6, 0, 0)]], lambda k: INK if k % 2 else CRIMSON)
    s.loft([[(0.5, 0, 0)], star(0.3, 4, 0.13, 0.13, 0), star(0.1, 4, 0.2, 0.2, 0), [(-0.1, 0, 0)]], lambda k: INK)
    return s


def fin():
    """The low sweep: a fin cutting along the floor, on a pair of swept wings."""
    s = Shape()
    # (x, y, z, thickness): the wings lie flat, the fin stands.
    for side in (1, -1):
        s.prism([(0.5, 0, 0, 0.3), (-0.1, 0.45 * side, 0, 0.7), (-0.95, 0.95 * side, 0, 0.1), (-0.55, 0.35 * side, 0, 0.8), (-0.6, 0, 0, 1.0)],
                CRIMSON, (0, 0, 0.09))
    s.prism([(0.42, 0, 0.0, 0.3), (0.0, 0, 0.22, 0.9), (-0.55, 0, 0.62, 0.15), (-0.5, 0, 0.25, 1.0), (-1.5, 0, 0.02, 0.1), (-0.5, 0, -0.2, 0.8)],
            CRIMSON, (0, 0.13, 0))
    s.prism([(0.2, 0, -0.05, 0.4), (-0.1, 0, 0.12, 1.0), (-0.4, 0, 0.3, 0.5), (-0.4, 0, 0.0, 1.0)], INK, (0, 0.17, 0))
    return s


os.makedirs(OUT, exist_ok=True)
for ob in list(bpy.data.objects):
    bpy.data.objects.remove(ob)
for name, make in (("SM_Shot_Bolt", bolt), ("SM_Shot_Slug", slug), ("SM_Shot_Fin", fin)):
    make().export(name)
if os.environ.get("GP_REVIEW"):
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.light = "FLAT"
    scene.display.shading.color_type = "MATERIAL"
    scene.display.shading.show_object_outline = True
    scene.render.resolution_x = scene.render.resolution_y = 380
    bpy.data.materials["Crimson"].diffuse_color = (0.78, 0.01, 0.024, 1)
    bpy.data.materials["Ink"].diffuse_color = (0.01, 0.01, 0.012, 1)
    scene.world = scene.world or bpy.data.worlds.new("World")
    scene.world.color = (0.5, 0.5, 0.5)
    data = bpy.data.cameras.new("Cam")
    cam = bpy.data.objects.new("Cam", data)
    scene.collection.objects.link(cam)
    scene.camera = cam
    for ob in [o for o in scene.objects if o.type == "MESH"]:
        for other in scene.objects:
            other.hide_render = other.type == "MESH" and other is not ob
        for view, where in (("front", (6, 0, 0.0)), ("near", (4, 1.2, 0.9)), ("side", (-1.2, -7, 0.8))):
            from mathutils import Vector
            target = Vector((0, 0, 0)) if view != "side" else Vector((-1.2, 0, 0))
            cam.location = where
            cam.rotation_euler = (target - Vector(where)).to_track_quat("-Z", "Y").to_euler()
            data.lens = 120 if view == "front" else 60
            scene.render.filepath = os.path.join(os.environ["GP_REVIEW"], "%s_%s.png" % (ob.name, view))
            bpy.ops.render.render(write_still=True)
