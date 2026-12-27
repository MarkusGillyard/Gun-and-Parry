# Imports the Shadow built by Tools/blender/build_shadow.py, and builds the eye material.
# Copyright 2026-2027 Cinqic. All rights reserved.
#
#   Tools/blender/run_blender.sh Tools/blender/build_shadow.py
#   Tools/ue.sh editor_py Tools/editor/import_shadow.py              everything
#   Tools/ue.sh editor_py Tools/editor/import_shadow.py body         only the body and the arms
#   Tools/ue.sh editor_py Tools/editor/import_shadow.py trunk        only the first-person trunk
#   Tools/ue.sh editor_py Tools/editor/import_shadow.py Run Death    only these clips
#   Tools/ue.sh editor_py Tools/editor/import_shadow.py clips trunk  every clip, and the trunk
#
# SK_Shadow (skinned; slots Body, EyeLeft, EyeRight) with its skeleton, one AnimSequence per
# AN_Shadow_<clip>.fbx, and SK_Shadow_Arms (both arms, for first person) go to
# /Game/GunParry/Characters. No materials are imported: the game assigns them at runtime
# (M_ShadowSkin for the body, an M_Eye instance per eye), which also avoids an earlier
# project's lesson that slots set in the import session do not persist.
import os
import sys

import unreal

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SRC = os.path.join(REPO, "SourceArt", "Shadow")
DEST = "/Game/GunParry/Characters"
LOOK = "/Game/GunParry/Look"
ASSETS = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
MEL = unreal.MaterialEditingLibrary


def log(text):
    unreal.log(f"GP import_shadow: {text}")


def fbx_task(name, options):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", os.path.join(SRC, name + ".fbx"))
    task.set_editor_property("destination_path", DEST)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    task.set_editor_property("options", options)
    return task


def run(tasks):
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    loaded = []
    for task in tasks:
        paths = task.get_editor_property("imported_object_paths")
        if not paths:
            raise RuntimeError("did not import " + task.get_editor_property("filename"))
        loaded.append([unreal.load_asset(p) for p in paths])
    return loaded


def import_body():
    """SK_Shadow and its skeleton (slots Body, EyeLeft, EyeRight)."""
    options = unreal.FbxImportUI()
    options.set_editor_property("import_mesh", True)
    options.set_editor_property("import_as_skeletal", True)
    options.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH)
    options.set_editor_property("import_materials", False)
    options.set_editor_property("import_textures", False)
    options.set_editor_property("import_animations", False)
    options.set_editor_property("create_physics_asset", False)
    sk = options.get_editor_property("skeletal_mesh_import_data")
    sk.set_editor_property("import_morph_targets", False)
    sk.set_editor_property("update_skeleton_reference_pose", False)
    assets = run([fbx_task("SK_Shadow", options)])[0]
    mesh = next(a for a in assets if isinstance(a, unreal.SkeletalMesh))
    skeleton = mesh.get_editor_property("skeleton")
    # The import task saves only what it imported: the skeleton it created must be saved too, or
    # every clip loads without one.
    if not ASSETS.save_loaded_asset(skeleton, only_if_is_dirty=False):
        raise RuntimeError("could not save " + skeleton.get_path_name())
    log(f"SK_Shadow: skeleton {skeleton.get_path_name()}, slots "
        f"{[m.get_editor_property('material_slot_name') for m in mesh.get_editor_property('materials')]}")
    return skeleton


def import_part(skeleton, name):
    """SK_Shadow_Arms (the first-person arms; two components, each hiding the other arm) or SK_Shadow_Trunk (the
    body below them), skinned to SK_Shadow's own skeleton, so every clip plays on them."""
    options = unreal.FbxImportUI()
    options.set_editor_property("import_mesh", True)
    options.set_editor_property("import_as_skeletal", True)
    options.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH)
    options.set_editor_property("import_materials", False)
    options.set_editor_property("import_textures", False)
    options.set_editor_property("import_animations", False)
    options.set_editor_property("create_physics_asset", False)
    options.set_editor_property("skeleton", skeleton)
    sk = options.get_editor_property("skeletal_mesh_import_data")
    sk.set_editor_property("import_morph_targets", False)
    sk.set_editor_property("update_skeleton_reference_pose", False)
    assets = run([fbx_task(name, options)])[0]
    mesh = next(a for a in assets if isinstance(a, unreal.SkeletalMesh))
    if mesh.get_editor_property("skeleton") != skeleton:
        raise RuntimeError(name + " did not take SK_Shadow's skeleton")
    log(f"{name}: on {skeleton.get_name()}")


def fine_compression():
    """The engine's own animation compression, a hundred times finer. The skeleton is in metres under a scale of
    100, so its usual tolerance (0.01, meant as centimetres) let every joint stray by up to a centimetre: slow
    movements climbed in steps. Made once and kept: BCS_Shadow."""
    path = f"{DEST}/BCS_Shadow"
    if not ASSETS.does_asset_exist(path):
        if not ASSETS.duplicate_asset("/ACLPlugin/ACLAnimBoneCompressionSettings", path):
            raise RuntimeError("could not make " + path)
    settings = unreal.load_asset(path)
    for codec in settings.get_editor_property("codecs"):
        codec.set_editor_property("ErrorThreshold", 0.0001)               # 0.01 cm
        codec.set_editor_property("DefaultVirtualVertexDistance", 0.5)  # measured half a metre out from a joint
        codec.set_editor_property("SafeVirtualVertexDistance", 1.0)
        log(f"BCS_Shadow: {codec.get_class().get_name()}, tolerance {codec.get_editor_property('ErrorThreshold'):.4f} m")
    if not ASSETS.save_loaded_asset(settings, only_if_is_dirty=False):
        raise RuntimeError("could not save " + path)
    return settings


def import_clips(skeleton, only=()):
    """Every AN_Shadow_<clip>.fbx (or only the clips named) as an AnimSequence on SK_Shadow's skeleton."""
    tasks = []
    for file in sorted(os.listdir(SRC)):
        if not (file.startswith("AN_Shadow_") and file.endswith(".fbx")):
            continue
        if only and file[len("AN_Shadow_"):-len(".fbx")] not in only:
            continue
        options = unreal.FbxImportUI()
        options.set_editor_property("import_mesh", False)
        options.set_editor_property("import_as_skeletal", True)
        options.set_editor_property("import_animations", True)
        options.set_editor_property("import_materials", False)
        options.set_editor_property("import_textures", False)
        options.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_ANIMATION)
        options.set_editor_property("skeleton", skeleton)
        anim = options.get_editor_property("anim_sequence_import_data")
        anim.set_editor_property("animation_length", unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME)
        anim.set_editor_property("import_meshes_in_bone_hierarchy", False)
        anim.set_editor_property("remove_redundant_keys", False)
        # The clip files carry no "Armature" scale once Unreal drops that node: metres to cm here.
        anim.set_editor_property("import_uniform_scale", 100.0)
        # A fresh import every time: re-importing over a clip whose skeleton changed fails.
        if ASSETS.does_asset_exist(f"{DEST}/{file[:-4]}"):
            ASSETS.delete_asset(f"{DEST}/{file[:-4]}")
        tasks.append(fbx_task(file[:-4], options))
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    fine = fine_compression()
    for task in tasks:
        # The task lists only the mesh that rode along in the file; the clip sits at its own name.
        seq = unreal.load_asset(f"{DEST}/{task.get_editor_property('destination_name')}")
        if not isinstance(seq, unreal.AnimSequence):
            raise RuntimeError("did not import " + task.get_editor_property("filename"))
        seq.set_editor_property("bone_compression_settings", fine)
        if not ASSETS.save_loaded_asset(seq, only_if_is_dirty=False):
            raise RuntimeError("could not save " + seq.get_name())
        log(f"{seq.get_name()}: {seq.get_editor_property('sequence_length'):.3f} s, skeleton {seq.get_editor_property('skeleton').get_name()}")
    if only and len(tasks) != len(only):
        raise RuntimeError(f"asked for {sorted(only)}, found {len(tasks)} of them in {SRC}")
    log(f"{len(tasks)} clips imported")


def build_eye_material():
    """Unlit; Color at its own brightness (the game sets Color per eye from the palette): any brighter and
    the tonemapper bleaches it, crimson to pink (SignalGlow.hlsl). Brightness is for the chalk core only.

    Pattern (section 17's patterned eye cores, for colour-blind players): 0 plain, 1 a chalk dot at
    the core, 2 an ink ring. Drawn from how squarely the eye faces the camera, so it needs no UVs.
    """
    path = f"{LOOK}/M_Eye"
    if ASSETS.does_asset_exist(path):
        ASSETS.delete_asset(path)
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset("M_Eye", LOOK, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("used_with_skeletal_mesh", True)
    mpc = unreal.load_asset(f"{LOOK}/MPC_FiveColor")
    color = MEL.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -700, 0)
    color.set_editor_property("parameter_name", "Color")
    color.set_editor_property("default_value", unreal.LinearColor(0.79, 0.0097, 0.024, 1.0))
    bright = MEL.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -700, 150)
    bright.set_editor_property("parameter_name", "Brightness")
    bright.set_editor_property("default_value", 4.0)
    pattern = MEL.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -700, 250)
    pattern.set_editor_property("parameter_name", "Pattern")
    pattern.set_editor_property("default_value", 0.0)
    fresnel = MEL.create_material_expression(material, unreal.MaterialExpressionFresnel, -700, 350)
    fresnel.set_editor_property("exponent", 1.0)
    fresnel.set_editor_property("base_reflect_fraction", 0.0)
    node = MEL.create_material_expression(material, unreal.MaterialExpressionCustom, -300, 0)
    node.set_editor_property("code", (
        "float3 Lit = Color.rgb;\n"
        "int P = (int)round(Pattern);\n"
        "if (P == 1 && Edge < 0.30) return Chalk.rgb * Brightness;\n"
        "if (P == 2 && Edge > 0.22 && Edge < 0.42) return Ink.rgb;\n"
        "return Lit;"))
    node.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    inputs = []
    for name in ["Color", "Brightness", "Pattern", "Edge", "Chalk", "Ink"]:
        entry = unreal.CustomInput()
        entry.set_editor_property("input_name", name)
        inputs.append(entry)
    node.set_editor_property("inputs", inputs)
    MEL.connect_material_expressions(color, "", node, "Color")
    MEL.connect_material_expressions(bright, "", node, "Brightness")
    MEL.connect_material_expressions(pattern, "", node, "Pattern")
    MEL.connect_material_expressions(fresnel, "", node, "Edge")
    for index, name in enumerate(["Chalk", "Ink"]):
        param = MEL.create_material_expression(material, unreal.MaterialExpressionCollectionParameter, -700, 450 + 80 * index)
        param.set_editor_property("collection", mpc)
        param.set_editor_property("parameter_name", name)
        MEL.connect_material_expressions(param, "", node, name)
    MEL.connect_material_property(node, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(material)
    ASSETS.save_loaded_asset(material, only_if_is_dirty=False)
    log("M_Eye saved")


def import_all():
    build_eye_material()
    skeleton = import_body()
    import_part(skeleton, "SK_Shadow_Arms")
    import_part(skeleton, "SK_Shadow_Trunk")
    import_clips(skeleton)
    # The static body (before the Shadow was skinned) is gone.
    if ASSETS.does_asset_exist(f"{DEST}/SM_Shadow_Body"):
        ASSETS.delete_asset(f"{DEST}/SM_Shadow_Body")
        log("removed SM_Shadow_Body")


if __name__ == "__main__":
    wanted = set(sys.argv[1:])
    if wanted == {"body"}:
        made = import_body()
        import_part(made, "SK_Shadow_Arms")
        import_part(made, "SK_Shadow_Trunk")
    elif wanted:
        made = unreal.load_asset(f"{DEST}/SK_Shadow").get_editor_property("skeleton")
        if "trunk" in wanted:
            import_part(made, "SK_Shadow_Trunk")
        clips = wanted - {"trunk", "clips"}
        if clips or "clips" in wanted:
            import_clips(made, clips)
    else:
        import_all()
