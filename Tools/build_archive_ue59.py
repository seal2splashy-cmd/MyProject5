"""
build_archive_ue59.py - run INSIDE the Unreal Editor 5.9, after the hospital's, the quarters' and the farm's have each been run once:
    py "C:/UE5Projects/MyProject5/Tools/build_archive_ue59.py"            everything
    py ".../build_archive_ue59.py" map | looks | meshes [SM_AH_A_Board ...] | join
Imports Assets/Archive and Assets/Textures/Archive into /Game/AnomalyHunter/Archive and builds /Game/Maps/AH_Archive from Tools/archive_layout.py.
join: the farm's lift comes here. Only replaces its own actors.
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
import archive_plan as P
import archive_layout as Y
for _m in (P, Y):
    importlib.reload(_m)

# the farm's importers, without running it
_src = os.path.join(PROJECT, "Tools", "build_farm_ue59.py")
_text = open(_src, encoding="utf-8").read().rstrip()
assert _text.endswith("main()")
F = {"__name__": "farm", "__file__": _src}
exec(compile(_text[:-len("main()")].replace("[farm]", "[archive]"), _src, "exec"), F)
H, HOSP, QUART, FARM = F["H"], F["HOSP"], F["QUART"], F["DST"]
DST = F["DST"] = "/Game/AnomalyHunter/Archive"
MAP, TAG = "/Game/Maps/AH_Archive", "AH_Archive"
SRC = os.path.join(PROJECT, "Assets", "Archive")
TEX = os.path.join(PROJECT, "Assets", "Textures", "Archive")
eal, put, err, folder, world, log, here = (F[k] for k in ("eal", "put", "err", "folder", "world", "log", "here"))


def look(slot):
    where = {"a_": DST, "q_": QUART, "f_": FARM}.get(slot[:2])
    return eal.load_asset("%s/Materials/MI_AH_%s" % (where, slot)) if where else H["look"](slot)


def looks():
    folder(DST + "/Textures")
    for f in sorted(os.listdir(TEX)):
        if f.endswith(".png"):
            F["picture"](os.path.join(TEX, f), "T_AH_A_" + f[:-4])
    ftex = lambda n: eal.load_asset(DST + "/Textures/T_AH_A_" + n) if n else F["tex"](None)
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
    big = ("Room_", "Cloth_", "LaneGround", "WoodGround", "FarmWalls")
    with X.ScopedSlowTask(len(names), "Archive meshes") as task:
        for n in names:
            task.enter_progress_frame(1, n)
            F["static"](os.path.join(SRC, n + ".fbx"), n, look, n[8:] not in Y.NOT_NANITE, 32 if n[8:].startswith(big) else 0)
    log("%d meshes" % len(names))


RAMPS = dict(GantryStair=(4., 5.2, .91, .5), FarmStair=(2.795, 3.25, .84, 0.))          # rise, going, width, and where its middle is
NO_COLLISION = ("Sign", "Bulkhead", "BigLamp", "h:speaker", "h:ceilinglight", "h:lamp", "h:strap_floor", "CardsFloor", "YourFile", "Numbers", "DoorCard", "Cloth", "LaneGrass", "Bracken", "Hooks", "Moon", "f:Rail", "f:Carcass", "f:Bedding", "Crane", "f:Jars")


def mesh(n):
    for k, where in (("h:", None), ("q:", QUART + "/Meshes/SM_AH_Q_"), ("f:", FARM + "/Meshes/SM_AH_F_")):
        if n.startswith(k):
            return eal.load_asset(where + n[2:] if where else HOSP + "/Meshes/SM_AH_" + H["MESH"][n[2:]])
    return eal.load_asset(DST + "/Meshes/SM_AH_A_" + n)


def join():
    """up from the farm"""
    q = "/Game/Maps/AH_Farm"
    les, sub = X.get_editor_subsystem(X.LevelEditorSubsystem), X.get_editor_subsystem(X.EditorActorSubsystem)
    if not eal.does_asset_exist(q):
        err("no farm to join it to")
        return
    les.load_level(q)
    for a in sub.get_all_level_actors():
        if a.get_actor_label() == "Lift_Departures":
            a.set_editor_property("next_level", X.Name(MAP))
            les.save_current_level()
            log("the farm's lift comes here now")
            return
    err("the farm has no Lift_Departures")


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
            a.set_folder_path(X.Name("Archive/" + group))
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
    WHERE = (("Room", "Shell"), ("Gantry", "Gantries"), ("Bridge", "Gantries"), ("Shut", "Vaults"), ("Vault", "Vaults"), ("Tree", "Wood"), ("Wedges", "Cage"))
    for p, x, y, z, yaw, tag, scale in Y.props():
        if p not in cache:
            cache[p] = mesh(p)
            if not cache[p]:
                err("no mesh for " + p)
        m = cache[p]
        if not m:
            continue
        a = spawn(X.StaticMeshActor, world(x, y, z), "%s_%03d" % (p.replace("h:", "H_").replace("q:", "Q_").replace("f:", "F_"), n), yaw=-yaw, tags=("Speaker",) if p == "h:speaker" else (tag,) if tag else (), group=next((g for k, g in WHERE if p.startswith(k)), "Things"))
        c = a.static_mesh_component
        c.set_static_mesh(m)
        if scale != 1.:
            a.set_actor_scale3d(X.Vector(scale, scale, scale))
        if tag and p == "h:ceilinglight":
            for i, s in enumerate(m.get_editor_property("static_materials")):
                if str(s.get_editor_property("material_slot_name")).split(".")[0] == "bulb":
                    c.set_material(i, H["look"]("tube"))
        if p == "BigLamp" and not tag:                                               # that one's gone
            for i, s in enumerate(m.get_editor_property("static_materials")):
                if str(s.get_editor_property("material_slot_name")).split(".")[0] == "a_bulb":
                    c.set_material(i, H["look"]("dark"))
        if p.startswith(NO_COLLISION):
            c.set_collision_profile_name("NoCollision")
        if p.startswith(("Bracken", "LaneGrass", "Hedge")):
            put(c, "affect_distance_field_lighting", False)
        loose_ue59.loosen(c)
        n += 1
        if p in RAMPS:                                                              # a slope just over the treads: you walk up it, instead of climbing every one
            rise, go, wide, mid = RAMPS[p]
            t, q = math.atan2(rise, go), math.radians(yaw)
            steps = round(go / .255)
            x0, x1 = -go / steps, go * (1. - 1. / steps)
            u, w, long = (x0 + x1) / 2 + .05 * math.sin(t), rise / 2 + .015 - .05 * math.cos(t), math.hypot(x1 - x0, rise)
            r = spawn(X.StaticMeshActor, world(x + u * math.cos(q) - mid * math.sin(q), y + u * math.sin(q) + mid * math.cos(q), z + w), "Ramp_%03d" % n, group="Gantries")
            r.set_actor_rotation(X.Rotator(roll=0., pitch=math.degrees(t), yaw=-yaw), False)
            r.set_actor_scale3d(X.Vector(long, wide, .1))
            r.static_mesh_component.set_static_mesh(eal.load_asset("/Engine/BasicShapes/Cube"))
            r.static_mesh_component.set_collision_profile_name("InvisibleWall")
            r.static_mesh_component.set_visibility(False)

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
        put(c, "volumetric_scattering_intensity", 1.6 if kind == "spot" and far else .8)

    # ---- doors. The iron ones they won't touch: they don't open them, and there's no way through on their map
    c = cls("AHDoor")
    if c:
        for a_, b_, x, y, turn, w, h, two, iron in Y.doors():
            d = spawn(c, world(x, y), "Door_%s_%s" % (a_, b_), yaw=0. if turn else 90., tags=("Iron",) if iron else (), group="Doors")
            leaf = eal.load_asset(DST + "/Meshes/SM_AH_A_IronDoor") if iron else eal.load_asset(QUART + "/Meshes/SM_AH_Q_DoorLeaf") if w < 1 else eal.load_asset(HOSP + "/Meshes/SM_AH_SwingDoor")
            for k, v in (("width", 100. * w - 3.2), ("height", 100. * h - 2.), ("double_door", two), ("show_frame", False), ("open_angle", 98.), ("leaf_mesh", leaf), ("enemies_can_open", not iron)):
                put(d, k, v, True)
            again(d, world(x, y))
            if iron:
                v = spawn(X.NavModifierVolume, world(x, y, 1.), "NoWay_%s" % a_, group="Doors")
                v.set_actor_scale3d(X.Vector(.9 if not turn else .35, .35 if not turn else .9, 1.4))
                v.set_editor_property("area_class", X.NavArea_Null)
        d = spawn(c, world(63., 23.9), "Door_Cage", yaw=90., group="Doors")
        for k, v in (("width", 108.), ("height", 212.), ("double_door", False), ("show_frame", False), ("open_angle", 100.), ("leaf_mesh", eal.load_asset(DST + "/Meshes/SM_AH_A_CageDoor")), ("enemies_can_open", False)):
            put(d, k, v, True)
        again(d, world(63., 23.9))

    # ---- how the floor works
    c = cls("AHBadLights")
    if c:
        spawn(c, world(54., 36., 3.), "BadLights", group="Game")
    WHO = ("lane", "farmhouse", "wood", "theatre")
    c, vaults = cls("AHVault"), {}
    if c:
        for i, r in enumerate(WHO + ("cage",)):
            x, y = Y.middle("stack", r)
            x0, y0, w, d, h = P.ROOMS[r][:5]
            a = spawn(c, world(x, y), "Vault_%d" % Y.OWN[r], yaw=0. if y == 30 else 180., group="Vaults")
            for q, v in (("whose", getattr(X.AHOwner, ("SHUCK", "RAWHEAD", "CALLER", "FETCH", "NONE")[i])), ("number", Y.OWN[r]), ("room_min", X.Vector(100. * x0, -100. * (y0 + d), -100.)), ("room_max", X.Vector(100. * (x0 + w), -100. * y0, 100. * h)), ("start_shut", False)):
                a.set_editor_property(q, v)
            again(a, world(x, y))
            vaults[r] = a
    c = cls("AHVaultLever")
    if c and vaults:
        for k, (r, x, y, yaw) in enumerate(Y.levers()):
            a = spawn(c, world(x, y), "Lever_%d_%s" % (Y.OWN[r], "back" if k % 2 else "hall"), yaw=-yaw, group="Vaults")
            a.set_editor_property("vault", vaults[r])
            again(a, world(x, y))
    c = cls("AHArchive")
    if c:
        a = spawn(c, world(54., 36., 5.), "The_Archive", group="Game")
        a.set_editor_property("board_lamps", [world(*Y.BOARD_LAMPS[Y.OWN[r]]) for r in WHO])
    c = cls("AHLure")
    if c:
        HALF = dict(LANTERN=.16, BLOOD=.14, BELL=.128)
        for k, (t, x, y, z) in enumerate(Y.LURES):
            a = spawn(c, world(x, y, z + HALF[t] + .004), "%s_%d" % (t.title(), k), yaw=40. * k, tags=("OnShelf",) if z > .5 else (), group="Game")
            a.set_editor_property("kind", getattr(X.AHLureKind, t))
            if t == "LANTERN" and z < .5:
                put(a, "start_out", True, True)                       # or Shuck goes straight to it
            again(a, world(x, y, z + HALF[t] + .004))
    c = cls("AHNote")
    if c:
        for t, x, y, z, yaw in Y.papers():
            a = spawn(c, world(x, y, z), "Note_" + t.title(), yaw=-yaw, group="Game")
            a.set_editor_property("which", getattr(X.AHNoteKind, t))
            if z < 1.3:
                a.set_actor_scale3d(X.Vector(1.4, 4., .5))
    c = cls("AHScale")
    if c:
        spawn(c, world(91., 21.), "The_Scale", group="Game")
    c = cls("AHLift")
    if c:
        a = spawn(c, world(*Y.LIFT_IN), "Lift_Arrivals", yaw=90., group="Game")
        put(a, "arrive", True, True)
        a = spawn(c, world(*Y.LIFT_OUT), "Lift_Departures", yaw=-90., group="Game")
        for k, v in (("needs_register", True), ("journey", 42.), ("next_level", X.Name("/Game/Maps/AH_Lockdown")), ("last_line", "The first floor under the ground. Run build_lockdown_ue59.py")):
            put(a, k, v, True)
    for who, up in (("Shuck", .86), ("Rawhead", 1.), ("Caller", 1.1), ("Borrowed", 1.), ("Hush", .75)):
        c = cls("AH" + who)
        for k, (x, y, yaw) in enumerate(Y.FOES[who] if c else ()):
            spawn(c, world(x, y, up), "%s_%d" % (who, k), yaw=-yaw - 90. if who in ("Shuck", "Hush") else -yaw, group="Game")
    c = cls("AHFetch")
    if c:
        spawn(c, world(33.4, 24.6, 1.), "The_Fetch", group="Game")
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
    fog = spawn(X.ExponentialHeightFog, world(54, 36, 0), "Air", group="Lights").get_component_by_class(X.ExponentialHeightFogComponent)
    for k, v in (("fog_density", .014), ("fog_height_falloff", .05), ("volumetric_fog", True), ("volumetric_fog_scattering_distribution", .5), ("volumetric_fog_distance", 6000.), ("fog_max_opacity", 1.)):
        if not put(fog, k, v):
            put(fog, "enable_volumetric_fog", v)
    for k in ("fog_inscattering_luminance", "fog_inscattering_color"):
        if put(fog, k, X.LinearColor(0, 0, 0, 1)):
            break
    ppv = spawn(X.PostProcessVolume, world(54, 36, 1), "RENDER_PostProcess", group="Lights")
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
    camera_ue59.film(s, "archive")
    camera_ue59.air(fog, "archive")
    ppv.set_editor_property("settings", s)

    nav = spawn(X.NavMeshBoundsVolume, world(49., 39., 2.5), "NavMeshBounds", group="Game")
    nav.set_actor_scale3d(X.Vector(51., 30., 3.2))                                      # the brush is 2 m: up to the first gantry
    try:                                                                            # what time's done to it. The scans it's made of may not be here
        import dressing_ue59
        importlib.reload(dressing_ue59).dress("archive")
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
