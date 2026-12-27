"""
quarters_people_ue59.py - who lives in the quarters, inside the Unreal Editor 5.9.   py ".../quarters_people_ue59.py" [looks]
Reads Saved/dev/people (made by Tools/quarters_people/fit.py out of models that aren't in the repo) and makes /Game/AnomalyHunter/Characters/Quarters.
They're on the MetaHumans' own skeleton, so they walk with the same clips as the husks. AAHResident picks them up by itself.
"""
import os
import sys

import unreal as u

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()), "Tools"))
import torn_face_ue59 as tf

DST = "/Game/AnomalyHunter/Characters/Quarters"
SRC = os.path.join(tf.DEV, "people")
WHO = {"Resident_Third_Hand": "Res_Third_Hand", "Resident_Two_Sleepers": "Res_Two_Sleepers", "Resident_Crooked_Arm": "Res_Crooked_Arm"}
eal, mel = u.EditorAssetLibrary, u.MaterialEditingLibrary
tools = u.AssetToolsHelpers.get_asset_tools()
ST, TC = u.MaterialSamplerType, u.TextureCompressionSettings


def log(m): u.log("[people] " + str(m))


def picture(name, kind):
    f = next((os.path.join(SRC, name + e) for e in (".png", ".jpg") if os.path.exists(os.path.join(SRC, name + e))), None)
    if f:
        t = u.AssetImportTask()
        for k, v in (("filename", f), ("destination_path", DST), ("destination_name", name), ("automated", True), ("replace_existing", True), ("save", False)):
            t.set_editor_property(k, v)
        tools.import_asset_tasks([t])
    a = u.load_asset(DST + "/" + name)
    a.set_editor_property("srgb", kind == "bc")
    a.set_editor_property("compression_settings", {"bc": TC.TC_BC7, "n": TC.TC_NORMALMAP, "orm": TC.TC_MASKS}[kind])
    if kind == "n":
        a.set_editor_property("flip_green_channel", True)
    a.set_editor_property("virtual_texture_streaming", False)
    eal.save_loaded_asset(a)
    return a


def master():
    tf.DST = DST

    def build(e, code, noise, out):
        T = {}
        for m, s in (("bc", ST.SAMPLERTYPE_COLOR), ("n", ST.SAMPLERTYPE_NORMAL), ("orm", ST.SAMPLERTYPE_MASKS)):
            T[m] = (e("TextureSampleParameter2D", parameter_name=m, texture=u.load_asset(DST + "/T_Res_Third_Hand_" + m), sampler_type=s), "RGB")
        v = dict(BC=T["bc"], ORM=T["orm"], P=e.modelled(), A=noise((.045, .045)), B=noise((.17, .17)), Dirt=e("ScalarParameter", parameter_name="Dirt", default_value=.75), Wan=e("ScalarParameter", parameter_name="Wan", default_value=.25))
        # years of the same carpet: black feet, and it climbs. The skin's lost its colour
        climb = "float d = saturate(smoothstep(34., 2., P.z + (A.r - .5) * 26.) * .85 + smoothstep(.52, .9, A.a * .6 + B.g * .5) * .35) * Dirt; "
        out(code(climb + "float g = dot(BC, float3(.3, .59, .11)); float3 c = lerp(BC, g.xxx * float3(.97, 1., 1.02), Wan); return lerp(c, c * float3(.20, .17, .14) + float3(.006, .005, .004), d);", v), "BASE_COLOR")
        out(code(climb + "return saturate(lerp(ORM.g * lerp(.9, 1.1, B.a), .92, d));", v, 1), "ROUGHNESS")
        out(code("return .38;", dict(P=v["P"]), 1), "SPECULAR")
        out(T["n"][0], "NORMAL")
    return tf.material("M_AH_Resident", build, two_sided=True)


def look(who, m):
    n = "MI_AH_" + who
    p = DST + "/" + n
    mi = u.load_asset(p) if eal.does_asset_exist(p) else tools.create_asset(n, DST, u.MaterialInstanceConstant, u.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, m)
    for k in ("bc", "n", "orm"):
        mel.set_material_instance_texture_parameter_value(mi, k, u.load_asset("%s/T_%s_%s" % (DST, WHO[who], k)))
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    return mi


def body(name, mi):
    """onto the husk's skeleton"""
    husk = None
    for p in eal.list_assets("/Game/MetaHumans", recursive=True):
        if "Husk" in p and p.split(".")[-1].endswith("BodyMesh"):
            husk = u.load_asset(p.split(".")[0])
            if isinstance(husk, u.SkeletalMesh):
                break
    if not husk:
        parts = u.load_asset("/Game/AnomalyHunter/Characters/Parts/SKM_AH_BodyParts")
        husk = parts
    o = u.FbxImportUI()
    for k, v in (("import_mesh", True), ("import_as_skeletal", True), ("mesh_type_to_import", u.FBXImportType.FBXIT_SKELETAL_MESH), ("import_materials", False), ("import_textures", False), ("import_animations", False), ("create_physics_asset", False), ("skeleton", husk.get_editor_property("skeleton"))):
        tf.put(o, k, v)
    d = o.get_editor_property("skeletal_mesh_import_data")
    for k, v in (("import_morph_targets", False), ("update_skeleton_reference_pose", False), ("use_t0_as_ref_pose", False), ("normal_import_method", u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)):
        tf.put(d, k, v)
    t = u.AssetImportTask()
    for k, v in (("filename", os.path.join(SRC, name + ".fbx")), ("destination_path", DST), ("destination_name", name), ("automated", True), ("replace_existing", True), ("save", True), ("options", o)):
        t.set_editor_property(k, v)
    tools.import_asset_tasks([t])
    m = u.load_asset(DST + "/" + name)
    if not isinstance(m, u.SkeletalMesh):
        u.log_error("[people] %s didn't import: %s" % (name, m))
        return
    S = []
    for s in m.get_editor_property("materials"):
        s.set_editor_property("material_interface", mi)
        S.append(s)
    m.set_editor_property("materials", S)
    tf.put(m, "physics_asset", husk.get_editor_property("physics_asset"))
    eal.save_loaded_asset(m)
    b = m.get_bounds()
    log("%s: %s, skeleton %s" % (name, b.box_extent, m.get_editor_property("skeleton").get_path_name()))


def main():
    if not eal.does_directory_exist(DST):
        eal.make_directory(DST)
    for t in WHO.values():
        for k in ("bc", "n", "orm"):
            picture("T_%s_%s" % (t, k), k)
    m = master()
    for who in WHO:
        mi = look(who, m)
        if "looks" not in sys.argv:
            body("SKM_AH_Q_" + who, mi)
    log("finished")


main()
