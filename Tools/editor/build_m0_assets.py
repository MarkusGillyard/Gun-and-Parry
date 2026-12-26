# Builds the M0 assets from text: the palette collection, the post-process passes, the swatch
# materials, DA_Tuning (only if missing: Markus's tuning is never overwritten), DT_Waves and the
# five-color test map. Re-running it rebuilds everything except DA_Tuning.
# Copyright 2026-2027 Cinqic. All rights reserved.
#
#   Tools/ue.sh editor_py Tools/editor/build_m0_assets.py
#
# The HLSL lives in Tools/editor/shaders/ so it can be reviewed as text; the palette in
# Data/Palette.json. Nothing is imported (only engine basic shapes are placed), so an earlier
# project's lesson about material slots set in the import session not persisting does not apply here.
import json
import os
import sys

import unreal

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SHADERS = os.path.join(os.path.dirname(__file__), "shaders")
LOOK = "/Game/GunParry/Look"
DATA = "/Game/GunParry/Data"
MAPS = "/Game/GunParry/Maps"
MAP = f"{MAPS}/L_ColorProof"

NAMES = ["Ink", "Chalk", "Crimson", "Azure", "Emerald"]

# Look settings (scalars in MPC_FiveColor, adjustable without code).
SCALARS = {
    "ColorPassOn": 1.0,
    "OutlineOn": 1.0,
    # Display-space luma at or below GreyLow is ink black, at or above GreyHigh chalk white.
    "GreyLow": 0.06,
    "GreyHigh": 0.80,
    # Chroma (max - min channel) at which a pixel counts as colored and snaps to a hue.
    "ChromaMin": 0.12,
    # Outline: relative depth change and normal bend (1 - cos angle) that draw a line.
    "OutlineDepthThreshold": 0.04,
    "OutlineNormalThreshold": 0.35,
}

MEL = unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
ASSETS = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)


def log(text):
    unreal.log(f"GP build_m0_assets: {text}")


def read(name):
    with open(os.path.join(SHADERS, name), encoding="utf-8") as handle:
        return handle.read()


def palette():
    with open(os.path.join(REPO, "Data", "Palette.json"), encoding="utf-8") as handle:
        data = json.load(handle)
    out = {}
    for name in NAMES:
        hexcode = data[name].lstrip("#")
        srgb = unreal.Color(r=int(hexcode[0:2], 16), g=int(hexcode[2:4], 16), b=int(hexcode[4:6], 16), a=255)
        # FLinearColor(FColor) converts from sRGB exactly as the engine does everywhere else.
        out[name] = unreal.MathLibrary.conv_color_to_linear_color(srgb)
    return out


def fresh(name, folder, cls, factory):
    path = f"{folder}/{name}"
    if ASSETS.does_asset_exist(path):
        ASSETS.delete_asset(path)
    asset = TOOLS.create_asset(name, folder, cls, factory)
    if asset is None:
        raise RuntimeError("could not create " + path)
    return asset


def build_mpc(colors):
    mpc = fresh("MPC_FiveColor", LOOK, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    vectors = []
    for name in NAMES:
        param = unreal.CollectionVectorParameter()
        param.set_editor_property("parameter_name", name)
        param.set_editor_property("default_value", colors[name])
        vectors.append(param)
    scalars = []
    for name, value in SCALARS.items():
        param = unreal.CollectionScalarParameter()
        param.set_editor_property("parameter_name", name)
        param.set_editor_property("default_value", value)
        scalars.append(param)
    mpc.set_editor_property("vector_parameters", vectors)
    mpc.set_editor_property("scalar_parameters", scalars)
    ASSETS.save_loaded_asset(mpc, only_if_is_dirty=False)
    log("MPC_FiveColor: " + ", ".join(f"{n}={colors[n]}" for n in NAMES))
    return mpc


def collection_param(material, mpc, name, x, y):
    node = MEL.create_material_expression(material, unreal.MaterialExpressionCollectionParameter, x, y)
    node.set_editor_property("collection", mpc)
    node.set_editor_property("parameter_name", name)
    return node


def custom_node(material, code, inputs, x, y, description):
    node = MEL.create_material_expression(material, unreal.MaterialExpressionCustom, x, y)
    node.set_editor_property("code", code)
    node.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    node.set_editor_property("description", description)
    custom_inputs = []
    for name in inputs:
        entry = unreal.CustomInput()
        entry.set_editor_property("input_name", name)
        custom_inputs.append(entry)
    node.set_editor_property("inputs", custom_inputs)
    return node


def scene_texture(material, texture_id, x, y):
    node = MEL.create_material_expression(material, unreal.MaterialExpressionSceneTexture, x, y)
    node.set_editor_property("scene_texture_id", texture_id)
    return node


def connect(source, target, pin, output=""):
    if not MEL.connect_material_expressions(source, output, target, pin):
        raise RuntimeError(f"could not connect {source.get_name()} to {pin}")


def post_process_material(name, priority):
    material = fresh(name, LOOK, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    material.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
    material.set_editor_property("blendable_priority", priority)
    return material


def finish(material):
    MEL.recompile_material(material)
    ASSETS.save_loaded_asset(material, only_if_is_dirty=False)
    log(f"{material.get_name()} saved")


def build_snap(mpc):
    # Priority 10: after the outline (0), so the outline's ink edges are snapped too and every
    # final pixel is on the palette.
    material = post_process_material("M_PP_ColorSnap", 10)
    pins = ["Scene"] + NAMES + ["GreyLow", "GreyHigh", "ChromaMin", "On"]
    node = custom_node(material, read("ColorSnap.hlsl"), pins, -300, 0, "Five-color snap")
    scene = scene_texture(material, unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0, -800, -200)
    connect(scene, node, "Scene", "Color")
    y = -100
    for name, mpc_name in [(n, n) for n in NAMES] + [("GreyLow", "GreyLow"), ("GreyHigh", "GreyHigh"), ("ChromaMin", "ChromaMin"), ("On", "ColorPassOn")]:
        connect(collection_param(material, mpc, mpc_name, -800, y), node, name)
        y += 80
    MEL.connect_material_property(node, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    finish(material)


def build_grade(mpc):
    """The hall's last pass: natural colour, with the three signal colours set exactly (Grade.hlsl)."""
    material = post_process_material("M_PP_Grade", 10)
    node = custom_node(material, read("Grade.hlsl"), ["Scene", "Crimson", "Azure", "Emerald", "On"], -300, 0, "Grade")
    connect(scene_texture(material, unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0, -800, -200), node, "Scene", "Color")
    for index, (name, mpc_name) in enumerate([(n, n) for n in ("Crimson", "Azure", "Emerald")] + [("On", "ColorPassOn")]):
        connect(collection_param(material, mpc, mpc_name, -800, -100 + index * 80), node, name)
    MEL.connect_material_property(node, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    finish(material)


def build_outline(mpc, name, use_normals):
    material = post_process_material(name, 0)
    code = read("Outline.hlsl").replace("GP_USE_NORMALS", "1" if use_normals else "0")
    pins = ["Scene", "Ink", "On", "DepthThreshold", "NormalThreshold", "DepthDummy"] + (["NormalDummy"] if use_normals else [])
    node = custom_node(material, code, pins, -300, 0, "Ink outline" + ("" if use_normals else " (depth only)"))
    connect(scene_texture(material, unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0, -800, -300), node, "Scene", "Color")
    connect(scene_texture(material, unreal.SceneTextureId.PPI_SCENE_DEPTH, -800, -150), node, "DepthDummy", "Color")
    if use_normals:
        connect(scene_texture(material, unreal.SceneTextureId.PPI_WORLD_NORMAL, -800, -50), node, "NormalDummy", "Color")
    connect(collection_param(material, mpc, "Ink", -800, 50), node, "Ink")
    connect(collection_param(material, mpc, "OutlineOn", -800, 130), node, "On")
    connect(collection_param(material, mpc, "OutlineDepthThreshold", -800, 210), node, "DepthThreshold")
    connect(collection_param(material, mpc, "OutlineNormalThreshold", -800, 290), node, "NormalThreshold")
    MEL.connect_material_property(node, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    finish(material)


def primitive_scalar(material, name, index, x, y):
    node = MEL.create_material_expression(material, unreal.MaterialExpressionScalarParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("use_custom_primitive_data", True)
    node.set_editor_property("primitive_data_index", index)
    return node


def signal_glow(material, hue, brightness, x, y):
    """A palette colour at a brightness that never bleaches it (SignalGlow.hlsl)."""
    node = custom_node(material, read("SignalGlow.hlsl"), ["Hue", "Glow"], x, y, "Signal glow")
    connect(hue, node, "Hue")
    connect(brightness, node, "Glow")
    return node


def build_swatch(mpc, name, unlit):
    """Swatch material: color index in custom primitive data 0, brightness (unlit only) in 1."""
    material = fresh(name, LOOK, unreal.Material, unreal.MaterialFactoryNew())
    pick = custom_node(material, read("SwatchColor.hlsl"), ["Index"] + NAMES, -400, 0, "Palette color by index")
    connect(primitive_scalar(material, "ColorIndex", 0, -800, -150), pick, "Index")
    y = -50
    for color in NAMES:
        connect(collection_param(material, mpc, color, -800, y), pick, color)
        y += 80
    if unlit:
        material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
        glow = signal_glow(material, pick, primitive_scalar(material, "Brightness", 1, -400, 200), -150, 0)
        MEL.connect_material_property(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    else:
        MEL.connect_material_property(pick, "", unreal.MaterialProperty.MP_BASE_COLOR)
        rough = MEL.create_material_expression(material, unreal.MaterialExpressionConstant, -300, 250)
        rough.set_editor_property("r", 1.0)
        MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
        spec = MEL.create_material_expression(material, unreal.MaterialExpressionConstant, -300, 330)
        spec.set_editor_property("r", 0.0)
        MEL.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
    finish(material)
    return material


def build_tuning():
    path = f"{DATA}/DA_Tuning"
    if ASSETS.does_asset_exist(path):
        log("DA_Tuning exists; left as it is")
        return
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", unreal.GPTuning)
    asset = TOOLS.create_asset("DA_Tuning", DATA, unreal.GPTuning, factory)
    ASSETS.save_loaded_asset(asset, only_if_is_dirty=False)
    log("DA_Tuning created with the Appendix A defaults")


def spawn_mesh(actors, mesh, material, location, rotation, scale, label, tag=None, data=None):
    actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, location, rotation)
    actor.set_actor_label(label)
    actor.set_actor_scale3d(scale)
    component = actor.static_mesh_component
    component.set_static_mesh(mesh)
    component.set_material(0, material)
    if data:
        for index, value in enumerate(data):
            component.set_default_custom_primitive_data_float(index, value)
    if tag:
        actor.tags = [tag]
    return actor


def build_map(unlit, lit):
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    # Rebuild in place: open the map if it exists (the editor may hold it as the startup map, so it
    # cannot be deleted) and remove every actor, else create it.
    if ASSETS.does_asset_exist(MAP):
        if not levels.load_level(MAP):
            raise RuntimeError("could not open " + MAP)
        actors.destroy_actors([a for a in actors.get_all_level_actors()
                               if not isinstance(a, unreal.WorldSettings) and a.get_class() != unreal.Brush.static_class()])
    elif not levels.new_level(MAP):
        raise RuntimeError("could not create " + MAP)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    settings = world.get_world_settings()
    settings.set_editor_property("force_no_precomputed_lighting", True)

    cube = unreal.load_asset("/Engine/BasicShapes/Cube.Cube")

    start = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(0, 0, 100), unreal.Rotator(0, 0, 0))
    start.set_actor_label("PlayerStart")

    sun = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 600), unreal.Rotator(roll=0, pitch=-15, yaw=0))
    sun.set_actor_label("Sun")
    light = sun.get_component_by_class(unreal.DirectionalLightComponent)
    light.set_mobility(unreal.ComponentMobility.MOVABLE)
    light.set_intensity(3.14159)  # lux; with exposure fixed at 1 a chalk surface facing it renders near its own value
    light.set_editor_property("cast_shadows", False)

    # Floor: chalk white, lit (shading greys are allowed). Ends before the wall so it hides nothing.
    spawn_mesh(actors, cube, lit, unreal.Vector(600, 0, -5), unreal.Rotator(0, 0, 0), unreal.Vector(12, 30, 0.1), "Floor", data=[1.0])

    # Backdrop: a lit chalk wall behind the swatches (the value rule: pale behind what you fight), so
    # Ink swatches stand out and the outline pass shows around every swatch.
    spawn_mesh(actors, cube, lit, unreal.Vector(1700, -100, 600), unreal.Rotator(0, 0, 0), unreal.Vector(0.1, 30, 14), "Backdrop", data=[1.0])

    # Swatch wall 1500 cm ahead. Left block: unlit, five colors (rows) x five brightness levels.
    # Right block: lit, five colors x four angles to the light (brightness from shading).
    wall_x = 1500.0
    pitch = 212.0
    size = 1.8  # 180 cm swatches
    levels_unlit = [0.25, 0.5, 1.0, 2.0, 4.0]
    angles_lit = [0, 40, 60, 75]
    top = 900.0  # rows run from z 900 down to 52; the camera is at z 164 (PlayerStart 100 + eye 64)
    left = -1080.0
    for row, color in enumerate(NAMES):
        z = top - row * pitch
        for col, level in enumerate(levels_unlit):
            y = left + col * pitch
            spawn_mesh(actors, cube, unlit, unreal.Vector(wall_x, y, z), unreal.Rotator(0, 0, 0), unreal.Vector(0.1, size, size),
                       f"Swatch_{color}_Unlit_{level}", f"Swatch|{color}|Unlit|{level}", [float(row), level])
        for col, angle in enumerate(angles_lit):
            y = left + 5 * pitch + 250.0 + col * pitch
            spawn_mesh(actors, cube, lit, unreal.Vector(wall_x, y, z), unreal.Rotator(0, 0, angle), unreal.Vector(0.1, size, size),
                       f"Swatch_{color}_Lit_{angle}", f"Swatch|{color}|Lit|{angle}", [float(row)])
    if not levels.save_current_level():
        raise RuntimeError("could not save " + MAP)
    log(f"{MAP} saved with {len(NAMES) * (len(levels_unlit) + len(angles_lit))} swatches")


def main():
    colors = palette()
    mpc = build_mpc(colors)
    build_outline(mpc, "M_PP_Outline", True)
    build_outline(mpc, "M_PP_OutlineDepth", False)
    build_snap(mpc)
    build_grade(mpc)
    unlit = build_swatch(mpc, "M_Swatch_Unlit", True)
    lit = build_swatch(mpc, "M_Swatch_Lit", False)
    build_tuning()
    sys.path.insert(0, os.path.dirname(__file__))
    import import_waves  # noqa: E402

    import_waves.import_waves()
    build_map(unlit, lit)
    log("done")


if __name__ == "__main__":
    main()
