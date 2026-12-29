"""
farm_people_ue59.py - who lives on the farm, inside the Unreal Editor 5.9.   py ".../farm_people_ue59.py" [looks]
Reads Saved/dev/farm (made by Tools/farm_people out of models that aren't in the repo) and makes /Game/AnomalyHunter/Characters/Farm.
The Starved, the Bloom and the Redcap are on the MetaHumans' skeleton, so they walk with the husks' clips. The Flock and the Orchard have their own.
"""
import os
import sys

import unreal as u

HERE = os.path.join(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()), "Tools")
_text = open(os.path.join(HERE, "quarters_people_ue59.py"), encoding="utf-8").read().rstrip()
assert _text.endswith("main()")
Q = {"__name__": "quarters_people", "__file__": os.path.join(HERE, "quarters_people_ue59.py")}
exec(compile(_text[:-len("main()")].replace("T_Res_Third_Hand_", "T_Bloom_").replace('parameter_name="Wet", default_value=0.))', 'parameter_name="Wet", default_value=0.), Tone=e("ScalarParameter", parameter_name="Tone", default_value=1.))').replace("float g = dot(BC,", "BC *= Tone; float g = dot(BC,"), "quarters_people_ue59.py", "exec"), Q)
DST = Q["DST"] = "/Game/AnomalyHunter/Characters/Farm"
SRC = Q["SRC"] = os.path.join(Q["tf"].DEV, "farm")
Q["WHO"] = {n: n for n in ("Starved", "Bloom", "Redcap", "Flock", "Orchard")}
# how dirty, how drained of colour, how wet
Q["STATE"] = {"Starved": (.45, .06, .10), "Bloom": (.35, 0., .12), "Redcap": (.30, 0., .15), "Flock": (.10, 0., .45), "Orchard": (.12, 0., .12)}
# the pale ones burn out in a torch beam
TONE = {"Orchard": .60, "Flock": .85, "Starved": .85}
eal, tf, tools = Q["eal"], Q["tf"], Q["tools"]


def log(m): u.log("[farm people] " + str(m))


def rigged(name, mi):
    """bones of its own"""
    o = u.FbxImportUI()
    for k, v in (("import_mesh", True), ("import_as_skeletal", True), ("mesh_type_to_import", u.FBXImportType.FBXIT_SKELETAL_MESH), ("import_materials", False), ("import_textures", False), ("import_animations", False), ("create_physics_asset", False)):
        tf.put(o, k, v)
    d = o.get_editor_property("skeletal_mesh_import_data")
    for k, v in (("import_morph_targets", False), ("use_t0_as_ref_pose", False), ("normal_import_method", u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)):
        tf.put(d, k, v)
    t = u.AssetImportTask()
    for k, v in (("filename", os.path.join(SRC, name + ".fbx")), ("destination_path", DST), ("destination_name", name), ("automated", True), ("replace_existing", True), ("save", True), ("options", o)):
        t.set_editor_property(k, v)
    tools.import_asset_tasks([t])
    b = u.load_asset(DST + "/" + name)
    if not isinstance(b, u.SkeletalMesh):
        u.log_error("[farm people] %s didn't import" % name)
        return
    S = []
    for s in b.get_editor_property("materials"):
        s.set_editor_property("material_interface", mi)
        S.append(s)
    b.set_editor_property("materials", S)
    eal.save_loaded_asset(b)
    log("%s %s %s" % (name, b.get_bounds().origin, b.get_bounds().box_extent))


def main():
    looks = "looks" in sys.argv
    if not eal.does_directory_exist(DST):
        eal.make_directory(DST)
    who = [n for n in Q["WHO"] if os.path.exists(os.path.join(SRC, "SKM_AH_F_%s.fbx" % n))]
    only = [n for n in who if n in sys.argv]                       # just these, and just their bodies
    who = only or who
    if not looks and not only:
        for n in who:
            for k in ("bc", "n", "orm"):
                Q["picture"]("T_%s_%s" % (n, k), k)
    m = Q["master"]()
    for n in who:
        mi = Q["look"](n, m)
        u.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi, "Tone", TONE.get(n, 1.))
        u.MaterialEditingLibrary.update_material_instance(mi)
        eal.save_loaded_asset(mi)
        if not looks:
            (rigged if n in ("Flock", "Orchard") else Q["body"])("SKM_AH_F_" + n, mi)
    log("finished: " + ", ".join(who))


main()
