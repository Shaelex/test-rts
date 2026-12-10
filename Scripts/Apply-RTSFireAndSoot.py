"""Author the scorch decal, burning wood, and fire materials."""

import runpy
from pathlib import Path

import unreal


LOOK = runpy.run_path(str(Path(__file__).with_name("Apply-RTSCityLook.py")))
ART = LOOK["ART"]


def soot():
    revision = "Soot-2"
    if LOOK["current_material"]("BlastSoot", revision):
        return
    graph = LOOK["Graph"]("BlastSoot")
    LOOK["EDITS"].delete_all_material_expressions(graph.material)
    graph.material.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    # This enum value is also the Substrate grey-transmittance mode.
    graph.material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    uv = graph.node("TextureCoordinate", -610, -80)
    alpha = graph.custom("Uneven soot deposit", """
float2 P = UV * 2.0 - 1.0;
float R = length(P);
float Grain = 0.53 + 0.22 * sin(P.x * 47.0 + cos(P.y * 37.0)) * cos(P.y * 51.0)
                  + 0.19 * cos(P.x * 105.0 - P.y * 93.0);
float Edge = R + 0.07 * sin(P.x * 23.0 + P.y * 19.0) + 0.06 * cos(P.x * 15.0 - P.y * 16.0);
float Core = 1.0 - smoothstep(0.18, 0.74, Edge);
float Mist = (1.0 - smoothstep(0.30, 0.98, Edge)) * Grain;
return saturate(Core * (0.66 + 0.3 * Grain) + 0.16 * Mist);
""", 1, [("UV", uv)], -310, -50)
    slab = graph.node("SubstrateSlabBSDF", -300, -280)
    graph.wire(graph.vector((0.018, 0.014, 0.011), -590, -250), slab, "Diffuse Albedo")
    graph.wire(graph.scalar(0.98, -590, -160), slab, "Roughness")
    decal = graph.node("SubstrateConvertToDecal", 20, -110)
    graph.wire(slab, decal, "DecalMaterial")
    graph.wire(alpha, decal, "Coverage")
    graph.property(decal, "FRONT_MATERIAL")
    graph.finish(revision)


def burnt_wood():
    if LOOK["current_material"]("CharredWood"):
        return
    graph = LOOK["Graph"]("CharredWood")
    uv = graph.node("TextureCoordinate", -730, -80)
    wood = graph.sample(unreal.load_asset(f"{ART}/SurfaceTextures/T_InteriorWood_Color"), "COLOR", uv, -500, -160)
    char = graph.node("ScalarParameter", -500, 140)
    char.set_editor_property("parameter_name", "Char")
    color = graph.custom("Charred grain with ash flecks", """
float Rupture = 0.61 + 0.22 * sin(UV.y * 84.0 + 1.7 * sin(UV.x * 21.0)) + 0.16 * sin(UV.x * 15.0);
float Burn = smoothstep(0.02, 0.54, Char * 1.25 - Rupture * 0.67);
float Ash = 0.017 + 0.040 * saturate(Rupture * Rupture);
return lerp(Wood * 0.75, Ash * float3(1.05, 0.98, 0.86), Burn);
""", 3, [("UV", uv), ("Wood", wood), ("Char", char)], -140, -130)
    graph.property(color, "BASE_COLOR")
    graph.property(graph.scalar(0.88, -130, 170), "ROUGHNESS")
    graph.finish()


def flame():
    if LOOK["current_material"]("InteriorFlame"):
        return
    graph = LOOK["Graph"]("InteriorFlame", instanced=True)
    graph.material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    graph.material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    graph.material.set_editor_property("two_sided", True)
    uv = graph.node("TextureCoordinate", -840, -140)
    time = graph.node("Time", -840, 40)
    pulse = graph.node("PerInstanceCustomData", -820, 220)
    interpolator = graph.node("VertexInterpolator", -600, 220)
    graph.wire(pulse, interpolator, "Input")
    opacity = graph.custom("Flickering tapered tongues", """
float H = 1.0 - UV.y;
float X = UV.x * 2.0 - 1.0;
float Flicker = sin(H * 12.0 - T * 12.2 + Phase * 7.0) * H * 0.22;
float Width = max(0.03, (1.0 - H) * (0.50 + 0.32 * sin(H * 19.0 - T * 12.7 + Phase)));
float Main = 1.0 - smoothstep(Width * 0.35, Width, abs(X + Flicker));
float Side = 1.0 - smoothstep(0.015, max(0.03, Width * 0.58), abs(X - 0.34 + 0.20 * sin(T * 14.7 - H * 15.0)));
return max(Main, Side * 0.65 * (1.0 - smoothstep(0.43, 0.82, H))) *
    smoothstep(0.0, 0.14, H) * (1.0 - smoothstep(0.68, 0.99, H)) * 0.91;
""", 1, [("UV", uv), ("T", time), ("Phase", interpolator)], -285, -90)
    emission = graph.custom("Flame color gradient", """
return lerp(float3(4.0, 1.7, 0.36), float3(1.9, 0.23, 0.018), smoothstep(0.08, 0.78, 1.0 - UV.y));
""", 3, [("UV", uv)], -290, 100)
    graph.property(opacity, "OPACITY")
    graph.property(emission, "EMISSIVE_COLOR")
    graph.finish()


if __name__ == "__main__":
    soot()
    burnt_wood()
    flame()
