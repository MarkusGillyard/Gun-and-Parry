# Imports the effect flipbook atlas and builds M_Effect, the material every effect card uses.
# Copyright 2026-2027 Cinqic. All rights reserved.
#
#   python3 -I Tools/art/make_flipbooks.py
#   Tools/ue.sh editor_py Tools/editor/build_effects.py
#
# M_Effect: unlit, masked (hard ink edges, no blended in-between colors), two-sided. Custom
# primitive data: 0 palette color index, 1 brightness, 2 atlas row (the effect), 3 frame. The
# atlas layout is described in Tools/art/make_flipbooks.py.
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(__file__))
import build_m0_assets as m0  # noqa: E402

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ATLAS = os.path.join(REPO, "SourceArt", "Effects", "T_Flipbooks.png")
DEST = "/Game/GunParry/Effects"
COLS, ROWS = 8, 4


def log(text):
    unreal.log(f"GP build_effects: {text}")


def import_atlas():
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", ATLAS)
    task.set_editor_property("destination_path", DEST)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", False)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = unreal.load_asset(f"{DEST}/T_Flipbooks.T_Flipbooks")
    if not isinstance(texture, unreal.Texture2D):
        raise RuntimeError("T_Flipbooks did not import")
    texture.set_editor_property("srgb", False)
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_GRAYSCALE)
    texture.set_editor_property("never_stream", True)
    # Mips would bleed neighbouring frames into each other at a distance; the cards are never tiny.
    texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    m0.ASSETS.save_loaded_asset(texture, only_if_is_dirty=False)
    log("T_Flipbooks imported")
    return texture


def build_material(texture):
    mpc = unreal.load_asset("/Game/GunParry/Look/MPC_FiveColor.MPC_FiveColor")
    material = m0.fresh("M_Effect", "/Game/GunParry/Look", unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    material.set_editor_property("two_sided", True)
    material.set_editor_property("opacity_mask_clip_value", 0.5)

    uv = m0.MEL.create_material_expression(material, unreal.MaterialExpressionTextureCoordinate, -1100, 300)
    flip = m0.custom_node(material, f"return float3((UV.x + floor(Frame + 0.5)) / {COLS}.0, (UV.y + floor(Row + 0.5)) / {ROWS}.0, 0);",
                          ["UV", "Row", "Frame"], -800, 300, "Flipbook cell")
    m0.connect(uv, flip, "UV")
    m0.connect(m0.primitive_scalar(material, "Row", 2, -1100, 420), flip, "Row")
    m0.connect(m0.primitive_scalar(material, "Frame", 3, -1100, 500), flip, "Frame")
    mask = m0.MEL.create_material_expression(material, unreal.MaterialExpressionComponentMask, -600, 300)
    mask.set_editor_property("r", True)
    mask.set_editor_property("g", True)
    m0.connect(flip, mask, "")
    sample = m0.MEL.create_material_expression(material, unreal.MaterialExpressionTextureSample, -400, 300)
    sample.set_editor_property("texture", texture)
    sample.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
    m0.connect(mask, sample, "UVs")
    m0.MEL.connect_material_property(sample, "R", unreal.MaterialProperty.MP_OPACITY_MASK)

    pick = m0.custom_node(material, m0.read("SwatchColor.hlsl"), ["Index"] + m0.NAMES, -400, -100, "Palette color by index")
    m0.connect(m0.primitive_scalar(material, "ColorIndex", 0, -800, -250), pick, "Index")
    y = -150
    for color in m0.NAMES:
        m0.connect(m0.collection_param(material, mpc, color, -800, y), pick, color)
        y += 70
    multiply = m0.MEL.create_material_expression(material, unreal.MaterialExpressionMultiply, -150, -100)
    m0.connect(pick, multiply, "A")
    m0.connect(m0.primitive_scalar(material, "Brightness", 1, -400, 100), multiply, "B")
    m0.MEL.connect_material_property(multiply, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    m0.finish(material)


if __name__ == "__main__":
    build_material(import_atlas())
    log("done")
