"""
chapel_ue59.py - the five in the chapel and the one who isn't (AHExtra.h), inside the Unreal Editor 5.9.   py ".../chapel_ue59.py" [looks]
Reads Saved/dev/people (made by Tools/quarters_people/drape.py and rig.py out of a model that isn't in the repo) and adds to /Game/AnomalyHunter/Characters/Quarters.
"""
import os
import sys

import unreal as u

HERE = os.path.join(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()), "Tools")
sys.path.insert(0, HERE)
_text = open(os.path.join(HERE, "quarters_people_ue59.py"), encoding="utf-8").read().rstrip()
assert _text.endswith("main()")
Q = {"__name__": "quarters_people", "__file__": os.path.join(HERE, "quarters_people_ue59.py")}
exec(compile(_text[:-len("main()")], "quarters_people", "exec"), Q)
DST, SRC, eal, tf, tools = Q["DST"], Q["SRC"], Q["eal"], Q["tf"], Q["tools"]
Q["WHO"]["Extra"] = "Extra"
Q["STATE"]["Extra"] = (.35, .12, 0.)
WOOL = "/Game/AnomalyHunter/Farm/Textures/T_AH_F_Burlap"


def log(m): u.log("[chapel] " + str(m))


def blanket():
    """camp issue: grey wool, two dark red stripes at each end. The UVs are metres"""
    tf.DST = DST

    def build(e, code, noise, out):
        uv = e("TextureCoordinate")
        t = e("TextureSampleParameter2D", parameter_name="Weave", texture=u.load_asset(WOOL), sampler_type=u.MaterialSamplerType.SAMPLERTYPE_COLOR)
        far = e("Multiply", const_b=5.5)
        u.MaterialEditingLibrary.connect_material_expressions(uv, "", far, "A")
        u.MaterialEditingLibrary.connect_material_expressions(far, "", t, "UVs")
        v = dict(W=(t, "RGB"), U=uv, P=e.modelled(), A=noise((.045, .045)), B=noise((.17, .17)))
        base = "float w = dot(W, float3(.35, .5, .15)); float e = min(U.y, 2.28 - U.y); float s = saturate(smoothstep(.12, .13, e) * smoothstep(.22, .21, e) + smoothstep(.25, .256, e) * smoothstep(.285, .279, e)); float old = saturate(smoothstep(.45, .85, A.a * .7 + B.g * .4)); float mud = saturate(smoothstep(26., 0., P.z + (A.r - .5) * 22.)); "
        out(code(base + "float3 c = lerp(float3(.105, .100, .090), float3(.125, .018, .014), s * .85); c *= lerp(.45, 1.45, saturate(w * 2.2)); c = lerp(c, c * float3(.62, .52, .40), old * .7); return lerp(c, c * float3(.28, .22, .17), mud * .8);", v), "BASE_COLOR")
        out(code(base + "return saturate(.93 + .05 * B.a);", v, 1), "ROUGHNESS")
        out(code("return .22;", dict(P=v["P"]), 1), "SPECULAR")
    return tf.material("M_AH_Q_Blanket", build, two_sided=True)


def put_on(mesh, prop, names):
    S = []
    for s in mesh.get_editor_property(prop):
        n = str(s.get_editor_property("material_slot_name")).split(".")[0]
        s.set_editor_property("material_interface", names.get(n) or names["blanket"])
        S.append(s)
    mesh.set_editor_property(prop, S)


def import_fbx(name, skeletal):
    o = u.FbxImportUI()
    kind = u.FBXImportType.FBXIT_SKELETAL_MESH if skeletal else u.FBXImportType.FBXIT_STATIC_MESH
    for k, v in (("import_mesh", True), ("import_as_skeletal", skeletal), ("mesh_type_to_import", kind), ("import_materials", False), ("import_textures", False), ("import_animations", False), ("create_physics_asset", False)):
        tf.put(o, k, v)
    d = o.get_editor_property("skeletal_mesh_import_data" if skeletal else "static_mesh_import_data")
    for k, v in (("import_morph_targets", False), ("use_t0_as_ref_pose", False)) if skeletal else (("combine_meshes", True), ("generate_lightmap_u_vs", False), ("auto_generate_collision", False)):
        tf.put(d, k, v)
    tf.put(d, "normal_import_method", u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    t = u.AssetImportTask()
    for k, v in (("filename", os.path.join(SRC, name + ".fbx")), ("destination_path", DST), ("destination_name", name), ("automated", True), ("replace_existing", True), ("save", True), ("options", o)):
        t.set_editor_property(k, v)
    tools.import_asset_tasks([t])
    m = u.load_asset(DST + "/" + name)
    if not isinstance(m, u.SkeletalMesh if skeletal else u.StaticMesh):
        u.log_error("[chapel] %s didn't import" % name)
        return None
    return m


def main():
    looks = "looks" in sys.argv
    if not looks:
        for k in ("bc", "n", "orm"):
            Q["picture"]("T_Extra_" + k, k)
    skin = Q["look"]("Extra", Q["master"]())
    names = dict(body=skin, blanket=blanket())
    if looks:
        log("looks done")
        return
    Q["body"]("SKM_AH_Q_Extra", skin)
    for k in ("Sit", "Hunch", "Kneel"):
        m = import_fbx("SKM_AH_Q_Hooded_" + k, True)
        if m:
            put_on(m, "materials", names)
            eal.save_loaded_asset(m)
            log("%s %s %s" % (k, m.get_bounds().origin, m.get_bounds().box_extent))
    for k in ("Floor", "Pew"):
        m = import_fbx("SM_AH_Q_Blanket_" + k, False)
        if m:
            put_on(m, "static_materials", names)
            eal.save_loaded_asset(m)
            log("%s %s %s" % (k, m.get_bounds().origin, m.get_bounds().box_extent))
    log("finished")


main()
