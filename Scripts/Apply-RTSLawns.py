"""Build low grass geometry over the existing district lawns."""

import math
import random
import re
import runpy
from pathlib import Path

import unreal


LOOK = runpy.run_path(str(Path(__file__).with_name("Apply-RTSCityLook.py")))
ART = LOOK["ART"]
WIDTH, DEPTH = 840, 172


def write_grass(path, seed):
    rng = random.Random(seed)
    vertices = []
    faces = []
    for column in range(-WIDTH // 2 + 5, WIDTH // 2, 8):
        edge = 77 + 4 * math.sin(column * 0.044) + 2 * math.cos(column * 0.10)
        for row in range(-80, 81, 8):
            if abs(row) > edge or (abs(column - 29) < 70 and abs(row + 57) < 26):
                continue
            thickness = 0.58 + 0.34 * math.sin(column * 0.06 + row * 0.095)
            if rng.random() > thickness:
                continue
            for _ in range(rng.randint(3, 5)):
                x, y = column + rng.uniform(-5, 5), row + rng.uniform(-4, 4)
                angle = rng.uniform(0, math.tau)
                side_x, side_y = math.cos(angle), math.sin(angle)
                sway = rng.uniform(2, 8)
                height = rng.triangular(4.0, 15.0, 7.5)
                half = rng.uniform(0.35, 0.93)
                index = len(vertices) + 1
                for fraction, width in ((0.0, half), (0.53, half * 0.70)):
                    bx = x - side_y * sway * fraction ** 2
                    by = y + side_x * sway * fraction ** 2
                    vertices.extend((bx + sign * side_x * width, height * fraction, by + sign * side_y * width)
                                    for sign in (-1, 1))
                vertices.append((x - side_y * sway, height, y + side_x * sway))
                faces.extend(((index, index + 1, index + 2), (index + 1, index + 3, index + 2),
                              (index + 2, index + 3, index + 4)))
    with path.open("w", encoding="ascii") as output:
        output.write(f"o {path.stem}\n")
        output.writelines(f"v {x:.3f} {-y:.3f} {up:.3f}\n" for x, up, y in vertices)
        output.write("vt 0 0\nvt 1 0\nvt 0 0.53\nvt 1 0.53\nvt 0.5 1\n")
        output.writelines("f " + " ".join(f"{v}/{(v - 1) % 5 + 1}" for v in face) + "\n" for face in faces)


def import_grass(index):
    name = f"SM_LawnGrass_{index}"
    destination = f"{ART}/{name}"
    generated = Path(unreal.Paths.project_saved_dir()).resolve() / "GeneratedLawns"
    generated.mkdir(parents=True, exist_ok=True)
    source = generated / f"{name}.obj"
    write_grass(source, 4621 + index)
    task = unreal.AssetImportTask()
    task.filename = str(source)
    task.destination_path = ART
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    settings = unreal.FbxImportUI()
    settings.import_materials = False
    settings.import_textures = False
    settings.static_mesh_import_data.combine_meshes = True
    settings.static_mesh_import_data.auto_generate_collision = False
    settings.static_mesh_import_data.generate_lightmap_u_vs = False
    task.options = settings
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    mesh = unreal.load_asset(destination)
    if not mesh:
        raise RuntimeError(f"Grass mesh import failed for {source}")
    unreal.log(f"RTS_LAWNS {name} bounds: {mesh.get_bounding_box()}")
    LOOK["save"](mesh)
    return mesh


def lawn_materials():
    textures = {channel: unreal.load_asset(f"{ART}/SurfaceTextures/T_Lawn_{channel}")
                for channel in ("Color", "Normal", "ARM")}
    soil = LOOK["surface"]("LawnUndergrowth", textures, tile=143, saturation=0.66,
                            tint=(0.45, 0.68, 0.39), normal=0.8)
    blades = LOOK["current_material"]("LawnBlades")
    if not blades:
        graph = LOOK["Graph"]("LawnBlades")
        graph.material.set_editor_property("two_sided", True)
        graph.material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
        position = graph.node("WorldPosition", -600, 0)
        color = graph.custom("Species mix and darker roots", """
float3 P = Position;
float root = saturate((P.z - 4.0) / 11.0);
float stripe = 0.5 + 0.24 * sin(P.x * 0.064 + cos(P.y * 0.102))
                   + 0.20 * sin(P.y * 0.33 - P.x * 0.18);
float3 leaf = lerp(float3(0.035, 0.083, 0.018), float3(0.123, 0.173, 0.038), stripe);
return leaf * lerp(0.53, 1.32, root);
""", 3, [("Position", position)], -280, 0)
        graph.property(color, "BASE_COLOR")
        graph.property(color, "SUBSURFACE_COLOR")
        graph.property(graph.scalar(0.84, -280, 180), "ROUGHNESS")
        graph.property(graph.scalar(0.28, -280, 290), "OPACITY")
        blades = graph.finish()
    return soil, blades


def dress_map(path, meshes, soil, blades):
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if not levels.load_level(path):
        raise RuntimeError(f"Unable to load {path}")
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    contents = actors.get_all_level_actors()
    existing = {actor.get_actor_label(): actor for actor in contents if actor.actor_has_tag("RTSLawnBlades")}
    count = 0
    for ground in contents:
        label = ground.get_actor_label()
        match = re.fullmatch(r"Trawnik (-?1) (\d+)", label)
        if not match or not ground.actor_has_tag("RTSInteriorLook"):
            continue
        ground.static_mesh_component.set_material(0, soil)
        location = ground.get_actor_location() + unreal.Vector(0, 0, 2.45)
        scale = ground.get_actor_scale3d()
        name = f"{label} źdźbła"
        patch = existing.get(name) or actors.spawn_actor_from_class(unreal.StaticMeshActor, location)
        patch.set_actor_label(name)
        patch.set_editor_property("tags", ["RTSLawnBlades"])
        patch.set_folder_path("Miasto/Zieleń i architektura")
        component = patch.static_mesh_component
        component.set_static_mesh(meshes[int(match[2]) % len(meshes)])
        component.set_material(0, blades)
        component.set_collision_profile_name("NoCollision")
        component.set_editor_property("can_ever_affect_navigation", False)
        component.set_editor_property("cast_shadow", False)
        patch.set_actor_location(location, False, True)
        # Mirror the patch with the flower bed on the street-facing side.
        patch.set_actor_scale3d(unreal.Vector(scale.x * 100 / WIDTH, int(match[1]) * scale.y * 100 / DEPTH, 1))
        count += 1
    if not count or not levels.save_current_level():
        raise RuntimeError(f"Unable to save grass on {path}")
    unreal.log(f"RTS_LAWNS {path}: {count} grass meshes placed")


if __name__ == "__main__":
    meshes = [import_grass(index) for index in range(2)]
    soil, blades = lawn_materials()
    for path in LOOK["MAPS"]:
        dress_map(path, meshes, soil, blades)
