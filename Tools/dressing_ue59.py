"""
dressing_ue59.py - run INSIDE the Unreal Editor 5.9, after a floor's map has been built:
    py "C:/UE5Projects/MyProject5/Tools/dressing_ue59.py" prime                         the first time, on its own: gets the scans ready
    py "C:/UE5Projects/MyProject5/Tools/dressing_ue59.py" lockdown [archive ...]      (nothing: every floor there is)
Leaks, dirt, patches, oil, rubble and cables, where dressing.py says. They're the Derelict Corridor sample's scans, and the Megascans that were added on top: none of those are in the repo, and whatever isn't there is left out.
Only replaces its own actors.
"""
import hashlib
import importlib
import inspect
import os
import sys

import unreal

X = unreal
PROJECT = X.Paths.convert_relative_path_to_full(X.Paths.project_dir())
sys.path.insert(0, os.path.join(PROJECT, "Tools"))
import clutter
importlib.reload(clutter)
import dressing as D
importlib.reload(D)

eal, mel, tools = X.EditorAssetLibrary, X.MaterialEditingLibrary, X.AssetToolsHelpers.get_asset_tools()
MP, ST, TC = X.MaterialProperty, X.MaterialSamplerType, X.TextureCompressionSettings
DST, TAG = "/Game/AnomalyHunter/Surfaces/Decals", "AH_Dressing"
SCAN, FAB = "/Game/DerelictCorridor/Assets/", "/Game/Fab/Megascans/3D/"
def log(m): X.log("[dressing] " + m)
def err(m): X.log_error("[dressing] " + m)


# kind: its folder, does it have a shape of its own (or does it just stain what's there), how far it's faded at the sides and at the ends, strength, tint, extra roughness
PICTURES = dict(leak_wide=("Ind_Decal_Leak_10", 0, .05, 0, 1.7, (1, 1, 1), -.05), leak_thick=("Ind_Decal_Leak_02", 0, .06, 0, 1.4, (1, 1, 1), 0), leak_dry=("Ind_Decal_Leak_06", 0, .08, 0, 1.5, (1, 1, 1), 0), leak_streaks=("Ind_Decal_Leak_18", 0, .10, 0, 1.55, (1, 1, 1), 0), leak_wedge=("Ind_Decal_Leak_Concrete_01", 0, .05, 0, 1.7, (1, 1, 1), -.05),
                leak_point=("Ind_Decal_Leak_Concrete_02", 0, .05, 0, 1.7, (1, 1, 1), 0), leak_spread=("Ind_Decal_Leak_Concrete_03", 0, .05, 0, 1.6, (1, 1, 1), 0), leak_rust=("Ind_Decal_Leak_Rust_02", 0, .05, 0, 1.4, (.8, .75, .7), 0), leak_tiles=("Ind_Decal_Leak_Tiled_01", 0, .12, 0, 1.3, (1, 1, 1), 0), dirt=("Ind_Aba_Decal_Dirt_Tiled_01", 0, .14, 0, 1.15, (.8, .75, .7), .1),
                plaster=("Ind_Decal_Patch_Concrete_Plaster_01", 1, .02, .02, 1., (.62, .60, .58), 0), chase=("Ind_Decal_Patch_Concrete_Narrow_01", 1, .02, .06, 1., (.60, .58, .54), 0), patch=("Ind_Decal_Patch_Concrete_01", 1, .02, .02, .9, (.42, .41, .38), 0), dust=("Nature_Decal_Debris_Dirt_02", 0, .02, .02, .95, (.50, .48, .46), .1), rubble=("Nature_Decal_Pile_Rubble_02", 1, .02, .02, 1., (.7, .7, .7), 0),
                soil=("Nature_Decal_Pile_02", 1, .02, .02, 1., (.8, .8, .8), 0), mud=("Nature_Decal_Stain_Mud_02", 0, .30, .30, 1.1, (.55, .52, .48), 0), wash=("Nature_Decal_Stain_Mud_09", 0, .30, .30, 1.3, (.55, .52, .48), 0), oil=("Urb_Decal_Stain_Oil_04", 0, .04, .04, .92, (1, 1, 1), -.3), grate=("Ind_Road_Decal_Metal_Rusty_01", 1, 0, 0, 1., (.8, .8, .8), 0), rustpanel=("Urb_Decal_Panel_Metal_Rusty_01", 0, .06, .06, 1., (1, 1, 1), 0))
_c, _r, _w = SCAN + "Fab/Megascans/3D/Ind_Rubble_Debris_Concrete_Pack_01/SM_Ind_Rubble_Debris_Concrete_Pack_01_", SCAN + "Fab/Megascans/3D/", SCAN + "Custom/Cables/SM_Cables_01_"
# kind: the meshes it can be, how much of it's sunk into the floor
THINGS = dict(crumbs_a=([_c + "A"], .16), crumbs_b=([_c + "B"], .16), crumbs_c=([_c + "C"], .16), crumbs_d=([_c + "D"], .16), crumbs_e=([_c + "E"], .16), crumbs_f=([_c + "F"], .16), heap_a=([_r + "Ind_Rubble_Pile_Debris_Concrete_M_01/SM_Ind_Rubble_Pile_Debris_Concrete_M_01"], .08), heap_b=([_r + "Ind_Rubble_Pile_Debris_Concrete_M_05/SM_Ind_Rubble_Pile_Debris_Concrete_M_05"], .08),
              gravel=([_r + "Ind_Rubble_Debris_Pile_Gravel_M_01/SM_Ind_Rubble_Debris_Pile_Gravel_M_01"], .12), wire_thin=([_w + "Cables_Wall_Thin_01"], 0), wire_med=([_w + "Cables_Wall_Medium_01"], 0), wire_one=([_w + "Cable_Wall_Single_01"], 0), wire_thin_loose=([_w + "Cables_Wall_Thin_02"], 0), cable_a=([_w + "Cables_Hanging_01"], 0), cable_b=([_w + "Cables_Hanging_02"], 0), cable_c=([_w + "Cables_Hanging_05"], 0),
              news=([FAB + "Urban_Trash_Newspaper_Crumpled_01_yeilajv/Medium/SM_yeilajv_tier_2/StaticMeshes/SM_yeilajv_tier_2"], .02), cup=([FAB + "Urban_Trash_Cup_Paper_Crumpled_01_ylumejf/Medium/SM_ylumejf_tier_2/StaticMeshes/SM_ylumejf_%d" % k for k in (0, 1)], 0), cup_b=([FAB + "Urban_Trash_Cup_Paper_White_yltkdcm/Medium/SM_yltkdcm_tier_2/StaticMeshes/SM_yltkdcm_%d" % k for k in (0, 1, 2)], 0),
              can=([FAB + "Urban_Trash_Container_Can_Metal_Crumpled_01_xmpkcf2/Medium/SM_xmpkcf2_tier_2/StaticMeshes/SM_xmpkcf2_tier_2"], 0), card=([_r + "Ind_Ware_Storage_Sheet_Cardboard_Flat_06/SM_Ind_Ware_Storage_Sheet_Cardboard_Flat_06_B"], .1), paper=([FAB + "Urban_Trash_Pile_Bundled_Paper_Weathered_01_yeihejd/Medium/SM_yeihejd_tier_2/StaticMeshes/SM_yeihejd_tier_2"], .03))


THINGS.update({k: ([p], .02) for k, p in dict(
    pipe=_r + "Ind_Set_Pipe_Metal_Mod_01/SM_Ind_Set_Pipe_Metal_Mod_01_F", clamp=_r + "Ind_Set_Pipe_Metal_Mod_01/SM_Ind_Set_Pipe_Metal_Mod_01_C", elbow=_r + "Ind_Set_Pipe_Metal_Mod_01/SM_Ind_Set_Pipe_Metal_Mod_01_A", thin=_r + "Ind_Con_Set_Pipe_PVC_Mod_01/SM_Ind_Con_Set_Pipe_PVC_Mod_01_C",
    bend=_r + "Ind_Con_Set_Pipe_PVC_Mod_01/SM_Ind_Con_Set_Pipe_PVC_Mod_01_D", bracket=SCAN + "Custom/Bracket/SM_Bracket_01", wire_up=_w + "Cable_Wall_Single_05", heater=_r + "Urb_Office_Heater_White_Old_01/SM_Urb_Office_Heater_White_Old_01", vent=SCAN + "Custom/Vents/SM_WallVent_01",
    shelf=_r + "Ind_Ware_Storage_Shelf_Metal_Rusted_01/SM_Ind_Ware_Storage_Shelf_Metal_Rusted_01", cabinet=_r + "Ind_Ware_Storage_Cabinet_Metal_Rusty_01/SM_Ind_Ware_Storage_Cabinet_Metal_Rusty_01", ecab=_r + "Ind_Ware_Cabinet_Electric_Metal_Dirty_01/SM_Ind_Ware_Cabinet_Electric_Metal_Dirty_01",
    rcab=_r + "Urb_Road_Cabinet_Electric_Metal_01/SM_Urb_Road_Cabinet_Electric_Metal_01", tcrate=_r + "Ind_Ware_Storage_Crate_Trap_Covered_03/SM_Ind_Ware_Storage_Crate_Trap_Covered_03", pallet=_r + "Ind_Ware_Storage_Pallet_Wood_Worn_01/SM_Ind_Ware_Storage_Pallet_Wood_Worn_01", table=_r + "Ind_Ware_Furn_Table_Wood_Worn_01/SM_Ind_Ware_Furn_Table_Wood_Worn_01_A",
    truck=_r + "Ind_Ware_Equipment_Handtruck_Metal_Worn_01/SM_Ind_Ware_Equipment_Handtruck_Metal_Worn_01_A", beam=_r + "Ind_Con_Supplies_Beam_Metal_Rusty_02/SM_Ind_Con_Supplies_Beam_Metal_Rusty_02_A", board=_r + "Ind_Con_Supplies_Plank_Wood_Long_01/SM_Ind_Con_Supplies_Plank_Wood_Long_01",
    barrel_a=FAB + "Rusty_Metal_Barrel_teraccgda/Medium/teraccgda_tier_2/StaticMeshes/teraccgda_tier_2", barrel_b=FAB + "Rusty_Metal_Barrel_ui1maewga/Medium/ui1maewga_tier_2/StaticMeshes/ui1maewga_tier_2", bag_a=FAB + "Trash_Bag_vcblbchga/Medium/vcblbchga_tier_2/StaticMeshes/vcblbchga_tier_2", bag_b=FAB + "Trash_Bag_vdkiejjga/Medium/vdkiejjga_tier_2/StaticMeshes/vdkiejjga_tier_2",
    dustbin=FAB + "Urban_Trash_Dustbin_Capped_Metal_Old_yfykbhi/Medium/SM_yfykbhi_tier_2/StaticMeshes/SM_yfykbhi_tier_2", boxes=FAB + "Urban_Trash_Box_Bundled_Cardboard_Small_01_yfkhcex/Medium/SM_yfkhcex_tier_2/StaticMeshes/SM_yfkhcex_tier_2", food=FAB + "Urban_Trash_Food_Pile_Mixed_Rotten_02_ybwgecyh4jgns/Medium/SM_ybwgecyh4jgns_tier_2/StaticMeshes/SM_ybwgecyh4jgns_tier_2",
    fchair=FAB + "Dirty_Metal_Chair_ukikdggbw/Medium/SM_ukikdggbw_tier_2/StaticMeshes/SM_ukikdggbw_tier_2",
    bulkhead=_r + "Ind_Ware_Light_Bulkhead_Metal_Caged_01/SM_Ind_Ware_Light_Bulkhead_Metal_Caged_01_A", box_a=_r + "Ind_Aba_Box_Electric_Metal_Worn_01/SM_Ind_Aba_Box_Electric_Metal_Worn_01", box_b=_r + "Ind_Aba_Box_Electric_Metal_Worn_02/SM_Ind_Aba_Box_Electric_Metal_Worn_02",
    box_c=_r + "Ind_Aba_Box_Electric_Metal_Worn_03/SM_Ind_Aba_Box_Electric_Metal_Worn_03", box_d=_r + "Ind_Aba_Box_Electric_Metal_Pristine_01/SM_Ind_Aba_Box_Electric_Metal_Pristine_01", box_e=_r + "Urb_Street_ElectricalBox_Metal_Worn_01/SM_Urb_Street_ElectricalBox_Metal_Worn_01",
    box_f=_r + "Ind_Fact_Panel_ElectricalBox_Metal_Worn_01/SM_Ind_Fact_Panel_ElectricalBox_Metal_Worn_01", toolbox=_r + "Ind_OW_Equipment_Toolbox_Metal_Green_01/SM_Ind_OW_Equipment_Toolbox_Metal_Green_01", gas=_r + "Ind_AbaFact_Tank_Gas_Metal_Worn_02/SM_Ind_AbaFact_Tank_Gas_Metal_Worn_02",
    coil=_r + "Ind_Ware_Equipment_Cable_Rubber_Black_01/SM_Ind_Ware_Equipment_Cable_Rubber_Black_01", milk=_r + "Ind_Ware_Storage_Crate_Plastic_White_01/SM_Ind_Ware_Storage_Crate_Plastic_White_01", stool=_r + "Res_Furn_Stool_Metal_Worn_01/SM_Res_Furn_Stool_Metal_Worn_01",
    card_up=_r + "Ind_Ware_Storage_Sheet_Cardboard_Flat_06/SM_Ind_Ware_Storage_Sheet_Cardboard_Flat_06_A", plank=_r + "Ind_Rubble_Debris_Plank_Wood_Broken_01/SM_Ind_Rubble_Debris_Plank_Wood_Broken_01", stick=_r + "His_Med_Debris_Piece_Wood_Damaged_02/SM_His_Med_Debris_Piece_Wood_Damaged_02",
    slab_a=SCAN + "Custom/Modules/Ceiling/Tiles/SM_Tile_04", slab_b=SCAN + "Custom/Modules/Ceiling/Tiles/SM_Tile_05", slab_c=SCAN + "Custom/Modules/Ceiling/Tiles/SM_Tile_06", slab_d=SCAN + "Custom/Modules/Ceiling/Tiles/SM_Tile_09",
    **{"oil_" + q.lower(): _r + "Ind_Container_Oil_Plastic_Pack_01/SM_Ind_Container_Oil_Plastic_Pack_01_" + q for q in "ABDE"}, **{"tin_" + q.lower(): _r + "Ind_Container_Metal_Set_01/SM_Ind_Container_Metal_Set_01_" + q for q in "AD"}).items()})


def world(p): return X.Vector(100. * p[0], -100. * p[1], 100. * p[2])
def way(v): return X.Vector(float(v[0]), -float(v[1]), float(v[2]))
def put(o, k, v):
    try:
        o.set_editor_property(k, v)
        return True
    except Exception:
        return False


# ------------------------------------------------------------------------------------------------ the pictures
def pictures(folder):
    """its colour (and shape), relief and roughness: whichever there are"""
    o = {}
    for p in sorted(eal.list_assets(SCAN + "Fab/Megascans/Decals/" + folder, True)) if eal.does_directory_exist(SCAN + "Fab/Megascans/Decals/" + folder) else []:
        n = p.rsplit(".", 1)[-1]
        k = next((k for k, e in (("Picture", ("_B-O", "_B-O1")), ("Relief", ("_N", "_N1")), ("Rough", ("_ORM", "_ORM1", "_ORMO"))) if n.endswith(e)), None)
        if n.startswith("T_") and k and k not in o:
            o[k] = eal.load_asset(p)
    return o


def sampler(t):
    c, v = t.get_editor_property("compression_settings"), bool(t.get_editor_property("virtual_texture_streaming"))
    k = "NORMAL" if c == TC.TC_NORMALMAP else "MASKS" if c == TC.TC_MASKS else "COLOR" if t.get_editor_property("srgb") else "LINEAR_COLOR"
    return getattr(ST, "SAMPLERTYPE_" + ("VIRTUAL_" if v else "") + k), ("v" if v else "") + k


def master(T, deep):
    """one for every way of storing them. deep: it's got a surface of its own. The rest only change the colour of what's there, so the blocks still show through"""
    what = "%s %s %s" % (deep, sorted((k, sampler(t)[1]) for k, t in T.items()), inspect.getsource(master))
    name = "M_AH_Scan_" + hashlib.md5(what.encode()).hexdigest()[:6]
    if eal.does_asset_exist(DST + "/" + name):
        return eal.load_asset(DST + "/" + name)
    m = tools.create_asset(name, DST, X.Material, X.MaterialFactoryNew())
    put(m, "blend_mode", X.BlendMode.BLEND_TRANSLUCENT)                      # this first, or it complains
    put(m, "material_domain", X.MaterialDomain.MD_DEFERRED_DECAL)
    E = [0]
    def e(cls, **kw):
        E[0] += 1
        o = mel.create_material_expression(m, getattr(X, "MaterialExpression" + cls), -1400 + 260 * (E[0] % 5), 190 * (E[0] // 5))
        for k, v in kw.items():
            if not put(o, k, v):
                err("%s.%s" % (cls, k))
        return o
    def l(a, b, i, out=""):
        if isinstance(a, tuple):
            a, out = a
        if not mel.connect_material_expressions(a, out, b, i):
            err("%s.%s -> %s.%s" % (a.get_name(), out, b.get_name(), i))
    def num(n, v): return e("ScalarParameter", parameter_name=n, default_value=float(v))
    def code(text, ins, kind):
        o = e("Custom")
        o.set_editor_property("code", text)
        o.set_editor_property("output_type", {1: X.CustomMaterialOutputType.CMOT_FLOAT1, 3: X.CustomMaterialOutputType.CMOT_FLOAT3}[kind])
        L = []
        for k in ins:
            c = X.CustomInput()
            c.set_editor_property("input_name", k)
            L.append(c)
        o.set_editor_property("inputs", L)
        for k, v in ins.items():
            if v is not None:
                l(v, o, k)
        return o
    uv = e("TextureCoordinate")
    s = {k: e("TextureSampleParameter2D", parameter_name=k, texture=t, sampler_type=sampler(t)[0]) for k, t in T.items()}
    grime = eal.load_asset("/Game/AnomalyHunter/Hospital/Textures/T_AH_GrimeNoise")
    wp, sc = e("WorldPosition"), e("Multiply", const_b=.0061)
    l(wp, sc, "A")
    # which two of the world's directions this one lies in doesn't matter much: it's only for breaking edges up
    ab = code("return float3(P.x + P.y * .37 + P.z * .11, P.y * .91 - P.x * .2 + P.z * .83, 0.);", dict(P=sc), 3)
    q = e("ComponentMask", r=True, g=True, b=False, a=False)
    l(ab, q, "")
    n = e("TextureSample", texture=grime, sampler_type=ST.SAMPLERTYPE_LINEAR_COLOR)
    l(q, n, "UVs")
    own = e("DecalColor")
    def pin(o, k, *names):                                                  # what that one calls its outputs
        for q in names:
            if mel.connect_material_expressions(own, q, o, k):
                return
        err("decal colour: no %s" % names[0])
    a = code("""float2 d = min(UV, 1. - UV); float w = (N.a - .5) * .9;
float u = Sides > .001 ? smoothstep(0., Sides, d.x + w * Sides) : 1., v = Ends > .001 ? smoothstep(0., Ends, d.y + w * Ends) : 1.;
return saturate(A * Strength * Much * u * v * lerp(1., smoothstep(-.05, .45, N.r + A * .35), .55 * (1. - Solid)));""", dict(UV=uv, A=(s["Picture"], "A"), N=(n, "RGBA"), Sides=num("Sides", .05), Ends=num("Ends", 0), Strength=num("Strength", 1), Solid=num("Solid", 0), Much=None), 1)
    pin(a, "Much", "A", "Alpha")
    mel.connect_material_property(a, "", MP.MP_OPACITY)
    c = code("return T * Tint.rgb * Own.rgb;", dict(T=(s["Picture"], "RGB"), Tint=e("VectorParameter", parameter_name="Tint", default_value=X.LinearColor(1, 1, 1, 1)), Own=None), 3)
    pin(c, "Own", "RGB", "RGBA", "")
    mel.connect_material_property(c, "", MP.MP_BASE_COLOR)
    r = code("return saturate(R + More);", dict(R=(s["Rough"], "G"), More=num("More", 0)), 1) if "Rough" in s else num("More", .8)
    mel.connect_material_property(r, "", MP.MP_ROUGHNESS)
    if deep and "Relief" in s:
        mel.connect_material_property(s["Relief"], "RGB", MP.MP_NORMAL)
    mel.layout_material_expressions(m)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def looks():
    if not eal.does_directory_exist(DST):
        eal.make_directory(DST)
    o = {}
    for k, (folder, deep, sides, ends, much, tint, more) in PICTURES.items():
        T = pictures(folder)
        if "Picture" not in T:
            err("no pictures for %s (%s)" % (k, folder))
            continue
        if not deep:
            T.pop("Relief", None)
        p = DST + "/MI_AH_Scan_" + k
        mi = eal.load_asset(p) if eal.does_asset_exist(p) else tools.create_asset("MI_AH_Scan_" + k, DST, X.MaterialInstanceConstant, X.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, master(T, deep))
        for n, t in T.items():
            mel.set_material_instance_texture_parameter_value(mi, n, t)
        for n, v in (("Sides", sides), ("Ends", ends), ("Strength", much), ("More", more), ("Solid", deep)):
            mel.set_material_instance_scalar_parameter_value(mi, n, float(v))
        mel.set_material_instance_vector_parameter_value(mi, "Tint", X.LinearColor(*tint, 1.))
        mel.update_material_instance(mi)
        eal.save_loaded_asset(mi)
        o[k] = mi
    log("%d kinds of dirt" % len(o))
    return o


# ------------------------------------------------------------------------------------------------ the scans
def scans(k, say=False):
    """the meshes one kind can be. One at a time, and finished before the next: some of them are a million triangles, and getting two ready at once is more memory than there is"""
    o = []
    for p in THINGS[k][0]:
        if eal.does_asset_exist(p):
            if say:
                log("getting %s ready" % p.rsplit("/", 1)[-1])
            m = eal.load_asset(p)
            if m:
                n = m.get_num_triangles(0)
                if say:
                    log("   %d triangles" % n)
                o.append(m)
    return o


def prime():
    """all of them, once, before a map's open. After this they're quick"""
    n = 0
    for k in THINGS:
        n += len(scans(k, True))
        X.SystemLibrary.collect_garbage()
    log("%d scans ready" % n)


# ------------------------------------------------------------------------------------------------ putting it there
def dress(floor, L=None):
    """into whatever map's open"""
    F = D.floor(floor)
    L = L or looks()
    sub, lib = X.get_editor_subsystem(X.EditorActorSubsystem), X.MathLibrary
    for a in sub.get_all_level_actors():
        if TAG in [str(t) for t in a.get_editor_property("tags")]:
            sub.destroy_actor(a)
    def spawn(cls, p, label, group):
        a = sub.spawn_actor_from_class(cls, p, X.Rotator())
        a.set_editor_property("tags", [X.Name(TAG)])
        a.set_actor_label(label)
        a.set_folder_path(X.Name("Dressing/" + group))
        return a
    n = 0
    with X.ScopedSlowTask(len(F.decals) + len(F.things), "What's happened to it") as task:
        for k, p, face, down, w, h, much, tint in sorted(F.decals, key=lambda q: -q[4] * q[5]):
            task.enter_progress_frame(1)
            if k not in L:
                continue
            a = spawn(X.DecalActor, world(p), "Dirt_%s_%04d" % (k, n), "Decals")
            # it looks along its own x, at the wall. Its picture's down is its y, and right is its z
            x, y = way(face) * -1., way(down)
            a.set_actor_rotation(lib.make_rot_from_xz(x, x.cross(y)), False)
            c = a.decal
            c.set_editor_property("decal_size", X.Vector(3.5 if not face[2] else 3., 50. * h, 50. * w))
            c.set_decal_material(L[k])
            if not put(c, "decal_color", X.LinearColor(tint[0], tint[1], tint[2], much)):
                err("no colour of its own")
            put(c, "sort_order", -2000 + n if n < 1900 else -100)          # blood goes on top
            put(c, "fade_screen_size", .004)
            n += 1
        M, t = {}, 0
        for k, p, how, turn, size in F.things:
            task.enter_progress_frame(1)
            if k not in M:
                M[k] = scans(k)
                if not M[k]:
                    err("no mesh for " + k)
            if not M[k]:
                continue
            m = M[k][t % len(M[k])]
            b = m.get_bounding_box()
            mid = (b.min + b.max) * .5
            at = world(p)
            sc = X.Vector(size, size, size)
            if isinstance(how, tuple):                                     # ("axes", its x, its z, the spot on it that goes there, how far it's stretched along itself): fittings.py
                r, off, sc = lib.make_rot_from_xz(way(how[1]), way(how[2])), X.Vector(how[3][0] * how[4], how[3][1], how[3][2]), X.Vector(size * how[4], size, size)
            elif how == "wall":                                              # flat side to the wall, and it sticks out along its own y
                v = way(turn)
                r = lib.make_rot_from_yz(v, X.Vector(0, 0, 1))
                off = X.Vector(mid.x, 0, 0)
            elif how == "over":
                r, off = X.Rotator(pitch=0, yaw=-turn, roll=0), X.Vector(mid.x, mid.y, b.max.z)
            else:
                r, off = X.Rotator(pitch=0, yaw=-turn, roll=0), X.Vector(mid.x, mid.y, b.min.z + THINGS[k][1] * (b.max.z - b.min.z))
            a = spawn(X.StaticMeshActor, at, "%s_%04d" % (k.title(), t), "Things")
            c = a.static_mesh_component
            c.set_static_mesh(m)
            if k in clutter.SOLID:                                         # you can walk into these: against what they really look like, since that's what you see
                body = m.get_editor_property("body_setup")
                if body and body.get_editor_property("collision_trace_flag") != X.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE:
                    put(body, "collision_trace_flag", X.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
                    eal.save_loaded_asset(m)
                c.set_collision_profile_name("BlockAll")
            else:
                c.set_collision_profile_name("NoCollision")
            a.set_actor_scale3d(sc)
            a.set_actor_rotation(r, False)
            a.set_actor_location(at - (off * size).rotate(r), False, False)
            put(c, "affect_distance_field_lighting", False)
            put(c, "can_character_step_up_on", X.CanBeCharacterBase.ECB_YES if k in clutter.SOLID else X.CanBeCharacterBase.ECB_NO)
            t += 1
    unalike()
    try:
        import door_paint_ue59
        importlib.reload(door_paint_ue59).here(floor)
    except Exception as e:
        err("doors not painted: %s" % e)
    log("%s: %d decals, %d things" % (floor, n, t))


def unalike():
    """where there are three of something or more, they haven't all bled in the same place: how much of what's painted on it each one's been spared (surfaces_ue59.py's Spared). The doors see to it themselves"""
    of = {}
    for a in X.get_editor_subsystem(X.EditorActorSubsystem).get_all_level_actors():
        if isinstance(a, X.StaticMeshActor) and TAG not in [str(t) for t in a.get_editor_property("tags")]:
            m = a.static_mesh_component.static_mesh
            if m:
                of.setdefault(m.get_path_name(), []).append(a)
    n = 0
    for p, A in of.items():
        if len(A) < 3:
            continue
        for a in A:
            v = a.get_actor_location()
            dice = int(hashlib.md5(("%s %.0f %.0f %.0f" % (p, v.x, v.y, v.z)).encode()).hexdigest()[:6], 16) / 16777216.
            a.static_mesh_component.set_default_custom_primitive_data_float(0, .85 if dice < .45 else .4 if dice < .72 else 0.)
            n += 1
    log("%d things that aren't quite like the others" % n)


MAPS = dict(hospital="AH_Hospital_F1", quarters="AH_Quarters", farm="AH_Farm", archive="AH_Archive", lockdown="AH_Lockdown")


def run(names=()):
    les = X.get_editor_subsystem(X.LevelEditorSubsystem)
    L = looks()
    for f in names or MAPS:
        if eal.does_asset_exist("/Game/Maps/" + MAPS[f]):
            les.load_level("/Game/Maps/" + MAPS[f])
            dress(f, L)
            les.save_current_level()


if __name__ in ("__main__", "x"):
    if sys.argv[1:] == ["prime"]:
        prime()
    else:
        run(sys.argv[1:])
    log("finished")
