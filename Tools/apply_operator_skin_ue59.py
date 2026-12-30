"""apply_operator_skin_ue59.py - put the baked combat-veteran skin on the Operator MetaHuman.

Run in the UE 5.9 editor (Python console / Cmd box: py "C:/UE5Projects/MyProject5/Tools/apply_operator_skin_ue59.py").

What it does
  1. Imports Assets/Characters/OperatorSkin/T_Body_{BC,N,SRMF}_AH.png into /Game/AnomalyHunter/Characters/OperatorSkin,
     with the same texture settings as the MetaHuman originals (sRGB, compression, LOD group, virtual texturing).
  2. Finds the Operator's assembled body material (MI_Body_Baked_VT under .../AH_Operator...) and points its
     "Basecolor Baked VT", "Normal Baked VT" and "SRMF Baked VT" parameters at the new textures.
  3. Saves everything.

The textures come from Tools/skin_bake/bake_skin.py (veins, sun damage, forearm hair, healed scars, dirt in creases
and on fingertips, olive grade). Re-run this script after every MetaHuman re-assembly, because assembling rewrites
MI_Body_Baked_VT. Safe to run any number of times.
"""
import os
import unreal

PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC_DIR = os.path.join(PROJECT, "Assets", "Characters", "OperatorSkin")
LIVED_IN = os.path.join(PROJECT, "Saved", "dev", "skin")                 # Tools/skin_bake/lived_in.py: the same arms, four floors later. Not in the repo
if os.path.exists(os.path.join(LIVED_IN, "T_Body_BC_AH.png")):
    SRC_DIR = LIVED_IN
DST = "/Game/AnomalyHunter/Characters/OperatorSkin"
MH_ROOT = "/Game/AnomalyHunter/Characters/MetaHumans"
MAPS = {  # new texture -> (material parameter, original texture name)
    "T_Body_BC_AH": ("Basecolor Baked VT", "T_Body_BC_VT"),
    "T_Body_N_AH": ("Normal Baked VT", "T_Body_N_VT"),
    "T_Body_SRMF_AH": ("SRMF Baked VT", "T_Body_SRMF_VT"),
}
ar = unreal.AssetRegistryHelpers.get_asset_registry()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary


def log(msg):
    unreal.log("[OperatorSkin] " + msg)


def find_operator_assets():
    """Return (body MI, {original texture name: texture}) for the Operator."""
    mi, originals = None, {}
    for ad in ar.get_assets_by_path(MH_ROOT, recursive=True):
        path = str(ad.package_name)
        if "operator" not in path.lower() or "rogue" in path.lower():
            continue
        name = str(ad.asset_name)
        if name == "MI_Body_Baked_VT" and mi is None:
            mi = unreal.load_asset(path)
        elif name in [v[1] for v in MAPS.values()]:
            originals[name] = unreal.load_asset(path)
    return mi, originals


def import_texture(name):
    task = unreal.AssetImportTask()
    task.filename = os.path.join(SRC_DIR, name + ".png")
    task.destination_path = DST
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    tex = unreal.load_asset(DST + "/" + name)
    if tex is None:
        raise RuntimeError("import failed: " + task.filename)
    return tex


def copy_settings(dst, src, is_normal, is_srgb):
    props = ["compression_settings", "lod_group", "mip_gen_settings", "virtual_texture_streaming", "srgb"]
    if src is not None:
        for p in props:
            try:
                dst.set_editor_property(p, src.get_editor_property(p))
            except Exception as e:  # property missing in this engine build
                log("  skip %s (%s)" % (p, e))
    else:  # sensible fallbacks
        dst.set_editor_property("virtual_texture_streaming", True)
        dst.set_editor_property("srgb", is_srgb)
        if is_normal:
            dst.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        elif not is_srgb:
            dst.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    if is_normal:
        dst.set_editor_property("flip_green_channel", False)   # baked in DirectX convention already


def main():
    if not os.path.isdir(SRC_DIR):
        raise RuntimeError("missing " + SRC_DIR + " (git pull?)")
    mi, originals = find_operator_assets()
    if mi is None:
        raise RuntimeError("no MI_Body_Baked_VT for the Operator under " + MH_ROOT + " - assemble the Operator first")
    log("body material: " + mi.get_path_name())
    for name, (param, orig_name) in MAPS.items():
        tex = import_texture(name)
        copy_settings(tex, originals.get(orig_name), name.endswith("_N_AH"), name.endswith("_BC_AH"))
        eal.save_loaded_asset(tex)
        ok = mel.set_material_instance_texture_parameter_value(mi, param, tex)
        log("%s -> %s : %s  (VT=%s sRGB=%s)" % (name, param, "ok" if ok else "PARAM NOT FOUND",
                                               tex.get_editor_property("virtual_texture_streaming"),
                                               tex.get_editor_property("srgb")))
    # Tuned in game (corridor light): sun-tanned olive tone and drier, more porous skin.
    mel.set_material_instance_vector_parameter_value(mi, "Basecolor Global Multiply Post-Bake",
                                                     unreal.LinearColor(0.62, 0.70, 0.70, 1.0))
    mel.set_material_instance_scalar_parameter_value(mi, "Micro Skin Normal Strength", 1.2)
    mel.set_material_instance_scalar_parameter_value(mi, "Micro Skin Roughess", 1.18)   # (sic - MetaHuman's name)
    # a little more subsurface light bleed: fingers and the webbing glow when the torch is behind them
    mel.set_material_instance_scalar_parameter_value(mi, "Scatter Distance Global Multiply Post-Bake", 1.25)
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi)
    # and the one the first-person arms are drawn with, if that's another
    for path in ("/Game/AnomalyHunter/Characters/Parts/SKM_AH_BodyParts",):
        mesh = unreal.load_asset(path)
        for m in (mesh.get_editor_property("materials") if mesh else []):
            other = m.get_editor_property("material_interface")
            if other:
                log("parts: %s = %s, colour %s" % (m.get_editor_property("material_slot_name"), other.get_path_name(), mel.get_material_instance_texture_parameter_value(other, "Basecolor Baked VT") if isinstance(other, unreal.MaterialInstanceConstant) else "-"))
    log("done - Operator now has the rugged veteran skin")


main()
