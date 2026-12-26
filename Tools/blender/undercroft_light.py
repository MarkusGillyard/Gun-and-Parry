# The Undercroft's light, worked out once in Cycles and carried by the stones themselves.
# Copyright 2026-2027 Cinqic. All rights reserved.
#
# Every candle, torch, hearth and window lights the finished hall, with all the light that bounces from
# stone to stone. For each corner of each face four tiny probes stand just off the surface: one facing
# straight out gives the colour of the light, three tilted ones tell which way it comes from. The materials
# use both (Tools/editor/shaders/Light.hlsl), so carved detail still catches the light, at no cost per frame.
import math
import os

import bpy
import numpy as np

FLIP = np.array((0.01, -0.01, 0.01))  # game centimetres to Blender metres
TILT = math.radians(48)


def device():
    prefs = bpy.context.preferences.addons["cycles"].preferences
    for kind in ("OPTIX", "CUDA"):
        try:
            prefs.compute_device_type = kind
        except TypeError:
            continue
        prefs.get_devices()
        found = [d for d in prefs.devices if d.type == kind]
        if found:
            for d in prefs.devices:
                d.use = d.type == kind
            bpy.context.scene.cycles.device = "GPU"
            return kind
    bpy.context.scene.cycles.device = "CPU"
    return "CPU"


def add_scene(parts, albedo):
    """parts: (name, V, faces) in game space; albedo(name) gives the colour light bounces off."""
    made = {}
    for name, v, faces in parts:
        colour = albedo(name)
        me = bpy.data.meshes.new("bake_" + name)
        me.from_pydata((v * FLIP).tolist(), [], faces)
        if colour not in made:
            mat = bpy.data.materials.new("albedo")
            mat.use_nodes = True
            nodes = mat.node_tree.nodes
            nodes.clear()
            out, bsdf = nodes.new("ShaderNodeOutputMaterial"), nodes.new("ShaderNodeBsdfDiffuse")
            bsdf.inputs["Color"].default_value = (*colour, 1)
            mat.node_tree.links.new(bsdf.outputs[0], out.inputs[0])
            made[colour] = mat
        me.materials.append(made[colour])
        ob = bpy.data.objects.new("bake_" + name, me)
        bpy.context.scene.collection.objects.link(ob)


def add_lights(lights):
    for i, light in enumerate(lights):
        if light["kind"] == "area":
            data = bpy.data.lights.new(f"L{i}", "AREA")
            data.shape, data.size, data.size_y = "RECTANGLE", light["size"][0] / 100, light["size"][1] / 100
        else:
            data = bpy.data.lights.new(f"L{i}", "POINT")
            data.shadow_soft_size = light["size"] / 100
        data.color, data.energy = light["color"], light["power"]
        ob = bpy.data.objects.new(f"L{i}", data)
        ob.location = tuple(np.asarray(light["at"]) * FLIP)
        if light["kind"] == "area":
            from mathutils import Vector
            ob.rotation_euler = Vector(tuple(np.asarray(light["way"]) * np.array((1, -1, 1)))).to_track_quat("-Z", "Y").to_euler()
        bpy.context.scene.collection.objects.link(ob)


def bake(points, normals, samples):
    """Light arriving at each point (N x 3, linear): what a white surface facing `normals` would show."""
    count = len(points)
    side = math.ceil(math.sqrt(count))
    n = normals * np.array((1, -1, 1))
    other = np.where(np.abs(n[:, 2:3]) < 0.9, np.array(((0, 0, 1.0),)), np.array(((1.0, 0, 0),)))
    t = np.cross(other, n)
    t /= np.linalg.norm(t, axis=1, keepdims=True)
    b = np.cross(n, t)
    p, e = points * FLIP, 0.0006
    corners = np.stack([p - t * e - b * e, p + t * 3 * e - b * e, p - t * e + b * 3 * e], axis=1).reshape(-1, 3)
    me = bpy.data.meshes.new("Probes")
    me.vertices.add(count * 3)
    me.vertices.foreach_set("co", corners.ravel())
    me.loops.add(count * 3)
    me.loops.foreach_set("vertex_index", np.arange(count * 3))
    me.polygons.add(count)
    me.polygons.foreach_set("loop_start", np.arange(count) * 3)
    me.update()
    i = np.arange(count)
    x, y = (i % side) / side, (i // side) / side
    px = 1.0 / side
    uv = np.stack([np.stack([x, y], 1), np.stack([x + 1.9 * px, y], 1), np.stack([x, y + 1.9 * px], 1)], 1).reshape(-1, 2) + 0.02 * px
    layer = me.uv_layers.new(name="UV")
    layer.data.foreach_set("uv", uv.astype(np.float32).ravel())
    image = bpy.data.images.new("Light", side, side, float_buffer=True)
    image.colorspace_settings.name = "Non-Color"
    mat = bpy.data.materials.new("Probe")
    mat.use_nodes = True
    nodes = mat.node_tree.nodes
    nodes.clear()
    out, bsdf, tex = nodes.new("ShaderNodeOutputMaterial"), nodes.new("ShaderNodeBsdfDiffuse"), nodes.new("ShaderNodeTexImage")
    bsdf.inputs["Color"].default_value = (1, 1, 1, 1)
    mat.node_tree.links.new(bsdf.outputs[0], out.inputs[0])
    tex.image = image
    nodes.active = tex
    me.materials.append(mat)
    ob = bpy.data.objects.new("Probes", me)
    bpy.context.scene.collection.objects.link(ob)
    for ray in ("diffuse", "glossy", "transmission", "volume_scatter", "shadow"):
        setattr(ob, "visible_" + ray, False)  # not "camera": hidden from that, nothing is baked
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    c = scene.cycles
    c.samples, c.use_adaptive_sampling, c.use_denoising = samples, False, False
    c.max_bounces = c.diffuse_bounces = 6
    c.sample_clamp_indirect = 4.0
    c.caustics_reflective = c.caustics_refractive = False
    c.use_light_tree = True
    scene.render.bake.margin = 0
    scene.render.bake.use_clear = True
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.object.bake(type="DIFFUSE", pass_filter={"DIRECT", "INDIRECT"}, margin=0, use_clear=True)
    data = np.empty(side * side * 4, dtype=np.float32)
    image.pixels.foreach_get(data)
    bpy.data.objects.remove(ob)
    bpy.data.images.remove(image)
    return data.reshape(-1, 4)[:count, :3].astype(float)


AIR_CELL, AIR_SIDE = 50.0, 80                       # cm between places; the hall is AIR_SIDE of them square
AIR_FLOORS = (-110.0, 20.0, 110.0, 200.0, 330.0)    # heights: down in the Pit, shin, chest, over a head, the top of a bounce
AIR_WAYS = np.array(((1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1)), dtype=float)


def light_air(path, samples=256):
    """The light in the air where anyone can stand, for the Shadows and the player's hands (ShadowSkin.hlsl):
    at every place, what a white card facing each of the six ways would show. Written as one picture of
    30 slices side by side (each way's five heights, lowest first), which the editor folds into a volume."""
    middle = (np.arange(AIR_SIDE) + 0.5) * AIR_CELL - AIR_CELL * AIR_SIDE / 2
    y, x = np.meshgrid(middle, middle, indexing="ij")
    floor = np.stack([x.ravel(), y.ravel()], axis=1)
    p = np.concatenate([np.column_stack([floor, np.full(len(floor), z)]) for z in AIR_FLOORS])
    got = np.concatenate([bake(p, np.tile(way, (len(p), 1)), samples) for way in AIR_WAYS]).reshape(6, len(AIR_FLOORS), AIR_SIDE, AIR_SIDE, 3)
    # Places inside a wall or under the floor see nothing: they take what their neighbours get, so the light
    # does not fade beside every pillar.
    luma = got @ np.array((0.2126, 0.7152, 0.0722))
    seen = (luma > 0.01).sum(axis=0) >= 4
    print(f"light: air, {len(p)} places, {(~seen).sum()} of them in the stone", flush=True)
    for _ in range(AIR_SIDE):
        if seen.all():
            break
        total, weight = np.zeros_like(got), np.zeros(seen.shape)
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
            total += np.roll(got * seen[None, ..., None], (dy, dx), axis=(2, 3))
            weight += np.roll(seen, (dy, dx), axis=(1, 2))
        fill = ~seen & (weight > 0)
        if not fill.any():
            got[:, ~seen] = got[:, seen].mean(axis=1, keepdims=True)
            break
        got[:, fill] = (total / np.maximum(weight, 1)[None, ..., None])[:, fill]
        seen |= fill
    # Beside a flame the light has no upper end. Level it off, keeping its colour, so one step is never a jump;
    # then ease each place into its neighbours, so nothing crawls over a body as it walks.
    luma = got @ np.array((0.2126, 0.7152, 0.0722))
    got /= (1 + luma / 3.0)[..., None]
    for axis in (2, 3):
        wide = np.pad(got, [(1, 1) if a == axis else (0, 0) for a in range(5)], mode="edge")
        got = 0.5 * got + 0.25 * (np.take(wide, range(AIR_SIDE), axis) + np.take(wide, range(2, AIR_SIDE + 2), axis))
    print("light: air, median %.3f, 5%% %.3f, 95%% %.3f, most %.2f" % (*np.percentile(luma, (50, 5, 95)), luma.max()), flush=True)
    slices = got.reshape(-1, AIR_SIDE, AIR_SIDE, 3)
    wide = np.concatenate(list(slices), axis=1).astype(np.float32)
    h, w = wide.shape[:2]
    image = bpy.data.images.new("Air", w, h, float_buffer=True, alpha=False)
    image.colorspace_settings.name = "Non-Color"
    # Blender's rows run upward and a texture's run downward: the first row written is the hall's -Y side.
    image.pixels.foreach_set(np.concatenate([wide[::-1], np.ones((h, w, 1), np.float32)], axis=2).ravel())
    image.filepath_raw, image.file_format = path, "OPEN_EXR"
    image.save()
    np.save(os.path.splitext(path)[0] + ".npy", got.astype(np.float32))


def light_vertices(parts, samples=192):
    """parts: dicts with V, N (per vertex, game space) and C (face centre per vertex). Adds L (n x 3) and G (n x 3)."""
    v = np.concatenate([p["V"] for p in parts])
    n = np.concatenate([p["N"] for p in parts])
    c = np.concatenate([p["C"] for p in parts])
    n = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
    inward = c - v
    far = np.linalg.norm(inward, axis=1, keepdims=True)
    spot = v + n * 2.5 + inward / np.maximum(far, 1e-6) * np.minimum(3.0, far * 0.35)
    key = np.concatenate([np.round(spot / 4.0), np.round(n * 6)], axis=1).astype(np.int32)
    _, first, back = np.unique(key, axis=0, return_index=True, return_inverse=True)
    back = back.ravel()
    p, m = spot[first], n[first]
    middle = c[first] + m * 2.5
    other = np.where(np.abs(m[:, 2:3]) < 0.9, np.array(((0, 0, 1.0),)), np.array(((1.0, 0, 0),)))
    t = np.cross(other, m)
    t /= np.linalg.norm(t, axis=1, keepdims=True)
    b = np.cross(m, t)
    ways, normals = [], [m]
    for k in range(3):
        a = math.tau * k / 3
        d = t * math.cos(a) + b * math.sin(a)
        ways.append(d)
        normals.append(m * math.cos(TILT) + d * math.sin(TILT))
    count = len(p)
    print(f"light: {len(v)} corners, {count} places, 4 probes each", flush=True)
    got = bake(np.concatenate([p] * 4), np.concatenate(normals), samples)
    # A corner buried in another stone (a wall behind a column) sees nothing at all: it takes the light from
    # further in on its own face, and at last from its face's middle.
    normals = np.stack(normals)
    for share in (0.5, 1.0):
        dark = np.flatnonzero(got[:count].sum(axis=1) < 2e-4)
        print(f"light: {len(dark)} buried corners", flush=True)
        if not len(dark):
            break
        again = bake(np.tile(p[dark] + (middle[dark] - p[dark]) * share, (4, 1)), normals[:, dark].reshape(-1, 3), samples)
        for k in range(4):
            got[dark + k * count] = again[len(dark) * k:len(dark) * (k + 1)]
    # What is still dark is behind something, but its edge may show: it takes what its nearest neighbours that
    # face the same way get. Only stones with no such neighbour are truly out of sight.
    dark = got[:count].sum(axis=1) < 2e-4
    for size in (30.0, 45.0):
        for shift in (0.0, 0.5):
            place = np.concatenate([np.floor(p / size + shift), np.round(m * 1.4)], axis=1).astype(np.int32)
            _, which = np.unique(place, axis=0, return_inverse=True)
            which = which.ravel()
            weight = np.bincount(which, ~dark).astype(float)
            fill = dark & (weight[which] > 0)
            for k in range(4):
                for c3 in range(3):
                    mean = np.bincount(which, got[k * count:(k + 1) * count, c3] * ~dark) / np.maximum(weight, 1)
                    got[k * count:(k + 1) * count, c3][fill] = mean[which][fill]
            dark &= ~fill
    colour = got[:count]
    luma = got @ np.array((0.2126, 0.7152, 0.0722))
    pull = sum(luma[count * (k + 1):count * (k + 2)][:, None] * ways[k] for k in range(3)) * (2 / 3) / math.sin(TILT)
    # Sculpture is finer than the light needs to be: neighbours are averaged, so its folds do not look dirty.
    rough = np.concatenate([np.full(len(q["V"]), bool(q.get("soft"))) for q in parts])
    soft = np.zeros(count, bool)
    soft[back[rough]] = True
    for size in (11.0, 17.0):
        place = np.concatenate([np.floor(p / size + 0.37), np.round(m * 1.6)], axis=1).astype(np.int32)[soft]
        if len(place):
            _, which = np.unique(place, axis=0, return_inverse=True)
            which = which.ravel()
            weight = np.maximum(np.bincount(which), 1)
            for field in (colour, pull):
                for c3 in range(3):
                    field[soft, c3] = 0.35 * field[soft, c3] + 0.65 * (np.bincount(which, field[soft, c3]) / weight)[which]
    colour, pull = colour[back], pull[back]
    at = 0
    for part in parts:
        size = len(part["V"])
        part["L"], part["G"] = colour[at:at + size], pull[at:at + size]
        at += size
    print("light: median %.3f, 5%% %.3f, 95%% %.3f, most %.2f" % (*np.percentile(luma[:count], (50, 5, 95)), luma[:count].max()), flush=True)
