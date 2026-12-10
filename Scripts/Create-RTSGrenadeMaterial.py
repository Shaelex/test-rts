import unreal


PACKAGE = "/Game/Art/Weapons"
NAME = "M_GrenadeGlow"


def main():
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    if assets.does_asset_exist(f"{PACKAGE}/{NAME}"):
        raise RuntimeError(f"{NAME} already exists.")

    tools = unreal.AssetToolsHelpers.get_asset_tools()
    material = tools.create_asset(NAME, PACKAGE, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    edits = unreal.MaterialEditingLibrary

    glow = edits.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -320, -100)
    glow.set_editor_property("parameter_name", "Glow")
    glow.set_editor_property("default_value", unreal.LinearColor(5.0, 1.15, 0.13, 1.0))
    edits.connect_material_property(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    opacity = edits.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -320, 80)
    opacity.set_editor_property("parameter_name", "Opacity")
    opacity.set_editor_property("default_value", 0.85)
    edits.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)

    edits.recompile_material(material)
    if not assets.save_loaded_asset(material):
        raise RuntimeError(f"Failed to save {NAME}.")
    unreal.log(f"Created {PACKAGE}/{NAME}")


main()
