"""
build_bodycam_fx_ue58.py - run INSIDE the Unreal Editor (Tools > Execute Python Script...).

Makes the two assets the bodycam look uses (C++ skips them silently if they're missing):
  1. /Game/Generated/PostProcess/M_BodycamLens  - post-process material: fisheye-style
     barrel distortion + the footage glitches, all driven by UBodycamLensComponent:
       Distortion  barrel bulge
       Fringe      how far red and blue come apart towards the edge
       Soft        how soft the edge goes
       Corners     the blood round the edge of the picture (0..1); Grow how far it has closed in, Beat his heart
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
// the picture breaking up: a few lines of it dragged along, out at the sides. (It was squares, and one always landed on somebody's face)
float ln = floor(UV.y * 60.0 + 0.7 * sin(UV.x * 9.0)) + floor(Seed * 7.0) * 17.0;
float h = frac(52.9829 * frac(dot(float2(ln, ln * 0.37), float2(0.06711056, 0.00583715))));
if (h < Blocks * 1.6) { s.x += (frac(h * 91.7) - 0.5) * 0.09 * smoothstep(0.16, 0.40, abs(UV.x - 0.5)); }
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

// What he sees it all through: blood, soaked in from the edges. Flat, not a frame: ragged where it has wicked in, thin enough to see
// through at the front and black where it's thick, dried darkest along its edge, with a few runs from the top and flecks thrown off it.
// It swells with his heart (Beat) and closes in when he's hurt or frightened (Grow).
// (The hash is one without a sine in it: next door's corner has to come out the same however the sum is rounded, or there's a step.)
struct FSoak
{
    float H(float2 p) { float3 q = frac(float3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return frac((q.x + q.y) * q.z); }
    float N(float2 p) { float2 c = floor(p), f = frac(p); f = f * f * (3.0 - 2.0 * f); return lerp(lerp(H(c), H(c + float2(1, 0)), f.x), lerp(H(c + float2(0, 1)), H(c + float2(1, 1)), f.x), f.y); }
    float F(float2 p, int n) { float o = 0.0, w = 0.5; for (int i = 0; i < n; ++i) { o += w * N(p); p = p * 2.03 + 17.3; w *= 0.5; } return o; }
} Soak;
float2 qq = abs(a) - float2(0.5 * aspect, 0.5) * 1.07 + 0.39;
float d = length(max(qq, 0.0)) + min(max(qq.x, qq.y), 0.0) - 0.39;
if (Corners > 0.0 && (d > -0.24 - Grow || UV.y < 0.36))
{
    float big = Soak.F(a * 2.6 + 33.1 + float2(Creep, -0.7 * Creep), 3), mid = Soak.F(a * 9.0 + 61.0 + float2(-1.6 * Creep, 1.1 * Creep), 4),        // it's never still, and never the same twice
           fine = Soak.F(a * float2(46.0, 30.0) + 105.0, 3);
    float k2 = d + 0.055 + Grow + 0.004 * Beat + (big - 0.44) * 0.17 + (mid - 0.47) * 0.075 + (fine - 0.44) * 0.020;

    float cx = a.x * 13.0, ci = floor(cx);
    float r1 = Soak.H(float2(ci + 40.0, 7.0)), r2 = Soak.H(float2(ci + 40.0, 19.0)), r3 = Soak.H(float2(ci + 40.0, 31.0));
    float wander = Soak.N(float2(ci * 3.0 + 90.0, a.y * 9.0 + 20.0));
    float x = (cx - ci - 0.5 - (r2 - 0.5) * 0.6 + (wander - 0.5) * 0.22) / 13.0;
    float ln = r1 > 0.52 ? ((r1 - 0.52) * 0.52 + 0.03) * (1.0 + Grow * 5.0) : 0.0;
    float top = UV.y, wide = 0.0022 + 0.0030 * r3;
    float runs = ln > 0.0 ? max(top < ln ? wide * (1.0 - 0.35 * top / ln) - abs(x) : -1.0, wide * 1.9 - length(float2(x, (top - ln) * 0.62))) : -1.0;

    float2 gg = a * 24.0 + float2(3.0, 8.0) + 0.37 * Splat, gi = floor(gg), gp = gg - gi - 0.5;
    float hx = Soak.H(gi + 80.0 + 1.7), hy = Soak.H(gi + 80.0 + 9.1), hs = Soak.H(gi + 80.0 + 4.4 + floor(Splat) * 13.0);
    float rough = Soak.N(gg * 7.0 + 200.0);
    // (few, no two the same shape, and a new lot whenever something opens him up again)
    float drop = hs > 0.80 ? (hs - 0.80) * (0.4 + hx) * smoothstep(-0.15, 0.0, k2) * (0.35 + min(1.0, Grow * 14.0)) : 0.0;
    float fleck = drop > 0.004 ? (drop - length(float2(gp.x - (hx - 0.5) * 0.55, (gp.y - (hy - 0.5) * 0.55) * (0.35 + 0.9 * hx))) + (rough - 0.5) * 0.16 * saturate(drop * 12.0)) / 24.0 : -1.0;

    // what it's made of: long wet fibres running in from the edge, a few torn ones reaching past it
    float ang = atan2(a.y, a.x / 1.4), rr = length(float2(a.x / 1.4, a.y));
    float s1 = 1.0 - abs(2.0 * Soak.F(float2(ang * 26.0 + (mid - 0.5) * 3.0 + 160.0, rr * 7.0 + 30.0), 3) / 0.875 - 1.0), s2 = 1.0 - abs(2.0 * Soak.F(float2(ang * 9.0 + (big - 0.5) * 5.0 + 190.0, rr * 4.0 + 70.0), 3) / 0.875 - 1.0);
    float fibre = smoothstep(0.80, 0.97, s1) * smoothstep(-0.004, 0.03, k2), torn = smoothstep(0.86, 0.98, s2) * smoothstep(-0.03, 0.02, k2);
    k2 += torn * 0.022 + fibre * 0.006;

    float m = smoothstep(-0.004, 0.004, k2), m2 = smoothstep(-0.0008, 0.0012, max(runs, fleck)), thick = smoothstep(-0.006, 0.045, k2);
    float pool = Soak.F(a * 5.0 + 41.0, 3), clot = Soak.F(a * 13.0 + 70.0, 4), wet = Soak.F(a * float2(7.0, 16.0) + 52.0, 4);
    float t2 = max(saturate(thick * (0.55 + 0.9 * pool)), m2 * 0.55 * (1.0 - m));
    t2 = saturate(t2 + 0.35 * smoothstep(0.42, 0.66, clot) * thick);

    // how light it is on the other side of it
    float3 room = 0;
    for (int j = 0; j < 8; ++j)
    {
        float2 o = float2(cos(j * 2.39996) / aspect, sin(j * 2.39996)) * sqrt((j + 0.5) / 8.0) * 0.12;
        float3 there = SceneTextureLookup(ViewportUVToSceneTextureUV(saturate(UV + o), 14), 14, true).rgb;
        room += there * there * 0.125;
    }
    room = dot(room, 0.25) + room * 0.25;

    float3 lin = col * col;
    float3 body = float3(0.105, 0.0035, 0.003) * (1.0 - 0.88 * t2) * (0.55 + 0.9 * fine);
    float3 red = lin * exp(-float3(0.75, 4.2, 4.6) * (0.55 + 3.9 * t2)) * 0.62 + body * room * 1.25 + body * 0.010;
    red *= 1.0 - 0.55 * Soak.F(a * 21.0 + 15.0, 3) * thick;
    float gleam = smoothstep(0.35, 0.8, Soak.F(float2(ang * 40.0 + 220.0 + Beat * 0.25, rr * 18.0 + 10.0), 2)), fat = smoothstep(0.60, 0.72, Soak.F(a * 17.0 + 130.0, 3)) * smoothstep(0.012, 0.05, k2) * fibre;
    red += room * (fibre * (0.35 + 0.65 * gleam) * float3(0.075, 0.012, 0.010) + fat * float3(0.10, 0.062, 0.030));
    float dry = (k2 - 0.002) / 0.0045;
    red *= 1.0 - 0.45 * exp(-dry * dry) * m;
    red += (smoothstep(0.62, 0.80, wet) * t2 * 0.030 + fibre * gleam * 0.05) * room * float3(1.0, 0.55, 0.5);
    lin *= 1.0 - smoothstep(-0.05, 0.0, k2) * (1.0 - m) * 0.35 * float3(0.3, 1.0, 1.0) * Corners;
    col = sqrt(max(lerp(lin, red, max(m, m2) * Corners), 0.0));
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
              ("Tear", "Tear", 0.0), ("TearY", "TearY", 0.5), ("Grow", "Grow", 0.0), ("Beat", "Beat", 0.0), ("Splat", "Splat", 0.0), ("Creep", "Creep", 0.0))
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


FLAME_HLSL = """
struct FGas
{
    float H(float2 p) { float3 q = frac(p.xyx * 0.1031); q += dot(q, q.yzx + 33.33); return frac((q.x + q.y) * q.z); }
    float V(float2 p) { float2 i = floor(p), f = frac(p); f = f * f * (3.0 - 2.0 * f); return lerp(lerp(H(i), H(i + float2(1, 0)), f.x), lerp(H(i + float2(0, 1)), H(i + 1.0), f.x), f.y); }
    float F(float2 p) { float n = 0.0, w = 0.5; for (int k = 0; k < 4; ++k) { n += w * V(p); p = float2(p.x * 1.62 + p.y * 1.2 + 7.7, p.y * 1.62 - p.x * 1.2 + 3.1); w *= 0.5; } return n / 0.9375; }
} G;
float2 f0 = (UV - 0.5) * 2.0;
float heat;
if (Facing > 0.5)
{
    float2 q = f0 + (float2(G.F(f0 * 1.6 + float2(Seed * 1.7 + 40.0, 190.0 - Seed)), G.F(f0 * 1.6 + float2(170.0 - Seed * 1.1, Seed * 2.1 + 20.0))) - 0.5) * 0.9;
    float n = G.F(q * 3.1 + float2(Seed + 30.0, 60.0));
    heat = saturate(1.05 - length(q) * 1.35 + (n - 0.5) * 1.7) * saturate((1.0 - length(f0)) * 4.0);
}
else
{
    float x = UV.x, y = f0.y + (G.F(float2(UV.x * 3.0 - Seed * 1.3 + 180.0, f0.y * 1.5 + Seed + 50.0)) - 0.5) * 0.8 * UV.x;
    float n = G.F(float2(x * 4.2 - Seed * 2.0 + 190.0, y * 3.0 + Seed * 1.7 + 40.0));
    heat = saturate((1.0 - abs(y) / (0.16 + 0.62 * x)) * (1.25 - x * 1.35) + (n - 0.5) * 1.5 * (0.35 + x)) * saturate((1.0 - x) * 5.0) * saturate((1.0 - abs(f0.y)) * 5.0) * saturate(x * 30.0);
}
float3 col = float3(1.0, 0.26, 0.045) * heat + float3(1.0, 0.74, 0.38) * pow(heat, 3.0) * 2.4;
return col * heat * Power * 14.0;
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


def build_dot_material():
    """night sights (AGun::SightDots): paint, and what's shining behind it"""
    name, path = "M_AH_SightDot", PP_DST + "/M_AH_SightDot"
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mat = asset_tools.create_asset(name, PP_DST, unreal.Material, unreal.MaterialFactoryNew())
    p = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -500, -100)
    p.set_editor_property("parameter_name", "Paint")
    g = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -700, 150)
    g.set_editor_property("parameter_name", "Glow")
    t = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -700, 250)
    t.set_editor_property("constant", unreal.LinearColor(0.10, 0.62, 0.22, 1.0))
    m = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -400, 180)
    mel.connect_material_expressions(g, "", m, "A")
    mel.connect_material_expressions(t, "", m, "B")
    mel.connect_material_property(p, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(m, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    r = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 60)
    r.set_editor_property("r", 0.6)
    mel.connect_material_property(r, "", unreal.MaterialProperty.MP_ROUGHNESS)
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
    build_dot_material()
    import_click()
    log("done - press Play. F toggles the torch; tune it all on the pawn's BodycamLens / Torch components.")


main()
