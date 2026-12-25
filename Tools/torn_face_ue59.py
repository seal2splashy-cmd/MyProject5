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
        o.set_editor_property("output_type", {1: u.CustomMaterialOutputType.CMOT_FLOAT1, 3: u.CustomMaterialOutputType.CMOT_FLOAT3}[size])
        L = []
        for k in ins:
            c = u.CustomInput()
            c.set_editor_property("input_name", k)
            L.append(c)
        o.set_editor_property("inputs", L)
        for k, v in ins.items():
            link(v, o, k)
        return o

    def noise(scale, offset=(0., 0.)):
        """the grime noise, read across the front of the body as it was modelled, so it moves with the skin. scale: repeats per cm (x, z)"""
        uv = code("return float3(P.x * %f + P.y * %f + %f, -P.z * %f + %f, 0);" % (scale[0], scale[0] * .6, offset[0], scale[1], offset[1]), dict(P=e("PreSkinnedPosition")))
        k = e("ComponentMask", r=True, g=True, b=False, a=False)
        link(uv, k, "")
        t = e("TextureSample", texture=eal.load_asset("/Game/AnomalyHunter/Hospital/Textures/T_AH_GrimeNoise"), sampler_type=ST.SAMPLERTYPE_LINEAR_COLOR)
        link(k, t, "UVs")
        return (t, "RGBA")

    def out(a, p):
        if not mel.connect_material_property(a, "", getattr(MP, "MP_" + p)):
            u.log_error("[torn face] %s -> %s" % (name, p))
    build(e, code, noise, out)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


def flesh(e, code, noise, out):
    v = dict(VC=e("VertexColor"), A=noise((.31, .31)), B=noise((.09, .09)))
    # b counts the layers going in: skin edge, fat, muscle, the wet lining
    out(code("""float r = VC.b; float3 muscle = lerp(float3(.105, .0075, .006), float3(.27, .030, .022), smoothstep(.2, .85, A.a));
float3 fat = lerp(float3(.36, .17, .075), float3(.22, .045, .025), smoothstep(.35, .8, A.g));
float f = smoothstep(.10, .20, r) * (1. - smoothstep(.30, .42, r)) * smoothstep(.25, .6, B.a);
float3 c = lerp(muscle, fat, f * .8); c = lerp(c, float3(.055, .0045, .004), smoothstep(.55, .95, r));
return lerp(c, float3(.030, .0016, .0012), smoothstep(.62, .85, B.r) * .8);""", v), "BASE_COLOR")
    out(code("return lerp(.14, .42, A.g * A.a * 1.6);", dict(A=v["A"]), 1), "ROUGHNESS")
    out(code("return float3(.42, .035, .02);", dict(A=v["A"])), "SUBSURFACE_COLOR")
    out(code("return .75;", dict(A=v["A"]), 1), "OPACITY")


def thread(e, code, noise, out):
    v = dict(A=noise((.5, .5)))
    out(code("return lerp(float3(.006, .006, .008), float3(.045, .010, .007), smoothstep(.55, .9, A.r));", v), "BASE_COLOR")
    out(code("return lerp(.35, .7, A.a);", v, 1), "ROUGHNESS")


def blood(e, code, noise, out):
    """face: where the vertex colour says. Body (UsePaint 0: it has no colours of its own): what has run off the chin, plus smears"""
    P, VC, use = e("PreSkinnedPosition"), e("VertexColor"), e("ScalarParameter", parameter_name="UsePaint", default_value=1.)
    A, R, F = noise((.022, .022)), noise((.050, .0062), (.37, .1)), noise((.16, .16))
    m = code("""float fine = lerp(F.a, F.g, .4) - .5;
float face = smoothstep(.36, .56, VC.r + fine * .34);
float front = smoothstep(1., 7., P.y);
float w = lerp(15., 5.5, saturate((150. - P.z) / 55.));                         // narrows as it runs down the chest
float run = smoothstep(.50, .66, R.b * .62 + .60 * exp(-pow(abs(P.x) / w, 2.)) + fine * .16 - .42 * smoothstep(118., 88., P.z)) * front * smoothstep(153., 148., P.z);
float smear = smoothstep(.72, .84, A.r + fine * .16) * .75;
float body = max(run, smear);
return float3(lerp(body, max(face, smear * .55), Use), F.a, A.a);""", dict(P=P, VC=VC, Use=use, A=A, R=R, F=F))
    v = dict(M=m)
    out(code("return lerp(float3(.052, .0085, .0055), float3(.0135, .0014, .0011), smoothstep(.45, 1., M.x * (.6 + .6 * M.y)));", v), "BASE_COLOR")
    out(code("return M.x * lerp(.70, .97, M.x);", v, 1), "OPACITY")
    out(code("return lerp(.72, .24, smoothstep(.55, 1., M.x * (.55 + .7 * M.z)));", v, 1), "ROUGHNESS")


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
    fl = material("M_AH_TornFlesh", flesh, shading_model=u.MaterialShadingModel.MSM_SUBSURFACE)
    th = material("M_AH_Suture", thread)
    bl = material("M_AH_PlayerBlood", blood, blend_mode=u.BlendMode.BLEND_TRANSLUCENT, translucency_lighting_mode=u.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    instance("MI_AH_PlayerBlood_Face", bl, UsePaint=1)
    instance("MI_AH_PlayerBlood_Body", bl, UsePaint=0)

    o = u.FbxImportUI()
    for k, v in (("import_mesh", True), ("import_as_skeletal", True), ("mesh_type_to_import", u.FBXImportType.FBXIT_SKELETAL_MESH), ("import_materials", False), ("import_textures", False), ("import_animations", False),
                 ("create_physics_asset", False), ("skeleton", src.get_editor_property("skeleton"))):
        put(o, k, v)
    d = o.get_editor_property("skeletal_mesh_import_data")
    for k, v in (("import_morph_targets", False), ("update_skeleton_reference_pose", False), ("use_t0_as_ref_pose", False), ("normal_import_method", u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS),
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
        look = {"head_skin": eal.load_asset(skin.split(".")[0]) if skin else None, "wound": fl, "lining": fl, "suture": th}.get(n) or next((v for k, v in own.items() if n.startswith(k[:14]) or k.startswith(n[:14])), None)
        log("slot %s -> %s" % (n, look.get_name() if look else None))
        s.set_editor_property("material_interface", look)
        L.append(s)
    m.set_editor_property("materials", L)
    eal.save_loaded_asset(m)
    b = m.get_bounds()
    log("bounds %s %s" % (b.origin, b.box_extent))


{"export": export, "import": bring_in}[sys.argv[1] if len(sys.argv) > 1 else "import"]()
