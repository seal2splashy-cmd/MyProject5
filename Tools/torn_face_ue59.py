"""
torn_face_ue59.py - the player's torn mouth, inside the Unreal Editor 5.9.
    py ".../torn_face_ue59.py" export     writes Saved/dev/op_face.fbx (the MetaHuman head; keep it out of the repo)
    (outside) python Tools/build_torn_face_blender.py Saved/dev/op_face.fbx Saved/dev/SKM_AH_Player_TornFace.fbx
    py ".../torn_face_ue59.py" import     -> /Game/AnomalyHunter/Characters/Player/SKM_AH_Player_TornFace + flesh, thread and blood
AAHMirror picks it up by itself.
"""
import os
import sys

import unreal as u

PROJECT = u.Paths.convert_relative_path_to_full(u.Paths.project_dir())
sys.path.insert(0, os.path.join(PROJECT, "Tools"))
DEV = os.path.join(PROJECT, "Saved", "dev")
OP = "/Game/AnomalyHunter/Characters/MetaHumans/Unpacked/AH_Operator/Face"
FACE = OP + "/SKM_MHC_AH_Operator_FaceMesh"
DST = "/Game/AnomalyHunter/Characters/Player"
NAME = "SKM_AH_Player_TornFace"
eal, mel = u.EditorAssetLibrary, u.MaterialEditingLibrary
tools = u.AssetToolsHelpers.get_asset_tools()
ST, MP = u.MaterialSamplerType, u.MaterialProperty


def log(m): u.log("[torn face] " + str(m))


def put(o, k, v):
    try:
        o.set_editor_property(k, v)
        return True
    except Exception as e:
        u.log_warning("[torn face] %s: %s" % (k, e))
        return False


def export():
    o = u.FbxExportOption()
    for k, v in (("ascii", False), ("level_of_detail", False), ("collision", False), ("export_morph_targets", False), ("vertex_color", True)):
        put(o, k, v)
    t = u.AssetExportTask()
    for k, v in (("object", u.load_asset(FACE)), ("filename", os.path.join(DEV, "op_face.fbx")), ("automated", True), ("replace_identical", True), ("prompt", False), ("options", o), ("exporter", u.SkeletalMeshExporterFBX())):
        t.set_editor_property(k, v)
    log("exported: %s" % u.Exporter.run_asset_export_task(t))


def material(name, build, **props):
    p = DST + "/" + name
    m = eal.load_asset(p) if eal.does_asset_exist(p) else None
    if isinstance(m, u.Material):
        mel.delete_all_material_expressions(m)
    else:
        m = tools.create_asset(name, DST, u.Material, u.MaterialFactoryNew())
    for k, v in props.items():
        put(m, k, v)
    put(m, "used_with_skeletal_mesh", True)
    build(*kit(m, name))
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def kit(m, name):
    """what the materials here are written with: nodes, code, the noise, the material's own pins"""
    n = [0]

    def e(cls, **kw):
        n[0] += 1
        o = mel.create_material_expression(m, getattr(u, "MaterialExpression" + cls), -1800 + 260 * (n[0] % 6), 180 * (n[0] // 6))
        for k, v in kw.items():
            put(o, k, v)
        return o

    def link(a, b, i):
        a, out = a if isinstance(a, tuple) else (a, "")
        if not mel.connect_material_expressions(a, out, b, i):
            u.log_error("[torn face] %s: %s -> %s" % (name, out, i))

    def code(text, ins, size=3):
        o = e("Custom")
        o.set_editor_property("code", text)
        o.set_editor_property("output_type", {1: u.CustomMaterialOutputType.CMOT_FLOAT1, 3: u.CustomMaterialOutputType.CMOT_FLOAT3, 4: u.CustomMaterialOutputType.CMOT_FLOAT4}[size])
        L = []
        for k in ins:
            c = u.CustomInput()
            c.set_editor_property("input_name", k)
            L.append(c)
        o.set_editor_property("inputs", L)
        for k, v in ins.items():
            link(v, o, k)
        return o

    shared = []
    def modelled():
        """where this bit of skin was before it was posed (cm). Only the vertex shader knows, so it's handed on to the pixels"""
        if not shared:
            v = e("VertexInterpolator")
            link(e("PreSkinnedPosition"), v, "")
            shared.append(v)
        return shared[0]

    def noise(scale, offset=(0., 0.)):
        """the grime noise, read across the front of the body as it was modelled, so it moves with the skin. scale: repeats per cm (x, z)"""
        uv = code("return float3(P.x * %f + P.y * %f + %f, -P.z * %f + %f, 0);" % (scale[0], scale[0] * .6, offset[0], scale[1], offset[1]), dict(P=modelled()))
        k = e("ComponentMask", r=True, g=True, b=False, a=False)
        link(uv, k, "")
        t = e("TextureSample", texture=eal.load_asset("/Game/AnomalyHunter/Hospital/Textures/T_AH_GrimeNoise"), sampler_type=ST.SAMPLERTYPE_LINEAR_COLOR)
        link(k, t, "UVs")
        return (t, "RGBA")

    def out(a, p):
        if not mel.connect_material_property(a, "", getattr(MP, "MP_" + p)):
            u.log_error("[torn face] %s -> %s" % (name, p))
    e.modelled = modelled
    return e, code, noise, out


def flesh(e, code, noise, out):
    v = dict(VC=e("VertexColor"), A=noise((.31, .31)), B=noise((.09, .09)))
    # b counts the layers going in: skin edge, fat, muscle, the wet lining
    out(code("""float r = VC.b; float3 muscle = lerp(float3(.105, .0075, .006), float3(.27, .030, .022), smoothstep(.2, .85, A.a));
float3 fat = lerp(float3(.36, .17, .075), float3(.22, .045, .025), smoothstep(.35, .8, A.g));
float f = smoothstep(.10, .20, r) * (1. - smoothstep(.30, .42, r)) * smoothstep(.25, .6, B.a);
float3 c = lerp(muscle, fat, f * .8); c = lerp(c, float3(.055, .0045, .004), smoothstep(.55, .95, r));
return lerp(c, float3(.030, .0016, .0012), smoothstep(.62, .85, B.r) * .8);""", v), "BASE_COLOR")
    out(code("return lerp(.14, .42, A.g * A.a * 1.6);", dict(A=v["A"]), 1), "ROUGHNESS")
    out(code("return lerp(float3(.30, .025, .015), float3(.012, .0008, .0006), smoothstep(.35, .8, VC.b));", dict(VC=v["VC"])), "SUBSURFACE_COLOR")
    out(code("return .75;", dict(A=v["A"]), 1), "OPACITY")


def thread(e, code, noise, out):
    v = dict(A=noise((.5, .5)))
    out(code("return lerp(float3(.006, .006, .008), float3(.045, .010, .007), smoothstep(.55, .9, A.r));", v), "BASE_COLOR")
    out(code("return lerp(.35, .7, A.a);", v, 1), "ROUGHNESS")


def hair(e, code, noise, out):
    v = dict(A=noise((.8, .8)), VC=e("VertexColor"))
    out(code("return lerp(lerp(float3(.010, .0065, .0048), float3(.030, .019, .013), smoothstep(.3, .8, A.a)), float3(.018, .002, .0015), VC.r);", v), "BASE_COLOR")
    out(code("return lerp(.48, .30, VC.r);", v, 1), "ROUGHNESS")
    out(code("return .35;", v, 1), "SPECULAR")


def blood(e, code, noise, out):
    """Old blood, dirt and no colour in the skin. The head says where in its vertex colours (UsePaint 1); below the chin it has run down the
    neck and the breastbone, on the head mesh and the body mesh alike, so the seam between them doesn't show. Fresh: it has just torn again."""
    P, VC, use, fresh = e.modelled(), e("VertexColor"), e("ScalarParameter", parameter_name="UsePaint", default_value=1.), e("ScalarParameter", parameter_name="Fresh", default_value=0.)
    A, R, F = noise((.022, .022)), noise((.043, .0050), (.37, .1)), noise((.16, .16))
    m = code("""float fine = lerp(F.a, F.g, .4) - .5;
float face = smoothstep(.40 - .10 * Fresh, .60 - .10 * Fresh, VC.r + fine * .36) * Use;
float down = saturate((153. - P.z) / 65.);                                       // 0 under the chin, 1 at the belly
float w = lerp(7.5, 3.2, down); float mid = exp(-pow(abs(P.x + 1.6 * (A.r - .5)) / w, 2.));
float run = smoothstep(.70, .80, R.b * .58 + .20 * A.a + .36 * mid + fine * .24 - .30 * smoothstep(.35, 1., down)) * smoothstep(.02, .30, mid) * smoothstep(154., 150., P.z) * smoothstep(1., 6., P.y);
float smear = smoothstep(.80, .90, A.r + fine * .22) * .6 * smoothstep(1.7, 3.0, length(float2(abs(P.x) - 3.2, P.z - 160.9)) + fine);  // not in the eyes
return float3(max(max(face, run), smear), F.a, A.a);""", dict(P=P, VC=VC, Use=use, Fresh=fresh, A=A, R=R, F=F))
    # under the blood: grey, and grimy in patches. The head's own skin is lighter and redder than the body's (its skin has been worked on
    # since, Tools/apply_operator_skin_ue59.py), so on the head this layer also brings the two together
    # what else is in the head's vertex colours: hairs themselves (left alone but for the blood), the shadow of stubble under them, and lips
    # with no colour left in them
    s = code("""float hair = step(4., UV.x) * Use; float skin = (1. - smoothstep(.3, .7, VC.g)) * (1. - hair) * Use; float lips = smoothstep(.50, .75, VC.b) * skin; float stubble = saturate(VC.b / .45) * (1. - smoothstep(.45, .55, VC.b)) * skin;
return float3(hair, stubble * lerp(.34, .70, saturate(F.g * .8 + A.a * .35)), lips * .60);""", dict(VC=VC, UV=e("TextureCoordinate"), Use=use, F=F, A=A))
    k = code("""float dirt = smoothstep(.45, .95, A.a * .7 + F.g * .35) * .34; float pale = lerp(.20, .58, Use); float b = M.x * lerp(.72, .97, M.x);
float under = max(dirt, pale) * (1. - S.x); under = 1. - (1. - under) * (1. - S.y) * (1. - S.z); return float3(b, under, saturate(b + under * (1. - b)));""", dict(M=m, A=A, F=F, Use=use, S=s))
    v = dict(M=m, K=k)
    out(code("""float3 b = lerp(float3(.042, .0070, .0048), float3(.0115, .0013, .0010), smoothstep(.45, 1., M.x * (.6 + .6 * M.y)));
b = lerp(b, float3(.085, .0040, .0032), Fresh * .75);
float3 u = lerp(lerp(float3(.33, .315, .275), float3(.055, .040, .030), smoothstep(.20, .34, K.y)), float3(.062, .056, .046), Use);
float w = max(K.y, .001); u = lerp(u, float3(.026, .023, .022), S.y / w); u = lerp(u, float3(.105, .052, .045), S.z / w); return lerp(u, b, saturate(K.x / max(K.z, .001)));""", dict(M=m, K=k, Fresh=fresh, Use=use, S=s)), "BASE_COLOR")
    out(code("return K.z;", v, 1), "OPACITY")
    out(code("return lerp(.62, lerp(.70, lerp(.26, .10, Fresh), smoothstep(.5, 1., M.x * (.55 + .7 * M.z))), M.x);", dict(M=m, Fresh=fresh), 1), "ROUGHNESS")


def instance(name, parent, **nums):
    p = DST + "/" + name
    mi = eal.load_asset(p) if eal.does_asset_exist(p) else tools.create_asset(name, DST, u.MaterialInstanceConstant, u.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    for k, v in nums.items():
        mel.set_material_instance_scalar_parameter_value(mi, k, float(v))
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    return mi


def bring_in():
    if not eal.does_directory_exist(DST):
        eal.make_directory(DST)
    src = u.load_asset(FACE)
    fl = material("M_AH_TornFlesh", flesh, two_sided=True, shading_model=u.MaterialShadingModel.MSM_SUBSURFACE)
    th = material("M_AH_Suture", thread)
    ha = material("M_AH_FaceHair", hair, two_sided=True)
    bl = material("M_AH_PlayerBlood", blood, blend_mode=u.BlendMode.BLEND_TRANSLUCENT, translucency_lighting_mode=u.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    instance("MI_AH_PlayerBlood_Face", bl, UsePaint=1)
    instance("MI_AH_PlayerBlood_Body", bl, UsePaint=0)

    o = u.FbxImportUI()
    for k, v in (("import_mesh", True), ("import_as_skeletal", True), ("mesh_type_to_import", u.FBXImportType.FBXIT_SKELETAL_MESH), ("import_materials", False), ("import_textures", False), ("import_animations", False),
                 ("create_physics_asset", False), ("skeleton", src.get_editor_property("skeleton"))):
        put(o, k, v)
    d = o.get_editor_property("skeletal_mesh_import_data")
    for k, v in (("import_morph_targets", True), ("update_skeleton_reference_pose", False), ("use_t0_as_ref_pose", False), ("normal_import_method", u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS),
                 ("vertex_color_import_option", u.VertexColorImportOption.REPLACE)):
        put(d, k, v)
    t = u.AssetImportTask()
    for k, v in (("filename", os.path.join(DEV, NAME + ".fbx")), ("destination_path", DST), ("destination_name", NAME), ("automated", True), ("replace_existing", True), ("save", True), ("options", o)):
        t.set_editor_property(k, v)
    tools.import_asset_tasks([t])
    m = eal.load_asset(DST + "/" + NAME)
    if not isinstance(m, u.SkeletalMesh):
        u.log_error("[torn face] it didn't import: %s" % m)
        return
    # everything that was there keeps its own material
    own = {}
    for s in src.get_editor_property("materials"):
        own[str(s.get_editor_property("material_slot_name")).lower()] = s.get_editor_property("material_interface")
    found = [str(a) for a in eal.list_assets(OP + "/Materials", False)]
    log(found)
    skin = next((a for k in ("LOD0", "Baked_VT", "Baked_LOD1") for a in found if "Face_Skin" in a and k in a), None)
    log("skin: %s" % skin)
    L = []
    for s in m.get_editor_property("materials"):
        n = str(s.get_editor_property("material_slot_name")).lower()
        look = {"eyelashes_shader_shader": own.get("saliva_shader_shader"), "head_skin": eal.load_asset(skin.split(".")[0]) if skin else None, "wound": fl, "lining": fl, "suture": th, "hair": ha}.get(n) or next((v for k, v in own.items() if n.startswith(k[:14]) or k.startswith(n[:14])), None)
        log("slot %s -> %s" % (n, look.get_name() if look else None))
        s.set_editor_property("material_interface", look)
        L.append(s)
    m.set_editor_property("materials", L)
    eal.save_loaded_asset(m)
    b = m.get_bounds()
    log("bounds %s %s" % (b.origin, b.box_extent))


if __name__ == "__main__":
    {"export": export, "import": bring_in}[sys.argv[1] if len(sys.argv) > 1 else "import"]()
