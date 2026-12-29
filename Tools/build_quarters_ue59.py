"""
build_quarters_ue59.py - run INSIDE the Unreal Editor 5.9, after build_hospital_ue59.py has been run once:
    py "C:/UE5Projects/MyProject5/Tools/build_quarters_ue59.py"            everything
    py ".../build_quarters_ue59.py" map | looks | meshes [SM_AH_Q_Pew ...]
Imports Assets/Quarters and Assets/Textures/Quarters into /Game/AnomalyHunter/Quarters and builds /Game/Maps/AH_Quarters from Tools/quarters_layout.py.
Only replaces its own actors. Your own murals: put them over Assets/Textures/Quarters/Mural_A.png, _B, _C and run "looks".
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
import leaves_ue59
import loose_ue59
import quarters_plan as P
import quarters_rooms_heights as RH
import quarters_layout as Y
for _m in (P, RH, Y):
    importlib.reload(_m)

# the hospital's material builder and helpers, without running it
_src = os.path.join(HERE, "build_hospital_ue59.py")
if not os.path.exists(_src):
    _src = os.path.join(PROJECT, "Tools", "build_hospital_ue59.py")
_text = open(_src, encoding="utf-8").read().rstrip()
assert _text.endswith("main()")
H = {"__name__": "hospital", "__file__": _src}
exec(compile(_text[:-len("main()")], _src, "exec"), H)

HOSP = H["DST"]
DST = "/Game/AnomalyHunter/Quarters"
MAP = "/Game/Maps/AH_Quarters"
TAG = "AH_Quarters"
SRC = os.path.join(HERE, "Quarters") if os.path.isdir(os.path.join(HERE, "Quarters")) else os.path.join(PROJECT, "Assets", "Quarters")
TEX = os.path.join(PROJECT, "Assets", "Textures", "Quarters")
eal, put, err, folder, import_file, world, G, ST, MP, tex = (H[k] for k in ("eal", "put", "err", "folder", "import_file", "world", "G", "ST", "MP", "tex"))
def log(m): X.log("[quarters] " + m)


def textures():
    folder(DST + "/Textures")
    for f in sorted(os.listdir(TEX)):
        if f.endswith(".png"):
            import_file(os.path.join(TEX, f), DST + "/Textures", "T_AH_Q_" + f[:-4])
            t = eal.load_asset(DST + "/Textures/T_AH_Q_" + f[:-4])
            put(t, "virtual_texture_streaming", False)
            t.set_editor_property("srgb", True)
            t.set_editor_property("compression_settings", X.TextureCompressionSettings.TC_BC7)
            eal.save_loaded_asset(t)


def qtex(n): return eal.load_asset(DST + "/Textures/T_AH_Q_" + n) if n else tex(None)


def instance(name, *a):
    """the hospital's, into this floor's folder"""
    H["DST"] = DST
    try:
        folder(DST + "/Materials")
        return H["instance"](name, *a)
    finally:
        H["DST"] = HOSP


def water():
    noise, pit = tex("T_AH_GrimeNoise"), tex("T_AH_Pitted_N")
    H["DST"] = DST
    try:
        g = G("M_AH_Q_Water")
    finally:
        H["DST"] = HOSP
    if g.same:
        return g.m
    for k, v in (("blend_mode", X.BlendMode.BLEND_TRANSLUCENT), ("translucency_lighting_mode", X.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING), ("two_sided", True), ("screen_space_reflections", True)):
        put(g.m, k, v)
    wp = g.mul(g.e("WorldPosition"), .01)
    uv = g.mask(wp, "rg")
    def ripple(k, sx, sy):
        p = g.e("Panner", speed_x=sx, speed_y=sy)
        g.l(g.mul(uv, k), p, "Coordinate")
        return g.sample(p, pit, ST.SAMPLERTYPE_NORMAL)
    a, b = ripple(.11, .008, .005), ripple(.23, -.006, .010)
    scum = g.sample(g.mul(uv, .13), noise, ST.SAMPLERTYPE_LINEAR_COLOR)
    g.out(g.code("return normalize(float3((A.xy + B.xy) * .16, 1.));", dict(A=(a, "RGB"), B=(b, "RGB")), 3), "NORMAL")
    s = g.code("return smoothstep(.52, .86, S.r * .6 + S.a * .5);", dict(S=(scum, "RGBA")), 1)
    g.out(g.code("return lerp(float3(.012, .034, .026), float3(.11, .11, .055), S);", dict(S=s), 3), "BASE_COLOR")
    g.out(g.code("return lerp(.80, .96, S);", dict(S=s), 1), "OPACITY")
    g.out(g.code("return lerp(.035, .55, S);", dict(S=s), 1), "ROUGHNESS")
    return g.done()


def looks():
    pat, plain, pic = H["master"](True), H["master"](), H["picture_master"]()
    water()
    for k, (t, size, c, me, ro, gr, ru, lo, rs, fi, pi) in Y.LOOKS.items():
        n = dict(Metal=me, Rough=ro, Grime=gr, Runs=ru, LowDirt=lo, RustOn=rs, Pits=pi)
        if t:
            n["Size"] = size
        instance("MI_AH_" + k, pat if t else plain, n, dict(Colour=c, Film=fi), dict(Pattern=qtex(t)) if t else None)
    for k, (t, gl, pa, ro, ti) in Y.PICTURES.items():
        instance("MI_AH_" + k, pic, dict(Glow=gl, Paint=pa, Rough=ro, Round=.9 if k == "q_globe" else 0.), dict(Tint=ti), dict(Picture=qtex(t)))
    log("materials done")


def look(slot): return eal.load_asset(DST + "/Materials/MI_AH_" + slot) if slot.startswith("q_") else H["look"](slot)


def meshes(only=()):
    folder(DST + "/Meshes")
    names = [f[:-4] for f in sorted(os.listdir(SRC)) if f.endswith(".fbx") and (not only or f[:-4] in only)]
    with X.ScopedSlowTask(len(names), "Quarters meshes") as task:
        for n in names:
            task.enter_progress_frame(1, n)
            o = X.FbxImportUI()
            for k, v in (("import_mesh", True), ("import_as_skeletal", False), ("mesh_type_to_import", X.FBXImportType.FBXIT_STATIC_MESH), ("import_materials", False), ("import_textures", False)):
                put(o, k, v)
            d = o.get_editor_property("static_mesh_import_data")
            for k, v in (("combine_meshes", True), ("generate_lightmap_u_vs", False), ("auto_generate_collision", False), ("normal_import_method", X.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS), ("vertex_color_import_option", X.VertexColorImportOption.REPLACE)):
                put(d, k, v)
            import_file(os.path.join(SRC, n + ".fbx"), DST + "/Meshes", n, o)
            m = eal.load_asset(DST + "/Meshes/" + n)
            if not isinstance(m, X.StaticMesh):
                err(n + " didn't turn into a mesh")
                continue
            for i, s in enumerate(m.get_editor_property("static_materials")):
                slot = str(s.get_editor_property("material_slot_name")).split(".")[0]
                mi = look(slot)
                if mi:
                    m.set_material(i, mi)
                else:
                    err("%s: no look for slot '%s'" % (n, slot))
            short = n[8:]
            ns = m.get_editor_property("nanite_settings")
            put(ns, "enabled", short not in Y.NOT_NANITE)
            leaves_ue59.keep(ns, n)
            m.set_editor_property("nanite_settings", ns)
            b = m.get_editor_property("body_setup")
            if b:
                put(b, "collision_trace_flag", X.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE, True)
            if short.startswith(("Room_", "Street_", "Sky_")):                      # whole rooms in one piece: Lumen wants more than twelve pictures of one
                sub = X.get_editor_subsystem(X.StaticMeshEditorSubsystem)
                try:
                    q = sub.get_lod_build_settings(m, 0)
                    q.set_editor_property("max_lumen_mesh_cards", 32)
                    sub.set_lod_build_settings(m, 0, q)
                except Exception as e:
                    err("%s: lumen cards: %s" % (n, e))
            eal.save_loaded_asset(m)
    log("%d meshes" % len(names))


NO_COLLISION = ("Numbers", "Sky_", "Notice", "Candles", "Mural", "Sconce", "Pendant", "MirrorBall", "HookRail", "h:speaker", "h:silver", "h:ceilinglight")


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
            a.set_folder_path(X.Name("Quarters/" + group))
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
    for p, x, y, z, yaw, tag in Y.props():
        if p not in cache:
            cache[p] = eal.load_asset(HOSP + "/Meshes/SM_AH_" + H["MESH"][p[2:]]) if p.startswith("h:") else eal.load_asset(DST + "/Meshes/SM_AH_Q_" + p)
            if not cache[p]:
                err("no mesh for " + p)
        m = cache[p]
        if not m:
            continue
        tags = ("Speaker",) if p == "h:speaker" else (tag,) if tag and tag != "Dead" else ()
        if p in ("Wardrobe", "Wardrobe_Ajar", "MirrorOnWheels") and X.load_class(None, "/Script/MyProject5.AHWardrobe"):          # these do something
            a = spawn(cls("AHWheeledMirror" if p == "MirrorOnWheels" else "AHWardrobe"), world(x, y, z), "%s_%03d" % (p, n), yaw=-yaw, group="Furniture")
            if p == "Wardrobe_Ajar":
                a.set_editor_property("ajar", True)
                again(a, world(x, y, z))
            n += 1
            continue
        if p == "MirrorWall":
            tags += ("Glass",)
        a = spawn(X.StaticMeshActor, world(x, y, z), "%s_%03d" % (p.replace("h:", "H_"), n), yaw=-yaw, tags=tags, group="Shell" if p.startswith(("Room", "Street_", "Sky", "Mural", "Numbers")) else "Furniture")
        c = a.static_mesh_component
        c.set_static_mesh(m)
        slots = [str(s.get_editor_property("material_slot_name")).split(".")[0] for s in m.get_editor_property("static_materials")]
        if tag and tag != "Dead":
            for i, s in enumerate(slots):
                if s == "bulb":
                    c.set_material(i, H["look"]("tube"))
        elif tag == "Dead":
            for i, s in enumerate(slots):
                if s in ("q_globe", "q_shade"):
                    c.set_material(i, look("q_cream"))
        if p.startswith(NO_COLLISION):
            c.set_collision_profile_name("NoCollision")
        loose_ue59.loosen(c)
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
        big = kind == "rect" and e["w"] > 4 and z > 5
        if kind == "rect":
            for q, v in (("source_width", 100. * e["w"]), ("source_height", 100. * e["h"]), ("barn_door_length", 0.)):
                put(c, q, v, True)
        elif kind == "spot":
            put(c, "outer_cone_angle", e["cone"], True)
            put(c, "inner_cone_angle", e["cone"] * .5, True)
            put(c, "source_radius", 7., True)
        else:
            put(c, "source_radius", e.get("r", 5.), True)
        if not big:                                                                    # not from the other end of the floor
            put(c, "max_draw_distance", 4200., True)
            put(c, "max_distance_fade_range", 600., True)
        put(c, "volumetric_scattering_intensity", 1.2 if not big else .6)

    # ---- doors
    c = cls("AHDoor")
    if c:
        for a_, b_, x, y, turn, w, h, two in Y.doors():
            d = spawn(c, world(x, y), "Door_%s_%s" % (a_, b_), yaw=0. if turn else 90., group="Doors")
            for k, v in (("width", 100. * w - 3.2), ("height", 100. * h - 2.), ("double_door", two), ("show_frame", False), ("open_angle", 98.), ("leaf_mesh", eal.load_asset(DST + "/Meshes/SM_AH_Q_DoorLeaf" + ("_Two" if two else "")))):
                put(d, k, v, True)
            again(d, world(x, y))

    # ---- how the floor works
    for name, loc, label in (("AHRoutine", (50., 40., 3.), "Timetable"), ("AHBadLights", (50., 42., 3.), "BadLights")):
        c = cls(name)
        if c:
            spawn(c, world(*loc), label, group="Game")
    c = cls("AHLift")
    if c:
        a = spawn(c, world(*Y.LIFT_IN), "Lift_Arrivals", yaw=90., group="Game")
        put(a, "arrive", True, True)
        a = spawn(c, world(*Y.LIFT_OUT), "Lift_Departures", yaw=-90., group="Game")
        for k, v in (("needs_card", True), ("journey", 34.), ("next_level", X.Name("/Game/Maps/AH_Farm")), ("last_line", "The third floor (build_farm_ue59.py)")):
            put(a, k, v, True)
    c = cls("AHCard")
    if c:
        a = spawn(c, world(*Y.CARD), "Card", yaw=96., group="Game")
        a.set_actor_scale3d(X.Vector(1.25, 1.25, 1.25))
    c = cls("AHPunchClock")
    if c:
        for k, (x, y, z, yaw) in Y.CLOCKS.items():
            a = spawn(c, world(x, y, z), "Clock_" + k, yaw=-yaw, group="Game")
            a.set_editor_property("which", getattr(X.AHPunch, k.upper()))
    c = cls("AHDinner")
    if c:
        spawn(c, world(*Y.DINNER[:3]), "Dinner", yaw=Y.DINNER[3], group="Game")
    c = cls("AHBaths")
    if c:
        x, y, w, d = 9., 10., 18., 12.
        a = spawn(c, world(x + w / 2, y + d / 2, Y.WATER_TOP), "Baths", group="Game")
        a.set_editor_property("half_size", X.Vector2D(50. * w, 50. * d))
        again(a, world(x + w / 2, y + d / 2, Y.WATER_TOP))
    c = cls("AHValve")
    if c:
        spawn(c, world(*Y.VALVE[:3]), "Valve", yaw=-Y.VALVE[3], group="Game")
    c = cls("AHMirror")
    if c:
        a = spawn(c, world(14.1, 72.105, 1.5), "WashMirror", yaw=-90., group="Game")
        for p, v in (("glass_size", X.Vector2D(60., 80.)), ("sharpness", 1024), ("works_within", 340.), ("look_closer", False)):
            a.set_editor_property(p, v)
    c = cls("AHResident")
    if c:
        W = (X.AHResidentKind.THIRD_HAND, X.AHResidentKind.TWO_SLEEPERS, X.AHResidentKind.CROOKED_ARM)
        for k, (x, y, yaw) in enumerate(Y.RESIDENTS):
            a = spawn(c, world(x, y, 1.), "Resident_%02d" % k, yaw=-yaw, tags=("Resident",), group="Game")
            a.set_editor_property("who", W[(0, 1, 2, 0, 2, 0, 1, 2, 0, 1, 0, 2)[k % 12]])
    if cls("AHLodger"):
        spawn(cls("AHLodger"), world(*Y.LODGER, 1.), "The_Lodger", group="Game")
        spawn(cls("AHDrowned"), world(*Y.DROWNED[:3]), "The_Drowned", yaw=-Y.DROWNED[3], group="Game")
        spawn(cls("AHHatMan"), world(*Y.HAT_MAN), "Hat_Man", group="Game")
        a = spawn(cls("AHRedBlue"), world(*Y.RED_BLUE[:2], .9), "Red_or_Blue", yaw=-Y.RED_BLUE[2], group="Game")
        a.set_editor_property("ask_in", [world(x, 78.72) for x in Y.CUBICLES])
        for k, (which, x, y, z) in enumerate(Y.PAPERS):
            spawn(cls("AHPaper"), world(x, y, z), "Paper_%s_%d" % (which, k // 3), group="Game").set_editor_property("which", getattr(X.AHPaperKind, which))
        if cls("AHTable"):
            a = spawn(cls("AHTable"), world(*Y.TABLE[:2], .5), "The_Table", yaw=-90. - Y.TABLE[2], group="Game")
            a.set_editor_property("room_middle", world(48., 55., 0.))
            a.set_editor_property("room_half", X.Vector2D(1040., 740.))
        for k, (x, y, x1, y1, yaw) in enumerate(Y.KNOCKERS):
            spawn(cls("AHKnocker"), world(x, y, .35), "Knocker_%d" % k, yaw=-yaw, group="Game").set_editor_property("far_end", world(x1, y1, .35))
    c = X.load_class(None, "/Script/MyProject5.AHOnlooker")
    if c:
        spawn(c, world(50, 40, 4.1), "Somebody_Upstairs", group="Game").set_editor_property("windows", [X.Transform(location=world(x, y, z), rotation=X.Rotator(yaw=-yaw)) for x, y, z, yaw in Y.WINDOWS])
    c = cls("AHHooded")
    if c:
        for k, (seat, x, y) in enumerate(Y.HOODED):
            a = spawn(c, world(x, y), "Hooded_%d" % k, group="Game")
            a.set_editor_property("seat", getattr(X.AHSeat, seat))
            again(a, world(x, y))
        a = spawn(cls("AHChapel"), world(*Y.CHAPEL), "The_Chapel", group="Game")
        a.set_editor_property("spare", [X.Transform(location=world(*q)) for q in Y.HOODED_SPARE])
        a.set_editor_property("aisle", world(*Y.CHAPEL_GIFTS))
    c = cls("AHPickup")
    if c:
        for k, (t, x, y, z, yaw) in enumerate(Y.PICKUPS):
            a = spawn(c, world(x, y, z + .002), "Pickup_%02d" % k, yaw=yaw, group="Game")
            a.set_editor_property("type", getattr(X.AHPickupType, t))
            if t == "GUN":
                a.set_editor_property("rounds", 8)
            again(a, world(x, y, z + .002))
    spawn(X.PlayerStart, world(*Y.START, 1.0), "PlayerStart", group="Game")

    # ---- air, and how it's seen: the hospital's, with room for a street in it
    fog = spawn(X.ExponentialHeightFog, world(50, 40, 0), "Air", group="Lights").get_component_by_class(X.ExponentialHeightFogComponent)
    for k, v in (("fog_density", .010), ("fog_height_falloff", .10), ("volumetric_fog", True), ("volumetric_fog_scattering_distribution", .5), ("volumetric_fog_distance", 5000.), ("fog_max_opacity", 1.)):
        if not put(fog, k, v):
            put(fog, "enable_volumetric_fog", v)
    for k in ("fog_inscattering_luminance", "fog_inscattering_color"):
        if put(fog, k, X.LinearColor(0, 0, 0, 1)):
            break
    ppv = spawn(X.PostProcessVolume, world(50, 40, 1), "RENDER_PostProcess", group="Lights")
    put(ppv, "unbound", True)
    put(ppv, "priority", 10.)
    s = ppv.get_editor_property("settings")
    for k, v in dict(auto_exposure_method=X.AutoExposureMethod.AEM_HISTOGRAM, auto_exposure_min_brightness=2.0, auto_exposure_max_brightness=26.0, auto_exposure_low_percent=70., auto_exposure_high_percent=95., auto_exposure_speed_up=2.,
                     auto_exposure_speed_down=.6, auto_exposure_bias=-.2, local_exposure_highlight_contrast_scale=.7, local_exposure_shadow_contrast_scale=1., bloom_intensity=.25, lens_flare_intensity=0., vignette_intensity=.22,
                     film_grain_intensity=0., scene_fringe_intensity=0., motion_blur_amount=.6, motion_blur_max=3., motion_blur_target_fps=60, lumen_final_gather_quality=1.2, lumen_reflection_quality=1., lumen_scene_detail=1.5,
                     lumen_skylight_leaking=0., lumen_max_roughness_to_trace_reflections=.5).items():
        put(s, "override_" + k, True)
        if not put(s, k, v):
            err("post process: " + k)
    put(s, "override_mega_lights", True) or put(s, "override_b_mega_lights", True)
    put(s, "mega_lights", True) or put(s, "b_mega_lights", True)
    import camera_ue59
    importlib.reload(camera_ue59)
    camera_ue59.film(s, "quarters")
    camera_ue59.air(fog, "quarters")
    ppv.set_editor_property("settings", s)

    nav = spawn(X.NavMeshBoundsVolume, world(49., 43., 1.5), "NavMeshBounds", group="Game")
    nav.set_actor_scale3d(X.Vector(49., 40., 5.))                                       # the brush is 2 m
    try:                                                                            # what time's done to it. The scans it's made of may not be here
        import dressing_ue59
        importlib.reload(dressing_ue59).dress("quarters")
    except Exception as e:
        err("not dressed: %s" % e)
    les.save_current_level()
    import navmesh_ue59
    importlib.reload(navmesh_ue59).rebuild(say=log)
    log("built %s: %d pieces, %d lights" % (MAP, n, len(Y.lights())))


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
