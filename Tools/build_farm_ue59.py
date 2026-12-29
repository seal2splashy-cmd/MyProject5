"""
build_farm_ue59.py - run INSIDE the Unreal Editor 5.9, after build_hospital_ue59.py and build_quarters_ue59.py have each been run once:
    py "C:/UE5Projects/MyProject5/Tools/build_farm_ue59.py"            everything
    py ".../build_farm_ue59.py" map | looks | meshes [SM_AH_F_Rack ...] | things | join
Imports Assets/Farm and Assets/Textures/Farm into /Game/AnomalyHunter/Farm and builds /Game/Maps/AH_Farm from Tools/farm_layout.py.
things: the models that aren't in the repo (Saved/dev/farm: the hanging meat, the heart and ear plants, the roots). Without them there are stand-ins.
join: the quarters' lift comes here. Only replaces its own actors.
"""
import importlib
import math
import os
import sys

import unreal

X = unreal
PROJECT = X.Paths.convert_relative_path_to_full(X.Paths.project_dir())
HERE = os.path.dirname(os.path.abspath(__file__)) if "__file__" in globals() else os.path.join(PROJECT, "Tools")
sys.path.insert(0, os.path.join(PROJECT, "Tools"))
sys.path.insert(0, HERE)
import farm_plan as P
import farm_layout as Y
for _m in (P, Y):
    importlib.reload(_m)

# the hospital's material builder and helpers, without running it
_src = os.path.join(PROJECT, "Tools", "build_hospital_ue59.py")
_text = open(_src, encoding="utf-8").read().rstrip()
assert _text.endswith("main()")
H = {"__name__": "hospital", "__file__": _src}
exec(compile(_text[:-len("main()")], _src, "exec"), H)

HOSP = H["DST"]
QUART = "/Game/AnomalyHunter/Quarters"
DST = "/Game/AnomalyHunter/Farm"
MAP = "/Game/Maps/AH_Farm"
TAG = "AH_Farm"
SRC = os.path.join(PROJECT, "Assets", "Farm")
TEX = os.path.join(PROJECT, "Assets", "Textures", "Farm")
DEV = os.path.join(PROJECT, "Saved", "dev", "farm")
THINGS = ("Meat", "Root", "HeartPlant", "EarPlant")
eal, mel, put, err, folder, import_file, world, G, ST, MP, tex = (H[k] for k in ("eal", "mel", "put", "err", "folder", "import_file", "world", "G", "ST", "MP", "tex"))
TC = X.TextureCompressionSettings
def log(m): X.log("[farm] " + m)


def here(f, *a):
    """one of the hospital's, into this floor's folder"""
    H["DST"] = DST
    try:
        folder(DST + "/Materials")
        return f(*a)
    finally:
        H["DST"] = HOSP


def picture(path, name, kind="bc", most=0):
    import_file(path, DST + "/Textures", name)
    t = eal.load_asset(DST + "/Textures/" + name)
    put(t, "virtual_texture_streaming", False)
    t.set_editor_property("srgb", kind == "bc")
    t.set_editor_property("compression_settings", {"bc": TC.TC_BC7, "n": TC.TC_NORMALMAP, "orm": TC.TC_MASKS}[kind])
    if kind == "n":
        put(t, "flip_green_channel", True)
    if most:
        put(t, "max_texture_size", most)
    eal.save_loaded_asset(t)
    return t


def ftex(n): return eal.load_asset(DST + "/Textures/T_AH_F_" + n) if n else tex(None)


SWAY = """// where it grows, how awake it is, and which way you are
float3 d = WP - Base; float h = saturate(d.z / Tall); float b = h * h;
float3 to = You.xyz - Base; float far = length(to.xy); float2 way = to.xy / max(far, 1.);
float up = saturate(Wake * 1.6 - .6);
float reach = up * smoothstep(300., 110., far);
float t = T * (1.1 + .9 * Seed) + Seed * 41.;
float2 off = float2(sin(t), cos(t * .83 + 1.7)) * (1.1 + 3.4 * Wake) * b * Loose;
off += float2(sin(t * 6.1 + d.z * .11), cos(t * 5.3 + d.z * .13)) * .9 * reach * h * Loose;
off += way * reach * b * min(far * .42, Tall * .52) * Reaches;
float limp = 1. - saturate(Wake * 3.2); float a = Seed * 6.283;
off += float2(cos(a), sin(a)) * limp * b * Tall * .34 * Loose;
float drop = dot(off, off) / (2. * Tall) + limp * h * Tall * .05;
float pulse = Beat * pow(saturate(1. - Since * 2.6), 2.) * smoothstep(.40, .62, h);
return float3(off, -drop) + N * pulse;"""


def crop(name, skin):
    """what grows. skin: our own hands (one texture); else a model with its own three"""
    g = here(G, name)
    for k in ("used_with_nanite", "used_with_instanced_static_meshes"):
        put(g.m, k, True)
    put(g.m, "shading_model", X.MaterialShadingModel.MSM_SUBSURFACE)
    put(g.m, "two_sided", True)
    if skin:
        c = g.sample(g.e("TextureCoordinate", u_tiling=2., v_tiling=2.), ftex("Skin"), ST.SAMPLERTYPE_COLOR, "bc")
        n = g.sample(g.e("TextureCoordinate", u_tiling=5., v_tiling=5.), tex("T_AH_Pitted_N"), ST.SAMPLERTYPE_NORMAL)
        base = g.code("return C * float3(.80, .70, .66);", dict(C=(c, "RGB")), 3)
        rough = g.code("return lerp(.30, .52, C.g);", dict(C=(c, "RGB")), 1)
        nrm = g.code("return normalize(float3(N.xy * .35, N.z));", dict(N=(n, "RGB")), 3)
    else:
        first = "T_X_" + skin_of(name)
        c = g.sample(None, eal.load_asset("%s/Textures/%s_bc" % (DST, first)), ST.SAMPLERTYPE_COLOR, "bc")
        n = g.sample(None, eal.load_asset("%s/Textures/%s_n" % (DST, first)), ST.SAMPLERTYPE_NORMAL, "n")
        o = g.sample(None, eal.load_asset("%s/Textures/%s_orm" % (DST, first)), ST.SAMPLERTYPE_MASKS, "orm")
        base = g.code("return C;", dict(C=(c, "RGB")), 3)
        rough = g.code("return saturate(O.g * .85);", dict(O=(o, "RGB")), 1)
        nrm = (n, "RGB")
    g.out(base, "BASE_COLOR")
    g.out(rough, "ROUGHNESS")
    g.out(nrm, "NORMAL")
    # the lamps come through it
    g.out(g.code("return B * float3(.9, .22, .16) + float3(.05, .004, .003);", dict(B=base), 3), "SUBSURFACE_COLOR")
    g.out(g.e("Constant", r=.72), "OPACITY")
    data = [g.e("PerInstanceCustomData", data_index=i, const_default_value=v) for i, v in enumerate((.36, .5, 0., 0., 0.))]
    wp = g.e("WorldPosition")
    put(wp, "world_position_shader_offset", X.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    at = g.code("return float3(A, B, C);", dict(A=data[2], B=data[3], C=data[4]), 3)
    g.out(g.code(SWAY, dict(WP=wp, Base=at, Wake=data[0], Seed=data[1], T=g.e("Time"), You=g.vec("You", (0., 0., 1.e6)), Tall=g.num("Tall", 78.), Loose=g.num("Loose", 1.), Reaches=g.num("Reaches", 1.), Beat=g.num("Beat", 0.), Since=g.num("Since", 1.), N=g.e("VertexNormalWS")), 3), "WORLD_POSITION_OFFSET")
    return g.done()


def skin_of(name): return "HeartPlant"


def thing_master():
    g = here(G, "M_AH_F_Thing")
    for k in ("used_with_nanite", "used_with_instanced_static_meshes"):
        put(g.m, k, True)
    put(g.m, "two_sided", True)
    c = g.sample(None, eal.load_asset(DST + "/Textures/T_X_Meat_bc"), ST.SAMPLERTYPE_COLOR, "bc")
    n = g.sample(None, eal.load_asset(DST + "/Textures/T_X_Meat_n"), ST.SAMPLERTYPE_NORMAL, "n")
    o = g.sample(None, eal.load_asset(DST + "/Textures/T_X_Meat_orm"), ST.SAMPLERTYPE_MASKS, "orm")
    g.out(g.code("return C * Tint.rgb;", dict(C=(c, "RGB"), Tint=g.vec("Tint", (1., 1., 1.))), 3), "BASE_COLOR")
    g.out(g.code("return saturate(O.g * Rough);", dict(O=(o, "RGB"), Rough=g.num("Rough", .9)), 1), "ROUGHNESS")
    g.out((n, "RGB"), "NORMAL")
    return g.done()


def flame():
    noise = tex("T_AH_GrimeNoise")
    g = here(G, "M_AH_F_Flame")
    for k, v in (("blend_mode", X.BlendMode.BLEND_ADDITIVE), ("shading_model", X.MaterialShadingModel.MSM_UNLIT), ("two_sided", True)):
        put(g.m, k, v)
    wp, op, t, uv, level = g.e("WorldPosition"), g.e("ObjectPositionWS"), g.e("Time"), g.e("TextureCoordinate"), g.num("Level", 1.)
    HEAD = "float s = frac(dot(O.xy, float2(.0137, .0091))); float v = saturate((P.z - O.z) / 170. + .5) / max(L, .05);"
    def licks(kx, ky, sp):
        return (g.sample(g.mask(g.code(HEAD + "return float3(U.x * %f + s * 7.3, v * %f - T * %f + s * 3.1, 0.);" % (kx, ky, sp), dict(P=wp, O=op, T=t, U=uv, L=level), 3), "rg"), noise, ST.SAMPLERTYPE_LINEAR_COLOR), "RGBA")
    k = g.code(HEAD + """float n1 = A.a - .5, n2 = B.r - .5; float x = (U.x - .5) * 2. + n1 * 1.1 * v;
float body = saturate(1. - abs(x) / lerp(.62, .10, pow(saturate(v), .7)));
float a = smoothstep(.12, .75, body * (1.2 - v) + n2 * (.35 + .9 * v)) * saturate(v * 9.) * saturate((1. - v) * 2.5);
float3 c = lerp(float3(1., .16, .02), float3(1., .58, .18), a * a); c = lerp(float3(.06, .16, 1.) * .5, c, smoothstep(.02, .17, v));
return c * a * Bright;""", dict(P=wp, O=op, U=uv, L=level, A=licks(.35, .30, .62), B=licks(.8, .55, 1.15), Bright=g.num("Bright", 16.)), 3)
    g.out(k, "EMISSIVE_COLOR")
    return g.done()


def cold():
    noise = tex("T_AH_GrimeNoise")
    g = here(G, "M_AH_F_Cold")
    for k, v in (("blend_mode", X.BlendMode.BLEND_TRANSLUCENT), ("translucency_lighting_mode", X.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL), ("two_sided", True)):
        put(g.m, k, v)
    wp, t, noz = g.e("WorldPosition"), g.e("Time"), g.vec("Nozzle", (0., 0., 0.))
    def blow(k, s):
        uv = g.code("float3 d = P - O.xyz; float l = length(d); float3 n = d / max(l, 1.); return float3((n.x - n.y) * %f + n.z * 1.7, l * %f - T * %f, 0.);" % (k, .0021 * k, s), dict(P=wp, O=noz, T=t), 3)
        return (g.sample(g.mask(uv, "rg"), noise, ST.SAMPLERTYPE_LINEAR_COLOR), "RGBA")
    f = g.e("Fresnel", exponent=1.2, base_reflect_fraction=0.)
    a = g.code("""float d = length(P - O.xyz) / Long; float n = A.a * .6 + B.r * .6;
return saturate(pow(saturate(1. - F), 2.4) * smoothstep(0., .05, d) * pow(saturate(1. - d), 1.1) * smoothstep(-.05, .8, n + .35 * (1. - d)) * .8) * Level;""", dict(P=wp, O=noz, Long=g.num("Long", 430.), Level=g.num("Level", 0.), A=blow(1.3, 1.9), B=blow(2.9, 3.1), F=f), 1)
    g.out(g.code("return float3(.86, .92, 1.);", {}, 3), "BASE_COLOR")
    g.out(g.code("return float3(.55, .75, 1.) * .9;", {}, 3), "EMISSIVE_COLOR")
    fade = g.e("DepthFade", fade_distance_default=40.)
    ok = mel.connect_material_expressions(a, "", fade, "Opacity") or mel.connect_material_expressions(a, "", fade, "InOpacity")
    g.out(fade if ok else a, "OPACITY")
    return g.done()


def frost():
    g = here(G, "M_AH_F_Frost")
    for k, v in (("blend_mode", X.BlendMode.BLEND_TRANSLUCENT), ("translucency_lighting_mode", X.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING), ("used_with_skeletal_mesh", True)):
        put(g.m, k, v)
    n = g.sample(g.e("TextureCoordinate", u_tiling=3., v_tiling=3.), tex("T_AH_GrimeNoise"), ST.SAMPLERTYPE_LINEAR_COLOR)
    f = g.e("Fresnel", exponent=2.2, base_reflect_fraction=.05)
    g.out(g.code("return lerp(float3(.55, .66, .76), float3(.90, .94, .97), N.a);", dict(N=(n, "RGBA")), 3), "BASE_COLOR")
    g.out(g.code("return saturate(.24 + .55 * smoothstep(.35, .8, N.a) + .45 * F);", dict(N=(n, "RGBA"), F=f), 1), "OPACITY")
    g.out(g.code("return lerp(.75, .35, N.g);", dict(N=(n, "RGBA")), 1), "ROUGHNESS")
    return g.done()


def looks():
    folder(DST + "/Textures")
    for f in sorted(os.listdir(TEX)):
        if f.endswith(".png"):
            picture(os.path.join(TEX, f), "T_AH_F_" + f[:-4])
    pat, plain, pic = (eal.load_asset(HOSP + "/Materials/" + k) for k in ("M_AH_HospitalPattern", "M_AH_Hospital", "M_AH_HospitalPicture"))
    if not pat:
        err("run build_quarters_ue59.py first: there's no M_AH_HospitalPattern")
        return
    for k, (t, size, c, me, ro, gr, ru, lo, rs, fi, pi) in Y.LOOKS.items():
        n = dict(Metal=me, Rough=ro, Grime=gr, Runs=ru, LowDirt=lo, RustOn=rs, Pits=pi)
        if t:
            n["Size"] = size
        here(H["instance"], "MI_AH_" + k, pat if t else plain, n, dict(Colour=c, Film=fi), dict(Pattern=ftex(t)) if t else None)
    for k, (t, gl, pa, ro, ti) in Y.PICTURES.items():
        here(H["instance"], "MI_AH_" + k, pic, dict(Glow=gl, Paint=pa, Rough=ro), dict(Tint=ti), dict(Picture=ftex(t)))
    here(H["instance"], "MI_AH_f_hands", crop("M_AH_F_CropSkin", True), dict(Tall=78., Loose=1., Reaches=1.))
    flame()
    cold()
    frost()
    log("materials done")


def static(path, name, slots, nanite=True, cards=0):
    """one FBX, with its looks on"""
    o = X.FbxImportUI()
    for k, v in (("import_mesh", True), ("import_as_skeletal", False), ("mesh_type_to_import", X.FBXImportType.FBXIT_STATIC_MESH), ("import_materials", False), ("import_textures", False)):
        put(o, k, v)
    d = o.get_editor_property("static_mesh_import_data")
    for k, v in (("combine_meshes", True), ("generate_lightmap_u_vs", False), ("auto_generate_collision", False), ("normal_import_method", X.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS), ("vertex_color_import_option", X.VertexColorImportOption.REPLACE)):
        put(d, k, v)
    import_file(path, DST + "/Meshes", name, o)
    m = eal.load_asset(DST + "/Meshes/" + name)
    if not isinstance(m, X.StaticMesh):
        err(name + " didn't turn into a mesh")
        return
    for i, s in enumerate(m.get_editor_property("static_materials")):
        slot = str(s.get_editor_property("material_slot_name")).split(".")[0]
        mi = slots(slot)
        if mi:
            m.set_material(i, mi)
        else:
            err("%s: no look for slot '%s'" % (name, slot))
    ns = m.get_editor_property("nanite_settings")
    put(ns, "enabled", nanite)
    m.set_editor_property("nanite_settings", ns)
    b = m.get_editor_property("body_setup")
    if b:
        put(b, "collision_trace_flag", X.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE, True)
    if cards:                                                                       # whole rooms in one piece: Lumen wants more than twelve pictures of one
        sub = X.get_editor_subsystem(X.StaticMeshEditorSubsystem)
        try:
            q = sub.get_lod_build_settings(m, 0)
            q.set_editor_property("max_lumen_mesh_cards", cards)
            sub.set_lod_build_settings(m, 0, q)
        except Exception as e:
            err("%s: lumen cards: %s" % (name, e))
    eal.save_loaded_asset(m)


def look(slot):
    return eal.load_asset("%s/Materials/MI_AH_%s" % (DST if slot.startswith("f_") else QUART, slot)) if slot.startswith(("f_", "q_")) else H["look"](slot)


def meshes(only=()):
    folder(DST + "/Meshes")
    names = [f[:-4] for f in sorted(os.listdir(SRC)) if f.endswith(".fbx") and (not only or f[:-4] in only)]
    hands = eal.load_asset(DST + "/Materials/MI_AH_f_hands")
    with X.ScopedSlowTask(len(names), "Farm meshes") as task:
        for n in names:
            task.enter_progress_frame(1, n)
            short = n[8:]
            static(os.path.join(SRC, n + ".fbx"), n, (lambda s: hands if s == "f_skin" else look(s)) if short.startswith("G_") else look, short not in Y.NOT_NANITE, 32 if short.startswith("Room_") else 0)
    log("%d meshes" % len(names))


def things():
    """the ones that aren't ours to give away"""
    if not os.path.isdir(DEV):
        log("no Saved/dev/farm: stand-ins it is")
        return
    folder(DST + "/Textures")
    folder(DST + "/Meshes")
    have = [n for n in THINGS if os.path.exists(os.path.join(DEV, "SM_AH_F_X_%s.fbx" % n))]
    for n in have:
        for k, e in (("bc", ".jpg"), ("n", ".png"), ("orm", ".png")):
            picture(os.path.join(DEV, "T_X_%s_%s%s" % (n, k, e)), "T_X_%s_%s" % (n, k), k, 4096 if n in ("Meat", "Root") else 2048)
    grows, still = crop("M_AH_F_Crop", False), thing_master()
    HOW = dict(HeartPlant=(grows, dict(Tall=80., Loose=.45, Reaches=.45, Beat=2.6)), EarPlant=(grows, dict(Tall=50., Loose=.55, Reaches=.6)), Meat=(still, dict(Rough=.8)), Root=(still, dict(Rough=.9)))
    for n in have:
        mi = here(H["instance"], "MI_AH_X_" + n, HOW[n][0], HOW[n][1], None, {k: eal.load_asset("%s/Textures/T_X_%s_%s" % (DST, n, k)) for k in ("bc", "n", "orm")})
        static(os.path.join(DEV, "SM_AH_F_X_%s.fbx" % n), "SM_AH_F_X_" + n, lambda s, mi=mi: mi)
    log("things: " + ", ".join(have))


NO_COLLISION = ("LampBar", "LampRing", "Sign", "Rail", "Fan", "Strips", "x:Root", "h:speaker", "h:ceilinglight", "Jars")


def mesh(n):
    if n.startswith("h:"):
        return eal.load_asset(HOSP + "/Meshes/SM_AH_" + H["MESH"][n[2:]])
    if n.startswith("q:"):
        return eal.load_asset(QUART + "/Meshes/SM_AH_Q_" + n[2:])
    if n.startswith("x:"):
        p = DST + "/Meshes/SM_AH_F_X_" + n[2:]
        return eal.load_asset(p) if eal.does_asset_exist(p) else eal.load_asset(DST + "/Meshes/SM_AH_F_" + Y.STAND_IN[n]) if n in Y.STAND_IN else None
    return eal.load_asset(DST + "/Meshes/SM_AH_F_" + n)


# light enough to walk into and push out of the way: how many hulls, kg, on wheels?
LOOSE = {"h:chair": (6, 6., False), "h:chair_down": (6, 6., False), "q:Bin": (1, 9., False), "h:trolley": (5, 24., True), "h:trolley_empty": (5, 18., True), "h:wheelchair": (6, 19., True), "q:LaundryTrolley": (4, 26., True), "h:low_table": (5, 13., False)}


def castors():
    p = DST + "/Materials/PM_AH_Castors"
    if eal.does_asset_exist(p):
        return eal.load_asset(p)
    m = X.AssetToolsHelpers.get_asset_tools().create_asset("PM_AH_Castors", DST + "/Materials", X.PhysicalMaterial, X.PhysicalMaterialFactoryNew())
    put(m, "friction", .12)
    put(m, "static_friction", .12, True)
    put(m, "override_friction_combine_mode", True, True)
    put(m, "friction_combine_mode", X.FrictionCombineMode.MIN, True)
    eal.save_loaded_asset(m)
    return m


def loose_mesh(n):
    """a copy of it that physics can throw about: the others' collision is every triangle, which can't move"""
    p = "%s/Meshes/SM_AH_F_L_%s" % (DST, n[2:])
    if eal.does_asset_exist(p):
        return eal.load_asset(p)
    m = eal.duplicate_asset(mesh(n).get_path_name().split(".")[0], p)
    if not m:
        err("couldn't copy " + n)
        return None
    sub = X.get_editor_subsystem(X.StaticMeshEditorSubsystem)
    if not sub.set_convex_decomposition_collisions(m, LOOSE[n][0], 18, 100000):
        err("no hulls for " + n)
        sub.add_simple_collisions(m, X.ScriptingCollisionShapeType.BOX)
    put(m.get_editor_property("body_setup"), "collision_trace_flag", X.CollisionTraceFlag.CTF_USE_DEFAULT, True)
    eal.save_loaded_asset(m)
    return m


def join():
    """up from the quarters"""
    q = "/Game/Maps/AH_Quarters"
    les, sub = X.get_editor_subsystem(X.LevelEditorSubsystem), X.get_editor_subsystem(X.EditorActorSubsystem)
    if not eal.does_asset_exist(q):
        err("no quarters to join it to")
        return
    les.load_level(q)
    for a in sub.get_all_level_actors():
        if a.get_actor_label() == "Lift_Departures":
            a.set_editor_property("next_level", X.Name(MAP))
            les.save_current_level()
            log("the quarters' lift comes here now")
            return
    err("the quarters have no Lift_Departures")


def level():
    les, sub = X.get_editor_subsystem(X.LevelEditorSubsystem), X.get_editor_subsystem(X.EditorActorSubsystem)
    if eal.does_asset_exist(MAP):
        les.load_level(MAP)
        for a in sub.get_all_level_actors():
            if TAG in [str(t) for t in a.get_editor_property("tags")]:
                sub.destroy_actor(a)
    else:
        les.new_level(MAP)

    def spawn(cls, loc, label, pitch=0., yaw=0., tags=(), group="Rooms"):
        a = sub.spawn_actor_from_class(cls, loc, X.Rotator(pitch=pitch, yaw=yaw, roll=0.))
        if a:
            a.set_editor_property("tags", [X.Name(t) for t in (TAG,) + tuple(tags)])
            a.set_actor_label(label)
            a.set_folder_path(X.Name("Farm/" + group))
        return a
    def cls(n):
        c = X.load_class(None, "/Script/MyProject5." + n)
        if not c:
            err("build the C++ first: %s is missing" % n)
        return c
    def again(a, loc):                                                               # so its construction script sees what was set
        if hasattr(a, "rerun_construction_scripts"):
            a.rerun_construction_scripts()
        else:
            a.set_actor_location(loc + X.Vector(0, 0, .05), False, False)

    cache, n = {}, 0
    for p, x, y, z, yaw, tag, scale in Y.props():
        if p not in cache:
            cache[p] = loose_mesh(p) if p in LOOSE else mesh(p)
            if not cache[p]:
                err("no mesh for " + p)
        m = cache[p]
        if not m:
            continue
        tags = ("Speaker",) if p == "h:speaker" else ("Meat",) if p in ("x:Meat", "Heap") else (tag,) if tag else ()
        a = spawn(X.StaticMeshActor, world(x, y, z), "%s_%03d" % (p.replace("h:", "H_").replace("q:", "Q_").replace("x:", "X_"), n), yaw=-yaw, tags=tags, group="Shell" if p.startswith("Room") else "Lamps" if p.startswith("Lamp") else "Things")
        c = a.static_mesh_component
        if tag == "Fan":
            c.set_mobility(X.ComponentMobility.MOVABLE)
        c.set_static_mesh(m)
        if scale != 1.:
            a.set_actor_scale3d(X.Vector(scale, scale, scale))
        if tag and p == "h:ceilinglight":
            for i, s in enumerate(m.get_editor_property("static_materials")):
                if str(s.get_editor_property("material_slot_name")).split(".")[0] == "bulb":
                    c.set_material(i, H["look"]("tube"))
        if p.startswith(NO_COLLISION):
            c.set_collision_profile_name("NoCollision")
        if p in LOOSE:
            _, kg, wheels = LOOSE[p]
            c.set_mobility(X.ComponentMobility.MOVABLE)
            c.set_collision_profile_name("BlockAllDynamic")
            put(c, "can_ever_affect_navigation", False)
            put(c, "component_tags", [X.Name("Loose")])
            c.set_simulate_physics(True)
            c.set_mass_override_in_kg("None", kg, True)
            c.set_linear_damping(.9 if wheels else .5)
            c.set_angular_damping(1.6)
            if wheels:
                c.set_phys_material_override(castors())
        n += 1

    # ---- light
    KIND = dict(rect=(X.RectLight, X.RectLightComponent), point=(X.PointLight, X.PointLightComponent), spot=(X.SpotLight, X.SpotLightComponent))
    for k, (kind, x, y, z, lumens, col, reach, tag, e) in enumerate(Y.lights()):
        a = spawn(KIND[kind][0], world(x, y, z), "%s_%03d" % (tag, k), tags=(tag,), group="Lights")
        if kind != "point":
            aim = e.get("aim", (x, y + .001, 0.))
            a.set_actor_rotation(X.MathLibrary.find_look_at_rotation(world(x, y, z), world(*aim)), False)
        c = a.get_component_by_class(KIND[kind][1])
        c.set_mobility(X.ComponentMobility.MOVABLE)
        put(c, "intensity_units", X.LightUnits.LUMENS, True)
        c.set_intensity(lumens)
        c.set_attenuation_radius(100. * reach)
        if isinstance(col, tuple):
            c.set_light_color(X.LinearColor(*col))
        else:
            put(c, "use_temperature", True)
            put(c, "temperature", float(col))
        long = kind == "rect" and e["w"] > 4
        if kind == "rect":
            for q, v in (("source_width", 100. * e["w"]), ("source_height", 100. * e["h"]), ("barn_door_length", 0.)):
                put(c, q, v, True)
            if long:                                                                 # along the rack: straight down with its long side east to west
                a.set_actor_rotation(X.Rotator(pitch=-90., yaw=90., roll=0.), False)
        elif kind == "spot":
            put(c, "outer_cone_angle", e["cone"], True)
            put(c, "inner_cone_angle", e["cone"] * .5, True)
            put(c, "source_radius", 7., True)
        else:
            put(c, "source_radius", e.get("r", 5.), True)
        put(c, "max_draw_distance", 6500. if long or tag == "Grow_T" else 4200., True)
        put(c, "max_distance_fade_range", 800., True)
        put(c, "volumetric_scattering_intensity", .35 if long else .8)

    # ---- doors
    c = cls("AHDoor")
    if c:
        for a_, b_, x, y, turn, w, h, two in Y.doors():
            d = spawn(c, world(x, y), "Door_%s_%s" % (a_, b_), yaw=0. if turn else 90., group="Doors")
            for k, v in (("width", 100. * w - 3.2), ("height", 100. * h - 2.), ("double_door", two), ("show_frame", False), ("open_angle", 98.), ("leaf_mesh", eal.load_asset(HOSP + "/Meshes/SM_AH_SwingDoor"))):
                put(d, k, v, True)
            again(d, world(x, y))

    # ---- how the floor works
    c = cls("AHBadLights")
    if c:
        spawn(c, world(50., 42., 3.), "BadLights", group="Game")
    c = cls("AHFarm")
    if c:
        a = spawn(c, world(50., 40., 3.), "The_Farm", group="Game")
        R = [P.ROOMS["hall_" + k] for k in "abcd"]
        a.set_editor_property("hall_min", [X.Vector(100. * r[0], -100. * (r[1] + r[3]), 0.) for r in R])
        a.set_editor_property("hall_max", [X.Vector(100. * (r[0] + r[2]), -100. * r[1], 0.) for r in R])
        a.set_editor_property("tree", world(*Y.CENTRE))
    c = cls("AHBreaker")
    if c:
        for k, x, y, yaw in Y.BREAKERS:
            a = spawn(c, world(x, y), "Breaker_" + k, yaw=-yaw, group="Game")
            a.set_editor_property("hall", "ABCD".index(k))
            again(a, world(x, y))
    c = cls("AHCrops")
    if c:
        F = lambda *ns: [q for q in (eal.load_asset(DST + "/Meshes/SM_AH_F_" + s) if eal.does_asset_exist(DST + "/Meshes/SM_AH_F_" + s) else None for s in ns) if q]
        for k, (h, kind, good, poor, grid, sizes, turned) in enumerate((("A", "HANDS", F("G_hand_reach_0", "G_hand_reach_1", "G_hand_reach_2", "G_hand_reach_3"), F("G_hand_limp_0", "G_hand_limp_1", "G_hand_bud_0", "G_hand_bud_1"), (5, 2), (.88, 1.2), 180.),
                ("B", "HEARTS", F("X_HeartPlant") or F("G_hearts_0"), [], (3, 1), (.85, 1.12), 24.), ("D", "EARS", F("X_EarPlant") or F("G_ears_0"), [], (8, 2), (.85, 1.25), 40.))):
            beds = [q for q in Y.crops() if q[4] == h]
            a = spawn(c, world(beds[0][1], beds[0][2], 1.), "Crop_" + h, group="Crops")
            for q, v in (("kind", getattr(X.AHCropKind, kind)), ("hall", "ABCD".index(h)), ("racks", [world(b[1], b[2], b[3]) for b in beds]), ("vigour", [float(b[5]) for b in beds]), ("good", good), ("poor", poor), ("per_rack", X.IntPoint(*grid)), ("sizes", X.Vector2D(*sizes)), ("turned", turned)):
                a.set_editor_property(q, v)
            again(a, world(beds[0][1], beds[0][2], 1.))
    c = cls("AHMeatLine")
    if c:
        x0, y0, x1, y1 = Y.LINE
        a = spawn(c, world((x0 + x1) / 2, (y0 + y1) / 2, 2.), "The_Line", group="Game")
        for q, v in (("low", world(x0, y1, Y.RAIL_Z)), ("high", world(x1, y0, Y.RAIL_Z)), ("carrier_mesh", mesh("LineTrolley")), ("meat_mesh", mesh("x:Meat"))):
            a.set_editor_property(q, v)
        again(a, world((x0 + x1) / 2, (y0 + y1) / 2, 2.))
    c = cls("AHJet")
    if c:
        for kind, L in (("COLD", Y.NITRO), ("FIRE", Y.BURNERS)):
            for k, (x, y, yaw) in enumerate(L):
                a = spawn(c, world(x, y), "%s_%d" % (kind.title(), k), yaw=-yaw, group="Game")
                a.set_editor_property("kind", getattr(X.AHJetKind, kind))
                again(a, world(x, y))
    c = cls("AHLift")
    if c:
        a = spawn(c, world(*Y.LIFT_IN), "Lift_Arrivals", yaw=90., group="Game")
        put(a, "arrive", True, True)
        a = spawn(c, world(*Y.LIFT_OUT), "Lift_Departures", yaw=-90., group="Game")
        for k, v in (("needs_power", True), ("journey", 42.), ("next_level", X.Name("None")), ("last_line", "The fourth floor. It isn't built yet")):
            put(a, k, v, True)
    if cls("AHStarved"):
        for who, up, name in (("Starved", 1., "AHStarved"), ("Bloom", 1., "AHBloom"), ("Redcap", .7, "AHRedcap"), ("Flock", .52, "AHSheep"), ("Orchard", 2.62, "AHOrchard")):
            for k, (x, y, yaw) in enumerate(Y.FOES[who]):
                spawn(cls(name), world(x, y, up), "%s_%d" % (who, k), yaw=180. if who == "Orchard" else -yaw, group="Game")
    c = cls("AHPickup")
    if c:
        for k, (t, x, y, z, yaw) in enumerate(Y.PICKUPS):
            a = spawn(c, world(x, y, z + .002), "Pickup_%02d" % k, yaw=yaw, group="Game")
            a.set_editor_property("type", getattr(X.AHPickupType, t))
            again(a, world(x, y, z + .002))
    spawn(X.PlayerStart, world(*Y.START, 1.0), "PlayerStart", group="Game")

    # ---- air, and how it's seen
    fog = spawn(X.ExponentialHeightFog, world(50, 37, 0), "Air", group="Lights").get_component_by_class(X.ExponentialHeightFogComponent)
    for k, v in (("fog_density", .012), ("fog_height_falloff", .06), ("volumetric_fog", True), ("volumetric_fog_scattering_distribution", .45), ("volumetric_fog_distance", 5000.), ("fog_max_opacity", 1.)):
        if not put(fog, k, v):
            put(fog, "enable_volumetric_fog", v)
    for k in ("fog_inscattering_luminance", "fog_inscattering_color"):
        if put(fog, k, X.LinearColor(0, 0, 0, 1)):
            break
    ppv = spawn(X.PostProcessVolume, world(50, 37, 1), "RENDER_PostProcess", group="Lights")
    put(ppv, "unbound", True)
    put(ppv, "priority", 10.)
    s = ppv.get_editor_property("settings")
    for k, v in dict(auto_exposure_method=X.AutoExposureMethod.AEM_HISTOGRAM, auto_exposure_min_brightness=2.0, auto_exposure_max_brightness=60.0, auto_exposure_low_percent=70., auto_exposure_high_percent=95., auto_exposure_speed_up=2.,
                     auto_exposure_speed_down=.7, auto_exposure_bias=-.2, local_exposure_highlight_contrast_scale=.7, local_exposure_shadow_contrast_scale=1., bloom_intensity=.3, lens_flare_intensity=0., vignette_intensity=.22,
                     film_grain_intensity=0., scene_fringe_intensity=0., motion_blur_amount=.6, motion_blur_max=3., motion_blur_target_fps=60, lumen_final_gather_quality=1.2, lumen_reflection_quality=1., lumen_scene_detail=1.5,
                     lumen_skylight_leaking=0., lumen_max_roughness_to_trace_reflections=.5).items():
        put(s, "override_" + k, True)
        if not put(s, k, v):
            err("post process: " + k)
    put(s, "override_mega_lights", True) or put(s, "override_b_mega_lights", True)
    put(s, "mega_lights", True) or put(s, "b_mega_lights", True)
    ppv.set_editor_property("settings", s)

    nav = spawn(X.NavMeshBoundsVolume, world(50., 36., 1.5), "NavMeshBounds", group="Game")
    nav.set_actor_scale3d(X.Vector(52., 36., 4.))                                       # the brush is 2 m
    X.SystemLibrary.execute_console_command(X.get_editor_subsystem(X.UnrealEditorSubsystem).get_editor_world(), "RebuildNavigation")
    les.save_current_level()
    wait = dict(t=0.)
    def later(dt):
        wait["t"] += dt
        if wait["t"] > 14.:
            X.unregister_slate_post_tick_callback(wait["h"])
            for a in sub.get_all_level_actors():
                if isinstance(a, X.RecastNavMesh):
                    put(a, "runtime_generation", X.RuntimeGenerationType.DYNAMIC, True)
            les.save_current_level()
            log("nav mesh saved")
    wait["h"] = X.register_slate_post_tick_callback(later)
    log("built %s: %d pieces, %d lights" % (MAP, n, len(Y.lights())))


def main():
    what = sys.argv[1] if len(sys.argv) > 1 else "all"
    folder(DST)
    if what in ("all", "looks"):
        looks()
    if what in ("all", "things"):
        things()
    if what in ("all", "meshes"):
        meshes(sys.argv[2:])
    if what in ("all", "join"):
        join()
    if what in ("all", "map"):
        level()
    log("finished: " + what)


main()
