"""Stage the infantry palette matrix in RTS_City for a Play in Editor check."""
import math

import unreal

TAG = 'RTSInfantryPreview'
ROOT = '/Game/Art/Infantry'
ROLES = ('Rifleman', 'Sniper', 'Medic', 'Supply')
COUNTRIES = ('PL', 'RU', 'CN')


def main():
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    if world.get_name() != 'RTS_City':
        raise RuntimeError('Open RTS_City before staging the infantry.')

    if any(actor.actor_has_tag(TAG) for actor in actors.get_all_level_actors()):
        unreal.log('Infantry preview is already staged.')
        return

    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    meshes = {role: assets.load_asset(f'{ROOT}/SM_Infantry_{role}') for role in ROLES}
    palettes = {(country, slot): assets.load_asset(f'{ROOT}/Materials/MI_{country}_{slot}')
                for country in COUNTRIES for slot in ('Uniform', 'Equipment')}
    if not all(meshes.values()) or not all(palettes.values()):
        raise RuntimeError('Import the infantry meshes and materials first.')

    # Align the rows with the existing camera. The asphalt surface is at Z=2.
    with unreal.ScopedEditorTransaction('Stage RTS infantry preview'):
        for row, country in enumerate(COUNTRIES):
            for column, role in enumerate(ROLES):
                horizontal = (column - 1.5) * 157 / math.sqrt(2)
                vertical = (row - 1) * 172 / math.sqrt(2)
                location = unreal.Vector(horizontal + vertical, horizontal - vertical, 2.2)
                actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, location,
                                                       unreal.Rotator(yaw=150))
                actor.set_actor_label(f'{country} {role}')
                actor.set_folder_path('Infantry Preview')
                actor.set_editor_property('tags', [TAG])
                actor.set_actor_enable_collision(False)
                component = actor.static_mesh_component
                component.set_static_mesh(meshes[role])
                for slot in ('Uniform', 'Equipment'):
                    component.set_material(component.get_material_index(slot), palettes[country, slot])
    unreal.log('Infantry preview staged. Start Play, then zoom in over the center of the street.')


main()
