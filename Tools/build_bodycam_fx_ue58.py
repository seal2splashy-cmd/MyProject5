"""
build_bodycam_fx_ue58.py - run INSIDE the Unreal Editor (Tools > Execute Python Script...).

Makes the two assets the bodycam look uses (C++ skips them silently if they're missing):
  1. /Game/Generated/PostProcess/M_BodycamLens  - post-process material: fisheye-style
     barrel distortion + the footage glitches, all driven by UBodycamLensComponent:
       Distortion  barrel bulge
       Fringe      how far red and blue come apart towards the edge
       Soft        how soft the edge goes
       Corners     the flesh round the edge of the picture (0..1); Grow how far it has closed in, Beat his heart
       BlowOut     the sensor giving up on anything bright (0..1)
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
# red and blue land in different places, and it goes soft.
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

// What he sees it all through: the edge of the picture is alive. A lip of wet flesh all the way round, thickest in the corners,
// lit by whatever is in the picture just inside it (so it's black in the dark and flares when he fires). It swells with his
// heart (Beat) and closes in when he's hurt or frightened (Grow).
float2 q = abs(a) - float2(0.5 * aspect, 0.5) * 1.07 + 0.39;
float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - 0.39;
float angle = atan2(a.y, a.x);
float swell = 0.5 + 0.5 * sin(angle * 3.0 + 1.3) * cos(angle * 5.0 - 0.7);
float2 tu = float2(a.x * 0.7 + 0.31, a.y * 1.25 + 0.17);
tu = 1.0 - abs(1.0 - 2.0 * frac(tu * 0.5));                      // (folded over, so there's no seam)
float3 G3 = float3(0.3, 0.59, 0.11);
float2 su = float2(a.x * 0.33 + 0.11, a.y * 0.55 + 0.6);
float n1 = 0.0;
for (int g = 0; g < 8; ++g)
{
    float2 at1 = su + float2(cos(g * 2.39996), sin(g * 2.39996)) * sqrt(g * 0.125) * 0.022;
    n1 += 0.125 * dot(Texture2DSampleLevel(Flesh, FleshSampler, 1.0 - abs(1.0 - 2.0 * frac(at1 * 0.5)), 2.0).rgb, G3);
}
float3 meat = Texture2DSampleLevel(Flesh, FleshSampler, tu, 0.0).rgb;
float n2 = dot(Texture2DSampleLevel(Flesh, FleshSampler, tu, 2.0).rgb, G3);
float deep = d + 0.040 * swell + (n1 - 0.10) * 0.30 + (n2 - 0.12) * 0.05 + 0.040 + Grow + 0.006 * Beat;
float2 slope = float2(ddx(deep), ddy(deep)) * Size.y;
if (deep > -0.08 && Corners > 0.0)
{
    float m = smoothstep(-0.004, 0.010, deep) * Corners;
    float hh = saturate(deep / 0.085);
    float hx = dot(Texture2DSampleLevel(Flesh, FleshSampler, tu + float2(0.004, 0.0), 1.5).rgb - Texture2DSampleLevel(Flesh, FleshSampler, tu - float2(0.004, 0.0), 1.5).rgb, G3);
    float hy = dot(Texture2DSampleLevel(Flesh, FleshSampler, tu + float2(0.0, 0.004), 1.5).rgb - Texture2DSampleLevel(Flesh, FleshSampler, tu - float2(0.0, 0.004), 1.5).rgb, G3);
    float3 N = normalize(float3(-slope * (1.0 - hh) * 0.9 - float2(hx, hy) * 3.2, 0.62));
    float3 room = 0;
    for (int j = 0; j < 10; ++j)
    {
        float2 o = float2(cos(j * 2.39996) / aspect, sin(j * 2.39996)) * sqrt((j + 0.5) / 10.0) * 0.17;
        float3 there = SceneTextureLookup(ViewportUVToSceneTextureUV(saturate(0.5 + c * 0.62 + o), 14), 14, true).rgb;
        room += there * there;
    }
    room *= 0.1;
    room = dot(room, 0.2) + room * 0.4;
    float3 Ld = normalize(float3(-a, 0.42));
    float nl = saturate(dot(N, Ld) * 0.75 + 0.25);
    float sp = pow(saturate(dot(N, normalize(Ld + float3(0.0, 0.0, 1.0)))), 38.0);
    float dark = 1.0 - 0.78 * hh;
    float3 al = meat * float3(1.5, 0.93, 0.82) + float3(0.05, 0.006, 0.004);
    float3 wet = al * nl * room * 3.4 * dark + exp(-hh * 7.0) * float3(0.85, 0.10, 0.05) * room * 0.55 + sp * room * 1.7 * dark * (0.3 + n2 * 3.0) + al * 0.010 * dark;
    float3 lin = col * col * (1.0 - 0.65 * smoothstep(-0.075, 0.0, deep) * (1.0 - m));      // it shades what's behind it
    col = sqrt(max(lerp(lin, wet, m), 0.0));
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
              ("BlowOut", "BlowOut", 0.55), ("Skew", "Skew", 0.0), ("Squash", "Squash", 0.0), ("Blocks", "Blocks", 0.0), ("Seed", "Seed", 0.0),
              ("Tear", "Tear", 0.0), ("TearY", "TearY", 0.5), ("Grow", "Grow", 0.0), ("Beat", "Beat", 0.0))
    custom = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -350, 100)
    custom.set_editor_property("description", "BodycamGlass")
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    custom.set_editor_property("code", LENS_HLSL.strip())
    inputs = []
    for name in ["UV", "Size", "Src", "Flesh"] + [p[0] for p in params]:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        inputs.append(ci)
    custom.set_editor_property("inputs", inputs)

    ok = True
    ok &= mel.connect_material_expressions(screen, "ViewportUV", custom, "UV")
    ok &= mel.connect_material_expressions(size, "", custom, "Size")
    ok &= mel.connect_material_expressions(scene, "Color", custom, "Src")
    flesh = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObject, -900, 380)
    try_set(flesh, "texture", eal.load_asset("/Game/AnomalyHunter/UI/T_AH_UI_FleshWall") or eal.load_asset("/Engine/EngineResources/Black"))
    ok &= mel.connect_material_expressions(flesh, "", custom, "Flesh")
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


FLAME_HLSL = """
float2 p = float2(UV.x, (UV.y - 0.5) * 2.0);
float2 f0 = (UV - 0.5) * 2.0;
float r = length(f0) + 0.0001;
float n = 0.0, w = 0.5;
float2 q = Facing > 0.5 ? float2(f0.x / r * 2.2 + r * 1.2 + Seed * 1.7, f0.y / r * 2.2 - Seed) : float2(p.x * 3.2 - Seed * 1.3, p.y * 2.6 + Seed);
for (int i = 0; i < 4; ++i)
{
    float2 c = floor(q), f = frac(q);
    f = f * f * (3.0 - 2.0 * f);
    float4 h = frac(sin(float4(dot(c, float2(127.1, 311.7)), dot(c + float2(1, 0), float2(127.1, 311.7)), dot(c + float2(0, 1), float2(127.1, 311.7)), dot(c + 1.0, float2(127.1, 311.7)))) * 43758.5);
    n += w * lerp(lerp(h.x, h.y, f.x), lerp(h.z, h.w, f.x), f.y);
    q = q * 2.13 + 7.7; w *= 0.5;
}
float heat;
if (Facing > 0.5) heat = 1.15 - r * (1.0 + 3.0 * (1.0 - n));
else heat = ((0.62 * pow(p.x, 0.55) * pow(1.0 - p.x, 0.8) + 0.05) * (0.15 + 2.1 * n) - abs(p.y)) / 0.30 - p.x * 0.25;
heat = saturate(heat);
float3 col = float3(1.0, 0.30, 0.06) * heat + float3(1.0, 0.78, 0.42) * pow(heat, 3.0) * 2.6;
float2 e = saturate((0.5 - abs(UV - 0.5)) * 12.0);
return col * heat * Power * 34.0 * e.x * e.y;
"""


def build_flame_material():
    """the bit of the powder that burns outside the barrel (AGun::Flame)"""
    name, path = "M_AH_MuzzleFlame", PP_DST + "/M_AH_MuzzleFlame"
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mat = asset_tools.create_asset(name, PP_DST, unreal.Material, unreal.MaterialFactoryNew())
    for k, v in (("shading_model", unreal.MaterialShadingModel.MSM_UNLIT), ("blend_mode", unreal.BlendMode.BLEND_ADDITIVE), ("two_sided", True)):
        try_set(mat, k, v)
    c = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -350, 0)
    c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    c.set_editor_property("code", FLAME_HLSL.strip())
    ins = []
    for n in ("UV", "Seed", "Power", "Facing"):
        i = unreal.CustomInput()
        i.set_editor_property("input_name", n)
        ins.append(i)
    c.set_editor_property("inputs", ins)
    mel.connect_material_expressions(mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -900, 0), "", c, "UV")
    for k, (n, d) in enumerate((("Seed", 3.), ("Power", 1.), ("Facing", 0.))):
        p = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -900, 120 + 100 * k)
        p.set_editor_property("parameter_name", n)
        p.set_editor_property("default_value", d)
        mel.connect_material_expressions(p, "", c, n)
    mel.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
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
    build_flame_material()
    import_click()
    log("done - press Play. F toggles the torch; tune it all on the pawn's BodycamLens / Torch components.")


main()
