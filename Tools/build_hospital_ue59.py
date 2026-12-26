"""
build_hospital_ue59.py - run INSIDE the Unreal Editor 5.9:
    py "C:/UE5Projects/MyProject5/Tools/build_hospital_ue59.py"            everything
    py "C:/UE5Projects/MyProject5/Tools/build_hospital_ue59.py" map        only lay the level out again
    py "C:/UE5Projects/MyProject5/Tools/build_hospital_ue59.py" looks      only textures and materials
    py ".../build_hospital_ue59.py" meshes SM_AH_OperatingTable            only some meshes (again)

Imports Assets/Hospital (Tools/build_hospital_props_blender.py) and Assets/Textures/Hospital into
/Game/AnomalyHunter/Hospital, makes the materials, and builds /Game/Maps/AH_Hospital_F1 from Tools/hospital_layout.py:
the theatre you wake up in, the scrub room with the mirror, the ward. Safe to re-run: it only replaces its own actors.
"""
import importlib
import math
import os
import sys

import unreal

PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
sys.path.insert(0, os.path.join(PROJECT, "Tools"))
import hospital_layout as Y
importlib.reload(Y)

SRC = os.path.join(PROJECT, "Assets", "Hospital")
TEX = os.path.join(PROJECT, "Assets", "Textures")
DST = "/Game/AnomalyHunter/Hospital"
MAP = "/Game/Maps/AH_Hospital_F1"
TAG = "AH_Hospital"
eal, mel = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
ST, MP = unreal.MaterialSamplerType, unreal.MaterialProperty
X = unreal

# the prop names of the layout -> meshes
MESH = dict(table="OperatingTable", lamp="SurgicalLamp", trolley="InstrumentTrolley", trolley_empty="InstrumentTrolley_Empty", iv="IVStand", bed="HospitalBed", bed_bloody="HospitalBed_Bloody",
            bed_bare="HospitalBed_Bare", cabinet="BedsideCabinet", curtain="PrivacyCurtain", curtain_torn="PrivacyCurtain_Torn", sink="ScrubSink", mirror="MirrorFrame", wheelchair="Wheelchair",
            syringe="Syringe", anaesthesia="AnaesthesiaMachine", lightbox="XRayLightBox", lightbox_dead="XRayLightBox_Dead", board="SwabBoard", services="WallServices", skirting="CovedSkirting",
            debris_a="CeilingDebris_A", debris_b="CeilingDebris_B", debris_c="CeilingDebris_C", ceiling_theatre="Ceiling_Theatre", ceiling_scrub="Ceiling_Scrub", ceiling_ward="Ceiling_Ward",
            strap_floor="CutStrap", strip="WallStrip", ceilinglight="CeilingLight", ceiling_corridor="Ceiling_Corridor", blastdoor="BlastDoor", blastframe="BlastDoorFrame", blastpanel="BlastPanel", door="SwingDoor", doorframe="DoorFrameDouble", tiles_a="TileWall_A", tiles_b="TileWall_B", tiles_c="TileWall_C", tiles_blood="TileWall_Blood",
            tiles_1m="TileWall_1m", plaster_a="PlasterWall_A", plaster_b="PlasterWall_B", plaster_1m="PlasterWall_1m", floor_a="TileFloor_A", floor_b="TileFloor_B", floor_drain="TileFloor_Drain",
            casing="DoorCasing", casing_deep="DoorCasing_Deep", bath="Bath", basin="Washbasin", silver="WashMirror", silver_broken="WashMirror_Broken", dewar="Dewar", dewar_open="Dewar_Open", specimens="SpecimenRack", bench="LabBench", xray_table="XRayTable", booth="XRayBooth",
            desk="NursesDesk", chairs="WaitingChairs", chair="StackingChair", chair_down="StackingChair_Down", television="WardTelevision", speaker="PagingHorn", low_table="LowTable", lift="LiftDoors", stairgate="StairGate", fusebox="FuseBox", ceiling_day="Ceiling_Day", ceiling_wash="Ceiling_Wash",
            sign_wash="Sign_Washroom", sign_bank="Sign_TissueBank", sign_xray="Sign_XRay", sign_day="Sign_DayRoom", sign_lift="Sign_Lift", sign_ward="Sign_Ward", sign_cold="Sign_ColdStore")
NO_COLLISION = ("debris", "strip", "mirror", "skirting", "strap_floor", "board", "lightbox", "syringe", "sign_", "silver", "speaker")
NOT_NANITE = ("BlastDoor", "SurgicalLamp", "IVStand", "AnaesthesiaMachine", "MirrorFrame", "WallServices", "Syringe", "SpecimenRack", "LabBench", "XRayTable", "XRayBooth", "WardTelevision", "WashMirror", "WashMirror_Broken")     # they have glass, which Nanite can't draw

# slot: colour (linear), metal, roughness, grime, runs, dirt near the floor, rust, film colour, pits
LOOKS = dict(
    steel=((.42, .42, .41), 1, .36, .9, .45, 0, 1, (.085, .070, .048), .35), chrome=((.62, .62, .61), 1, .15, .8, .35, 0, 1, (.085, .070, .048), .12),
    enamel=((.56, .58, .52), 0, .34, 1, .8, 0, 1, (.095, .076, .050), .25), vinyl=((.045, .078, .064), 0, .40, .75, .25, 0, 0, (.085, .072, .052), .30),
    cloth=((.46, .46, .40), 0, .92, 1, .9, .3, 0, (.10, .078, .050), .5), rubber=((.040, .032, .026), 0, .62, .6, .2, 0, 0, (.085, .070, .048), .4),
    plastic=((.30, .31, .28), 0, .42, .8, .4, 0, 0, (.085, .070, .048), .15), dark=((.016, .016, .016), 0, .55, .5, .2, 0, 0, (.06, .05, .035), .2),
    foam=((.20, .125, .05), 0, .95, .4, 0, 0, 0, (.06, .045, .025), .8), leather=((.085, .040, .020), 0, .55, .5, .2, 0, 0, (.05, .04, .028), .6),
    red=((.30, .02, .015), 0, .4, .6, .3, 0, 0, (.085, .070, .048), .2), yellow=((.42, .27, .03), 0, .4, .6, .3, 0, 0, (.085, .070, .048), .2), purple=((.12, .05, .16), 0, .4, .6, .3, 0, 0, (.085, .070, .048), .2),
    meat=((.155, .028, .020), 0, .20, .15, 0, 0, 0, (.060, .012, .009), .55), bagblood=((.050, .0032, .0030), 0, .11, .35, .1, 0, 0, (.10, .085, .055), .05), paper=((.50, .44, .31), 0, .86, 1, .7, 0, 0, (.12, .085, .045), .25),
    gauze=((.58, .55, .47), 0, .95, .9, .3, 0, 0, (.12, .085, .050), .9), brass=((.62, .42, .15), 1, .28, .8, .2, 0, 0, (.085, .060, .030), .15), tinplate=((.50, .50, .48), 1, .30, .8, .3, 0, 1, (.085, .070, .048), .2),
    silver=((.80, .83, .81), 1, .025, .26, .16, 0, 0, (.085, .078, .058), 0),
    bulb=((.70, .68, .60), 0, .2, .5, 0, 0, 0, (.085, .070, .048), 0), tile=((.44, .51, .43), 0, .13, .8, .62, .75, 0, (.150, .122, .080), .10), grout=((.16, .14, .11), 0, .95, 1, 1, .8, 0, (.050, .040, .024), .9),
    plaster=((.38, .39, .32), 0, .88, 1, 1, .4, 0, (.085, .068, .044), .8), floor=((.20, .165, .13), 0, .26, 1, .5, 0, 0, (.050, .041, .028), .18))
# pictures and things that glow: texture, glow (nits), how much of it is paint, roughness, tint
PICTURES = dict(panel=(None, 15., .4, .5, (.95, .88, .62)), film=("T_AH_XRayFilms", 14., 0, .16, (1, .97, .84)), screen=("T_AH_Monitor", 14., 0, .10, (1, 1, 1)),
                board=("T_AH_SwabBoard", 0., 1, .38, (1, 1, 1)), lit=(None, 420., .5, .3, (1, .66, .34)), tube=(None, 900., .6, .2, (.92, 1, .90)))


def log(m): unreal.log("[hospital] " + m)
def err(m): unreal.log_error("[hospital] " + m)


def put(o, k, v, loud=False):
    try:
        o.set_editor_property(k, v)
        return True
    except Exception as e:
        if loud:
            err("%s.%s: %s" % (o.get_name() if hasattr(o, "get_name") else o, k, e))
        return False


def folder(p):
    if not eal.does_directory_exist(p):
        eal.make_directory(p)


def import_file(path, dest, name, options=None):
    t = X.AssetImportTask()
    for k, v in (("filename", path), ("destination_path", dest), ("destination_name", name), ("automated", True), ("replace_existing", True), ("save", True)):
        t.set_editor_property(k, v)
    if options:
        t.set_editor_property("options", options)
    tools.import_asset_tasks([t])


# ------------------------------------------------------------------------------------------------ textures
def textures():
    folder(DST + "/Textures")
    TC = X.TextureCompressionSettings
    jobs = [("Hospital/" + n, s, c) for n, s, c in (("T_AH_GrimeNoise", False, TC.TC_BC7), ("T_AH_Pitted_N", False, TC.TC_NORMALMAP), ("T_AH_XRayFilms", True, TC.TC_BC7), ("T_AH_SwabBoard", True, TC.TC_BC7),
                                                  ("T_AH_Monitor", True, TC.TC_BC7), ("T_AH_BareFoot_L", True, TC.TC_BC7), ("T_AH_BareFoot_R", True, TC.TC_BC7))]
    jobs += [("Blood/T_AH_Blood_" + n, True, TC.TC_BC7) for n in ("Pool", "Smear", "Spatter", "Drops")]
    for rel, srgb, comp in jobs:
        n = os.path.basename(rel)
        import_file(os.path.join(TEX, *(rel + ".png").split("/")), DST + "/Textures", n)
        t = eal.load_asset(DST + "/Textures/" + n)
        if not t:
            err("no texture " + n)
            continue
        put(t, "virtual_texture_streaming", False)
        t.set_editor_property("srgb", srgb)
        t.set_editor_property("compression_settings", comp)
        eal.save_loaded_asset(t)


def tex(n):
    return eal.load_asset(DST + "/Textures/" + n) if n else eal.load_asset("/Engine/EngineResources/WhiteSquareTexture")


# ------------------------------------------------------------------------------------------------ materials
class G:
    """a material being built"""
    def __init__(s, name):
        folder(DST + "/Materials")
        d = DST if name == "M_AH_Mirror" else DST + "/Materials"
        s.path = d + "/" + name
        m = eal.load_asset(s.path) if eal.does_asset_exist(s.path) else None
        if isinstance(m, X.Material):
            mel.delete_all_material_expressions(m)
        else:
            m = tools.create_asset(name, d, X.Material, X.MaterialFactoryNew())
        s.m, s.n = m, 0

    def e(s, cls, **kw):
        s.n += 1
        o = mel.create_material_expression(s.m, getattr(X, "MaterialExpression" + cls), -2600 + 260 * (s.n % 9), 170 * (s.n // 9) * 1)
        for k, v in kw.items():
            put(o, k, v, True)
        return o

    def l(s, a, b, i, out=""):
        if isinstance(a, tuple):
            a, out = a
        if not mel.connect_material_expressions(a, out, b, i):
            err("%s: %s.%s -> %s.%s" % (s.m.get_name(), a.get_name(), out, b.get_name(), i))

    def num(s, n, v): return s.e("ScalarParameter", parameter_name=n, default_value=float(v))
    def vec(s, n, v): return s.e("VectorParameter", parameter_name=n, default_value=X.LinearColor(*(tuple(v) + (1.,))[:4]))
    def mask(s, a, c):
        o = s.e("ComponentMask", r="r" in c, g="g" in c, b="b" in c, a="a" in c)
        s.l(a, o, "")
        return o
    def op(s, cls, a, b, **kw):
        o = s.e(cls, **kw)
        s.l(a, o, "A")
        if b is not None:
            s.l(b, o, "B")
        return o
    def mul(s, a, k): return s.op("Multiply", a, None, const_b=float(k)) if isinstance(k, (int, float)) else s.op("Multiply", a, k)
    def lerp(s, a, b, t):
        o = s.op("LinearInterpolate", a, b)
        s.l(t, o, "Alpha")
        return o
    def sample(s, uv, t, st, name=None):
        o = s.e("TextureSampleParameter2D", parameter_name=name) if name else s.e("TextureSample")
        put(o, "texture", t, True)
        put(o, "sampler_type", st, True)
        if uv is not None:
            s.l(uv, o, "UVs" if not name else "UVs")
        return o
    def code(s, text, ins, out=3):
        o = s.e("Custom")
        o.set_editor_property("code", text)
        o.set_editor_property("output_type", {1: X.CustomMaterialOutputType.CMOT_FLOAT1, 3: X.CustomMaterialOutputType.CMOT_FLOAT3, 4: X.CustomMaterialOutputType.CMOT_FLOAT4}[out])
        L = []
        for k in ins:
            c = X.CustomInput()
            c.set_editor_property("input_name", k)
            L.append(c)
        o.set_editor_property("inputs", L)
        for k, v in ins.items():
            s.l(v, o, k)
        return o
    def out(s, a, p):
        a, o = a if isinstance(a, tuple) else (a, "")
        if not mel.connect_material_property(a, o, getattr(MP, "MP_" + p)):
            err("%s -> %s" % (s.m.get_name(), p))
    def done(s):
        mel.layout_material_expressions(s.m)
        mel.recompile_material(s.m)
        eal.save_loaded_asset(s.m)
        return s.m


MASKS = """
// VC: r dirt, g rust, b blood as painted per vertex. The noise breaks their edges up; S*: grime noise at three sizes
float cloud = S0.r, runs = S1.b, med = S1.a, fine = S2.g;
float f = smoothstep(.15, .85, fine);
runs = lerp(runs, med * .9 + .05, Flat);                          // nothing runs down a floor
float run = smoothstep(.48, 1.02, runs) * smoothstep(.22, .90, cloud); run *= lerp(.75, 1.15, f);
float dirt = run * 1.25 * Runs + smoothstep(.18, 1.05, VC.r + (med - .5) * .50) * Grime * (.6 + .5 * f);
dirt += LowDirt * saturate((55. - WP.z) / 55.) * (.35 + .65 * f) * smoothstep(.1, .6, med + .25);
float rust = smoothstep(.46, .74, VC.g + (med - .5) * .36) * RustOn;
float blood = smoothstep(.34, .50, VC.b + (lerp(med, fine, .4) - .5) * .34);
return float4(.90 * (1. - exp(-1.35 * dirt)), rust, blood, lerp(.76, 1.14, cloud));
"""


def master(pattern=False):
    """pattern: with a picture for its colour (Pattern, every Size metres): the quarters' wallpaper and carpets"""
    g = G("M_AH_HospitalPattern" if pattern else "M_AH_Hospital")
    put(g.m, "used_with_nanite", True)
    noise = tex("T_AH_GrimeNoise")
    wp = g.e("WorldPosition")
    # which way the surface faces decides which two world axes it's read along: runs always go down
    n = g.e("Abs")
    g.l(g.e("VertexNormalWS"), n, "")
    nx, ny, nz = g.mask(n, "r"), g.mask(n, "g"), g.mask(n, "b")
    def step(a, b):
        o = g.e("Saturate")
        g.l(g.mul(g.op("Subtract", a, b), 1000.), o, "")
        return o
    side = step(nx, ny)
    flat = step(nz, g.e("Constant", r=.72))
    m = g.mul(wp, .01)
    def pair(a, b): return g.op("AppendVector", g.mask(m, a), g.mask(m, b))
    uv = g.lerp(g.lerp(pair("r", "b"), pair("g", "b"), side), pair("r", "g"), flat)
    S = [g.sample(g.mul(uv, k), noise, ST.SAMPLERTYPE_LINEAR_COLOR) for k in (.17, .43, 1.9)]
    ins = dict(Flat=flat, VC=g.e("VertexColor"), WP=wp, Grime=g.num("Grime", 1), Runs=g.num("Runs", 1), LowDirt=g.num("LowDirt", 0), RustOn=g.num("RustOn", 0))
    for k, s in enumerate(S):
        ins["S%d" % k] = (s, "RGBA")
    M = g.code(MASKS, ins, 4)
    rgb = lambda s: (s, "RGB")
    if pattern:
        size = g.e("Divide", const_a=1.)
        g.l(g.num("Size", 1), size, "B")
        pat = g.sample(g.op("Multiply", g.e("TextureCoordinate"), size), tex(None), ST.SAMPLERTYPE_COLOR, "Pattern")
        colour = g.op("Multiply", (pat, "RGB"), g.mask(g.vec("Colour", (.6, .6, .6)), "rgb"))
    else:
        colour = g.vec("Colour", (.5, .5, .5))
    base = g.code("""float3 c = Colour.rgb * M.a;
c = lerp(c, Film.rgb * lerp(.7, 1.25, S2.g), M.r);
c = lerp(c, lerp(float3(.055, .021, .010), float3(.19, .080, .031), S2.g * S1.a * 1.6), M.g);
return lerp(c, lerp(float3(.0085, .0028, .0020), float3(.028, .0080, .0045), smoothstep(.45, .95, S1.a)), M.b);""", dict(M=M, Colour=colour, Film=g.vec("Film", (.085, .07, .048)), S1=(S[1], "RGBA"), S2=(S[2], "RGBA")), 3)
    rough = g.code("float r = lerp(Rough * lerp(.85, 1.3, S1.a), .84, M.r); r = lerp(r, .93, M.g); return saturate(lerp(r, lerp(.40, .86, smoothstep(.3, .8, S1.r)), M.b));", dict(M=M, Rough=g.num("Rough", .5), S1=(S[1], "RGBA")), 1)
    metal = g.code("return Metal * (1. - .75 * M.r) * (1. - M.g) * (1. - M.b);", dict(M=M, Metal=g.num("Metal", 0)), 1)
    tc = g.e("TextureCoordinate", u_tiling=2.3, v_tiling=2.3)
    pit = g.sample(tc, tex("T_AH_Pitted_N"), ST.SAMPLERTYPE_NORMAL)
    nrm = g.code("float k = saturate(Pits + .35 * M.g + .15 * M.r); return normalize(float3(N.xy * k, N.z));", dict(N=(pit, "RGB"), Pits=g.num("Pits", .3), M=M), 3)
    for a, p in ((base, "BASE_COLOR"), (rough, "ROUGHNESS"), (metal, "METALLIC"), (nrm, "NORMAL")):
        g.out(a, p)
    return g.done()


def picture_master():
    g = G("M_AH_HospitalPicture")
    put(g.m, "used_with_nanite", True)
    t = g.sample(None, tex(None), ST.SAMPLERTYPE_COLOR, "Picture")
    c = g.op("Multiply", (t, "RGB"), g.vec("Tint", (1, 1, 1)))
    g.out(g.mul(c, g.num("Glow", 0)), "EMISSIVE_COLOR")
    g.out(g.op("Add", g.mul(c, g.num("Paint", 1)), None, const_b=.012), "BASE_COLOR")
    g.out(g.num("Rough", .4), "ROUGHNESS")
    return g.done()


def glass():
    g = G("M_AH_HospitalGlass")
    put(g.m, "blend_mode", X.BlendMode.BLEND_TRANSLUCENT, True)
    put(g.m, "translucency_lighting_mode", X.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    d = g.sample(g.e("TextureCoordinate", u_tiling=2.1, v_tiling=2.1), tex("T_AH_GrimeNoise"), ST.SAMPLERTYPE_LINEAR_COLOR)
    dust = g.code("return smoothstep(.35, .95, D.a) * .8 + smoothstep(.6, .95, D.b) * .4;", dict(D=(d, "RGBA")), 1)
    g.out(g.code("return lerp(float3(.03, .035, .032), float3(.17, .15, .11), saturate(K));", dict(K=dust), 3), "BASE_COLOR")
    g.out(g.code("return saturate(.13 + .42 * K);", dict(K=dust), 1), "OPACITY")
    g.out(g.code("return lerp(.09, .7, saturate(K));", dict(K=dust), 1), "ROUGHNESS")
    return g.done()


def mirror():
    """AAHMirror gives it the picture and where the glass is. Silver goes from the edges in."""
    g = G("M_AH_Mirror")
    uv = g.code("float3 d = P - C.rgb; return float3(.5 + dot(d, R.rgb), .5 - dot(d, U.rgb), 0);", dict(P=g.e("WorldPosition"), C=g.vec("Centre", (0, 0, 0)), R=g.vec("Right", (.01, 0, 0)), U=g.vec("Up", (0, 0, .01))), 3)
    uv2 = g.mask(uv, "rg")
    d = g.sample(g.mul(uv2, 1.0), tex("T_AH_GrimeNoise"), ST.SAMPLERTYPE_LINEAR_COLOR)
    d2 = g.sample(g.mul(uv2, 2.7), tex("T_AH_GrimeNoise"), ST.SAMPLERTYPE_LINEAR_COLOR)
    pic = g.code("float3 d = P - C.rgb; return float3(.5 + dot(d, R.rgb), .5 - dot(d, U.rgb), 0);", dict(P=g.e("WorldPosition"), C=g.vec("PicCentre", (0, 0, 0)), R=g.vec("PicRight", (.01, 0, 0)), U=g.vec("PicUp", (0, 0, .01))), 3)
    rt = g.sample(g.mask(pic, "rg"), tex("T_AH_GrimeNoise"), ST.SAMPLERTYPE_LINEAR_COLOR, "Reflection")      # a render target is linear too
    K = g.code("""float2 e = min(UV.xy, 1. - UV.xy) * float2(1.5, 1.); float edge = min(e.x, e.y);
float rot = smoothstep(.16, .02, edge + (A.a - .5) * .20);                                  // the silver has gone
float dust = saturate(smoothstep(.35, 1., A.r) * .30 + smoothstep(.62, .95, B.b) * .22 + smoothstep(.80, 1., B.g) * .15);
float2 w = UV.xy - float2(.50, .47); float wiped = smoothstep(.34, .20, length(w * float2(1.25, 1.)) + (B.a - .5) * .07);     // somebody wiped it, at face height
return float3(rot, dust * (1. - .8 * wiped), 0);""", dict(UV=uv, A=(d, "RGBA"), B=(d2, "RGBA")), 3)
    g.out(g.code("return R.rgb * float3(.80, .86, .83) * (1. - K.x) * (1. - .75 * K.y);", dict(R=(rt, "RGB"), K=K), 3), "EMISSIVE_COLOR")
    g.out(g.code("return lerp(float3(.075, .065, .050) * K.y, float3(.030, .022, .014), K.x);", dict(K=K), 3), "BASE_COLOR")
    g.out(g.code("return lerp(.10 + .7 * K.y, .85, K.x);", dict(K=K), 1), "ROUGHNESS")
    g.out(g.e("Constant", r=.25), "SPECULAR")
    return g.done()


def decal_master():
    g = G("M_AH_HospitalDecal")
    put(g.m, "material_domain", X.MaterialDomain.MD_DEFERRED_DECAL, True)
    put(g.m, "blend_mode", X.BlendMode.BLEND_TRANSLUCENT, True)
    t = g.sample(None, tex("T_AH_Blood_Pool"), ST.SAMPLERTYPE_COLOR, "Picture")
    n = g.sample(g.e("TextureCoordinate", u_tiling=1.3, v_tiling=1.3), tex("T_AH_GrimeNoise"), ST.SAMPLERTYPE_LINEAR_COLOR)
    own = g.num("OwnColour", 0)
    fresh = g.num("Fresh", 0)
    # old blood: nearly black where it was deep, brown where it was thin, matt and cracked
    g.out(g.code("float a = saturate(A * 1.4 - .25 * N.a); return lerp(lerp(float3(.034, .011, .0065), float3(.0085, .0035, .0024), a), T.rgb * .22, Own) * (1. - Fresh) + Fresh * lerp(float3(.185, .0070, .0048), float3(.066, .0026, .0019), smoothstep(.15, .95, A));", dict(A=(t, "A"), T=(t, "RGB"), N=(n, "RGBA"), Own=own, Fresh=fresh), 3), "BASE_COLOR")
    g.out(g.code("float crack = smoothstep(.0, .06, abs(N.a - .5)) ; return saturate(A * Opacity * lerp(1., .55 + .45 * crack, smoothstep(.5, .9, A) * (1. - Own)) * smoothstep(-.1, .35, N.r + A * .5));", dict(A=(t, "A"), N=(n, "RGBA"), Opacity=g.num("Opacity", .95), Own=own), 1), "OPACITY")
    g.out(g.code("return lerp(.18, lerp(.5, .28, saturate(Wet * 4. - .5)), Fresh);", dict(Fresh=fresh, Wet=g.num("Wet", .09)), 1), "SPECULAR")
    g.out(g.code("return lerp(lerp(.92, .55, saturate(A * 1.3 - N.a * .5)), lerp(.55, Wet, smoothstep(.2, .8, A)), Fresh);", dict(A=(t, "A"), N=(n, "RGBA"), Fresh=fresh, Wet=g.num("Wet", .09)), 1), "ROUGHNESS")
    return g.done()


def instance(name, parent, nums=None, vecs=None, texs=None):
    p = DST + "/Materials/" + name
    mi = eal.load_asset(p) if eal.does_asset_exist(p) else None
    if not isinstance(mi, X.MaterialInstanceConstant):
        mi = tools.create_asset(name, DST + "/Materials", X.MaterialInstanceConstant, X.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    for k, v in (nums or {}).items():
        mel.set_material_instance_scalar_parameter_value(mi, k, float(v))
    for k, v in (vecs or {}).items():
        mel.set_material_instance_vector_parameter_value(mi, k, X.LinearColor(v[0], v[1], v[2], 1))
    for k, v in (texs or {}).items():
        mel.set_material_instance_texture_parameter_value(mi, k, v)
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    return mi


def looks():
    m, p, d = master(), picture_master(), decal_master()
    glass()
    mirror()
    for k, (c, me, ro, gr, ru, lo, rs, fi, pi) in LOOKS.items():
        instance("MI_AH_Hosp_" + k, m, dict(Metal=me, Rough=ro, Grime=gr, Runs=ru, LowDirt=lo, RustOn=rs, Pits=pi), dict(Colour=c, Film=fi))
    for k, (t, gl, pa, ro, ti) in PICTURES.items():
        instance("MI_AH_Hosp_" + k, p, dict(Glow=gl, Paint=pa, Rough=ro), dict(Tint=ti), dict(Picture=tex(t)))
    for k in ("Pool", "Smear", "Spatter", "Drops"):
        instance("MI_AH_HospDecal_" + k, d, dict(OwnColour=0, Opacity=.95), None, dict(Picture=tex("T_AH_Blood_" + k)))
        instance("MI_AH_HospDecal_Fresh" + k, d, dict(OwnColour=0, Opacity=1.15, Fresh=1, Wet=.12 if k == "Pool" else .38), None, dict(Picture=tex("T_AH_Blood_" + k)))        # spilled just now
    for k in ("BareFoot_L", "BareFoot_R"):
        instance("MI_AH_HospDecal_" + k, d, dict(OwnColour=1, Opacity=1.5), None, dict(Picture=tex("T_AH_" + k)))
    log("materials done")


def look(slot):
    return eal.load_asset(DST + "/Materials/" + ("M_AH_HospitalGlass" if slot == "glass" else "MI_AH_Hosp_" + slot))


# ------------------------------------------------------------------------------------------------ meshes
def meshes(only=()):
    folder(DST + "/Meshes")
    names = [f[:-4] for f in sorted(os.listdir(SRC)) if f.endswith(".fbx") and (not only or f[:-4] in only)]
    with X.ScopedSlowTask(len(names), "Hospital meshes") as task:
        for n in names:
            task.enter_progress_frame(1, n)
            o = X.FbxImportUI()
            for k, v in (("import_mesh", True), ("import_as_skeletal", False), ("mesh_type_to_import", X.FBXImportType.FBXIT_STATIC_MESH), ("import_materials", False), ("import_textures", False)):
                put(o, k, v)
            d = o.get_editor_property("static_mesh_import_data")
            for k, v in (("combine_meshes", True), ("generate_lightmap_u_vs", False), ("auto_generate_collision", False), ("normal_import_method", X.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS),
                         ("vertex_color_import_option", X.VertexColorImportOption.REPLACE)):
                put(d, k, v)
            import_file(os.path.join(SRC, n + ".fbx"), DST + "/Meshes", n, o)
            m = eal.load_asset(DST + "/Meshes/" + n)
            if not isinstance(m, X.StaticMesh):
                err("%s didn't turn into a mesh" % n)
                continue
            for i, s in enumerate(m.get_editor_property("static_materials")):
                slot = str(s.get_editor_property("material_slot_name")).split(".")[0]
                mi = look(slot)
                if mi:
                    m.set_material(i, mi)
                else:
                    err("%s: no look for slot '%s'" % (n, slot))
            ns = m.get_editor_property("nanite_settings")
            put(ns, "enabled", n[6:] not in NOT_NANITE)
            m.set_editor_property("nanite_settings", ns)
            b = m.get_editor_property("body_setup")
            if b:
                put(b, "collision_trace_flag", X.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE, True)
            eal.save_loaded_asset(m)
            q = m.get_bounding_box()
            log("%s: x %.0f..%.0f  y %.0f..%.0f  z %.0f..%.0f cm" % (n, q.min.x, q.max.x, q.min.y, q.max.y, q.min.z, q.max.z))


# ------------------------------------------------------------------------------------------------ the level
def world(x, y, z=0.):
    """layout metres (y to the north) -> Unreal cm (y to the south)"""
    return X.Vector(100. * x, -100. * y, 100. * z)


def level():
    les, sub = X.get_editor_subsystem(X.LevelEditorSubsystem), X.get_editor_subsystem(X.EditorActorSubsystem)
    if eal.does_asset_exist(MAP):
        les.load_level(MAP)
        for a in sub.get_all_level_actors():
            if TAG in [str(t) for t in a.get_editor_property("tags")]:
                sub.destroy_actor(a)
    else:
        les.new_level(MAP)

    def spawn(cls, loc, label, pitch=0., yaw=0., roll=0., tags=(), group="Rooms"):
        a = sub.spawn_actor_from_class(cls, loc, X.Rotator(pitch=pitch, yaw=yaw, roll=roll))
        if a:
            a.set_editor_property("tags", [X.Name(t) for t in (TAG,) + tuple(tags)])
            a.set_actor_label(label)
            a.set_folder_path(X.Name("Hospital/" + group))
        return a

    # what glows or fails together: which prop of the layout -> tags
    def special(p, x, y):
        if p == "lamp":
            return ("AH_OpeningLamp",)
        if p == "strip":
            if 14.8 < x < 22.8 and y > 8.4:
                return ("Bad_DayEnd",)
            return ("Bad_Mirror",) if y < 6. else ("Bad_WashEnd",) if y > 14. else ("Bad_Wash",)
        if p == "ceilinglight":
            for tag, lx, ly in (("Bad_Scrub", 7.914, 4.0), ("Bad_WardFar", 18.047, 2.0), ("Bad_Corridor", 23.3, 3.0), ("Bad_Store", 34.6, 4.5), ("Bad_BackWest", 17.5, 7.2), ("Bad_BackEast", 29.5, 7.2), ("Bad_Day", 20.954, 14.246), ("Bad_DayDoor", 17.262, 10.554), ("Bad_XRay", 24.64, 12.9), ("Bad_Bank", 33.08, 9.9), ("Bad_Lift", 10.2, 10.7)):
                if math.hypot(x - lx, y - ly) < .1:
                    return (tag,)
        return ()

    n = 0
    for p, x, y, z, yaw in Y.floor_one():
        if p == "blastpanel":                                    # that one does something: further down
            continue
        m = eal.load_asset(DST + "/Meshes/SM_AH_" + MESH[p])
        if not m:
            err("no mesh for " + p)
            continue
        t = special(p, x, y)
        a = spawn(X.StaticMeshActor, world(x, y, z), "%s_%03d" % (p, n), yaw=-yaw, tags=t)
        c = a.static_mesh_component
        c.set_static_mesh(m)
        if t:
            c.set_mobility(X.ComponentMobility.MOVABLE)
            if t[0].startswith("Bad_"):          # its tubes are lit
                for i, s in enumerate(m.get_editor_property("static_materials")):
                    if str(s.get_editor_property("material_slot_name")).startswith("bulb"):
                        c.set_material(i, look("tube"))
        if p.startswith(NO_COLLISION):
            c.set_collision_profile_name("NoCollision")
        n += 1

    for k, (t, x, y, z, face, turn, w, l) in enumerate(Y.theatre_decals() + Y.scrub_decals() + Y.ward_decals() + Y.corridor_decals() + Y.cold_decals() + Y.back_decals()):
        mi = eal.load_asset(DST + "/Materials/MI_AH_HospDecal_" + t)
        # a decal looks along its own x; its picture's right is its z
        if face == "up":
            a = math.radians(-turn)
            r = X.MathLibrary.make_rot_from_xz(X.Vector(0, 0, -1), X.Vector(math.cos(a), math.sin(a), 0))
        else:
            f, a = math.radians(-face), math.radians(turn)
            out, side = X.Vector(-math.sin(-f), math.cos(-f) * -1, 0), X.Vector(math.cos(f), math.sin(f), 0)
            r = X.MathLibrary.make_rot_from_xz(out * -1.0, side * math.cos(a) + X.Vector(0, 0, math.sin(a)))
        d = spawn(X.DecalActor, world(x, y, z), "Decal_%s_%02d" % (t, k), group="Blood")
        d.set_actor_rotation(r, False)
        d.set_decal_material(mi)
        c = d.decal
        c.set_editor_property("decal_size", X.Vector(14., 100., 100.))
        d.set_actor_scale3d(X.Vector(1., w / 2., l / 2.))
        put(c, "sort_order", k)

    # ---- light. Everything here is weak and old; the dark between is the point
    def light(cls, comp, loc, label, lumens, kelvin=None, colour=None, tags=(), aim=None, atten=900., **kw):
        a = spawn(cls, world(*loc), label, tags=tags, group="Lights")
        if aim:
            a.set_actor_rotation(X.MathLibrary.find_look_at_rotation(world(*loc), world(*aim)), False)
        c = a.get_component_by_class(comp)
        c.set_mobility(X.ComponentMobility.MOVABLE)
        put(c, "intensity_units", X.LightUnits.LUMENS, True)
        c.set_intensity(lumens)
        c.set_attenuation_radius(atten)
        if kelvin:
            put(c, "use_temperature", True)
            put(c, "temperature", float(kelvin))
        if colour:
            c.set_light_color(X.LinearColor(*colour))
        for k, v in kw.items():
            put(c, k, v, True)
        return c
    SPOT, RECT, POINT = (X.SpotLight, X.SpotLightComponent), (X.RectLight, X.RectLightComponent), (X.PointLight, X.PointLightComponent)
    light(*SPOT, (2.724, 3.064, 2.10), "OpeningLamp", 330., 3500, tags=("AH_OpeningLamp",), aim=(2.93, 3.0, .8), atten=700., inner_cone_angle=20., outer_cone_angle=44., source_radius=9., soft_source_radius=14., volumetric_scattering_intensity=2.2)
    light(*RECT, (2.2, .13, 1.62), "XRayGlow", 26., 5600, aim=(2.2, 3., 1.45), atten=600., source_width=88., source_height=44., barn_door_length=0.)
    light(*RECT, (1.24, 2.70, 1.74), "MonitorGlow", 2., colour=(.12, 1., .45), aim=(2.8, 3.4, 1.4), atten=300., source_width=18., source_height=13., barn_door_length=0.)
    light(*RECT, (7.914, 4.0, 3.12), "ScrubTube", 230., 6300, tags=("Bad_Scrub",), aim=(7.914, 4.001, 0), atten=900., source_width=110., source_height=50., barn_door_length=0., volumetric_scattering_intensity=1.5)
    light(*RECT, (8.2, 5.86, 2.03), "MirrorTube", 75., 5200, tags=("Bad_Mirror",), aim=(8.2, 4.9, 1.45), atten=420., source_width=56., source_height=5., barn_door_length=0.)
    light(*RECT, (8.2, 5.95, 1.50), "MirrorBounce", 9., 5200, tags=("Bad_Mirror",), aim=(8.2, 4.9, 1.50), atten=160., source_width=100., source_height=55., barn_door_length=0.)          # what the glass throws back in your face
    light(*RECT, (18.047, 2.0, 3.12), "WardTube", 430., 6000, tags=("Bad_WardFar",), aim=(18.047, 2.001, 0), atten=1300., source_width=110., source_height=50., barn_door_length=0., volumetric_scattering_intensity=1.5)
    light(*POINT, (20.15, 3.0, 2.55), "WardExit", 26., colour=(1., .07, .03), atten=600., source_radius=5.)

    light(*RECT, (23.3, 3.0, 3.12), "CorridorTube", 150., 6200, tags=("Bad_Corridor",), aim=(23.3, 3.001, 0), atten=800., source_width=50., source_height=110., barn_door_length=0., volumetric_scattering_intensity=1.5)
    light(*RECT, (38.0, 5.1, 1.55), "StoreMonitor", 24., colour=(.12, 1., .45), aim=(35.5, 3.0, .6), atten=700., source_width=18., source_height=13., barn_door_length=0.)
    light(*POINT, (33.3, 3.0, 2.75), "StoreDoor", 26., colour=(1., .07, .03), atten=500., source_radius=5.)

    light(*RECT, (34.6, 4.5, 3.12), "StoreTube", 40., 5600, tags=("Bad_Store",), aim=(34.6, 4.501, 0), atten=700., source_width=110., source_height=50., barn_door_length=0., volumetric_scattering_intensity=1.5)          # nearly gone

    # ---- the back of the floor
    tube = dict(barn_door_length=0., volumetric_scattering_intensity=1.5)
    light(*RECT, (17.5, 7.2, 3.12), "BackTubeWest", 120., 6200, tags=("Bad_BackWest",), aim=(17.5, 7.201, 0), atten=800., source_width=50., source_height=110., **tube)
    light(*RECT, (29.5, 7.2, 3.12), "BackTubeEast", 150., 5400, tags=("Bad_BackEast",), aim=(29.5, 7.201, 0), atten=850., source_width=50., source_height=110., **tube)
    light(*RECT, (20.954, 14.246, 3.12), "DayTube", 260., 6000, tags=("Bad_Day",), aim=(20.954, 14.247, 0), atten=1100., source_width=110., source_height=50., **tube)
    light(*RECT, (17.262, 10.554, 3.12), "DayTubeDoor", 62., 5000, tags=("Bad_DayDoor",), aim=(17.262, 10.555, 0), atten=900., source_width=110., source_height=50., **tube)          # on its front, when it comes
    light(*RECT, (17.70, 16.32, 2.06), "DayStrip", 62., 4500, tags=("Bad_DayEnd",), aim=(17.4, 14.2, 1.3), atten=620., source_width=56., source_height=5., **tube)          # ...and round the edge of it, before that
    light(*RECT, (14.95, 10.4, 1.05), "DeskKeys", 5., colour=(1., .30, .06), aim=(15.6, 10.4, .8), atten=260., source_width=20., source_height=6., barn_door_length=0.)          # the tape machine's still on
    light(*RECT, (24.64, 12.9, 3.12), "XRayTube", 130., 6400, tags=("Bad_XRay",), aim=(24.64, 12.901, 0), atten=800., source_width=110., source_height=50., **tube)
    light(*RECT, (23.79, 8.53, 1.62), "XRayRoomGlow", 26., 5600, aim=(23.79, 11., 1.4), atten=650., source_width=88., source_height=44., barn_door_length=0.)
    light(*RECT, (33.08, 9.9, 3.12), "BankTube", 90., 6800, tags=("Bad_Bank",), aim=(33.08, 9.901, 0), atten=750., source_width=110., source_height=50., **tube)
    light(*POINT, (31.50, 13.70, 1.02), "NitrogenGlow", 16., colour=(.45, .75, 1.), atten=420., source_radius=9., volumetric_scattering_intensity=4.)
    light(*RECT, (34.98, 10.25, 2.06), "WashTube", 85., 5200, tags=("Bad_Wash",), aim=(36.9, 10.25, 1.2), atten=620., source_width=56., source_height=5., **tube)
    light(*RECT, (38.86, 11.25, 2.06), "WashTubeEast", 46., 4600, tags=("Bad_Wash",), aim=(37.2, 11.45, 1.25), atten=480., source_width=56., source_height=5., **tube)          # what you see in the mirror under it is lit by this
    light(*RECT, (35.97, 14.32, 2.06), "BathTube", 48., 4300, tags=("Bad_WashEnd",), aim=(35.97, 13., 1.0), atten=560., source_width=56., source_height=5., **tube)
    light(*RECT, (10.2, 10.7, 3.12), "LiftTube", 170., 5000, tags=("Bad_Lift",), aim=(10.2, 10.701, 0), atten=850., source_width=110., source_height=50., **tube)
    light(*POINT, (8.75, 9.2, 2.30), "StairsExit", 26., colour=(1., .07, .03), atten=500., source_radius=5.)

    # the drop door, its two buttons, and what's behind it
    dc, pc, tc = (X.load_class(None, "/Script/MyProject5." + k) for k in ("AHBlastDoor", "AHBlastPanel", "AHTeke"))
    if dc and pc and tc:
        door = spawn(dc, world(*Y.DROP), "BlastDoor", yaw=90., group="Game")
        door.set_editor_property("start_up", False)
        door.rerun_construction_scripts() if hasattr(door, "rerun_construction_scripts") else door.set_actor_location(world(*Y.DROP), False, False)
        for p, x, y, z, yaw in Y.floor_one():
            if p == "blastpanel":
                b = spawn(pc, world(x, y, z), "BlastPanel", yaw=-yaw, group="Game")
                b.set_editor_property("door", door)
        teke = spawn(tc, world(35.8, 3.2, .5), "Teke", yaw=180., group="Game")
        teke.set_editor_property("patrol_radius", 420.)
    else:
        err("build the C++ first: the drop door is missing")

    hinged, leaf = X.load_class(None, "/Script/MyProject5.AHDoor"), eal.load_asset(DST + "/Meshes/SM_AH_SwingDoor")
    if hinged and leaf:                                             # the way back into the ward, bolted from the lift's side
        door = spawn(hinged, world(*Y.SHORT_CUT), "ShortCut", yaw=-90., group="Game")
        for k, v in (("width", 172.), ("height", 211.), ("double_door", True), ("show_frame", False), ("open_angle", 96.), ("leaf_mesh", leaf), ("locked", True), ("bolted", True)):
            put(door, k, v, True)
        door.set_actor_location(world(*Y.SHORT_CUT, .001), False, False)
    lift, box = X.load_class(None, "/Script/MyProject5.AHLift"), X.load_class(None, "/Script/MyProject5.AHFuseBox")
    if lift and box:
        a = spawn(lift, world(*Y.LIFT_DOORS), "Lift", yaw=180., group="Game")
        b = spawn(box, world(*Y.FUSES), "FuseBox", yaw=180., group="Game")
        b.set_editor_property("lift", a)
    husk = X.load_class(None, "/Script/MyProject5.Enemy")
    for k, (x, y, yaw) in enumerate(((25.6, 10.3, 200.), (12.6, 9.4, 80.))):          # one in the X-ray room, one waiting for the lift
        if husk:
            spawn(husk, world(x, y, 1.), "Participant_%d" % k, yaw=yaw, group="Game")

    for cls, loc, label, yaw in (("AHOpening", (3., 3., 0), "Opening", -8.), ("AHMirror", (8.2, 5.985, 1.56), "Mirror", 90.), ("AHBadLights", (8.2, 4., 2.5), "BadLights", 0.)):
        c = X.load_class(None, "/Script/MyProject5." + cls)
        if c:
            spawn(c, world(*loc), label, yaw=yaw, group="Game")
        else:
            err("build the C++ first: %s is missing" % cls)
    c, m = X.load_class(None, "/Script/MyProject5.AHSmile"), X.load_class(None, "/Script/MyProject5.AHMirror")      # the washroom is hers. Two of its mirrors are real ones
    if c and m:
        for k, (x, y, yaw) in enumerate(((38.893, 11.75, 180.), (34.947, 9.75, 0.))):          # one over the shelf with the fuse, one by the door
            a = spawn(m, world(x, y, 1.5), "WashMirror_%d" % k, yaw=yaw, group="Game")
            for p, v in (("glass_size", X.Vector2D(60., 80.)), ("sharpness", 1024), ("works_within", 340.), ("look_closer", False)):
                a.set_editor_property(p, v)
        spawn(c, world(36.92, 11.4, .9), "SmilingWoman", yaw=90., group="Game")
    c = X.load_class(None, "/Script/MyProject5.AHChoir")           # in the ring of chairs, with its back to the door
    if c:
        a = spawn(c, world(17.3, 14.15, .97), "Choir", yaw=-90., group="Game")
        a.set_editor_property("room_middle", world(18.8, 12.4) - world(17.3, 14.15))
    c = X.load_class(None, "/Script/MyProject5.AHPickup")          # somebody's torch, dropped on the way out, pointing into the ward
    if c and hasattr(X.AHPickupType, "TORCH"):
        t = spawn(c, world(9.55, 2.62, .005), "DroppedTorch", yaw=-9., group="Game")
        t.set_editor_property("type", X.AHPickupType.TORCH)
        t.rerun_construction_scripts() if hasattr(t, "rerun_construction_scripts") else t.set_actor_location(world(9.55, 2.62, .006), False, False)
    if c and hasattr(X.AHPickupType, "ORGAN"):                      # what there is to eat, and one bandage
        T = X.AHPickupType
        for k, (t, x, y, z, yaw) in enumerate(((T.ORGAN, 9.58, 5.46, .887, 35.), (T.TIN, 11.12, 5.32, 0., 70.), (T.TIN, 16.35, 1.75, 0., 10.), (T.BANDAGE, 16.95, -1.55, 0., 25.), (T.BLOOD_BAG, 21.92, 2.40, .887, 100.),
                                               (T.MAGAZINE, 29.75, 3.55, .902, 15.),
                                               (T.ORGAN, 31.75, 11.35, .905, 200.), (T.TIN, 22.35, 9.35, 0., 40.), (T.MAGAZINE, 15.85, 9.35, .775, 60.), (T.BANDAGE, 38.50, 12.67, .887, 10.), (T.BLOOD_BAG, 28.30, 9.10, .902, 80.), (T.TIN, 8.95, 8.55, 0., 0.), (T.FUSE, 32.80, 11.10, .902, 25.), (T.FUSE, 38.853, 11.80, 1.0540, 80.))):
            a = spawn(c, world(x, y, z), "Pickup_%d" % k, yaw=yaw, group="Game")
            a.set_editor_property("type", t)
            a.rerun_construction_scripts() if hasattr(a, "rerun_construction_scripts") else a.set_actor_location(world(x, y, z + .001), False, False)
    left = X.load_class(None, "/Script/MyProject5.AHLeftover")      # arms. One among the beds, one over the way out of the ward, two behind the drop door
    if left:
        for k, (x, y, yaw, over) in enumerate(((14.55, .30, 200., False), (19.15, 3.0, 0., True), (30.2, 3.25, 170., False), (31.1, 2.65, 60., False), (33.6, 13.2, 200., False), (30.1, 9.2, 90., False), (36.9, 12.6, 270., True))):
            a = spawn(left, world(x, y, .16 if not over else 2.6), "Leftover_%d" % k, yaw=yaw, group="Game")
            a.set_editor_property("overhead", over)
            a.set_editor_property("left_arm", k % 2 == 1)
    spawn(X.PlayerStart, world(4.35, 4.35, 1.0), "PlayerStart", yaw=20., group="Game")

    fog = spawn(X.ExponentialHeightFog, world(3, 3, 0), "Air", group="Lights").get_component_by_class(X.ExponentialHeightFogComponent)
    for k, v in (("fog_density", .018), ("fog_height_falloff", .15), ("volumetric_fog", True), ("volumetric_fog_scattering_distribution", .55), ("volumetric_fog_distance", 3000.), ("fog_max_opacity", 1.)):
        if not put(fog, k, v):
            put(fog, "enable_volumetric_fog", v)
    for k in ("fog_inscattering_luminance", "fog_inscattering_color"):
        if put(fog, k, X.LinearColor(0, 0, 0, 1)):
            break

    ppv = spawn(X.PostProcessVolume, world(3, 3, 1), "RENDER_PostProcess", group="Lights")
    put(ppv, "unbound", True)
    put(ppv, "priority", 10.)
    s = ppv.get_editor_property("settings")
    for k, v in dict(auto_exposure_method=X.AutoExposureMethod.AEM_HISTOGRAM, auto_exposure_min_brightness=2.0, auto_exposure_max_brightness=7.0, auto_exposure_low_percent=70., auto_exposure_high_percent=95., auto_exposure_speed_up=2.,
                     auto_exposure_speed_down=.6, auto_exposure_bias=0., local_exposure_highlight_contrast_scale=.7, local_exposure_shadow_contrast_scale=1., bloom_intensity=.25, lens_flare_intensity=0., vignette_intensity=.22,
                     film_grain_intensity=0., scene_fringe_intensity=0., motion_blur_amount=.6, motion_blur_max=3., motion_blur_target_fps=60, lumen_final_gather_quality=1.5, lumen_reflection_quality=1., lumen_scene_detail=1.5,
                     lumen_skylight_leaking=0., lumen_max_roughness_to_trace_reflections=.6).items():
        put(s, "override_" + k, True)
        if not put(s, k, v):
            err("post process: " + k)
    put(s, "override_mega_lights", True) or put(s, "override_b_mega_lights", True)
    put(s, "mega_lights", True) or put(s, "b_mega_lights", True)
    ppv.set_editor_property("settings", s)

    nav = spawn(X.NavMeshBoundsVolume, world(19.4, 7., 1.5), "NavMeshBounds", group="Game")
    nav.set_actor_scale3d(X.Vector(21., 10., 2.5))
    X.SystemLibrary.execute_console_command(X.get_editor_subsystem(X.UnrealEditorSubsystem).get_editor_world(), "RebuildNavigation")
    les.save_current_level()
    # the nav mesh is worked out in the background: save it when it's had time
    wait = dict(t=0.)
    def later(dt):
        wait["t"] += dt
        if wait["t"] > 6.:
            X.unregister_slate_post_tick_callback(wait["h"])
            for a in sub.get_all_level_actors():                      # and let it follow doors and furniture while the game runs
                if isinstance(a, X.RecastNavMesh):
                    put(a, "runtime_generation", X.RuntimeGenerationType.DYNAMIC, True)
            les.save_current_level()
            log("nav mesh saved")
    wait["h"] = X.register_slate_post_tick_callback(later)
    log("built %s: %d pieces" % (MAP, n))


def main():
    what = sys.argv[1] if len(sys.argv) > 1 else "all"
    folder(DST)
    if what in ("all", "looks"):
        textures()
        looks()
    if what in ("all", "meshes"):
        meshes(sys.argv[2:])
    if what in ("all", "map"):
        level()
    log("finished: " + what)


main()
