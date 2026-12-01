# Imports the game's font faces (SourceArt/Fonts, SIL OFL 1.1) for the HUD, which builds runtime
# fonts from them (UI/GPHUD.cpp; the Python API cannot fill a composite font).
# Copyright 2026-2027 Cinqic. All rights reserved.
#
#   Tools/ue.sh editor_py Tools/editor/import_fonts.py
#
# Noto Serif Display Bold: titles, the score, large numbers. Noto Sans Regular and Bold: small text.
import os

import unreal

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SRC = os.path.join(REPO, "SourceArt", "Fonts")
DEST = "/Game/GunParry/UI"
ASSETS = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()


def log(text):
    unreal.log(f"GP import_fonts: {text}")


def import_face(file):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", os.path.join(SRC, file))
    task.set_editor_property("destination_path", DEST)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    TOOLS.import_asset_tasks([task])
    paths = list(task.get_editor_property("imported_object_paths"))
    log(f"{file}: {paths}")
    faces = [unreal.load_asset(p) for p in paths]
    faces = [f for f in faces if isinstance(f, unreal.FontFace)]
    if not faces:
        raise RuntimeError("no font face from " + file)
    face = faces[0]
    face.set_editor_property("loading_policy", unreal.FontLoadingPolicy.INLINE)
    ASSETS.save_loaded_asset(face, only_if_is_dirty=False)
    return face


if __name__ == "__main__":
    display = import_face("NotoSerifDisplay-Bold.ttf")
    text = import_face("NotoSans-Regular.ttf")
    text_bold = import_face("NotoSans-Bold.ttf")
    log("done")
