"""Author interior and landscape materials and dress the existing RTS maps."""

import os
import random
import runpy
from pathlib import Path

import unreal


LOOK = runpy.run_path(str(Path(__file__).with_name("Apply-RTSCityLook.py")))
ART = LOOK["ART"]


def author_materials(input_dir):
    assets = LOOK["ASSETS"]
    textures = {}
    for name, slug in (("InteriorWood", "laminate_floor_03"), ("Lawn", "grass_ground")):
        textures[name] = {
            channel: LOOK["import_texture"](input_dir, f"{slug}_{channel}", f"T_{name}_{channel}", channel)
            for channel in ("Color", "Normal", "ARM")
        }
    textures["InteriorTile"] = {
        channel: assets.load_asset(f"{ART}/SurfaceTextures/T_Pavers_{channel}")
        for channel in ("Color", "Normal", "ARM")
    }
    surface = LOOK["surface"]
    solid = LOOK["solid"]
    materials = {
        "InteriorWood": surface("InteriorWood", textures["InteriorWood"], tile=192, saturation=0.66,
                                tint=(0.91, 0.86, 0.80), normal=0.55),
        "InteriorTile": surface("InteriorTile", textures["InteriorTile"], tile=155, saturation=0.16,
                                tint=(1.03, 1.07, 1.08), normal=0.43),
        "Lawn": surface("Lawn", textures["Lawn"], tile=181, saturation=0.86,
                        tint=(0.83, 1.03, 0.73), normal=0.65),
        "InteriorFabric": solid("InteriorFabric", (0.068, 0.126, 0.114), 0.88),
        "InteriorLinen": solid("InteriorLinen", (0.57, 0.53, 0.40), 0.94),
        "FlowerSoil": solid("FlowerSoil", (0.085, 0.050, 0.032), 0.96),
        "FlowerLeaf": solid("FlowerLeaf", (0.084, 0.231, 0.046), 0.84),
        "FlowerGold": solid("FlowerGold", (0.74, 0.35, 0.043), 0.74),
        "FlowerRed": solid("FlowerRed", (0.48, 0.054, 0.084), 0.73),
        "FlowerIvory": solid("FlowerIvory", (0.68, 0.63, 0.47), 0.78),
    }
    if not LOOK["current_material"]("InteriorCutaway"):
        graph = LOOK["Graph"]("InteriorCutaway", instanced=True)
        graph.material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
        graph.material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
        graph.material.set_editor_property("two_sided", False)
        graph.property(graph.vector((0.27, 0.36, 0.39), -230, -80), "EMISSIVE_COLOR")
        graph.property(graph.scalar(0.13, -230, 120), "OPACITY")
        graph.finish()
    return materials


def dress_map(path, materials):
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if not levels.load_level(path):
        raise RuntimeError(f"Unable to load {path}")
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    contents = actors.get_all_level_actors()
    existing = {actor.get_actor_label(): actor for actor in contents if "RTSInteriorLook" in
                [str(tag) for tag in actor.tags]}
    cube = unreal.load_asset("/Engine/BasicShapes/Cube")
    sphere = unreal.load_asset("/Engine/BasicShapes/Sphere")
    cylinder = unreal.load_asset("/Engine/BasicShapes/Cylinder")
    district = path.endswith("District")

    def prop(label, center, size, material, shape=cube, shadow=True, parent=None):
        current = existing.get(label)
        if not current:
            current = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*center))
            current.set_actor_label(label)
            current.set_folder_path("Miasto/Zieleń i architektura")
            current.set_editor_property("tags", ["RTSInteriorLook"])
        component = current.static_mesh_component
        component.set_static_mesh(shape)
        component.set_material(0, material)
        component.set_collision_profile_name("NoCollision")
        component.set_editor_property("can_ever_affect_navigation", False)
        component.set_editor_property("cast_shadow", shadow)
        current.set_actor_location(unreal.Vector(*center), False, True)
        current.set_actor_scale3d(unreal.Vector(*(value / 100 for value in size)))
        if parent and current.get_attach_parent_actor() != parent:
            current.attach_to_actor(parent, "", unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD,
                                    unreal.AttachmentRule.KEEP_WORLD, weld_simulated_bodies=False)
        return current

    for item in contents:
        if isinstance(item, unreal.DirectionalLight):
            item.light_component.set_editor_property("contact_shadow_length", 0.0)
        elif isinstance(item, unreal.PostProcessVolume) and item.get_actor_label() == "Ekspozycja dzielnicy":
            settings = item.get_editor_property("settings")
            for field, value in (("vignette_intensity", 0.0), ("auto_exposure_min_brightness", -0.75),
                                 ("auto_exposure_max_brightness", -0.75)):
                settings.set_editor_property(f"override_{field}", True)
                settings.set_editor_property(field, value)
            item.set_editor_property("settings", settings)

    definitions = {
        "RTSWorkshop": ("Warsztat", "Magazyn", "Garaż", "Budynek usługowy"),
        "RTSOffice": ("Biura", "Poczta", "Przychodnia", "Posterunek"),
    }
    stone = unreal.load_asset(f"{ART}/M_StreetConcrete")
    metal = unreal.load_asset(f"{ART}/M_Galvanized")
    tagged = 0
    for shell in contents:
        tags = [str(tag) for tag in shell.tags]
        if "RTSMasonryShell" not in tags:
            continue
        label = shell.get_actor_label()
        kind = next((name for name, labels in definitions.items() if label in labels), "RTSResidential")
        shell.set_editor_property("tags", [tag for tag in tags if tag not in (*definitions, "RTSResidential")] + [kind])
        tagged += 1
        origin = shell.get_actor_location()
        street = -1 if origin.y > 0 else 1
        for index, detail in enumerate(shell.get_attached_actors()):
            detail_label = detail.get_actor_label()
            point = detail.get_actor_location()
            if detail_label.startswith("Wejście"):
                width = 186 if kind == "RTSWorkshop" else 156
                prop(f"{label} okap wejścia", (point.x, point.y + street * 25, 226),
                     (width, 74, 12), metal if kind != "RTSResidential" else stone, parent=shell)
            elif kind == "RTSResidential" and detail_label.startswith("Okno od ulicy"):
                prop(f"{label} parapet {index}", (point.x, point.y + street * 7, point.z - 29),
                     (102, 27, 5), stone, parent=shell)

    rng = random.Random(971 if district else 351)
    lawn_x = (-2310, -1170, 0, 1180, 2320) if district else (-780, 500)
    outer_y = 1255 if district else 1080
    for side in (-1, 1):
        for index, x in enumerate(lawn_x):
            width = (875 if district else 770) + rng.randrange(-65, 65)
            y = side * (outer_y + rng.randrange(-20, 20))
            key = f"Trawnik {side} {index}"
            prop(key, (x, y, 1.5), (width, 172, 5), materials["Lawn"], shadow=False)
            size = 114 + rng.randrange(0, 30)
            bed_y = y - side * 57
            prop(f"{key} rabata", (x + 29, bed_y, 5.4), (size, 51, 4), materials["FlowerSoil"], sphere)
            for flower in range(7):
                fx = x + 29 + rng.uniform(-size * 0.4, size * 0.4)
                fy = bed_y + rng.uniform(-15, 15)
                height = rng.uniform(11, 25)
                color = materials[("FlowerGold", "FlowerRed", "FlowerIvory")[(index + flower // 3) % 3]]
                prop(f"{key} łodyga {flower}", (fx, fy, height * 0.5 + 5.0), (3.0, 3.0, height),
                     materials["FlowerLeaf"], cylinder, shadow=False)
                prop(f"{key} kwiat {flower}", (fx, fy, height + 5.0), (12, 12, 5), color, sphere, shadow=False)
    if not tagged or not levels.save_current_level():
        raise RuntimeError(f"Failed to author interior and outdoor areas in {path}")
    unreal.log(f"RTS_INTERIORS Map ready: {path}, {tagged} building types assigned")


if __name__ == "__main__":
    materials = author_materials(Path(os.environ["RTS_CITY_LOOK_SOURCES"]))
    for path in LOOK["MAPS"]:
        dress_map(path, materials)
