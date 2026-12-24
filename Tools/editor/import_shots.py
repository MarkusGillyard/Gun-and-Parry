# Imports the Shadows' shots built by Tools/blender/build_shots.py.
# Copyright 2026-2027 Cinqic. All rights reserved.
#
#   Tools/blender/run_blender.sh Tools/blender/build_shots.py
#   Tools/ue.sh editor_py Tools/editor/import_shots.py
#
# They go to /Game/GunParry/Effects with two slots, Crimson and Ink; the game sets the materials.
import os

import unreal

SRC = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", "SourceArt", "Shots"))
DEST = "/Game/GunParry/Effects"
NAMES = ["SM_Shot_Bolt", "SM_Shot_Slug", "SM_Shot_Fin"]


def task_for(name):
    options = unreal.FbxImportUI()
    for key, value in (("import_mesh", True), ("import_as_skeletal", False), ("import_materials", False),
                       ("import_textures", False), ("import_animations", False),
                       ("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)):
        options.set_editor_property(key, value)
    data = options.get_editor_property("static_mesh_import_data")
    data.set_editor_property("combine_meshes", True)
    data.set_editor_property("auto_generate_collision", False)
    data.set_editor_property("generate_lightmap_u_vs", False)
    task = unreal.AssetImportTask()
    for key, value in (("filename", os.path.join(SRC, name + ".fbx")), ("destination_path", DEST), ("destination_name", name),
                       ("replace_existing", True), ("automated", True), ("save", True), ("options", options)):
        task.set_editor_property(key, value)
    return task


unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task_for(n) for n in NAMES])
for name in NAMES:
    mesh = unreal.load_asset(f"{DEST}/{name}.{name}")
    if not isinstance(mesh, unreal.StaticMesh):
        raise RuntimeError(f"{name} did not import")
    slots = [str(m.get_editor_property("material_slot_name")) for m in mesh.get_editor_property("static_materials")]
    box = mesh.get_bounding_box()
    unreal.log(f"GP import_shots: {name} {slots} from {box.min} to {box.max}")
    if sorted(slots) != ["Crimson", "Ink"] or abs(box.max.x - 50.0) > 1.0:
        raise RuntimeError(f"{name}: expected the slots Crimson and Ink, and the nose at x = 50")
