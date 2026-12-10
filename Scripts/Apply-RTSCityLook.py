"""Author the city materials and dress the existing maps in Unreal Editor."""

import os
from pathlib import Path

import unreal


ART = "/Game/Art/CityPrototype"
TEXTURES = f"{ART}/SurfaceTextures"
MAPS = ("/Game/Maps/RTS_City", "/Game/Maps/RTS_District")
EDITS = unreal.MaterialEditingLibrary
ASSETS = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
MATERIAL_REVISION = "1"


def save(asset):
    if not ASSETS.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError(f"Unable to save {asset.get_path_name()}")


def current_material(name, revision=MATERIAL_REVISION):
    path = f"{ART}/M_{name}"
    if ASSETS.does_asset_exist(path):
        material = unreal.load_asset(path)
        if ASSETS.get_metadata_tag(material, "RTSCityLookRevision") == revision:
            return material
    return None


def import_texture(sources, stem, name, kind):
    if ASSETS.does_asset_exist(f"{TEXTURES}/{name}"):
        return unreal.load_asset(f"{TEXTURES}/{name}")
    files = sorted(sources.glob(f"{stem}.*"))
    if len(files) != 1:
        raise RuntimeError(f"Expected one input for {stem} in {sources}")
    task = unreal.AssetImportTask()
    task.filename = str(files[0])
    task.destination_path = TEXTURES
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    asset = unreal.load_asset(f"{TEXTURES}/{name}")
    if not asset:
        raise RuntimeError(f"Import failed for {stem}")
    if kind == "Normal":
        asset.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        asset.set_editor_property("srgb", False)
    if kind == "ARM":
        asset.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        asset.set_editor_property("srgb", False)
    save(asset)
    return asset


class Graph:
    def __init__(self, name, instanced=False, masked=False):
        path = f"{ART}/M_{name}"
        self.material = unreal.load_asset(path) if ASSETS.does_asset_exist(path) else (
            unreal.AssetToolsHelpers.get_asset_tools().create_asset(
                f"M_{name}", ART, unreal.Material, unreal.MaterialFactoryNew())
        )
        if not self.material:
            raise RuntimeError(f"Unable to open {path}")
        self.material.set_editor_property("used_with_instanced_static_meshes", instanced)
        self.material.set_editor_property("blend_mode",
            unreal.BlendMode.BLEND_MASKED if masked else unreal.BlendMode.BLEND_OPAQUE)

    def node(self, kind, x, y):
        return EDITS.create_material_expression(self.material, getattr(unreal, f"MaterialExpression{kind}"), x, y)

    def wire(self, source, target, slot, output=""):
        slots = EDITS.get_material_expression_input_names(target)
        input_name = slots[0] if len(slots) == 1 and slot not in slots else slot
        if not EDITS.connect_material_expressions(source, output, target, input_name):
            outputs = EDITS.get_material_expression_output_names(source)
            if output or not outputs or not EDITS.connect_material_expressions(source, outputs[0], target, input_name):
                raise RuntimeError(f"Unable to connect {source.get_class().get_name()} {outputs} to {slot} {slots}")

    def property(self, source, name, output=""):
        if not EDITS.connect_material_property(source, output, getattr(unreal.MaterialProperty, f"MP_{name}")):
            raise RuntimeError(f"Unable to connect {name}")

    def scalar(self, value, x, y):
        expression = self.node("Constant", x, y)
        expression.set_editor_property("r", value)
        return expression

    def vector(self, rgb, x, y):
        expression = self.node("Constant3Vector", x, y)
        expression.set_editor_property("constant", unreal.LinearColor(*rgb, 1.0))
        return expression

    def custom(self, label, code, output, inputs, x, y):
        expression = self.node("Custom", x, y)
        expression.set_editor_property("description", label)
        expression.set_editor_property("code", code)
        expression.set_editor_property("output_type", getattr(unreal.CustomMaterialOutputType, f"CMOT_FLOAT{output}"))
        parameters = []
        for name, _ in inputs:
            parameter = unreal.CustomInput()
            parameter.set_editor_property("input_name", name)
            parameters.append(parameter)
        expression.set_editor_property("inputs", parameters)
        for name, source in inputs:
            self.wire(source, expression, name)
        return expression

    def world_uv(self, centimeters, x, y):
        position = self.node("WorldPosition", x - 440, y)
        xy = self.node("ComponentMask", x - 220, y)
        for channel in ("r", "g", "b", "a"):
            xy.set_editor_property(channel, channel in ("r", "g"))
        self.wire(position, xy, "Input")
        scale = self.node("Multiply", x, y)
        scale.set_editor_property("const_b", 1.0 / centimeters)
        self.wire(xy, scale, "A")
        return scale

    def sample(self, texture, kind, uv, x, y):
        sample = self.node("TextureSample", x, y)
        sample.set_editor_property("texture", texture)
        sample.set_editor_property("sampler_type",
            getattr(unreal.MaterialSamplerType, f"SAMPLERTYPE_{kind}"))
        self.wire(uv, sample, "UVs")
        return sample

    def finish(self, revision=MATERIAL_REVISION):
        EDITS.recompile_material(self.material)
        ASSETS.set_metadata_tag(self.material, "RTSCityLookRevision", revision)
        save(self.material)
        unreal.log(f"RTS_CITY_LOOK Material ready: {self.material.get_path_name()}")
        return self.material


MACRO_VARIATION = """
float2 cell = floor(UV * 0.36);
float2 f = frac(UV * 0.36);
f = f * f * (3.0 - 2.0 * f);
float2 d = float2(127.1, 311.7);
float4 seed = float4(dot(cell, d), dot(cell + float2(1,0), d),
                    dot(cell + float2(0,1), d), dot(cell + 1, d));
float4 weights = frac(sin(seed) * 43758.5453);
float field = lerp(lerp(weights.x, weights.y, f.x), lerp(weights.z, weights.w, f.x), f.y);
return lerp(0.74, 1.20, field);
"""

BRICK_ATLAS = """
float index = floor(min(Random, 0.999) * 10.0);
float row = floor(index / 5.0);
float column = index - row * 5.0;
float2 origin = float2(0.045 + 0.166 * column + 0.081 * row, 0.009 + 0.050 * row);
return origin + saturate(UV) * float2(0.145, 0.032);
"""

STONE_ATLAS = """
float2 start = float2(0.26, 0.44) + float2(floor(Random * 3.99) * 0.115, floor(Random * 1.99) * 0.065);
return start + saturate(UV) * float2(0.20, 0.065);
"""


def surface(name, textures, tile=None, saturation=1.0, tint=(1, 1, 1), normal=1.0, atlas=None, instanced=False):
    if existing := current_material(name):
        return existing
    graph = Graph(name, instanced)
    raw_uv = graph.world_uv(tile, -860, -280) if tile else graph.node("TextureCoordinate", -860, -280)
    variation = graph.scalar(1.0, -350, 370)
    uv = raw_uv
    if atlas:
        random = graph.node("PerInstanceRandom", -860, -100)
        uv = graph.custom("Photographed face per masonry block", atlas, 2,
            [("UV", raw_uv), ("Random", random)], -580, -280)
        variation = graph.custom("Block-to-block tone", "return 0.88 + Random * 0.24;", 1,
            [("Random", random)], -350, 370)
    elif tile:
        variation = graph.custom("Uneven weathering at street scale", MACRO_VARIATION, 1,
            [("UV", raw_uv)], -580, 370)

    color_map = graph.sample(textures["Color"], "COLOR", uv, -330, -340)
    color = graph.custom("Albedo", f"""
float lightness = dot(Color, float3(0.2126, 0.7152, 0.0722));
return saturate(lerp(lightness.xxx, Color, {saturation}) * Tint * Variation);
""", 3, [("Color", color_map), ("Tint", graph.vector(tint, -340, 210)), ("Variation", variation)], 20, -330)
    graph.property(color, "BASE_COLOR")

    normal_map = graph.sample(textures["Normal"], "NORMAL", uv, -330, -110)
    normal_out = graph.custom("Surface relief", f"return normalize(float3(N.xy * {normal}, max(N.z, 0.1)));",
        3, [("N", normal_map)], 20, -90)
    graph.property(normal_out, "NORMAL")
    arm = graph.sample(textures["ARM"], "MASKS", uv, -330, 100)
    graph.property(arm, "AMBIENT_OCCLUSION", "R")
    graph.property(arm, "ROUGHNESS", "G")
    return graph.finish()


def solid(name, rgb, roughness, metallic=0.0, instanced=False):
    if existing := current_material(name):
        return existing
    graph = Graph(name, instanced)
    graph.property(graph.vector(rgb, -280, -100), "BASE_COLOR")
    graph.property(graph.scalar(roughness, -280, 20), "ROUGHNESS")
    graph.property(graph.scalar(metallic, -280, 140), "METALLIC")
    return graph.finish()


def road_paint(asphalt):
    if existing := current_material("RoadPaint"):
        return existing
    graph = Graph("RoadPaint", masked=True)
    uv = graph.world_uv(64.0, -670, 0)
    grain = graph.sample(asphalt["ARM"], "MASKS", uv, -460, -80)
    coverage = graph.custom("Missing paint in fine chips", """
float2 cell = floor(UV * 83.0);
float grain = frac(sin(dot(cell, float2(34.15, 97.27))) * 43758.27);
return saturate(0.14 + 0.56 * grain + 0.43 * TextureChannels.g);
""", 1, [("UV", uv), ("TextureChannels", grain)], -140, -80)
    graph.material.set_editor_property("opacity_mask_clip_value", 0.40)
    graph.property(coverage, "OPACITY_MASK")
    graph.property(graph.vector((0.52, 0.51, 0.44), -150, 140), "BASE_COLOR")
    graph.property(graph.scalar(0.91, -150, 220), "ROUGHNESS")
    return graph.finish()


def author_materials(sources):
    inputs = {
        "Asphalt": "road_damaged",
        "Brick": "red_brick",
        "Sandstone": "old_sandstone_02",
        "Concrete": "concrete_floor_01",
        "Pavers": "square_concrete_pavers",
        "Roof": "worn_asphalt",
    }
    textures = {
        name: {kind: import_texture(sources, f"{slug}_{kind}", f"T_{name}_{kind}", kind)
               for kind in ("Color", "Normal", "ARM")}
        for name, slug in inputs.items()
    }
    materials = {
        "Asphalt": surface("Asphalt", textures["Asphalt"], tile=221, saturation=0.22, tint=(1.03, 1.11, 1.20), normal=0.55),
        "Brick": surface("Brick", textures["Brick"], atlas=BRICK_ATLAS, saturation=0.72, normal=0.7, instanced=True),
        "Sandstone": surface("Sandstone", textures["Sandstone"], atlas=STONE_ATLAS, saturation=0.48,
                             tint=(1.16, 1.12, 1.04), normal=0.68, instanced=True),
        "Concrete": surface("Concrete", textures["Concrete"], saturation=0.28, normal=0.85, instanced=True),
        "StreetConcrete": surface("StreetConcrete", textures["Concrete"], tile=210, saturation=0.16,
                                  tint=(0.79, 0.83, 0.89), normal=0.66),
        "Backlot": surface("Backlot", textures["Concrete"], tile=290, saturation=0.28,
                           tint=(0.49, 0.52, 0.50), normal=0.42),
        "Pavers": surface("Pavers", textures["Pavers"], tile=180, saturation=0.23,
                          tint=(0.92, 0.99, 1.05), normal=0.74),
        "Roof": surface("Roof", textures["Roof"], saturation=0.12, tint=(0.95, 1.02, 1.11), normal=0.68),
        "RoadPaint": road_paint(textures["Asphalt"]),
        "Glass": solid("Glass", (0.025, 0.034, 0.044), 0.21, 0.22),
        "CastIron": solid("CastIron", (0.09, 0.083, 0.072), 0.66, 0.74),
        "Galvanized": solid("Galvanized", (0.26, 0.29, 0.31), 0.45, 0.80),
    }
    return materials, import_texture(sources, "T_CityDaylight", "T_CityDaylight", "HDR")


def dress_map(path, materials, sky_texture):
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if not levels.load_level(path):
        raise RuntimeError(f"Unable to load {path}")
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    contents = actors.get_all_level_actors()
    existing = {actor.get_actor_label(): actor for actor in contents if "RTSCityLook" in
                [str(tag) for tag in actor.tags]}
    cube = unreal.load_asset("/Engine/BasicShapes/Cube")
    cylinder = unreal.load_asset("/Engine/BasicShapes/Cylinder")
    district = path.endswith("District")

    def actor(label, kind, center):
        current = existing.get(label)
        if not current:
            current = actors.spawn_actor_from_class(kind, unreal.Vector(*center))
            current.set_actor_label(label)
            current.set_folder_path("Miasto/Detale otoczenia")
            current.set_editor_property("tags", ["RTSCityLook"])
        return current

    def mesh(label, center, size, material, shape=cube, shadow=True):
        current = actor(label, unreal.StaticMeshActor, center)
        component = current.static_mesh_component
        component.set_static_mesh(shape)
        component.set_material(0, materials[material])
        component.set_collision_profile_name("NoCollision")
        component.set_editor_property("can_ever_affect_navigation", False)
        component.set_editor_property("cast_shadow", shadow)
        current.set_actor_location(unreal.Vector(*center), False, True)
        current.set_actor_scale3d(unreal.Vector(*(value / 100 for value in size)))
        return current

    direct = [item for item in contents if isinstance(item, unreal.DirectionalLight)]
    if len(direct) != 1:
        raise RuntimeError(f"Expected the existing sun in {path}")
    sun = direct[0]
    sun.set_actor_rotation(unreal.Rotator(pitch=-44.0, yaw=-137.0), True)
    sun.light_component.set_editor_property("intensity", 5.2)
    sun.light_component.set_editor_property("light_source_angle", 3.2)
    sun.light_component.set_editor_property("use_temperature", True)
    sun.light_component.set_editor_property("temperature", 5600.0)
    sun.light_component.set_editor_property("contact_shadow_length", 0.018)
    ambient = actor("Światło nieba HDR", unreal.SkyLight, (0, 0, 200))
    ambient_component = ambient.get_component_by_class(unreal.SkyLightComponent)
    ambient_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    ambient_component.set_editor_property("source_type", unreal.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP)
    ambient_component.set_editor_property("cubemap", sky_texture)
    ambient_component.set_editor_property("intensity", 0.68)
    ambient_component.set_editor_property("lower_hemisphere_is_black", True)
    ambient_component.set_editor_property("lower_hemisphere_color", unreal.LinearColor(0.055, 0.060, 0.074, 1))

    volume = actor("Ekspozycja dzielnicy", unreal.PostProcessVolume, (0, 0, 0))
    volume.set_editor_property("unbound", True)
    settings = volume.get_editor_property("settings")
    for prop, value in {
        "auto_exposure_min_brightness": -1.0,
        "auto_exposure_max_brightness": 1.0,
        "auto_exposure_bias": 0.15,
        "bloom_intensity": 0.22,
        "vignette_intensity": 0.12,
    }.items():
        settings.set_editor_property(f"override_{prop}", True)
        settings.set_editor_property(prop, value)
    volume.set_editor_property("settings", settings)

    assigned = dict.fromkeys(("sidewalk", "paint", "ground", "vent"), 0)
    for item in contents:
        if not isinstance(item, unreal.StaticMeshActor):
            continue
        label = item.get_actor_label()
        component = item.static_mesh_component
        old = component.get_material(0)
        if label.startswith("Chodnik"):
            component.set_material(0, materials["Pavers"])
            assigned["sidewalk"] += 1
        elif old and old.get_name() in ("M_Paint", "M_RoadPaint"):
            component.set_material(0, materials["RoadPaint"])
            assigned["paint"] += 1
        elif label in ("Podłoże", "Płyta dzielnicy"):
            component.set_material(0, materials["StreetConcrete"])
            assigned["ground"] += 1
        elif label.startswith("Nadbudówka"):
            component.set_material(0, materials["Galvanized"])
            assigned["vent"] += 1
    if not all(assigned.values()):
        raise RuntimeError(f"Some city surfaces could not be located in {path}: {assigned}")

    street_width = 6200 if district else 3200
    curb_y = 376 if district else 313
    mesh("Tło pod dzielnicą", (0, 0, -45), (29000, 29000, 86), "Backlot", shadow=False)
    road_width = 745 if district else 620
    for end in (-1, 1):
        x = end * (street_width * 0.5 + 5400)
        mesh(f"Przedłużenie jezdni {end}", (x, 0, -0.5), (10800, road_width, 1), "Asphalt", shadow=False)
    for side in (-1, 1):
        mesh(f"Krawężnik {side}", (0, side * curb_y, 6), (street_width, 13, 14), "StreetConcrete")
        lamp_x = (-2310, -1120, 10, 1180, 2350) if district else (-810, 160, 1110)
        for index, anchor in enumerate(lamp_x):
            x = anchor + (125 if side > 0 else -125)
            y = side * (curb_y + 42)
            name = f"Latarnia {side} {index}"
            mesh(f"{name} podstawa", (x, y, 22), (26, 26, 20), "CastIron", cylinder)
            mesh(f"{name} słup", (x, y, 201), (13, 13, 358), "Galvanized", cylinder)
            mesh(f"{name} ramię", (x, y - side * 31, 362), (9, 70, 9), "Galvanized")
            mesh(f"{name} oprawa", (x, y - side * 73, 361), (24, 43, 13), "CastIron")

    covers = ((-1270, -160), (-440, 126), (730, -143), (1770, 120)) if district else ((-755, -131), (635, 108))
    for index, (x, y) in enumerate(covers):
        mesh(f"Studzienka {index} kołnierz", (x, y, 2.45), (83, 83, 0.8), "StreetConcrete", cylinder)
        mesh(f"Studzienka {index} pokrywa", (x, y, 3.02), (66, 66, 0.65), "CastIron", cylinder)
        for strip in (-18, 0, 18):
            mesh(f"Studzienka {index} żebro {strip}", (x, y + strip, 3.6), (48, 2.5, 0.65), "Galvanized")

    if not levels.save_current_level():
        raise RuntimeError(f"Unable to save {path}")
    unreal.log(f"RTS_CITY_LOOK Map ready: {path} {assigned}")


def main():
    source_folder = Path(os.environ["RTS_CITY_LOOK_SOURCES"])
    materials, sky = author_materials(source_folder)
    for path in MAPS:
        dress_map(path, materials, sky)


if __name__ == "__main__":
    main()
