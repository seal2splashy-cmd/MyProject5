"""import_melee_weapons_ue59.py - run INSIDE the Unreal 5.9 editor:  py "Tools/import_melee_weapons_ue59.py"

Imports the melee weapons made by Tools/build_melee_weapons_blender.py:
  Assets/Weapons/SM_AH_{Pipe,Crowbar,Machete,FireAxe}.fbx + T_AH_<Name>_{D,N,ORM}.png
into /Game/AnomalyHunter/Weapons/Melee, with one PBR master (M_AH_MeleePBR) and an instance per weapon.
AMelee* (MeleeWeaponTypes.cpp) uses them automatically on the next Play. Safe to re-run: rebuilds in place.
"""
import os

import unreal

PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC = os.path.join(PROJECT_DIR, "Assets", "Weapons")
DST = "/Game/AnomalyHunter/Weapons/Melee"
WEAPONS = ("Pipe", "Crowbar", "Machete", "FireAxe")

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary


def log(msg):
    unreal.log("[melee] " + msg)


def try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
    except Exception:
        pass


def folder(path):
    if not eal.does_directory_exist(path):
        eal.make_directory(path)


def import_file(path, dest, name, options=None):
    task = unreal.AssetImportTask()
    for k, v in (("filename", path), ("destination_path", dest), ("destination_name", name), ("automated", True),
                 ("replace_existing", True), ("save", True)):
        task.set_editor_property(k, v)
    if options:
        task.set_editor_property("options", options)
    asset_tools.import_asset_tasks([task])


def textures(name):
    dst = DST + "/Textures"
    folder(dst)
    out = {}
    tc = unreal.TextureCompressionSettings
    for key, srgb, comp in (("D", True, tc.TC_BC7), ("N", False, tc.TC_NORMALMAP), ("ORM", False, tc.TC_MASKS)):
        tname = "T_AH_%s_%s" % (name, key)
        path = os.path.join(SRC, tname + ".png")
        if not os.path.isfile(path):
            unreal.log_error("[melee] missing " + path)
            continue
        import_file(path, dst, tname)
        t = eal.load_asset(dst + "/" + tname)
        if t:
            # held a hand's width from the eye: ordinary textures, always fully loaded, so they never pop
            try_set(t, "virtual_texture_streaming", False)
            try_set(t, "never_stream", True)
            t.set_editor_property("srgb", srgb)
            t.set_editor_property("compression_settings", comp)
            eal.save_loaded_asset(t)
            out[key] = t
    return out


def master():
    dst = DST + "/Materials"
    folder(dst)
    path = dst + "/M_AH_MeleePBR"
    mat = eal.load_asset(path) if eal.does_asset_exist(path) else None
    if isinstance(mat, unreal.Material):
        mel.delete_all_material_expressions(mat)
    else:
        mat = asset_tools.create_asset("M_AH_MeleePBR", dst, unreal.Material, unreal.MaterialFactoryNew())
    st = unreal.MaterialSamplerType

    def tex(name, y, sampler, default):
        e = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -700, y)
        e.set_editor_property("parameter_name", name)
        try_set(e, "sampler_type", sampler)
        t = unreal.load_asset(default)
        if t:
            e.set_editor_property("texture", t)
        return e

    def scalar(name, value, y):
        e = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -450, y)
        e.set_editor_property("parameter_name", name)
        e.set_editor_property("default_value", value)
        return e

    d = tex("BaseColor", -400, st.SAMPLERTYPE_COLOR, "/Engine/EngineResources/DefaultTexture")
    n = tex("Normal", -100, st.SAMPLERTYPE_NORMAL, "/Engine/EngineMaterials/DefaultNormal")
    o = tex("ORM", 200, st.SAMPLERTYPE_MASKS, "/Engine/EngineResources/WhiteSquareTexture")
    mul_d = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -250, -400)
    mel.connect_material_expressions(d, "RGB", mul_d, "A")
    mel.connect_material_expressions(scalar("Brightness", 1.0, -300), "", mul_d, "B")
    mel.connect_material_property(mul_d, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(n, "RGB", unreal.MaterialProperty.MP_NORMAL)
    mel.connect_material_property(o, "R", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    mul_r = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -250, 250)
    mel.connect_material_expressions(o, "G", mul_r, "A")
    mel.connect_material_expressions(scalar("RoughnessScale", 1.0, 350), "", mul_r, "B")
    mel.connect_material_property(mul_r, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(o, "B", unreal.MaterialProperty.MP_METALLIC)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    return mat


def instance(parent, name, tex):
    dst = DST + "/Materials"
    iname = "MI_AH_" + name
    path = dst + "/" + iname
    mi = eal.load_asset(path) if eal.does_asset_exist(path) else None
    if not isinstance(mi, unreal.MaterialInstanceConstant):
        mi = asset_tools.create_asset(iname, dst, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    for key, param in (("D", "BaseColor"), ("N", "Normal"), ("ORM", "ORM")):
        if key in tex:
            mel.set_material_instance_texture_parameter_value(mi, param, tex[key])
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    return mi


def static_mesh(name):
    fbx = os.path.join(SRC, "SM_AH_%s.fbx" % name)
    target = DST + "/SM_AH_" + name
    tmp = DST + "/_Import_" + name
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
    import_file(fbx, tmp, "SM_AH_" + name, opts)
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
    parent = master()
    done = []
    for name in WEAPONS:
        if not os.path.isfile(os.path.join(SRC, "SM_AH_%s.fbx" % name)):
            log("no SM_AH_%s.fbx, skipped" % name)
            continue
        mi = instance(parent, name, textures(name))
        mesh = static_mesh(name)
        if mesh is None:
            unreal.log_error("[melee] %s: no static mesh turned up" % name)
            continue
        for i in range(len(mesh.get_editor_property("static_materials"))):
            mesh.set_material(i, mi)
        eal.save_loaded_asset(mesh)
        b = mesh.get_bounding_box()
        log("%s: x %.1f..%.1f  y %.1f..%.1f  z %.1f..%.1f cm" % (name, b.min.x, b.max.x, b.min.y, b.max.y, b.min.z, b.max.z))
        done.append(name)
    log("imported: %s" % (", ".join(done) or "nothing"))


main()
