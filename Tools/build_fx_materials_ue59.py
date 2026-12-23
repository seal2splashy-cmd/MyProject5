"""build_fx_materials_ue59.py - materials for UAHFxComponent (muzzle smoke, melee dust, sparks).

Run in the UE 5.9 editor: py "C:/UE5Projects/MyProject5/Tools/build_fx_materials_ue59.py"
Makes /Game/AnomalyHunter/FX/M_AH_SmokePuff and M_AH_Spark. Safe to re-run (rebuilds the graphs).

M_AH_SmokePuff: lit translucent soft sprite (radial falloff x 3D noise), params Tint (colour), Opacity, Seed.
  Lit (volumetric, non-directional) so smoke is dark in a dark corridor and catches the torch.
M_AH_Spark: additive unlit streak, params Glow (HDR colour) and Fade.
"""
import unreal

DST = "/Game/AnomalyHunter/FX"
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()


def log(m):
    unreal.log("[FX] " + m)


def fresh_material(name):
    path = DST + "/" + name
    if eal.does_asset_exist(path):
        mat = eal.load_asset(path)
        mel.delete_all_material_expressions(mat)
        return mat
    if not eal.does_directory_exist(DST):
        eal.make_directory(DST)
    return tools.create_asset(name, DST, unreal.Material, unreal.MaterialFactoryNew())


def setp(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
    except Exception as e:
        log("couldn't set %s: %s" % (prop, e))


def node(mat, cls, x, y, **props):
    e = mel.create_material_expression(mat, cls, x, y)
    for k, v in props.items():
        setp(e, k, v)
    return e


# ------------------------------------------------------------------ smoke puff
m = fresh_material("M_AH_SmokePuff")
setp(m, "blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
setp(m, "shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
setp(m, "translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_PER_VERTEX_NON_DIRECTIONAL)
setp(m, "two_sided", True)

uv = node(m, unreal.MaterialExpressionTextureCoordinate, -1200, 0)
centre = node(m, unreal.MaterialExpressionConstant2Vector, -1200, 120, r=0.5, g=0.5)
dist = node(m, unreal.MaterialExpressionDistance, -1000, 40)
mel.connect_material_expressions(uv, "", dist, "A")
mel.connect_material_expressions(centre, "", dist, "B")
two = node(m, unreal.MaterialExpressionConstant, -1000, 160, r=2.0)
dmul = node(m, unreal.MaterialExpressionMultiply, -850, 60)
mel.connect_material_expressions(dist, "", dmul, "A")
mel.connect_material_expressions(two, "", dmul, "B")
sat = node(m, unreal.MaterialExpressionSaturate, -720, 60)
mel.connect_material_expressions(dmul, "", sat, "")
inv = node(m, unreal.MaterialExpressionOneMinus, -600, 60)
mel.connect_material_expressions(sat, "", inv, "")
pw_e = node(m, unreal.MaterialExpressionConstant, -600, 160, r=1.6)
soft = node(m, unreal.MaterialExpressionPower, -460, 60)
mel.connect_material_expressions(inv, "", soft, "Base")
mel.connect_material_expressions(pw_e, "", soft, "Exp")

wp = node(m, unreal.MaterialExpressionWorldPosition, -1200, 320)
seed = node(m, unreal.MaterialExpressionScalarParameter, -1200, 440, parameter_name="Seed", default_value=0.0)
wps = node(m, unreal.MaterialExpressionAdd, -1000, 360)
mel.connect_material_expressions(wp, "", wps, "A")
mel.connect_material_expressions(seed, "", wps, "B")
noise = node(m, unreal.MaterialExpressionNoise, -820, 360, scale=0.12, quality=1, levels=3,
             output_min=0.0, output_max=1.0, b_turbulence=True)
mel.connect_material_expressions(wps, "", noise, "Position")
lo = node(m, unreal.MaterialExpressionConstant, -640, 300, r=0.35)
hi = node(m, unreal.MaterialExpressionConstant, -640, 420, r=1.0)
lrp = node(m, unreal.MaterialExpressionLinearInterpolate, -480, 340)
mel.connect_material_expressions(lo, "", lrp, "A")
mel.connect_material_expressions(hi, "", lrp, "B")
mel.connect_material_expressions(noise, "", lrp, "Alpha")

op = node(m, unreal.MaterialExpressionScalarParameter, -480, 520, parameter_name="Opacity", default_value=0.5)
o1 = node(m, unreal.MaterialExpressionMultiply, -300, 120)
mel.connect_material_expressions(soft, "", o1, "A")
mel.connect_material_expressions(lrp, "", o1, "B")
o2 = node(m, unreal.MaterialExpressionMultiply, -160, 200)
mel.connect_material_expressions(o1, "", o2, "A")
mel.connect_material_expressions(op, "", o2, "B")
mel.connect_material_property(o2, "", unreal.MaterialProperty.MP_OPACITY)

tint = node(m, unreal.MaterialExpressionVectorParameter, -300, -160, parameter_name="Tint",
            default_value=unreal.LinearColor(0.55, 0.55, 0.55, 1))
mel.connect_material_property(tint, "", unreal.MaterialProperty.MP_BASE_COLOR)
rough = node(m, unreal.MaterialExpressionConstant, -300, -40, r=1.0)
mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
mel.recompile_material(m)
eal.save_loaded_asset(m)
log("M_AH_SmokePuff ok")

# ------------------------------------------------------------------ spark
s = fresh_material("M_AH_Spark")
setp(s, "blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
setp(s, "shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
glow = node(s, unreal.MaterialExpressionVectorParameter, -500, 0, parameter_name="Glow",
            default_value=unreal.LinearColor(6.0, 2.6, 0.7, 1))
fade = node(s, unreal.MaterialExpressionScalarParameter, -500, 160, parameter_name="Fade", default_value=1.0)
gm = node(s, unreal.MaterialExpressionMultiply, -250, 60)
mel.connect_material_expressions(glow, "", gm, "A")
mel.connect_material_expressions(fade, "", gm, "B")
mel.connect_material_property(gm, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
mel.recompile_material(s)
eal.save_loaded_asset(s)
log("M_AH_Spark ok")
