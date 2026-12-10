from pathlib import Path
import runpy

import unreal


MAP = "/Game/Maps/RTS_District"
BUILDINGS = [
    ("Warsztat", -2250, 800, 820, 310, "Brick"),
    ("Kamienica zachodnia", -1180, 820, 680, 455, "Sandstone"),
    ("Posterunek", 0, 775, 850, 370, "Brick"),
    ("Kamienica wschodnia", 1180, 810, 760, 420, "Sandstone"),
    ("Magazyn", 2310, 845, 995, 315, "Brick"),
    ("Poczta", -2250, -835, 870, 340, "Sandstone"),
    ("Budynek usługowy", -1150, -770, 790, 290, "Brick"),
    ("Biura", 70, -820, 845, 450, "Sandstone"),
    ("Garaż", 1190, -790, 980, 290, "Brick"),
    ("Przychodnia", 2370, -830, 870, 375, "Sandstone"),
]


def main():
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    if assets.does_asset_exist(MAP):
        raise RuntimeError(f"{MAP} already exists.")
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if not levels.new_level(MAP, is_partitioned_world=False):
        raise RuntimeError(f"Could not create {MAP}")

    scripts = Path(__file__).parent
    city = runpy.run_path(str(scripts / "Create-RTSCityMap.py"))
    box = city["make_box_builder"](actors, city["create_materials"](assets))
    ground = box("Płyta dzielnicy", "Miasto/Ulica", (0, 0, -40), (6200, 3150, 80), "Concrete", "BlockAll")
    ground.set_editor_property("tags", ["RTSMoveSurface", "RTSCameraBounds"])
    box("Asfalt", "Miasto/Ulica", (0, 0, 1), (6200, 745, 2), "Asphalt")
    for side in (-1, 1):
        sidewalk = box(f"Chodnik {side}", "Miasto/Ulica",
                       (0, side * 450, 6), (6200, 155, 12), "Concrete", "BlockAll")
        sidewalk.set_editor_property("tags", ["RTSMoveSurface"])
        box("Krawędź jezdni", "Miasto/Ulica", (0, side * 345, 3), (6090, 5, 2), "Paint")
    for x in range(-2820, 2921, 250):
        box("Linia przerywana", "Miasto/Ulica", (x, 0, 3), (105, 8, 2), "Paint")
    for x in (-2750, -625, 655, 2730):
        for y in range(-282, 283, 70):
            box("Przejście dla pieszych", "Miasto/Ulica", (x, y, 3), (116, 22, 2), "Paint")
    for building in BUILDINGS:
        city["add_building"](box, *building)

    def marker(label, tag, center, yaw=0):
        point = actors.spawn_actor_from_class(unreal.TargetPoint, unreal.Vector(*center), unreal.Rotator(yaw=yaw))
        point.set_actor_label(label)
        point.set_editor_property("tags", [tag, "RTSGrenadeStress"] if tag == "RTSSoldierStart" else [tag])
        point.set_folder_path("Miasto/Punkty startowe")

    marker("Start żołnierza", "RTSSoldierStart", (-430, 42, 0))
    for index, (x, y, yaw) in enumerate(((-1620, 235, 0), (170, -230, 180), (1600, 247, 0)), start=1):
        marker(f"Pojazd {index}", "RTSVehicleStart", (x, y, 0), yaw)
    focus = unreal.Vector(0, 0, 100)
    actors.spawn_actor_from_class(unreal.PlayerStart, focus).set_actor_label("Start kamery RTS")
    sun = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(),
                                       unreal.Rotator(pitch=-57, yaw=-130))
    sun.light_component.set_editor_property("intensity", 4.0)
    city["add_navigation"](actors, 3150, 1600)
    rotation = unreal.Rotator(pitch=-55, yaw=-45)
    location = focus - rotation.get_forward_vector() * 5200
    unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(location, rotation)
    runpy.run_path(str(scripts / "Tag-RTSCityMasonry.py"))["tag_masonry"](actors, {b[0] for b in BUILDINGS})
    if not levels.save_current_level():
        raise RuntimeError(f"Could not save {MAP}")
    unreal.log(f"Created {MAP} with {len(BUILDINGS)} buildings and 3 vehicle starts.")


main()
