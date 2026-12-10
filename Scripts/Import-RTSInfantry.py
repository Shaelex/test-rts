"""Import the generated infantry into Unreal Editor. Run with PythonScriptPlugin."""
import json
from pathlib import Path

import unreal

ROOT = '/Game/Art/Infantry'
SOURCE = Path(unreal.Paths.project_dir()).resolve() / 'ArtSource' / 'Infantry'
ROLES = ('Rifleman', 'Sniper', 'Medic', 'Supply')
ASSETS = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
EDIT = unreal.MaterialEditingLibrary


def ensure(name, folder, kind, factory):
    path = f'{folder}/{name}'
    return ASSETS.load_asset(path) if ASSETS.does_asset_exist(path) else TOOLS.create_asset(
        name, folder, kind, factory())


def import_asset(file, folder, name, pipeline=None):
    path = f'{folder}/{name}'
    if ASSETS.does_asset_exist(path):
        return ASSETS.load_asset(path)
    manager = unreal.InterchangeManager.get_interchange_manager_scripted()
    data = manager.create_source_data(str(SOURCE / file))
    options = unreal.ImportAssetParameters()
    options.set_editor_property('is_automated', True)
    options.set_editor_property('destination_name', name)
    if pipeline:
        options.set_editor_property('override_pipelines', [unreal.SoftObjectPath(pipeline.get_path_name())])
    manager.import_asset(folder, data, options)
    asset = ASSETS.load_asset(path)
    if not asset:
        raise RuntimeError(f'Import failed for {path}')
    return asset


def save(asset):
    if not ASSETS.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError(f'Could not save {asset.get_path_name()}')


def from_srgb(hex_color):
    def channel(index):
        value = int(hex_color[index:index + 2], 16) / 255
        return value / 12.92 if value <= .04045 else ((value + .055) / 1.055) ** 2.4

    return unreal.LinearColor(*(channel(i) for i in (1, 3, 5)), 1)


def material(texture):
    folder = f'{ROOT}/Materials'
    parent = ensure('M_Infantry', folder, unreal.Material, unreal.MaterialFactoryNew)
    if EDIT.get_num_material_expressions(parent):
        return parent

    def node(kind, x, y, **properties):
        expression = EDIT.create_material_expression(parent, kind, x, y)
        for key, value in properties.items():
            expression.set_editor_property(key, value)
        return expression

    colors = node(unreal.MaterialExpressionVertexColor, -670, -160)
    tint = node(unreal.MaterialExpressionVectorParameter, -670, -20, parameter_name='Tint',
                default_value=unreal.LinearColor(1, 1, 1, 1))
    tinted = node(unreal.MaterialExpressionMultiply, -370, -130)
    EDIT.connect_material_expressions(colors, '', tinted, 'A')
    EDIT.connect_material_expressions(tint, '', tinted, 'B')

    camo = node(unreal.MaterialExpressionTextureSampleParameter2D, -670, 240,
                parameter_name='CamoPattern', texture=texture)
    strength = node(unreal.MaterialExpressionScalarParameter, -670, 470,
                    parameter_name='CamoStrength', default_value=0)
    pattern = node(unreal.MaterialExpressionLinearInterpolate, -365, 170, const_a=1)
    EDIT.connect_material_expressions(camo, 'R', pattern, 'B')
    EDIT.connect_material_expressions(strength, '', pattern, 'Alpha')
    base = node(unreal.MaterialExpressionMultiply, -150, -100)
    EDIT.connect_material_expressions(tinted, '', base, 'A')
    EDIT.connect_material_expressions(pattern, '', base, 'B')
    EDIT.connect_material_property(base, '', unreal.MaterialProperty.MP_BASE_COLOR)
    roughness = node(unreal.MaterialExpressionConstant, -150, 100, r=.84)
    EDIT.connect_material_property(roughness, '', unreal.MaterialProperty.MP_ROUGHNESS)
    parent.set_editor_property('used_with_nanite', True)
    EDIT.recompile_material(parent)
    save(parent)
    return parent


def main():
    folder = f'{ROOT}/Materials'
    texture = import_asset('Camo.png', folder, 'T_InfantryCamo')
    save(texture)
    parent = material(texture)
    variants = {}
    palettes = json.loads((SOURCE / 'Palettes.json').read_text(encoding='utf-8'))
    for country, palette in palettes.items():
        variants[country] = {}
        for slot, tint in palette.items():
            instance = ensure(f'MI_{country}_{slot}', folder, unreal.MaterialInstanceConstant,
                              unreal.MaterialInstanceConstantFactoryNew)
            EDIT.set_material_instance_parent(instance, parent)
            EDIT.set_material_instance_vector_parameter_value(instance, 'Tint', from_srgb(tint))
            EDIT.set_material_instance_scalar_parameter_value(instance, 'CamoStrength', float(slot == 'Uniform'))
            save(instance)
            variants[country][slot] = instance

    # Keep the GLB slot names and per-vertex detail colors. Supply materials explicitly.
    pipeline = unreal.InterchangeGenericAssetsPipeline()
    pipeline.set_editor_property('use_source_name_for_asset', True)
    pipeline.set_editor_property('import_offset_rotation', unreal.Rotator(yaw=-90))
    pipeline.material_pipeline.set_editor_property('import_materials', False)
    pipeline.material_pipeline.texture_pipeline.set_editor_property('import_textures', False)
    pipeline.mesh_pipeline.set_editor_property('collision', False)

    for role in ROLES:
        name = f'SM_Infantry_{role}'
        mesh = import_asset(f'{name}.glb', ROOT, name, pipeline)
        materials = mesh.get_editor_property('static_materials')
        bounds = mesh.get_bounding_box()
        if len(materials) != 3 or abs(bounds.min.z) > .1 or abs(bounds.max.z - 184.8) > .5:
            raise RuntimeError(f'Unexpected slots or bounds for {name}: {materials} {bounds}')
        for index, slot in enumerate(materials):
            label = str(slot.material_slot_name)
            if label == 'Details':
                material_interface = parent
            else:
                material_interface = variants['PL'][label]
            mesh.set_material(index, material_interface)
        save(mesh)
        unreal.log(f'Infantry validated {name}: {mesh.get_num_triangles(0)} triangles, {bounds}')
    unreal.log('Infantry asset import verified successfully')


if __name__ == '__main__':
    main()
