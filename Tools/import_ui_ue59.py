"""
import_ui_ue59.py - run INSIDE the Unreal Editor 5.9:  py ".../Tools/import_ui_ue59.py"
Assets/Textures/UI (Tools/ui/game_assets.py) -> /Game/AnomalyHunter/UI, with the two materials AMyHUD draws them through:
  M_AH_UI_FleshBar (MI_AH_UI_Muscle, _Nerve, _Gut)   alive up to Level, black and dry past it, raw where it's tearing
  M_AH_UI_FleshWall                                  behind the menus; Reach is how far across the screen it has grown
Until this has been run the HUD draws plain bars. The lettering needs no import (Assets/Fonts).
"""
import os

import unreal as u

PROJECT = u.Paths.convert_relative_path_to_full(u.Paths.project_dir())
SRC, DST = os.path.join(PROJECT, "Assets", "Textures", "UI"), "/Game/AnomalyHunter/UI"
eal, mel = u.EditorAssetLibrary, u.MaterialEditingLibrary
tools = u.AssetToolsHelpers.get_asset_tools()
ST = u.MaterialSamplerType


def put(o, k, v):
    try:
        o.set_editor_property(k, v)
    except Exception as e:
        u.log_warning("[ui] %s: %s" % (k, e))


def textures():
    for f in sorted(os.listdir(SRC)):
        if not f.endswith(".png"):
            continue
        t = u.AssetImportTask()
        for k, v in (("filename", os.path.join(SRC, f)), ("destination_path", DST), ("destination_name", f[:-4]), ("automated", True), ("replace_existing", True), ("save", True)):
            t.set_editor_property(k, v)
        tools.import_asset_tasks([t])
        a = eal.load_asset(DST + "/" + f[:-4])
        put(a, "virtual_texture_streaming", False)
        put(a, "compression_settings", u.TextureCompressionSettings.TC_BC7)
        put(a, "lod_group", u.TextureGroup.TEXTUREGROUP_UI)
        put(a, "never_stream", True)
        put(a, "srgb", True)
        eal.save_loaded_asset(a)


def material(name, build):
    p = DST + "/" + name
    m = eal.load_asset(p) if eal.does_asset_exist(p) else None
    if isinstance(m, u.Material):
        mel.delete_all_material_expressions(m)
    else:
        m = tools.create_asset(name, DST, u.Material, u.MaterialFactoryNew())
    put(m, "shading_model", u.MaterialShadingModel.MSM_UNLIT)
    put(m, "blend_mode", u.BlendMode.BLEND_TRANSLUCENT)

    def e(cls, **kw):
        o = mel.create_material_expression(m, getattr(u, "MaterialExpression" + cls), -900, 0)
        for k, v in kw.items():
            put(o, k, v)
        return o

    def link(a, b, i):
        a, out = a if isinstance(a, tuple) else (a, "")
        if not mel.connect_material_expressions(a, out, b, i):
            u.log_error("[ui] %s: %s -> %s" % (name, out, i))

    def code(text, ins, n):
        o = e("Custom")
        o.set_editor_property("code", text)
        o.set_editor_property("output_type", {1: u.CustomMaterialOutputType.CMOT_FLOAT1, 2: u.CustomMaterialOutputType.CMOT_FLOAT2, 3: u.CustomMaterialOutputType.CMOT_FLOAT3, 4: u.CustomMaterialOutputType.CMOT_FLOAT4}[n])
        L = []
        for k in ins:
            c = u.CustomInput()
            c.set_editor_property("input_name", k)
            L.append(c)
        o.set_editor_property("inputs", L)
        for k, v in ins.items():
            link(v, o, k)
        return o

    def tex(n, uv, param=None, st=ST.SAMPLERTYPE_COLOR):
        o = e("TextureSampleParameter2D", parameter_name=param) if param else e("TextureSample")
        put(o, "texture", eal.load_asset(n if n.startswith("/") else DST + "/" + n))
        put(o, "sampler_type", st)
        link(uv, o, "UVs")
        return (o, "RGBA")
    num = lambda n, v: e("ScalarParameter", parameter_name=n, default_value=float(v))
    rgba, a = build(e, code, tex, num)
    mel.connect_material_property(rgba, "", u.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(a, "", u.MaterialProperty.MP_OPACITY)
    mel.layout_material_expressions(m)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


NOISE = "/Game/AnomalyHunter/Hospital/Textures/T_AH_GrimeNoise"


def bar(e, code, tex, num):
    uv, t = e("TextureCoordinate"), e("Time", ignore_pause=True)
    level, pulse, hurt, alpha = num("Level", .7), num("Pulse", 0), num("Hurt", 0), num("Alpha", 1)
    # the living part creeps a little; nothing past the edge does
    moved = code("float live = step(UV.x, Level); return UV + float2(0, (sin(UV.x * 17. - T * 2.1) * .016 + sin(UV.x * 41. + T * 3.3) * .006) * live);", dict(UV=uv, T=t, Level=level), 2)
    A, D = tex("T_AH_UI_Muscle_Alive", moved, "Alive"), tex("T_AH_UI_Muscle_Dead", uv, "Dead")
    N = tex(NOISE, code("return UV * float2(.9, .11);", dict(UV=uv), 2), None, ST.SAMPLERTYPE_LINEAR_COLOR)
    ins = dict(UV=uv, A=A, D=D, N=N, Level=level, Pulse=pulse, Hurt=hurt)
    edge = "float edge = Level * .97 + .015 + (N.a - .5) * .045 * step(Level, .985) + step(.985, Level) * .1; float dead = smoothstep(edge - .006, edge + .006, UV.x); float raw = exp(-pow((UV.x - edge) / .012, 2.)) * step(Level, .985);\n"
    c = code(edge + "float3 a = A.rgb * .46 * (1. + .45 * Pulse + .9 * Hurt); a = lerp(a, float3(.75, .03, .015) * (.3 + A.g * 2.), Hurt * .5); float3 c = lerp(a, D.rgb * .5, dead); return c + float3(.42, .018, .008) * raw * max(A.a, D.a);", ins, 3)
    a = code(edge + "return Alpha * lerp(A.a, D.a * .92, dead);", dict(UV=uv, A=A, D=D, N=N, Level=level, Alpha=alpha), 1)
    return c, a


def wall(e, code, tex, num):
    uv, t = e("TextureCoordinate"), e("Time", ignore_pause=True)
    reach, alpha = num("Reach", 1), num("Alpha", 1)
    # it breathes: swells from the middle, slowly, and a pulse runs through it
    moved = code("float2 d = UV - float2(.42, .5); float b = .5 + .5 * sin(T * .9 - length(d) * 4.); return UV - d * (.035 + .012 * b) + .0025 * float2(sin(UV.y * 9. + T * .7), cos(UV.x * 7. - T * .6));", dict(UV=uv, T=t), 2)
    W = tex("T_AH_UI_FleshWall", moved)
    N = tex(NOISE, code("return UV * float2(.45, .25) + .07;", dict(UV=uv), 2), None, ST.SAMPLERTYPE_LINEAR_COLOR)
    c = code("""float2 d = (UV - float2(.36, .46)) * float2(1., .72); float v = saturate(1.10 - dot(d, d) * 2.3); float beat = pow(.5 + .5 * sin(T * 1.8 - length(d) * 5.), 8.);
float e = Reach * 1.02 + (N.a - .5) * .16; float rim = exp(-pow((UV.x - e + .02) / .018, 2.)) * step(Reach, .98);
return W.rgb * (v * v * .42 + .02) * (1. + .30 * beat) + float3(.16, .010, .006) * rim;""", dict(UV=uv, T=t, W=W, N=N, Reach=reach), 3)
    a = code("float e = Reach * 1.02 + (N.a - .5) * .16; return Alpha * max(step(.98, Reach), 1. - smoothstep(e - .02, e + .006, UV.x));", dict(UV=uv, N=N, Reach=reach, Alpha=alpha), 1)
    return c, a


def main():
    if not eal.does_directory_exist(DST):
        eal.make_directory(DST)
    textures()
    m = material("M_AH_UI_FleshBar", bar)
    material("M_AH_UI_FleshWall", wall)
    for k in ("Muscle", "Nerve", "Gut"):
        n = "MI_AH_UI_" + k
        mi = eal.load_asset(DST + "/" + n) if eal.does_asset_exist(DST + "/" + n) else tools.create_asset(n, DST, u.MaterialInstanceConstant, u.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, m)
        for s in ("Alive", "Dead"):
            mel.set_material_instance_texture_parameter_value(mi, s, eal.load_asset(DST + "/T_AH_UI_%s_%s" % (k, s)))
        mel.update_material_instance(mi)
        eal.save_loaded_asset(mi)
    u.log("[ui] done")


main()
