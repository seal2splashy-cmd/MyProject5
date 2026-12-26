"""
teke_ue59.py - the woman who was cut in half, inside the Unreal Editor 5.9.   py ".../teke_ue59.py" [looks]
Reads Saved/dev/SKM_AH_Teke.fbx (Tools/build_teke_blender.py) and Saved/dev/skins/T_Teke*_BC_AH.png (Tools/skin_bake/drain_skin.py), both made out of
MetaHumans and so not in the repo, and makes /Game/AnomalyHunter/Characters/Teke. AAHTeke picks the mesh up by itself. looks = only the materials.
"""
import os
import sys

import unreal as u

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import torn_face_ue59 as tf
import body_parts_ue59 as bp

DST = "/Game/AnomalyHunter/Characters/Teke"
HUSK = "/Game/AnomalyHunter/Characters/MetaHumans/Unpacked/AH_Husk"
NAME = "SKM_AH_Teke"
eal, mel = u.EditorAssetLibrary, u.MaterialEditingLibrary
tools = u.AssetToolsHelpers.get_asset_tools()


def log(m): u.log("[teke] " + str(m))


def hair(e, code, noise, out):
    """wet, black, never washed. R: a bit different for each hair"""
    v = dict(VC=e("VertexColor"), A=noise((.09, .09)))
    out(code("return lerp(float3(.0042, .0034, .0030), float3(.0135, .0098, .0078), VC.r * .7 + A.a * .3);", v), "BASE_COLOR")
    out(code("return lerp(.24, .46, VC.r * .5 + A.g * .5);", v, 1), "ROUGHNESS")
    out(code("return .55;", v, 1), "SPECULAR")


def gut(e, code, noise, out):
    """R blood, B a bit of difference along it. Grey pink, with vessels, and wet"""
    v = dict(VC=e("VertexColor"), A=bp.deep(e, code, .11), B=bp.deep(e, code, .031))
    out(code("""float3 c = lerp(float3(.185, .082, .070), float3(.125, .038, .036), smoothstep(.3, .75, A.a)); c = lerp(c, float3(.100, .066, .054), smoothstep(.55, .85, B.r) * .7);
float vein = 1. - smoothstep(.015, .055, abs(A.g - .5)); c = lerp(c, float3(.085, .010, .014), vein * .55 * smoothstep(.35, .6, B.a));
return lerp(c, float3(.036, .0021, .0016), smoothstep(.45, .95, VC.r + (A.r - .5) * .5) * .92);""", v), "BASE_COLOR")
    out(code("return lerp(.10, .30, saturate(A.g * 1.2));", dict(A=v["A"]), 1), "ROUGHNESS")
    out(code("return float3(.11, .018, .013) * (1. - .8 * VC.r);", dict(VC=v["VC"])), "SUBSURFACE_COLOR")
    out(code("return .8;", dict(VC=v["VC"]), 1), "OPACITY")


def picture(name, like):
    t = u.AssetImportTask()
    for k, v in (("filename", os.path.join(tf.DEV, "skins", name + ".png")), ("destination_path", DST), ("destination_name", name), ("automated", True), ("replace_existing", True), ("save", False)):
        t.set_editor_property(k, v)
    tools.import_asset_tasks([t])
    a, o = u.load_asset(DST + "/" + name), u.load_asset("/Game/AnomalyHunter/Characters/HuskSkin/" + like)
    for k in ("compression_settings", "lod_group", "mip_gen_settings", "virtual_texture_streaming", "srgb"):
        a.set_editor_property(k, o.get_editor_property(k))
    eal.save_loaded_asset(a)
    return a


def skin(name, source, tex):
    p = DST + "/" + name
    if not eal.does_asset_exist(p):
        eal.duplicate_asset(source, p)
    m = u.load_asset(p)
    ok = [mel.set_material_instance_texture_parameter_value(m, "Basecolor Baked VT", tex), mel.set_material_instance_vector_parameter_value(m, "Basecolor Global Multiply Post-Bake", u.LinearColor(1., 1., 1., 1.))]
    mel.update_material_instance(m)
    eal.save_loaded_asset(m)
    log("%s from %s %s" % (name, source, ok))
    return m


def looks():
    if not eal.does_directory_exist(DST):
        eal.make_directory(DST)
    heads = [p.split(".")[0] for p in eal.list_assets(HUSK, recursive=True) if "MI_Face_Skin_Baked" in p]
    log("heads: %s" % heads)
    L = dict(skin_body=skin("MI_AH_Teke_Body", HUSK + "/Body/Materials/MI_Body_Baked_VT", picture("T_Teke_BC_AH", "T_Husk_BC_AH")),
             skin_head=skin("MI_AH_Teke_Head", sorted(heads, key=len)[0], picture("T_TekeHead_BC_AH", "T_HuskHead_BC_AH")))
    tf.DST = DST
    L["hair"] = tf.material("M_AH_TekeHair", hair)
    L["gut"] = tf.material("M_AH_Gut", gut, two_sided=True, shading_model=u.MaterialShadingModel.MSM_SUBSURFACE)
    L["flesh"] = u.load_asset(bp.DST + "/M_AH_LimbFlesh")
    L["cloth"] = u.load_asset(bp.DST + "/M_AH_Trousers")
    face = u.load_asset("/Game/AnomalyHunter/Characters/MetaHumans/Unpacked/AH_Husk/Face/SKM_MHC_AH_Husk_FaceMesh")
    for s in face.get_editor_property("materials") if face else []:
        n = str(s.get_editor_property("material_slot_name"))
        for k in ("teeth", "saliva"):
            if n.startswith(k) and k not in L:
                L[k] = s.get_editor_property("material_interface")
    log({k: v.get_name() if v else None for k, v in L.items()})
    return L


def bring_in():
    L = looks()
    o = u.FbxImportUI()
    for k, v in (("import_mesh", True), ("import_as_skeletal", True), ("mesh_type_to_import", u.FBXImportType.FBXIT_SKELETAL_MESH), ("import_materials", False), ("import_textures", False), ("import_animations", False), ("create_physics_asset", False)):
        tf.put(o, k, v)
    d = o.get_editor_property("skeletal_mesh_import_data")
    for k, v in (("import_morph_targets", False), ("use_t0_as_ref_pose", False), ("normal_import_method", u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS), ("vertex_color_import_option", u.VertexColorImportOption.REPLACE)):
        tf.put(d, k, v)
    t = u.AssetImportTask()
    for k, v in (("filename", os.path.join(tf.DEV, NAME + ".fbx")), ("destination_path", DST), ("destination_name", NAME), ("automated", True), ("replace_existing", True), ("save", True), ("options", o)):
        t.set_editor_property(k, v)
    tools.import_asset_tasks([t])
    m = eal.load_asset(DST + "/" + NAME)
    if not isinstance(m, u.SkeletalMesh):
        u.log_error("[teke] it didn't import: %s" % m)
        return
    dress(m, L)
    b = m.get_bounds()
    log("bounds %s %s" % (b.origin, b.box_extent))


def dress(m, L):
    keep, tf.DST = tf.DST, DST                                     # the grime everybody has, without the sleeves of blood: hers are painted on the skin
    grime, S = tf.instance("MI_AH_Teke_Grime", u.load_asset("/Game/AnomalyHunter/Characters/Materials/M_AH_BloodGrime"), Sleeves=0) or u.load_asset(DST + "/MI_AH_Teke_Grime"), []
    tf.DST = keep
    for s in m.get_editor_property("materials"):
        n = str(s.get_editor_property("material_slot_name"))
        k = next((k for k in L if n.startswith(k)), None)
        if k:
            s.set_editor_property("material_interface", L[k])
        if n.startswith("skin"):
            tf.put(s, "overlay_material_interface", grime)
        S.append(s)
        log("%s -> %s" % (n, k))
    m.set_editor_property("materials", S)
    eal.save_loaded_asset(m)


if __name__ == "__main__":
    if "looks" in sys.argv[1:]:
        dress(u.load_asset(DST + "/" + NAME), looks())
    else:
        bring_in()
