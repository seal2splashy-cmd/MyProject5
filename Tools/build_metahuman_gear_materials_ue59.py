"""
build_metahuman_gear_materials_ue59.py - run INSIDE the Unreal Editor 5.9 (Tools > Execute Python Script...).
No level needs to be open. Safe to re-run (rebuilds the masters, updates the instances).

Builds the materials the photoreal characters and weapons load by soft path (C++ falls back to the old
look when any of them is missing):

  /Game/AnomalyHunter/Weapons/Materials/
    M_AH_GearPBR            master: BaseColor/Normal/Mask(AO R, Roughness G) textures x Tint, scalar
                            roughness/metallic when there's no texture, tiling, normal strength
    MI_AH_DarkSteel         black powder-coated steel (crowbar shaft/hook/claw, machete guard, pipe elbow)
    MI_AH_BladeSteel        bare ground steel (machete blade, axe edge)
    MI_AH_RustSteel         rusted steel (pipe)
    MI_AH_RedPaintSteel     fire-red enamel on steel (axe head)
    MI_AH_HandleWood        varnished hickory (axe haft, machete scales)
    MI_AH_RubberGrip        black rubber (crowbar grip)
    MI_AH_ClothTape         black cloth tape (pipe grip)
  /Game/AnomalyHunter/Characters/Materials/
    MI_AH_TacticalGlove     black nylon/leather glove - goes on the FP MetaHuman body's skin (gloved hands)
    M_AH_CreatureSkin       subsurface skin master with a wetness layer
    MI_AH_GauntSkin         the Gaunt's own textures on M_AH_CreatureSkin (pale, translucent, wet)
    M_AH_BloodGrime         translucent overlay: dried + wet blood/grime patches (the Husk's overlay)
    MI_AH_BloodGrime

Megascans: if surfaces are in the project (Fab > Megascans, imported to /Game), each instance looks for a
matching texture set by keywords (rust / painted metal / scratched steel / wood / rubber / fabric / leather)
and uses its BaseColor + Normal + packed AO/Roughness map. Otherwise it uses measured flat PBR values
(base colours from real-world albedo charts, linear) - which already reads far better than the old
unlit-looking basic shapes. Log prefix [AHGear]. Saves only the material assets it creates/changes.
"""

import unreal

WEAPON_DIR = "/Game/AnomalyHunter/Weapons/Materials"
CHAR_DIR = "/Game/AnomalyHunter/Characters/Materials"
GAUNT_MESHES = ["/Game/Generated/Anomaly/Gaunt/SK_AH_Gaunt", "/Game/Generated/Anomaly/Gaunt/SM_AH_Gaunt"]

WHITE_TEX = "/Engine/EngineResources/WhiteSquareTexture"
FLAT_NORMAL = "/Engine/EngineMaterials/DefaultNormal"
# a linear (sRGB off) default for the packed AO/Roughness sampler; it's lerped out until a real one is set
LINEAR_DEFAULTS = ["/Engine/EngineMaterials/T_Default_Material_Grid_M", "/Engine/EngineMaterials/DefaultWhiteGrid"]

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary


def log(msg):
    unreal.log("[AHGear] " + str(msg))


def warn(msg):
    unreal.log_warning("[AHGear] " + str(msg))


def try_set(obj, names, value, quiet=True):
    for name in ([names] if isinstance(names, str) else names):
        try:
            obj.set_editor_property(name, value)
            return True
        except Exception:
            continue
    if not quiet:
        warn("couldn't set %s on %s" % (names, obj.get_name()))
    return False


def load(path):
    return eal.load_asset(path) if eal.does_asset_exist(path) else None


MASK_SAMPLER_TYPE = [None]   # whatever the masters' MaskMap sampler ended up as (must match assigned textures)


def sampler_type_for(tex):
    """The sampler type a texture needs (a mismatch is a material compile error)."""
    try:
        comp = tex.get_editor_property("compression_settings")
    except Exception:
        comp = None
    TCS = unreal.TextureCompressionSettings
    if comp == TCS.TC_NORMALMAP:
        return unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL
    if comp == TCS.TC_MASKS:
        return unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
    if comp in (TCS.TC_GRAYSCALE, TCS.TC_ALPHA):
        return (unreal.MaterialSamplerType.SAMPLERTYPE_GRAYSCALE if is_srgb(tex)
                else unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
    return unreal.MaterialSamplerType.SAMPLERTYPE_COLOR if is_srgb(tex) else unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR


def linear_default():
    for path in LINEAR_DEFAULTS + [WHITE_TEX]:
        tex = load(path)
        if tex:
            MASK_SAMPLER_TYPE[0] = sampler_type_for(tex)
            return tex, MASK_SAMPLER_TYPE[0]
    MASK_SAMPLER_TYPE[0] = unreal.MaterialSamplerType.SAMPLERTYPE_COLOR
    return None, MASK_SAMPLER_TYPE[0]


def mask_fits(tex):
    return tex is not None and sampler_type_for(tex) == MASK_SAMPLER_TYPE[0]


def is_srgb(tex):
    try:
        return bool(tex.get_editor_property("srgb"))
    except Exception:
        return True


def ensure_dir(path):
    if not eal.does_directory_exist(path):
        eal.make_directory(path)


# ----------------------------------------------------------------------------- graph helpers
class Graph(object):
    def __init__(self, mat):
        self.mat = mat

    def node(self, cls, x, y, **props):
        e = mel.create_material_expression(self.mat, cls, x, y)
        for k, v in props.items():
            try:
                e.set_editor_property(k, v)
            except Exception as exc:
                warn("%s.%s: %s" % (cls.__name__, k, exc))
        return e

    def link(self, a, out, b, inp):
        if not mel.connect_material_expressions(a, out, b, inp):
            warn("couldn't connect %s.%s -> %s.%s" % (a.get_name(), out, b.get_name(), inp))

    def scalar(self, name, value, x, y):
        return self.node(unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=float(value))

    def vector(self, name, rgb, x, y):
        return self.node(unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name,
                         default_value=unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))

    def binop(self, cls, a, a_out, b, b_out, x, y, **props):
        e = self.node(cls, x, y, **props)
        self.link(a, a_out, e, "A")
        if b is not None:
            self.link(b, b_out, e, "B")
        return e

    def lerp(self, a, b, alpha, x, y, a_out="", b_out="", alpha_out=""):
        e = self.node(unreal.MaterialExpressionLinearInterpolate, x, y)
        self.link(a, a_out, e, "A")
        self.link(b, b_out, e, "B")
        self.link(alpha, alpha_out, e, "Alpha")
        return e

    def sampler(self, name, tex, stype, x, y, uvs):
        s = self.node(unreal.MaterialExpressionTextureSampleParameter2D, x, y, parameter_name=name)
        if tex:
            try_set(s, "texture", tex)
        try_set(s, "sampler_type", stype)
        if uvs is not None:
            self.link(uvs, "", s, "UVs")
        return s

    def out(self, node, pin, prop):
        mel.connect_material_property(node, pin, prop)


def fresh_material(directory, name):
    ensure_dir(directory)
    path = directory + "/" + name
    mat = load(path)
    if isinstance(mat, unreal.Material):
        mel.delete_all_material_expressions(mat)
    else:
        mat = asset_tools.create_asset(name, directory, unreal.Material, unreal.MaterialFactoryNew())
    return mat


def finish(mat):
    # these go on skeletal meshes (FP MetaHuman body, Gaunt, Husks) - without the usage flags the
    # engine silently swaps in the grey default material in game
    for prop in ("used_with_skeletal_mesh", "used_with_morph_targets"):
        try_set(mat, [prop], True)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    return mat


# ----------------------------------------------------------------------------- masters
def build_gear_master():
    mat = fresh_material(WEAPON_DIR, "M_AH_GearPBR")
    g = Graph(mat)
    white = load(WHITE_TEX)
    flat = load(FLAT_NORMAL)

    uv = g.binop(unreal.MaterialExpressionMultiply, g.node(unreal.MaterialExpressionTextureCoordinate, -1600, 0), "",
                 g.scalar("Tiling", 1.0, -1600, 120), "", -1400, 0)
    d = g.sampler("BaseColorMap", white, sampler_type_for(white) if white else unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -1100, -300, uv)
    n = g.sampler("NormalMap", flat, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, -1100, 150, uv)
    mask_tex, mask_type = linear_default()
    m = g.sampler("MaskMap", mask_tex, mask_type, -1100, 550, uv)

    base = g.binop(unreal.MaterialExpressionMultiply, d, "RGB", g.vector("Tint", (0.5, 0.5, 0.5), -1100, -500), "", -700, -350)
    g.out(base, "", unreal.MaterialProperty.MP_BASE_COLOR)

    tex_rough = g.binop(unreal.MaterialExpressionMultiply, m, "G", g.scalar("RoughnessScale", 1.0, -900, 700), "", -650, 600)
    rough = g.lerp(g.scalar("Roughness", 0.5, -650, 450), tex_rough, g.scalar("UseMaskRoughness", 0.0, -650, 760), -400, 500)
    g.out(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    g.out(g.scalar("Metallic", 0.0, -400, 350), "", unreal.MaterialProperty.MP_METALLIC)

    ao = g.lerp(g.node(unreal.MaterialExpressionConstant, -650, 880, r=1.0), m,
                g.scalar("UseMaskAO", 0.0, -650, 960), -400, 880, b_out="R")
    g.out(ao, "", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)

    flat_c = g.node(unreal.MaterialExpressionConstant3Vector, -700, 100, constant=unreal.LinearColor(0, 0, 1, 1))
    nmix = g.lerp(flat_c, n, g.scalar("NormalStrength", 1.0, -700, 250), -400, 150, b_out="RGB")
    g.out(nmix, "", unreal.MaterialProperty.MP_NORMAL)
    return finish(mat)


def build_creature_skin_master():
    """Subsurface skin: base x pale tint, roughness from texture or value, a wetness layer that gathers in
    the darker creases (lower roughness, slightly darker), subsurface colour for the translucency."""
    mat = fresh_material(CHAR_DIR, "M_AH_CreatureSkin")
    try_set(mat, "shading_model", unreal.MaterialShadingModel.MSM_SUBSURFACE, quiet=False)
    g = Graph(mat)
    white = load(WHITE_TEX)
    flat = load(FLAT_NORMAL)

    uv = g.node(unreal.MaterialExpressionTextureCoordinate, -1600, 0)
    d = g.sampler("BaseColorMap", white, sampler_type_for(white) if white else unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -1300, -300, uv)
    n = g.sampler("NormalMap", flat, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, -1300, 200, uv)
    mask_tex, mask_type = linear_default()
    m = g.sampler("MaskMap", mask_tex, mask_type, -1300, 600, uv)

    # pale it out: desaturate a little, tint
    desat = g.node(unreal.MaterialExpressionDesaturation, -1000, -300)
    g.link(d, "RGB", desat, "")
    g.link(g.scalar("Desaturate", 0.35, -1150, -150), "", desat, "Fraction")
    tinted = g.binop(unreal.MaterialExpressionMultiply, desat, "", g.vector("Tint", (0.92, 0.88, 0.86), -1000, -450), "", -800, -350)

    # wetness gathers where the albedo is darker (creases, mouth, eyes)
    lum = g.node(unreal.MaterialExpressionDotProduct, -1000, 0)
    g.link(d, "RGB", lum, "A")
    g.link(g.node(unreal.MaterialExpressionConstant3Vector, -1150, 60, constant=unreal.LinearColor(0.3, 0.59, 0.11, 1)), "", lum, "B")
    inv = g.node(unreal.MaterialExpressionOneMinus, -850, 0)
    g.link(lum, "", inv, "")
    crease = g.binop(unreal.MaterialExpressionMultiply, inv, "", inv, "", -700, 0)   # squared: only real creases
    wet_mask = g.binop(unreal.MaterialExpressionMultiply, crease, "", g.scalar("Wetness", 0.65, -700, 120), "", -550, 0)
    wet_sat = g.node(unreal.MaterialExpressionSaturate, -420, 0)
    g.link(wet_mask, "", wet_sat, "")

    darker = g.binop(unreal.MaterialExpressionMultiply, tinted, "", g.scalar("WetDarken", 0.8, -600, -200), "", -450, -250)
    base = g.lerp(tinted, darker, wet_sat, -250, -300)
    g.out(base, "", unreal.MaterialProperty.MP_BASE_COLOR)

    tex_rough = g.binop(unreal.MaterialExpressionMultiply, m, "G", g.scalar("RoughnessScale", 1.0, -1000, 700), "", -800, 650)
    dry = g.lerp(g.scalar("Roughness", 0.55, -800, 500), tex_rough, g.scalar("UseMaskRoughness", 0.0, -800, 800), -600, 600)
    rough = g.lerp(dry, g.scalar("WetRoughness", 0.12, -600, 750), wet_sat, -300, 600)
    g.out(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    g.out(g.scalar("Specular", 0.5, -300, 450), "", unreal.MaterialProperty.MP_SPECULAR)

    flat_c = g.node(unreal.MaterialExpressionConstant3Vector, -800, 250, constant=unreal.LinearColor(0, 0, 1, 1))
    nmix = g.lerp(flat_c, n, g.scalar("NormalStrength", 1.0, -800, 380), -400, 250, b_out="RGB")
    g.out(nmix, "", unreal.MaterialProperty.MP_NORMAL)

    g.out(g.vector("SubsurfaceColor", (0.55, 0.12, 0.08), -300, 900), "", unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    g.out(g.scalar("SubsurfaceAmount", 0.7, -300, 1000), "", unreal.MaterialProperty.MP_OPACITY)
    return finish(mat)


def build_blood_overlay():
    """Overlay (UMeshComponent::SetOverlayMaterial) for the Husk: translucent blood/grime patches from a noise
    in pre-skinned local space (so they stick to the body when it moves)."""
    mat = fresh_material(CHAR_DIR, "M_AH_BloodGrime")
    try_set(mat, "blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT, quiet=False)
    try_set(mat, "translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE)
    g = Graph(mat)

    pos = g.node(unreal.MaterialExpressionPreSkinnedPosition, -1400, 0)
    scaled = g.binop(unreal.MaterialExpressionMultiply, pos, "", g.scalar("PatchScale", 0.045, -1400, 120), "", -1200, 0)
    noise = g.node(unreal.MaterialExpressionNoise, -1000, 0)
    try_set(noise, "levels", 4)
    try_set(noise, "output_min", 0.0)
    try_set(noise, "output_max", 1.0)
    g.link(scaled, "", noise, "Position")
    # patches: noise above a threshold, softened
    shifted = g.binop(unreal.MaterialExpressionSubtract, noise, "", g.scalar("Coverage", 0.55, -1000, 150), "", -800, 0)
    sharp = g.binop(unreal.MaterialExpressionMultiply, shifted, "", g.scalar("EdgeSharpness", 6.0, -800, 150), "", -650, 0)
    mask = g.node(unreal.MaterialExpressionSaturate, -500, 0)
    g.link(sharp, "", mask, "")
    opacity = g.binop(unreal.MaterialExpressionMultiply, mask, "", g.scalar("Amount", 0.85, -500, 150), "", -350, 0)
    g.out(opacity, "", unreal.MaterialProperty.MP_OPACITY)

    # dried (brown, rough) where the patch is thin, wet (dark red, glossy) in the middle
    sq = g.binop(unreal.MaterialExpressionMultiply, mask, "", mask, "", -500, 300)
    wet = g.binop(unreal.MaterialExpressionMultiply, sq, "", mask, "", -350, 300)   # cubed: wet only in the middle
    col = g.lerp(g.vector("DriedColour", (0.09, 0.03, 0.015), -350, -250), g.vector("WetColour", (0.16, 0.005, 0.004), -350, -100),
                 wet, -150, -200)
    g.out(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = g.lerp(g.scalar("DriedRoughness", 0.75, -350, 450), g.scalar("WetRoughness", 0.18, -350, 550), wet, -150, 450)
    g.out(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    return finish(mat)


# ----------------------------------------------------------------------------- Megascans lookup
_TEXTURES = None


def all_textures():
    global _TEXTURES
    if _TEXTURES is not None:
        return _TEXTURES
    _TEXTURES = []
    try:
        reg = unreal.AssetRegistryHelpers.get_asset_registry()
        flt = unreal.ARFilter(class_paths=[unreal.TopLevelAssetPath("/Script/Engine", "Texture2D")],
                              package_paths=["/Game"], recursive_paths=True)
        for data in reg.get_assets(flt):
            _TEXTURES.append((str(data.asset_name), str(data.package_name)))
    except Exception as exc:
        warn("asset registry search failed (%s) - flat PBR values only" % exc)
    return _TEXTURES


def classify(name):
    low = name.lower()
    for suffix, kind in (("_d", "D"), ("_basecolor", "D"), ("_albedo", "D"), ("_diffuse", "D"), ("_bc", "D"),
                         ("_n", "N"), ("_normal", "N"),
                         ("_ordp", "M"), ("_orm", "M"), ("_ord", "M"), ("_arm", "M"), ("_mask", "M")):
        if low.endswith(suffix):
            return kind, name[:len(name) - len(suffix)]
    return None, None


def find_texture_set(keywords, exclude=()):
    """First Megascans-style set (BaseColor + Normal [+ packed AO/Roughness]) whose name has any keyword."""
    sets = {}
    for name, package in all_textures():
        kind, stem = classify(name)
        if not kind:
            continue
        low = stem.lower()
        if any(x in low for x in exclude):
            continue
        if not any(k in low for k in keywords):
            continue
        sets.setdefault(package.rsplit("/", 1)[0] + "/" + stem, {})[kind] = package
    for key in sorted(sets):
        tex = sets[key]
        if "D" in tex and "N" in tex:
            return {k: load(v) for k, v in tex.items()}, key
    return None, None


# ----------------------------------------------------------------------------- instances
def make_instance(directory, name, parent, tint, rough, metal, keywords=(), exclude=(), tiling=1.0, normal=1.0,
                  extra_scalars=None):
    ensure_dir(directory)
    path = directory + "/" + name
    mi = load(path)
    if not isinstance(mi, unreal.MaterialInstanceConstant):
        mi = asset_tools.create_asset(name, directory, unreal.MaterialInstanceConstant,
                                      unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    tex, source = find_texture_set(keywords, exclude) if keywords else (None, None)
    if tex and not (tex.get("D") and tex.get("N")
                    and sampler_type_for(tex["D"]) == unreal.MaterialSamplerType.SAMPLERTYPE_COLOR
                    and sampler_type_for(tex["N"]) == unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL):
        warn("%s: %s isn't a usable sRGB colour + normal pair - skipped" % (name, source))
        tex = None
    if tex:
        mel.set_material_instance_texture_parameter_value(mi, "BaseColorMap", tex["D"])
        mel.set_material_instance_texture_parameter_value(mi, "NormalMap", tex["N"])
        if mask_fits(tex.get("M")):
            mel.set_material_instance_texture_parameter_value(mi, "MaskMap", tex["M"])
            mel.set_material_instance_scalar_parameter_value(mi, "UseMaskRoughness", 1.0)
            mel.set_material_instance_scalar_parameter_value(mi, "UseMaskAO", 1.0)
        # the texture carries the colour; keep the tint as a gentle grade
        tint = (1.0, 1.0, 1.0)
        log("%s <- Megascans %s" % (name, source))
    else:
        log("%s: flat PBR (no Megascans texture matched %s)" % (name, list(keywords)))
    mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 1.0))
    mel.set_material_instance_scalar_parameter_value(mi, "Roughness", float(rough))
    mel.set_material_instance_scalar_parameter_value(mi, "Metallic", float(metal))
    mel.set_material_instance_scalar_parameter_value(mi, "Tiling", float(tiling))
    mel.set_material_instance_scalar_parameter_value(mi, "NormalStrength", float(normal))
    for k, v in (extra_scalars or {}).items():
        mel.set_material_instance_scalar_parameter_value(mi, k, float(v))
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    return mi


# Linear base colours: metals use their measured F0 (iron ~0.56), dielectrics their albedo.
WEAPON_SET = [
    # name,                tint,                  rough, metal, Megascans keywords,                        exclude
    ("MI_AH_DarkSteel",    (0.035, 0.035, 0.038), 0.45, 0.0, ("painted_metal", "black_paint", "powder"),   ("wall",)),
    ("MI_AH_BladeSteel",   (0.56, 0.57, 0.58),    0.32, 1.0, ("scratched_steel", "brushed_steel", "steel"), ("rust", "paint")),
    ("MI_AH_RustSteel",    (0.28, 0.13, 0.06),    0.78, 0.25, ("rust",),                                   ()),
    ("MI_AH_RedPaintSteel", (0.42, 0.025, 0.018), 0.35, 0.0, ("red_paint", "painted_red", "red_metal"),     ()),
    ("MI_AH_HandleWood",   (0.40, 0.24, 0.12),    0.42, 0.0, ("varnished_wood", "wood_planks", "wood"),     ("bark", "floor", "log")),
    ("MI_AH_RubberGrip",   (0.025, 0.025, 0.025), 0.82, 0.0, ("rubber",),                                  ()),
    ("MI_AH_ClothTape",    (0.03, 0.03, 0.03),    0.92, 0.0, ("fabric", "cloth", "canvas"),                ("leather",)),
]


def find_gaunt_textures():
    """BaseColor / Normal / mask textures the imported Gaunt's first material uses."""
    for path in GAUNT_MESHES:
        mesh = load(path)
        if not mesh:
            continue
        mats = []
        try:
            if isinstance(mesh, unreal.SkeletalMesh):
                mats = [m.get_editor_property("material_interface") for m in mesh.get_editor_property("materials")]
            else:
                mats = [m.get_editor_property("material_interface") for m in mesh.get_editor_property("static_materials")]
        except Exception as exc:
            warn("can't read %s materials: %s" % (path, exc))
        for mat in mats:
            if not mat:
                continue
            tex = {}
            try:
                for t in mel.get_used_textures(mat):
                    low = t.get_name().lower()
                    if any(k in low for k in ("normal", "_n")) and "N" not in tex:
                        tex["N"] = t
                    elif any(k in low for k in ("rough", "_mr", "orm", "mask", "metal")) and "M" not in tex:
                        tex["M"] = t
                    elif "D" not in tex:
                        tex["D"] = t
            except Exception as exc:
                warn("get_used_textures failed on %s: %s" % (mat.get_name(), exc))
            if tex:
                log("Gaunt textures from %s: %s" % (mat.get_name(), {k: v.get_name() for k, v in tex.items()}))
                return tex
    return {}


def build_gaunt_skin(master):
    path = CHAR_DIR + "/MI_AH_GauntSkin"
    mi = load(path)
    if not isinstance(mi, unreal.MaterialInstanceConstant):
        mi = asset_tools.create_asset("MI_AH_GauntSkin", CHAR_DIR, unreal.MaterialInstanceConstant,
                                      unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, master)
    tex = find_gaunt_textures()
    if tex.get("D") and sampler_type_for(tex["D"]) == unreal.MaterialSamplerType.SAMPLERTYPE_COLOR:
        mel.set_material_instance_texture_parameter_value(mi, "BaseColorMap", tex["D"])
    else:
        warn("no Gaunt textures found (is the Gaunt imported? Tools/import_gaunt_ue58.py) - grey skin")
        mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(0.55, 0.52, 0.5, 1))
    if tex.get("N") and sampler_type_for(tex["N"]) == unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL:
        mel.set_material_instance_texture_parameter_value(mi, "NormalMap", tex["N"])
    if mask_fits(tex.get("M")):
        # Meshy/packed MR maps carry roughness in G like the rest of the project's textures
        mel.set_material_instance_texture_parameter_value(mi, "MaskMap", tex["M"])
        mel.set_material_instance_scalar_parameter_value(mi, "UseMaskRoughness", 1.0)
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    return mi


def main():
    log("building gear masters...")
    gear = build_gear_master()
    for name, tint, rough, metal, keys, excl in WEAPON_SET:
        make_instance(WEAPON_DIR, name, gear, tint, rough, metal, keys, excl)

    # FP glove: black nylon/leather; Megascans leather or fabric if there is one. Tiled up because the
    # body UVs spread a whole body over 0..1.
    make_instance(CHAR_DIR, "MI_AH_TacticalGlove", gear, (0.032, 0.032, 0.034), 0.62, 0.0,
                  ("leather", "nylon", "fabric"), ("sofa", "couch"), tiling=12.0, normal=0.8)

    skin = build_creature_skin_master()
    build_gaunt_skin(skin)

    if load(CHAR_DIR + "/MI_AH_BloodGrime"):
        log("done. The husks' grime is made by Tools/body_parts_ue59.py now")
        return
    blood = build_blood_overlay()
    path = CHAR_DIR + "/MI_AH_BloodGrime"
    mi = load(path)
    if not isinstance(mi, unreal.MaterialInstanceConstant):
        mi = asset_tools.create_asset("MI_AH_BloodGrime", CHAR_DIR, unreal.MaterialInstanceConstant,
                                      unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, blood)
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)

    log("done. Weapons: %s ; characters: %s. Re-run after importing Megascans surfaces to pick them up."
        % (WEAPON_DIR, CHAR_DIR))


main()
