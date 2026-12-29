"""
build_lockdown_ue59.py - run INSIDE the Unreal Editor 5.9, after the archive's (and the ones before it) have each been run once:
    py "C:/UE5Projects/MyProject5/Tools/build_lockdown_ue59.py"            everything
    py ".../build_lockdown_ue59.py" map | looks | meshes [SM_AH_L_Desk ...] | join
Imports Assets/Lockdown and Assets/Textures/Lockdown into /Game/AnomalyHunter/Lockdown and builds /Game/Maps/AH_Lockdown from Tools/lockdown_layout.py.
join: the archive's lift comes here. Only replaces its own actors.
"""
import importlib
import math
import os
import sys

import unreal

X = unreal
PROJECT = X.Paths.convert_relative_path_to_full(X.Paths.project_dir())
sys.path.insert(0, os.path.join(PROJECT, "Tools"))
import loose_ue59
import lockdown_plan as P
import lockdown_layout as Y
for _m in (P, Y):
    importlib.reload(_m)

# the farm's importers, without running it
_src = os.path.join(PROJECT, "Tools", "build_farm_ue59.py")
_text = open(_src, encoding="utf-8").read().rstrip()
assert _text.endswith("main()")
F = {"__name__": "farm", "__file__": _src}
exec(compile(_text[:-len("main()")].replace("[farm]", "[lockdown]"), _src, "exec"), F)
H, HOSP, QUART, FARM = F["H"], F["HOSP"], F["QUART"], F["DST"]
ARCH = "/Game/AnomalyHunter/Archive"
DST = F["DST"] = "/Game/AnomalyHunter/Lockdown"
MAP, TAG = "/Game/Maps/AH_Lockdown", "AH_Lockdown"
SRC = os.path.join(PROJECT, "Assets", "Lockdown")
TEX = os.path.join(PROJECT, "Assets", "Textures", "Lockdown")
eal, put, err, folder, world, log, here = (F[k] for k in ("eal", "put", "err", "folder", "world", "log", "here"))


def look(slot):
    where = {"l_": DST, "a_": ARCH, "q_": QUART, "f_": FARM}.get(slot[:2])
    return eal.load_asset("%s/Materials/MI_AH_%s" % (where, slot)) if where else H["look"](slot)


def looks():
    folder(DST + "/Textures")
    for f in sorted(os.listdir(TEX)):
        if f.endswith(".png"):
            F["picture"](os.path.join(TEX, f), "T_AH_L_" + f[:-4])
    ftex = lambda n: eal.load_asset(DST + "/Textures/T_AH_L_" + n) if n else F["tex"](None)
    pat, plain, pic = H["master"](True), H["master"](), eal.load_asset(HOSP + "/Materials/M_AH_HospitalPicture")
    def both(mi, k):
        if k in Y.TWO_SIDED:
            o = mi.get_editor_property("base_property_overrides")
            put(o, "override_two_sided", True) or put(o, "b_override_two_sided", True)
            put(o, "two_sided", True) or put(o, "b_two_sided", True)
            mi.set_editor_property("base_property_overrides", o)
            X.MaterialEditingLibrary.update_material_instance(mi)
            eal.save_loaded_asset(mi)
    for k, (t, size, c, me, ro, gr, ru, lo, rs, fi, pi) in Y.LOOKS.items():
        n = dict(Metal=me, Rough=ro, Grime=gr, Runs=ru, LowDirt=lo, RustOn=rs, Pits=pi)
        if t:
            n["Size"] = size
        here(H["instance"], "MI_AH_" + k, pat if t else plain, n, dict(Colour=c, Film=fi), dict(Pattern=ftex(t)) if t else None)
        both(eal.load_asset(DST + "/Materials/MI_AH_" + k), k)
    for k, (t, gl, pa, ro, ti) in Y.PICTURES.items():
        here(H["instance"], "MI_AH_" + k, pic, dict(Glow=gl, Paint=pa, Rough=ro), dict(Tint=ti), dict(Picture=ftex(t)))
        both(eal.load_asset(DST + "/Materials/MI_AH_" + k), k)
    log("materials done")


def meshes(only=()):
    folder(DST + "/Meshes")
    names = [f[:-4] for f in sorted(os.listdir(SRC)) if f.endswith(".fbx") and (not only or f[:-4] in only)]
    big = ("Room_", "Sky", "Lawn", "Tunnel", "HouseFront", "CargoShaft")
    with X.ScopedSlowTask(len(names), "Lockdown meshes") as task:
        for n in names:
            task.enter_progress_frame(1, n)
            F["static"](os.path.join(SRC, n + ".fbx"), n, look, n[8:] not in Y.NOT_NANITE, 32 if n[8:].startswith(big) else 0)
    log("%d meshes" % len(names))


NO_COLLISION = ("Sign", "a:Bulkhead", "a:BigLamp", "h:speaker", "h:ceilinglight", "h:strap_floor", "a:CardsFloor", "Grass", "SunRail", "Batten", "StripLamp", "RoadPaint", "Beacon", "Truss", "Nest", "RoofLight", "Skylight", "Rails", "DoorMat", "Orders", "CableFall", "CableTray", "Frame_", "PorchLamp", "f:Bedding", "Handset", "Sheeting", "Flat_", "PaintPots", "Picnic")


def mesh(n):
    for k, where in (("h:", None), ("q:", QUART + "/Meshes/SM_AH_Q_"), ("f:", FARM + "/Meshes/SM_AH_F_"), ("a:", ARCH + "/Meshes/SM_AH_A_")):
        if n.startswith(k):
            return eal.load_asset(where + n[2:] if where else HOSP + "/Meshes/SM_AH_" + H["MESH"][n[2:]])
    return eal.load_asset(DST + "/Meshes/SM_AH_L_" + n)


def join():
    """up from the archive"""
    q = "/Game/Maps/AH_Archive"
    les, sub = X.get_editor_subsystem(X.LevelEditorSubsystem), X.get_editor_subsystem(X.EditorActorSubsystem)
    if not eal.does_asset_exist(q):
        err("no archive to join it to")
        return
    les.load_level(q)
    for a in sub.get_all_level_actors():
        if a.get_actor_label() == "Lift_Departures":
            a.set_editor_property("next_level", X.Name(MAP))
            les.save_current_level()
            log("the archive's lift comes here now")
            return
    err("the archive has no Lift_Departures")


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
            a.set_folder_path(X.Name("Lockdown/" + group))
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
    WHERE = (("Room", "Shell"), ("Sky", "Garden"), ("Grass", "Garden"), ("Lawn", "Garden"), ("Batten", "Garden"), ("Tree", "Garden"))
    lamp_trap = None
    for p, x, y, z, yaw, tag, scale in Y.props():
        if p not in cache:
            cache[p] = mesh(p)
            if not cache[p]:
                err("no mesh for " + p)
        m = cache[p]
        if not m:
            continue
        dark = p == "StripLamp" and not (tag or "").startswith("Bad_")
        a = spawn(X.StaticMeshActor, world(x, y, z), "%s_%03d" % (p.replace("h:", "H_").replace("q:", "Q_").replace("f:", "F_").replace("a:", "A_"), n), yaw=-yaw, tags=("Speaker",) if p == "h:speaker" else ("Road_Lamp",) if dark else (tag,) if tag else (), group=next((g for k, g in WHERE if p.startswith(k)), "Things"))
        c = a.static_mesh_component
        if p == "StripLamp" and abs(x - Y.LAMP_TRAP) < .2:
            lamp_trap = a
            c.set_mobility(X.ComponentMobility.MOVABLE)
        c.set_static_mesh(m)
        if scale != 1.:
            a.set_actor_scale3d(X.Vector(scale, scale, scale))
        if p == "StripLamp" and not tag:                                              # that one's gone
            for i, s in enumerate(m.get_editor_property("static_materials")):
                if str(s.get_editor_property("material_slot_name")).split(".")[0] == "l_tube":
                    c.set_material(i, H["look"]("bulb"))
        if tag and p == "h:ceilinglight":
            for i, s in enumerate(m.get_editor_property("static_materials")):
                if str(s.get_editor_property("material_slot_name")).split(".")[0] == "bulb":
                    c.set_material(i, H["look"]("tube"))
        if p.startswith(NO_COLLISION):
            c.set_collision_profile_name("NoCollision")
        if p.startswith(("Grass", "Tree", "a:Hedge")):
            put(c, "affect_distance_field_lighting", False)
        loose_ue59.loosen(c)
        n += 1
        if p == "Turbine":                                                          # the bit that goes round
            r = spawn(X.StaticMeshActor, world(x + .22, y, 1.75), "Shaft_%03d" % n, tags=("Spin",))
            r.static_mesh_component.set_mobility(X.ComponentMobility.MOVABLE)
            r.static_mesh_component.set_static_mesh(mesh("Coupling"))
            r.static_mesh_component.set_collision_profile_name("NoCollision")

    # ---- light
    KIND = dict(rect=(X.RectLight, X.RectLightComponent), point=(X.PointLight, X.PointLightComponent), spot=(X.SpotLight, X.SpotLightComponent))
    road = P.ROOMS["road"]
    for k, (kind, x, y, z, lumens, col, reach, tag, e) in enumerate(Y.lights()):
        if tag == "Sun":                                                            # the garden's got its own
            continue
        on_road = tag == "Always" and kind == "rect" and road[0] < x < road[0] + road[2] and road[1] < y < road[1] + road[3]
        a = spawn(KIND[kind][0], world(x, y, z), "%s_%03d" % (tag, k), tags=("Road_Light",) if on_road else (tag,), group="Lights")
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
        if kind == "rect":
            for q, v in (("source_width", 100. * e["w"]), ("source_height", 100. * e["h"]), ("barn_door_length", 0.)):
                put(c, q, v, True)
        elif kind == "spot":
            put(c, "outer_cone_angle", e["cone"], True)
            put(c, "inner_cone_angle", e["cone"] * .45, True)
            put(c, "source_radius", 9., True)
        else:
            put(c, "source_radius", e.get("r", 5.), True)
        far = reach > 17
        put(c, "max_draw_distance", 8000. if far else 4200., True)
        put(c, "max_distance_fade_range", 800., True)
        put(c, "volumetric_scattering_intensity", 3.2 if on_road or tag.startswith("Bad_Road") else 2.4 if kind == "spot" and far else 1.4)

    # ---- doors
    c, front = cls("AHDoor"), None
    if c:
        for a_, b_, x, y, turn, w, h, two, which in Y.doors():
            d = spawn(c, world(x, y), "Door_%s_%s" % (a_, b_), yaw=0. if turn else 90., group="Doors")
            leaf = mesh("HouseDoor") if which == "house" else mesh("SkyDoor_L" if two else "SkyDoor") if which == "sky" else eal.load_asset(QUART + "/Meshes/SM_AH_Q_DoorLeaf") if w < 1 else eal.load_asset(HOSP + "/Meshes/SM_AH_SwingDoor")
            for k, v in (("width", 100. * w - 3.2), ("height", 100. * h - 2.), ("double_door", two), ("show_frame", False), ("open_angle", 98.), ("leaf_mesh", leaf), ("enemies_can_open", which != "house")):
                put(d, k, v, True)
            if which == "house":
                front = d
                put(d, "locked_prompt", "It's bolted")
            again(d, world(x, y))

    # ---- how the floor works
    c = cls("AHBadLights")
    if c:
        spawn(c, world(50., 34., 3.), "BadLights", group="Game")
    c = cls("AHLockdown")
    if c:
        a = spawn(c, world(86., 34., 5.), "The_Lockdown", group="Game")
        boxes = [(r, P.ROOMS[r]) for r in Y.ROOM_BOXES]
        for k, v in (("room_names", [r for r, _ in boxes]), ("room_min", [X.Vector(100. * q[0], -100. * (q[1] + q[3]), -100.) for _, q in boxes]), ("room_max", [X.Vector(100. * (q[0] + q[2]), -100. * q[1], 100. * q[4]) for _, q in boxes]),
                     ("ways_in", [world(*q) for q in Y.WAYS_IN]), ("reader", world(44.5, 22., 1.7)), ("cargo", world(P.CARGO, 22., 0.)), ("way_out", world(100., 34., 0.))):
            a.set_editor_property(k, v)
    c = cls("AHGarden")
    if c:
        a = spawn(c, world(13., 34., 4.), "The_Garden", group="Garden")
        for k, v in (("rail", [world(*Y.SUN(t / 20.)) for t in range(21)]), ("man_at", [world(Y.MAN[0], Y.MAN[1], z) for z in Y.MAN_Z]), ("man_yaw", -float(Y.MAN[2])), ("tape", world(26.55, 31.4, 1.)), ("boxes", [world(10.6, 27.4, 2.2), world(22.8, 38.8, 2.2), world(20.6, 41.6, 3.2)])):
            a.set_editor_property(k, v)
        again(a, world(13., 34., 4.))
    c, shut = cls("AHShutter"), {}
    if c:
        for name, x in P.SHUTTERS:
            wide = name not in ("West", "East")
            x += 0. if wide else .22 if name == "West" else -.22
            a = spawn(c, world(x, 34.), "Shutter_" + name, group="Shutters")
            for k, v in (("named", name), ("width", 696. if wide else 404.), ("start_down", False)):
                put(a, k, v, True)
            again(a, world(x, 34.))
            shut[name] = a
    c = cls("AHBigDoor")
    if c:
        spawn(c, world(100.42, 34.), "The_Door", yaw=180., group="Game")
    c = cls("AHDial")
    if c:
        for k, (x, y, z) in enumerate(Y.DIALS):
            a = spawn(c, world(x, y, z), "Dial_%d" % k, yaw=-90., group="Game")
            a.set_editor_property("place", k)
    c = cls("AHDeskSwitch")
    if c:
        for k, (what, which, at) in enumerate(Y.SWITCHES):
            # the desk's turned 90: its x is north, and you stand to the east of it
            x, y = Y.DESK[0] + .205, Y.DESK[1] + at
            a = spawn(c, world(x, y, .925), "Switch_%s" % (which or what), yaw=180., group="Desk")
            a.set_editor_property("what", getattr(X.AHDeskKind, what.upper()))
            if which:
                a.set_editor_property("shutter", shut.get(which))
                a.set_editor_property("named", Y.SHUTTER_SAID[which])
            again(a, world(x, y, .925))
    c = cls("AHOrderKey")
    if c:
        for k, (x, y, z, yaw) in enumerate(Y.KEYS):
            spawn(c, world(x, y, z), "Key_%d" % k, yaw=-yaw, group="Game")
    c = cls("AHPowerSwitch")
    if c:
        x, y, z, yaw = Y.POWER
        spawn(c, world(x, y, z), "The_Switch", yaw=-yaw, group="Game")
    c = cls("AHPhone")
    if c:
        for k, x, y, z, yaw, doing in Y.CALLS:
            a = spawn(c, world(x, y, z), "Phone_%d" % k, yaw=-yaw, group="Game")
            a.set_editor_property("call", k)
            if doing:
                a.set_editor_property("doing", lamp_trap if doing == "StripLamp" else shut.get(doing))
            again(a, world(x, y, z))
    c = cls("AHWireBox")
    if c:
        for r, side, at in Y.WIRES:
            x, y, yaw = Y.wall(r, side, at)
            a = spawn(c, world(x, y), "Wire_" + r, yaw=-yaw, group="Game")
            a.set_editor_property("room", r)
            again(a, world(x, y))
    c = cls("AHBarricade")
    if c:
        for a_, b_, side in Y.BOARDS:
            x, y = Y.middle(a_, b_)
            y += -.075 if side == "n" else .075
            a = spawn(c, world(x, y, 2.38), "Boards_" + a_, yaw=180. if side == "n" else 0., group="Game")
            again(a, world(x, y, 2.38))
    c = cls("AHTimber")
    if c:
        x, y, z, yaw = Y.TIMBER
        spawn(c, world(x, y, z), "The_Timber", yaw=-yaw, group="Game")
    c = cls("AHSentry")
    if c:
        for k, (x, y, yaw) in enumerate(Y.SENTRIES):
            spawn(c, world(x, y), "Sentry_%d" % k, yaw=-yaw, group="Game")
    c = cls("AHLockThing")
    if c:
        for k, (t, x, y, z, yaw) in enumerate(Y.THINGS):
            a = spawn(c, world(x, y, z), "%s_%02d" % (t.title(), k), yaw=-yaw, group="Game")
            a.set_editor_property("what", getattr(X.AHLockThingKind, t))
            if t == "BOLT":
                a.set_editor_property("of", front)
            again(a, world(x, y, z))
    c = cls("AHLift")
    if c:
        a = spawn(c, world(.06, P.LIFT_IN), "Lift_Arrivals", yaw=90., group="Game")
        put(a, "arrive", True, True)

    # ---- who
    c = cls("AHWarden")
    if c:
        for k, (x, y, yaw, beat) in enumerate(Y.WARDENS):
            a = spawn(c, world(x, y, 1.), "Warden_%d" % k, yaw=-yaw, group="Who")
            a.set_editor_property("beat", [world(*q) for q in beat])
    c = cls("AHOmen")
    if c:
        a = spawn(c, world(*Y.PERCHES[4]) + X.Vector(0, 0, 105.), "The_Omen", group="Who")
        a.set_editor_property("perches", [world(*q) for q in [Y.PERCHES[4]] + Y.PERCHES[:4] + Y.PERCHES[5:]])
    for who, (x, y, yaw), up in (("Announcer", Y.ANNOUNCER, 1.02), ("Zero", Y.ZERO, 1.22)):
        c = cls("AH" + who)
        if c:
            spawn(c, world(x, y, up), "The_" + who, yaw=-yaw, group="Who")
    c = cls("AHGaze")
    if c:
        x0, y0, x1, y1 = Y.GAZE
        a = spawn(c, world((x0 + x1) / 2, (y0 + y1) / 2, 1.6), "The_Spot", pitch=-90., group="Who")
        a.set_editor_property("area_min", X.Vector(100. * x0, -100. * y1, 0.))
        a.set_editor_property("area_max", X.Vector(100. * x1, -100. * y0, 0.))
    c = cls("AHLooker")
    if c:
        for k, (x, y, kind) in enumerate(Y.LOOKERS):
            a = spawn(c, world(x, y, 1.), "Looker_%d" % k, yaw=51. * k, group="Who")
            a.set_editor_property("kind", kind)
    c = cls("AHVisitor")
    if c:
        for k, (x, y, woman) in enumerate(Y.VISITORS):
            a = spawn(c, world(x, y, 1.), "Visitor_%d" % k, yaw=90., group="Who")
            a.set_editor_property("woman", woman)
            a.set_editor_property("door", front)
    c = cls("AHPickup")
    if c:
        for k, (t, x, y, z, yaw) in enumerate(Y.PICKUPS):
            a = spawn(c, world(x, y, z + .002), "Pickup_%02d" % k, yaw=yaw, group="Game")
            a.set_editor_property("type", getattr(X.AHPickupType, t))
            if t == "GUN":
                a.set_editor_property("rounds", 8)
            again(a, world(x, y, z + .002))
    spawn(X.PlayerStart, world(*Y.START, 1.0), "PlayerStart", group="Game")

    # ---- air, and how it's seen
    fog = spawn(X.ExponentialHeightFog, world(50, 34, 0), "Air", group="Lights").get_component_by_class(X.ExponentialHeightFogComponent)
    for k, v in (("fog_density", .014), ("fog_height_falloff", .05), ("volumetric_fog", True), ("volumetric_fog_scattering_distribution", .5), ("volumetric_fog_distance", 6000.), ("fog_max_opacity", 1.)):
        if not put(fog, k, v):
            put(fog, "enable_volumetric_fog", v)
    for k in ("fog_inscattering_luminance", "fog_inscattering_color"):
        if put(fog, k, X.LinearColor(0, 0, 0, 1)):
            break
    ppv = spawn(X.PostProcessVolume, world(50, 34, 1), "RENDER_PostProcess", group="Lights")
    put(ppv, "unbound", True)
    put(ppv, "priority", 10.)
    s = ppv.get_editor_property("settings")
    for k, v in dict(auto_exposure_method=X.AutoExposureMethod.AEM_HISTOGRAM, auto_exposure_min_brightness=1.6, auto_exposure_max_brightness=60.0, auto_exposure_low_percent=70., auto_exposure_high_percent=95., auto_exposure_speed_up=2.,
                     auto_exposure_speed_down=.7, auto_exposure_bias=-.1, local_exposure_highlight_contrast_scale=.7, local_exposure_shadow_contrast_scale=1., bloom_intensity=.3, lens_flare_intensity=0., vignette_intensity=.22,
                     film_grain_intensity=0., scene_fringe_intensity=0., motion_blur_amount=.6, motion_blur_max=3., motion_blur_target_fps=60, lumen_final_gather_quality=1.2, lumen_reflection_quality=1., lumen_scene_detail=1.5,
                     lumen_skylight_leaking=0., lumen_max_roughness_to_trace_reflections=.5).items():
        put(s, "override_" + k, True)
        if not put(s, k, v):
            err("post process: " + k)
    put(s, "override_mega_lights", True) or put(s, "override_b_mega_lights", True)
    put(s, "mega_lights", True) or put(s, "b_mega_lights", True)
    import camera_ue59
    importlib.reload(camera_ue59)
    camera_ue59.film(s, "lockdown")
    camera_ue59.air(fog, "lockdown")
    ppv.set_editor_property("settings", s)

    nav = spawn(X.NavMeshBoundsVolume, world(50., 34., 2.), "NavMeshBounds", group="Game")
    nav.set_actor_scale3d(X.Vector(52., 29., 2.6))                                      # the brush is 2 m: floor only
    try:                                                                            # what time's done to it. The scans it's made of may not be here
        import dressing_ue59
        importlib.reload(dressing_ue59).dress("lockdown")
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
        looks()
    if what in ("all", "meshes"):
        meshes(sys.argv[2:])
    if what in ("all", "join"):
        join()
    if what in ("all", "map"):
        level()
    log("finished: " + what)


main()
