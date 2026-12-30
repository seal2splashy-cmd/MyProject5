"""
build_bodycam_fx_ue58.py - run INSIDE the Unreal Editor (Tools > Execute Python Script...).

Makes the two assets the bodycam look uses (C++ skips them silently if they're missing):
  1. /Game/Generated/PostProcess/M_BodycamLens  - post-process material: fisheye-style
     barrel distortion + the footage glitches, all driven by UBodycamLensComponent:
       Distortion  barrel bulge
       Fringe      how far red and blue come apart towards the edge
       Soft        how soft the edge goes
       Corners     the mount hiding the corners (0..1)
       BlowOut     the sensor giving up on anything bright (0..1)
       Hand, HandX, HandY   fingers over the glass, far too close to be sharp
       Skew        rolling shutter: rows are read top to bottom, so a fast pan shears the picture
       Squash      rolling shutter on a fast tilt: the picture stretches / squashes vertically
       Blocks      fraction of compression macroblocks that fetch from the wrong place (0..1)
       Tear, TearY a band of rows slipping sideways, and where it is (0..1 down the screen)
       Seed        changes which blocks break
  2. /Game/Generated/Audio/SW_Torch_Click       - torch switch click (Assets/Audio/SW_Torch_Click.wav)

Safe to re-run: it replaces what it made before and touches nothing else (no maps, no
other assets). Tools/ue_setup_project.py also runs this at the end.
"""

import os
import unreal

PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
PP_DST = "/Game/Generated/PostProcess"
AUDIO_DST = "/Game/Generated/Audio"
LENS_NAME = "M_BodycamLens"
CLICK_WAV = os.path.join(PROJECT_DIR, "Assets", "Audio", "SW_Torch_Click.wav")

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary

# The glass. Output pixel at viewport UV -> where to sample the rendered frame, sixteen times along the spread of colours.
# r2 is normalised so the screen corners are 1; the zoom keeps the corners in place, so nothing outside the frame is sampled.
# The middle is magnified by (1+K). Everything that's wrong with cheap glass grows with the fourth power of the way out:
# red and blue land in different places, and it goes soft. The mount hides the corners, and its edge lets red by last.
# UBodycamLensComponent::DistortScreenPoint undoes the same sum for the HUD: change both.
LENS_HLSL = """
float2 c = UV - 0.5;
float aspect = Size.x / max(Size.y, 1.0);
float2 a = c * float2(aspect, 1.0);
float r2 = dot(a, a) / (0.25 * (aspect * aspect + 1.0));
float k = max(K, 0.0);
float2 s = c * (1.0 + k * r2) / (1.0 + k);
s.x += Skew * (UV.y - 0.5);
s.y *= 1.0 + Squash;
float2 blk = floor(UV * float2(32.0, 18.0));
float h = frac(sin(dot(blk + floor(Seed * 7.0), float2(12.9898, 78.233))) * 43758.5453);
if (h < Blocks) { s += (float2(frac(h * 91.7), frac(h * 37.3)) - 0.5) * 0.12; }
float band = 1.0 - smoothstep(0.0, 0.015, abs(UV.y - TearY));
s.x += band * Tear;

float edge = r2 * r2;
float turn = 6.2832 * frac(52.9829 * frac(dot(floor(UV * Size.xy), float2(0.06711, 0.00584))));
float3 col = 0;
float3 sum = 0;
for (int i = 0; i < 16; ++i)
{
    float t = (i + 0.5) / 8.0 - 1.0;
    float3 w = saturate(1.0 - abs(t - float3(0.6, 0.0, -0.6)) * 1.6);
    float ang = i * 2.39996 + turn;
    float2 soft = float2(cos(ang) / aspect, sin(ang)) * sqrt((i + 0.5) / 16.0) * Soft * edge;
    float2 at = saturate(s * (1.0 + Fringe * t * r2) / (1.0 + Fringe) + soft + 0.5);
    col += w * SceneTextureLookup(ViewportUVToSceneTextureUV(at, 14), 14, true).rgb;
    sum += w;
}
col /= sum;

float lum = dot(col, float3(0.299, 0.587, 0.114));
float over = saturate((lum - 0.58) / 0.36);
col = lerp(col, float3(1.0, 1.0, 0.985), over * over * BlowOut);

float2 q = abs(a) - float2(0.5 * aspect, 0.5) * 1.07 + 0.39;
float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - 0.39;
float3 open = 1.0 - smoothstep(-0.030, 0.012, d + float3(-0.008, 0.001, 0.008));
col *= lerp(float3(1.0, 1.0, 1.0), open, Corners);

if (Hand > 0.001)
{
    float2 m = float2((HandX - 0.5) * aspect, HandY - 0.5);
    float2 v = a - m;
    float2 arm = float2(-0.28, 1.1);
    float dh = length(v - arm * saturate(dot(v, arm) / dot(arm, arm))) - 0.23;
    for (int f = 0; f < 4; ++f)
    {
        float2 b0 = float2(-0.16 + 0.105 * f, -0.10);
        float2 fl = float2(-0.05 + 0.045 * f, (f == 0 || f == 3) ? -0.25 : -0.34);
        float2 u = v - b0;
        float df = length(u - fl * saturate(dot(u, fl) / dot(fl, fl))) - 0.058;
        float mixing = saturate(0.5 + 0.5 * (dh - df) / 0.07);
        dh = lerp(dh, df, mixing) - 0.07 * mixing * (1.0 - mixing);
    }
    float cover = (1.0 - smoothstep(-0.09, 0.10, dh)) * saturate(Hand * 3.0);
    float3 skin = float3(0.055, 0.038, 0.032) + 0.10 * lum * float3(1.0, 0.55, 0.4) * smoothstep(-0.12, 0.05, dh);
    col = lerp(col, skin, cover);
}
return col + Src.rgb * 0.0;
"""


def log(msg):
    unreal.log("[Bodycam FX] " + msg)


def warn(msg):
    unreal.log_warning("[Bodycam FX] " + msg)


def try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as e:  # property names drift between engine versions
        warn("couldn't set %s: %s" % (prop, e))
        return False


def build_lens_material():
    path = PP_DST + "/" + LENS_NAME
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    if not eal.does_directory_exist(PP_DST):
        eal.make_directory(PP_DST)

    mat = asset_tools.create_asset(LENS_NAME, PP_DST, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    # Default blendable location (after tonemapping) is what we want: warp the finished image.

    screen = mel.create_material_expression(mat, unreal.MaterialExpressionScreenPosition, -900, 0)
    size = mel.create_material_expression(mat, unreal.MaterialExpressionViewSize, -900, 160)
    # the picture itself: the code reads it by hand, but it has to be plugged in for the engine to hand it over
    scene = mel.create_material_expression(mat, unreal.MaterialExpressionSceneTexture, -900, 260)
    scene.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
    try_set(scene, "filtered", True)

    # what it does with everything at rest (UBodycamLensComponent sets them all every frame)
    params = (("K", "Distortion", 0.34), ("Fringe", "Fringe", 0.02), ("Soft", "Soft", 0.0075), ("Corners", "Corners", 1.0),
              ("BlowOut", "BlowOut", 0.55), ("Hand", "Hand", 0.0), ("HandX", "HandX", 0.4), ("HandY", "HandY", 1.5),
              ("Skew", "Skew", 0.0), ("Squash", "Squash", 0.0), ("Blocks", "Blocks", 0.0), ("Seed", "Seed", 0.0),
              ("Tear", "Tear", 0.0), ("TearY", "TearY", 0.5))
    custom = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -350, 100)
    custom.set_editor_property("description", "BodycamGlass")
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    custom.set_editor_property("code", LENS_HLSL.strip())
    inputs = []
    for name in ["UV", "Size", "Src"] + [p[0] for p in params]:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        inputs.append(ci)
    custom.set_editor_property("inputs", inputs)

    ok = True
    ok &= mel.connect_material_expressions(screen, "ViewportUV", custom, "UV")
    ok &= mel.connect_material_expressions(size, "", custom, "Size")
    ok &= mel.connect_material_expressions(scene, "Color", custom, "Src")
    for i, (pin, name, default) in enumerate(params):
        p = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, 480 + i * 100)
        p.set_editor_property("parameter_name", name)
        p.set_editor_property("default_value", default)
        ok &= mel.connect_material_expressions(p, "", custom, pin)
    ok &= mel.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    if not ok:
        warn("some material pins didn't connect - open %s and check the graph" % path)

    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    log("built " + path)


def import_click():
    if not os.path.isfile(CLICK_WAV):
        warn("missing %s - run: python Tools/generate_assets.py" % CLICK_WAV)
        return
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", CLICK_WAV)
    task.set_editor_property("destination_path", AUDIO_DST)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    asset_tools.import_asset_tasks([task])
    log("imported " + AUDIO_DST + "/SW_Torch_Click")


def main():
    build_lens_material()
    import_click()
    log("done - press Play. F toggles the torch; tune it all on the pawn's BodycamLens / Torch components.")


main()
