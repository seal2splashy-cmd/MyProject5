"""
fix_project_ue58.py - run INSIDE the Unreal Editor (Tools > Execute Python Script...). One-shot catch-up (Dec 2026).

Does everything the 7 Dec project check found missing, in order, and prints a report at the end:
  1. opens /Game/Maps/AH_ForestResearch_A07_Expanded if it isn't open (asks to save first if needed)
  2. approves the Gaunt's review clips: moves A_Gaunt_Walk/Run/Attack/Death_Review from
     /Game/Generated/Anomaly/Gaunt/Review to .../Gaunt/Anims as A_Gaunt_Walk/Run/Attack/Death
     (AGauntAnomaly only shows the rigged Gaunt once all five clips are in /Anims; until then it's the statue).
     To un-approve: move them back to Review.
  3. deletes /Game/EditorTools/EUO_ImportFacilityAssets if it's still there (it can't compile, and this replaces it)
  4. Tools/import_audio_ue58.py  - the 35 ambience / Gaunt / glitch sounds that were never imported
  5. Tools/retexture_a07_ue58.py - rugged walls, worn floors, stained ceilings + the volumetric dust fog
  6. builds the NavMesh if the level has bounds but no RecastNavMesh yet (the Gaunt walks NavMesh paths)
  7. saves the level and every changed asset

Safe to run again: each step skips what's already done.
"""

import os
import runpy
import unreal

MAP = "/Game/Maps/AH_ForestResearch_A07_Expanded"
GAUNT = "/Game/Generated/Anomaly/Gaunt"
CLIPS = ["Walk", "Run", "Attack", "Death"]
BROKEN_EUO = "/Game/EditorTools/EUO_ImportFacilityAssets"

eal = unreal.EditorAssetLibrary
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
REPORT = []


def log(msg):
    unreal.log("[Fix] " + str(msg))


def note(line):
    REPORT.append(line)
    log(line)


def tools_dir():
    try:
        return os.path.dirname(os.path.abspath(__file__))
    except NameError:
        return os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Tools")


def run_tool(name):
    path = os.path.join(tools_dir(), name)
    if not os.path.isfile(path):
        note("MISSING %s - git pull" % name)
        return False
    log("---- running %s" % name)
    try:
        runpy.run_path(path, run_name="__main__")
        return True
    except Exception as exc:
        unreal.log_error("[Fix] %s failed: %s" % (name, exc))
        note("FAILED %s: %s" % (name, exc))
        return False


def open_map():
    world = editor.get_editor_world()
    if world and world.get_name() == MAP.split("/")[-1]:
        return True
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages_with_dialog(True, True)
    unreal.EditorLoadingAndSavingUtils.load_map(MAP)
    world = editor.get_editor_world()
    ok = bool(world) and world.get_name() == MAP.split("/")[-1]
    note("opened %s" % MAP if ok else "COULDN'T OPEN %s" % MAP)
    return ok


def approve_gaunt_clips():
    moved, already, missing = [], [], []
    for c in CLIPS:
        src = "%s/Review/A_Gaunt_%s_Review" % (GAUNT, c)
        dst = "%s/Anims/A_Gaunt_%s" % (GAUNT, c)
        if eal.does_asset_exist(dst):
            already.append(c)
        elif eal.does_asset_exist(src):
            if eal.rename_asset(src, dst):
                moved.append(c)
            else:
                missing.append(c + " (move failed)")
        else:
            missing.append(c)
    idle = eal.does_asset_exist(GAUNT + "/Anims/A_Gaunt_Idle")
    note("Gaunt clips: moved %s, already there %s, missing %s, idle %s"
         % (moved or "-", already or "-", missing or "-", "ok" if idle else "MISSING"))


def delete_broken_tool():
    if eal.does_asset_exist(BROKEN_EUO):
        note("deleted EUO_ImportFacilityAssets" if eal.delete_asset(BROKEN_EUO) else
             "couldn't delete EUO_ImportFacilityAssets - delete it in the Content Browser")
    else:
        note("EUO_ImportFacilityAssets already gone")


def navmesh():
    level_actors = actors.get_all_level_actors()
    bounds = [a for a in level_actors if isinstance(a, unreal.NavMeshBoundsVolume)]
    recast = [a for a in level_actors if a.get_class().get_name() == "RecastNavMesh"]
    if not bounds:
        note("NavMesh: no NavMeshBoundsVolume - running Tools/add_navmesh_ue58.py")
        run_tool("add_navmesh_ue58.py")
    if not recast:
        unreal.SystemLibrary.execute_console_command(editor.get_editor_world(), "RebuildNavigation")
        note("NavMesh: building (watch the bottom-right progress)")
    else:
        note("NavMesh: %d bounds volume(s), RecastNavMesh present" % len(bounds))


def report():
    audio = [p for p in eal.list_assets("/Game/Generated/Audio", recursive=False, include_folder=False)]
    wavs = [f for f in os.listdir(os.path.join(os.path.dirname(tools_dir()), "Assets", "Audio")) if f.endswith(".wav")]
    level_actors = actors.get_all_level_actors()
    rugged = 0
    for a in level_actors:
        if isinstance(a, unreal.StaticMeshActor):
            comp = a.static_mesh_component
            for i in range(comp.get_num_materials()):
                m = comp.get_material(i)
                if m and m.get_name().startswith("MI_AH_"):
                    rugged += 1
                    break
    fog = [a for a in level_actors if isinstance(a, unreal.ExponentialHeightFog)]
    note("audio: %d imported / %d WAVs on disk" % (len(audio), len(wavs)))
    note("retextured meshes: %d, fog actors: %d" % (rugged, len(fog)))


def main():
    if not open_map():
        return
    approve_gaunt_clips()
    delete_broken_tool()
    run_tool("import_audio_ue58.py")
    run_tool("retexture_a07_ue58.py")
    navmesh()
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    note("saved level + assets")
    report()
    unreal.log("[Fix] ===== DONE =====\n  " + "\n  ".join(REPORT))


main()
