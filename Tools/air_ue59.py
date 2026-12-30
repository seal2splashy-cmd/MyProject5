"""air_ue59.py - what's in the air, and light on water. Inside the Unreal Editor 5.9:   py ".../air_ue59.py"
SM_AH_Motes + M_AH_Motes: dust round you (UBodycamTorchComponent moves it along and tells it where the torch is). It's only there where the beam is.
M_AH_Caustics: a light function: what light does when it's been through moving water."""
import math
import os
import sys

import unreal as u

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import torn_face_ue59 as tf

DST = "/Game/AnomalyHunter/Surfaces/Air"
PROJECT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
eal, mel = u.EditorAssetLibrary, u.MaterialEditingLibrary
BOX = 300.                      # the mesh is five metres of it, folded up into three: thick where you can see it, none where you couldn't

# where a speck is, from where you are (cm). Pure numbers, so the vertices and the pixels get the same answer
WHERE = """float3 rnd = VC.rgb, v = (rnd - .5) * float3(9., 9., 3.4) + float3(1.6, -1.1, -.7);
float3 p = L - float3((UV.x - .5) * .02, 0., (.5 - UV.y) * .02) + v * T + 7. * sin(T * (.19 + .31 * rnd.yzx) + rnd.zxy * 6.283);
p = (frac((p - At) / %f + .5) - .5) * %f; """ % (BOX, BOX)


def motes(e, code, noise, out):
    vec = lambda n: (e("VectorParameter", parameter_name=n, default_value=u.LinearColor(0, 0, 0, 0)), "RGBA")
    num = lambda n, v: e("ScalarParameter", parameter_name=n, default_value=v)
    local = e("VertexInterpolator")
    raw = e("TransformPosition", transform_source_type=u.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD, transform_type=u.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
    mel.connect_material_expressions(e("WorldPosition"), "", raw, "")
    mel.connect_material_expressions(raw, "", local, "")
    uv, now, size = e("TextureCoordinate"), e("Time"), num("Size", .085)
    out(code(WHERE + """float2 c = (UV - .5) * 2.; float s = Size * lerp(.45, 1.5, rnd.x * rnd.x) * (1. + length(p) * .011);
return p + (ResolvedView.ViewRight * c.x + ResolvedView.ViewUp * c.y) * s - L;""", dict(VC=e("VertexColor"), L=raw, T=now, At=vec("At"), UV=uv, Size=size)), "WORLD_POSITION_OFFSET")
    # the torch, as the IES has it: a hot spot, a rim, and the wide faint part. Candelas over metres squared is lux, and that much of it comes back to you
    out(code(WHERE + """float2 c = (UV - .5) * 2.; float r2 = dot(c, c), dotty = smoothstep(1., .15, r2);
float3 d = p - From.xyz; float m2 = max(dot(d, d) * 1e-4, .06), a = degrees(acos(clamp(dot(normalize(d), Way.xyz), -1., 1.)));
float beam = exp(-a * a / 32.) * .94 + .057 * smoothstep(31., 12., a) + .011 * smoothstep(54., 34., a);
float lux = Way.w * beam / m2; float away = length(p), near = smoothstep(22., 55., away) * smoothstep(%f, %f, away);
float glint = .35 + 1.3 * pow(saturate(.5 + .5 * sin(T * (1.1 + 2.3 * rnd.y) + rnd.z * 6.283)), 4.);     // they turn over
return lerp(float3(1., .97, .92), float3(.86, .93, 1.), rnd.y) * lux * glint * near * dotty * Bright * .16;""" % (BOX * .5, BOX * .36), dict(VC=e("VertexColor"), L=local, T=now, At=vec("At"), UV=uv, From=vec("From"), Way=vec("Way"), Bright=num("Bright", 1.))), "EMISSIVE_COLOR")


WAVES = [(math.radians(a), k, s) for a, k, s in ((12, 5.1, .33), (71, 6.3, .30), (133, 7.4, .26), (197, 9.2, .20), (251, 11.0, .17), (318, 13.7, .13), (40, 17.1, .095), (162, 21.3, .07), (285, 26.0, .05))]


def caustics(e, code, noise, out):
    """light through moving water. The surface is so many small waves; where it's curved like a lens the light comes together. One over how much the picture's been stretched there: that's all it is"""
    text = "float2 p = UV * 6.283; float xx = 0., yy = 0., xy = 0., s;\n"
    for a, k, s in WAVES:
        x, y = round(k * math.cos(a) / 1.5), round(k * math.sin(a) / 1.5)     # whole waves, so it joins up with itself
        n = max(math.hypot(x, y), 1.)
        text += "s = sin(dot(p, float2(%d, %d)) + T * %.3f) * %.4f; xx += s * %.4f; yy += s * %.4f; xy += s * %.4f;\n" % (x, y, .62 * math.sqrt(n * 9.8) * .35, s, x * x / n / n, y * y / n / n, x * y / n / n)
    text += "float d = abs((1. + xx * 1.8) * (1. + yy * 1.8) - xy * xy * 3.24); float w = min(.42 / (d + .07), 4.); return lerp(.10, 1., saturate(w * .34 - .04)).xxx;"
    out(code(text, dict(UV=e("TextureCoordinate"), T=e("Time"))), "EMISSIVE_COLOR")


def run():
    if not eal.does_directory_exist(DST):
        eal.make_directory(DST)
    t = u.AssetImportTask()
    o = u.FbxImportUI()
    for k, v in (("import_mesh", True), ("import_as_skeletal", False), ("mesh_type_to_import", u.FBXImportType.FBXIT_STATIC_MESH), ("import_materials", False), ("import_textures", False)):
        tf.put(o, k, v)
    d = o.get_editor_property("static_mesh_import_data")
    for k, v in (("combine_meshes", True), ("auto_generate_collision", False), ("remove_degenerates", False), ("vertex_color_import_option", u.VertexColorImportOption.REPLACE), ("build_nanite", False)):
        tf.put(d, k, v)
    for k, v in (("filename", os.path.join(PROJECT, "Assets", "Surfaces", "SM_AH_Motes.fbx")), ("destination_path", DST), ("destination_name", "SM_AH_Motes"), ("automated", True), ("replace_existing", True), ("save", True), ("options", o)):
        t.set_editor_property(k, v)
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    keep, tf.DST = tf.DST, DST
    m = tf.material("M_AH_Motes", motes, shading_model=u.MaterialShadingModel.MSM_UNLIT, blend_mode=u.BlendMode.BLEND_ADDITIVE, two_sided=True, responsive_aa=True, apply_fogging=False, disable_depth_test=False)
    tf.material("M_AH_Caustics", caustics, material_domain=u.MaterialDomain.MD_LIGHT_FUNCTION)
    tf.DST = keep
    a = eal.load_asset(DST + "/SM_AH_Motes")
    if not a:
        u.log_error("[air] no motes")
        return
    s = a.get_editor_property("build_settings") if hasattr(a, "build_settings") else None
    try:
        b = u.EditorStaticMeshLibrary.get_lod_build_settings(a, 0)
        b.set_editor_property("remove_degenerates", False)
        b.set_editor_property("use_full_precision_u_vs", False)
        u.EditorStaticMeshLibrary.set_lod_build_settings(a, 0, b)
        n = a.get_editor_property("nanite_settings")
        n.set_editor_property("enabled", False)
        a.set_editor_property("nanite_settings", n)
    except Exception as x:
        u.log_warning("[air] %s" % x)
    a.set_material(0, m)
    eal.save_loaded_asset(a)
    b = a.get_bounds()
    u.log("[air] motes: %d triangles, %s" % (a.get_num_triangles(0), b.box_extent))


if __name__ in ("__main__", "x"):
    run()
