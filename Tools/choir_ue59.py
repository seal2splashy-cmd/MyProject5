"""
choir_ue59.py - the Choir, inside the Unreal Editor 5.9.   py ".../choir_ue59.py" [looks | sounds]
Reads Saved/dev/choir/*.fbx and T_Choir_*.jpg (made by Tools/choir/ out of models that aren't in the repo) and makes /Game/AnomalyHunter/Characters/Choir:
three bodies, the eight sheets of skin that come off the first and the seven heads that come off the last. AAHChoir picks them up by itself.
looks = only the materials. sounds = only the sounds (Assets/Audio/SW_Choir_*).
"""
import glob
import os
import sys

import unreal as u

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import torn_face_ue59 as tf

DST = "/Game/AnomalyHunter/Characters/Choir"
SRC = os.path.join(tf.DEV, "choir")
eal, mel = u.EditorAssetLibrary, u.MaterialEditingLibrary
tools = u.AssetToolsHelpers.get_asset_tools()
ST, TC = u.MaterialSamplerType, u.TextureCompressionSettings


def log(m): u.log("[choir] " + str(m))


def task(path, dst, name, options=None, save=True):
    t = u.AssetImportTask()
    for k, v in (("filename", path), ("destination_path", dst), ("destination_name", name), ("automated", True), ("replace_existing", True), ("save", save)):
        t.set_editor_property(k, v)
    if options:
        t.set_editor_property("options", options)
    tools.import_asset_tasks([t])
    return u.load_asset(dst + "/" + name)


def picture(name, kind):
    a = task(os.path.join(SRC, name + ".jpg"), DST, name, save=False)
    a.set_editor_property("srgb", kind == "bc")
    a.set_editor_property("compression_settings", {"bc": TC.TC_BC7, "n": TC.TC_NORMALMAP, "orm": TC.TC_MASKS}[kind])
    a.set_editor_property("lod_group", {"bc": u.TextureGroup.TEXTUREGROUP_CHARACTER, "n": u.TextureGroup.TEXTUREGROUP_CHARACTER_NORMAL_MAP, "orm": u.TextureGroup.TEXTUREGROUP_CHARACTER_SPECULAR}[kind])
    if kind == "n":
        a.set_editor_property("flip_green_channel", True)
    a.set_editor_property("virtual_texture_streaming", False)
    eal.save_loaded_asset(a)
    log("%s %s" % (name, a.blueprint_get_size_x()))
    return a


# where it's gone: a rough edge that eats across it (Gone), and for the skin the seams it parts along (Torn). x = how there it is (cut at .5), y = how raw
MASK = """float n = A.r * .62 + B.g * .38; float g = Gone * 1.16 - .08; float here = n - g; float raw = (1. - smoothstep(.0, .075, here)) * step(.004, Gone); float clipped = step(0., here + step(Gone, .004));
%s
return float3(clipped, saturate(raw), n);"""
SEAM = "float r = Torn * .20; float s = VC.g + (n - .5) * .24; float on = step(.004, Torn); clipped *= lerp(1., step(r, s), on); raw = max(raw, on * (1. - smoothstep(r + .02, r + .05 + .13 * Torn, s)));"


def body(which, kind, fresh):
    """kind: robe (parts along its seams, red inside), bellows (lungs that go thin and pink), listeners, head (torn at the neck)"""
    def build(e, code, noise, out):
        T = {}
        for m, s in (("bc", ST.SAMPLERTYPE_COLOR), ("n", ST.SAMPLERTYPE_NORMAL), ("orm", ST.SAMPLERTYPE_MASKS)):
            n = "T_Choir_%s_%s" % (which, m)
            T[m] = (e("TextureSample", texture=picture(n, m) if fresh else u.load_asset(DST + "/" + n), sampler_type=s), "RGB")
        A, B = noise((.021, .021)), noise((.083, .083), (.31, .17))
        k = lambda n: e("ScalarParameter", parameter_name=n, default_value=0.)
        gone, VC = k("Gone"), e("VertexColor")
        v = dict(A=A, B=B, Gone=gone, VC=VC)
        if kind == "robe":
            v["Torn"] = k("Torn")
        M = code(MASK % (SEAM if kind == "robe" else ""), v)
        c = dict(BC=T["bc"], M=M, A=A, B=B, VC=VC, Side=e("TwoSidedSign"))
        flesh = "float3 meat = lerp(float3(.060, .0038, .0030), float3(.235, .021, .015), smoothstep(.25, .80, A.a)); meat = lerp(meat, float3(.33, .150, .070), smoothstep(.62, .85, B.a) * .45); "
        red = {"robe": "float r = max(M.y, step(Side, 0.));", "head": "float r = max(max(M.y, smoothstep(.12, .55, VC.g + (B.g - .5) * .5)), step(Side, 0.));"}.get(kind, "float r = max(M.y, step(Side, 0.) * .85);")
        # dead: most of the colour's gone out of it, and it's gone purple where the blood's settled
        keep = .80 if kind == "bellows" else .50
        extra = "float grey = dot(base, float3(.30, .59, .11)); base = lerp(grey.xxx, base, %.2f) * float3(1.08, 1.05, 1.06); base = lerp(base, base * float3(.70, .50, .60), smoothstep(.50, .78, B.r * .6 + A.g * .4) * %.2f); " % (keep, .25 if kind == "bellows" else .62)
        if kind == "bellows":
            c["Full"] = k("Full")
            # stretched, they go pale and pink and you can see what's in them
            extra += "float t = saturate(VC.g * 1.2) * Full; float vein = 1. - smoothstep(.0, .055, abs(A.g - .5)); base = lerp(base, lerp(float3(.52, .165, .135), float3(.23, .020, .022), vein * .75), t * .62);"
        out(code(flesh + red + "float3 base = BC;" + extra + "return lerp(base, meat, r);", c), "BASE_COLOR")
        g = dict(ORM=T["orm"], M=M, B=B, Side=c["Side"], VC=VC)
        out(code(red + "return lerp(clamp(ORM.g * .78, .10, .9), lerp(.12, .30, B.g), r);", g, 1), "ROUGHNESS")
        out(code("return lerp(.48, .62, M.y);", dict(M=M), 1), "SPECULAR")
        s = dict(BC=T["bc"], M=M)
        glow = "return lerp(dot(BC, float3(.3, .59, .11)) * float3(.62, .30, .27), float3(.20, .016, .010), M.y);"
        if kind == "bellows":
            s.update(VC=VC, Full=c["Full"])
            glow = "return lerp(BC * float3(.62, .26, .22), float3(.70, .14, .10), saturate(VC.g * 1.2) * Full);"
        out(code(glow, s), "SUBSURFACE_COLOR")
        out(code("return .80;", dict(M=M), 1), "OPACITY")
        out(code("return M.x;", dict(M=M), 1), "OPACITY_MASK")
        out(code("return normalize(float3(N.xy, N.z)) * float3(1., 1., 1.);", dict(N=T["n"])), "NORMAL")
    return build


def looks(fresh=True):
    if not eal.does_directory_exist(DST):
        eal.make_directory(DST)
    tf.DST = DST
    P = dict(two_sided=True, blend_mode=u.BlendMode.BLEND_MASKED, shading_model=u.MaterialShadingModel.MSM_SUBSURFACE, opacity_mask_clip_value=.5)
    L = dict(Vestment=tf.material("M_AH_ChoirRobe", body("Vestment", "robe", fresh), **P), Bellows=tf.material("M_AH_ChoirBellows", body("Bellows", "bellows", fresh), **P), Listeners=tf.material("M_AH_ChoirListeners", body("Listeners", "listeners", fresh), **P))
    L["Head"] = tf.material("M_AH_ChoirHead", body("Listeners", "head", False), **P)
    return L


def dress(m, look):
    S = []
    prop = "materials" if isinstance(m, u.SkeletalMesh) else "static_materials"
    for s in m.get_editor_property(prop):
        s.set_editor_property("material_interface", look)
        S.append(s)
    m.set_editor_property(prop, S)
    eal.save_loaded_asset(m)


def skeletal(name, look):
    o = u.FbxImportUI()
    for k, v in (("import_mesh", True), ("import_as_skeletal", True), ("mesh_type_to_import", u.FBXImportType.FBXIT_SKELETAL_MESH), ("import_materials", False), ("import_textures", False), ("import_animations", False), ("create_physics_asset", False)):
        tf.put(o, k, v)
    d = o.get_editor_property("skeletal_mesh_import_data")
    for k, v in (("import_morph_targets", False), ("use_t0_as_ref_pose", False), ("normal_import_method", u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS), ("vertex_color_import_option", u.VertexColorImportOption.REPLACE)):
        tf.put(d, k, v)
    m = task(os.path.join(SRC, name + ".fbx"), DST, name, o)
    if not isinstance(m, u.SkeletalMesh):
        u.log_error("[choir] %s didn't import: %s" % (name, m))
        return
    dress(m, look)
    b = m.get_bounds()
    log("%s %s %s, slots %s" % (name, b.origin, b.box_extent, [str(s.get_editor_property("material_slot_name")) for s in m.get_editor_property("materials")]))


def head(name, look):
    o = u.FbxImportUI()
    for k, v in (("import_mesh", True), ("import_as_skeletal", False), ("mesh_type_to_import", u.FBXImportType.FBXIT_STATIC_MESH), ("import_materials", False), ("import_textures", False)):
        tf.put(o, k, v)
    d = o.get_editor_property("static_mesh_import_data")
    for k, v in (("combine_meshes", True), ("auto_generate_collision", False), ("normal_import_method", u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS), ("vertex_color_import_option", u.VertexColorImportOption.REPLACE)):
        tf.put(d, k, v)
    m = task(os.path.join(SRC, name + ".fbx"), DST, name, o)
    if not isinstance(m, u.StaticMesh):
        u.log_error("[choir] %s didn't import: %s" % (name, m))
        return
    X = u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
    X.remove_collisions(m)
    X.add_simple_collisions(m, u.ScriptCollisionShapeType.NDOP26)
    dress(m, look)
    log("%s %s, hulls %s" % (name, m.get_bounds().box_extent, X.get_convex_collision_count(m)))


def sounds():
    root = u.Paths.convert_relative_path_to_full(u.Paths.project_dir())
    n = 0
    for f in sorted(glob.glob(os.path.join(root, "Assets/Audio/SW_Choir_*.wav"))):
        a = task(f, "/Game/Generated/Audio", os.path.splitext(os.path.basename(f))[0])
        if a and "_Loop" in f:
            tf.put(a, "looping", True)
            tf.put(a, "virtualization_mode", u.VirtualizationMode.PLAY_WHEN_SILENT)            # or they'd drift apart
            eal.save_loaded_asset(a)
        n += 1 if a else 0
    log("%d sounds" % n)


def bring_in():
    L = looks()
    for n in ("Vestment", "Bellows", "Listeners"):
        skeletal("SKM_AH_Choir_" + n, L[n])
    for k in range(8):
        skeletal("SKM_AH_ChoirSkin_%d" % k, L["Vestment"])
    for q in "ABCDEFG":
        head("SM_AH_ChoirHead_" + q, L["Head"])
    sounds()
    log("done")


if __name__ == "__main__":
    if "sounds" in sys.argv[1:]:
        sounds()
    elif "looks" in sys.argv[1:]:
        looks("fresh" in sys.argv[1:])
        log("looks done")
    else:
        bring_in()
