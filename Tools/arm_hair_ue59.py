"""arm_hair_ue59.py - brings in the hair on his arms. Inside the Unreal Editor 5.9:   py ".../arm_hair_ue59.py" [looks]
Reads Saved/dev/hair/SKM_AH_ArmHair_L.fbx and _R.fbx (Tools/build_arm_hair_blender.py). They're made out of a MetaHuman, so they aren't in the repo."""
import os
import sys

import unreal as u

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import torn_face_ue59 as tf

DST = "/Game/AnomalyHunter/Characters/ArmHair"
eal = u.EditorAssetLibrary


def strand(e, code, noise, out):
    """R: a number for each hair. G: how far along it. Dark brown, sun-bleached towards the ends, and a few of them going grey"""
    v = dict(VC=e("VertexColor"))
    out(code("float3 c = lerp(float3(.020, .0115, .0070), float3(.052, .031, .018), VC.r * VC.r); c = lerp(c, float3(.13, .115, .10), step(.955, frac(VC.r * 37.))); return c * lerp(.75, 1.9, VC.g * VC.g);", v), "BASE_COLOR")
    out(code("return lerp(.34, .48, VC.r);", v, 1), "ROUGHNESS")
    out(code("return .55;", v, 1), "SPECULAR")
    out(code("return lerp(.55, 1., VC.g);", v, 1), "AMBIENT_OCCLUSION")


def run(looks=False):
    if not eal.does_directory_exist(DST):
        eal.make_directory(DST)
    keep, tf.DST = tf.DST, DST
    m = tf.material("M_AH_ArmHair", strand, two_sided=True)
    tf.DST = keep
    for s in "LR":
        n = "SKM_AH_ArmHair_" + s
        if not looks:
            o = u.FbxImportUI()
            for k, v in (("import_mesh", True), ("import_as_skeletal", True), ("mesh_type_to_import", u.FBXImportType.FBXIT_SKELETAL_MESH), ("import_materials", False), ("import_textures", False), ("import_animations", False),
                         ("create_physics_asset", False), ("skeleton", u.load_asset("/Game/AnomalyHunter/Characters/Parts/SKM_AH_BodyParts").get_editor_property("skeleton"))):
                tf.put(o, k, v)
            d = o.get_editor_property("skeletal_mesh_import_data")
            for k, v in (("import_morph_targets", False), ("use_t0_as_ref_pose", False), ("normal_import_method", u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS), ("vertex_color_import_option", u.VertexColorImportOption.REPLACE)):
                tf.put(d, k, v)
            t = u.AssetImportTask()
            for k, v in (("filename", os.path.join(tf.DEV, "hair", n + ".fbx")), ("destination_path", DST), ("destination_name", n), ("automated", True), ("replace_existing", True), ("save", True), ("options", o)):
                t.set_editor_property(k, v)
            u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
        a = eal.load_asset(DST + "/" + n) if eal.does_asset_exist(DST + "/" + n) else None
        if not isinstance(a, u.SkeletalMesh):
            u.log_error("[hair] %s didn't come in" % n)
            continue
        S = []
        for q in a.get_editor_property("materials"):
            q.set_editor_property("material_interface", m)
            S.append(q)
        a.set_editor_property("materials", S)
        eal.save_loaded_asset(a)
        b = a.get_bounds()
        u.log("[hair] %s: %s %s" % (n, b.origin, b.box_extent))


if __name__ in ("__main__", "x"):
    run("looks" in sys.argv[1:])
