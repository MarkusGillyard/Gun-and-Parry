# Imports Markus's drawn art for the HUD (the six opening stills and the title logo) and the menus'
# brush shapes.
# Copyright 2026-2027 Cinqic. All rights reserved.
#
#   python3 -I Tools/proof/check_art.py          # optional first: are the colors on the palette?
#   Tools/ue.sh editor_py Tools/editor/import_art.py
#
# Put the files here (PNG, any size; 16:9 for the stills, e.g. 1920 x 1080):
#   SourceArt/Opening/still_1.png ... still_6.png -> /Game/GunParry/Opening/T_Opening_1 ... _6
#   SourceArt/UI/logo.png (with transparency)     -> /Game/GunParry/UI/T_Logo
#   SourceArt/UI/T_UI_*.png (Tools/art/make_ui.py)  -> /Game/GunParry/UI/T_UI_*
# Any of them may be missing: the game draws its placeholder for that one. Run it again after
# changing a drawing; it replaces the old texture. Then package as usual.
#
# The textures are set up for the HUD: no mipmaps, no streaming, UI compression (no blocky
# block-compression artefacts on flat colors) and sRGB, so the colors arrive exactly as drawn.
import os

import unreal

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ASSETS = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
ART = [(os.path.join("SourceArt", "Opening", f"still_{n}.png"), "/Game/GunParry/Opening", f"T_Opening_{n}") for n in range(1, 7)]
ART.append((os.path.join("SourceArt", "UI", "logo.png"), "/Game/GunParry/UI", "T_Logo"))
ART += [(os.path.join("SourceArt", "UI", f"T_UI_{shape}.png"), "/Game/GunParry/UI", f"T_UI_{shape}") for shape in ("Edge", "Stroke", "Hatch")]


def log(text):
    unreal.log(f"GP import_art: {text}")


def import_one(source, dest, name):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", source)
    task.set_editor_property("destination_path", dest)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", False)
    TOOLS.import_asset_tasks([task])
    texture = unreal.load_asset(f"{dest}/{name}.{name}")
    if not isinstance(texture, unreal.Texture2D):
        raise RuntimeError(f"no texture from {source}")
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    texture.set_editor_property("never_stream", True)
    texture.set_editor_property("srgb", True)
    ASSETS.save_loaded_asset(texture, only_if_is_dirty=False)
    log(f"{os.path.relpath(source, REPO)} -> {dest}/{name} ({texture.blueprint_get_size_x()} x {texture.blueprint_get_size_y()})")


if __name__ == "__main__":
    found = 0
    for relative, dest, name in ART:
        source = os.path.join(REPO, relative)
        if os.path.isfile(source):
            import_one(source, dest, name)
            found += 1
        else:
            log(f"{relative}: not there yet, the game keeps its placeholder")
    log(f"done: {found} of {len(ART)} imported")
