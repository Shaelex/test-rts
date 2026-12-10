import unreal


MAP = "/Game/Maps/RTS_Prototype"
TILE_COUNT = 12
TILE_STRIDE = 250.0
TILE_DEPTH = 30.0
CAMERA_DISTANCE = 3500.0
CAMERA_FOCUS_HEIGHT = 100.0


def main():
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    if assets.does_asset_exist(MAP):
        raise RuntimeError(f"{MAP} already exists. This script creates a new map.")

    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if not levels.new_level(MAP, is_partitioned_world=False):
        raise RuntimeError(f"Failed to create {MAP}")

    cube = unreal.load_asset("/Engine/BasicShapes/Cube.Cube")
    for row in range(TILE_COUNT):
        for column in range(TILE_COUNT):
            x = (column - (TILE_COUNT - 1) / 2) * TILE_STRIDE
            y = (row - (TILE_COUNT - 1) / 2) * TILE_STRIDE
            tile = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(x, y, -TILE_DEPTH / 2))
            tile.static_mesh_component.set_static_mesh(cube)
            tile.set_actor_scale3d(unreal.Vector(2.42, 2.42, TILE_DEPTH / 100))
            tile.set_folder_path("RTS/Plansza")
            tile.set_actor_label(f"Kafel {row + 1:02d}-{column + 1:02d}")

    sun = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(), unreal.Rotator(pitch=-55, yaw=30))
    sun.light_component.set_editor_property("intensity", 4.0)
    sun.set_actor_label("Światło planszy")

    focus = unreal.Vector(0, 0, CAMERA_FOCUS_HEIGHT)
    start = actors.spawn_actor_from_class(unreal.PlayerStart, focus)
    start.set_actor_label("Start kamery RTS")

    rotation = unreal.Rotator(pitch=-55, yaw=-45)
    location = focus - rotation.get_forward_vector() * CAMERA_DISTANCE
    preview = actors.spawn_actor_from_class(unreal.CameraActor, location, rotation)
    preview.set_actor_label("Podgląd RTS")
    preview.set_editor_property("is_editor_only_actor", True)
    camera = preview.get_component_by_class(unreal.CameraComponent)
    camera.set_editor_property("projection_mode", unreal.CameraProjectionMode.ORTHOGRAPHIC)
    camera.set_editor_property("ortho_width", 3400.0)

    unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(location, rotation)
    if not levels.save_current_level():
        raise RuntimeError(f"Failed to save {MAP}")
    unreal.log(f"Created {MAP}")


main()
