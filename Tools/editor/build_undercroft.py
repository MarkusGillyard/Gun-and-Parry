# Imports the Undercroft's stonework, builds its materials and lays it over the greybox.
# Copyright 2026-2027 Cinqic. All rights reserved.
#
#   Tools/blender/run_blender.sh Tools/blender/build_undercroft.py
#   Tools/ue.sh editor_py Tools/editor/build_undercroft.py             everything
#   Tools/ue.sh editor_py Tools/editor/build_undercroft.py materials   only the materials
#   Tools/ue.sh editor_py Tools/editor/build_undercroft.py level       only the level (meshes as imported)
#
# The level needs a lock first: git lfs lock Content/GunParry/Maps/L_Undercroft.umap
#
# The greybox (build_game.py) stays as invisible collision, so play is exactly what was tested. The
# stonework has the Stonework profile: it answers only the Stone trace, for the marks missed shots leave.
import json
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(__file__))
import build_game  # noqa: E402
import build_m0_assets as m0  # noqa: E402

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SRC = os.path.join(REPO, "SourceArt", "Undercroft")
DEST = "/Game/GunParry/Undercroft"
LOOK = "/Game/GunParry/Look"
MEL = unreal.MaterialEditingLibrary


def log(text):
    unreal.log(f"GP build_undercroft: {text}")


def report():
    with open(os.path.join(SRC, "undercroft.json"), encoding="utf-8") as handle:
        return json.load(handle)


# ---- Meshes ----

def import_meshes(names):
    tasks = []
    for name in names:
        options = unreal.FbxImportUI()
        options.set_editor_property("import_mesh", True)
        options.set_editor_property("import_as_skeletal", False)
        options.set_editor_property("import_materials", False)
        options.set_editor_property("import_textures", False)
        options.set_editor_property("import_animations", False)
        options.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
        sm = options.get_editor_property("static_mesh_import_data")
        sm.set_editor_property("combine_meshes", True)
        sm.set_editor_property("auto_generate_collision", False)
        sm.set_editor_property("generate_lightmap_u_vs", False)
        sm.set_editor_property("remove_degenerates", False)
        sm.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", os.path.join(SRC, name + ".fbx"))
        task.set_editor_property("destination_path", DEST)
        task.set_editor_property("destination_name", name)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("automated", True)
        task.set_editor_property("save", False)
        task.set_editor_property("options", options)
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    editor = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    for name in names:
        mesh = unreal.load_asset(f"{DEST}/{name}.{name}")
        if not isinstance(mesh, unreal.StaticMesh):
            raise RuntimeError(f"{name} did not import")
        settings = editor.get_lod_build_settings(mesh, 0)
        settings.set_editor_property("use_full_precision_u_vs", True)
        settings.set_editor_property("generate_lightmap_u_vs", False)
        settings.set_editor_property("remove_degenerates", False)
        settings.set_editor_property("recompute_normals", False)
        settings.set_editor_property("recompute_tangents", False)
        editor.set_lod_build_settings(mesh, 0, settings)
        body = mesh.get_editor_property("body_setup")
        if body:
            body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        m0.ASSETS.save_loaded_asset(mesh, only_if_is_dirty=False)
    probe = unreal.load_asset(f"{DEST}/SM_UC_Bell.SM_UC_Bell").get_bounding_box()
    log(f"imported {len(names)} meshes; the bell is at {probe.min} to {probe.max} (expect about -1650, 1650)")


# ---- Materials ----

def coordinates(material, index, x, y):
    node = MEL.create_material_expression(material, unreal.MaterialExpressionTextureCoordinate, x, y)
    node.set_editor_property("coordinate_index", index)
    return node


def scalar(material, name, value, x, y):
    node = MEL.create_material_expression(material, unreal.MaterialExpressionScalarParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", value)
    return node


def expression(material, cls, x, y):
    return MEL.create_material_expression(material, cls, x, y)


def build_materials():
    mpc = unreal.load_asset(f"{LOOK}/MPC_FiveColor.MPC_FiveColor")

    # Stone: lit by the arena's lights, so walls band and hatch like everything else.
    stone = m0.fresh("M_Stone", LOOK, unreal.Material, unreal.MaterialFactoryNew())
    node = m0.custom_node(stone, m0.read("Stone.hlsl"), ["Ink", "Chalk", "UV", "Size", "Mark", "Kind", "WP", "N", "FadeLow", "FadeHigh"], -300, 0, "Hand-drawn stone")
    m0.connect(m0.collection_param(stone, mpc, "Ink", -900, -200), node, "Ink")
    m0.connect(m0.collection_param(stone, mpc, "Chalk", -900, -120), node, "Chalk")
    for index, pin in enumerate(("UV", "Size", "Mark", "Kind")):
        m0.connect(coordinates(stone, index, -900, index * 80), node, pin)
    m0.connect(expression(stone, unreal.MaterialExpressionWorldPosition, -900, 340), node, "WP")
    m0.connect(expression(stone, unreal.MaterialExpressionVertexNormalWS, -900, 420), node, "N")
    m0.connect(scalar(stone, "FadeLow", 300.0, -900, 500), node, "FadeLow")
    m0.connect(scalar(stone, "FadeHigh", 640.0, -900, 580), node, "FadeHigh")
    MEL.connect_material_property(node, "", unreal.MaterialProperty.MP_BASE_COLOR)
    # What bounces off the pale floor: shaded stone hatches instead of going black, so a black Shadow
    # never disappears into a pillar's dark side.
    bounce = expression(stone, unreal.MaterialExpressionMultiply, -100, 160)
    m0.connect(node, bounce, "A")
    m0.connect(scalar(stone, "Bounce", 0.075, -300, 180), bounce, "B")
    MEL.connect_material_property(bounce, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    for value, prop, y in ((1.0, unreal.MaterialProperty.MP_ROUGHNESS, 250), (0.0, unreal.MaterialProperty.MP_SPECULAR, 330)):
        constant = expression(stone, unreal.MaterialExpressionConstant, -300, y)
        constant.set_editor_property("r", value)
        MEL.connect_material_property(constant, "", prop)
    m0.finish(stone)
    # The ribs carry on into the dark after the walls have gone.
    ribs = m0.fresh("MI_StoneRibs", LOOK, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(ribs, stone)
    MEL.set_material_instance_scalar_parameter_value(ribs, "FadeLow", 430.0)
    MEL.set_material_instance_scalar_parameter_value(ribs, "FadeHigh", 940.0)
    MEL.update_material_instance(ribs)
    m0.ASSETS.save_loaded_asset(ribs, only_if_is_dirty=False)

    pool = m0.fresh("M_InkPool", LOOK, unreal.Material, unreal.MaterialFactoryNew())
    pool.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    node = m0.custom_node(pool, m0.read("InkPool.hlsl"), ["Ink", "Chalk", "UV", "Mark", "Now"], -300, 0, "Ink pool")
    node.set_editor_property("code", "float Seed = Mark.y;\n" + m0.read("InkPool.hlsl"))
    m0.connect(m0.collection_param(pool, mpc, "Ink", -900, -200), node, "Ink")
    m0.connect(m0.collection_param(pool, mpc, "Chalk", -900, -120), node, "Chalk")
    m0.connect(coordinates(pool, 0, -900, 0), node, "UV")
    m0.connect(coordinates(pool, 2, -900, 80), node, "Mark")
    m0.connect(expression(pool, unreal.MaterialExpressionTime, -900, 160), node, "Now")
    MEL.connect_material_property(node, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    m0.finish(pool)

    # Light: flames, the rose window's glass, the shafts and the dust. Translucent, so the outline pass
    # (which works from depth) does not ink over anything this small.
    # The flames are solid, so that pass does draw round them: a white flame on a white wall needs its line.
    def light(name, emissive, opacity, offset, inputs):
        material = m0.fresh(name, LOOK, unreal.Material, unreal.MaterialFactoryNew())
        material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
        if opacity:
            material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
        material.set_editor_property("two_sided", True)
        for code, prop, y, kind in ((emissive, unreal.MaterialProperty.MP_EMISSIVE_COLOR, -200, None), (opacity, unreal.MaterialProperty.MP_OPACITY, 200, unreal.CustomMaterialOutputType.CMOT_FLOAT1),
                                    (offset, unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET, 600, None)):
            if not code:
                continue
            custom = m0.custom_node(material, code, inputs, -300, y, name)
            if kind is not None:
                custom.set_editor_property("output_type", kind)
            for index, pin in enumerate(inputs):
                if pin == "Chalk":
                    source = m0.collection_param(material, mpc, "Chalk", -900, y + index * 60)
                elif pin == "Now":
                    source = expression(material, unreal.MaterialExpressionTime, -900, y + index * 60)
                elif pin == "WP":
                    source = expression(material, unreal.MaterialExpressionWorldPosition, -900, y + index * 60)
                else:
                    source = coordinates(material, {"UV": 0, "Size": 1, "Mark": 2, "Kind": 3}[pin], -900, y + index * 60)
                m0.connect(source, custom, pin)
            MEL.connect_material_property(custom, "", prop)
        m0.finish(material)

    light("M_Flame", "return Chalk.rgb * 4.0 * Mark.x;", None,
          "// The tip leans and licks; the foot stays on the wick. The rose window (Kind.x 0) is still.\n"
          "float H = UV.y * UV.y * Kind.x;\nfloat T = floor(Now * 14.0) / 14.0 + Mark.y * 40.0;\n"
          "return float3(sin(T * 5.1) + 0.6 * sin(T * 11.3), cos(T * 4.3) + 0.6 * sin(T * 9.7), 1.6 * sin(T * 7.7)) * H * 1.3;",
          ["Chalk", "UV", "Mark", "Kind", "Now"])
    light("M_Beam", "return Chalk.rgb;",
          "// Soft at the sides, thinning toward the floor, with slow streaks across it.\n"
          "float Side = saturate((0.5 - abs(UV.x - 0.5)) * 3.0);\nfloat Fall = smoothstep(0.0, 0.35, UV.y) * smoothstep(1.0, 0.75, UV.y);\n"
          "float Streak = 0.75 + 0.25 * sin(UV.x * 23.0 + Mark.y * 50.0 + 0.6 * sin(Now * 0.21 + Mark.y * 9.0)) * sin(UV.x * 9.0 - Now * 0.13);\n"
          "return Side * Fall * Streak * 0.17;", None, ["Chalk", "UV", "Mark", "Now"])
    light("M_Mote", "return Chalk.rgb * 1.5;", "float2 P = UV * 2.0 - 1.0;\nreturn smoothstep(1.0, 0.5, dot(P, P)) * (0.35 + 0.65 * saturate(0.5 + sin(Now * (0.5 + Mark.y) + Mark.y * 90.0)));",
          "float A = Mark.y * 100.0;\nfloat3 Drift = float3(sin(Now * 0.17 + A), cos(Now * 0.13 + A * 1.7), sin(Now * 0.11 + A * 2.3) * 0.7) * 26.0;\n"
          "return Drift + (ResolvedView.ViewRight * (UV.x - 0.5) + ResolvedView.ViewUp * (UV.y - 0.5)) * 2.2 * Size.x;",
          ["Chalk", "UV", "Size", "Mark", "Now"])


# ---- The level ----

def dress(actors):
    look = {kind: unreal.load_asset(f"{LOOK}/M_{kind}.M_{kind}") for kind in ("Stone", "InkPool", "Flame", "Beam", "Mote")}
    look["StoneRibs"] = unreal.load_asset(f"{LOOK}/MI_StoneRibs.MI_StoneRibs")
    for name, info in sorted(report().items()):
        mesh = unreal.load_asset(f"{DEST}/{name}.{name}")
        if not mesh:
            raise RuntimeError(f"{name} is missing: import the meshes first")
        actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
        actor.set_actor_label(name[3:])
        component = actor.static_mesh_component
        component.set_static_mesh(mesh)
        for slot in range(component.get_num_materials()):
            component.set_material(slot, look[info["material"]])
        component.set_editor_property("cast_shadow", bool(info["shadow"]))
        component.set_editor_property("can_ever_affect_navigation", False)
        component.set_editor_property("generate_overlap_events", False)
        if info["material"].startswith("Stone"):
            component.set_collision_profile_name("Stonework")
        else:
            component.set_collision_profile_name("NoCollision")
        if info["material"] in ("Flame", "Mote"):
            component.set_editor_property("bounds_scale", 1.1)
    log("stonework placed")


def main():
    what = set(sys.argv[1:]) or {"meshes", "materials", "level"}
    if "meshes" in what:
        import_meshes(sorted(report()))
    if "materials" in what:
        build_materials()
    if "level" in what:
        build_game.build_undercroft(dress)
    log("done")


if __name__ == "__main__":
    main()
