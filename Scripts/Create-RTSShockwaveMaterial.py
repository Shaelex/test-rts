import unreal


PACKAGE = "/Game/Art/Destruction"
NAME = "M_ShockwaveRing"


def main():
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    if assets.does_asset_exist(f"{PACKAGE}/{NAME}"):
        raise RuntimeError(f"{NAME} already exists.")

    tools = unreal.AssetToolsHelpers.get_asset_tools()
    material = tools.create_asset(NAME, PACKAGE, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
    edits = unreal.MaterialEditingLibrary

    def node(kind, x, y):
        return edits.create_material_expression(material, kind, x, y)

    coordinates = node(unreal.MaterialExpressionTextureCoordinate, -640, -20)
    opacity = node(unreal.MaterialExpressionScalarParameter, -640, 140)
    opacity.set_editor_property("parameter_name", "Opacity")
    opacity.set_editor_property("default_value", 0.0)
    tint = node(unreal.MaterialExpressionConstant3Vector, -320, -240)
    tint.set_editor_property("constant", unreal.LinearColor(0.82, 0.70, 0.54, 1.0))

    ring = node(unreal.MaterialExpressionCustom, -330, -20)
    ring.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    ring.set_editor_property("code", """
float2 p = UV * 2.0 - 1.0;
float r = length(p);
float edge = 1.0 - smoothstep(0.012, 0.085, abs(r - 0.84));
float trailingDust = (1.0 - smoothstep(0.03, 0.16, abs(r - 0.72))) * 0.38;
float variation = 0.78 + 0.22 * sin(p.x * 23.0 + p.y * 17.0);
return (edge + trailingDust) * variation * Opacity;
""")
    uv = unreal.CustomInput()
    uv.set_editor_property("input_name", "UV")
    fade = unreal.CustomInput()
    fade.set_editor_property("input_name", "Opacity")
    ring.set_editor_property("inputs", [uv, fade])
    if not all((
        edits.connect_material_expressions(coordinates, "", ring, "UV"),
        edits.connect_material_expressions(opacity, "", ring, "Opacity"),
        edits.connect_material_property(ring, "", unreal.MaterialProperty.MP_OPACITY),
        edits.connect_material_property(tint, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR),
    )):
        raise RuntimeError("Unable to wire the shockwave material.")
    edits.recompile_material(material)
    if not assets.save_loaded_asset(material):
        raise RuntimeError("Unable to save the shockwave material.")
    unreal.log(f"Created {PACKAGE}/{NAME}")


main()
