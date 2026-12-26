"""
import_recorded_audio.py - run INSIDE the Unreal Editor:  py Tools/import_recorded_audio.py

Imports Assets/ThirdParty/Recorded/*.wav (cut from the Sonniss recordings by Tools/cut_recorded_audio.py) into
/Game/Recorded/Audio, replacing what's there, and makes *_Loop loop. The game picks them over the generated
sounds by itself. Neither folder is in git: the licence doesn't allow passing the sounds on.
Restart the editor afterwards if you've already played since it opened (sound names are looked up once).
"""
import os
import unreal

DST = "/Game/Recorded/Audio"
eal = unreal.EditorAssetLibrary


def main():
    root = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
    src = os.path.join(root, "Assets", "ThirdParty", "Recorded")
    names = sorted(n for n in os.listdir(src) if n.lower().endswith(".wav"))
    tasks = []
    for n in names:
        t = unreal.AssetImportTask()
        for k, v in dict(filename=os.path.join(src, n), destination_path=DST, automated=True, replace_existing=True, save=True).items():
            t.set_editor_property(k, v)
        tasks.append(t)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    loops = 0
    for path in eal.list_assets(DST, recursive=False, include_folder=False):
        if path.split(".")[-1].endswith("_Loop"):
            wave = eal.load_asset(path)
            wave.set_editor_property("looping", True)
            eal.save_loaded_asset(wave)
            loops += 1
    unreal.log("RECORDED AUDIO: %d files, %d in the project, %d loops" % (len(names), len(eal.list_assets(DST)), loops))


main()
