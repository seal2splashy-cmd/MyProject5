"""apply_husk_skin_ue59.py - put the diseased skin (Tools/skin_bake/bake_husk_skin.py) on the husks and the infected operators.

UE 5.9 editor: py "C:/UE5Projects/MyProject5/Tools/apply_husk_skin_ue59.py"
The PNGs are read from Saved/dev/skins (they're derived from the MetaHumans' own maps, so they aren't in the repo).
Also takes the life out of the colour of the whole skin, head and body alike, so the neck still matches.
Re-run after every MetaHuman re-assembly. Safe to run any number of times.
"""
import os
import unreal as u

SRC = os.path.join(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir()), "dev", "skins")
DST = "/Game/AnomalyHunter/Characters/HuskSkin"
MH = "/Game/AnomalyHunter/Characters/MetaHumans/Unpacked/"
MAPS = {"T_Husk_BC_AH": ("Basecolor Baked VT", "T_Body_BC_VT"), "T_Husk_N_AH": ("Normal Baked VT", "T_Body_N_VT"), "T_Husk_SRMF_AH": ("SRMF Baked VT", "T_Body_SRMF_VT")}
HEAD = {"T_HuskHead_BC_AH": ("Basecolor Baked VT", "T_Head_LOD1_BC_VT"), "T_HuskHead_N_AH": ("Normal Baked VT", "T_Head_LOD1_N_VT")}
PALLOR = u.LinearColor(.80, 1.04, 1.24, 1.)
eal, mel = u.EditorAssetLibrary, u.MaterialEditingLibrary

tex, face, there = {}, {}, {p.split("/")[-1].split(".")[0]: p.split(".")[0] for p in eal.list_assets(MH + "AH_Husk", recursive=True)}
for name, (param, like) in list(MAPS.items()) + list(HEAD.items()):
    t = u.AssetImportTask()
    for k, v in (("filename", os.path.join(SRC, name + ".png")), ("destination_path", DST), ("destination_name", name), ("automated", True), ("replace_existing", True), ("save", False)):
        t.set_editor_property(k, v)
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    a, o = u.load_asset(DST + "/" + name), u.load_asset(there[like])
    for k in ("compression_settings", "lod_group", "mip_gen_settings", "virtual_texture_streaming", "srgb"):
        a.set_editor_property(k, o.get_editor_property(k))
    if "_N_" in name:
        a.set_editor_property("flip_green_channel", False)
    eal.save_loaded_asset(a)
    (tex if name in MAPS else face)[param] = a

for who in ("AH_Husk", "AH_RogueOperator"):
    body = u.load_asset(MH + who + "/Body/Materials/MI_Body_Baked_VT")
    done = [mel.set_material_instance_texture_parameter_value(body, k, a) for k, a in tex.items()]
    skins = [body]
    for p in eal.list_assets(MH + who, recursive=True):
        if "MI_Face_Skin_Baked" in p:
            skins.append(u.load_asset(p.split(".")[0]))
            done += [mel.set_material_instance_texture_parameter_value(skins[-1], k, a) for k, a in face.items()]
    for m in skins:
        done.append(mel.set_material_instance_vector_parameter_value(m, "Basecolor Global Multiply Post-Bake", PALLOR))
        mel.update_material_instance(m)
        eal.save_loaded_asset(m)
    print("[husk skin]", who, [m.get_name() for m in skins], done, mel.get_material_instance_vector_parameter_value(skins[-1], "Basecolor Global Multiply Post-Bake"))
