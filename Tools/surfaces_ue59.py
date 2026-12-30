"""
surfaces_ue59.py - what things are made of, up close. The floors' own scripts use it by themselves (build_hospital_ue59.py makes the masters with it, and every look goes through dress()). Or, inside the Unreal Editor 5.9:
    py ".../surfaces_ue59.py"                      the pictures, the masters, and what every floor's made of
    py ".../surfaces_ue59.py" textures | looks

Everything has: what it's made of (Assets/Textures/Surfaces/T_S_*, drawn by Tools/surfaces/bake_surfaces.py, or a scan out of the Derelict Corridor sample if it's in the project), a relief that goes with
its pattern if it's got one (T_R_*, Tools/surfaces/relief.py), paint that's come off where it would (T_S_Chip), and dirt in the cracks, at hand height and along the skirting. Floors can be wet.
"""
import hashlib
import importlib
import inspect
import os
import sys

import unreal

X = unreal
eal, mel = X.EditorAssetLibrary, X.MaterialEditingLibrary
PROJECT = X.Paths.convert_relative_path_to_full(X.Paths.project_dir())
SRC = os.path.join(PROJECT, "Assets", "Textures", "Surfaces")
DST = "/Game/AnomalyHunter/Surfaces"
SCANS = os.path.join(PROJECT, "Saved", "dev", "scans")                     # T_X_*: some of the Derelict Corridor sample's own, packed like ours. Not in the repo; without them it's the drawn ones
ST = X.MaterialSamplerType


def log(m): X.log("[surfaces] " + m)


# ------------------------------------------------------------------------------------------------ what's what
# set: T_S_<set>, or a scan's folder. size: metres to one of it. tint: how much of its own colour comes through the look's. relief: how deep. gloss: how much of its own roughness.
# chips: how much paint's gone (.05 = a twentieth, more where it's knocked). under: what's beneath it (linear). urough, umetal: and how that shines. scratch, wet, hands: 0..1. deep: the pattern's own relief.
def of(base, **k): d = dict(base); d.update(k); return d
PLAIN = dict(set="Paint", size=1., tint=.7, relief=1., gloss=.8, chips=0, under=(.064, .034, .021), urough=.86, umetal=0, scratch=.35, wet=0, hands=0, deep=1., creep=0, each=(0, 0))                          # each: how big one tile is (cm), if they're separate and want to be different from each other
METAL = of(PLAIN, chips=.045, scratch=.8, size=.8, creep=.8)                                      # painted, and rust under it
STEEL = of(PLAIN, tint=.4, relief=.6, scratch=1., gloss=.9, size=.7)
PLASTIC = of(PLAIN, tint=.4, relief=.45, scratch=.7, size=.6)
CLOTH = of(PLAIN, set="Cloth", size=.24, tint=1., scratch=0)
HIDE = of(PLAIN, set="Hide", size=.3, tint=1., scratch=.4)
WOOD = of(PLAIN, set="Wood", tint=1., chips=.022, under=(.26, .175, .100), urough=.80, scratch=.8)
TIMBER = of(PLAIN, set="Wood", tint=1.2, relief=2.2, scratch=.3)
GLAZED = of(PLAIN, set="Glaze", size=.8, tint=.7, relief=.7, scratch=.25, under=(.19, .165, .125), hands=.35)
CONCRETE = of(PLAIN, set="X_WallFresh", size=2., tint=1., scratch=.2)
PLASTER = of(PLAIN, set="X_Plaster09", size=2.2, tint=.9, relief=1.1, chips=.025, under=(.27, .245, .20), urough=.93, scratch=.2, hands=.6)
PAPER = of(PLASTER, set="X_Plaster13", tint=.35, relief=.5, chips=.05, under=(.25, .195, .125), hands=.7)
BLOCK = of(PLAIN, set="Block", size=2.4, tint=.0, chips=.055, under=(.21, .20, .175), urough=.95, scratch=.25, hands=.8)
LOOSE = of(PLAIN, tint=.2, relief=.3, scratch=0)
FLESH = of(PLAIN, set="Hide", size=.22, tint=.5, relief=.8, scratch=0)
RUST = of(PLAIN, set="Rust", tint=1., relief=1.2, scratch=.2, gloss=1.)

SURF = {
    # the hospital
    "h_steel": STEEL, "h_chrome": of(STEEL, relief=.35), "h_enamel": of(METAL, set="Glaze", size=.8, chips=.026, under=(.072, .044, .031), creep=.9), "h_vinyl": HIDE, "h_cloth": CLOTH, "h_rubber": of(HIDE, relief=.5), "h_plastic": PLASTIC, "h_dark": PLASTIC,
    "h_foam": of(CONCRETE, size=.4, relief=1.4, tint=.8), "h_leather": HIDE, "h_red": METAL, "h_yellow": METAL, "h_purple": METAL, "h_meat": of(FLESH, tint=1.), "h_bagblood": of(PLASTIC, scratch=.2), "h_paper": of(PLAIN, tint=.6, relief=.6, scratch=0),
    "h_gauze": of(CLOTH, size=.10), "h_brass": of(STEEL, scratch=.8), "h_tinplate": STEEL, "h_silver": of(STEEL, tint=0, relief=.05, gloss=.2, scratch=.3), "h_bulb": of(PLASTIC, relief=.1, scratch=0), "h_tile": of(GLAZED, each=(15.3846, 15.)), "h_grout": of(CONCRETE, size=.5),
    "h_plaster": PLASTER, "h_floor": of(GLAZED, relief=1., wet=.42, hands=0, each=(20., 20.)),
    # the quarters
    "q_carpet": of(CLOTH, relief=.4, tint=.4, wet=.18), "q_paper_a": PAPER, "q_paper_b": PAPER, "q_wood": of(WOOD, chips=.012, hands=.5, relief=.5, tint=.35), "q_lino": of(PLASTIC, wet=.38, scratch=1.), "q_pooltile": GLAZED, "q_poolfloor": of(GLAZED, wet=.55, hands=0),
    "q_kitchentile": GLAZED, "q_paving": of(CONCRETE, set="X_FloorDirty", size=1.7, tint=.5, relief=.5, wet=.46), "q_brick": of(CONCRETE, tint=.35, relief=.5, size=.9, hands=.4), "q_ceiling": of(LOOSE, relief=.2), "q_turf": LOOSE, "q_velvet": of(CLOTH, relief=.5), "q_concrete": CONCRETE, "q_plaster": of(PLASTER, set="X_Plaster06", size=2.6, tint=.8),
    "q_green": METAL, "q_boards": TIMBER, "q_black": PLASTIC, "q_coping": of(CONCRETE, tint=.5, relief=.7), "q_trim": WOOD, "q_orange": PLASTIC, "q_cream": of(METAL, chips=.03), "q_brown": of(WOOD, tint=.8), "q_quilt": CLOTH, "q_iron": of(METAL, set="Rust", tint=.3, relief=.8), "q_leaf": of(PLASTIC, scratch=0),
    "q_wax": of(PLASTIC, scratch=.2), "q_white": of(PLASTER, set="X_Plaster13", size=2.4, chips=.05),
    # the farm
    "f_panel": of(PLASTIC, chips=.012, under=(.064, .034, .021), hands=.6), "f_resin": of(PLASTIC, wet=.60, scratch=1., relief=.4), "f_white": GLAZED, "f_grate": of(STEEL, relief=.5), "f_soil": of(LOOSE, wet=.35), "f_skin": of(FLESH, tint=.3), "f_flesh": of(FLESH, tint=.3, relief=.4), "f_muslin": of(CLOTH, size=.12, tint=.5),
    "f_hazard": of(METAL, chips=.10), "f_burlap": of(CLOTH, tint=.2, relief=.3), "f_plastic": PLASTIC, "f_strip": of(PLASTIC, scratch=.9), "f_dead": FLESH, "f_bone": of(CONCRETE, size=.6, relief=.5, tint=.5), "f_gut": FLESH, "f_frost": of(CONCRETE, size=.4, tint=.3), "f_smoked": of(FLESH, relief=1.4),
    "f_hair": of(CLOTH, relief=.6), "f_rot": of(FLESH, relief=1.3),
    # the archive
    "a_shutter": of(CONCRETE, tint=.4, relief=.35, hands=.6), "a_terrazzo": of(PLASTIC, wet=.44, scratch=1., relief=.3), "a_tile": GLAZED, "a_tread": of(STEEL, relief=.4), "a_bark": LOOSE, "a_litter": of(LOOSE, wet=.30), "a_road": of(LOOSE, set="X_FloorDirty", size=2.1, tint=.4, relief=.5, wet=.62), "a_verge": LOOSE, "a_vault": of(METAL, chips=.06), "a_leather": HIDE,
    "a_stone": of(CONCRETE, relief=1.6, size=1.1), "a_foam": of(CONCRETE, size=.4, tint=.4), "a_dead": of(CLOTH, relief=.4), "a_grass": LOOSE, "a_rag": of(CLOTH, size=.30, relief=1.4),
    # lockdown
    "l_slab": of(CONCRETE, set="X_Floor16", size=3.1, tint=1.1, relief=1.6, wet=.56, scratch=.5), "l_block": BLOCK, "l_olive": of(BLOCK, chips=.075, under=(.24, .235, .20)), "l_slatsteel": of(METAL, chips=.025, relief=.5), "l_lawn": LOOSE, "l_foam": of(LOOSE, relief=.2), "l_ply": of(TIMBER, relief=1.2), "l_pine": TIMBER, "l_night": CLOTH, "l_girder": of(METAL, chips=.10, set="X_Corroded27", size=1.3, tint=.7),
    "l_blade": of(PLASTIC, scratch=0), "l_leaf": of(PLASTIC, scratch=0), "l_yellow": of(METAL, chips=.09), "l_yellowpaint": of(CONCRETE, tint=.5, chips=.52, under=(.20, .19, .165), urough=.8), "l_whitepaint": of(CONCRETE, tint=.5, chips=.46, under=(.20, .19, .165), urough=.8), "l_drab": of(METAL, chips=.07, under=(.13, .125, .115)), "l_turbine": METAL, "l_doorsteel": of(METAL, chips=.07), "l_black": PLASTIC, "l_slate": of(CONCRETE, tint=.4, relief=.4),
    "l_horn": METAL, "l_cone": of(CLOTH, tint=.6), "l_zip": of(HIDE, relief=.6), "l_check": CLOTH, "l_cake": of(CONCRETE, size=.3, tint=.7), "l_paint_sky": PLASTIC, "l_paint_grass": PLASTIC, "l_doorgreen": of(WOOD, chips=.05),
}
# no pattern of its own any more: what it's made of has the joints in it. The colour's the old one's, on the wall
REPAINT = {"l_block": (.275, .264, .196), "l_olive": (.0512, .0651, .0315)}
MEAN = {"Block": (.193, .183, .161), "Glaze": (.80, .80, .80), "Paint": (.80, .80, .80), "Rust": (.103, .041, .017), "Concrete": (.213, .203, .182), "Cloth": (.634, .634, .634), "Wood": (.697, .645, .581), "Hide": (.757, .757, .757),
        "X_Plaster09": (.371, .325, .267), "X_Plaster06": (.353, .253, .170), "X_Plaster13": (.382, .325, .209), "X_Floor16": (.163, .131, .103), "X_FloorDirty": (.264, .215, .175), "X_Corroded27": (.070, .057, .045), "X_LinoTorn": (.243, .218, .196), "X_WallFresh": (.291, .285, .266)}
DRAWN = {"X_Corroded27": "Rust", "X_LinoTorn": "Glaze"}                    # what to have instead of a scan that isn't there (or else: Concrete)


# ------------------------------------------------------------------------------------------------ the pictures
def textures():
    if not eal.does_directory_exist(DST + "/Textures"):
        eal.make_directory(DST + "/Textures")
    TC = X.TextureCompressionSettings
    T = []
    for d, f in [(d, f) for d in (SRC, SCANS) if os.path.isdir(d) for f in sorted(os.listdir(d))]:
        had = os.path.join(X.Paths.convert_relative_path_to_full(X.Paths.project_content_dir()), DST.replace("/Game/", "", 1), "Textures", f[:-4] + ".uasset")
        if f.endswith(".png") and not (os.path.exists(had) and os.path.getmtime(had) > os.path.getmtime(os.path.join(d, f))):   # (unless it's in already: build_hospital_ue59.py's unchanged)
            t = X.AssetImportTask()
            for k, v in (("filename", os.path.join(d, f)), ("destination_path", DST + "/Textures"), ("destination_name", f[:-4]), ("automated", True), ("replace_existing", True), ("save", False)):
                t.set_editor_property(k, v)
            T.append(t)
    X.AssetToolsHelpers.get_asset_tools().import_asset_tasks(T)
    for t in T:
        n = str(t.get_editor_property("destination_name"))
        a = eal.load_asset(DST + "/Textures/" + n)
        if not a:
            X.log_error("[surfaces] no " + n)
            continue
        for k, v in (("virtual_texture_streaming", False), ("srgb", n.endswith("_C")), ("compression_settings", TC.TC_BC7)):
            a.set_editor_property(k, v)
        eal.save_loaded_asset(a)
    # everybody else's patterns: a size that can have smaller copies of itself, or they crawl with every step you take
    n = 0
    for w in ("Quarters/Textures/T_AH_Q_", "Farm/Textures/T_AH_F_", "Archive/Textures/T_AH_A_", "Lockdown/Textures/T_AH_L_"):
        folder = "/Game/AnomalyHunter/" + w.rsplit("/", 1)[0]
        for p in eal.list_assets(folder, False) if eal.does_directory_exist(folder) else []:
            a = eal.load_asset(p)
            if isinstance(a, X.Texture2D) and eal.does_asset_exist(DST + "/Textures/T_R_" + str(a.get_name()).split("_", 3)[-1]):
                try:
                    a.set_editor_property("power_of_two_mode", X.TexturePowerOfTwoSetting.STRETCH_TO_POWER_OF_TWO)
                    eal.save_loaded_asset(a)
                    n += 1
                except Exception as e:
                    X.log_warning("[surfaces] %s: %s" % (a.get_name(), e))
    log("%d pictures; %d patterns the right size" % (len(T), n))


def pic(n): return eal.load_asset(DST + "/Textures/" + n) if eal.does_asset_exist(DST + "/Textures/" + n) else None


def files(k):
    """the two pictures of what it's made of, and its average colour"""
    if k.startswith("X_") and not (pic("T_%s_C" % k) and pic("T_%s_R" % k)):
        k = DRAWN.get(k, "Concrete")
    n = "T_%s" % k if k.startswith("X_") else "T_S_" + k
    return pic(n + "_C"), pic(n + "_R"), MEAN[k]


# ------------------------------------------------------------------------------------------------ the masters
MASKS = """
// VC: r dirt, g rust, b blood as painted per vertex. S*: T_S_Grime at 5.9, 2.3 and .53 m (red wet, green grit, blue runs, alpha mould). L: where on the thing, from its own floor up (cm)
float wet = S0.r, mould = S0.a, runs = S1.b, med = S1.a, fine = S2.g, mixed = S1.r * .72 + S1.a * .28, up = step(-3., L.z), crack = 1. - Op;
float over = Flat * step(Nz, 0.);                                 // a ceiling
// how much there is hereabouts, and then where it's stuck: it breaks up at its edges, it doesn't fade out like spray
// big stains, small ones and clean wall between: all one size, it looks like leopard skin
float bits = saturate((.40 * mixed + .24 * fine + .12 * S0.g + .24 * mould - .5) * 1.7 + .5), here = lerp(.22, 1.55, smoothstep(.25, .80, Far.r * .6 + wet * .4));
float low = pow(saturate((70. - L.z) / 70.), 1.7) * up * (1. - Flat), hand = smoothstep(62., 98., L.z) * smoothstep(156., 118., L.z) * up * (1. - Flat);
float much = Grime * (.04 + .80 * VC.r * here + .40 * smoothstep(.55, 1., wet)) + LowDirt * low * .80 + Hands * hand * .45 * smoothstep(.4, .95, mould);
float k = .84 * (1. - exp(-1.45 * (much + crack * .30 * Grime)));                                    // never solid: however bad it is there's something showing through
float dirt = (smoothstep(.72 - k, 1.30 - k, bits) * k * .50 + smoothstep(.92 - k, 1.10 - k, bits) * .44 * smoothstep(.2, .8, mould * .5 + fine * .5)) * (.70 + .5 * fine);
// what ran down it. Nothing runs down a floor, and on a ceiling it comes through and dries in rings
float run = lerp((smoothstep(.72, .96, runs) * .95 + smoothstep(.35, 1., runs) * .16) * smoothstep(.35, .85, wet * .5 + mould * .5) * lerp(1., .55, fine), 0., Flat);
run = lerp(run, smoothstep(.58, .98, wet) * (.35 + .65 * bits), over);
dirt += run * .8 * Runs + crack * Grime * 1.05 * smoothstep(.05, .6, med * .6 + wet * .4) + Grime * (.05 + .12 * wet * wet);
float rust = smoothstep(.42, .82, VC.g + (med - .5) * .34 + (fine - .5) * .22) * RustOn;                                      // a stain first, and then what made it
float bled = VC.b * (1. - saturate(Spared));                                                                                  // no two of the same thing have been through the same
float blood = smoothstep(.40, .92, bled * .88 + (med - .5) * .52 + (fine - .5) * .62 + (runs - .5) * .30) * step(.02, bled);          // wiped, not poured: it's thin nearly everywhere
return float4(.93 * (1. - exp(-1.3 * dirt)), rust, blood, lerp(.94, 1.05, med) * lerp(.97, 1.03, fine));
"""
WEAR = """
// x: the paint's gone. y: the edge of what's left. z: water. w: damp, and less than nothing is what's crept out from under the paint
float up = step(-3., L.z), low = saturate(1. - L.z / 42.) * up * (1. - Flat), hand = smoothstep(62., 96., L.z) * smoothstep(152., 118., L.z) * up * (1. - Flat);
// an outside edge is where it's knocked: how fast the surface turns away, over how far that is (1 / the edge's radius, cm). Too small to see from here, it isn't there
float side2 = dot(Px, Px) + dot(Py, Py), bend = (dot(Nx, Px) + dot(Ny, Py)) / max(side2, 1e-4), knocked = smoothstep(.45, 1.7, bend) * smoothstep(.40, .10, sqrt(side2)) * Edge;
float w = Chips * lerp(.25, 2.0, smoothstep(.28, .82, S0.r)) * (1. + 1.7 * low + .5 * hand) + knocked * (.10 + .55 * smoothstep(.35, .75, S1.r * .5 + S0.r * .5)) * step(.0001, Chips);
w = saturate(w + VC.g * .35 * saturate(Chips * 20.)); float on = step(.0008, w);
float gone = smoothstep(w + .008, w - .008, Ch.r) * on, edge = exp(-pow((Ch.r - w) / .017, 2.)) * on;
float lies = S0.r * .58 + S1.r * .34 + (1. - Op) * .20, t = lerp(1.02, .48, Wet), wets = Flat * step(.001, Wet);
float crept = exp(-max(Ch.r - w, 0.) / lerp(.018, .085, S1.a)) * on * (1. - wets);
return float4(gone, edge, smoothstep(t, t + .045, lies) * wets, smoothstep(t - .17, t + .03, lies) * wets - crept);
"""


THIN = ("h_cloth", "h_gauze")                                                # light comes through these: a shape behind a curtain's a shape on it


def called(pattern):
    """a new name for every version, so nothing that's in use gets taken apart"""
    return "M_AH_Surface%s_%s" % ("Thin" if pattern == "thin" else "Pattern" if pattern else "", hashlib.md5((MASKS + WEAR + inspect.getsource(master)).encode()).hexdigest()[:6])


READY = {}


def get(H, pattern=False):
    """the master, made if there isn't one yet"""
    if pattern not in READY:
        if not (pic("T_S_Chip") and pic("T_S_Grime")):
            textures()
        READY[pattern] = master(H, pattern)
    return READY[pattern]


def master(H, pattern=False):
    """pattern: with a picture for its colour (Pattern, every Size metres): the quarters' wallpaper and carpets. H: build_hospital_ue59.py's own things"""
    g = H["G"](called(pattern))
    if g.same:
        return g.m
    H["put"](g.m, "used_with_nanite", True)
    thin, pattern = pattern == "thin", pattern is True
    if thin:
        H["put"](g.m, "shading_model", X.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
        H["put"](g.m, "two_sided", True)
    noise = H["tex"]("T_AH_GrimeNoise")
    LIN, COL = ST.SAMPLERTYPE_LINEAR_COLOR, ST.SAMPLERTYPE_COLOR
    wp = g.e("WorldPosition")
    here = g.e("TransformPosition", transform_source_type=X.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD, transform_type=X.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
    g.l(wp, here, "")
    # which way the surface faces decides which two world axes it's read along: runs always go down
    n = g.e("Abs")
    g.l(g.e("VertexNormalWS"), n, "")
    nx, ny, nz = g.mask(n, "r"), g.mask(n, "g"), g.mask(n, "b")
    def step(a, b):
        o = g.e("Saturate")
        g.l(g.mul(g.op("Subtract", a, b), 1000.), o, "")
        return o
    side, flat = step(nx, ny), step(nz, g.e("Constant", r=.72))
    m = g.mul(wp, .01)
    def pair(a, b): return g.op("AppendVector", g.mask(m, a), g.mask(m, b))
    uv = g.lerp(g.lerp(pair("r", "b"), pair("g", "b"), side), pair("r", "g"), flat)
    S = [(g.sample(g.mul(uv, k), pic("T_S_Grime") or noise, LIN), "RGBA") for k in (.17, .43, 1.9)]
    far = (g.sample(g.mul(uv, .047), pic("T_S_Grime") or noise, LIN), "RGBA")                                                    # which end of the building's worse
    still = [(g.sample(g.mul(uv, k), noise, LIN), "RGBA") for k in (.17, .43)]                                                  # smooth: water has an edge like that, dirt hasn't
    # its own picture and what goes with it; what it's made of; the paint
    tc = g.e("TextureCoordinate")
    def over(size):
        o = g.op("Divide", tc, size)
        return o
    sets = over(g.num("SetSize", 1))
    sc, sr = g.sample(sets, pic("T_S_Paint_C"), COL, "SetColour"), g.sample(sets, pic("T_S_Paint_R"), LIN, "SetRelief")
    ch = (g.sample(over(g.num("ChipSize", 2)), pic("T_S_Chip"), LIN, "Chip"), "RGBA")
    if pattern:
        ps = over(g.num("Size", 1))
        pat, pr = g.sample(ps, H["tex"](None), COL, "Pattern"), g.sample(ps, pic("T_R_Wood"), LIN, "PatternRelief")
        colour = g.op("Multiply", (pat, "RGB"), g.mask(g.vec("Colour", (.6, .6, .6)), "rgb"))
        P = dict(Pr=(pr, "RGBA"), Deep=g.num("Deep", 1))
        op = g.code("return S.a * P.a;", dict(S=(sr, "RGBA"), P=(pr, "RGBA")), 1)
    else:
        colour, P = g.vec("Colour", (.5, .5, .5)), {}
        op = g.code("return S.a;", dict(S=(sr, "RGBA")), 1)
    # real tiles, one mesh each: fired in batches, so no two the same, and the glaze is thin at the edges
    each = g.code("""if (Size.x < 1.) return float4(1., 1., 1., 1.);
float2 p = lerp(L.xz, L.xy, Flat) / Size, id = floor(p), f = frac(p); float3 s = float3(id, dot(round(At / 10.), float3(1.3, 7.1, 3.7)));
float3 h = frac(sin(float3(dot(s, float3(12.99, 78.23, 37.72)), dot(s, float3(39.35, 11.14, 83.16)), dot(s, float3(73.16, 52.24, 9.15)))) * 43758.55);
float2 e = min(f, 1. - f); float pool = pow(saturate(min(e.x, e.y) / .22), .6);
float t = (1. + .20 * (h.x - .5) + .07 * step(.93, h.y) - .16 * step(.955, h.z)) * (.88 + .12 * pool + .10 * (S2.r - .5) * .6 + .05 * (S2.a - .5));
return float4(t * (1. + (h.y - .5) * float3(.050, .004, -.085)), lerp(.75, 1.5, h.z));""", dict(Size=g.mask(g.vec("Each", (0, 0, 0)), "rg"), L=here, Flat=flat, At=g.e("ObjectPositionWS"), S2=S[2]), 4)
    vc, wet, chips = g.e("VertexColor"), g.num("Wet", 0), g.num("Chips", 0)
    bends = dict(Edge=g.num("Edge", 1))
    for k, of_ in (("N", g.e("VertexNormalWS")), ("P", wp)):
        for q, d in (("x", "DDX"), ("y", "DDY")):
            o = g.e(d)
            g.l(of_, o, "")
            bends[k + q] = o
    M = g.code(MASKS, dict(Flat=flat, Nz=g.mask(g.e("VertexNormalWS"), "b"), VC=vc, L=here, Op=op, Grime=g.num("Grime", 1), Runs=g.num("Runs", 1), LowDirt=g.num("LowDirt", 0), RustOn=g.num("RustOn", 0), Hands=g.num("Hands", 0), Spared=g.e("ScalarParameter", parameter_name="Spared", default_value=0., use_custom_primitive_data=True, primitive_data_index=0), S0=S[0], S1=S[1], S2=S[2], Far=far), 4)
    K = g.code(WEAR, dict(Flat=flat, VC=vc, L=here, Op=op, Chips=chips, Wet=wet, Ch=ch, S0=still[0], S1=still[1], **bends), 4)
    scratch = g.num("Scratch", 0)
    # what settles on whatever faces up, off the floor: thick where nobody's been, wiped where somebody has, and none where it's wet
    dust = g.code("""float up = smoothstep(.62, .95, N.z) * smoothstep(7., 22., L.z);
float lies = up * Dust * lerp(.35, 1., smoothstep(.22, .70, S1.r * .55 + S0.a * .45)) * (.80 + .35 * S2.g);
float wiped = smoothstep(.60, .72, S0.g * .35 + S1.a * .65) * .75;
return saturate(lies * (1. - wiped) * (1. - saturate(K.w)) * (1. - K.z) * (1. - M.b));""", dict(N=g.e("VertexNormalWS"), L=here, S0=S[0], S1=S[1], S2=S[2], K=K, M=M, Dust=g.num("Dust", .8)), 1)
    lost = "float lost = smoothstep(.80, .92, Pr.b);" if pattern else "float lost = 0.;"                                      # a tile that isn't there any more
    base = g.code("""%s float gone = max(K.x, lost);
float3 set = Sc / max(Mean.rgb, .001);
float3 c = lerp(Colour.rgb * Each.rgb * lerp(1., set, Tint), Under.rgb * lerp(1., set, .8) * lerp(.50, 1.55, S2.g * .45 + S1.a * .55), gone) * M.a;
c = lerp(c, c * .42, (1. - Op) * .85);
c = lerp(c, c * 1.55 + .010, saturate(Ch.a * Scratch * .55 + K.y * .30) * (1. - gone));                                       // scratches, and the lip of what paint's left
c *= lerp(1., lerp(float3(.58, .36, .22), 1., 1. - Creep), saturate(-K.w) * (1. - gone) * smoothstep(.15, .75, S1.b * .5 + S2.g * .5));             // rust gets out from under paint, and into it
c = lerp(c, Film.rgb * 1.3 * lerp(.45, 1.35, S2.g * .45 + S0.a * .55), M.r);
c = lerp(c, lerp(lerp(c, float3(.135, .066, .033), .62), lerp(float3(.026, .013, .0085), float3(.105, .049, .023), S2.g * S1.a * 1.6), smoothstep(.30, .88, M.g)), smoothstep(0., .40, M.g));
c = lerp(c, lerp(c * float3(.46, .115, .070) + float3(.004, .0008, .0004), lerp(float3(.0095, .0030, .0021), float3(.034, .0085, .0045), smoothstep(.45, .95, S1.a)), smoothstep(.35, .98, M.b)), smoothstep(0., .30, M.b));     // thin, and then thick
c = lerp(c, float3(.150, .134, .112) * lerp(.80, 1.18, S2.g), Settled * .80);
return c * lerp(1., .50, max(saturate(K.w) * .85, K.z));""" % lost, dict(Settled=dust, Creep=g.num("Creep", 0), Each=each, K=K, M=M, Colour=colour, Sc=(sc, "RGB"), Mean=g.vec("SetMean", (.8, .8, .8)), Tint=g.num("Tint", .7), Under=g.vec("Under", (.064, .034, .021)), Op=op, Ch=ch, Scratch=scratch, Film=g.vec("Film", (.085, .07, .048)),
                                                           S0=S[0], S1=S[1], S2=S[2], **({"Pr": P["Pr"]} if pattern else {})), 3)
    rough = g.code("""%s float gone = max(K.x, lost), own = lerp(1., Sr.b * 2., Gloss);
float r = lerp(Rough * Each.a * lerp(.85, 1.3, S1.a) * own%s, URough * lerp(1., own, .5), gone);
r = lerp(r, r + .20, Ch.a * Scratch); r = lerp(r, .84, M.r); r = lerp(r, .97, saturate(Settled * 1.4)); r = lerp(r, .93, M.g); r = lerp(r, lerp(.40, .86, smoothstep(.3, .8, S1.r)), M.b * .8);
return saturate(lerp(lerp(r, .30, saturate(K.w) * .80), .035, K.z));""" % (lost, " * lerp(1., Pr.b * 2., .9)" if pattern else ""), dict(Settled=dust, K=K, M=M, Each=each, Rough=g.num("Rough", .5), URough=g.num("UnderRough", .86), Sr=(sr, "RGBA"), Gloss=g.num("Gloss", .8), Ch=ch, Scratch=scratch, S1=S[1],
                                                                                                                           **({"Pr": P["Pr"]} if pattern else {})), 1)
    metal = g.code("return lerp(Metal, UMetal, K.x) * (1. - .75 * M.r) * (1. - M.g) * (1. - M.b) * (1. - K.z) * (1. - Settled);", dict(Settled=dust, K=K, M=M, Metal=g.num("Metal", 0), UMetal=g.num("UnderMetal", 0)), 1)
    nrm = g.code("""float2 n = (Sr.rg * 2. - 1.) * Relief%s + (Ch.gb * 2. - 1.) * K.y * .62;
n *= (1. - .97 * K.z) * (1. - .35 * saturate(K.w)) * (1. - .45 * M.r); float s = dot(n, n); n *= s > .90 ? sqrt(.90 / s) : 1.; return float3(n, sqrt(1. - min(s, .90)));""" % (" + (Pr.rg * 2. - 1.) * Deep" if pattern else ""), dict(K=K, M=M, Sr=(sr, "RGBA"), Relief=g.num("Relief", 1), Ch=ch, **P), 3)
    if thin:
        g.out(g.code("return B * lerp(.75, .30, M.r) * (1. - .8 * M.b);", dict(B=base, M=M), 3), "SUBSURFACE_COLOR")
    ao = g.code("return lerp(1., Op, .8) * lerp(1., 1., K.z);", dict(Op=op, K=K), 1)
    g.num("Pits", .3)
    for a, p in ((base, "BASE_COLOR"), (rough, "ROUGHNESS"), (metal, "METALLIC"), (nrm, "NORMAL"), (ao, "AMBIENT_OCCLUSION")):
        g.out(a, p)
    return g.done()


# ------------------------------------------------------------------------------------------------ and who wears what
def slot(name):
    """MI_AH_Hosp_tile -> h_tile, MI_AH_l_block -> l_block"""
    return "h_" + name[11:] if name.startswith("MI_AH_Hosp_") else name[6:] if name.startswith("MI_AH_") else ""


def parent(H, name, was):
    """some don't need their old picture any more"""
    if slot(name) in REPAINT and was and "SurfacePattern" in str(was.get_name()):
        return get(H, False)
    if slot(name) in THIN and was and "SurfacePattern" not in str(was.get_name()):
        return get(H, "thin")
    return was


def dress(mi, name, texs):
    """what that look's made of, as well as what it's told already"""
    s = slot(name)
    k = SURF.get(s)
    if not k:
        return
    num = lambda n, v: mel.set_material_instance_scalar_parameter_value(mi, n, float(v))
    vec = lambda n, v: mel.set_material_instance_vector_parameter_value(mi, n, X.LinearColor(v[0], v[1], v[2], 1))
    for n, v in (("SetSize", k["size"]), ("Tint", k["tint"]), ("Relief", k["relief"]), ("Gloss", k["gloss"]), ("Chips", k["chips"]), ("UnderRough", k["urough"]), ("UnderMetal", k["umetal"]), ("Scratch", k["scratch"]), ("Wet", k["wet"]), ("Hands", k["hands"]), ("Deep", k["deep"]), ("Creep", k["creep"])):
        num(n, v)
    vec("Under", k["under"])
    vec("Each", tuple(k["each"]) + (0.,))
    sc, sr, mean = files(k["set"])
    vec("SetMean", mean)
    if s in REPAINT:
        vec("Colour", REPAINT[s])
    for n, t in (("SetColour", sc), ("SetRelief", sr)):
        if t:
            mel.set_material_instance_texture_parameter_value(mi, n, t)
    p = (texs or {}).get("Pattern")
    if p:
        r = pic("T_R_" + str(p.get_name()).split("_", 3)[-1])
        if r:
            mel.set_material_instance_texture_parameter_value(mi, "PatternRelief", r)
        else:
            num("Deep", 0)
            X.log_warning("[surfaces] nothing to feel on %s" % p.get_name())


def everybody():
    """every floor that's been built, again"""
    import runpy
    was = list(sys.argv)
    for f, need in (("build_hospital_ue59", "Hospital"), ("build_quarters_ue59", "Quarters"), ("build_farm_ue59", "Farm"), ("build_archive_ue59", "Archive"), ("build_lockdown_ue59", "Lockdown")):
        if eal.does_directory_exist("/Game/AnomalyHunter/%s/Materials" % need):
            sys.argv = ["x", "looks"]
            runpy.run_path(os.path.join(PROJECT, "Tools", f + ".py"), run_name="x")
    sys.argv = was


if __name__ in ("__main__", "x"):
    a = sys.argv[1:]
    if not a or "textures" in a:
        textures()
    if not a or "looks" in a:
        everybody()
    log("finished")
