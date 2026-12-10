"""Create roof coverings and mark the old placeholder vents in the RTS maps."""

import runpy
from pathlib import Path

import unreal


LOOK = runpy.run_path(str(Path(__file__).with_name("Apply-RTSCityLook.py")))
ART = LOOK["ART"]
ROOF_REVISION = "Roof-2"

FELT = """
float roll = floor(P.y / 96.0);
float overlap = 1.0 - smoothstep(0.7, 2.4, frac(P.y / 96.0) * 96.0);
float endLap = 1.0 - smoothstep(1.0, 3.0, frac((P.x + roll * 91.0) / 416.0) * 416.0);
float repaired = step(0.975, sin(P.x * 0.031 + roll * 7.0) * cos(P.y * 0.060));
float tone = 0.73 + 0.16 * sin(roll * 13.1) + 0.13 * sin(P.x * 0.008 + P.y * 0.012);
return float3(0.060, 0.064, 0.063) * tone * (0.65 + Grain * 0.85) *
    (1.0 - 0.31 * max(overlap, endLap) - 0.22 * repaired);
"""

MEMBRANE = """
float roll = floor(P.y / 154.0);
float seam = 1.0 - smoothstep(0.8, 2.7, frac(P.y / 154.0) * 154.0);
float endLap = 1.0 - smoothstep(0.8, 2.7, frac((P.x + roll * 101.0) / 590.0) * 590.0);
float edge = smoothstep(0.23, 0.93, sin(P.x * 0.025 + cos(P.y * 0.012)) * sin(P.y * 0.019));
float tone = 0.94 + 0.038 * sin(roll * 13.1) - 0.30 * edge + (Grain - 0.35) * 0.12;
return float3(0.255, 0.278, 0.275) * tone * (1.0 - 0.39 * max(seam, endLap));
"""

METAL = """
float rib = abs(frac(P.x / 34.0) - 0.5) * 34.0;
float band = smoothstep(2.6, 4.9, rib);
float panel = floor(P.x / 102.0);
float lap = 1.0 - smoothstep(0.9, 2.2, frac(P.x / 102.0) * 102.0);
float screw = 1.0 - smoothstep(1.2, 2.4, length(float2(rib, (frac(P.y / 100.0) - 0.5) * 100.0)));
float tone = 0.95 + 0.08 * sin(panel * 13.1) + (Grain - 0.35) * 0.11;
return float3(0.102, 0.159, 0.200) * tone * (1.16 - 0.41 * band - 0.30 * lap - 0.21 * screw);
"""


def roof_material(name, code, roughness, metallic=0.0):
    if LOOK["current_material"](name, ROOF_REVISION):
        return
    graph = LOOK["Graph"](name)
    LOOK["EDITS"].delete_all_material_expressions(graph.material)
    uv = graph.node("TextureCoordinate", -1000, -250)
    coordinates = [("UV", uv)]
    for index, name in enumerate(("OriginX", "OriginY", "Width", "Depth")):
        parameter = graph.node("ScalarParameter", -1000, 40 + 95 * index)
        parameter.set_editor_property("parameter_name", name)
        parameter.set_editor_property("default_value", 100.0 if index >= 2 else 0.0)
        parameter.set_editor_property("use_custom_primitive_data", True)
        parameter.set_editor_property("primitive_data_index", index)
        coordinates.append((name, parameter))
    position = graph.custom("Position on original roof covering in cm", """
return UV * float2(Width, Depth) + float2(OriginX, OriginY);
""", 2, coordinates, -720, -140)
    tiled = graph.custom("Surface texture scale", "return P / 340.0;", 2, [("P", position)], -495, -360)
    color = graph.sample(unreal.load_asset(f"{ART}/SurfaceTextures/T_Roof_Color"), "COLOR", tiled, -280, -365)
    grain = graph.custom("Mineral grain", "return dot(C, float3(0.213, 0.715, 0.072));", 1, [("C", color)], -80, -330)
    pattern = graph.custom("Roof covering and weathering", code, 3, [("P", position), ("Grain", grain)], 110, -230)
    graph.property(pattern, "BASE_COLOR")
    graph.property(graph.scalar(roughness, 100, 50), "ROUGHNESS")
    graph.property(graph.scalar(metallic, 100, 170), "METALLIC")
    if metallic:
        normal = graph.custom("Raised longitudinal ribs", """
float x = (frac(P.x / 34.0) - 0.5) * 34.0;
float slope = (smoothstep(1.4, 3.0, abs(x)) - smoothstep(4.0, 6.0, abs(x))) * sign(x);
return normalize(float3(slope * 0.70, 0.0, 1.0));
""", 3, [("P", position)], 100, 275)
    else:
        normal = graph.sample(unreal.load_asset(f"{ART}/SurfaceTextures/T_Roof_Normal"), "NORMAL", tiled, -280, 180)
        normal = graph.custom("Small-scale relief", "return normalize(float3(N.xy * 0.36, max(N.z, 0.1)));",
                              3, [("N", normal)], 0, 275)
    graph.property(normal, "NORMAL")
    graph.finish(ROOF_REVISION)


def mark_placeholders(path):
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if not levels.load_level(path):
        raise RuntimeError(f"Unable to load {path}")
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    count = 0
    for actor in actors.get_all_level_actors():
        parent = actor.get_attach_parent_actor()
        if parent and parent.actor_has_tag("RTSMasonryRoof") and actor.get_actor_label() == "Nadbudówka":
            if not actor.actor_has_tag("RTSLegacyRoofPlaceholder"):
                actor.tags = [*actor.tags, "RTSLegacyRoofPlaceholder"]
            count += 1
    if not count or not levels.save_current_level():
        raise RuntimeError(f"Unable to mark roof placeholders on {path}")
    unreal.log(f"RTS_ROOFS {path}: {count} roof placeholders marked")


def concrete_edge():
    if LOOK["current_material"]("RoofConcreteEdge", ROOF_REVISION):
        return
    graph = LOOK["Graph"]("RoofConcreteEdge")
    LOOK["EDITS"].delete_all_material_expressions(graph.material)
    uv = graph.node("TextureCoordinate", -610, -120)
    uv.set_editor_property("coordinate_index", 1)
    albedo = graph.sample(unreal.load_asset(f"{ART}/SurfaceTextures/T_Concrete_Color"), "COLOR", uv, -420, -160)
    finish = graph.custom("Concrete core, insulation, and dark cap", """
float edge = smoothstep(0.73, 0.79, UV.y) - smoothstep(0.92, 0.96, UV.y);
float cap = smoothstep(0.93, 0.97, UV.y);
float grain = dot(Color, float3(0.213, 0.715, 0.072));
float3 concrete = float3(0.36, 0.35, 0.32) * (0.78 + 0.66 * grain);
return lerp(lerp(concrete, float3(0.45, 0.36, 0.22), edge), float3(0.08, 0.085, 0.082), cap);
""", 3, [("UV", uv), ("Color", albedo)], -120, -100)
    graph.property(finish, "BASE_COLOR")
    graph.property(graph.scalar(0.88, -100, 150), "ROUGHNESS")
    graph.finish(ROOF_REVISION)


if __name__ == "__main__":
    roof_material("RoofFelt", FELT, 0.91)
    roof_material("RoofMembrane", MEMBRANE, 0.76)
    roof_material("RoofRibbed", METAL, 0.49, metallic=0.52)
    concrete_edge()
    LOOK["solid"]("RoofSkylight", (0.19, 0.32, 0.38), roughness=0.28)
    for path in LOOK["MAPS"]:
        mark_placeholders(path)
