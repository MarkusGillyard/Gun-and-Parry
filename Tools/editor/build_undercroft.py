# Imports the Undercroft's stonework, builds its materials and lays it over the greybox.
# Copyright 2026-2027 Cinqic. All rights reserved.
#
#   Tools/blender/make_undercroft.sh                                   shapes, light and FBX files
#   Tools/ue.sh editor_py Tools/editor/build_undercroft.py             everything
#   ... build_undercroft.py textures|meshes|materials|level            only those parts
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
STORE = os.environ.get("GP_STORAGE", "/media/cinqic/Cinqic Storage/GunParry")
WORK = os.path.join(STORE, "undercroft-work")                # what make_undercroft.sh wrote
CC0 = os.path.join(STORE, "reference", "cc0-textures")       # what Tools/art/get_cc0.py fetched
DEST = "/Game/GunParry/Undercroft"
TEX = "/Game/GunParry/Undercroft/Textures"
LOOK = "/Game/GunParry/Look"
MEL = unreal.MaterialEditingLibrary


def log(text):
    unreal.log(f"GP build_undercroft: {text}")


def report():
    with open(os.path.join(SRC, "undercroft.json"), encoding="utf-8") as handle:
        return json.load(handle)


# ---- Meshes ----

STONEWORK = {"Stone", "Floor", "Vault", "Carved"}


def import_meshes(names):
    kinds = report()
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
        task.set_editor_property("filename", os.path.join(WORK, name + ".fbx"))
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
            body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE if kinds[name]["material"] in STONEWORK else unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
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


def vector(material, name, value, x, y):
    node = expression(material, unreal.MaterialExpressionVectorParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", unreal.LinearColor(*value))
    return node


def texture_object(material, name, texture, x, y):
    node = expression(material, unreal.MaterialExpressionTextureObjectParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("texture", texture)
    kind = {"Diff": unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, "Nor": unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, "ArmTex": unreal.MaterialSamplerType.SAMPLERTYPE_MASKS}[name]
    node.set_editor_property("sampler_type", kind)
    return node


# ---- Textures ----

SURFACES = ["rock_08", "rock_01", "medieval_wood", "metal_plate_02", "quatrefoil_jacquard_fabric", "dirty_carpet"]
CLOTHS = ["banner_sun", "banner_night", "carpet"]


def scans():
    """Which photographs each scanned model's material uses, read from the models that are in the hall."""
    wanted = {info["material"][5:] for info in report().values() if info["material"].startswith("Prop_")}
    out = {}
    for model in sorted(os.listdir(os.path.join(CC0, "models"))):
        path = os.path.join(CC0, "models", model, model + ".gltf")
        with open(path, encoding="utf-8") as handle:
            data = json.load(handle)

        def image(slot):
            return os.path.join(CC0, "models", model, data["images"][data["textures"][slot["index"]]["source"]]["uri"])
        for m in data["materials"]:
            if m["name"] in wanted:
                pbr = m["pbrMetallicRoughness"]
                out[m["name"]] = {"diff": image(pbr["baseColorTexture"]), "arm": image(pbr["metallicRoughnessTexture"]), "nor": image(m["normalTexture"])}
    if wanted - set(out):
        raise RuntimeError(f"no photographs for {wanted - set(out)}")
    return out


def import_textures():
    jobs = []  # file, name, kind, flip green
    for name in SURFACES:
        for file, kind in (("diffuse", "diff"), ("nor_dx", "nor"), ("arm", "arm")):
            if (name, kind) == ("dirty_carpet", "diff"):
                continue  # only its weave is used; the carpet's picture is our own (make_cloth.py)
            jobs.append((os.path.join(CC0, "textures", f"{name}_{file}.jpg"), f"T_{name}_{kind}", kind, False))
    for name, files in scans().items():
        for kind, file in files.items():
            jobs.append((file, f"T_{name}_{kind}", kind, kind == "nor"))
    for name in CLOTHS:
        jobs.append((os.path.join(SRC, "Cloth", name + ".png"), f"T_{name}_diff", "diff", False))
    tasks = []
    for file, name, kind, flip in jobs:
        if not os.path.exists(file):
            raise RuntimeError("missing " + file)
        task = unreal.AssetImportTask()
        for key, value in (("filename", file), ("destination_path", TEX), ("destination_name", name), ("replace_existing", True), ("automated", True), ("save", False)):
            task.set_editor_property(key, value)
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for file, name, kind, flip in jobs:
        texture = unreal.load_asset(f"{TEX}/{name}.{name}")
        if not texture:
            raise RuntimeError(name + " did not import")
        texture.set_editor_property("srgb", kind == "diff")
        setting = {"diff": unreal.TextureCompressionSettings.TC_DEFAULT, "nor": unreal.TextureCompressionSettings.TC_NORMALMAP, "arm": unreal.TextureCompressionSettings.TC_MASKS}[kind]
        texture.set_editor_property("compression_settings", setting)
        texture.set_editor_property("flip_green_channel", flip)
        if kind != "diff" and name.startswith("T_") and not name.startswith("T_rock"):
            texture.set_editor_property("max_texture_size", 1024)
        m0.ASSETS.save_loaded_asset(texture, only_if_is_dirty=False)
    log(f"{len(jobs)} textures")


def texture(name):
    found = unreal.load_asset(f"{TEX}/T_{name}.T_{name}")
    if not found:
        raise RuntimeError(f"T_{name} is missing: import the textures first")
    return found


# ---- The hall's own dials ----

HALL_SCALARS = {"LightScale": 2.9, "FireGlow": 1.0}
HALL_VECTORS = {"Air": (0.015, 0.026, 0.037, 1.0),       # light with no direction: the least any stone gets
                "Haze": (0.050, 0.046, 0.044, 1.1)}      # smoke: its colour, and how thick (per 100 m)


def build_dials():
    mpc = unreal.load_asset(f"{LOOK}/MPC_Hall.MPC_Hall")
    if not mpc:
        mpc = m0.TOOLS.create_asset("MPC_Hall", LOOK, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    vectors, scalars = [], []
    for name, value in HALL_VECTORS.items():
        param = unreal.CollectionVectorParameter()
        param.set_editor_property("parameter_name", name)
        param.set_editor_property("default_value", unreal.LinearColor(*value))
        vectors.append(param)
    for name, value in HALL_SCALARS.items():
        param = unreal.CollectionScalarParameter()
        param.set_editor_property("parameter_name", name)
        param.set_editor_property("default_value", value)
        scalars.append(param)
    mpc.set_editor_property("vector_parameters", vectors)
    mpc.set_editor_property("scalar_parameters", scalars)
    m0.ASSETS.save_loaded_asset(mpc, only_if_is_dirty=False)
    return mpc


def lit_material(name, shader, dials, channels, numbers, colours, textures):
    """A material that carries its own baked light, and still takes the shadows of whoever stands on it."""
    material = m0.fresh(name, LOOK, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("tangent_space_normal", False)
    sources = {pin: coordinates(material, index, -1300, index * 70) for pin, index in channels.items()}
    for index, (pin, cls) in enumerate((("WP", unreal.MaterialExpressionWorldPosition), ("Cam", unreal.MaterialExpressionCameraPositionWS), ("N0", unreal.MaterialExpressionVertexNormalWS),
                                        ("View0", unreal.MaterialExpressionCameraVectorWS), ("Now", unreal.MaterialExpressionTime))):
        sources[pin] = expression(material, cls, -1300, 600 + 70 * index)
    for index, (pin, value) in enumerate(numbers.items()):
        sources[pin] = scalar(material, pin, value, -1000, index * 90)
    for index, (pin, value) in enumerate(colours.items()):
        sources[pin] = vector(material, pin, value, -800, index * 200)
    for index, (pin, value) in enumerate(textures.items()):
        sources[pin] = texture_object(material, pin, value, -800, 600 + index * 200)
    sources["Air"] = m0.collection_param(material, dials, "Air", -800, 1300)
    sources["Haze"] = m0.collection_param(material, dials, "Haze", -800, 1400)
    sources["Scale"] = m0.collection_param(material, dials, "LightScale", -800, 1500)
    node = m0.custom_node(material, m0.read("Light.hlsl") + m0.read(shader), list(sources), -300, 0, name)
    outputs = []
    for title, kind in (("Base", unreal.CustomMaterialOutputType.CMOT_FLOAT3), ("NormalOut", unreal.CustomMaterialOutputType.CMOT_FLOAT3), ("RoughOut", unreal.CustomMaterialOutputType.CMOT_FLOAT1)):
        entry = unreal.CustomOutput()
        entry.set_editor_property("output_name", title)
        entry.set_editor_property("output_type", kind)
        outputs.append(entry)
    node.set_editor_property("additional_outputs", outputs)
    for pin, source in sources.items():
        m0.connect(source, node, pin, "RGBA" if pin in colours else "")
    for output, prop in (("return", unreal.MaterialProperty.MP_EMISSIVE_COLOR), ("Base", unreal.MaterialProperty.MP_BASE_COLOR), ("NormalOut", unreal.MaterialProperty.MP_NORMAL)):
        if not MEL.connect_material_property(node, output, prop) and not (output == "return" and MEL.connect_material_property(node, "", prop)):
            raise RuntimeError(f"{name}: could not connect {output}")
    for value, prop, y in ((0.9, unreal.MaterialProperty.MP_ROUGHNESS, 250), (0.0, unreal.MaterialProperty.MP_SPECULAR, 330)):
        constant = expression(material, unreal.MaterialExpressionConstant, -300, y)
        constant.set_editor_property("r", value)
        MEL.connect_material_property(constant, "", prop)
    m0.finish(material)
    return material


def instance(name, parent, numbers=None, colours=None, textures=None):
    made = m0.fresh("MI_" + name, LOOK, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(made, parent)
    for key, value in (numbers or {}).items():
        MEL.set_material_instance_scalar_parameter_value(made, key, value)
    for key, value in (colours or {}).items():
        MEL.set_material_instance_vector_parameter_value(made, key, unreal.LinearColor(*value))
    for key, value in (textures or {}).items():
        MEL.set_material_instance_texture_parameter_value(made, key, value)
    MEL.update_material_instance(made)
    m0.ASSETS.save_loaded_asset(made, only_if_is_dirty=False)


def three(name):
    return {"Diff": texture(name + "_diff"), "Nor": texture(name + "_nor"), "ArmTex": texture(name + "_arm")}


def build_materials():
    dials = build_dials()
    mpc = unreal.load_asset(f"{LOOK}/MPC_FiveColor.MPC_FiveColor")
    every = {"UV": 0, "Size": 1, "Mark": 2, "Kind": 3, "LA": 4, "LB": 5, "LC": 6}
    surface = lit_material("M_Surface", "Surface.hlsl", dials, every,
                           {"Tiles": 0.5, "Turned": 0.0, "Relief": 1.0, "Edge": 0.022, "Colour": 0.55, "Vary": 1.0, "Hues": 0.0, "Grime": 1.0, "Gloss": 1.0, "Metal": 0.0, "Calm": 0.55},
                           {"Tint": (1.0, 1.0, 1.0, 1.0), "Middle": (0.272, 0.205, 0.131, 1.0)}, three("rock_08"))
    instance("Stone", surface)
    instance("Floor", surface, {"Tiles": 0.45, "Edge": 0.016, "Gloss": 0.62, "Relief": 0.9}, {"Tint": (0.82, 0.80, 0.80, 1), "Middle": (0.179, 0.145, 0.109, 1)}, three("rock_01"))
    instance("Vault", surface, {"Edge": 0.02, "Grime": 0.8, "Calm": 0.7}, {"Tint": (0.56, 0.57, 0.62, 1)})
    instance("Carved", surface, {"Tiles": 0.8, "Vary": 0.35, "Relief": 0.8}, {"Tint": (1.12, 1.09, 1.05, 1), "Middle": (0.179, 0.145, 0.109, 1)}, three("rock_01"))
    instance("Iron", surface, {"Tiles": 1.4, "Vary": 0.2, "Grime": 0.3, "Metal": 0.8, "Colour": 0.4, "Gloss": 0.8, "Edge": 0.003, "Calm": 0.0}, {"Tint": (0.60, 0.55, 0.50, 1)}, three("metal_plate_02"))
    instance("Cable", surface, {"Calm": 0.0, "Tiles": 2.0, "Vary": 0.0, "Grime": 0.2, "Metal": 0.2, "Colour": 0.0, "Gloss": 0.5, "Edge": 0.003, "Relief": 0.2}, {"Tint": (0.10, 0.10, 0.11, 1)}, three("metal_plate_02"))
    instance("Bronze", surface, {"Calm": 0.0, "Tiles": 0.9, "Vary": 0.2, "Grime": 0.5, "Metal": 0.8, "Colour": 0.2, "Gloss": 0.7, "Edge": 0.003}, {"Tint": (1.15, 0.78, 0.42, 1)}, three("metal_plate_02"))
    instance("Wood", surface, {"Calm": 0.0, "Tiles": 0.7, "Turned": 1.0, "Grime": 0.5, "Edge": 0.006}, {"Tint": (0.75, 0.68, 0.6, 1)}, three("medieval_wood"))
    instance("Books", surface, {"Calm": 0.0, "Tiles": 1.5, "Hues": 1.0, "Grime": 0.3, "Edge": 0.004, "Relief": 0.4, "Gloss": 0.6, "Vary": 0.4}, None, three("quatrefoil_jacquard_fabric"))
    instance("Wax", surface, {"Tiles": 1.0, "Vary": 0.1, "Grime": 0.0, "Colour": 0.0, "Relief": 0.25, "Gloss": 0.6}, {"Tint": (2.6, 2.15, 1.55, 1), "Middle": (0.179, 0.145, 0.109, 1)}, three("rock_01"))

    prop = lit_material("M_Prop", "Prop.hlsl", dials, {"UV": 0, "LA": 4, "LB": 5, "LC": 6}, {"Relief": 1.0, "Colour": 0.9, "Gloss": 1.0, "MetalOn": 1.0},
                        {"Tint": (1.0, 1.0, 1.0, 1.0), "Dye": (0.10, 0.16, 0.20, 0.0), "Weave": (1.0, 1.0, 0, 0)}, three("gothic_statue"))
    for name in scans():
        instance("Prop_" + name, prop, None, {"Dye": (0.10, 0.16, 0.20, 1.0)} if name.startswith("kite_shield") else None, three(name))
    for name, picture, weave, relief in (("Cloth_Sun", "banner_sun", (4, 14, 0, 0), "quatrefoil_jacquard_fabric"), ("Cloth_Night", "banner_night", (4, 14, 0, 0), "quatrefoil_jacquard_fabric"), ("Carpet", "carpet", (3, 6, 0, 0), "dirty_carpet")):
        instance(name, prop, {"MetalOn": 0.0, "Relief": 0.7, "Colour": 1.0}, {"Weave": weave, "Tint": (1.25, 1.25, 1.25, 1)}, {**three(relief), "Diff": texture(picture + "_diff")})

    pool = m0.fresh("M_InkPool", LOOK, unreal.Material, unreal.MaterialFactoryNew())
    pool.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    node = m0.custom_node(pool, "float Seed = Mark.y;\n" + m0.read("InkPool.hlsl"), ["Ink", "Chalk", "UV", "Mark", "Now"], -300, 0, "Ink pool")
    m0.connect(m0.collection_param(pool, mpc, "Ink", -900, -200), node, "Ink")
    m0.connect(m0.collection_param(pool, mpc, "Chalk", -900, -120), node, "Chalk")
    m0.connect(coordinates(pool, 0, -900, 0), node, "UV")
    m0.connect(coordinates(pool, 2, -900, 80), node, "Mark")
    m0.connect(expression(pool, unreal.MaterialExpressionTime, -900, 160), node, "Now")
    MEL.connect_material_property(node, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    m0.finish(pool)

    # Everything that shines: flames, glows, glass, the light from the windows and the dust in it.
    def light(name, emissive, opacity, offset, inputs, additive=False, soft=0.0):
        material = m0.fresh(name, LOOK, unreal.Material, unreal.MaterialFactoryNew())
        material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
        if opacity:
            material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE if additive else unreal.BlendMode.BLEND_TRANSLUCENT)
        material.set_editor_property("two_sided", True)
        for code, prop, y, kind in ((emissive, unreal.MaterialProperty.MP_EMISSIVE_COLOR, -200, None), (opacity, unreal.MaterialProperty.MP_OPACITY, 200, unreal.CustomMaterialOutputType.CMOT_FLOAT1),
                                    (offset, unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET, 600, None)):
            if not code:
                continue
            custom = m0.custom_node(material, code, inputs, -300, y, name)
            if kind is not None:
                custom.set_editor_property("output_type", kind)
            for index, pin in enumerate(inputs):
                if pin == "Now":
                    source = expression(material, unreal.MaterialExpressionTime, -900, y + index * 60)
                elif pin == "WP":
                    source = expression(material, unreal.MaterialExpressionWorldPosition, -900, y + index * 60)
                elif pin == "Power":
                    source = m0.collection_param(material, dials, "FireGlow", -900, y + index * 60)
                else:
                    source = coordinates(material, {"UV": 0, "Size": 1, "Mark": 2, "Kind": 3}[pin], -900, y + index * 60)
                m0.connect(source, custom, pin)
            if prop == unreal.MaterialProperty.MP_OPACITY and soft > 0:
                fade = expression(material, unreal.MaterialExpressionDepthFade, -100, y)
                fade.set_editor_property("fade_distance_default", soft)
                m0.connect(custom, fade, "Opacity")
                custom = fade
            MEL.connect_material_property(custom, "", prop)
        m0.finish(material)

    # A square drawn where its corners all but meet (undercroft_hall.sprite), opened out toward the eye.
    open_out = ("float2 A = UV * 2.0 - 1.0;\nfloat3 Eye = ResolvedView.TranslatedWorldCameraOrigin - (WP + DFHackToFloat(ResolvedView.PreViewTranslation));\n")
    upright = "float2 A = UV * 2.0 - 1.0;\nfloat3 Right = normalize(float3(ResolvedView.ViewRight.xy, 0.0));\nreturn (Right * A.x * Size.x + float3(0, 0, 1) * A.y * Size.y) * 50.0;"
    facing = "float2 A = UV * 2.0 - 1.0;\nreturn (ResolvedView.ViewRight * A.x * Size.x + ResolvedView.ViewUp * A.y * Size.y) * 50.0;"
    del open_out
    flicker = "float K = Now + Mark.y * 60.0;\nfloat Flick = 1.0 + 0.07 * sin(K * 7.3) * sin(K * 3.1) + 0.05 * sin(K * 12.7);\n"
    light("M_Flame", "float H = saturate(UV.y);\nreturn lerp(lerp(float3(0.25, 0.35, 0.9) * 0.8, float3(1.0, 0.62, 0.22) * 5.0, smoothstep(0.0, 0.25, H)), float3(1.0, 0.42, 0.08) * 3.0, smoothstep(0.55, 1.0, H)) * Power;", None,
          "// The tip leans and licks; the foot stays on the wick.\n"
          "float H = UV.y * UV.y * Kind.x;\nfloat T = Now * 0.8 + Mark.y * 40.0;\n"
          "return float3(sin(T * 5.1) + 0.6 * sin(T * 11.3), cos(T * 4.3) + 0.6 * sin(T * 9.7), 1.6 * sin(T * 7.7)) * H * 1.0;",
          ["UV", "Mark", "Kind", "Now", "Power"])
    fire = "float4 Fire;\n{\n" + m0.read("Fire.hlsl").replace("return float4(", "Fire = float4(") + "}\n"
    light("M_Fire", fire + "return Fire.rgb * 1.5 * Power;", fire + "return Fire.a;", upright, ["UV", "Size", "Mark", "Now", "Power"], soft=14.0)
    light("M_Halo", flicker + "float2 P = UV * 2.0 - 1.0;\nfloat R = saturate(1.0 - length(P));\nreturn float3(1.0, 0.46, 0.13) * (0.16 * R * R + 0.5 * pow(R, 7.0)) * Flick * Power;", "return 1.0;", facing,
          ["UV", "Size", "Mark", "Now", "Power"], additive=True, soft=60.0)
    light("M_Glass", m0.read("Glass.hlsl"), None, None, ["UV", "Size", "Mark", "Now"])
    light("M_Beam", "return float3(0.42, 0.62, 1.0) * 0.10;",
          "// Soft at the sides, thinning toward the floor, with slow streaks across it.\n"
          "float Side = saturate((0.5 - abs(UV.x - 0.5)) * 2.2);\nSide *= Side;\nfloat Fall = smoothstep(0.0, 0.6, UV.y) * smoothstep(1.0, 0.85, UV.y);\n"
          "float Streak = 0.75 + 0.25 * sin(UV.x * 23.0 + Mark.y * 50.0 + 0.6 * sin(Now * 0.21 + Mark.y * 9.0)) * sin(UV.x * 9.0 - Now * 0.13);\n"
          "return Side * Fall * Streak;", None, ["UV", "Mark", "Now"], additive=True, soft=90.0)
    tech = m0.read("Tech.hlsl")
    light("M_Panel", tech + m0.read("Panel.hlsl"), None, None, ["UV", "Size", "Mark", "Kind", "Now"])
    light("M_Line", tech + m0.read("Line.hlsl"), "return 1.0;", None, ["UV", "Size", "Kind", "Now"], additive=True)
    light("M_Holo", tech + m0.read("Holo.hlsl"), "return 1.0;", None, ["UV", "Mark", "Kind", "Now", "WP"], additive=True)
    light("M_Mote", "return Kind.x > 0.5 ? float3(0.86, 0.50, 0.60) * (0.62 + 0.25 * UV.y) : float3(1.0, 0.72, 0.42) * 0.8;",
          "if (Kind.x > 0.5)\n{\n\t// A petal: narrow at the foot, notched at the tip, turning as it falls.\n\tfloat Turn = Now * (0.7 + Mark.y) + Mark.y * 50.0;\n\tfloat2 Q = UV * 2.0 - 1.0;\n\tQ = float2(Q.x * cos(Turn) - Q.y * sin(Turn), Q.x * sin(Turn) + Q.y * cos(Turn));\n\tQ.x /= 0.35 + 0.65 * abs(sin(Turn * 1.3 + 1.0));\n\tfloat H = Q.y * 0.5 + 0.5;\n\tfloat Wide = 0.62 * sqrt(saturate(H * 1.15)) * sqrt(saturate(1.06 - H));\n\tfloat Fall = frac(Now * (0.035 + 0.03 * Mark.y) + Mark.y * 17.0);\n\treturn smoothstep(Wide, Wide - 0.12, abs(Q.x)) * step(H, 1.0 - 0.16 * saturate(1.0 - abs(Q.x) * 5.0)) * smoothstep(0.0, 0.08, Fall) * smoothstep(1.0, 0.85, Fall);\n}\n"
          "float2 P = UV * 2.0 - 1.0;\nreturn smoothstep(1.0, 0.2, dot(P, P)) * (0.15 + 0.6 * saturate(0.5 + sin(Now * (0.5 + Mark.y) + Mark.y * 90.0)));",
          "if (Kind.x > 0.5)\n{\n\tfloat Fall = frac(Now * (0.035 + 0.03 * Mark.y) + Mark.y * 17.0), B = Mark.y * 100.0;\n\treturn float3(sin(Now * 0.8 + B) * 22.0 - Fall * 60.0, cos(Now * 0.6 + B * 1.7) * 22.0, -Fall * 430.0) + (ResolvedView.ViewRight * (UV.x - 0.5) + ResolvedView.ViewUp * (UV.y - 0.5)) * 1.6 * Size.x;\n}\n"
          "float A = Mark.y * 100.0;\nfloat3 Drift = float3(sin(Now * 0.17 + A), cos(Now * 0.13 + A * 1.7), sin(Now * 0.11 + A * 2.3) * 0.7) * 26.0;\n"
          "return Drift + (ResolvedView.ViewRight * (UV.x - 0.5) + ResolvedView.ViewUp * (UV.y - 0.5)) * 1.6 * Size.x;",
          ["UV", "Size", "Mark", "Kind", "Now"])


# ---- The level ----

SHINING = {"Line", "Panel", "Holo", "Flame", "Fire", "Halo", "Glass", "Beam", "Mote", "InkPool"}


def dress(actors):
    placed = set()
    for name, info in sorted(report().items()):
        kind = info["material"]
        prefix = "M_" if kind in SHINING else "MI_"
        look = unreal.load_asset(f"{LOOK}/{prefix}{kind}.{prefix}{kind}")
        mesh = unreal.load_asset(f"{DEST}/{name}.{name}")
        if not mesh or not look:
            raise RuntimeError(f"{name} or its material {kind} is missing")
        actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
        actor.set_actor_label(name[3:])
        component = actor.static_mesh_component
        component.set_static_mesh(mesh)
        for slot in range(component.get_num_materials()):
            component.set_material(slot, look)
        component.set_editor_property("cast_shadow", False)  # the stones' own shadows are in their light
        component.set_editor_property("can_ever_affect_navigation", False)
        component.set_editor_property("generate_overlap_events", False)
        component.set_collision_profile_name("Stonework" if kind in STONEWORK else "NoCollision")
        if kind in ("Flame", "Mote", "Fire", "Halo"):
            component.set_editor_property("bounds_scale", 1.3)
        placed.add(name)
    log(f"{len(placed)} meshes placed")


def clear_out():
    """Removes meshes and materials this script made before and no longer uses."""
    keep = set(report())
    for path in m0.ASSETS.list_assets(DEST, recursive=False):
        name = path.rsplit(".", 1)[-1]
        if name.startswith("SM_UC_") and name not in keep:
            m0.ASSETS.delete_asset(path.rsplit(".", 1)[0])
            log("removed " + name)
    for name in ("M_Stone", "MI_StoneRibs"):
        if m0.ASSETS.does_asset_exist(f"{LOOK}/{name}"):
            m0.ASSETS.delete_asset(f"{LOOK}/{name}")
            log("removed " + name)


def main():
    what = set(sys.argv[1:]) or {"textures", "meshes", "materials", "level", "clean"}
    if "textures" in what:
        import_textures()
    if "meshes" in what:
        import_meshes(sorted(report()))
    if "materials" in what:
        build_materials()
    if "level" in what:
        build_game.build_undercroft(dress)
    if "clean" in what:
        clear_out()
    log("done")


if __name__ == "__main__":
    main()
