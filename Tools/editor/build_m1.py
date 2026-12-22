# Builds the M1 assets from text: imports the sounds and builds L_M1Room.
# Copyright 2026-2027 Cinqic. All rights reserved.
#
#   python3 -I Tools/audio/make_sounds.py && Tools/audio/numpy_python.sh Tools/audio/make_music.py
#   Tools/ue.sh editor_py Tools/editor/build_m1.py
#
# L_M1Room (section 21, M1: "one room"): a 24 x 24 m room, pale where you fight (chalk floor and
# walls, section 14's value rule) under the black void, with a pillar that breaks sightlines, a
# 1.3 m low wall to bounce over, and four ink pools (TargetPoints tagged "InkPool") the Red Eye
# rises from. A greybox; the Undercroft itself is M2.
import os

import unreal

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
MAP = "/Game/GunParry/Maps/L_M1Room"
LIT = "/Game/GunParry/Look/M_Swatch_Lit.M_Swatch_Lit"

INK, CHALK = 0.0, 1.0

ASSETS = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)


def log(text):
    unreal.log(f"GP build_m1: {text}")


def import_sounds():
    import import_audio  # noqa: E402  (Tools/editor, beside this file)
    import_audio.import_audio()


def block(actors, mesh, material, center, size_cm, label, color=CHALK, yaw=0.0):
    actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*center), unreal.Rotator(0, 0, yaw))
    actor.set_actor_label(label)
    actor.set_actor_scale3d(unreal.Vector(size_cm[0] / 100.0, size_cm[1] / 100.0, size_cm[2] / 100.0))
    component = actor.static_mesh_component
    component.set_static_mesh(mesh)
    component.set_material(0, material)
    component.set_default_custom_primitive_data_float(0, color)
    return actor


def directional(actors, label, pitch, yaw, lux, shadows):
    light = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 800), unreal.Rotator(roll=0, pitch=pitch, yaw=yaw))
    light.set_actor_label(label)
    component = light.get_component_by_class(unreal.DirectionalLightComponent)
    component.set_mobility(unreal.ComponentMobility.MOVABLE)
    component.set_intensity(lux)
    component.set_editor_property("cast_shadows", shadows)


def build_room():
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
    world.get_world_settings().set_editor_property("force_no_precomputed_lighting", True)

    cube = unreal.load_asset("/Engine/BasicShapes/Cube.Cube")
    cylinder = unreal.load_asset("/Engine/BasicShapes/Cylinder.Cylinder")
    lit = unreal.load_asset(LIT)

    half = 1200.0   # 24 x 24 m
    wall_h = 500.0  # ceilings at least 5 m (section 12); here the void is the ceiling
    thick = 40.0
    block(actors, cube, lit, (0, 0, -10), (2 * half, 2 * half, 20), "Floor")
    block(actors, cube, lit, (0, half + thick / 2, wall_h / 2), (2 * half + 2 * thick, thick, wall_h), "Wall_North")
    block(actors, cube, lit, (0, -half - thick / 2, wall_h / 2), (2 * half + 2 * thick, thick, wall_h), "Wall_South")
    block(actors, cube, lit, (half + thick / 2, 0, wall_h / 2), (thick, 2 * half, wall_h), "Wall_East")
    block(actors, cube, lit, (-half - thick / 2, 0, wall_h / 2), (thick, 2 * half, wall_h), "Wall_West")
    # A pillar that breaks sightlines, with 45-degree bevelled corners (an octagon from two squares).
    block(actors, cube, lit, (0, 200, wall_h / 2), (160, 160, wall_h), "Pillar")
    block(actors, cube, lit, (0, 200, wall_h / 2), (160, 160, wall_h), "Pillar_Bevel", yaw=45.0)
    # Low cover the player can bounce over (1.3 m, section 12).
    block(actors, cube, lit, (-500, -350, 65), (600, 60, 130), "LowWall")
    block(actors, cube, lit, (600, 650, 65), (60, 500, 130), "LowWall_East")

    # Ink pools: flush ink discs where the Red Eye rises.
    for index, (x, y) in enumerate([(-900, 900), (900, 900), (-900, -300), (900, -300)]):
        disc = block(actors, cylinder, lit, (x, y, 0.5), (220, 220, 1), f"InkPool_{index}", color=INK)
        disc.set_actor_enable_collision(False)
        point = actors.spawn_actor_from_class(unreal.TargetPoint, unreal.Vector(x, y, 0), unreal.Rotator(0, 0, 0))
        point.set_actor_label(f"InkPoolPoint_{index}")
        point.tags = ["InkPool"]

    start = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(0, -900, 100), unreal.Rotator(0, 0, 90))
    start.set_actor_label("PlayerStart")

    # Light from above at an angle. Forward shading uses a single directional light, so the fill
    # that keeps the far walls from going black is a few broad point lights, unshadowed.
    directional(actors, "Key", -55.0, 30.0, 3.14159, True)
    for index, (x, y) in enumerate([(-700, -700), (700, -700), (-700, 700), (700, 700)]):
        fill = actors.spawn_actor_from_class(unreal.PointLight, unreal.Vector(x, y, 450), unreal.Rotator(0, 0, 0))
        fill.set_actor_label(f"Fill_{index}")
        component = fill.get_component_by_class(unreal.PointLightComponent)
        component.set_mobility(unreal.ComponentMobility.MOVABLE)
        component.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
        component.set_intensity(60.0)
        component.set_attenuation_radius(2600.0)
        component.set_editor_property("cast_shadows", False)

    if not levels.save_current_level():
        raise RuntimeError("could not save " + MAP)
    log(f"{MAP} saved")


def main():
    import_sounds()
    build_room()
    log("done")


if __name__ == "__main__":
    main()
