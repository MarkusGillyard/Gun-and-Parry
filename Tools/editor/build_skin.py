# Builds how the Shadows look: the light in the hall's air (T_HallAir), their skin and the player's hands
# (M_ShadowSkin), and the dark under their feet (M_FloorShade).
# Copyright 2026-2027 Cinqic. All rights reserved.
#
#   Tools/blender/run_blender.sh Tools/blender/build_undercroft.py -- air      (make_undercroft.sh does it too)
#   Tools/ue.sh editor_py Tools/editor/build_skin.py [air] [skin] [floor]      (all three when none is named)
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(__file__))
import build_m0_assets as m0  # noqa: E402

LOOK = "/Game/GunParry/Look"
FLAT = "/Game/GunParry/Undercroft/Textures"  # not cooked: the game only needs the volume made from it
WORK = os.path.join(os.environ.get("GP_STORAGE", "/media/cinqic/Cinqic Storage/GunParry"), "undercroft-work")
MEL = unreal.MaterialEditingLibrary
SIDE, SLICES = 80, 30  # undercroft_light.py: AIR_SIDE, six ways of five heights

SKIN = {"Relief": 1.0, "Body": 0.007, "Gloss": 1.0, "RimLeast": 0.10, "RimMost": 0.55}


def log(text):
    unreal.log(f"GP build_skin: {text}")


def import_air():
    file = os.path.join(WORK, "Air.exr")
    if not os.path.exists(file):
        raise RuntimeError("missing " + file)
    task = unreal.AssetImportTask()
    for key, value in (("filename", file), ("destination_path", FLAT), ("destination_name", "T_HallAirFlat"), ("replace_existing", True), ("automated", True), ("save", False)):
        task.set_editor_property(key, value)
    m0.TOOLS.import_asset_tasks([task])
    flat = unreal.load_asset(f"{FLAT}/T_HallAirFlat.T_HallAirFlat")
    if not flat or flat.blueprint_get_size_x() != SIDE * SLICES or flat.blueprint_get_size_y() != SIDE:
        raise RuntimeError("the light in the air did not import at its size")
    flat.set_editor_property("srgb", False)
    flat.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_HDR)
    flat.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    m0.ASSETS.save_loaded_asset(flat, only_if_is_dirty=False)
    air = unreal.load_asset(f"{LOOK}/T_HallAir.T_HallAir")
    if not air:
        air = m0.TOOLS.create_asset("T_HallAir", LOOK, unreal.VolumeTexture, unreal.VolumeTextureFactory())
    air.set_editor_property("source2d_texture", flat)
    air.set_editor_property("source2d_tile_size_x", SIDE)
    air.set_editor_property("source2d_tile_size_y", SIDE)
    air.set_editor_property("srgb", False)
    air.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_HDR)
    air.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    air.set_editor_property("address_mode", unreal.TextureAddress.TA_CLAMP)
    m0.ASSETS.save_loaded_asset(air, only_if_is_dirty=False)
    log("the light in the air is in")


def node(material, cls, y, x=-900):
    return MEL.create_material_expression(material, cls, x, y)


def build_skin():
    material = m0.fresh("M_ShadowSkin", LOOK, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("used_with_skeletal_mesh", True)
    five, hall = (unreal.load_asset(f"{LOOK}/{name}.{name}") for name in ("MPC_FiveColor", "MPC_Hall"))
    air = node(material, unreal.MaterialExpressionTextureObjectParameter, 900)
    air.set_editor_property("parameter_name", "AirTex")
    air.set_editor_property("texture", unreal.load_asset(f"{LOOK}/T_HallAir.T_HallAir"))
    air.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    rest = node(material, unreal.MaterialExpressionPreSkinnedPosition, 500, -1200)
    across = node(material, unreal.MaterialExpressionVertexInterpolator, 500)
    if not MEL.connect_material_expressions(rest, "", across, ""):
        raise RuntimeError("could not carry the unposed body to the pixels")
    sources = {
        "Ink": m0.collection_param(material, five, "Ink", -900, -300), "Chalk": m0.collection_param(material, five, "Chalk", -900, -220),
        "Azure": m0.collection_param(material, five, "Azure", -900, -380), "Charge": m0.primitive_scalar(material, "Charge", 0, -900, 1000),
        "Air": m0.collection_param(material, hall, "Air", -900, -140), "Scale": m0.collection_param(material, hall, "LightScale", -900, -60),
        "WP": node(material, unreal.MaterialExpressionWorldPosition, 100), "N0": node(material, unreal.MaterialExpressionVertexNormalWS, 200),
        "View0": node(material, unreal.MaterialExpressionCameraVectorWS, 300), "Now": node(material, unreal.MaterialExpressionTime, 400),
        "Rest": across, "AirTex": air}
    for index, (name, value) in enumerate(SKIN.items()):
        dial = node(material, unreal.MaterialExpressionScalarParameter, 1100 + 80 * index)
        dial.set_editor_property("parameter_name", name)
        dial.set_editor_property("default_value", value)
        sources[name] = dial
    shader = m0.custom_node(material, m0.read("ShadowSkin.hlsl"), list(sources), -300, 0, "Shadow skin")
    for name, source in sources.items():
        m0.connect(source, shader, name)
    MEL.connect_material_property(shader, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    m0.finish(material)


def build_floor():
    material = m0.fresh("M_FloorShade", LOOK, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    # FGPShadowLook::ShadeFloor writes these numbers in this order.
    sources = {}
    for index, name in enumerate(("LX", "LY", "LZ", "RX", "RY", "RZ", "TX", "TY", "TZ", "Floor", "Size", "Strength")):
        sources[name] = m0.primitive_scalar(material, name, index, -900, index * 70)
    sources["WP"] = node(material, unreal.MaterialExpressionWorldPosition, 900)
    sources["Cam"] = node(material, unreal.MaterialExpressionCameraPositionWS, 970)
    sources["Depth"] = node(material, unreal.MaterialExpressionSceneDepth, 1040)
    sources["Mine"] = node(material, unreal.MaterialExpressionPixelDepth, 1110)
    code = "float3 FootL = float3(LX, LY, LZ), FootR = float3(RX, RY, RZ), Trunk = float3(TX, TY, TZ);\n" + m0.read("FloorShade.hlsl")
    shader = m0.custom_node(material, code, list(sources), -300, 0, "Floor shade")
    shader.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    for name, source in sources.items():
        m0.connect(source, shader, name)
    MEL.connect_material_property(shader, "", unreal.MaterialProperty.MP_OPACITY)
    black = node(material, unreal.MaterialExpressionConstant3Vector, -200, -300)
    black.set_editor_property("constant", unreal.LinearColor(0.004, 0.004, 0.005, 1))
    MEL.connect_material_property(black, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    m0.finish(material)


def main():
    what = set(sys.argv[1:]) or {"air", "skin", "floor"}
    if "air" in what:
        import_air()
    if "skin" in what:
        build_skin()
    if "floor" in what:
        build_floor()
    log("done")


if __name__ == "__main__":
    main()
