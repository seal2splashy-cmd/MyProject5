"""peel_ue59.py - run INSIDE the Unreal Editor 5.9, after a floor's been built and dressed:   py ".../peel_ue59.py" meshes    then    py ".../peel_ue59.py" [floor ...]
Curls of paint and wallpaper, where peel.py says. They wear the same look as the wall they've come off, so they always match it. Each one's checked against the wall that's really there: all of it has to be flat behind.
Only replaces its own actors."""
import importlib
import os
import sys

import unreal as X

PROJECT = X.Paths.convert_relative_path_to_full(X.Paths.project_dir())
sys.path.insert(0, os.path.join(PROJECT, "Tools"))
import peel
importlib.reload(peel)

eal, mel, tools = X.EditorAssetLibrary, X.MaterialEditingLibrary, X.AssetToolsHelpers.get_asset_tools()
SRC, DST, TAG = os.path.join(PROJECT, "Assets", "Surfaces", "Peel"), "/Game/AnomalyHunter/Surfaces/Peel", "AH_Peel"
MAPS = dict(hospital="AH_Hospital_F1", quarters="AH_Quarters", farm="AH_Farm", archive="AH_Archive", lockdown="AH_Lockdown")
UNDER = dict(q_concrete=(.100, .094, .080), q_ceiling=(.17, .150, .115), h_plaster=(.150, .118, .082), q_plaster=(.135, .105, .072), q_white=(.150, .118, .082), l_block=(.105, .098, .082), q_paper_a=(.205, .160, .105), q_paper_b=(.205, .160, .105))
BACK = dict(q_paper_a=(.37, .31, .215), q_paper_b=(.37, .31, .215))
def world(p): return X.Vector(100. * p[0], -100. * p[1], 100. * p[2])
def way(v): return X.Vector(float(v[0]), -float(v[1]), float(v[2]))
def put(o, k, v):
    try:
        o.set_editor_property(k, v)
    except Exception as e:
        X.log_warning("[peel] %s: %s" % (k, e))


def meshes():
    if not eal.does_directory_exist(DST):
        eal.make_directory(DST)
    T = []
    for f in sorted(os.listdir(SRC)):
        if not f.endswith(".fbx"):
            continue
        o, t = X.FbxImportUI(), X.AssetImportTask()
        for k, v in (("import_mesh", True), ("import_as_skeletal", False), ("mesh_type_to_import", X.FBXImportType.FBXIT_STATIC_MESH), ("import_materials", False), ("import_textures", False)):
            put(o, k, v)
        d = o.get_editor_property("static_mesh_import_data")
        for k, v in (("combine_meshes", True), ("auto_generate_collision", False), ("generate_lightmap_u_vs", False), ("vertex_color_import_option", X.VertexColorImportOption.REPLACE), ("normal_import_method", X.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)):
            put(d, k, v)
        for k, v in (("filename", os.path.join(SRC, f)), ("destination_path", DST), ("destination_name", f[:-4]), ("automated", True), ("replace_existing", True), ("save", False), ("options", o)):
            t.set_editor_property(k, v)
        T.append(t)
    tools.import_asset_tasks(T)
    for t in T:
        m = eal.load_asset(DST + "/" + t.get_editor_property("destination_name"))
        if not m:
            X.log_error("[peel] no " + t.get_editor_property("destination_name"))
            continue
        n = m.get_editor_property("nanite_settings")
        put(n, "enabled", True)
        put(n, "fallback_percent_triangles", .12)                            # what the rays see of it
        m.set_editor_property("nanite_settings", n)
        eal.save_loaded_asset(m)
        b = m.get_bounding_box()
        X.log("[peel] %s: %s  %s to %s" % (m.get_name(), [str(s.get_editor_property("material_slot_name")) for s in m.get_editor_property("static_materials")], b.min, b.max))


LOOKS, WALLS = {}, {}


def wall(look):
    if not WALLS:
        for a in X.AssetRegistryHelpers.get_asset_registry().get_assets_by_path("/Game/AnomalyHunter", recursive=True):
            n = str(a.asset_name)
            if n.startswith("MI_AH_") and "/Materials" in str(a.package_path):
                WALLS.setdefault("h_" + n[11:] if n.startswith("MI_AH_Hosp_") else n[6:], str(a.package_name))
    return WALLS.get(look)


def looks(look):
    """that wall's own look three times over: as it is, with all the paint off it, and from behind"""
    if look in LOOKS:
        return LOOKS[look]
    p = wall(look)
    if not p:
        X.log_error("[peel] no look called " + look)
        LOOKS[look] = None
        return None
    base, o = eal.load_asset(p), {}
    for k in ("paint", "bare", "back"):
        n = "MI_AH_Peel_%s_%s" % (look, k)
        mi = eal.load_asset(DST + "/" + n) if eal.does_asset_exist(DST + "/" + n) else tools.create_asset(n, DST, X.MaterialInstanceConstant, X.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, base)
        num = lambda q, v: mel.set_material_instance_scalar_parameter_value(mi, q, float(v))
        for q, v in (("LowDirt", 0), ("Hands", 0), ("Runs", .35), ("Edge", 0), ("Wet", 0), ("Dust", .35), ("Scratch", 0), ("Chips", 0 if k == "paint" else 9.), ("UnderRough", .93)):
            num(q, v)
        # some walls are a picture of paint coming off. The real thing's got to be plainer than that, or you can't tell it from the picture
        if look not in peel.PAPER:
            num("Tint", .22 if k == "paint" else .75)
            num("Relief", .30 if k == "paint" else 1.)
        if k == "bare" and eal.does_asset_exist("/Game/AnomalyHunter/Surfaces/Textures/T_S_Concrete_C") and look not in peel.PAPER:
            for q, t in (("SetColour", "C"), ("SetRelief", "R")):
                mel.set_material_instance_texture_parameter_value(mi, q, eal.load_asset("/Game/AnomalyHunter/Surfaces/Textures/T_S_Concrete_" + t))
            num("SetSize", 1.1)
            mel.set_material_instance_vector_parameter_value(mi, "SetMean", X.LinearColor(.213, .203, .182, 1.))
        c = UNDER.get(look) if k == "bare" else BACK.get(look, (.36, .335, .28)) if k == "back" else None
        if c:
            mel.set_material_instance_vector_parameter_value(mi, "Under", X.LinearColor(c[0], c[1], c[2], 1.))
        mel.update_material_instance(mi)
        eal.save_loaded_asset(mi)
        o[k] = mi
    LOOKS[look] = o
    return o


BLIND = []


def hit(w, p, z, front=22., behind=9., look=None):
    """what's really there: where it is along z from p (cm), if it's flat on to us"""
    h = X.SystemLibrary.line_trace_single(w, p + z * front, p - z * behind, X.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], X.DrawDebugTrace.NONE, True)
    if not h:
        return None
    t = h.to_tuple()
    if not t[0] or t[7].dot(z) < .97:
        return None
    if look:                                                                 # is it that wall, or have they tiled it?
        try:
            m = t[10].get_material_from_collision_face_index(t[-3])
            m = m[0] if isinstance(m, tuple) else m
        except Exception as e:
            BLIND.append(str(e))
            m = None
        if m and look not in str(m.get_name()).replace("MI_AH_Hosp_", "MI_AH_h_"):
            return None
    return (t[5] - p).dot(z)


def place(floor):
    sub, lib = X.get_editor_subsystem(X.EditorActorSubsystem), X.MathLibrary
    for a in sub.get_all_level_actors():
        if TAG in [str(t) for t in a.get_editor_property("tags")]:
            sub.destroy_actor(a)
    w = X.get_editor_subsystem(X.UnrealEditorSubsystem).get_editor_world()
    M, n, why, last = {}, 0, dict(none=0, uneven=0), True
    for o in peel.floor(floor):
        k = o["mesh"]
        L = looks(o["look"])
        m = M.setdefault(k, eal.load_asset(DST + "/SM_AH_Peel_" + k))
        if not L or not m:
            continue
        x, z, p, s = way(o["x"]), way(o["z"]), world(o["at"]), o["size"]
        litter = k.startswith("Litter")
        if litter and not last and abs(o["z"][2]) > .5:                      # nothing came off, so there's nothing to have landed
            continue
        y = z.cross(x)
        if litter:
            D = [hit(w, p + z * 4., z, 20., 20.)]
            D = [None if d is None else d + 4. for d in D]
        elif k.startswith("Paper"):
            W, H = peel.WIDE[k]
            D = [hit(w, p + x * (100. * W * s * i) - y * (100. * H * s * j), z) for i, j in ((-.9, .04), (.9, .04), (-.9, .5), (.9, .5), (0., 1.), (-.9, 1.), (.9, 1.))]
            D[4] = hit(w, p - y * (50. * H * s), z, look=o["look"])
        else:
            B = m.get_bounding_box()
            D = [hit(w, p + x * (s * i) + y * (s * j), z, look=o["look"]) for i in (B.min.x * .92, 0., B.max.x * .92) for j in (B.min.y * .92, 0., B.max.y * .92)]
        lumpy = floor == "hospital" and not litter                           # its plaster's really got lumps in it: small ones only, and they sit on the high spots
        if lumpy:
            D = [d for d in D if d is not None] if D.count(None) < 3 and m.get_bounding_box().max.x * s < 40. else [None]
        good = None not in D and max(D) - min(D) < (1.3 if lumpy else .35) and abs(D[0]) < 9.
        if not litter:
            last = good
        if not good:
            why["none" if None in D else "uneven"] += 1
            continue
        a = sub.spawn_actor_from_class(X.StaticMeshActor, p + z * (max(D) + .01 if not lumpy else max(D) - .12), X.Rotator())
        a.set_editor_property("tags", [X.Name(TAG)])
        a.set_actor_label("Peel_%s_%04d" % (k, n))
        a.set_folder_path(X.Name("Dressing/Peel"))
        a.set_actor_rotation(lib.make_rot_from_xz(x, z), False)
        a.set_actor_scale3d(X.Vector(s, s, s))
        c = a.static_mesh_component
        c.set_static_mesh(m)
        for i, q in enumerate(m.get_editor_property("static_materials")):
            v = L.get(str(q.get_editor_property("material_slot_name")).split(".")[0])
            if v:
                c.set_material(i, v)
        c.set_collision_profile_name("NoCollision")
        put(c, "affect_distance_field_lighting", False)
        put(c, "can_character_step_up_on", X.CanBeCharacterBase.ECB_NO)
        n += 1
    if BLIND:
        X.log_warning("[peel] can't tell what a wall's made of: " + BLIND[0])
    X.log("[peel] %s: %d put up, not put up %s" % (floor, n, why))


def run(names=()):
    les = X.get_editor_subsystem(X.LevelEditorSubsystem)
    for f in names or MAPS:
        if eal.does_asset_exist("/Game/Maps/" + MAPS[f]):
            # a map that's only just been opened has no walls to feel for: they're still being got ready. So open it, wait, and then run this
            if X.get_editor_subsystem(X.UnrealEditorSubsystem).get_editor_world().get_name() != MAPS[f]:
                les.load_level("/Game/Maps/" + MAPS[f])
            place(f)
            les.save_current_level()


if __name__ in ("__main__", "x"):
    a = sys.argv[1:]
    if "meshes" in a:
        meshes()
        a = [q for q in a if q != "meshes"]
        if a:
            run(a)
    else:
        run(a)
