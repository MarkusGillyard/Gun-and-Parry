# Builds the full-game assets from text: the Shadow body material, every sound and music loop, and the
# Undercroft greybox (First Direction section 12).
# Copyright 2026-2027 Cinqic. All rights reserved.
#
#   python3 -I Tools/audio/make_sounds.py && Tools/audio/numpy_python.sh Tools/audio/make_music.py
#   Tools/ue.sh editor_py Tools/editor/build_game.py
#
# The Undercroft, about 40 x 40 m, pale where you fight and black where you don't:
#   Lamp Court (centre): a round court ~16 m across under a shaft of light, a central pillar, four exits.
#   The Pit and the Bridge (south): a sunken pit with a narrow bridge across it; one bounce from
#     the pit floor reaches the bridge (the pit is 1.6 m deep, sized to the 1.96 m bounce).
#   Drain Gallery (east): a roofed loop whose sightline bends; a good place to reload.
#   Outer ring with four landmark rooms (corners): the Bell, the Stair, the Candles, the Statue.
#   Twelve ink pools around the ring and alcoves; low walls and sarcophagi (1.3 m) to bounce over.
# Rules kept: no dead ends, corridors >= 4 m, ceilings >= 5 m (the void above), 45-degree bevels on
# pillar corners. A greybox: the art kit replaces the blocks later.
import glob
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(__file__))
import build_m1  # noqa: E402  (sound import)

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
LOOK = "/Game/GunParry/Look"
MAP = "/Game/GunParry/Maps/L_Undercroft"
NAMES = ["Ink", "Chalk", "Crimson", "Azure", "Emerald"]
INK, CHALK = 0.0, 1.0

MEL = unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
ASSETS = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)


def log(text):
    unreal.log(f"GP build_game: {text}")


def build_shadow_body():
    """Unlit ink with a chalk-white rim that follows the silhouette (section 14, concept art)."""
    path = f"{LOOK}/M_ShadowBody"
    if ASSETS.does_asset_exist(path):
        ASSETS.delete_asset(path)
    material = TOOLS.create_asset("M_ShadowBody", LOOK, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("used_with_skeletal_mesh", True)  # SK_Shadow
    mpc = unreal.load_asset(f"{LOOK}/MPC_FiveColor")
    fresnel = MEL.create_material_expression(material, unreal.MaterialExpressionFresnel, -700, 200)
    fresnel.set_editor_property("exponent", 3.0)
    fresnel.set_editor_property("base_reflect_fraction", 0.0)
    node = MEL.create_material_expression(material, unreal.MaterialExpressionCustom, -300, 0)
    node.set_editor_property("code", "float R = smoothstep(0.42, 0.5, Rim);\nreturn lerp(Ink.rgb, Chalk.rgb, R);")
    node.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    inputs = []
    for name in ["Ink", "Chalk", "Rim"]:
        entry = unreal.CustomInput()
        entry.set_editor_property("input_name", name)
        inputs.append(entry)
    node.set_editor_property("inputs", inputs)
    for index, name in enumerate(["Ink", "Chalk"]):
        param = MEL.create_material_expression(material, unreal.MaterialExpressionCollectionParameter, -700, -100 + index * 100)
        param.set_editor_property("collection", mpc)
        param.set_editor_property("parameter_name", name)
        MEL.connect_material_expressions(param, "", node, name)
    MEL.connect_material_expressions(fresnel, "", node, "Rim")
    MEL.connect_material_property(node, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(material)
    ASSETS.save_loaded_asset(material, only_if_is_dirty=False)
    log("M_ShadowBody saved")


class Kit:
    def __init__(self, actors, seen=True):
        self.seen = seen  # False: collision only, under the stonework
        self.actors = actors
        self.cube = unreal.load_asset("/Engine/BasicShapes/Cube.Cube")
        self.cylinder = unreal.load_asset("/Engine/BasicShapes/Cylinder.Cylinder")
        self.sphere = unreal.load_asset("/Engine/BasicShapes/Sphere.Sphere")
        self.lit = unreal.load_asset(f"{LOOK}/M_Swatch_Lit")
        self.unlit = unreal.load_asset(f"{LOOK}/M_Swatch_Unlit")
        self.count = 0

    def put(self, mesh, center, size, label, color=CHALK, yaw=0.0, material=None, brightness=None, collide=True):
        if not self.seen and not collide:
            return None  # nothing to see and nothing to touch
        actor = self.actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*center), unreal.Rotator(0, 0, yaw))
        actor.set_actor_label(label)
        actor.set_actor_scale3d(unreal.Vector(size[0] / 100.0, size[1] / 100.0, size[2] / 100.0))
        component = actor.static_mesh_component
        component.set_static_mesh(mesh)
        component.set_material(0, material or self.lit)
        component.set_default_custom_primitive_data_float(0, color)
        if brightness is not None:
            component.set_default_custom_primitive_data_float(1, brightness)
        if not collide:
            actor.set_actor_enable_collision(False)
        if not self.seen:
            component.set_editor_property("visible", False)
            component.set_editor_property("cast_shadow", False)
        self.count += 1
        return actor

    def box(self, x0, y0, x1, y1, z0, z1, label, color=CHALK, yaw=0.0):
        return self.put(self.cube, ((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2), (abs(x1 - x0), abs(y1 - y0), abs(z1 - z0)), label, color, yaw)

    def pillar(self, x, y, size, height, label):
        # A square pillar with 45-degree bevels: two squares, one turned.
        self.put(self.cube, (x, y, height / 2), (size, size, height), label)
        self.put(self.cube, (x, y, height / 2), (size * 0.82, size * 0.82, height), label + "_Bevel", yaw=45.0)


def build_undercroft(dress=None):
    """The layout. With dress (Tools/editor/build_undercroft.py) the blocks are invisible collision and
    dress(actors) places the stonework over them; without it, the plain greybox."""
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if ASSETS.does_asset_exist(MAP):
        if not levels.load_level(MAP):
            raise RuntimeError("could not open " + MAP)
        actors.destroy_actors([a for a in actors.get_all_level_actors()
                               if not isinstance(a, unreal.WorldSettings) and a.get_class() != unreal.Brush.static_class()])
    elif not levels.new_level(MAP):
        raise RuntimeError("could not create " + MAP)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    world.get_world_settings().set_editor_property("force_no_precomputed_lighting", True)
    k = Kit(actors, seen=dress is None)

    H = 2000.0      # half size: 40 x 40 m
    WALL = 500.0    # 5 m walls; the void is the ceiling
    T = 40.0        # wall thickness
    COURT = 800.0   # the Lamp Court's half size (16 m across)
    DOOR = 250.0    # half width of the court's four exits (5 m openings)
    PIT = (-600.0, -1850.0, 600.0, -1150.0)  # x0, y0, x1, y1
    PIT_DEPTH = 160.0

    # Floor, with a hole for the Pit.
    x0, y0, x1, y1 = PIT
    k.box(-H, -H, H, y0, -20, 0, "Floor_South")
    k.box(-H, y1, H, H, -20, 0, "Floor_Main")
    k.box(-H, y0, x0, y1, -20, 0, "Floor_PitWest")
    k.box(x1, y0, H, y1, -20, 0, "Floor_PitEast")
    k.box(x0, y0, x1, y1, -PIT_DEPTH - 20, -PIT_DEPTH, "Pit_Floor")
    k.box(x0, y0, x1, y0 + 2, -PIT_DEPTH, 0, "Pit_WallS")
    k.box(x0, y1 - 2, x1, y1, -PIT_DEPTH, 0, "Pit_WallN")
    k.box(x0, y0, x0 + 2, y1, -PIT_DEPTH, 0, "Pit_WallW")
    k.box(x1 - 2, y0, x1, y1, -PIT_DEPTH, 0, "Pit_WallE")
    # The Bridge: a narrow stone span across the pit (2 m wide), with low rails.
    k.box(-100, y0, 100, y1, -20, 0, "Bridge")
    k.box(-100, y0, -90, y1, 0, 60, "Bridge_RailW")
    k.box(90, y0, 100, y1, 0, 60, "Bridge_RailE")

    # Outer walls.
    k.box(-H - T, H, H + T, H + T, 0, WALL, "Wall_North")
    k.box(-H - T, -H - T, H + T, -H, 0, WALL, "Wall_South")
    k.box(H, -H, H + T, H, 0, WALL, "Wall_East")
    k.box(-H - T, -H, -H, H, 0, WALL, "Wall_West")

    # The Lamp Court: walls around it with four exits, a central pillar, and a shaft of light.
    for side, (ax, ay, bx, by) in {
        "N": (-COURT, COURT, -DOOR, COURT + T), "N2": (DOOR, COURT, COURT, COURT + T),
        "S": (-COURT, -COURT - T, -DOOR, -COURT), "S2": (DOOR, -COURT - T, COURT, -COURT),
        "E": (COURT, -COURT, COURT + T, -DOOR), "E2": (COURT, DOOR, COURT + T, COURT),
        "W": (-COURT - T, -COURT, -COURT, -DOOR), "W2": (-COURT - T, DOOR, -COURT, COURT),
    }.items():
        k.box(ax, ay, bx, by, 0, WALL, f"Court_Wall{side}")
    for cx, cy in [(-COURT, COURT), (COURT, COURT), (-COURT, -COURT), (COURT, -COURT)]:
        k.put(k.cube, (cx, cy, WALL / 2), (180, 180, WALL), "Court_CornerBevel", yaw=45.0)
    k.pillar(0, 0, 200, WALL, "Court_Pillar")

    # The ring is split into four corner rooms and four corridors by partition walls that leave
    # two exits per room (no dead ends).
    for sx in (-1, 1):
        for sy in (-1, 1):
            # Each corner room spans 1300-2000 on both axes; each partition runs 2.5 m from the corner
            # and leaves a 4.5 m door to the outer wall, so every room has two exits.
            k.box(sx * 1300 - T / 2, sy * 1300, sx * 1300 + T / 2, sy * (1300 + 250), 0, WALL, f"Room_{sx}{sy}_PartA")
            k.box(sx * 1300, sy * 1300 - T / 2, sx * (1300 + 250), sy * 1300 + T / 2, 0, WALL, f"Room_{sx}{sy}_PartB")

    # Landmarks: one distinct white silhouette per corner room, visible from the Court.
    # The Bell (north-west): a cracked bell on chains.
    k.put(k.sphere, (-1650, 1650, 380), (260, 260, 300), "Landmark_Bell")
    k.box(-1655, 1645, -1645, 1655, 480, WALL + 300, "Landmark_BellChain")
    # The Stair (north-east): a staircase climbing into the dark.
    for step in range(10):
        k.box(1450 + step * 50, 1450, 1500 + step * 50, 1900, 0, 40 + step * 45, f"Landmark_Stair{step}")
    # The Candles (south-west): a shrine of white flames.
    k.box(-1850, -1850, -1450, -1700, 0, 90, "Landmark_Shrine")
    for i in range(7):
        k.put(k.cylinder, (-1820 + i * 55, -1775, 90 + 35), (14, 14, 70), f"Landmark_Candle{i}")
        k.put(k.sphere, (-1820 + i * 55, -1775, 175), (14, 14, 24), f"Landmark_Flame{i}", material=k.unlit, brightness=4.0, collide=False)
    # The Statue (south-east): a broken faceless man looking up (a nod to the opening).
    k.box(1580, -1720, 1780, -1520, 0, 120, "Landmark_StatueBase")
    k.put(k.cylinder, (1680, -1620, 300), (90, 90, 240), "Landmark_Statue")
    k.put(k.sphere, (1690, -1610, 460), (60, 60, 78), "Landmark_StatueHead")

    # Drain Gallery (east corridor, 4.6 m wide): roofed and dim, a good place to reload, a bad one for Rage.
    k.box(COURT + T, -1300, 1300, 1300, WALL, WALL + 40, "Gallery_Roof", color=INK)

    # The arcade that holds the Gallery's outer side up: four columns, 5.2 m apart.
    for index, y in enumerate((-780, -260, 260, 780)):
        k.box(1300 - 27, y - 27, 1300 + 27, y + 27, 0, WALL, f"Gallery_Column{index}")

    # Cover: pillars that block sight, and low walls and sarcophagi (1.3 m) to bounce over.
    k.pillar(-1050, 0, 160, WALL, "Pillar_West")
    k.pillar(0, 1050, 160, WALL, "Pillar_North")
    k.box(-500, 400, -200, 470, 0, 130, "LowWall_CourtNW")
    k.box(250, -470, 550, -400, 0, 130, "LowWall_CourtSE")
    k.box(-1650, -300, -1450, 300, 0, 130, "Sarcophagus_West")
    k.box(-300, 1550, 300, 1700, 0, 130, "Sarcophagus_North")
    k.box(-1100, -1100, -950, -950, 0, 130, "Sarcophagus_SW")

    # Twelve ink pools around the ring and alcoves.
    pools = [(-1650, 1150), (1150, 1650), (1650, -1150), (-1150, -1650),
             (-1650, -900), (-900, 1650), (900, -1650), (1650, 900),
             (-1100, 1100), (1100, 1100), (1100, -1100), (-1850, 650)]
    for index, (x, y) in enumerate(pools):
        k.put(k.cylinder, (x, y, 0.5), (220, 220, 1), f"InkPool_{index}", color=INK, collide=False)
        point = actors.spawn_actor_from_class(unreal.TargetPoint, unreal.Vector(x, y, 0), unreal.Rotator(0, 0, 0))
        point.set_actor_label(f"InkPoolPoint_{index}")
        point.tags = ["InkPool"]

    # The player starts in the Lamp Court, facing north.
    start = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(0, -500, 100), unreal.Rotator(0, 0, 90))
    start.set_actor_label("PlayerStart")

    # Light: one directional key (forward shading uses one), a white shaft over the Court, and
    # broad unshadowed fills around the ring so no fighting surface goes black.
    key = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 1500), unreal.Rotator(roll=0, pitch=-60, yaw=35))
    key.set_actor_label("Key")
    component = key.get_component_by_class(unreal.DirectionalLightComponent)
    component.set_mobility(unreal.ComponentMobility.MOVABLE)
    component.set_intensity(2.5)
    if dress:
        # The dressed hall carries its light in its stones; this one only lets whoever stands in it throw a shadow.
        key.set_actor_rotation(unreal.Rotator(roll=0, pitch=-76, yaw=35), False)
        component.set_intensity(0.9)
    else:
        shaft = actors.spawn_actor_from_class(unreal.PointLight, unreal.Vector(0, 0, 700), unreal.Rotator(0, 0, 0))
        shaft.set_actor_label("Court_Shaft")
        c = shaft.get_component_by_class(unreal.PointLightComponent)
        c.set_mobility(unreal.ComponentMobility.MOVABLE)
        c.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
        c.set_intensity(120.0)
        c.set_attenuation_radius(1600.0)
        c.set_editor_property("cast_shadows", False)
        for index, (x, y) in enumerate([(-1650, 1650), (1650, 1650), (-1650, -1650), (1650, -1650), (0, 1650), (0, -1650), (1650, 0), (-1650, 0)]):
            fill = actors.spawn_actor_from_class(unreal.PointLight, unreal.Vector(x, y, 420), unreal.Rotator(0, 0, 0))
            fill.set_actor_label(f"Fill_{index}")
            c = fill.get_component_by_class(unreal.PointLightComponent)
            c.set_mobility(unreal.ComponentMobility.MOVABLE)
            c.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
            c.set_intensity(45.0)
            c.set_attenuation_radius(1500.0)
            c.set_editor_property("cast_shadows", False)

    # The navigation mesh the Shadows path on: generated at runtime around the player (a navigation
    # invoker on AGPCharacter, 45 m, which covers the whole arena), so no bounds volume is needed.
    # A bounds volume placed through the editor's actor factory, which gives it its box brush.
    bounds = actors.spawn_actor_from_object(unreal.NavMeshBoundsVolume.static_class(), unreal.Vector(0, 0, 100), unreal.Rotator(0, 0, 0))
    bounds.set_actor_label("NavMeshBounds")
    bounds.set_actor_scale3d(unreal.Vector(H * 2.2 / 200.0, H * 2.2 / 200.0, 1000 / 200.0))
    log(f"nav bounds: {bounds.get_actor_bounds(False)}")

    if dress:
        dress(actors)
    if not levels.save_current_level():
        raise RuntimeError("could not save " + MAP)
    log(f"{MAP} saved: {k.count} pieces, {len(pools)} ink pools")


def main():
    build_m1.import_sounds()
    build_shadow_body()
    build_undercroft()
    log("done")


if __name__ == "__main__":
    main()
