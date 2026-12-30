"""door_paint_ue59.py - nobody painted every door in the building the same. Inside the Unreal Editor 5.9:
    py ".../door_paint_ue59.py" [floor ...]        paints the swing doors in the maps there are. The floors' own scripts use painted() when they build one
A copy of the leaf for each colour, because a door only knows which mesh it is."""
import hashlib
import os
import sys

import unreal

X = unreal
eal, mel = X.EditorAssetLibrary, X.MaterialEditingLibrary
DST, LOOK = "/Game/AnomalyHunter/Surfaces/Doors", "/Game/AnomalyHunter/Hospital/Materials/MI_AH_Hosp_enamel"
MAPS = dict(hospital="AH_Hospital_F1", quarters="AH_Quarters", farm="AH_Farm", archive="AH_Archive", lockdown="AH_Lockdown")
# linear, and how much of it's come off
PAINT = dict(green=((.040, .085, .055), .034), oxblood=((.125, .034, .026), .030), grey=((.150, .160, .150), .040), olive=((.100, .115, .070), .045), oxide=((.150, .052, .030), .040), sea=((.230, .330, .290), .030), cream=((.420, .370, .250), .032))
WHERE = dict(hospital=("", "", "sea"), quarters=("cream", "green"), farm=("", "sea", "grey"), archive=("green", "oxblood", "green", "cream"), lockdown=("olive", "grey", "olive", "oxide"))      # "": white, as it was


def look(c):
    p = DST + "/MI_AH_Door_" + c
    if not eal.does_asset_exist(p):
        eal.duplicate_asset(LOOK, p)
    mi, was = eal.load_asset(p), eal.load_asset(LOOK)
    mel.set_material_instance_parent(mi, was.get_editor_property("parent"))
    mel.set_material_instance_vector_parameter_value(mi, "Colour", X.LinearColor(*PAINT[c][0], 1))
    mel.set_material_instance_scalar_parameter_value(mi, "Chips", PAINT[c][1])
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    return mi


def painted(leaf, floor, where):
    """the same door, in whatever colour the one at this spot is. where: its place in the world"""
    if not leaf or "SwingDoor" not in leaf.get_name():
        return leaf
    base = leaf.get_name().split("__")[0]
    k = WHERE[floor][int(hashlib.md5(("%s %.0f %.0f" % (floor, where.x, where.y)).encode()).hexdigest()[:4], 16) % len(WHERE[floor])]
    src = "/Game/AnomalyHunter/Hospital/Meshes/" + base
    if not k:
        return eal.load_asset(src)
    p = "%s/%s__%s" % (DST, base, k)
    if not eal.does_asset_exist(p):
        eal.duplicate_asset(src, p)
    m = eal.load_asset(p)
    if not DONE.get(p):
        mi = look(k)
        for i, s in enumerate(m.get_editor_property("static_materials")):
            if str(s.get_editor_property("material_slot_name")).split(".")[0] == "enamel":
                m.set_material(i, mi)
        eal.save_loaded_asset(m)
        DONE[p] = True
    return m


DONE = {}


def here(f):
    """every swing door in the map that's open"""
    c, n = X.load_class(None, "/Script/MyProject5.AHDoor"), 0
    for a in X.get_editor_subsystem(X.EditorActorSubsystem).get_all_level_actors():
        if a.get_class() == c:
            was = a.get_editor_property("leaf_mesh")
            m = painted(was, f, a.get_actor_location())
            if m and was and m != was:
                a.set_editor_property("leaf_mesh", m)
                n += 1
    X.log("[doors] %s: %d painted" % (f, n))


def run(names=()):
    les = X.get_editor_subsystem(X.LevelEditorSubsystem)
    for f in names or MAPS:
        if eal.does_asset_exist("/Game/Maps/" + MAPS[f]):
            les.load_level("/Game/Maps/" + MAPS[f])
            here(f)
            les.save_current_level()


if __name__ in ("__main__", "x"):
    run(sys.argv[1:])
