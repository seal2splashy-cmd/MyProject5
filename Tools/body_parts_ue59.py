"""
body_parts_ue59.py - the body that comes apart (AHLimbs.h), inside the Unreal Editor 5.9.
    py ".../body_parts_ue59.py" export     writes Saved/dev/body.fbx (the MetaHuman body; keep it out of the repo)
    (outside) python Tools/build_body_parts_blender.py Saved/dev/body.fbx Saved/dev/SKM_AH_BodyParts.fbx
    py ".../body_parts_ue59.py" import     -> /Game/AnomalyHunter/Characters/Parts: the mesh, wet flesh, trousers, blood
    py ".../body_parts_ue59.py" looks      only the materials
Every enemy and the mirror use it by themselves once it's there; whose skin it wears is set when they spawn.
"""
import importlib
import os
import sys

import unreal as u

sys.path.insert(0, os.path.join(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()), "Tools"))
import torn_face_ue59 as tf
importlib.reload(tf)

BODY = "/Game/AnomalyHunter/Characters/MetaHumans/Unpacked/AH_Operator/Body/SKM_MHC_AH_Operator_BodyMesh"
DST = "/Game/AnomalyHunter/Characters/Parts"
NAME = "SKM_AH_BodyParts"
tf.DST = DST
eal = u.EditorAssetLibrary


def log(m): u.log("[body parts] " + str(m))


def deep(e, code, scale):
    """the grime noise, spread so that a cut across an arm and a cut across a leg both get all of it"""
    uv = code("return float3((P.x + P.z * .37) * %f, (P.y + P.z * .53) * %f, 0);" % (scale, scale), dict(P=e.modelled()))
    k = e("ComponentMask", r=True, g=True, b=False, a=False)
    t = e("TextureSample", texture=eal.load_asset("/Game/AnomalyHunter/Hospital/Textures/T_AH_GrimeNoise"), sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    u.MaterialEditingLibrary.connect_material_expressions(uv, "", k, "")
    u.MaterialEditingLibrary.connect_material_expressions(k, "", t, "UVs")
    return (t, "RGBA")


# Vertex colour (Tools/build_body_parts_blender.py): R blood, G bone 1 / marrow .5, B how deep: 0 skin, .15 fat, .3 - 1 muscle
def flesh(e, code, noise, out):
    v = dict(VC=e("VertexColor"), A=deep(e, code, .23), B=deep(e, code, .061))
    out(code("""float d = VC.b; float strand = smoothstep(.25, .8, A.a);
float3 muscle = lerp(float3(.070, .0050, .0040), float3(.215, .0175, .0125), strand) * lerp(.35, 1., smoothstep(.30, .62, d));
float3 fat = lerp(float3(.42, .205, .070), float3(.235, .052, .022), smoothstep(.35, .8, A.g));
float3 skin = lerp(float3(.185, .088, .052), float3(.115, .040, .026), A.r);
float3 c = lerp(skin, fat, smoothstep(.05, .10, d)); c = lerp(c, muscle, smoothstep(.18, .30, d));
float3 bone = lerp(float3(.52, .43, .28), float3(.30, .125, .065), smoothstep(.45, .9, B.a)); bone = lerp(float3(.085, .0055, .0042), bone, smoothstep(.70, .95, VC.g));
c = lerp(c, bone, smoothstep(.2, .45, VC.g));
float wet = smoothstep(.95, 1.30, VC.r + A.g * .55); return lerp(c, float3(.032, .0017, .0013), wet * .88);""", v), "BASE_COLOR")
    out(code("return lerp(.13, .40, saturate(A.g * A.a * 1.7)) + .12 * step(.8, VC.g) * (1. - VC.r);", dict(A=v["A"], VC=v["VC"]), 1), "ROUGHNESS")
    out(code("return lerp(float3(.26, .022, .013), float3(.20, .11, .06), smoothstep(.6, .9, VC.g)) * (1. - .8 * VC.r);", dict(VC=v["VC"])), "SUBSURFACE_COLOR")
    out(code("return .8;", dict(VC=v["VC"]), 1), "OPACITY")


# ...and on the trousers: R blood, G dirt, B the folds (0 in one, 1 on top of one)
def cloth(e, code, noise, out):
    v = dict(VC=e("VertexColor"), A=noise((.05, .05)), F=noise((.21, .21), (.3, .6)))
    out(code("""float3 c = lerp(float3(.082, .100, .102), float3(.120, .140, .138), A.a * .6 + F.g * .4); c *= lerp(.42, 1.12, smoothstep(.15, .8, VC.b));
c = lerp(c, float3(.030, .023, .016), saturate(VC.g * (.45 + .8 * F.a) + smoothstep(.72, .95, A.r) * .18));
float s = VC.r * (.62 + .30 * A.g) + (F.a - .5) * .42 * saturate(VC.r * 4.); c = lerp(c, c * float3(.62, .36, .30), smoothstep(.16, .50, s));     // soaked through at the edges, thick in the middle
return lerp(c, lerp(float3(.052, .0078, .0052), float3(.018, .0021, .0015), smoothstep(.45, .85, s)), smoothstep(.34, .66, s) * .92);""", v), "BASE_COLOR")
    out(code("return lerp(.93, .60, smoothstep(.40, .75, VC.r * (.55 + .7 * F.a)));", dict(VC=v["VC"], F=v["F"]), 1), "ROUGHNESS")
    out(code("return .25;", dict(VC=v["VC"]), 1), "SPECULAR")
    out(code("return smoothstep(-.1, .55, VC.b);", dict(VC=v["VC"]), 1), "AMBIENT_OCCLUSION")
    # woven, close up; it fades out before the threads get smaller than a pixel
    out(code("float2 q = UV * 74.; float f = saturate(1.4 - 1.6 * max(fwidth(q.x), fwidth(q.y))); return normalize(float3(cos(q.x * 6.2832) * .30 * f, cos(q.y * 6.2832) * .30 * f, 1.));", dict(UV=e("TextureCoordinate"))), "NORMAL")


def raw(e, code, noise, out):
    """laid over a limb that's growing. Raw 1: no skin at all; it closes in patches as Raw goes to 0"""
    r = e("ScalarParameter", parameter_name="Raw", default_value=1.)
    # strands of muscle run along the limb, whichever way that lay when it was modelled: arms hang out at an angle, legs straight down
    uv = code("""float s = abs(P.x); float arm = smoothstep(16., 22., s) * smoothstep(88., 96., P.z); float along = lerp(-P.z, s * .62 - P.z * .78, arm), across = lerp(P.x, s * .78 + P.z * .62, arm) + P.y * .85;
return float3(across * .27 + .35 * sin(along * .11), along * .021, 0);""", dict(P=e.modelled()))
    k = e("ComponentMask", r=True, g=True, b=False, a=False)
    u.MaterialEditingLibrary.connect_material_expressions(uv, "", k, "")
    t = e("TextureSample", texture=eal.load_asset("/Game/AnomalyHunter/Hospital/Textures/T_AH_GrimeNoise"), sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    u.MaterialEditingLibrary.connect_material_expressions(k, "", t, "UVs")
    v = dict(A=(t, "RGBA"), B=noise((.085, .085)), R=r)
    out(code("float3 m = lerp(float3(.050, .0036, .0030), float3(.20, .018, .013), smoothstep(.30, .72, A.a)); return lerp(m, float3(.34, .185, .12), smoothstep(.58, .80, A.g) * smoothstep(.40, .75, B.g) * .75);", v), "BASE_COLOR")
    out(code("return smoothstep(0., .16, R * 1.18 - (B.a * .6 + A.g * .4)) * .97 * step(.001, R);", v, 1), "OPACITY")
    out(code("return lerp(.11, .34, A.g);", v, 1), "ROUGHNESS")


def filth(e, code, noise, out):
    """Over a husk's skin and clothes: the colour of something that hasn't seen daylight, dirt, and what it's been eating - down the chin and the
    front, and up to the elbows. (Replaces the old M_AH_BloodGrime, whose noise read a position only the vertex shader has: that was the grain.)"""
    P, amount = e.modelled(), e("ScalarParameter", parameter_name="Amount", default_value=1.)
    A, B, F, R = noise((.021, .021)), noise((.0075, .0075), (.4, .2)), noise((.17, .17)), noise((.046, .0055), (.2, .3))
    m = code("""float fine = lerp(F.a, F.g, .4) - .5; float ax = abs(P.x);
float mouth = exp(-(ax * ax) / 30. - pow((P.z - 153.) / 5.5, 2.)) * smoothstep(4., 9., P.y);
float mid = exp(-pow(ax / lerp(10., 6., saturate((150. - P.z) / 45.)), 2.)); float run = smoothstep(.71, .84, R.b * .62 + .40 * mid + fine * .3) * smoothstep(.04, .3, mid) * smoothstep(153., 147., P.z) * smoothstep(85., 118., P.z) * smoothstep(0., 5., P.y);
float hands = smoothstep(30., 46., ax) * smoothstep(120., 104., P.z) * smoothstep(80., 88., P.z);
float soaked = smoothstep(.50, .64, max(mouth * 1.12, hands * .80) * .62 + A.a * .34 + fine * .55);
float old = smoothstep(.76, .92, B.a + fine * .3) * .6;
return float3(max(max(run, soaked), old), F.a, A.a);""", dict(P=P, A=A, B=B, F=F, R=R))
    d = code("return float3(saturate(smoothstep(.25, 1.05, A.a * .65 + F.g * .4) * .42), .30 + .16 * A.r, 0);", dict(A=A, F=F))        # dirt, pallor
    v = dict(M=m, D=d)
    k = "float b = M.x * lerp(.70, .96, M.x); float un = 1. - (1. - D.x) * (1. - D.y * .35); "
    out(code(k + """float3 u = lerp(float3(.105, .112, .092), float3(.026, .021, .016), saturate(D.x / max(un, .01)));
float3 bl = lerp(float3(.088, .0135, .0085), float3(.026, .0026, .0017), smoothstep(.4, 1., M.x * (.6 + .6 * M.y))); return lerp(u, bl, saturate(b / max(1. - (1. - b) * (1. - un), .001)));""", v), "BASE_COLOR")
    out(code(k + "return (1. - (1. - b) * (1. - un)) * Amount;", dict(M=m, D=d, Amount=amount), 1), "OPACITY")
    out(code("return lerp(.66, lerp(.68, .24, smoothstep(.55, 1., M.x * (.5 + .75 * M.z))), M.x);", v, 1), "ROUGHNESS")


def drop(e, code, noise, out):
    v = dict(A=noise((.05, .05)))
    out(code("return float3(.042, .0019, .0014) * (.9 + .2 * A.r);", v), "BASE_COLOR")
    out(code("return .07;", v, 1), "ROUGHNESS")
    out(code("return .6;", v, 1), "SPECULAR")


def looks():
    if not eal.does_directory_exist(DST):
        eal.make_directory(DST)
    L = dict(flesh=tf.material("M_AH_LimbFlesh", flesh, two_sided=True, shading_model=u.MaterialShadingModel.MSM_SUBSURFACE),
             cloth=tf.material("M_AH_Trousers", cloth, two_sided=True))
    tf.material("M_AH_RawFlesh", raw, blend_mode=u.BlendMode.BLEND_TRANSLUCENT, translucency_lighting_mode=u.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    tf.material("M_AH_BloodDrop", drop)
    tf.DST = "/Game/AnomalyHunter/Characters/Materials"
    grime = tf.material("M_AH_BloodGrime", filth, blend_mode=u.BlendMode.BLEND_TRANSLUCENT, translucency_lighting_mode=u.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    tf.instance("MI_AH_BloodGrime", grime)
    tf.DST = DST
    return L


def export():
    o = u.FbxExportOption()
    for k, v in (("ascii", False), ("level_of_detail", False), ("collision", False), ("export_morph_targets", False), ("vertex_color", True)):
        tf.put(o, k, v)
    t = u.AssetExportTask()
    for k, v in (("object", u.load_asset(BODY)), ("filename", os.path.join(tf.DEV, "body.fbx")), ("automated", True), ("replace_identical", True), ("prompt", False), ("options", o), ("exporter", u.SkeletalMeshExporterFBX())):
        t.set_editor_property(k, v)
    log("exported: %s" % u.Exporter.run_asset_export_task(t))


def bring_in():
    src, L = u.load_asset(BODY), looks()
    o = u.FbxImportUI()
    for k, v in (("import_mesh", True), ("import_as_skeletal", True), ("mesh_type_to_import", u.FBXImportType.FBXIT_SKELETAL_MESH), ("import_materials", False), ("import_textures", False), ("import_animations", False),
                 ("create_physics_asset", False), ("skeleton", src.get_editor_property("skeleton"))):
        tf.put(o, k, v)
    d = o.get_editor_property("skeletal_mesh_import_data")
    for k, v in (("import_morph_targets", False), ("update_skeleton_reference_pose", False), ("use_t0_as_ref_pose", False), ("normal_import_method", u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS), ("vertex_color_import_option", u.VertexColorImportOption.REPLACE)):
        tf.put(d, k, v)
    t = u.AssetImportTask()
    for k, v in (("filename", os.path.join(tf.DEV, NAME + ".fbx")), ("destination_path", DST), ("destination_name", NAME), ("automated", True), ("replace_existing", True), ("save", True), ("options", o)):
        t.set_editor_property(k, v)
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    m = eal.load_asset(DST + "/" + NAME)
    if not isinstance(m, u.SkeletalMesh):
        u.log_error("[body parts] it didn't import: %s" % m)
        return
    skin, S = src.get_editor_property("materials")[0].get_editor_property("material_interface"), []
    for s in m.get_editor_property("materials"):
        n = str(s.get_editor_property("material_slot_name"))
        s.set_editor_property("material_interface", skin if n.startswith("skin") else L["cloth"] if n.startswith("cloth") else L["flesh"])
        S.append(s)
    m.set_editor_property("materials", S)
    for k in ("physics_asset", "post_process_anim_blueprint"):
        tf.put(m, k, src.get_editor_property(k))
    eal.save_loaded_asset(m)
    b = m.get_bounds()
    log("%d slots: %s" % (len(S), ", ".join(str(s.get_editor_property("material_slot_name")) for s in S)))
    log("bounds %s %s, skeleton %s" % (b.origin, b.box_extent, m.get_editor_property("skeleton").get_name()))


if __name__ == "__main__":
    {"export": export, "import": bring_in, "looks": looks}[sys.argv[1] if len(sys.argv) > 1 else "import"]()
