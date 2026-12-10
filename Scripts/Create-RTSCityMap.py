import unreal
from pathlib import Path
import runpy


MAP = "/Game/Maps/RTS_City"
MATERIALS = "/Game/Art/CityPrototype"
COLORS = {
    "Concrete": (0.32, 0.34, 0.35),
    "Asphalt": (0.055, 0.066, 0.077),
    "Paint": (0.78, 0.76, 0.66),
    "Sandstone": (0.47, 0.34, 0.23),
    "Brick": (0.32, 0.17, 0.12),
    "Roof": (0.18, 0.21, 0.23),
    "Glass": (0.045, 0.115, 0.16),
    "Uniform": (0.14, 0.24, 0.095),
    "Helmet": (0.24, 0.34, 0.14),
    "Skin": (0.45, 0.28, 0.16),
    "UnitMarker": (0.05, 0.68, 0.45),
}


def create_materials(assets):
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    result = {}
    for name, rgb in COLORS.items():
        path = f"{MATERIALS}/M_{name}"
        material = assets.load_asset(path) if assets.does_asset_exist(path) else None
        needs_save = material is None
        if needs_save:
            material = tools.create_asset(f"M_{name}", MATERIALS, unreal.Material, unreal.MaterialFactoryNew())
            expr = unreal.MaterialEditingLibrary.create_material_expression(material, unreal.MaterialExpressionConstant3Vector)
            expr.set_editor_property("constant", unreal.LinearColor(*rgb, 1.0))
            unreal.MaterialEditingLibrary.connect_material_property(expr, "", unreal.MaterialProperty.MP_BASE_COLOR)
        if name == "Concrete" and not material.get_editor_property("used_with_instanced_static_meshes"):
            material.set_editor_property("used_with_instanced_static_meshes", True)
            needs_save = True
        if needs_save:
            unreal.MaterialEditingLibrary.recompile_material(material)
            if not assets.save_loaded_asset(material):
                raise RuntimeError(f"Failed to save {path}")
        result[name] = material
    return result


def make_box_builder(actors, materials):
    cube = unreal.load_asset("/Engine/BasicShapes/Cube.Cube")

    def box(label, folder, center, size, material, collision="NoCollision"):
        actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*center))
        mesh = actor.static_mesh_component
        mesh.set_static_mesh(cube)
        mesh.set_material(0, materials[material])
        mesh.set_collision_profile_name(collision)
        actor.set_actor_scale3d(unreal.Vector(*(dimension / 100.0 for dimension in size)))
        actor.set_actor_label(label)
        actor.set_folder_path(folder)
        return actor

    return box


def add_building(box, name, x, y, length, height, wall):
    folder = f"Miasto/{name}"
    box(name, folder, (x, y, height / 2), (length, 490, height), wall, "BlockAll")
    facade_y = y - (1 if y > 0 else -1) * 247
    box("Dach", folder, (x, y, height + 12), (length + 18, 508, 24), "Roof")
    box("Wejście", folder, (x, facade_y, 66), (92, 12, 132), "Glass")
    for z in range(150, height - 35, 100):
        for dx in (-0.36, -0.18, 0, 0.18, 0.36):
            box("Okno od ulicy", folder, (x + dx * length, facade_y, z), (84, 10, 55), "Glass")
    for y_offset in (-140, 0, 140):
        for z in range(150, height - 35, 100):
            box("Okno boczne", folder, (x - length / 2 - 3, y + y_offset, z), (10, 76, 55), "Glass")
    box("Nadbudówka", folder, (x + length * 0.25, y + 80, height + 40), (105, 85, 38), wall)


def add_navigation(actors, half_length, half_width):
    nav_bounds = actors.spawn_actor_from_class(unreal.NavMeshBoundsVolume, unreal.Vector())
    _, extent = nav_bounds.get_actor_bounds(False)
    if min(extent.x, extent.y, extent.z) <= 0:
        raise RuntimeError("The navigation volume did not receive a box brush")
    nav_bounds.set_actor_scale3d(unreal.Vector(half_length / extent.x, half_width / extent.y, 550 / extent.z))
    nav_bounds.set_actor_label("Obszar nawigacji")


def main():
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    if assets.does_asset_exist(MAP):
        raise RuntimeError(f"{MAP} already exists. This script creates a new map.")

    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if not levels.new_level(MAP, is_partitioned_world=False):
        raise RuntimeError(f"Failed to create {MAP}")

    box = make_box_builder(actors, create_materials(assets))
    ground = box("Podłoże", "Miasto/Ulica", (0, 0, -40), (3200, 2350, 80), "Concrete", "BlockAll")
    ground.set_editor_property("tags", ["RTSMoveSurface"])
    box("Asfalt", "Miasto/Ulica", (0, 0, 1), (3200, 620, 2), "Asphalt")
    for side in (-1, 1):
        sidewalk = box(f"Chodnik {side}", "Miasto/Ulica", (0, side * 395, 6), (3200, 170, 12), "Concrete", "BlockAll")
        sidewalk.set_editor_property("tags", ["RTSMoveSurface"])
        box(f"Krawędź jezdni {side}", "Miasto/Ulica", (0, side * 290, 3), (3100, 5, 2), "Paint")
    for x in range(-1300, 1400, 260):
        box("Linia przerywana", "Miasto/Ulica", (x, 0, 3), (110, 9, 2), "Paint")
    for x in (-1190, 1180):
        for y in range(-215, 216, 72):
            box("Przejście dla pieszych", "Miasto/Ulica", (x, y, 3), (110, 24, 2), "Paint")

    for building in (
        ("Kamienica", -210, 795, 800, 390, "Sandstone"),
        ("Budynek usługowy", 225, -785, 900, 310, "Brick"),
    ):
        add_building(box, *building)

    sun = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(), unreal.Rotator(pitch=-57, yaw=-130))
    sun.light_component.set_editor_property("intensity", 4.0)
    focus = unreal.Vector(0, 0, 100)
    actors.spawn_actor_from_class(unreal.PlayerStart, focus).set_actor_label("Start kamery RTS")
    soldier_start = actors.spawn_actor_from_class(unreal.TargetPoint, unreal.Vector(-640, 175, 0))
    soldier_start.set_actor_label("Start żołnierza")
    soldier_start.set_editor_property("tags", ["RTSSoldierStart"])

    add_navigation(actors, 1650, 1200)

    rotation = unreal.Rotator(pitch=-55, yaw=-45)
    location = focus - rotation.get_forward_vector() * 3500
    unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(location, rotation)
    runpy.run_path(str(Path(__file__).with_name("Tag-RTSCityMasonry.py")))["tag_masonry"](actors)
    if not levels.save_current_level():
        raise RuntimeError(f"Failed to save {MAP}")
    unreal.log(f"Created {MAP}")


if __name__ == "__main__":
    main()
