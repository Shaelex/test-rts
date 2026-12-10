import math
import random
import struct
import zlib
from pathlib import Path

import unreal


PACKAGE = "/Game/Art/Destruction"
SIZE = 128


def write_puff_texture(path):
    rng = random.Random(26)
    lobes = [(0.0, 0.0, 0.54, 0.84)]
    for index in range(10):
        angle = math.tau * index / 10 + rng.uniform(-0.2, 0.2)
        distance = rng.uniform(0.19, 0.52)
        lobes.append((math.cos(angle) * distance, math.sin(angle) * distance,
                      rng.uniform(0.21, 0.36), rng.uniform(0.22, 0.65)))
    rows = bytearray()
    for y in range(SIZE):
        rows.append(0)
        v = (y + 0.5) * 2 / SIZE - 1
        for x in range(SIZE):
            u = (x + 0.5) * 2 / SIZE - 1
            radius = math.hypot(u, v)
            rim = max(0.0, min(1.0, (0.97 - radius) / 0.26))
            density = max(power * math.exp(-((u - cx) ** 2 + (v - cy) ** 2) / spread ** 2)
                          for cx, cy, spread, power in lobes)
            detail = (0.81 + 0.11 * math.sin(u * 18 + math.sin(v * 12)) *
                      math.cos(v * 15 + math.sin(u * 10)) + 0.08 * math.sin(u * 43 + v * 31))
            value = max(0.0, min(1.0, density * rim * rim * detail * 1.65))
            rows.extend((255, 255, 255, round(255 * value)))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    header = struct.pack(">IIBBBBB", SIZE, SIZE, 8, 6, 0, 0, 0)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) +
                     chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


def main():
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    if assets.does_asset_exist(f"{PACKAGE}/M_DestructionPuff"):
        raise RuntimeError("The destruction puff material already exists.")

    image = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())) / "T_DestructionPuff.png"
    image.parent.mkdir(parents=True, exist_ok=True)
    write_puff_texture(image)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(image))
    task.set_editor_property("destination_path", PACKAGE)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    tools.import_asset_tasks([task])
    texture = assets.load_asset(f"{PACKAGE}/T_DestructionPuff")
    if not texture:
        raise RuntimeError("Unable to import the destruction puff texture.")
    texture.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
    texture.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    assets.save_loaded_asset(texture)

    material = tools.create_asset("M_DestructionPuff", PACKAGE, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
    material.set_editor_property("used_with_instanced_static_meshes", True)
    edits = unreal.MaterialEditingLibrary

    def node(kind, x, y):
        return edits.create_material_expression(material, kind, x, y)

    alpha = node(unreal.MaterialExpressionTextureSample, -640, -100)
    alpha.set_editor_property("texture", texture)
    per_instance = node(unreal.MaterialExpressionPerInstanceCustomData, -850, 200)
    per_instance.set_editor_property("const_default_value", 1.0)
    interpolator = node(unreal.MaterialExpressionVertexInterpolator, -620, 200)
    opacity = node(unreal.MaterialExpressionMultiply, -360, -80)
    depth = node(unreal.MaterialExpressionDepthFade, -120, -80)
    depth.set_editor_property("fade_distance_default", 45.0)
    tint = node(unreal.MaterialExpressionVectorParameter, -380, -360)
    tint.set_editor_property("parameter_name", "Tint")
    tint.set_editor_property("default_value", unreal.LinearColor(0.47, 0.37, 0.28, 1.0))

    if not all((
        edits.connect_material_expressions(per_instance, "", interpolator, ""),
        edits.connect_material_expressions(alpha, "A", opacity, "A"),
        edits.connect_material_expressions(interpolator, "", opacity, "B"),
        edits.connect_material_expressions(opacity, "", depth, "Opacity"),
        edits.connect_material_property(depth, "", unreal.MaterialProperty.MP_OPACITY),
        edits.connect_material_property(tint, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR),
    )):
        raise RuntimeError("Unable to connect all destruction puff expressions.")

    edits.recompile_material(material)
    if not assets.save_loaded_asset(material):
        raise RuntimeError("Unable to save the destruction puff material.")
    unreal.log(f"Created destruction FX in {PACKAGE}")


main()
