"""
bodies_ue59.py - what everybody who isn't you is made of, with your nose against it. Inside the Unreal Editor 5.9.
    py ".../bodies_ue59.py"           the close-up pictures, everybody's masks (Saved/dev/bodies, out of models that aren't in the repo), then the looks
    py ".../bodies_ue59.py" looks     only the looks              <name ...>   only their pictures

One master for all of them, instead of one a floor. Where it's skin: pores, grease, and light that goes in and comes out somewhere else, redder. Where it's cloth: a weave, and no shine.
Creases are dark because dirt stays in them. Tools/bodies/masks.py works out which is which (T_*_orm: red creases, green rough, blue skin).
"""
import hashlib
import inspect
import os
import sys

import unreal as u

PROJECT = u.Paths.convert_relative_path_to_full(u.Paths.project_dir())
sys.path.insert(0, os.path.join(PROJECT, "Tools"))
import torn_face_ue59 as tf

DST = "/Game/AnomalyHunter/Characters/Looks"
SRC = os.path.join(tf.DEV, "bodies")
SURF = "/Game/AnomalyHunter/Surfaces/Textures/"
eal, mel = u.EditorAssetLibrary, u.MaterialEditingLibrary
tools = u.AssetToolsHelpers.get_asset_tools()
ST, TC = u.MaterialSamplerType, u.TextureCompressionSettings

# metres of them to one whole picture (Tools/bodies/across.py), how much of the skin's skin, how much of the rest is woven, and how greasy they are
of = lambda across, skin=1., weave=1., sweat=.5: (across, skin, weave, sweat)
WHO = dict(
    Res_Third_Hand=of(2.34), Res_Two_Sleepers=of(2.10), Res_Crooked_Arm=of(2.20), The_Lodger=of(2.46), The_Drowned=of(3.28, sweat=.9), Red_or_Blue=of(2.99, sweat=.8), A_Knocker=of(1.30, .9), Extra=of(1.94, sweat=.35),
    Starved=of(2.66, sweat=.7), Bloom=of(3.51, .8, .6, .6), Redcap=of(1.59, 1., .35, .8), Flock=of(2.01, 1., 0., 1.), Orchard=of(4.4, .8, 0., .5),
    Shuck=of(4.53, 0., 0.), Rawhead=of(3.19, .9, .3, .7), Caller=of(2.60, .55, 0., .25), Borrowed=of(1.87, sweat=.6), Hush=of(2.22, 1., 0., .7),
    Warden=of(2.60, 1., .5, .6), Omen=of(3.77, 0., 0.), Announcer=of(2.64, 1., .8, .5), Zero=of(4.91, .9, .5, .9), Behind=of(5.2, 1., 0., .7), VisitorM=of(2.24, .9, 1., .15), VisitorW=of(1.70, .9, 1., .15), LookerM=of(2.42, .8, 1., .2), LookerW=of(2.66, .8, 1., .2), LookerE=of(3.2, .8, .6, .2))
FLOOR = dict(Quarters="quarters_people_ue59", Farm="farm_people_ue59", Archive="archive_people_ue59", Lockdown="lockdown_people_ue59")


def log(m): u.log("[bodies] " + str(m))


def bring(f, name, where, srgb, comp, **more):
    t = u.AssetImportTask()
    for k, v in (("filename", f), ("destination_path", where), ("destination_name", name), ("automated", True), ("replace_existing", True), ("save", False)):
        t.set_editor_property(k, v)
    tools.import_asset_tasks([t])
    a = u.load_asset(where + "/" + name)
    for k, v in (("srgb", srgb), ("compression_settings", comp), ("virtual_texture_streaming", False), *more.items()):
        tf.put(a, k, v)
    eal.save_loaded_asset(a)
    return a


def close_up():
    """T_S_Pores_R: the same way round as the rest of the surfaces (Tools/surfaces/bake_surfaces.py). The weave's the one the curtains have"""
    if not eal.does_asset_exist(SURF + "T_S_Pores_R"):
        bring(os.path.join(PROJECT, "Assets", "Textures", "Surfaces", "T_S_Pores_R.png"), "T_S_Pores_R", SURF[:-1], False, TC.TC_BC7)
    return u.load_asset(SURF + "T_S_Pores_R"), u.load_asset(SURF + "T_S_Cloth_R")


def profile():
    """what light does once it's inside somebody"""
    p = DST + "/SSP_AH_Body"
    if eal.does_asset_exist(p):
        return u.load_asset(p)
    a = tools.create_asset("SSP_AH_Body", DST, u.SubsurfaceProfile, u.SubsurfaceProfileFactory())
    eal.save_loaded_asset(a)
    return a


def master():
    if not eal.does_directory_exist(DST):
        eal.make_directory(DST)
    name = "M_AH_Body_" + hashlib.md5(inspect.getsource(master).encode()).hexdigest()[:6]
    p = DST + "/" + name
    if eal.does_asset_exist(p) and eal.get_metadata_tag(u.load_asset(p), "AH_Made") == name:
        return u.load_asset(p)
    pores, cloth = close_up()

    def build(e, code, noise, out):
        any_of = lambda k: next(q for q in ("/Game/AnomalyHunter/Characters/%s/T_%s_%s" % (f, w, k) for f, w in (("Quarters", "Res_Third_Hand"), ("Farm", "Starved"), ("Archive", "Caller"), ("Lockdown", "Warden"))) if eal.does_asset_exist(q))
        num = lambda n, v: e("ScalarParameter", parameter_name=n, default_value=v)
        T = {}
        for m, s in (("bc", ST.SAMPLERTYPE_COLOR), ("n", ST.SAMPLERTYPE_NORMAL), ("orm", ST.SAMPLERTYPE_MASKS)):
            T[m] = (e("TextureSampleParameter2D", parameter_name=m, texture=u.load_asset(any_of(m)), sampler_type=s), "RGB")
        across = num("Across", 2.)

        def over(size):
            o = code("return float3(UV * Across / %f, 0.);" % size, dict(UV=e("TextureCoordinate"), Across=across))
            k = e("ComponentMask", r=True, g=True, b=False, a=False)
            if not mel.connect_material_expressions(o, "", k, ""):
                u.log_error("[bodies] uv")
            return k
        near = []
        for t, size in ((pores, .050), (cloth, .115)):
            q = e("TextureSample", texture=t, sampler_type=ST.SAMPLERTYPE_LINEAR_COLOR)
            mel.connect_material_expressions(over(size), "", q, "UVs")
            near.append((q, "RGBA"))
        v = dict(BC=T["bc"], ORM=T["orm"], P=e.modelled(), A=noise((.045, .045)), B=noise((.17, .17)), Po=near[0], Cl=near[1], Dirt=num("Dirt", .75), Wan=num("Wan", .10), Wet=num("Wet", 0.), Tone=num("Tone", 1.), Skin=num("Skin", 1.), Weave=num("Weave", 1.), Sweat=num("Sweat", .5), Masks=num("Masks", 1.))
        head = """float s = saturate(ORM.b * Skin), w = (1. - ORM.b) * Weave * Masks, cav = (ORM.r * 2. - 1.) * Masks;
float d = saturate(smoothstep(34., 2., P.z + (A.r - .5) * 26.) * .85 + smoothstep(.52, .9, A.a * .6 + B.g * .5) * .35) * Dirt;
"""        # years of the same carpet: black feet, and it climbs
        out(code(head + """float3 c = BC * Tone; float g = dot(c, float3(.3, .59, .11)); c = lerp(c, g.xxx * float3(.97, 1., 1.02), Wan);
c = lerp(c, c * float3(1.12, .86, .83), s * smoothstep(.50, .85, B.r * .7 + A.b * .3) * .45);                                    // the blood isn't spread evenly
c *= cav < 0. ? lerp(1., lerp(float3(.46, .45, .44), float3(.60, .41, .36), s), -cav) : lerp(1., 1.15, cav);          // creases, and what's worn
c *= lerp(1., lerp(.74, 1.05, Po.a), s) * lerp(1., lerp(.62, 1.10, Cl.a) * lerp(.93, 1.07, Cl.b), w);
return lerp(c, c * float3(.20, .17, .14) + float3(.006, .005, .004), saturate(d + saturate(-cav) * Dirt * .35));""", v), "BASE_COLOR")
        out(code(head + """float r = ORM.g * lerp(.9, 1.1, B.a) - cav * .06;
float grease = Sweat * smoothstep(.25, .80, A.a * .55 + B.r * .45); r = lerp(r, min(r, lerp(.66, .36, grease)) + (Po.b - .5) * .55, s);
r = lerp(r, max(r, .72) + (Cl.b - .5) * .4, w * .7);
return clamp(lerp(lerp(r, .92, d), lerp(.10, .34, B.r), Wet), .08, 1.);""", v, 1), "ROUGHNESS")
        out(code("float s = ORM.b * Skin; return lerp(.30, .46, s);", dict(ORM=v["ORM"], Skin=v["Skin"]), 1), "SPECULAR")
        out(code("return saturate(ORM.b * Skin) * .92 + .001;", dict(ORM=v["ORM"], Skin=v["Skin"]), 1), "OPACITY")
        out(code("return lerp(1., .55, saturate(1. - ORM.r * 2.) * Masks);", dict(ORM=v["ORM"], Masks=v["Masks"]), 1), "AMBIENT_OCCLUSION")
        out(code("""float s = saturate(ORM.b * Skin), w = (1. - ORM.b) * Weave * Masks;
float2 q = N.xy + (Po.rg * 2. - 1.) * s * .85 * (1. - .7 * Wet) + (Cl.rg * 2. - 1.) * w * .60; return normalize(float3(q, max(N.z, .25)));""", dict(ORM=v["ORM"], N=T["n"], Po=v["Po"], Cl=v["Cl"], Skin=v["Skin"], Weave=v["Weave"], Wet=v["Wet"], Masks=v["Masks"])), "NORMAL")
    was, tf.DST = tf.DST, DST
    m = tf.material(name, build, two_sided=True, shading_model=u.MaterialShadingModel.MSM_SUBSURFACE_PROFILE, subsurface_profile=profile())
    tf.DST = was
    eal.set_metadata_tag(m, "AH_Made", name)
    eal.save_loaded_asset(m)
    log("made " + name)
    return m


def dress(mi, who):
    """after the pictures are on"""
    for k, v in zip(("Across", "Skin", "Weave", "Sweat"), WHO.get(who, of(2.2))):
        mel.set_material_instance_scalar_parameter_value(mi, k, float(v))
    n = mel.get_material_instance_texture_parameter_value(mi, "orm")
    mel.set_material_instance_scalar_parameter_value(mi, "Masks", 1. if n and eal.get_metadata_tag(n, "AH_Masks") == "yes" else 0.)          # 0: the picture it came with. Blue's empty in it, and red's white


def cleaned(where, who):
    """without its scales, if Tools/bodies/descale.py has been at it"""
    n = 0
    for k, comp in (("bc", TC.TC_BC7), ("n", TC.TC_NORMALMAP)):
        f, p = os.path.join(SRC, "T_%s_%s.jpg" % (who, k)), "%s/T_%s_%s" % (where, who, k)
        if not os.path.exists(f) or not eal.does_asset_exist(p):
            continue
        stamp = "%d %d" % (os.path.getsize(f), int(os.path.getmtime(f)))
        if eal.get_metadata_tag(u.load_asset(p), "AH_Cleaned") == stamp:
            continue
        a = bring(f, "T_%s_%s" % (who, k), where, k == "bc", comp, **({"flip_green_channel": True} if k == "n" else {}))
        eal.set_metadata_tag(a, "AH_Cleaned", stamp)
        eal.save_loaded_asset(a)
        del a
        u.SystemLibrary.collect_garbage()
        n += 1
    return n


def mask(where, who):
    """T_<who>_orm, with what's skin in it"""
    f = os.path.join(SRC, "T_%s_orm.jpg" % who)
    if not os.path.exists(f):
        return None
    a = bring(f, "T_%s_orm" % who, where, False, TC.TC_MASKS)
    bumps = "%s/T_%s_n" % (where, who)
    if eal.does_asset_exist(bumps):                                 # further off, bumps are roughness
        try:
            a.set_editor_property("composite_texture", u.load_asset(bumps))
            a.set_editor_property("composite_texture_mode", u.CompositeTextureMode.CTM_NORMAL_ROUGHNESS_TO_GREEN)
        except Exception as e:
            log("%s: %s" % (who, e))
    eal.set_metadata_tag(a, "AH_Masks", "yes")
    eal.save_loaded_asset(a)
    return a


def masks():
    """everybody's, one at a time"""
    n = c = 0
    only = [w for w in WHO if w in sys.argv]
    for f in FLOOR:
        where = "/Game/AnomalyHunter/Characters/" + f
        for w in only or WHO:
            if not eal.does_asset_exist("%s/T_%s_orm" % (where, w)):
                continue
            c += cleaned(where, w)
            if mask(where, w):
                n += 1
                u.SystemLibrary.collect_garbage()
    log("%d masks, %d pictures without scales" % (n, c))


def everybody():
    import runpy
    was = list(sys.argv)
    for f, s in FLOOR.items():
        if eal.does_directory_exist("/Game/AnomalyHunter/Characters/" + f):
            sys.argv = ["x", "looks"]
            runpy.run_path(os.path.join(PROJECT, "Tools", s + ".py"), run_name="x")
    if eal.does_asset_exist("/Game/AnomalyHunter/Characters/Quarters/MI_AH_Extra"):
        sys.argv = ["x", "looks"]
        runpy.run_path(os.path.join(PROJECT, "Tools", "chapel_ue59.py"), run_name="x")
    sys.argv = was


if __name__ in ("__main__", "x"):
    if "looks" not in sys.argv:
        close_up()
        masks()
    everybody()
    log("finished")
