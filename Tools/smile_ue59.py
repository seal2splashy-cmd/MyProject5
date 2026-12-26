"""
smile_ue59.py - the smiling woman, inside the Unreal Editor 5.9.   py ".../smile_ue59.py" [looks]
Reads Saved/dev/SKM_AH_Smile.fbx and Saved/dev/skins/T_Smile_*.png (both made by Tools/smile/, out of a model that isn't in the repo) and makes
/Game/AnomalyHunter/Characters/Smile. AAHSmile picks the mesh up by itself. looks = only the materials.
"""
import os
import sys

import unreal as u

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import torn_face_ue59 as tf

DST = "/Game/AnomalyHunter/Characters/Smile"
NAME = "SKM_AH_Smile"
eal, mel = u.EditorAssetLibrary, u.MaterialEditingLibrary
tools = u.AssetToolsHelpers.get_asset_tools()
ST, TC = u.MaterialSamplerType, u.TextureCompressionSettings


def log(m): u.log("[smile] " + str(m))


def picture(name, kind):
    t = u.AssetImportTask()
    for k, v in (("filename", os.path.join(tf.DEV, "skins", name + ".png")), ("destination_path", DST), ("destination_name", name), ("automated", True), ("replace_existing", True), ("save", False)):
        t.set_editor_property(k, v)
    tools.import_asset_tasks([t])
    a = u.load_asset(DST + "/" + name)
    a.set_editor_property("srgb", kind == "bc")
    a.set_editor_property("compression_settings", {"bc": TC.TC_BC7, "n": TC.TC_NORMALMAP, "orm": TC.TC_MASKS}[kind])
    a.set_editor_property("lod_group", {"bc": u.TextureGroup.TEXTUREGROUP_CHARACTER, "n": u.TextureGroup.TEXTUREGROUP_CHARACTER_NORMAL_MAP, "orm": u.TextureGroup.TEXTUREGROUP_CHARACTER_SPECULAR}[kind])
    if kind == "n":
        a.set_editor_property("flip_green_channel", True)            # baked the OpenGL way up
    a.set_editor_property("virtual_texture_streaming", False)
    eal.save_loaded_asset(a)
    log("%s %s" % (name, a.blueprint_get_size_x()))
    return a


def maps(e, k, fresh):
    T = {}
    for m, s in (("bc", ST.SAMPLERTYPE_COLOR), ("n", ST.SAMPLERTYPE_NORMAL), ("orm", ST.SAMPLERTYPE_MASKS)):
        n = "T_Smile_%s_%s" % (k, m)
        T[m] = (e("TextureSample", texture=picture(n, m) if fresh else u.load_asset(DST + "/" + n), sampler_type=s), "RGB")
    return T


def plain(colour, rough, spec=.5, metal=0., second=None):
    """one colour, with a bit of difference in it"""
    c2 = second or tuple(c * 1.35 for c in colour)

    def build(e, code, noise, out):
        v = dict(A=noise((.21, .21)))
        out(code("return lerp(float3(%f, %f, %f), float3(%f, %f, %f), A.a);" % (tuple(colour) + tuple(c2)), v), "BASE_COLOR")
        out(code("return %f * (.8 + .4 * A.g);" % rough, v, 1), "ROUGHNESS")
        out(code("return %f;" % spec, v, 1), "SPECULAR")
        if metal:
            out(code("return %f;" % metal, v, 1), "METALLIC")
    return build


def eye(e, code, noise, out):
    """the uv is a target: .5, .5 is the middle of it. Pale, nearly without colour, with a hard dark edge"""
    v = dict(UV=e("TextureCoordinate"), A=noise((.9, .9)))
    out(code("""float2 q = UV.xy - .5; float d = length(q), a = atan2(q.y, q.x); float R = .090;
float s = .5 + .5 * sin(a * 41. + 3. * sin(a * 7.)) * sin(a * 23. + 1.7); float3 iris = lerp(float3(.19, .215, .22), float3(.52, .55, .55), s * .6 + .4 * smoothstep(R * .9, R * .4, d));
iris *= 1. - .85 * smoothstep(R * .80, R * .99, d); float3 white = lerp(float3(.66, .64, .62), float3(.46, .38, .36), smoothstep(R * 1.4, .21, d)); float vein = 1. - smoothstep(.0, .05, abs(A.g - .5)); white = lerp(white, float3(.40, .12, .11), vein * .35 * smoothstep(R * 1.3, .2, d));
float3 c = lerp(iris, white, smoothstep(R * .985, R * 1.06, d)); return lerp(float3(.002, .002, .002), c, smoothstep(R * .30, R * .335, d));""", v), "BASE_COLOR")
    out(code("return .045;", v, 1), "ROUGHNESS")
    out(code("return .75;", v, 1), "SPECULAR")


def hair(e, code, noise, out):
    v = dict(VC=e("VertexColor"), A=noise((.09, .09)))
    out(code("return lerp(float3(.0040, .0034, .0034), float3(.0130, .0105, .0100), VC.r * .75 + A.a * .25);", v), "BASE_COLOR")
    out(code("return lerp(.27, .47, VC.r * .5 + A.g * .5);", v, 1), "ROUGHNESS")
    out(code("return .5;", v, 1), "SPECULAR")


def wet(colour, dark):
    def build(e, code, noise, out):
        v = dict(A=noise((.33, .33)), B=noise((1.1, 1.1)))
        out(code("return lerp(float3(%f, %f, %f), float3(%f, %f, %f), smoothstep(.3, .7, A.a * .6 + B.g * .4));" % (tuple(dark) + tuple(colour)), v), "BASE_COLOR")
        out(code("return lerp(.08, .26, B.a);", v, 1), "ROUGHNESS")
        out(code("return float3(%f, %f, %f);" % tuple(c * .8 for c in colour), v), "SUBSURFACE_COLOR")
        out(code("return .8;", v, 1), "OPACITY")
    return build


def looks(fresh=True):
    if not eal.does_directory_exist(DST):
        eal.make_directory(DST)
    tf.DST = DST
    SSS = dict(shading_model=u.MaterialShadingModel.MSM_SUBSURFACE)

    def suit(e, code, noise, out):
        T = maps(e, "Body", fresh)
        v = dict(BC=T["bc"], P=e.modelled(), A=noise((.045, .045)), B=noise((.17, .17)), K=e("ScalarParameter", parameter_name="Blood", default_value=0.))
        # what she comes back wearing: down her front from the chin, and up both gloves
        wetness = """float f = exp(-pow(P.x / (7. + 9. * saturate((150. - P.z) / 40.)), 2.)) * smoothstep(70., 146., P.z) * step(P.y * %s, 2.); float g = smoothstep(37., 43., abs(P.x)) * smoothstep(101., 95., P.z);
float m = max(f * 1.15, g) * K * 1.5 + (A.r - .5) * .55 + (B.g - .5) * .35; float b = smoothstep(.42, .55, m) * step(.001, K);""" % "1."
        out(code(wetness + "return lerp(BC, float3(.040, .0022, .0018), b * .96);", v), "BASE_COLOR")
        w = dict(v)
        w["ORM"] = T["orm"]
        out(code(wetness + "return lerp(ORM.g, .20, b);", w, 1), "ROUGHNESS")
        out(code("return .45;", dict(P=v["P"]), 1), "SPECULAR")
        out(T["n"][0], "NORMAL")

    def skin(e, code, noise, out):
        T = maps(e, "Head", fresh)
        out(code("return BC * .92;", dict(BC=T["bc"])), "BASE_COLOR")
        out(code("return ORM.g;", dict(ORM=T["orm"]), 1), "ROUGHNESS")
        out(code("return .42;", dict(ORM=T["orm"]), 1), "SPECULAR")
        out(code("return BC * float3(.40, .35, .37);", dict(BC=T["bc"])), "SUBSURFACE_COLOR")
        out(code("return .82;", dict(ORM=T["orm"]), 1), "OPACITY")
        out(code("return normalize(float3(N.xy * .5, N.z));", dict(N=T["n"])), "NORMAL")          # her skin's nearly china

    L = dict(suit=tf.material("M_AH_SmileSuit", suit), skin_head=tf.material("M_AH_SmileSkin", skin, two_sided=True, **SSS), eye=tf.material("M_AH_SmileEye", eye), hair=tf.material("M_AH_SmileHair", hair, two_sided=True))
    L["lip"] = tf.material("M_AH_SmileCut", wet((.20, .020, .017), (.055, .003, .003)), two_sided=True, **SSS)
    L["mouth"] = tf.material("M_AH_SmileMouth", wet((.060, .006, .006), (.012, .001, .001)), two_sided=True, **SSS)
    L["tongue"] = tf.material("M_AH_SmileTongue", wet((.30, .060, .058), (.16, .022, .022)), **SSS)
    L["teeth"] = tf.material("M_AH_SmileTeeth", plain((.60, .55, .44), .13, .6, second=(.70, .67, .58)))
    L["lid"] = tf.material("M_AH_SmileLid", plain((.030, .014, .014), .35), two_sided=True)
    L["mask_edge"] = tf.material("M_AH_SmileMaskEdge", plain((.0065, .0065, .0075), .75, .3))
    L["mask"] = tf.material("M_AH_SmileMask", plain((.0095, .0095, .0110), .88, .25), two_sided=True)
    L["brow"] = tf.material("M_AH_SmileBrow", plain((.0050, .0042, .0042), .5, .3), two_sided=True)
    L["hair_under"] = tf.material("M_AH_SmileScalp", plain((.0032, .0028, .0028), .75, .15), two_sided=True)
    L["steel"] = tf.material("M_AH_SmileSteel", plain((.72, .72, .70), .30, .5, 1.))
    log({k: v.get_name() for k, v in L.items()})
    return L


def dress(m, L):
    S = []
    for s in m.get_editor_property("materials"):
        n = str(s.get_editor_property("material_slot_name"))
        k = n if n in L else next((k for k in sorted(L, key=len, reverse=True) if n.startswith(k)), None)
        if k:
            s.set_editor_property("material_interface", L[k])
        S.append(s)
        log("%s -> %s" % (n, k))
    m.set_editor_property("materials", S)
    eal.save_loaded_asset(m)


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
        u.log_error("[smile] it didn't import: %s" % m)
        return
    dress(m, L)
    b = m.get_bounds()
    log("bounds %s %s" % (b.origin, b.box_extent))


if __name__ == "__main__":
    if "looks" in sys.argv[1:]:
        dress(u.load_asset(DST + "/" + NAME), looks("fresh" in sys.argv[1:]))
    else:
        bring_in()
