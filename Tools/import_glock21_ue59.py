"""import_glock21_ue59.py - run INSIDE the Unreal 5.9 editor:  py "Tools/import_glock21_ue59.py"

Imports the Glock 21 parts made by Tools/prepare_glock21_blender.py (git-ignored, licensed download):
  Assets/ThirdParty/Glock21/Processed/SM_AH_G21_{Frame,Slide,Trigger,Mag}.fbx
  Assets/ThirdParty/Glock21/Textures/2K/<Set>_{Base_color,Normal_DirectX,Roughness,Metallic,Mixed_AO}.png
into /Game/AnomalyHunter/Weapons/Glock21, with one PBR master (M_AH_GunPBR) and an instance per texture set
(Frame, Slide, "Barrel and etc.", "Magazine and etc.", Bullet) assigned by the meshes' slot names.
AGun picks SM_AH_G21_Frame up automatically (slide, trigger and magazine animate from code).

Safe to re-run: re-imports and rebuilds in place.
"""
import os

import unreal

PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC = os.path.join(PROJECT_DIR, "Assets", "ThirdParty", "Glock21")
PROC = os.path.join(SRC, "Processed")
DST = "/Game/AnomalyHunter/Weapons/Glock21"
PARTS = ("Frame", "Slide", "Trigger", "Mag")
SETS = ("Frame", "Slide", "Barrel and etc.", "Magazine and etc.", "Bullet")

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary


def log(msg):
    unreal.log("[G21] " + msg)


def try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
    except Exception:
        pass


def folder(path):
    if not eal.does_directory_exist(path):
        eal.make_directory(path)


def import_file(path, dest, name=None, options=None):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", dest)
    if name:
        task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    if options:
        task.set_editor_property("options", options)
    asset_tools.import_asset_tasks([task])


def texture_dir():
    tex = os.path.join(SRC, "Textures")
    for sub in sorted(os.listdir(tex)):          # "2K" (the download uses a Cyrillic K: 2К)
        if sub.startswith("2") and os.path.isdir(os.path.join(tex, sub)):
            return os.path.join(tex, sub)
    raise RuntimeError("no 2K texture folder in " + tex)


def safe(name):
    return name.replace(" ", "").replace(".", "")


def import_textures(tdir):
    out = {}
    dst = DST + "/Textures"
    folder(dst)
    maps = (("Base_color", "D", True, unreal.TextureCompressionSettings.TC_DEFAULT),
            ("Normal_DirectX", "N", False, unreal.TextureCompressionSettings.TC_NORMALMAP),
            ("Roughness", "R", False, unreal.TextureCompressionSettings.TC_MASKS),
            ("Metallic", "M", False, unreal.TextureCompressionSettings.TC_MASKS),
            ("Mixed_AO", "AO", False, unreal.TextureCompressionSettings.TC_MASKS))
    for s in SETS:
        out[s] = {}
        for suffix, key, srgb, comp in maps:
            path = os.path.join(tdir, "%s_%s.png" % (s, suffix))
            if not os.path.isfile(path):
                continue
            tname = "T_AH_G21_%s_%s" % (safe(s), key)
            import_file(path, dst, tname)
            t = eal.load_asset(dst + "/" + tname)
            if t:
                t.set_editor_property("srgb", srgb)
                t.set_editor_property("compression_settings", comp)
                eal.save_loaded_asset(t)
                out[s][key] = t
        log("%-18s textures %s" % (s, sorted(out[s])))
    return out


def master_material():
    dst = DST + "/Materials"
    folder(dst)
    path = dst + "/M_AH_GunPBR"
    mat = eal.load_asset(path) if eal.does_asset_exist(path) else None
    if isinstance(mat, unreal.Material):
        mel.delete_all_material_expressions(mat)
    else:
        mat = asset_tools.create_asset("M_AH_GunPBR", dst, unreal.Material, unreal.MaterialFactoryNew())

    def tex_param(name, y, sampler):
        e = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -700, y)
        e.set_editor_property("parameter_name", name)
        try_set(e, "sampler_type", sampler)
        return e

    def scalar(name, value, x, y):
        e = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
        e.set_editor_property("parameter_name", name)
        e.set_editor_property("default_value", value)
        return e

    st = unreal.MaterialSamplerType
    d = tex_param("BaseColor", -400, st.SAMPLERTYPE_COLOR)
    n = tex_param("Normal", -100, st.SAMPLERTYPE_NORMAL)
    r = tex_param("Roughness", 200, st.SAMPLERTYPE_MASKS)
    m = tex_param("Metallic", 500, st.SAMPLERTYPE_MASKS)
    ao = tex_param("AO", 800, st.SAMPLERTYPE_MASKS)
    # dummy defaults so the master compiles on its own
    for e, p in ((d, "/Engine/EngineResources/DefaultTexture"), (n, "/Engine/EngineMaterials/DefaultNormal"),
                 (r, "/Engine/EngineResources/WhiteSquareTexture"), (m, "/Engine/EngineResources/Black"),
                 (ao, "/Engine/EngineResources/WhiteSquareTexture")):
        t = unreal.load_asset(p)
        if t:
            e.set_editor_property("texture", t)

    tint = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -450, -550)
    tint.set_editor_property("parameter_name", "Tint")
    tint.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
    mul_d = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -250, -400)
    mel.connect_material_expressions(d, "RGB", mul_d, "A")
    mel.connect_material_expressions(tint, "", mul_d, "B")
    mel.connect_material_property(mul_d, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(n, "RGB", unreal.MaterialProperty.MP_NORMAL)
    rs = scalar("RoughnessScale", 1.0, -450, 300)
    mul_r = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -250, 200)
    mel.connect_material_expressions(r, "R", mul_r, "A")
    mel.connect_material_expressions(rs, "", mul_r, "B")
    mel.connect_material_property(mul_r, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(m, "R", unreal.MaterialProperty.MP_METALLIC)
    mel.connect_material_property(ao, "R", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    return mat


def instance(master, set_name, tex):
    dst = DST + "/Materials"
    name = "MI_AH_G21_" + safe(set_name)
    path = dst + "/" + name
    mi = eal.load_asset(path) if eal.does_asset_exist(path) else None
    if not isinstance(mi, unreal.MaterialInstanceConstant):
        mi = asset_tools.create_asset(name, dst, unreal.MaterialInstanceConstant,
                                      unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, master)
    for key, param in (("D", "BaseColor"), ("N", "Normal"), ("R", "Roughness"), ("M", "Metallic"), ("AO", "AO")):
        if key in tex:
            mel.set_material_instance_texture_parameter_value(mi, param, tex[key])
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    return mi


def static_mesh(part):
    fbx = os.path.join(PROC, "SM_AH_G21_%s.fbx" % part)
    target = DST + "/SM_AH_G21_" + part
    tmp = DST + "/_Import_" + part
    folder(tmp)
    opts = unreal.FbxImportUI()
    try_set(opts, "import_mesh", True)
    try_set(opts, "import_as_skeletal", False)
    try_set(opts, "mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    try_set(opts, "import_materials", False)
    try_set(opts, "import_textures", False)
    sm = opts.get_editor_property("static_mesh_import_data")
    try_set(sm, "combine_meshes", True)
    try_set(sm, "generate_lightmap_u_vs", False)
    try_set(sm, "auto_generate_collision", False)
    try_set(sm, "normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    try_set(opts, "static_mesh_import_data", sm)
    import_file(fbx, tmp, "SM_AH_G21_" + part, opts)
    mesh = None
    for p in eal.list_assets(tmp, recursive=True, include_folder=False):
        obj = eal.load_asset(p)
        if isinstance(obj, unreal.StaticMesh):
            src = obj.get_path_name().split(".")[0]
            if eal.does_asset_exist(target):
                eal.delete_asset(target)
            eal.rename_asset(src, target)
            mesh = eal.load_asset(target)
            break
    for p in eal.list_assets(tmp, recursive=True, include_folder=False):
        eal.delete_asset(p.split(".")[0])
    eal.delete_directory(tmp)
    return mesh


def main():
    folder(DST)
    tex = import_textures(texture_dir())
    master = master_material()
    mis = {s: instance(master, s, tex.get(s, {})) for s in SETS}
    for part in PARTS:
        mesh = static_mesh(part)
        if not mesh:
            unreal.log_warning("[G21] %s failed to import" % part)
            continue
        # set_material + save_asset(only_if_is_dirty=False): assigning through static_materials while the
        # mesh is still building in the background didn't survive an editor restart
        mats = mesh.get_editor_property("static_materials")
        for i, sm in enumerate(mats):
            slot = str(sm.get_editor_property("material_slot_name"))
            key = next((s for s in SETS if safe(s).lower() == safe(slot).lower()
                        or slot.lower().startswith(safe(s).lower()[:5])), None)
            if key:
                mesh.set_material(i, mis[key])
        eal.save_asset(DST + "/SM_AH_G21_" + part, only_if_is_dirty=False)
        b = mesh.get_bounding_box()
        log("%-8s slots %s  bounds %s .. %s" % (part, [str(m.get_editor_property("material_slot_name")) for m in mats],
                                                 b.min, b.max))
    log("done - AGun uses the Glock 21 on the next Play")


main()
